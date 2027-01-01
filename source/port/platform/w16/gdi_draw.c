/*
 * gdi_draw.c - GDI output of the Win16 emulation (portable C; prompt 5.5 "Pixel model",
 * "Bitmaps and blits"): BitBlt, FillRect, FrameRect, LineTo, Polyline, Polygon, SetPixel and
 * GetPixel on memory bitmaps and on the virtual screen.
 *
 * Recorded rules (platform facts (inferred) unless marked choice):
 *  - Raster operations act bitwise on physical indices: SRCCOPY, SRCAND and SRCINVERT, the only
 *    ones the program passes.  Another code draws nothing, returns FALSE and is logged (choice).
 *  - Monochrome source to colour destination: 0 becomes the destination DC's text colour and 1
 *    its background colour.  Colour source to monochrome destination: a pixel equal to the
 *    source DC's background colour becomes 1, every other pixel 0.
 *  - A window DC source reads the virtual screen at that place, whatever covers it (prompt 5.5
 *    item (b)); the destination is clipped to its DC's clip region.  Destination pixels whose
 *    source lies outside the source surface stay unchanged (choice).  The source rectangle is
 *    read completely before the destination is written, so overlapping blits on one surface
 *    copy the original pixels (choice).
 *  - FillRect and FrameRect exclude the right and bottom edges; FrameRect paints a 1-pixel
 *    frame inside the rectangle with the brush.
 *  - Brushes: solid brushes paint their colour; 8x8 pattern brushes repeat from the DC's logical
 *    origin (choice: the program's only pattern brushes are uniform, 1098:00F2); a monochrome
 *    pattern paints 0 with the text colour and 1 with the background colour; NULL_BRUSH paints
 *    nothing.
 *  - Lines (Bresenham, x-major ties stepping x) omit their end point; LineTo then moves the
 *    current position there.  A pen of width w > 1 paints a w x w square whose upper-left pixel
 *    is each line pixel (choice; only 1110:08BF and 1110:09AF use width 2); PS_NULL paints
 *    nothing.  Polyline neither uses nor moves the current position.
 *  - Polygon fills the pixels whose centres lie inside the outline (ALTERNATE or WINDING; a
 *    centre exactly on a left edge is inside, on a right edge outside: the top-left rule), then
 *    outlines the closed figure with the pen.
 *  - SetPixel returns the RGB of the physical entry it set, or -1 outside the clip region;
 *    GetPixel returns the RGB of the physical entry at the pixel (monochrome: black or white),
 *    or CLR_INVALID (0xFFFFFFFF) outside the clip region (for a window DC) or the surface.
 *
 * Provenance (MODERN-02a, docs/modern-provenance-design.md 4 "GDI"; prov.h), written only when the
 * target's surface has a store (t->s.prov; NULL while the switch is off, on monochrome surfaces and on
 * the observer's caller surfaces), so the 8-bit pixels are the same with or without it:
 *  - fill_piece (FillRect, FrameRect, Polygon's fill): a solid paint MATERIAL(index), and so a pattern
 *    of one index (MODERN-11b, paint_word), a pattern of several indices (a dither) NONE;
 *    plot (LineTo, Polyline, Polygon's outline) and SetPixel MATERIAL(index); `below` NONE;
 *  - BitBlt SRCCOPY copies `top` and `below` from the source surface's store, read with the source
 *    pixels before any destination pixel is written (overlapping blits copy the original words);
 *    a monochrome source (mono -> colour) or a source without a store gives NONE; a monochrome
 *    destination has no store and records nothing; SRCAND and SRCINVERT leave the planes, except:
 *  - MODERN-11b, the masked transparent draw (XOR image, AND monochrome mask, XOR image: Superimpose
 *    1030:925B, the city screen's overlay of icons and figures over its panels and map): a SRCINVERT
 *    from a colour source that follows, as the next BitBlt, a SRCAND of a monochrome mask onto the same
 *    rectangle of the same colour DC writes the source's `top` where the pixel was 0 before the XOR
 *    (0 XOR s = s: the mask cleared it, so the pixel is the source's), with the old `top` below (a
 *    keyed draw); the mask's transparent pixels keep their words.
 */
#include <string.h>

#include "host.h"
#include "prov.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define ROP_SRCCOPY 0x00CC0020u
#define ROP_SRCAND 0x008800C6u
#define ROP_SRCINVERT 0x00660046u
#define CLR_INVALID 0xFFFFFFFFu

/* ---- target helpers --------------------------------------------------------------------------- */

static void grow(W16Rect *acc, int *set, int x, int y, int w, int h)
{
    W16Rect r;
    r.l = (int16_t)x;
    r.t = (int16_t)y;
    r.r = (int16_t)(x + w);
    r.b = (int16_t)(y + h);
    if (!*set) {
        *acc = r;
        *set = 1;
        return;
    }
    if (r.l < acc->l) {
        acc->l = r.l;
    }
    if (r.t < acc->t) {
        acc->t = r.t;
    }
    if (r.r > acc->r) {
        acc->r = r.r;
    }
    if (r.b > acc->b) {
        acc->b = r.b;
    }
}

/* ---- the DC-free rasterisers (extension M, ext-d1-draft-D.md 17 A-3b) ------------------------------
 * The brush and pen are resolved against the DC first (w16_paint_brush, pen_value); the drawing
 * itself reads only the target's surface, origin and clip.  The API functions below and the
 * observer's w16q_draw_on (w16_obs.c, a caller surface without a DC) draw through the same code. */

void w16_paint_brush(W16Paint *p, const W16Dc *dc, const W16Obj *br, int mono)
{
    int i;
    if (br->u.brush.style == W16_BS_NULL) {
        p->style = W16_PAINT_NULL;
        return;
    }
    if (br->u.brush.style == W16_BS_SOLID) {
        p->style = W16_PAINT_SOLID;
        p->v = mono ? w16_color_mono(dc, br->u.brush.color) : w16_color_phys(dc, br->u.brush.color);
        return;
    }
    p->style = W16_PAINT_PATTERN;
    for (i = 0; i < 64; i++) {
        uint8_t v = br->u.brush.pat[i];
        if (br->u.brush.mono) {
            uint32_t c = v ? dc->bk_color : dc->text_color;
            p->pat[i] = mono ? w16_color_mono(dc, c) : w16_color_phys(dc, c);
        } else {
            p->pat[i] = mono ? w16_phys_mono(v) : v;
        }
    }
}

/* MODERN-11b: the provenance of a paint's pixels.  A solid paint is MATERIAL(index); so is a pattern whose
 * 64 values are one index, the 8 x 8 pattern brush CreateBrushForColorIndex (1098:00B5) makes for every
 * palette entry 10..245 (the game's panel, dialog and box fills through FillRectLogical 11E8:0504 and the
 * like); a pattern of two or more values (a dither) NONE. */
static uint32_t paint_word(const W16Paint *p)
{
    int i;
    if (p->style == W16_PAINT_SOLID) {
        return w16_prov_material(p->v);
    }
    for (i = 1; i < 64; i++) {
        if (p->pat[i] != p->pat[0]) {
            return W16_PROV_NONE;
        }
    }
    return w16_prov_material(p->pat[0]);
}

/* fill surface rectangle r (surface coordinates, already a clip piece) with the paint; a pattern
 * repeats from the target's logical origin */
static void fill_piece(const W16Target *t, const W16Paint *p, const W16Rect *r)
{
    int32_t y;
    if (t->s.prov != NULL) {                  /* MODERN-02a/11b: MATERIAL, a dither NONE */
        w16_prov_fill(&t->s, r, paint_word(p));
    }
    if (p->style == W16_PAINT_SOLID) {
        for (y = r->t; y < r->b; y++) {
            memset(t->s.px + y * t->s.stride + r->l, p->v, (size_t)(r->r - r->l));
        }
        return;
    }
    for (y = r->t; y < r->b; y++) {
        uint32_t py = (uint32_t)(y - t->oy) & 7u;
        int32_t x;
        for (x = r->l; x < r->r; x++) {
            t->s.px[y * t->s.stride + x] = p->pat[8u * py + ((uint32_t)(x - t->ox) & 7u)];
        }
    }
}

/* fill the logical rectangle with the paint through the clip region; returns the changed box */
int w16_rast_fill(const W16Target *t, const W16Paint *p, int32_t l, int32_t tp, int32_t r, int32_t b,
                  W16Rect *changed)
{
    W16Rect want;
    int set = 0;
    int i;
    if (p->style == W16_PAINT_NULL) {
        return 0;
    }
    l += t->ox;
    r += t->ox;
    tp += t->oy;
    b += t->oy;
    if (l < -32768) {
        l = -32768;
    }
    if (tp < -32768) {
        tp = -32768;
    }
    if (r > 32767) {
        r = 32767;
    }
    if (b > 32767) {
        b = 32767;
    }
    want.l = (int16_t)l;
    want.t = (int16_t)tp;
    want.r = (int16_t)r;
    want.b = (int16_t)b;
    for (i = 0; i < t->clip.n; i++) {
        W16Rect piece;
        if (w16_rect_intersect(&piece, &t->clip.r[i], &want)) {
            fill_piece(t, p, &piece);
            grow(changed, &set, piece.l, piece.t, piece.r - piece.l, piece.b - piece.t);
        }
    }
    return set;
}

static void plot(const W16Target *t, int32_t sx, int32_t sy, uint8_t v, W16Rect *changed, int *set)
{
    if (sx < 0 || sy < 0 || sx >= t->s.w || sy >= t->s.h || !rgn_has_point(&t->clip, sx, sy)) {
        return;
    }
    t->s.px[sy * t->s.stride + sx] = v;
    if (t->s.prov != NULL) {                  /* MODERN-02a: a pen pixel is MATERIAL */
        w16_prov_put(&t->s, sx, sy, w16_prov_material(v));
    }
    grow(changed, set, sx, sy, 1, 1);
}

static int pen_value(const W16Target *t, uint8_t *v, int *width)
{
    W16Obj *pen = w16_obj_kind(t->dc->pen, GO_PEN);
    if (pen == NULL || pen->u.pen.style == W16_PS_NULL) {
        return 0;
    }
    *v = t->s.mono ? w16_color_mono(t->dc, pen->u.pen.color) : w16_color_phys(t->dc, pen->u.pen.color);
    *width = pen->u.pen.width < 1 ? 1 : pen->u.pen.width;
    return 1;
}

/* one line from (x0,y0) to (x1,y1) in logical coordinates, end point omitted */
static void line(const W16Target *t, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t v,
                 int width, W16Rect *changed, int *set)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int32_t dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int32_t sx = x1 > x0 ? 1 : -1;
    int32_t sy = y1 > y0 ? 1 : -1;
    int32_t x = x0;
    int32_t y = y0;
    int32_t err;
    int32_t n;
    int32_t k;
    if (dx >= dy) {
        err = dx / 2;
        n = dx;
    } else {
        err = dy / 2;
        n = dy;
    }
    for (k = 0; k < n; k++) {
        int32_t a;
        int32_t b;
        for (b = 0; b < width; b++) {
            for (a = 0; a < width; a++) {
                plot(t, x + a + t->ox, y + b + t->oy, v, changed, set);
            }
        }
        if (dx >= dy) {
            x += sx;
            err -= dy;
            if (err < 0) {
                y += sy;
                err += dx;
            }
        } else {
            y += sy;
            err -= dx;
            if (err < 0) {
                x += sx;
                err += dy;
            }
        }
    }
}

int w16_rast_line(const W16Target *t, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t v,
                  int width, W16Rect *changed)
{
    int set = 0;
    line(t, x0, y0, x1, y1, v, width < 1 ? 1 : width, changed, &set);
    return set;
}

/* FrameRect's 1-pixel frame inside r (logical), empty r drawing nothing; returns the changed box */
int w16_rast_frame(const W16Target *t, const W16Paint *p, const W16Rect *r, W16Rect *changed)
{
    W16Rect c;
    int any = 0;
    if (r->l >= r->r || r->t >= r->b) {
        return 0;
    }
    if (w16_rast_fill(t, p, r->l, r->t, r->r, r->t + 1, &c)) {
        *changed = c;
        any = 1;
    }
    if (w16_rast_fill(t, p, r->l, r->b - 1, r->r, r->b, &c)) {
        if (any) {
            grow(changed, &any, c.l, c.t, c.r - c.l, c.b - c.t);
        } else {
            *changed = c;
            any = 1;
        }
    }
    if (w16_rast_fill(t, p, r->l, r->t, r->l + 1, r->b, &c)) {
        if (any) {
            grow(changed, &any, c.l, c.t, c.r - c.l, c.b - c.t);
        } else {
            *changed = c;
            any = 1;
        }
    }
    if (w16_rast_fill(t, p, r->r - 1, r->t, r->r, r->b, &c)) {
        if (any) {
            grow(changed, &any, c.l, c.t, c.r - c.l, c.b - c.t);
        } else {
            *changed = c;
            any = 1;
        }
    }
    return any;
}

/* ---- API ----------------------------------------------------------------------------------------- */

int16_t w16_FillRect(uint16_t hdc, vptr_t lprc, uint16_t hbr)
{
    W16Target t;
    W16Rect r;
    W16Rect changed;
    W16Paint paint;
    int did;
    W16Obj *br = w16_obj_kind(hbr, GO_BRUSH);
    if (br == NULL || w16_dc_target(hdc, &t) != 0) {
        return 0;
    }
    w16_rect_read(lprc, &r);
    w16_paint_brush(&paint, t.dc, br, t.s.mono);
    did = w16_rast_fill(&t, &paint, r.l, r.t, r.r, r.b, &changed);
    if (did) {
        w16_target_done(&t, &changed);
    }
#if CIV_OBSERVER
    {
        ObsDraw o;
        w16_obs_draw_init(&o, OBS_OP_FILLRECT, hdc, &t, did ? &changed : NULL);
        o.rect = r;
        o.hbrush = hbr;                       /* the brush argument, not the DC's */
        W16_OBS_DRAW(&o);
    }
#endif
    return 1;
}

int16_t w16_FrameRect(uint16_t hdc, vptr_t lprc, uint16_t hbr)
{
    W16Target t;
    W16Rect r;
    W16Rect changed;
    W16Paint paint;
    int any;
    W16Obj *br = w16_obj_kind(hbr, GO_BRUSH);
    if (br == NULL || w16_dc_target(hdc, &t) != 0) {
        return 0;
    }
    w16_rect_read(lprc, &r);
    w16_paint_brush(&paint, t.dc, br, t.s.mono);
    any = w16_rast_frame(&t, &paint, &r, &changed);   /* an empty rectangle draws nothing */
    if (any) {
        w16_target_done(&t, &changed);
    }
#if CIV_OBSERVER
    {
        ObsDraw o;
        w16_obs_draw_init(&o, OBS_OP_FRAMERECT, hdc, &t, any ? &changed : NULL);
        o.rect = r;
        o.hbrush = hbr;                       /* the brush argument, not the DC's */
        W16_OBS_DRAW(&o);
    }
#endif
    return 1;
}

int16_t w16_LineTo(uint16_t hdc, int16_t nXEnd, int16_t nYEnd)
{
    W16Target t;
    W16Rect changed;
    int set = 0;
    uint8_t v;
    int width;
#if CIV_OBSERVER
    W16Rect from;
#endif
    if (w16_dc_target(hdc, &t) != 0) {
        return 0;
    }
#if CIV_OBSERVER
    from.l = t.dc->cur_x;
    from.t = t.dc->cur_y;
#endif
    if (pen_value(&t, &v, &width)) {
        line(&t, t.dc->cur_x, t.dc->cur_y, nXEnd, nYEnd, v, width, &changed, &set);
    }
    t.dc->cur_x = nXEnd;
    t.dc->cur_y = nYEnd;
    if (set) {
        w16_target_done(&t, &changed);
    }
#if CIV_OBSERVER
    {
        ObsDraw o;
        w16_obs_draw_init(&o, OBS_OP_LINE, hdc, &t, set ? &changed : NULL);
        o.rect.l = from.l;                    /* the line from the previous current position */
        o.rect.t = from.t;
        o.rect.r = nXEnd;
        o.rect.b = nYEnd;
        o.x = nXEnd;
        o.y = nYEnd;
        W16_OBS_DRAW(&o);
    }
#endif
    return 1;
}

int16_t w16_Polyline(uint16_t hdc, vptr_t lppt, int16_t cPoints)
{
    W16Target t;
    W16Rect changed;
    int set = 0;
    uint8_t v;
    int width;
    int16_t i;
    if (w16_dc_target(hdc, &t) != 0 || cPoints < 2) {
        return 0;
    }
    if (pen_value(&t, &v, &width)) {
        for (i = 1; i < cPoints; i++) {
            int32_t x0 = mem_rds16(fp_add(lppt, 4u * (uint32_t)(i - 1)));
            int32_t y0 = mem_rds16(fp_add(lppt, 4u * (uint32_t)(i - 1) + 2u));
            int32_t x1 = mem_rds16(fp_add(lppt, 4u * (uint32_t)i));
            int32_t y1 = mem_rds16(fp_add(lppt, 4u * (uint32_t)i + 2u));
            line(&t, x0, y0, x1, y1, v, width, &changed, &set);
        }
    }
    if (set) {
        w16_target_done(&t, &changed);
    }
#if CIV_OBSERVER
    {
        /* a host copy of the first OBS_PTS_MAX points, read without a fault (w16q_rd16) */
        int16_t pts[2 * OBS_PTS_MAX];
        ObsDraw o;
        int16_t n = cPoints < (int16_t)OBS_PTS_MAX ? cPoints : (int16_t)OBS_PTS_MAX;
        for (i = 0; i < n; i++) {
            pts[2 * i] = vm_s16(w16q_rd16(fp_add(lppt, 4u * (uint32_t)i), NULL));
            pts[2 * i + 1] = vm_s16(w16q_rd16(fp_add(lppt, 4u * (uint32_t)i + 2u), NULL));
        }
        w16_obs_draw_init(&o, OBS_OP_POLYLINE, hdc, &t, set ? &changed : NULL);
        o.pts = pts;
        o.npts = (uint16_t)n;
        W16_OBS_DRAW(&o);
    }
#endif
    return 1;
}

#define POLY_MAX 64

int16_t w16_Polygon(uint16_t hdc, vptr_t lppt, int16_t cPoints)
{
    W16Target t;
    W16Rect changed;
    int set = 0;
    int32_t px[POLY_MAX];
    int32_t py[POLY_MAX];
    int n;
    int i;
    int32_t ymin;
    int32_t ymax;
    W16Obj *br;
    uint8_t v;
    int width;
    if (w16_dc_target(hdc, &t) != 0 || cPoints < 2) {
        return 0;
    }
    if (cPoints > POLY_MAX) {
        host_log("w16: Polygon with more than 64 points refused");
        return 0;
    }
    n = cPoints;
    for (i = 0; i < n; i++) {
        px[i] = mem_rds16(fp_add(lppt, 4u * (uint32_t)i));
        py[i] = mem_rds16(fp_add(lppt, 4u * (uint32_t)i + 2u));
    }
    ymin = py[0];
    ymax = py[0];
    for (i = 1; i < n; i++) {
        if (py[i] < ymin) {
            ymin = py[i];
        }
        if (py[i] > ymax) {
            ymax = py[i];
        }
    }
    br = w16_obj_kind(t.dc->brush, GO_BRUSH);
    if (br != NULL && br->u.brush.style != W16_BS_NULL) {
        W16Paint paint;
        int32_t y;
        w16_paint_brush(&paint, t.dc, br, t.s.mono);
        for (y = ymin; y < ymax; y++) {
            /* crossings of the scanline through pixel centres y + 0.5 (scaled by 2) */
            int32_t xs[POLY_MAX];
            int dir[POLY_MAX];
            int nx = 0;
            int32_t yc2 = 2 * y + 1;
            int a;
            for (i = 0; i < n; i++) {
                int j = (i + 1) % n;
                int32_t y0 = 2 * py[i];
                int32_t y1 = 2 * py[j];
                if ((y0 <= yc2 && y1 > yc2) || (y1 <= yc2 && y0 > yc2)) {
                    /* the crossing X (scaled by 2) is 2 x0 + num / den; store the first pixel
                     * whose centre 2x + 1 is at or right of it: ceil((X - 1) / 2), exactly */
                    int64_t num = (int64_t)(2 * (px[j] - px[i])) * (yc2 - y0);
                    int64_t den = (int64_t)(y1 - y0);
                    int64_t a2;
                    int64_t b2;
                    int64_t q;
                    if (den < 0) {
                        num = -num;
                        den = -den;
                    }
                    a2 = den * (2 * (int64_t)px[i] - 1) + num;
                    b2 = 2 * den;
                    q = a2 / b2;
                    if (a2 % b2 != 0 && a2 > 0) {
                        q++;
                    }
                    xs[nx] = (int32_t)q;
                    dir[nx] = y1 > y0 ? 1 : -1;
                    nx++;
                }
            }
            /* sort the crossings by x (insertion sort) */
            for (a = 1; a < nx; a++) {
                int32_t kx = xs[a];
                int kd = dir[a];
                int b = a - 1;
                while (b >= 0 && xs[b] > kx) {
                    xs[b + 1] = xs[b];
                    dir[b + 1] = dir[b];
                    b--;
                }
                xs[b + 1] = kx;
                dir[b + 1] = kd;
            }
            {
                int wind = 0;
                for (a = 0; a + 1 < nx; a++) {
                    int inside;
                    wind += dir[a];
                    inside = (t.dc->poly_mode == 2) ? (wind != 0) : ((a & 1) == 0);
                    if (inside) {
                        /* pixels xs[a] <= x < xs[a+1]: centres on or right of the left
                         * crossing and left of the right one (top-left rule) */
                        int32_t xa = xs[a];
                        int32_t xb = xs[a + 1];
                        W16Rect c;
                        if (xb > xa && w16_rast_fill(&t, &paint, xa, y, xb, y + 1, &c)) {
                            grow(&changed, &set, c.l, c.t, c.r - c.l, c.b - c.t);
                        }
                    }
                }
            }
        }
    }
    if (pen_value(&t, &v, &width)) {
        for (i = 0; i < n; i++) {
            int j = (i + 1) % n;
            line(&t, px[i], py[i], px[j], py[j], v, width, &changed, &set);
        }
    }
    if (set) {
        w16_target_done(&t, &changed);
    }
#if CIV_OBSERVER
    {
        int16_t pts[2 * POLY_MAX];
        ObsDraw o;
        for (i = 0; i < n; i++) {
            pts[2 * i] = (int16_t)px[i];
            pts[2 * i + 1] = (int16_t)py[i];
        }
        w16_obs_draw_init(&o, OBS_OP_POLYGON, hdc, &t, set ? &changed : NULL);
        o.pts = pts;
        o.npts = (uint16_t)n;
        W16_OBS_DRAW(&o);
    }
#endif
    return 1;
}

uint32_t w16_SetPixel(uint16_t hdc, int16_t nXPos, int16_t nYPos, uint32_t clrref)
{
    W16Target t;
    int32_t sx;
    int32_t sy;
    uint8_t v;
    W16Rect changed;
    if (w16_dc_target(hdc, &t) != 0) {
        return CLR_INVALID;
    }
    sx = nXPos + t.ox;
    sy = nYPos + t.oy;
    if (sx < 0 || sy < 0 || sx >= t.s.w || sy >= t.s.h || !rgn_has_point(&t.clip, sx, sy)) {
        return CLR_INVALID;
    }
    changed.l = (int16_t)sx;
    changed.t = (int16_t)sy;
    changed.r = (int16_t)(sx + 1);
    changed.b = (int16_t)(sy + 1);
    if (t.s.mono) {
        v = w16_color_mono(t.dc, clrref);
        t.s.px[sy * t.s.stride + sx] = v;
#if CIV_OBSERVER
        {
            ObsDraw o;
            w16_obs_draw_init(&o, OBS_OP_SETPIXEL, hdc, &t, &changed);
            o.x = nXPos;
            o.y = nYPos;
            o.rop = clrref;                   /* the colour asked for */
            W16_OBS_DRAW(&o);
        }
#endif
        return v ? 0x00FFFFFFu : 0u;
    }
    v = w16_color_phys(t.dc, clrref);
    t.s.px[sy * t.s.stride + sx] = v;
    if (t.s.prov != NULL) {                   /* MODERN-02a */
        w16_prov_put(&t.s, sx, sy, w16_prov_material(v));
    }
    w16_target_done(&t, &changed);
#if CIV_OBSERVER
    {
        ObsDraw o;
        w16_obs_draw_init(&o, OBS_OP_SETPIXEL, hdc, &t, &changed);
        o.x = nXPos;
        o.y = nYPos;
        o.rop = clrref;                       /* the colour asked for */
        W16_OBS_DRAW(&o);
    }
#endif
    return w16_phys_rgb(v);
}

uint32_t w16_GetPixel(uint16_t hdc, int16_t nXPos, int16_t nYPos)
{
    W16Target t;
    int32_t sx;
    int32_t sy;
    uint8_t v;
    if (w16_dc_target(hdc, &t) != 0) {
        return CLR_INVALID;
    }
    sx = nXPos + t.ox;
    sy = nYPos + t.oy;
    if (sx < 0 || sy < 0 || sx >= t.s.w || sy >= t.s.h || !rgn_has_point(&t.clip, sx, sy)) {
        return CLR_INVALID;
    }
    v = t.s.px[sy * t.s.stride + sx];
    if (t.s.mono) {
        return v ? 0x00FFFFFFu : 0u;
    }
    return w16_phys_rgb(v);
}

#if CIV_OBSERVER
/* the OBS_OP_BITBLT event of a completed BitBlt (draft A 3.3) */
static void obs_bitblt(uint16_t hdcDest, const W16Target *d, const W16Target *s, int16_t nXDest,
                       int16_t nYDest, int16_t nWidth, int16_t nHeight, uint16_t hdcSrc,
                       int16_t nXSrc, int16_t nYSrc, uint32_t dwRop, const W16Rect *changed)
{
    ObsDraw o;
    int32_t r = (int32_t)nXDest + nWidth;
    int32_t b = (int32_t)nYDest + nHeight;
    w16_obs_draw_init(&o, OBS_OP_BITBLT, hdcDest, d, changed);
    o.rect.l = nXDest;
    o.rect.t = nYDest;
    o.rect.r = (int16_t)(r > 32767 ? 32767 : r);
    o.rect.b = (int16_t)(b > 32767 ? 32767 : b);
    o.src_hdc = hdcSrc;
    o.src_screen = s->screen ? 1u : 0u;
    o.src_hbmp = (s->dc != NULL && s->dc->kind == DCK_MEMORY) ? s->dc->bitmap : 0u;
    o.sx = nXSrc;
    o.sy = nYSrc;
    o.rop = dwRop;
    W16_OBS_DRAW(&o);
}
#endif

/* MODERN-11b: the last BitBlt when it was a SRCAND of a monochrome mask onto a colour target with a store (the
 * masked transparent draw's middle step: XOR image, AND mask, XOR image; Superimpose 1030:925B), else valid 0 */
static struct {
    int valid;
    uint16_t hdc;
    int16_t x, y, w, h;
} g_masked;

/* MODERN-37: BitBlt's SRCCOPY between two surfaces of one format (no colour/monochrome conversion) that do not share
 * pixels: the general path's pixels and words below, row by row and without its per-call buffers (that path reads
 * the whole source first, which only matters when the two surfaces are one).  The same pixels and words reach the
 * same places: the source's part on its surface (the general path's `ok`), the destination's clip pieces, its planes
 * created as the general path creates them (for a word other than NONE among the source part's) and the same changed
 * box (every piece, written or not).  At 1:1 a scroll's square copies spent about 10 % of its time in that path. */
static void blt_copy_rows(const W16Target *d, const W16Target *s, int16_t nXDest, int16_t nYDest, int16_t nWidth,
                          int16_t nHeight, int16_t nXSrc, int16_t nYSrc, W16Rect *changed, int *set)
{
    W16ProvStore *dp = d->s.prov;
    const W16ProvStore *sp = s->s.prov;
    int32_t l = nXDest + d->ox;
    int32_t tp = nYDest + d->oy;
    int32_t bx = nXSrc + s->ox;               /* the source x of the rectangle's column 0 */
    int32_t by = nYSrc + s->oy;
    int32_t rx0 = bx < 0 ? -bx : 0;           /* the rectangle's columns and rows with a source pixel */
    int32_t rx1 = s->s.w - bx < nWidth ? s->s.w - bx : nWidth;
    int32_t ry0 = by < 0 ? -by : 0;
    int32_t ry1 = s->s.h - by < nHeight ? s->s.h - by : nHeight;
    int i;
    int32_t x;
    int32_t y;
    if (dp != NULL && sp != NULL && rx0 < rx1 && ry0 < ry1) {
        /* the planes the general path creates: for a word other than NONE among the source part's */
        int any_top = 0;
        int any_below = 0;
        for (y = ry0; y < ry1 && sp->top != NULL && dp->top == NULL && !any_top; y++) {
            const uint32_t *w = sp->top + (size_t)(by + y) * (size_t)s->s.pstride + (size_t)bx;
            for (x = rx0; x < rx1; x++) {
                if (w[x] != W16_PROV_NONE) {
                    any_top = 1;
                    break;
                }
            }
        }
        for (y = ry0; y < ry1 && sp->below != NULL && dp->below == NULL && !any_below; y++) {
            const uint32_t *w = sp->below + (size_t)(by + y) * (size_t)s->s.pstride + (size_t)bx;
            for (x = rx0; x < rx1; x++) {
                if (w[x] != W16_PROV_NONE) {
                    any_below = 1;
                    break;
                }
            }
        }
        if (any_top) {
            (void)w16_prov_store_top(dp);
        }
        if (any_below) {
            (void)w16_prov_store_below(dp);
        }
    }
    for (i = 0; i < d->clip.n; i++) {
        W16Rect want;
        W16Rect piece;
        int32_t xa;
        int32_t xb;
        want.l = (int16_t)(l < -32768 ? -32768 : l);
        want.t = (int16_t)(tp < -32768 ? -32768 : tp);
        want.r = (int16_t)(l + nWidth > 32767 ? 32767 : l + nWidth);
        want.b = (int16_t)(tp + nHeight > 32767 ? 32767 : tp + nHeight);
        if (!w16_rect_intersect(&piece, &d->clip.r[i], &want)) {
            continue;
        }
        xa = piece.l > l + rx0 ? piece.l : l + rx0;
        xb = piece.r < l + rx1 ? piece.r : l + rx1;
        for (y = piece.t; y < piece.b && xa < xb; y++) {
            int32_t ry = y - tp;
            int32_t sx = bx + (xa - l);
            int32_t sy = by + ry;
            size_t n = (size_t)(xb - xa);
            if (ry < ry0 || ry >= ry1) {
                continue;
            }
            memcpy(d->s.px + (size_t)y * (size_t)d->s.stride + (size_t)xa,
                   s->s.px + (size_t)sy * (size_t)s->s.stride + (size_t)sx, n);
            if (dp != NULL) {
                size_t at = (size_t)y * (size_t)d->s.pstride + (size_t)xa;
                size_t from = (size_t)sy * (size_t)s->s.pstride + (size_t)sx;
                if (dp->top != NULL) {
                    if (sp != NULL && sp->top != NULL) {
                        memcpy(dp->top + at, sp->top + from, n * sizeof(uint32_t));
                    } else {
                        memset(dp->top + at, 0, n * sizeof(uint32_t));
                    }
                }
                if (dp->below != NULL) {
                    if (sp != NULL && sp->below != NULL) {
                        memcpy(dp->below + at, sp->below + from, n * sizeof(uint32_t));
                    } else {
                        memset(dp->below + at, 0, n * sizeof(uint32_t));
                    }
                }
            }
        }
        grow(changed, set, piece.l, piece.t, piece.r - piece.l, piece.b - piece.t);
    }
}

int16_t w16_BitBlt(uint16_t hdcDest, int16_t nXDest, int16_t nYDest, int16_t nWidth,
                   int16_t nHeight, uint16_t hdcSrc, int16_t nXSrc, int16_t nYSrc, uint32_t dwRop)
{
    W16Target d;
    W16Target s;
    uint8_t *tmp;
    uint8_t *ok;
    int32_t x;
    int32_t y;
    int i;
    W16Rect changed;
    int set = 0;
    uint8_t s_bk;               /* source background (colour -> mono) */
    uint8_t d_fg;               /* destination text colour (mono -> colour) */
    uint8_t d_bk;
    W16ProvStore *dp;           /* MODERN-02a: the destination's store for SRCCOPY, else NULL */
    int masked = 0;             /* MODERN-11b: the XOR after a masked SRCAND (g_masked) */
    uint32_t *pw = NULL;        /* the source's words: top, below per pixel */
    int any_top = 0;
    int any_below = 0;
    if (dwRop != ROP_SRCCOPY && dwRop != ROP_SRCAND && dwRop != ROP_SRCINVERT) {
        host_log("w16: BitBlt with an unsupported raster operation");
        return 0;
    }
    if (w16_dc_target(hdcDest, &d) != 0 || w16_dc_target(hdcSrc, &s) != 0) {
        return 0;
    }
    if (nWidth <= 0 || nHeight <= 0) {
#if CIV_OBSERVER
        obs_bitblt(hdcDest, &d, &s, nXDest, nYDest, nWidth, nHeight, hdcSrc, nXSrc, nYSrc, dwRop,
                   NULL);
#endif
        return 1;
    }
    masked = dwRop == ROP_SRCINVERT && g_masked.valid && g_masked.hdc == hdcDest && g_masked.x == nXDest &&
             g_masked.y == nYDest && g_masked.w == nWidth && g_masked.h == nHeight && !s.s.mono;
    g_masked.valid = dwRop == ROP_SRCAND && s.s.mono && !d.s.mono && d.s.prov != NULL;
    g_masked.hdc = hdcDest;
    g_masked.x = nXDest;
    g_masked.y = nYDest;
    g_masked.w = nWidth;
    g_masked.h = nHeight;
    if (dwRop == ROP_SRCCOPY && s.s.mono == d.s.mono && s.s.px != d.s.px &&
        (s.s.prov == NULL || s.s.prov != d.s.prov)) {
        blt_copy_rows(&d, &s, nXDest, nYDest, nWidth, nHeight, nXSrc, nYSrc, &changed, &set);   /* MODERN-37 */
        if (set) {
            w16_target_done(&d, &changed);
        }
#if CIV_OBSERVER
        obs_bitblt(hdcDest, &d, &s, nXDest, nYDest, nWidth, nHeight, hdcSrc, nXSrc, nYSrc, dwRop,
                   set ? &changed : NULL);
#endif
        return 1;
    }
    s_bk = w16_color_phys(s.dc, s.dc->bk_color);
    d_fg = d.s.mono ? w16_color_mono(d.dc, d.dc->text_color) : w16_color_phys(d.dc, d.dc->text_color);
    d_bk = d.s.mono ? w16_color_mono(d.dc, d.dc->bk_color) : w16_color_phys(d.dc, d.dc->bk_color);
    tmp = (uint8_t *)host_alloc((size_t)nWidth * (size_t)nHeight);
    ok = (uint8_t *)host_alloc((size_t)nWidth * (size_t)nHeight);
    dp = (dwRop == ROP_SRCCOPY || masked) ? d.s.prov : NULL;
    if (dp != NULL) {
        pw = (uint32_t *)host_alloc(2u * (size_t)nWidth * (size_t)nHeight * sizeof *pw);
    }
    /* read the source completely (converted to the destination's format) */
    for (y = 0; y < nHeight; y++) {
        int32_t sy = nYSrc + y + s.oy;
        for (x = 0; x < nWidth; x++) {
            int32_t sx = nXSrc + x + s.ox;
            uint8_t v;
            if (sx < 0 || sy < 0 || sx >= s.s.w || sy >= s.s.h) {
                continue;
            }
            v = s.s.px[sy * s.s.stride + sx];
            if (s.s.mono && !d.s.mono) {
                v = v ? d_bk : d_fg;
            } else if (!s.s.mono && d.s.mono) {
                v = (uint8_t)(v == s_bk ? 1u : 0u);
            }
            tmp[y * nWidth + x] = v;
            ok[y * nWidth + x] = 1u;
            /* MODERN-02a: the source's words (a monochrome or planeless source: NONE, pw is zero) */
            if (pw != NULL && s.s.prov != NULL) {
                size_t at = (size_t)sy * (size_t)s.s.pstride + (size_t)sx;
                size_t k = 2u * ((size_t)y * (size_t)nWidth + (size_t)x);
                if (s.s.prov->top != NULL && (pw[k] = s.s.prov->top[at]) != W16_PROV_NONE) {
                    any_top = 1;
                }
                if (s.s.prov->below != NULL && (pw[k + 1u] = s.s.prov->below[at]) != W16_PROV_NONE) {
                    any_below = 1;
                }
            }
        }
    }
    if (any_top) {
        (void)w16_prov_store_top(dp);         /* created only for words other than NONE */
    }
    if (any_below || (masked && dp != NULL && dp->top != NULL)) {
        (void)w16_prov_store_below(dp);       /* a masked draw keeps the old top below */
    }
    /* write through the destination clip */
    for (i = 0; i < d.clip.n; i++) {
        W16Rect want;
        W16Rect piece;
        int32_t l = nXDest + d.ox;
        int32_t tp = nYDest + d.oy;
        want.l = (int16_t)(l < -32768 ? -32768 : l);
        want.t = (int16_t)(tp < -32768 ? -32768 : tp);
        want.r = (int16_t)(l + nWidth > 32767 ? 32767 : l + nWidth);
        want.b = (int16_t)(tp + nHeight > 32767 ? 32767 : tp + nHeight);
        if (!w16_rect_intersect(&piece, &d.clip.r[i], &want)) {
            continue;
        }
        for (y = piece.t; y < piece.b; y++) {
            for (x = piece.l; x < piece.r; x++) {
                int32_t k = (y - tp) * nWidth + (x - l);
                uint8_t *p = d.s.px + y * d.s.stride + x;
                if (!ok[k]) {
                    continue;
                }
                if (dwRop == ROP_SRCCOPY) {
                    *p = tmp[k];
                    if (dp != NULL) {
                        size_t at = (size_t)y * (size_t)d.s.pstride + (size_t)x;
                        if (dp->top != NULL) {
                            dp->top[at] = pw[2 * k];
                        }
                        if (dp->below != NULL) {
                            dp->below[at] = pw[2 * k + 1];
                        }
                    }
                } else if (dwRop == ROP_SRCAND) {
                    *p = (uint8_t)(*p & tmp[k]);
                } else {
                    if (dp != NULL && *p == 0u) {
                        /* MODERN-11b: the mask cleared it, so the pixel is now the source's: a keyed draw */
                        size_t at = (size_t)y * (size_t)d.s.pstride + (size_t)x;
                        uint32_t old = dp->top != NULL ? dp->top[at] : W16_PROV_NONE;
                        if (dp->top != NULL) {
                            dp->top[at] = pw[2 * k];
                        }
                        if (dp->below != NULL) {
                            dp->below[at] = old;
                        }
                    }
                    *p = (uint8_t)(*p ^ tmp[k]);
                }
            }
        }
        grow(&changed, &set, piece.l, piece.t, piece.r - piece.l, piece.b - piece.t);
    }
    host_free(tmp);
    host_free(ok);
    host_free(pw);
    if (set) {
        w16_target_done(&d, &changed);
    }
#if CIV_OBSERVER
    obs_bitblt(hdcDest, &d, &s, nXDest, nYDest, nWidth, nHeight, hdcSrc, nXSrc, nYSrc, dwRop,
               set ? &changed : NULL);
#endif
    return 1;
}
