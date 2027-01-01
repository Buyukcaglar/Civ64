/*
 * gdi_obj.c - GDI objects of the Win16 emulation (portable C; prompt 5.5 "Pixel model",
 * "Bitmaps and blits", "Colour matching"; DESIGN.md 3.6): pens, brushes, fonts, bitmaps and
 * palettes, the stock objects, and CreatePen, CreateSolidBrush, CreatePatternBrush,
 * CreateBitmap, CreateFontIndirect, CreatePalette, DeleteObject, GetStockObject, SelectObject,
 * SelectPalette, GetBitmapBits, SetBitmapBits, GetBitmapDimension and SetBitmapDimension.
 *
 * Handles: one pool 0x4000..0x7FFE for created objects (FIFO reuse after the never-used values,
 * DESIGN.md 3.6); stock object i is 0x0E00 + 2i, created at reset and never released.
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK reference unless marked
 * choice):
 *  - Bitmaps hold one byte per pixel: a physical palette index (1 plane, 8 bits per pixel) or
 *    0/1 (monochrome).  Other formats are refused: CreateBitmap returns NULL (choice; the game
 *    asks only for 1x1 and 1x8).  A bitmap created without bits is zero-filled (choice: GDI
 *    leaves it undefined).  Width or height below 1 is refused (choice).
 *  - CreateDIBitmap (P4-7) makes an 8-bit device bitmap of biWidth x |biHeight|; with CBM_INIT (4)
 *    each pixel of an 8-bit BI_RGB DIB (rows padded to 32 bits, bottom-up for a positive
 *    biHeight, top-down for a negative one, choice) becomes the physical entry nearest to its
 *    DIB_RGB_COLORS colour-table entry (the DC's colour matching, as for a COLORREF; biClrUsed
 *    entries, 256 when 0; a pixel value past them gives physical entry 0, choice).  Other
 *    formats, biPlanes other than 1, a width or height outside 1..32767, DIB_PAL_COLORS and
 *    CBM_INIT without bits fault (choice; the game's only call, 10A0:03E1 in
 *    CreateBitmapFromPackedDib, passes 8-bit BI_RGB, CBM_INIT and DIB_RGB_COLORS, and is
 *    reached only on a device without RC_PALETTE, which the emulated display is not).
 *  - GetBitmapBits/SetBitmapBits use top-down rows padded to 16 bits: an 8-bit row holds
 *    (w + 1) & ~1 bytes, a monochrome row ((w + 15) / 16) * 2 bytes, most significant bit
 *    first.  At most the bitmap's size is copied; padding bytes read back as 0 (choice).
 *  - CreatePatternBrush copies the upper-left 8x8 pixels of the bitmap (a smaller bitmap is
 *    repeated: choice), so the bitmap may be deleted afterwards (1098:0128).
 *  - DeleteObject of a stock object returns TRUE and does nothing; of an object selected into a
 *    DC it returns FALSE and keeps the object (logged; inferred Windows 3.1 rule, not observed
 *    here); of an invalid handle FALSE.
 *  - SelectObject of a bitmap works only on memory DCs, and fails for a bitmap selected into
 *    another DC; palettes are selected only with SelectPalette.  A failed selection returns 0.
 *
 * Provenance (MODERN-02a, docs/modern-provenance-design.md 1.2, 3, 4 "GDI"; prov.h).  A colour
 * bitmap's planes (W16Bitmap.prov, w*h words each) are created on their first word other than NONE
 * and freed with the bitmap; a monochrome bitmap has none (its store's size is 0).  Picture bytes reach
 * GDI from emulated blocks the core wrote, so the bits move with their block shadows (prov.c), one
 * word per byte at the byte's own address, top and below alike:
 *  - bits_in (CreateBitmap with bits, SetBitmapBits): each pixel takes the shadow's words at
 *    lpvBits + row * row_bytes + col; a block without a shadow gives NONE, and a pixel whose planes
 *    exist is overwritten either way (the bits are new);
 *  - bits_out (GetBitmapBits): the shadow at each byte becomes the pixel's words; the row padding
 *    and a monochrome bitmap's bytes NONE; the shadow is created only for words other than NONE;
 *  - CreateDIBitmap with CBM_INIT: as bits_in at the DIB's own byte (rows padded to 32 bits, bottom-up
 *    for a positive height); the colour-table mapping does not change the words (the compositor's
 *    verification compares them with the index, design 4);
 *  - a source outside every block (the scratch selector, a data segment) gives NONE.
 * While the switch is off none of this runs (one test per call) and nothing is allocated.
 */
#include <string.h>

#include "handles.h"
#include "host.h"
#include "prov.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

static W16HandlePool g_pool;
static W16Obj *g_objs[W16_GDI_COUNT];
static W16Obj g_stock[W16_STOCK_COUNT];

/* ---- table ---------------------------------------------------------------------------------- */

static void obj_release(W16Obj *o)
{
    if (o->kind == GO_BITMAP) {
        host_free(o->u.bmp.bits);
        o->u.bmp.bits = NULL;
        w16_prov_store_free(&o->u.bmp.prov);  /* MODERN-02a: DeleteObject frees the planes */
    } else if (o->kind == GO_PALETTE) {
        host_free(o->u.pal.e);
        o->u.pal.e = NULL;
    }
}

uint16_t w16_stock(int index)
{
    return (uint16_t)(W16_STOCK_FIRST + 2u * (uint16_t)index);
}

W16Obj *w16_obj(uint16_t h)
{
    if (h >= W16_STOCK_FIRST && h < W16_STOCK_FIRST + 2u * W16_STOCK_COUNT &&
        ((h - W16_STOCK_FIRST) & 1u) == 0u) {
        W16Obj *o = &g_stock[(h - W16_STOCK_FIRST) >> 1];
        return o->kind != GO_NONE ? o : NULL;
    }
    if (!hpool_live(&g_pool, h)) {
        return NULL;
    }
    return g_objs[(h - W16_GDI_FIRST) >> 1];
}

W16Obj *w16_obj_kind(uint16_t h, int kind)
{
    W16Obj *o = w16_obj(h);
    return (o != NULL && o->kind == kind) ? o : NULL;
}

static uint16_t obj_new(int kind, W16Obj **out)
{
    uint16_t h = hpool_alloc(&g_pool);
    W16Obj *o;
    if (h == 0u) {
        host_log("w16: GDI object pool exhausted");
        *out = NULL;
        return 0;
    }
    o = (W16Obj *)host_alloc(sizeof *o);
    o->kind = (uint8_t)kind;
    g_objs[(h - W16_GDI_FIRST) >> 1] = o;
    *out = o;
    return h;
}

static void obj_free(uint16_t h)
{
    W16Obj *o = g_objs[(h - W16_GDI_FIRST) >> 1];
    if (o != NULL) {
        obj_release(o);
        host_free(o);
        g_objs[(h - W16_GDI_FIRST) >> 1] = NULL;
    }
    (void)hpool_free(&g_pool, h);
}

/* ---- stock objects --------------------------------------------------------------------------- */

static void stock_brush(int i, uint32_t rgb, uint16_t style)
{
    g_stock[i].kind = GO_BRUSH;
    g_stock[i].stock = 1u;
    g_stock[i].u.brush.style = style;
    g_stock[i].u.brush.color = rgb;
}

static void stock_pen(int i, uint32_t rgb, int16_t style)
{
    g_stock[i].kind = GO_PEN;
    g_stock[i].stock = 1u;
    g_stock[i].u.pen.style = style;
    g_stock[i].u.pen.width = 1;
    g_stock[i].u.pen.color = rgb;
}

static void stock_font(int i, int face)
{
    g_stock[i].kind = GO_FONT;
    g_stock[i].stock = 1u;
    g_stock[i].u.font.face = face;
    if (face >= 0) {
        w16_font_logfont(face, g_stock[i].u.font.lf);
    }
}

void w16_gdi_reset(void)
{
    uint32_t i;
    int sys;
    for (i = 0; i < W16_GDI_COUNT; i++) {
        if (g_objs[i] != NULL) {
            obj_release(g_objs[i]);
            host_free(g_objs[i]);
            g_objs[i] = NULL;
        }
    }
    for (i = 0; i < W16_STOCK_COUNT; i++) {
        obj_release(&g_stock[i]);
    }
    memset(g_stock, 0, sizeof g_stock);
    hpool_init(&g_pool, (uint16_t)W16_GDI_FIRST, (uint16_t)W16_GDI_COUNT);
    /* stock brushes and pens: the Windows 3.1 colours (platform fact, inferred) */
    stock_brush(W16_WHITE_BRUSH, 0x00FFFFFFu, W16_BS_SOLID);
    stock_brush(W16_LTGRAY_BRUSH, 0x00C0C0C0u, W16_BS_SOLID);
    stock_brush(W16_GRAY_BRUSH, 0x00808080u, W16_BS_SOLID);
    stock_brush(W16_DKGRAY_BRUSH, 0x00404040u, W16_BS_SOLID);
    stock_brush(W16_BLACK_BRUSH, 0x00000000u, W16_BS_SOLID);
    stock_brush(W16_NULL_BRUSH, 0x00000000u, W16_BS_NULL);
    stock_pen(W16_WHITE_PEN, 0x00FFFFFFu, W16_PS_SOLID);
    stock_pen(W16_BLACK_PEN, 0x00000000u, W16_PS_SOLID);
    stock_pen(W16_NULL_PEN, 0x00000000u, W16_PS_NULL);
    /* stock fonts: every one is the system face (choice: the program selects only SYSTEM_FONT,
     * at shutdown, 1008:04E9) */
    sys = w16_font_system_face();
    stock_font(W16_OEM_FIXED_FONT, sys);
    stock_font(W16_ANSI_FIXED_FONT, sys);
    stock_font(W16_ANSI_VAR_FONT, sys);
    stock_font(W16_SYSTEM_FONT, sys);
    stock_font(W16_DEVICE_DEFAULT_FONT, sys);
    stock_font(W16_SYSTEM_FIXED_FONT, sys);
    /* the default palette: the 20 static colours (logical 0..9 -> physical 0..9, 10..19 ->
     * 246..255) */
    g_stock[W16_DEFAULT_PALETTE].kind = GO_PALETTE;
    g_stock[W16_DEFAULT_PALETTE].stock = 1u;
    g_stock[W16_DEFAULT_PALETTE].u.pal.n = 20u;
    g_stock[W16_DEFAULT_PALETTE].u.pal.e = (uint8_t *)host_alloc(80u);
    {
        const uint8_t *rgb = w16_system_rgb();
        for (i = 0; i < 20u; i++) {
            uint32_t phys = i < 10u ? i : 236u + i;
            g_stock[W16_DEFAULT_PALETTE].u.pal.e[4u * i] = rgb[3u * phys];
            g_stock[W16_DEFAULT_PALETTE].u.pal.e[4u * i + 1u] = rgb[3u * phys + 1u];
            g_stock[W16_DEFAULT_PALETTE].u.pal.e[4u * i + 2u] = rgb[3u * phys + 2u];
            g_stock[W16_DEFAULT_PALETTE].u.pal.map[i] = (uint8_t)phys;
        }
        g_stock[W16_DEFAULT_PALETTE].u.pal.realized = 1u;
    }
}

uint16_t w16_GetStockObject(int16_t fnObject)
{
    if (fnObject < 0 || fnObject >= (int16_t)W16_STOCK_COUNT || g_stock[fnObject].kind == GO_NONE) {
        return 0;
    }
    return w16_stock(fnObject);
}

/* ---- pens and brushes ----------------------------------------------------------------------- */

uint16_t w16_CreatePen(int16_t fnPenStyle, int16_t nWidth, uint32_t clrref)
{
    W16Obj *o;
    uint16_t h = obj_new(GO_PEN, &o);
    if (h != 0u) {
        o->u.pen.style = fnPenStyle;
        o->u.pen.width = nWidth;
        o->u.pen.color = clrref;
    }
    return h;
}

uint16_t w16_CreateSolidBrush(uint32_t clrref)
{
    W16Obj *o;
    uint16_t h = obj_new(GO_BRUSH, &o);
    if (h != 0u) {
        o->u.brush.style = W16_BS_SOLID;
        o->u.brush.color = clrref;
    }
    return h;
}

uint16_t w16_CreatePatternBrush(uint16_t hbmp)
{
    W16Obj *b = w16_obj_kind(hbmp, GO_BITMAP);
    W16Obj *o;
    uint16_t h;
    int x;
    int y;
    if (b == NULL) {
        return 0;
    }
    h = obj_new(GO_BRUSH, &o);
    if (h == 0u) {
        return 0;
    }
    /* the source may have moved in the table: fetch it again */
    b = w16_obj_kind(hbmp, GO_BITMAP);
    o->u.brush.style = W16_BS_PATTERN;
    o->u.brush.mono = b->u.bmp.bpp == 1u;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            int sx = x % b->u.bmp.w;
            int sy = y % b->u.bmp.h;
            o->u.brush.pat[8 * y + x] = b->u.bmp.bits[(int32_t)sy * b->u.bmp.w + sx];
        }
    }
    return h;
}

/* ---- bitmaps ----------------------------------------------------------------------------------- */

static uint32_t row_bytes(const W16Bitmap *bm)
{
    return bm->bpp == 1u ? (((uint32_t)bm->w + 15u) >> 4) << 1 : ((uint32_t)bm->w + 1u) & ~1u;
}

uint16_t w16_bitmap_new(int16_t w, int16_t h, uint8_t bpp)
{
    W16Obj *o;
    uint16_t hb;
    if (w < 1 || h < 1) {
        return 0;
    }
    hb = obj_new(GO_BITMAP, &o);
    if (hb == 0u) {
        return 0;
    }
    o->u.bmp.w = w;
    o->u.bmp.h = h;
    o->u.bmp.planes = 1u;
    o->u.bmp.bpp = bpp;
    o->u.bmp.bits = (uint8_t *)host_alloc((size_t)w * (size_t)h);
    /* MODERN-02a: the planes' size only (nothing allocated); 0 keeps a monochrome bitmap planeless */
    o->u.bmp.prov.n = bpp == 8u ? (uint32_t)w * (uint32_t)h : 0u;
    return hb;
}

void w16_prov_bitmaps_free(void)
{
    uint32_t i;
    for (i = 0; i < W16_GDI_COUNT; i++) {
        if (g_objs[i] != NULL && g_objs[i]->kind == GO_BITMAP) {
            w16_prov_store_free(&g_objs[i]->u.bmp.prov);
        }
    }
}

/* ---- provenance through block shadows (MODERN-02a; header) ---------------------------------------- */

/* the block shadow's planes at an emulated address: the base index of `at` in its block (a huge
 * pointer advanced by k bytes is base + k inside the block, hp_add's AHINCR carry), each plane and its
 * size; 0 when `at` is in no block (both planes NULL) */
typedef struct ProvSrc {
    const uint32_t *top;
    const uint32_t *below;
    uint32_t ntop, nbelow;
    uint32_t base;
    uint16_t first;
} ProvSrc;

static int prov_src(vptr_t at, ProvSrc *ps)
{
    memset(ps, 0, sizeof *ps);
    if (w16_prov_addr(at, &ps->first, &ps->base) != 0) {
        return 0;
    }
    ps->top = w16_prov_block_plane(ps->first, 0, 0, &ps->ntop);
    ps->below = w16_prov_block_plane(ps->first, 1, 0, &ps->nbelow);
    return 1;
}

/* a pixel's words from the shadow at byte `k` after the source's start */
static void prov_src_word(const ProvSrc *ps, uint32_t k, uint32_t *top, uint32_t *below)
{
    uint32_t idx = ps->base + k;
    *top = (ps->top != NULL && idx < ps->ntop) ? ps->top[idx] : W16_PROV_NONE;
    *below = (ps->below != NULL && idx < ps->nbelow) ? ps->below[idx] : W16_PROV_NONE;
}

/* a bitmap pixel's words, its planes created only for words other than NONE */
static void prov_bmp_put(W16Bitmap *bm, uint32_t at, uint32_t top, uint32_t below)
{
    uint32_t *pt = top != W16_PROV_NONE ? w16_prov_store_top(&bm->prov) : bm->prov.top;
    uint32_t *pb = below != W16_PROV_NONE ? w16_prov_store_below(&bm->prov) : bm->prov.below;
    if (pt != NULL) {
        pt[at] = top;
    }
    if (pb != NULL) {
        pb[at] = below;
    }
}

/* the provenance work of an import into bm from `src`: 1 when the switch is on, bm has a colour
 * store and either the source has a shadow or bm already has planes to overwrite */
static int prov_import(const W16Bitmap *bm, vptr_t src, ProvSrc *ps)
{
    if (!w16_prov_on || bm->prov.n == 0u) {
        return 0;
    }
    (void)prov_src(src, ps);
    return ps->top != NULL || ps->below != NULL || bm->prov.top != NULL || bm->prov.below != NULL;
}

/* MODERN-40: k words from a source plane (NULL: none) from index idx on into dst, NONE past its n words (as
 * prov_src_word gives them) */
static void words_in(uint32_t *dst, const uint32_t *src, uint32_t n, uint32_t idx, uint32_t k)
{
    uint32_t have = src == NULL || idx >= n ? 0u : (n - idx < k ? n - idx : k);
    if (have != 0u) {
        memcpy(dst, src + idx, (size_t)have * sizeof *dst);
    }
    if (have < k) {
        memset(dst + have, 0, (size_t)(k - have) * sizeof *dst);     /* W16_PROV_NONE */
    }
}

/* Win16 bits (16-bit padded rows, huge pointer) -> the bitmap; returns the bytes consumed */
static uint32_t bits_in(W16Bitmap *bm, vptr_t src, uint32_t count)
{
    uint32_t rb = row_bytes(bm);
    uint32_t total = rb * (uint32_t)bm->h;
    uint32_t n = count < total ? count : total;
    uint32_t i;
    vptr_t p = src;
    ProvSrc ps;
    int prov = prov_import(bm, src, &ps);    /* MODERN-02a: one test while the switch is off */
    const uint8_t *span = n != 0u ? mem_span_rd(src, n) : NULL;
    if (span != NULL && !prov && bm->bpp == 8u) {
        /* MODERN-37: the loop's bytes in one selector (mem_span_rd): each row's first w bytes, as the loop stores
         * them (the loop's hp_add stays in the selector there) */
        uint32_t row;
        for (row = 0; row * rb < n; row++) {
            uint32_t have = n - row * rb;
            uint32_t k = have < (uint32_t)bm->w ? have : (uint32_t)bm->w;
            memcpy(bm->bits + row * (uint32_t)bm->w, span + row * rb, k);
        }
        return n;
    }
    if (span != NULL && prov && bm->bpp == 8u) {
        /* MODERN-40: the loop below with its words, row by row.  prov_bmp_put creates a plane at the first word
         * other than NONE and from then on writes every word; the pixels before it were not written and read NONE
         * (host_alloc's zeros, W16_PROV_NONE 0) as written: so the plane created first, when it exists already or
         * one of the stored pixels' words is not NONE, and every stored pixel's word written, gives the same planes.
         * The source words are the shadow's (prov_src: emulated memory's block planes, never the bitmap's own) */
        uint32_t row;
        uint32_t w = (uint32_t)bm->w;
        int want_t = bm->prov.top != NULL;
        int want_b = bm->prov.below != NULL;
        for (row = 0; row * rb < n && (!want_t || !want_b); row++) {
            uint32_t have = n - row * rb;
            uint32_t k = have < w ? have : w;
            uint32_t col;
            for (col = 0; col < k; col++) {
                uint32_t idx = ps.base + row * rb + col;
                if (!want_t && ps.top != NULL && idx < ps.ntop && ps.top[idx] != W16_PROV_NONE) {
                    want_t = 1;
                }
                if (!want_b && ps.below != NULL && idx < ps.nbelow && ps.below[idx] != W16_PROV_NONE) {
                    want_b = 1;
                }
            }
        }
        {
            uint32_t *pt = want_t ? w16_prov_store_top(&bm->prov) : NULL;
            uint32_t *pb = want_b ? w16_prov_store_below(&bm->prov) : NULL;
            for (row = 0; row * rb < n; row++) {
                uint32_t have = n - row * rb;
                uint32_t k = have < w ? have : w;
                uint32_t idx = ps.base + row * rb;
                memcpy(bm->bits + row * w, span + row * rb, k);
                if (pt != NULL) {
                    words_in(pt + row * w, ps.top, ps.ntop, idx, k);
                }
                if (pb != NULL) {
                    words_in(pb + row * w, ps.below, ps.nbelow, idx, k);
                }
            }
        }
        return n;
    }
    if (bm->bpp != 1u) {
        /* MODERN-37: the loop below row by row, without its division: the same bytes read in the same order, the
         * same pixels and words stored */
        uint32_t row;
        i = 0u;
        for (row = 0; row * rb < n; row++) {
            uint32_t end = n - row * rb < rb ? n - row * rb : rb;
            uint32_t col;
            for (col = 0; col < end; col++, i++) {
                uint8_t v = span != NULL ? span[i] : mem_rd8(p);
                if (col < (uint32_t)bm->w) {
                    bm->bits[row * (uint32_t)bm->w + col] = v;
                    if (prov) {
                        uint32_t pt;
                        uint32_t pb;
                        prov_src_word(&ps, i, &pt, &pb);
                        prov_bmp_put(bm, row * (uint32_t)bm->w + col, pt, pb);
                    }
                }
                if (span == NULL) {
                    p = hp_add(p, 1);
                }
            }
        }
        return n;
    }
    for (i = 0; i < n; i++) {
        uint8_t v;
        uint32_t row = i / rb;
        uint32_t col = i % rb;
        v = span != NULL ? span[i] : mem_rd8(p);  /* MODERN-37: the same bytes (mem_span_rd) */
        if (bm->bpp == 1u) {
            uint32_t b;
            for (b = 0; b < 8u; b++) {
                uint32_t x = col * 8u + b;
                if (x < (uint32_t)bm->w) {
                    bm->bits[row * (uint32_t)bm->w + x] = (uint8_t)((v >> (7u - b)) & 1u);
                }
            }
        } else if (col < (uint32_t)bm->w) {
            bm->bits[row * (uint32_t)bm->w + col] = v;
            if (prov) {
                uint32_t pt;
                uint32_t pb;
                prov_src_word(&ps, i, &pt, &pb);
                prov_bmp_put(bm, row * (uint32_t)bm->w + col, pt, pb);
            }
        }
        if (span == NULL) {
            p = hp_add(p, 1);                     /* MODERN-37: p is read only without the span */
        }
    }
    return n;
}

/* MODERN-02a: GetBitmapBits's export of bm's words into the shadow of the n bytes at dst (header) */
static void prov_export(const W16Bitmap *bm, vptr_t dst, uint32_t n)
{
    uint16_t first;
    uint32_t base;
    uint32_t rb = row_bytes(bm);
    uint32_t nt = 0u;
    uint32_t nb = 0u;
    uint32_t *dt;
    uint32_t *db;
    uint32_t i;
    if (w16_prov_addr(dst, &first, &base) != 0) {
        return;
    }
    /* the shadow's planes: created for the bitmap's planes, else only overwritten where they exist */
    dt = w16_prov_block_plane(first, 0, bm->prov.top != NULL, &nt);
    db = w16_prov_block_plane(first, 1, bm->prov.below != NULL, &nb);
    if (dt == NULL && db == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        uint32_t row = i / rb;
        uint32_t col = i % rb;
        uint32_t idx = base + i;
        uint32_t at = row * (uint32_t)bm->w + col;
        int px = bm->prov.n != 0u && col < (uint32_t)bm->w;    /* a colour pixel, not padding */
        if (dt != NULL && idx < nt) {
            dt[idx] = (px && bm->prov.top != NULL) ? bm->prov.top[at] : W16_PROV_NONE;
        }
        if (db != NULL && idx < nb) {
            db[idx] = (px && bm->prov.below != NULL) ? bm->prov.below[at] : W16_PROV_NONE;
        }
    }
}

static uint32_t bits_out(const W16Bitmap *bm, vptr_t dst, uint32_t count)
{
    uint32_t rb = row_bytes(bm);
    uint32_t total = rb * (uint32_t)bm->h;
    uint32_t n = count < total ? count : total;
    uint32_t i;
    vptr_t p = dst;
    if (w16_prov_on) {
        prov_export(bm, dst, n);              /* host memory only: before or after is the same */
    }
    for (i = 0; i < n; i++) {
        uint32_t row = i / rb;
        uint32_t col = i % rb;
        uint8_t v = 0;
        if (bm->bpp == 1u) {
            uint32_t b;
            for (b = 0; b < 8u; b++) {
                uint32_t x = col * 8u + b;
                if (x < (uint32_t)bm->w && bm->bits[row * (uint32_t)bm->w + x] != 0u) {
                    v = (uint8_t)(v | (0x80u >> b));
                }
            }
        } else if (col < (uint32_t)bm->w) {
            v = bm->bits[row * (uint32_t)bm->w + col];
        }
        mem_wr8(p, v);
        p = hp_add(p, 1);
    }
    return n;
}

uint16_t w16_CreateBitmap(int16_t nWidth, int16_t nHeight, uint16_t cbPlanes, uint16_t cbBits,
                          vptr_t lpvBits)
{
    uint16_t h;
    uint32_t depth = (uint32_t)cbPlanes * cbBits;
    W16Obj *o;
    if (depth != 1u && depth != 8u) {
        host_log("w16: CreateBitmap with a depth other than 1 or 8 refused");
        return 0;
    }
    h = w16_bitmap_new(nWidth, nHeight, (uint8_t)depth);
    if (h == 0u) {
        return 0;
    }
    o = w16_obj_kind(h, GO_BITMAP);
    if (lpvBits != 0u) {
        (void)bits_in(&o->u.bmp, lpvBits, 0xFFFFFFFFu);
    }
    W16_OBS_BITMAP(OBS_BMP_CREATE, h, 0u, NULL);
    return h;
}

uint16_t w16_CreateDIBitmap(uint16_t hdc, vptr_t lpbmih, uint32_t dwInit, vptr_t lpvBits, vptr_t lpbmi,
                            uint16_t fnColorUse)
{
    int32_t w;
    int32_t h;
    int32_t ah;
    uint16_t bits;
    uint32_t comp;
    uint16_t hbm;
    W16Obj *o;
    if (lpbmih == 0u) {
        return 0;
    }
    w = (int32_t)mem_rd32(fp_add(lpbmih, 4u));
    h = (int32_t)mem_rd32(fp_add(lpbmih, 8u));
    bits = mem_rd16(fp_add(lpbmih, 14u));
    comp = mem_rd32(fp_add(lpbmih, 16u));
    ah = (h >= -0x7FFF && h <= 0x7FFF) ? (h < 0 ? -h : h) : 0;   /* no INT32_MIN negation (F17) */
    if (bits != 8u || comp != 0u || mem_rd16(fp_add(lpbmih, 12u)) != 1u || w <= 0 || ah <= 0 ||
        w > 0x7FFF ||
        ((dwInit & 4u) != 0u && (fnColorUse != 0u || lpvBits == 0u || lpbmi == 0u))) {
        vm_fault(VM_FAULT_INTERNAL, bits, "CreateDIBitmap: only 8-bit BI_RGB DIBs with DIB_RGB_COLORS "
                 "are supported");
        return 0;
    }
    hbm = w16_bitmap_new((int16_t)w, (int16_t)ah, 8u);
    o = hbm != 0u ? w16_obj_kind(hbm, GO_BITMAP) : NULL;
    if (o != NULL && (dwInit & 4u) != 0u) {
        const W16Dc *dc = w16_dc(hdc);
        uint32_t size = mem_rd32(lpbmi);
        uint32_t used = mem_rd32(fp_add(lpbmi, 32u));
        uint32_t stride = ((uint32_t)w + 3u) & ~3u;
        uint8_t map[256];
        uint32_t i;
        int32_t y;
        ProvSrc ps;
        int prov = prov_import(&o->u.bmp, lpvBits, &ps);   /* MODERN-02a (header) */
        if (used == 0u || used > 256u) {
            used = 256u;
        }
        for (i = 0; i < 256u; i++) {
            map[i] = 0u;
        }
        for (i = 0; i < used; i++) {
            vptr_t q = hp_add(lpbmi, (int32_t)(size + 4u * i));
            uint32_t rgb = (uint32_t)mem_rd8(hp_add(q, 2)) | ((uint32_t)mem_rd8(hp_add(q, 1)) << 8) |
                           ((uint32_t)mem_rd8(q) << 16);
            map[i] = w16_color_phys(dc, rgb);
        }
        for (y = 0; y < ah; y++) {
            int32_t row = h > 0 ? ah - 1 - y : y;
            vptr_t p = hp_add(lpvBits, (int32_t)((uint32_t)y * stride));
            int32_t x;
            for (x = 0; x < w; x++) {
                o->u.bmp.bits[(uint32_t)row * (uint32_t)w + (uint32_t)x] = map[mem_rd8(p)];
                if (prov) {
                    uint32_t pt;
                    uint32_t pb;
                    prov_src_word(&ps, (uint32_t)y * stride + (uint32_t)x, &pt, &pb);
                    prov_bmp_put(&o->u.bmp, (uint32_t)row * (uint32_t)w + (uint32_t)x, pt, pb);
                }
                p = hp_add(p, 1);
            }
        }
    }
    if (hbm != 0u) {
        W16_OBS_BITMAP(OBS_BMP_CREATE, hbm, hdc, NULL);
    }
    return hbm;
}

int32_t w16_SetBitmapBits(uint16_t hbmp, uint32_t cBits, vptr_t lpvBits)
{
    W16Obj *o = w16_obj_kind(hbmp, GO_BITMAP);
    int32_t n;
    if (o == NULL || lpvBits == 0u) {
        return 0;
    }
    n = (int32_t)bits_in(&o->u.bmp, lpvBits, cBits);
    W16_OBS_BITMAP(OBS_BMP_BITS, hbmp, 0u, NULL);
    return n;
}

int32_t w16_GetBitmapBits(uint16_t hbm, int32_t cbBuffer, vptr_t lpvBits)
{
    W16Obj *o = w16_obj_kind(hbm, GO_BITMAP);
    if (o == NULL || lpvBits == 0u || cbBuffer <= 0) {
        return 0;
    }
    return (int32_t)bits_out(&o->u.bmp, lpvBits, (uint32_t)cbBuffer);
}

uint32_t w16_SetBitmapDimension(uint16_t hbmp, int16_t nWidth, int16_t nHeight)
{
    W16Obj *o = w16_obj_kind(hbmp, GO_BITMAP);
    uint32_t old;
    if (o == NULL) {
        return 0u;
    }
    old = ((uint32_t)(uint16_t)o->u.bmp.dim_y << 16) | (uint16_t)o->u.bmp.dim_x;
    o->u.bmp.dim_x = nWidth;
    o->u.bmp.dim_y = nHeight;
    return old;
}

uint32_t w16_GetBitmapDimension(uint16_t hbm)
{
    W16Obj *o = w16_obj_kind(hbm, GO_BITMAP);
    if (o == NULL) {
        return 0u;
    }
    return ((uint32_t)(uint16_t)o->u.bmp.dim_y << 16) | (uint16_t)o->u.bmp.dim_x;
}

/* ---- fonts and palettes -------------------------------------------------------------------------- */

uint16_t w16_CreateFontIndirect(vptr_t lplf)
{
    W16Obj *o;
    uint16_t h;
    uint8_t lf[50];
    mem_read_bytes(lplf, lf, 50u);
    h = obj_new(GO_FONT, &o);
    if (h != 0u) {
        memcpy(o->u.font.lf, lf, 50u);
        o->u.font.face = w16_font_match(lf);
    }
    return h;
}

uint16_t w16_CreatePalette(vptr_t lplgpl)
{
    uint16_t n = mem_rd16(fp_add(lplgpl, 2u));
    W16Obj *o;
    uint16_t h;
    if (n == 0u || n > 256u) {
        return 0;               /* choice: GDI palettes hold 1..256 entries */
    }
    h = obj_new(GO_PALETTE, &o);
    if (h != 0u) {
        o->u.pal.n = n;
        o->u.pal.e = (uint8_t *)host_alloc(4u * (size_t)n);
        mem_read_bytes(fp_add(lplgpl, 4u), o->u.pal.e, 4u * (uint32_t)n);
        W16_OBS_PAL(OBS_PAL_SET, h, 0u, n, 0u, 0u, 0u);
    }
    return h;
}

/* ---- deletion and selection ------------------------------------------------------------------- */

int w16_dc_uses(uint16_t h);   /* gdi_dc.c */

int16_t w16_DeleteObject(uint16_t hgdiobj)
{
    W16Obj *o = w16_obj(hgdiobj);
    if (o == NULL) {
        return 0;
    }
    if (o->stock) {
        return 1;
    }
    if (w16_dc_uses(hgdiobj) || (o->kind == GO_BITMAP && o->u.bmp.dc != 0u)) {
        host_log("w16: DeleteObject of an object selected into a DC refused");
        return 0;
    }
    if (o->kind == GO_PALETTE) {
        w16_palette_deleted(hgdiobj);
    }
    if (o->kind == GO_BITMAP) {
        W16_OBS_BITMAP(OBS_BMP_DELETE, hgdiobj, 0u, NULL);   /* while its record exists */
    }
    obj_free(hgdiobj);
    return 1;
}

uint16_t w16_SelectObject(uint16_t hdc, uint16_t hgdiobj)
{
    W16Dc *dc = w16_dc(hdc);
    W16Obj *o = w16_obj(hgdiobj);
    uint16_t old = 0;
    if (dc == NULL || o == NULL) {
        return 0;
    }
    switch (o->kind) {
    case GO_PEN:
        old = dc->pen;
        dc->pen = hgdiobj;
        break;
    case GO_BRUSH:
        old = dc->brush;
        dc->brush = hgdiobj;
        break;
    case GO_FONT:
        old = dc->font;
        dc->font = hgdiobj;
        break;
    case GO_BITMAP: {
        W16Obj *ob;
        if (dc->kind != DCK_MEMORY) {
            return 0;
        }
        if (o->u.bmp.dc != 0u && o->u.bmp.dc != hdc) {
            return 0;
        }
        old = dc->bitmap;
        ob = w16_obj_kind(old, GO_BITMAP);
        if (ob != NULL) {
            ob->u.bmp.dc = 0u;
        }
        o->u.bmp.dc = hdc;
        dc->bitmap = hgdiobj;
        break;
    }
    default:
        return 0;
    }
    return old;
}

uint16_t w16_SelectPalette(uint16_t hdc, uint16_t hpal, int16_t fPalBack)
{
    W16Dc *dc = w16_dc(hdc);
    uint16_t old;
    (void)fPalBack;             /* one task: always the foreground application */
    if (dc == NULL || w16_obj_kind(hpal, GO_PALETTE) == NULL) {
        return 0;
    }
    old = dc->palette;
    dc->palette = hpal;
    W16_OBS_PAL(OBS_PAL_SELECT, hpal, 0u, 0u, hdc, 0u, dc->hwnd);
    return old;
}
