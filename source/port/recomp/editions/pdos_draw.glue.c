/*
 * pdos_draw.glue.c - the DOS graphics driver's drawing for civ64's surfaces (pdos_draw.h; extension D4a).  This is
 * civ64's own part: the surfaces, the PC-98's double resolution, the EGA's rules, the marks of what changed.  The line's
 * clipping and its two drivers' pixel runs, and the order of the dissolve, are recompiled from the builder's own
 * CIV.EXE, MGRAPHIC.EXE and EGRAPHIC.EXE (recomp/editions16.py; pdos_draw.spec.py names the routines).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_common.h"
#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_p98st.h"
#include "pdos_pal.h"
#include "../../recomp/editions/pdos_rc.h"

#ifdef CIV_NO_EDITION
/* without the DOS edition nothing of its profile is ever drawn: the routines end at once */
static int rc_clip(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_line(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_line_ega(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_dissolve(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
/* These routines run inside other recompiled routines' calls: a memory of their own, so that nothing of an outer run is
 * touched.  They call nothing that runs another of them. */
static uint8_t g_draw_mem[DOSC_MEM];

static void draw_cpu(DosCpu *c, DosHook hook, void *ctx)
{
    pdos_rc_cpu(c, NULL, hook, ctx);
    c->mem = g_draw_mem;
}

/*@RECOMP*/
/* ---- pixel access ------------------------------------------------------------------------------- */
/* rowtab[y] = 320 y, G:0000:17D6 (200 words in the file); a row past 199 reads other driver data in
 * DOS, which the model does not have: the arithmetic continues modulo 65536 */
static uint16_t row_off(int32_t ay)
{
    return (uint16_t)((uint32_t)(uint16_t)ay * 320u);
}

/* port coordinates to the absolute coordinates of its surface's DOS grid: the origin is added in
 * 16 bits on a k = 1 port; a k = 2 port keeps its origin in surface pixels (pdos_mach.h) */
static void absxy(const PdosPort *p, int32_t x, int32_t y, int32_t *ax, int32_t *ay)
{
    if (p->k == 2u) {
        *ax = (int16_t)(uint16_t)x;
        *ay = (int16_t)(uint16_t)y;
    } else {
        *ax = (int16_t)(uint16_t)(x + p->ox);
        *ay = (int16_t)(uint16_t)(y + p->oy);
    }
}

static uint8_t apply_op(uint8_t old, uint8_t v, int op)
{
    switch (op) {
    case PDOS_OP_AND:
        return (uint8_t)(old & v);
    case PDOS_OP_OR:
        return (uint8_t)(old | v);
    case PDOS_OP_XOR:
        return (uint8_t)(old ^ v);
    default:
        return v;
    }
}

/* the byte at DOS grid (ax, ay) of a k = 1 surface: a DOS page by the 16-bit offset (a byte of
 * the segment past the 64000 of the page is not ours), else by coordinates; NULL: dropped */
static uint8_t *loc1(const PdosSurf *s, int32_t ax, int32_t ay)
{
    if (s->page != 0u) {
        uint32_t off = (uint16_t)(row_off(ay) + (uint16_t)ax);
        return off < PDOS_PAGE_BYTES ? s->px + off : NULL;
    }
    if (ax < 0 || ay < 0 || ax >= s->w || ay >= s->h) {
        return NULL;
    }
    return s->px + (size_t)ay * (size_t)s->stride + (size_t)ax;
}

/* MODERN-37: present_rect_union of (l, t, r, b) written out here, a call per pixel fewer (frame.c: an empty rectangle
 * leaves bb, an empty bb becomes it, else the bounding box) */
static void bb_add(PresentRect *bb, int32_t l, int32_t t, int32_t r, int32_t b)
{
    if (bb == NULL || r <= l || b <= t) {
        return;
    }
    if (bb->r <= bb->l || bb->b <= bb->t) {
        bb->l = l;
        bb->t = t;
        bb->r = r;
        bb->b = b;
        return;
    }
    if (l < bb->l) {
        bb->l = l;
    }
    if (t < bb->t) {
        bb->t = t;
    }
    if (r > bb->r) {
        bb->r = r;
    }
    if (b > bb->b) {
        bb->b = b;
    }
}

static void bb_ptr(PresentRect *bb, const PdosSurf *s, const uint8_t *q)
{
    size_t off = (size_t)(q - s->px);
    int32_t sx = (int32_t)(off % (size_t)s->stride);
    int32_t sy = (int32_t)(off / (size_t)s->stride);
    bb_add(bb, sx, sy, sx + 1, sy + 1);
}

/* MODERN-37: bb_ptr of loc1(s, ax, ay)'s byte q without its division where the offset's column and row are (ax, ay):
 * a page's byte of 0 <= ax < 320, 0 <= ay < 200 lies at 320 ay + ax (no 16-bit wrap), and another surface's at
 * stride ay + ax with 0 <= ax < w (loc1) */
static void bb_at(PresentRect *bb, const PdosSurf *s, const uint8_t *q, int32_t ax, int32_t ay)
{
    if (s->page != 0u ? s->stride == PDOS_SCR_W && ax >= 0 && ax < PDOS_SCR_W && ay >= 0 && ay < PDOS_SCR_H
                      : s->w <= s->stride) {
        bb_add(bb, ax, ay, ax + 1, ay + 1);
    } else {
        bb_ptr(bb, s, q);
    }
}

/* OPT-GFX-PC98-03: a page of the PC-98 driver's machine (NGRAPHIC writes four planes: colour bits 0..3) */
static int p98_surf(const PdosSurf *s)
{
    return s->k == 2u && s->mach != NULL && s->mach->p98 != 0u;
}

/* OPT-GFX-PC98-03: one surface pixel of a k = 2 surface (a full-resolution copy or sprite), plainly stored */
static void wr_sub(PdosSurf *s, int32_t sx, int32_t sy, uint8_t v, PresentRect *bb)
{
    if (sx < 0 || sy < 0 || sx >= s->w || sy >= s->h) {
        pdos_diag_note(PDOS_DIAG_OOB);
        return;
    }
    if (p98_surf(s)) {
        v = (uint8_t)(v & 0x0Fu);
    }
    s->px[(size_t)sy * (size_t)s->stride + (size_t)sx] = v;
    bb_add(bb, sx, sy, sx + 1, sy + 1);
}

static uint8_t rd_sub(const PdosSurf *s, int32_t sx, int32_t sy)
{
    if (sx < 0 || sy < 0 || sx >= s->w || sy >= s->h) {
        pdos_diag_note(PDOS_DIAG_OOB);
        return 0u;
    }
    return s->px[(size_t)sy * (size_t)s->stride + (size_t)sx];
}

/* writes one DOS pixel at grid (ax, ay) */
static void wr_abs(const PdosPort *p, int32_t ax, int32_t ay, uint8_t v, int op, PresentRect *bb)
{
    PdosSurf *s = p->s;
    if (p->k == 2u) {
        int32_t bx = p->ox + 2 * ax;
        int32_t by = p->oy + 2 * ay;
        int any = 0;
        int i;
        if (p98_surf(s)) {
            v = (uint8_t)(v & 0x0Fu);
        }
        if (bx >= 0 && by >= 0 && bx + 1 < s->w && by + 1 < s->h) {   /* MODERN-37: the block wholly on the surface */
            uint8_t *q = s->px + (size_t)by * (size_t)s->stride + (size_t)bx;
            q[0] = apply_op(q[0], v, op);
            q[1] = apply_op(q[1], v, op);
            q += s->stride;
            q[0] = apply_op(q[0], v, op);
            q[1] = apply_op(q[1], v, op);
            bb_add(bb, bx, by, bx + 2, by + 2);
            return;
        }
        for (i = 0; i < 4; i++) {
            int32_t sx = bx + (i & 1);
            int32_t sy = by + (i >> 1);
            if (sx >= 0 && sy >= 0 && sx < s->w && sy < s->h) {
                uint8_t *q = s->px + (size_t)sy * (size_t)s->stride + (size_t)sx;
                *q = apply_op(*q, v, op);
                any = 1;
            }
        }
        if (any) {
            bb_add(bb, bx, by, bx + 2, by + 2);
        } else {
            pdos_diag_note(PDOS_DIAG_OOB);
        }
        return;
    }
    {
        uint8_t *q = loc1(s, ax, ay);
        if (q == NULL) {
            pdos_diag_note(PDOS_DIAG_OOB);
            return;
        }
        if (pdos_surf_ega(s) != NULL) {
            v = pdos_ega_plain(v);   /* EGA: set/reset, colour compare and write mode 2 take bits 0..3 (EGA-DRIVER 2.5) */
        }
        *q = apply_op(*q, v, op);
        bb_at(bb, s, q, ax, ay);
    }
}

static uint8_t rd_abs(const PdosPort *p, int32_t ax, int32_t ay)
{
    const PdosSurf *s = p->s;
    int32_t sx = ax;
    int32_t sy = ay;
    if (p->k == 2u) {
        sx = p->ox + 2 * ax;
        sy = p->oy + 2 * ay;
        if (sx < 0 || sy < 0 || sx >= s->w || sy >= s->h) {
            pdos_diag_note(PDOS_DIAG_OOB);
            return 0u;
        }
        return s->px[(size_t)sy * (size_t)s->stride + (size_t)sx];
    }
    {
        const uint8_t *q = loc1(s, ax, ay);
        if (q == NULL) {
            pdos_diag_note(PDOS_DIAG_OOB);
            return 0u;
        }
        return *q;
    }
}

static void finish(PdosPort *p, const PresentRect *bb)
{
    if (!present_rect_empty(bb)) {
        pdos_surf_dirty(p->s, bb->l, bb->t, bb->r, bb->b);
    }
}

uint8_t pdos_get(const PdosPort *p, int32_t x, int32_t y)
{
    int32_t ax;
    int32_t ay;
    absxy(p, x, y, &ax, &ay);
    return rd_abs(p, ax, ay);
}

void pdos_put(PdosPort *p, int32_t x, int32_t y, uint8_t v, int op, PresentRect *bb)
{
    int32_t ax;
    int32_t ay;
    absxy(p, x, y, &ax, &ay);
    wr_abs(p, ax, ay, v, op, bb);
}

/* MODERN-40: a k = 2 port's row whose 2 x 2 blocks all lie on the surface and whose DOS coordinates need no 16-bit
 * wrap (absxy), or a k = 1 port's row on a surface without EGA whose bytes lie by coordinates (loc1) with no wrap,
 * written here as wr_abs writes each of its pixels with PDOS_OP_STORE: the same bytes, the union of the same boxes
 * (bb_add, bb_at), no diagnostic (every pixel on the surface); any other row pixel by pixel */
void pdos_put_row(PdosPort *p, int32_t x, int32_t y, const uint8_t *v, int32_t n, PresentRect *bb)
{
    PdosSurf *s = p->s;
    int32_t i;
    if (n <= 0) {
        return;
    }
    if (p->k == 2u) {
        int32_t bx = (int32_t)p->ox + 2 * x;
        int32_t by = (int32_t)p->oy + 2 * y;
        if (x >= INT16_MIN && x + n - 1 <= INT16_MAX && y >= INT16_MIN && y <= INT16_MAX && bx >= 0 && by >= 0 &&
            bx + 2 * n - 1 < s->w && by + 1 < s->h) {
            uint8_t *q0 = s->px + (size_t)by * (size_t)s->stride + (size_t)bx;
            uint8_t *q1 = q0 + s->stride;
            uint8_t m = p98_surf(s) ? 0x0Fu : 0xFFu;
            for (i = 0; i < n; i++) {
                uint8_t c = (uint8_t)(v[i] & m);
                q0[2 * i] = c;
                q0[2 * i + 1] = c;
                q1[2 * i] = c;
                q1[2 * i + 1] = c;
            }
            bb_add(bb, bx, by, bx + 2 * n, by + 2);
            return;
        }
    } else if (pdos_surf_ega(s) == NULL) {
        int32_t ax;
        int32_t ay;
        absxy(p, x, y, &ax, &ay);
        /* x + i + ox in 16 bits is ax + i along the row when ax >= 0 and ax + n - 1 <= INT16_MAX */
        if (ax >= 0 && ay >= 0 && ax + n - 1 <= INT16_MAX &&
            (s->page != 0u ? s->stride == PDOS_SCR_W && ax + n <= PDOS_SCR_W && ay < PDOS_SCR_H
                           : s->w <= s->stride && ax + n <= s->w && ay < s->h)) {
            memcpy(s->px + (size_t)ay * (size_t)s->stride + (size_t)ax, v, (size_t)n);
            bb_add(bb, ax, ay, ax + n, ay + 1);
            return;
        }
    }
    for (i = 0; i < n; i++) {
        pdos_put(p, x + i, y, v[i], PDOS_OP_STORE, bb);
    }
}

/* ---- G#2 GrabSprite G:0000:0B85 ------------------------------------------------------------------ */
void pdos_grab(const PdosSurf *s, int16_t x, int16_t y, int16_t w, int16_t h, PdosShapeBuf *out)
{
    int32_t r;
    int32_t c;
    memset(out, 0, sizeof *out);
    if (w <= 0 || h <= 0) {
        return;
    }
    if (s->k == 2u) {                          /* OPT-GFX-PC98-03: the 2w x 2h pixels of a PC-98 page */
        int32_t w2 = 2 * (int32_t)w;
        out->own = (uint8_t *)host_alloc((size_t)w2 * (size_t)(2 * h));
        out->sh.w = (uint16_t)w;
        out->sh.h = (uint16_t)h;
        out->sh.k = 2u;
        out->sh.px = out->own;
        for (r = 0; r < 2 * h; r++) {
            for (c = 0; c < w2; c++) {
                out->own[(size_t)r * (size_t)w2 + (size_t)c] = rd_sub(s, 2 * (int32_t)x + c, 2 * (int32_t)y + r);
            }
        }
        return;
    }
    out->own = (uint8_t *)host_alloc((size_t)w * (size_t)h);
    out->sh.w = (uint16_t)w;
    out->sh.h = (uint16_t)h;
    out->sh.px = out->own;
    for (r = 0; r < h; r++) {
        for (c = 0; c < w; c++) {
            const uint8_t *q = loc1(s, (int32_t)x + c, (int32_t)y + r);
            if (q == NULL) {
                pdos_diag_note(PDOS_DIAG_OOB);
            }
            out->own[(size_t)r * (size_t)w + (size_t)c] = q != NULL ? *q : 0u;
        }
    }
}

void pdos_shapebuf_free(PdosShapeBuf *b)
{
    if (b->own != NULL) {
        host_free(b->own);
    }
    memset(b, 0, sizeof *b);
}

/* ---- G#3 RecolourRect G:0000:009A ----------------------------------------------------------------- */
void pdos_recolour(PdosPort *p, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t old, uint8_t nw)
{
    int32_t ax;
    int32_t ay;
    uint32_t rows = h == 0u ? 65536u : h;     /* dec bp; jne: a zero count runs 65536 times */
    uint32_t cols = w == 0u ? 65536u : w;     /* loop: cx = 0 runs 65536 times */
    uint32_t r;
    uint32_t c;
    uint32_t passes = 0u;
    PresentRect bb;
    memset(&bb, 0, sizeof bb);
    absxy(p, x, y, &ax, &ay);
    if (pdos_surf_ega(p->s) != NULL) {
        old = pdos_ega_plain(old);             /* E#3: colour compare with old's bits 0..3 (read mode 1) */
    }
    if (p->k == 2u && p->s->k == 2u) {         /* OPT-GFX-PC98-03: every pixel of a full-resolution surface */
        if (p98_surf(p->s)) {
            old = (uint8_t)(old & 0x0Fu);
        }
        for (r = 0u; r < 2u * rows; r++) {
            for (c = 0u; c < 2u * cols; c++) {
                int32_t sx = p->ox + 2 * ax + (int32_t)c;
                int32_t sy = p->oy + 2 * ay + (int32_t)r;
                if (++passes > PDOS_LOOP_CAP) {
                    pdos_diag_note(PDOS_DIAG_LOOP_CAP);
                    finish(p, &bb);
                    return;
                }
                if (rd_sub(p->s, sx, sy) == old) {
                    wr_sub(p->s, sx, sy, nw, &bb);
                }
            }
        }
        finish(p, &bb);
        return;
    }
    for (r = 0u; r < rows; r++) {
        for (c = 0u; c < cols; c++) {
            if (++passes > PDOS_LOOP_CAP) {
                pdos_diag_note(PDOS_DIAG_LOOP_CAP);
                finish(p, &bb);
                return;
            }
            if (rd_abs(p, ax + (int32_t)c, ay + (int32_t)r) == old) {
                wr_abs(p, ax + (int32_t)c, ay + (int32_t)r, nw, PDOS_OP_STORE, &bb);
            }
        }
    }
    finish(p, &bb);
}

/* ---- G#6 DrawSpriteClipped G:0000:0C3E, G#32 DrawSprite G:0000:0D47 ----------------------------- */
/* OPT-GFX-PC98-04: a k = 2 shape's pixel on a DOS-resolution surface, stored as it is: the PC-98 map sprites' colours
 * (16..31, pdos_shapes98.h) are not the driver's, so an EGA surface's bits 0..3 do not apply */
static void put_raw(const PdosPort *p, int32_t x, int32_t y, uint8_t v, PresentRect *bb)
{
    int32_t ax;
    int32_t ay;
    uint8_t *q;
    absxy(p, x, y, &ax, &ay);
    q = loc1(p->s, ax, ay);
    if (q == NULL) {
        pdos_diag_note(PDOS_DIAG_OOB);
        return;
    }
    *q = v;
    bb_ptr(bb, p->s, q);
}

static void sprite_rows(PdosPort *p, int16_t x, int16_t y, const PdosShape *sh, int32_t skip_top,
                        int32_t skip_left, int32_t cols, int32_t rows)
{
    int32_t r;
    int32_t c;
    int ega = pdos_surf_ega(p->s) != NULL;
    PresentRect bb;
    memset(&bb, 0, sizeof bb);
    if (sh->k == 2u) {                          /* OPT-GFX-PC98-03: each DOS pixel's four pixels */
        size_t w2 = 2u * (size_t)sh->w;
        for (r = 0; r < rows; r++) {
            for (c = 0; c < cols; c++) {
                int32_t i;
                for (i = 0; i < 4; i++) {
                    int32_t sx = 2 * (skip_left + c) + (i & 1);
                    int32_t sy = 2 * (skip_top + r) + (i >> 1);
                    uint8_t v = sh->px[(size_t)sy * w2 + (size_t)sx];
                    if (v == 0u) {
                        continue;
                    }
                    if (p->k == 2u) {
                        wr_sub(p->s, p->ox + 2 * ((int32_t)x + skip_left + c) + (i & 1),
                               p->oy + 2 * ((int32_t)y + skip_top + r) + (i >> 1), v, &bb);
                    } else if (i == 0) {        /* on a DOS-resolution surface: the top-left pixel */
                        put_raw(p, (int32_t)x + skip_left + c, (int32_t)y + skip_top + r, v, &bb);
                    }
                }
            }
        }
        finish(p, &bb);
        return;
    }
    for (r = 0; r < rows; r++) {
        if (p->k == 2u) {
            /* MODERN-37: a k = 2 port's row whose 2 x 2 blocks all lie on the surface (and whose DOS coordinates need
             * no 16-bit wrap, absxy), written here as pdos_put writes each: the same pixels, values and box */
            PdosSurf *s = p->s;
            int32_t yy = (int32_t)y + skip_top + r;
            int32_t xx = (int32_t)x + skip_left;
            int32_t by = (int32_t)p->oy + 2 * yy;
            int32_t bx = (int32_t)p->ox + 2 * xx;
            if (yy <= INT16_MAX && xx + cols - 1 <= INT16_MAX && by >= 0 && by + 1 < s->h && bx >= 0 &&
                bx + 2 * cols - 1 < s->w) {
                const uint8_t *src = sh->px + (size_t)(skip_top + r) * (size_t)sh->w + (size_t)skip_left;
                uint8_t *q0 = s->px + (size_t)by * (size_t)s->stride + (size_t)bx;
                uint8_t *q1 = q0 + s->stride;
                int p98 = p98_surf(s);
                int32_t lo = -1;
                int32_t hi = -1;
                for (c = 0; c < cols; c++) {
                    uint8_t v = src[c];
                    if (ega) {
                        v = pdos_ega_plain(v);
                    }
                    if (v != 0u) {
                        if (p98) {
                            v = (uint8_t)(v & 0x0Fu);   /* wr_abs */
                        }
                        q0[2 * c] = v;
                        q0[2 * c + 1] = v;
                        q1[2 * c] = v;
                        q1[2 * c + 1] = v;
                        if (lo < 0) {
                            lo = c;
                        }
                        hi = c;
                    }
                }
                if (lo >= 0) {
                    bb_add(&bb, bx + 2 * lo, by, bx + 2 * hi + 2, by + 2);
                }
                continue;
            }
        }
        for (c = 0; c < cols; c++) {
            uint8_t v = sh->px[(size_t)(skip_top + r) * (size_t)sh->w + (size_t)(skip_left + c)];
            if (ega) {
                v = pdos_ega_plain(v);   /* E#6/E#32: EGA colour 0 is transparent, so every multiple of 16 */
            }
            if (v != 0u) {               /* G:0000:0DE1: colour 0 is transparent */
                pdos_put(p, (int32_t)x + skip_left + c, (int32_t)y + skip_top + r, v, PDOS_OP_STORE, &bb);
            }
        }
    }
    finish(p, &bb);
}

PresentRect pdos_sprite_clipped(PdosPort *p, int16_t x, int16_t y, const PdosShape *sh)
{
    PresentRect out;
    int32_t w;
    int32_t h;
    int32_t skip_top = 0;
    int32_t skip_left = 0;
    int32_t exc_bottom = 0;
    int32_t exc_right = 0;
    int32_t v;
    memset(&out, 0, sizeof out);
    if (sh == NULL || sh->px == NULL || sh->w == 0u || sh->h == 0u) {     /* G:0000:0D12 */
        return out;
    }
    w = sh->w;
    h = sh->h;
    /* G:0000:0C77: the clip against 0..maxy and 0..maxx of the port; a carry rejects */
    if (y < 0) {
        skip_top = -(int32_t)y;
        if (skip_top >= h) {
            return out;
        }
    }
    if (p->maxy < 0 || y > p->maxy) {
        return out;
    }
    v = (int32_t)y + h - 1 - p->maxy;
    if (v > 0) {
        exc_bottom = v;
    }
    if (x < 0) {
        skip_left = -(int32_t)x;
        if (skip_left >= w) {
            return out;
        }
    }
    if (p->maxx < 0 || x > p->maxx) {
        return out;
    }
    v = (int32_t)x + w - 1 - p->maxx;
    if (v > 0) {
        exc_right = v;
    }
    out.l = skip_left + x;
    out.t = skip_top + y;
    out.r = out.l + (w - skip_left - exc_right);
    out.b = out.t + (h - skip_top - exc_bottom);
    if (w - skip_left - exc_right <= 0 || h - skip_top - exc_bottom <= 0) {   /* G:0000:0D8E, 0D9F */
        memset(&out, 0, sizeof out);
        return out;
    }
    sprite_rows(p, x, y, sh, skip_top, skip_left, w - skip_left - exc_right, h - skip_top - exc_bottom);
    return out;
}

void pdos_sprite(PdosPort *p, int16_t x, int16_t y, const PdosShape *sh)
{
    if (sh == NULL || sh->px == NULL || sh->w == 0u || sh->h == 0u) {
        return;
    }
    sprite_rows(p, x, y, sh, 0, 0, sh->w, sh->h);
}

/* ---- G#14, G#19, G#20, G#31, G#5 ----------------------------------------------------------------- */
uint8_t pdos_get_pixel(const PdosSurf *s, int16_t x, int16_t y)
{
    const uint8_t *q;
    if (s->k == 2u) {                          /* OPT-GFX-PC98-03: the DOS pixel's top-left pixel */
        return rd_sub(s, 2 * (int32_t)x, 2 * (int32_t)y);
    }
    q = loc1(s, x, y);
    if (q == NULL) {
        pdos_diag_note(PDOS_DIAG_OOB);
        return 0u;
    }
    return *q;
}

void pdos_write_row(PdosSurf *s, int16_t x, int16_t y, const uint8_t *src, uint16_t count)
{
    /* G:0000:03F4..03F8 `inc cx; shr cx, 1` in 16 bits: (count + 1) / 2 words, so FFFFh gives 0 (F1) */
    uint16_t words = (uint16_t)((uint16_t)(count + 1u) >> 1);
    uint32_t n = 2u * (uint32_t)words;
    uint32_t i;
    PdosMach *ega = pdos_surf_ega(s);
    PdosPort p;
    PresentRect bb;
    memset(&bb, 0, sizeof bb);
    pdos_port_init(&p, s, 1);
    p.ox = 0;
    p.oy = 0;
    if (ega != NULL) {
        /* E#19 E:0000:0A23..0B66: from x AND ~7 (byte rowtab[y] + (x >> 3)), (count + 15) >> 4 words of 16 pixels,
         * each index through the E0 table by x + y (EGA-DRIVER 4.1) */
        int32_t x8 = (int32_t)(int16_t)(uint16_t)((uint16_t)x & 0xFFF8u);
        n = 16u * (uint32_t)((uint16_t)(count + 15u) >> 4);
        for (i = 0u; i < n; i++) {
            wr_abs(&p, x8 + (int32_t)i, y, pdos_ega_row(&ega->ega_table, src[i], x8 + (int32_t)i, y), PDOS_OP_STORE,
                   &bb);
        }
        n = 0u;
    }
    for (i = 0u; i < n; i++) {
        wr_abs(&p, (int32_t)x + (int32_t)i, y, src[i], PDOS_OP_STORE, &bb);
    }
    if (!present_rect_empty(&bb)) {
        pdos_surf_dirty(s, bb.l, bb.t, bb.r, bb.b);
    }
}

/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 4.3): a port of k 2 on a full-resolution surface */
static int p98_port(const PdosPort *p)
{
    if (p == NULL || p->s == NULL || p->s->px == NULL || p->k != 2u || p->s->k != 2u) {
        pdos_diag_note(PDOS_DIAG_OOB);
        return 0;
    }
    return 1;
}

void pdos_p98_fill(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t colour)
{
    PresentRect bb;
    int32_t r;
    int32_t c;
    if (!p98_port(p)) {
        return;
    }
    memset(&bb, 0, sizeof bb);
    for (r = 0; r < h; r++) {
        for (c = 0; c < w; c++) {
            wr_sub(p->s, p->ox + x + c, p->oy + y + r, colour, &bb);
        }
    }
    finish(p, &bb);
}

void pdos_p98_frame(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t colour)
{
    pdos_p98_fill(p, x, y, w + 1, 1, colour);       /* 2243:09D7: (x, y)-(x + w, y) */
    pdos_p98_fill(p, x, y + h, w + 1, 1, colour);   /* 09EE: (x, y + h)-(x + w, y + h) */
    pdos_p98_fill(p, x + w, y, 1, h + 1, colour);   /* 09FF: (x + w, y)-(x + w, y + h) */
    pdos_p98_fill(p, x, y, 1, h + 1, colour);       /* 0A14: (x, y)-(x, y + h) */
}

void pdos_p98_recolour(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t old, uint8_t nw)
{
    PresentRect bb;
    int32_t r;
    int32_t c;
    if (!p98_port(p)) {
        return;
    }
    memset(&bb, 0, sizeof bb);
    if (p98_surf(p->s)) {
        old = (uint8_t)(old & 0x0Fu);              /* OPT-GFX-PC98-05: only a page's colours keep 4 bits */
    }
    for (r = 0; r < h; r++) {
        for (c = 0; c < w; c++) {
            int32_t sx = p->ox + x + c;
            int32_t sy = p->oy + y + r;
            if (rd_sub(p->s, sx, sy) == old) {
                wr_sub(p->s, sx, sy, nw, &bb);
            }
        }
    }
    finish(p, &bb);
}

void pdos_p98_bevel(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t c1, uint8_t c2)
{
    pdos_p98_fill(p, x, y + h, w + 1, 1, c1);
    pdos_p98_fill(p, x, y + 1, 1, h, c1);
    pdos_p98_fill(p, x, y, w + 1, 1, c2);
    pdos_p98_fill(p, x + w, y, 1, h + 1, c2);
}

void pdos_p98_line(PdosPort *p, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t colour)
{
    PresentRect bb;
    int32_t dx;
    int32_t dy;
    int32_t sx = 1;
    int32_t major;
    int32_t minor;
    int32_t err;
    int32_t n;
    int xmajor;
    if (!p98_port(p)) {
        return;
    }
    if (y1 > y2) {                                  /* from the upper end, as line_reg */
        int32_t t = x1;
        x1 = x2;
        x2 = t;
        t = y1;
        y1 = y2;
        y2 = t;
    }
    dx = x2 - x1;
    dy = y2 - y1;
    if (dx < 0) {
        dx = -dx;
        sx = -1;
    }
    xmajor = dx >= dy;
    major = xmajor ? dx : dy;
    minor = xmajor ? dy : dx;
    err = -((major + 1) >> 1);                      /* line_reg's Bresenham: major + 1 pixels */
    memset(&bb, 0, sizeof bb);
    for (n = major; n >= 0; n--) {
        wr_sub(p->s, p->ox + x1, p->oy + y1, colour, &bb);
        if (xmajor) {
            x1 += sx;
        } else {
            y1++;
        }
        err += minor;
        if (err >= 0) {
            err -= major;
            if (xmajor) {
                y1++;
            } else {
                x1 += sx;
            }
        }
    }
    finish(p, &bb);
}

PdosPort pdos_p98_at(const PdosPort *p, int32_t px, int32_t py, int16_t *x, int16_t *y)
{
    PdosPort q = *p;
    int32_t hx = px >= 0 ? px / 2 : -((1 - px) / 2);      /* floor */
    int32_t hy = py >= 0 ? py / 2 : -((1 - py) / 2);
    q.ox = (int16_t)(q.ox + (px - 2 * hx));
    q.oy = (int16_t)(q.oy + (py - 2 * hy));
    *x = (int16_t)hx;
    *y = (int16_t)hy;
    return q;
}

/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 4.4) */
void pdos_p98_sprite(PdosSurf *s, const PdosP98Spc *spc, uint32_t i, int32_t x, int32_t y)
{
    uint16_t w = 0u;
    uint16_t h = 0u;
    int32_t l = x < 0 ? 0 : x;
    int32_t t = y < 0 ? 0 : y;
    int32_t r;
    int32_t b;
    if (spc != NULL) {
        pdos_p98_spc_size(spc, i, &w, &h);
    }
    if (w == 0u || h == 0u || s->px == NULL) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return;
    }
    pdos_p98_spc_draw(spc, i, s->px, s->stride, s->w, s->h, x, y);
    r = x + (int32_t)w < s->w ? x + (int32_t)w : s->w;
    b = y + (int32_t)h < s->h ? y + (int32_t)h : s->h;
    if (l < r && t < b) {
        pdos_surf_dirty(s, l, t, r, b);
    }
}

/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 7 item 3) */
int pdos_load_p98_pic(PdosMach *m, int page, const PdosP98Pic *q, int pixels, int palette)
{
    PdosSurf *s = page >= 0 && page < PDOS_PAGES ? &m->page[page] : NULL;
    if (q == NULL) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return 0;
    }
    if (pixels) {
        int32_t r;
        if (s == NULL || s->w != (int32_t)PDOS_P98_WIDTH || s->h != (int32_t)PDOS_P98_HEIGHT) {
            pdos_diag_note(PDOS_DIAG_FILE);
            return 0;
        }
        for (r = 0; r < (int32_t)PDOS_P98_HEIGHT; r++) {
            memcpy(s->px + (size_t)r * (size_t)s->stride, q->px + (size_t)r * PDOS_P98_WIDTH, PDOS_P98_WIDTH);
        }
        pdos_surf_dirty(s, 0, 0, s->w, s->h);
    }
    if (palette) {
        pdos_p98_dac(&m->dac, q);
    }
    return 1;
}

int pdos_load_pic(PdosMach *m, int page, const PdosPic *pic, int pixels, int palette)
{
    int ok = 1;
    if (m->p98 != 0u) {
        return pdos_load_p98_pic(m, page, pdos_p98_pic_for(pic), pixels, palette);
    }
    pdos_ega_chunks(m, pic);                   /* R:0000:1096..112D: G#28(null), then each chunk but M0 */
    if (pixels) {
        PdosSurf *s = page >= 0 && page < PDOS_PAGES ? &m->page[page] : NULL;
        if (s == NULL || pic->px == NULL || pic->w != PDOS_SCR_W || pic->h != PDOS_SCR_H || s->w != PDOS_SCR_W ||
            s->h != PDOS_SCR_H) {
            pdos_diag_note(PDOS_DIAG_FILE);
            ok = 0;
        } else {
            int32_t r;
            for (r = 0; r < PDOS_SCR_H; r++) {
                const uint8_t *src = pic->px + (size_t)r * PDOS_SCR_W;
                if (m->vga == 0u) {
                    pdos_write_row(s, 0, (int16_t)r, src, PDOS_SCR_W);   /* 20 words: nothing past the row */
                } else {
                    memcpy(s->px + (size_t)r * (size_t)s->stride, src, PDOS_SCR_W);
                }
            }
            pdos_surf_dirty(s, 0, 0, PDOS_SCR_W, PDOS_SCR_H);
        }
    }
    if (palette && m->vga != 0u) {
        pdos_dac_load_m0(&m->dac, pic);
    }
    return ok;
}

void pdos_copy_rect(const PdosPort *src, int16_t sx, int16_t sy, uint16_t w, uint16_t h,
                    PdosPort *dst, int16_t dx, int16_t dy)
{
    int32_t sax;
    int32_t say;
    int32_t dax;
    int32_t day;
    uint32_t r;
    uint32_t j;
    uint32_t passes = 0u;
    PresentRect bb;
    memset(&bb, 0, sizeof bb);
    if (w == 0u || h == 0u) {                  /* G:0000:082A, 082E */
        return;
    }
    absxy(src, sx, sy, &sax, &say);
    absxy(dst, dx, dy, &dax, &day);
    if (src->k == 2u && dst->k == 2u && src->s->k == 2u && dst->s->k == 2u) {
        /* OPT-GFX-PC98-03: between full-resolution surfaces, pixel for pixel, rows top to bottom (NGRAPHIC's
         * CopyRect works in PC-98 pixels) */
        for (r = 0u; r < 2u * (uint32_t)h; r++) {
            for (j = 0u; j < 2u * (uint32_t)w; j++) {
                uint8_t a = rd_sub(src->s, src->ox + 2 * sax + (int32_t)j, src->oy + 2 * say + (int32_t)r);
                wr_sub(dst->s, dst->ox + 2 * dax + (int32_t)j, dst->oy + 2 * day + (int32_t)r, a, &bb);
            }
            passes += w;
            if (passes > PDOS_LOOP_CAP) {
                pdos_diag_note(PDOS_DIAG_LOOP_CAP);
                break;
            }
        }
        finish(dst, &bb);
        return;
    }
    for (r = 0u; r < h; r++) {
        for (j = 0u; j + 1u < w; j += 2u) {    /* rep movsw: a word is read, then written */
            uint8_t a = rd_abs(src, sax + (int32_t)j, say + (int32_t)r);
            uint8_t b = rd_abs(src, sax + (int32_t)j + 1, say + (int32_t)r);
            wr_abs(dst, dax + (int32_t)j, day + (int32_t)r, a, PDOS_OP_STORE, &bb);
            wr_abs(dst, dax + (int32_t)j + 1, day + (int32_t)r, b, PDOS_OP_STORE, &bb);
            passes++;
        }
        if ((w & 1u) != 0u) {                  /* rep movsb: the odd byte */
            uint8_t a = rd_abs(src, sax + (int32_t)w - 1, say + (int32_t)r);
            wr_abs(dst, dax + (int32_t)w - 1, day + (int32_t)r, a, PDOS_OP_STORE, &bb);
            passes++;
        }
        if (passes > PDOS_LOOP_CAP) {
            pdos_diag_note(PDOS_DIAG_LOOP_CAP);
            break;
        }
    }
    finish(dst, &bb);
}

void pdos_show_page(PdosMach *m, int page)
{
    if (m->vga == 0u) {
        /* E#31 E:0000:0FE8: CRTC 0Ch := 20h * page, no copy; page 0 is not special (EGA-DRIVER 4.9) */
        if (page >= 0 && page < PDOS_PAGES && page != m->shown) {
            m->shown = (uint8_t)page;
            pdos_surf_dirty(&m->page[page], 0, 0, m->page[page].w, m->page[page].h);
        }
        return;
    }
    if (page <= 0 || page >= PDOS_PAGES) {
        return;
    }
    memcpy(m->page[0].px, m->page[page].px, (size_t)m->page[0].stride * (size_t)m->page[0].h);
    pdos_surf_dirty(&m->page[0], 0, 0, m->page[0].w, m->page[0].h);
}

void pdos_clear_page(PdosMach *m, int page, uint8_t colour)
{
    if (page < 0 || page >= PDOS_PAGES) {
        return;
    }
    if (m->vga == 0u) {
        colour = pdos_ega_plain(colour);       /* E#5 E:0000:1010: write mode 2, colour AND 0Fh */
    }
    memset(m->page[page].px, colour, (size_t)m->page[page].stride * (size_t)m->page[page].h);
    pdos_surf_dirty(&m->page[page], 0, 0, m->page[page].w, m->page[page].h);
}

/* ---- G#10 DissolveToScreen G:0000:06B7 ------------------------------------------------------------ */
void pdos_dissolve_start(PdosDissolve *d, int src_page, uint16_t duration)
{
    d->src_page = src_page;
    d->lfsr = 1u;                              /* G:0000:073A: si = 1 */
    d->done = 0u;
    if (duration == 0u) {                      /* G:0000:06ED: jcxz: no delay */
        d->per_frame = PDOS_PAGE_BYTES;
    } else {
        d->per_frame = 8800u / (uint32_t)duration;      /* G:0000:06EF: 2260h / duration */
        if (d->per_frame == 0u) {
            d->per_frame = 1u;                 /* G:0000:06FD */
        }
    }
}

typedef struct DissolveRun {
    PdosDissolve *d;
    PdosMach *m;
    int dst;
} DissolveRun;

/* one pixel of the driver's loop (its movsb): the offset in the 320 x 200 page */
static int dissolve_hook(DosCpu *c, int kind, uint32_t v)
{
    DissolveRun *q = (DissolveRun *)c->ctx;
    uint32_t off = v & 0xFFFFu;
    const PdosSurf *a = &q->m->page[q->d->src_page];
    PdosSurf *b = &q->m->page[q->dst];
    if (kind != DOSC_PLOT) {
        return DOSC_LOST;
    }
    q->d->lfsr = (uint16_t)(off + 1u);
    q->d->done++;
    if (b->k == 2u) {                           /* OPT-GFX-PC98-03: the DOS pixel's 2 x 2 block (inferred) */
        size_t o = (size_t)(2u * (off / PDOS_SCR_W)) * (size_t)b->stride + 2u * (off % PDOS_SCR_W);
        memcpy(b->px + o, a->px + o, 2u);
        memcpy(b->px + o + (size_t)b->stride, a->px + o + (size_t)b->stride, 2u);
    } else {
        b->px[off] = a->px[off];
    }
    return 0;
}

int pdos_dissolve_frame(PdosDissolve *d, PdosMach *m)
{
    DissolveRun q;
    DosCpu c;
    uint32_t n = PDOS_PAGE_BYTES - d->done;
    q.d = d;
    q.m = m;
    q.dst = m->vga == 0u ? (int)m->shown : 0;   /* E#10 E:0000:105E: the page the CRTC shows (EGA-DRIVER 4.9) */
    if (d->src_page <= 0 || d->src_page >= PDOS_PAGES || d->src_page == q.dst) {   /* G:0000:06D3: page 0 returns */
        d->done = PDOS_PAGE_BYTES;
        return 1;
    }
    if (n > d->per_frame) {
        n = d->per_frame;
    }
    if (d->done < PDOS_PAGE_BYTES && n != 0u) {
        draw_cpu(&c, dissolve_hook, &q);
        c.bx = 0u;                              /* no delay loop: the frames are ours */
        c.si = d->lfsr;
        c.cx = (uint16_t)n;
        dosc_enter(&c, PDOS_RC_MG, 0x0745u, 1);
        if (rc_dissolve(&c) != DOSC_STOP) {
            d->done = PDOS_PAGE_BYTES;
        }
    }
    pdos_surf_dirty(&m->page[q.dst], 0, 0, m->page[q.dst].w, m->page[q.dst].h);
    return d->done >= PDOS_PAGE_BYTES;
}

void pdos_dissolve_finish(PdosDissolve *d, PdosMach *m)
{
    while (!pdos_dissolve_frame(d, m)) {
    }
}

/* ---- R:0000:0BFA FillRect, G#39 FillSpansReg G:0000:040A ------------------------------------------ */
void pdos_fill_rect(PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t colour)
{
    int32_t ax;
    int32_t ay;
    int32_t first;
    int32_t last;
    int32_t r;
    uint16_t left;
    uint16_t right;
    int ega = pdos_surf_ega(p->s) != NULL;
    uint8_t hi = (uint8_t)colour;
    uint8_t lo = (uint8_t)colour;
    uint32_t phase = 0u;
    int op = PDOS_OP_STORE;
    PresentRect bb;
    memset(&bb, 0, sizeof bb);
    if (w <= 0 || h <= 0) {                    /* R:0000:0C01, 0C06 */
        return;
    }
    if (ega) {
        /* E#39 E:0000:0BCA: colours above 0Fh from the list at data:0482, the raster operation applied (E#41), the
         * dither phase from the first row, advanced by each drawn row (EGA-DRIVER 4.3) */
        (void)pdos_ega_fill((uint8_t)colour, &hi, &lo);
        op = pdos_colour_op(colour);
    }
    absxy(p, x, y, &ax, &ay);
    first = ay;
    last = (int16_t)(uint16_t)(first + h - 1);
    left = (uint16_t)ax;
    right = (uint16_t)(left + (uint16_t)(w - 1));
    if (first < 0 || first > last) {           /* G:0000:040A, 040E */
        return;
    }
    phase = (uint32_t)first & 1u;
    for (r = first; r <= last; r++) {
        uint32_t i;
        uint32_t cnt;
        if (p->s->page != 0u && r >= PDOS_SCR_H) {  /* the span arrays hold 200 rows (DGROUP:5534) */
            pdos_diag_note(PDOS_DIAG_OOB);
            continue;
        }
        if (right < left) {                    /* G:0000:042E: jb */
            continue;
        }
        if (right == left && (left == 0u || left == *pdos_surf_span(p->s))) {   /* G:0000:0432..043B */
            continue;
        }
        cnt = (uint32_t)(right - left) + 1u;
        for (i = 0u; i < cnt; i++) {
            int32_t fx = (int32_t)left + (int32_t)i;
            wr_abs(p, fx, r, ega ? pdos_ega_dither(hi, lo, fx, phase) : (uint8_t)colour, op, &bb);
        }
        phase ^= 1u;                           /* E:0000:0CA7: the mask rotated after a drawn row */
    }
    finish(p, &bb);
}

/* ---- R:0000:100A DrawLine: the clip R:0000:0E3C, then G#42 LineReg G:0000:0599 or E#42 E:0000:0E94 --- */
typedef struct LineRun {
    PdosPort *p;
    int32_t x, y;               /* the last pixel written, absolute */
    uint16_t at;                /* its address in the driver's page */
    int started;
    uint8_t mask;               /* E#42: the last bit mask written to the graphics controller */
    uint8_t colour;
    int op;
    PresentRect bb;
} LineRun;

enum { LINE_PITCH = 320, LINE_EGA_PITCH = 256 };    /* the second is ours: a pitch that tells every step apart */

static int clip_hook(DosCpu *c, int kind, uint32_t v)
{
    if (kind == DOSC_INT && v == 0u) {          /* the divide error: the routine has its own handler */
        dosc_vector(c, v);
        return 0;
    }
    if (kind == DOSC_FAR) {                     /* R:0000:0895, the driver's line: pdos_line draws it after */
        dosc_ret(c, kind, 0u);
        return 0;
    }
    return DOSC_LOST;
}

/* The driver steps an address; the steps between two pixels are one row or none and one column or none, so the address's
 * change tells the new pixel on a surface of any size. */
static int line_hook(DosCpu *c, int kind, uint32_t v)
{
    LineRun *q = (LineRun *)c->ctx;
    uint16_t at = (uint16_t)v;
    int ega = c->port == 0xFEu;
    int32_t pitch = ega ? LINE_EGA_PITCH : LINE_PITCH;
    int32_t step = (int16_t)(uint16_t)(at - q->at);
    int32_t rows = (step + pitch / 2 + 4 * pitch) / pitch - 4;
    if (kind == DOSC_OUT) {
        q->mask = (uint8_t)(c->port == 0x3CFu ? c->data : q->mask);
        return 0;
    }
    if (kind != DOSC_PLOT) {
        return DOSC_LOST;
    }
    if (q->started) {
        q->y += rows;
        q->x += step - rows * pitch;
    }
    q->started = 1;
    q->at = at;
    if (ega) {                                  /* x counts bytes of eight pixels */
        int32_t i;
        for (i = 0; i < 8; i++) {
            if ((q->mask & (0x80 >> i)) != 0) {
                wr_abs(q->p, q->x * 8 + i, q->y, q->colour, q->op, &q->bb);
            }
        }
    } else {
        wr_abs(q->p, q->x, q->y, q->colour, q->op, &q->bb);
    }
    return 0;
}

void pdos_line(PdosPort *p, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t colour)
{
    DosCpu c;
    LineRun q;
    uint32_t i;
    int32_t ax1;
    int32_t ay1;
    int32_t ax2;
    int32_t ay2;
    int ega = pdos_surf_ega(p->s) != NULL;
    *pdos_surf_span(p->s) = (uint16_t)p->maxx;   /* G#49 SetPortReg G:0000:046D: G:0000:1986 (F3) */
    draw_cpu(&c, clip_hook, NULL);
    dosc_w16(&c, c.ds, 0x552Cu, (uint16_t)x1);
    dosc_w16(&c, c.ds, 0x5530u, (uint16_t)y1);
    dosc_w16(&c, c.ds, 0x552Eu, (uint16_t)x2);
    dosc_w16(&c, c.ds, 0x5532u, (uint16_t)y2);
    dosc_w16(&c, c.ds, 0x5869u, (uint16_t)p->maxx);
    dosc_w16(&c, c.ds, 0x586Bu, (uint16_t)p->maxy);
    dosc_enter(&c, 0u, 0x0E3Cu, 0);
    if (rc_clip(&c) != DOSC_DONE || c.cf != 0u) {
        return;                                 /* wholly outside */
    }
    absxy(p, (int16_t)dosc_r16(&c, PDOS_RC_DS, 0x552Cu), (int16_t)dosc_r16(&c, PDOS_RC_DS, 0x5530u), &ax1, &ay1);
    absxy(p, (int16_t)dosc_r16(&c, PDOS_RC_DS, 0x552Eu), (int16_t)dosc_r16(&c, PDOS_RC_DS, 0x5532u), &ax2, &ay2);
    memset(&q, 0, sizeof q);
    q.p = p;
    q.colour = (uint8_t)colour;
    q.op = pdos_colour_op(colour);
    draw_cpu(&c, line_hook, &q);
    c.ax = (uint16_t)ax1;
    c.bx = (uint16_t)ay1;
    c.cx = (uint16_t)ax2;
    c.dx = (uint16_t)ay2;
    if (ega) {
        int swap = c.ax > c.cx;                 /* the first pixel is the end the driver starts from */
        q.x = (swap ? ax2 : ax1) >> 3;
        q.y = swap ? ay2 : ay1;
        dosc_w16(&c, PDOS_RC_EG, 0x2A6Cu, PDOS_RC_SCRATCH);
        dosc_w16(&c, PDOS_RC_EG, 0x2A6Eu, LINE_EGA_PITCH);
        dosc_w16(&c, PDOS_RC_EG, 0x2A66u, 0u);
        dosc_w16(&c, PDOS_RC_EG, 0x2A68u, 0u);
        dosc_w16(&c, PDOS_RC_EG, 0x2A52u, 0u);
        for (i = 0u; i < 8u; i++) {             /* the mask of each column */
            dosc_w8(&c, PDOS_RC_SCRATCH, (uint16_t)(0x04BCu + i), 0x80u >> i);
        }
        dosc_enter(&c, PDOS_RC_EG, 0x0E94u, 1);
        (void)rc_line_ega(&c);
    } else {
        int swap = c.bx > c.dx;
        q.x = swap ? ax2 : ax1;
        q.y = swap ? ay2 : ay1;
        dosc_w16(&c, PDOS_RC_MG, 0x1988u, PDOS_RC_SCRATCH);
        dosc_w16(&c, PDOS_RC_MG, 0x1982u, 0u);
        dosc_w16(&c, PDOS_RC_MG, 0x1984u, 0u);
        dosc_enter(&c, PDOS_RC_MG, 0x0599u, 1);
        (void)rc_line(&c);
    }
    finish(p, &q.bb);
}

void pdos_pixel(PdosPort *p, int16_t x, int16_t y, uint16_t colour)
{
    PresentRect bb;
    memset(&bb, 0, sizeof bb);
    if (x < 0 || x > p->maxx || y < 0 || y > p->maxy) {     /* R:0000:105C..106D */
        return;
    }
    *pdos_surf_span(p->s) = (uint16_t)p->maxx;
    pdos_put(p, x, y, (uint8_t)colour, pdos_colour_op(colour), &bb);
    finish(p, &bb);
}
