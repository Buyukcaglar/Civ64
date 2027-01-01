/*
 * psnes_ppu.c - the SNES picture unit (psnes_ppu.h; OPT-GFX-SNES-01/02, docs/snes-graphics-record.md 3). The
 * registers' meanings, the layer orders and the colour arithmetic are the hardware's (hardware fact).
 */
#include <string.h>

#include "psnes_ppu.h"

enum { L_BG1, L_BG2, L_BG3, L_BG4, L_OBJ, L_BACK };

/* the front-to-back orders: a BG as layer * 2 + priority, an object priority as 8 + priority; FFh ends */
static const uint8_t k_order0[] = {11, 1, 3, 10, 0, 2, 9, 5, 7, 8, 4, 6, 0xFF};
static const uint8_t k_order1[] = {11, 1, 3, 10, 0, 2, 9, 5, 8, 4, 0xFF};
static const uint8_t k_order1h[] = {5, 11, 10, 1, 3, 9, 0, 2, 8, 4, 0xFF};
static const uint8_t k_order2[] = {11, 1, 10, 3, 9, 0, 8, 2, 0xFF};
static const uint8_t k_order7[] = {11, 10, 3, 9, 0, 8, 2, 0xFF};

/* the object sizes of OBSEL bits 5..7: small w, h, large w, h */
static const uint8_t k_obj_size[8][4] = {
    {8, 8, 16, 16}, {8, 8, 32, 32}, {8, 8, 64, 64}, {16, 16, 32, 32},
    {16, 16, 64, 64}, {32, 32, 64, 64}, {16, 32, 32, 64}, {16, 32, 32, 32}};

void psnes_ppu_reset(PsnesPpu *p)
{
    memset(p, 0, sizeof *p);
    p->inidisp = 0x80u;
    p->mosaic_start = 1u;
}

uint32_t psnes_ppu_xrgb(uint16_t bgr)
{
    uint32_t r = bgr & 31u, g = (bgr >> 5) & 31u, b = (bgr >> 10) & 31u;
    return ((r << 3 | r >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
}

static int16_t sign13(unsigned v)
{
    v &= 0x1FFFu;
    return (int16_t)((v & 0x1000u) != 0u ? (int)v - 0x2000 : (int)v);
}

/* VMAIN's address translation (bits 2..3) and increment (bits 0..1) */
static uint16_t vaddr(const PsnesPpu *p)
{
    unsigned a = p->vmadd;
    switch ((p->vmain >> 2) & 3u) {
    case 1: a = (a & 0xFF00u) | ((a & 0x001Fu) << 3) | ((a >> 5) & 7u); break;
    case 2: a = (a & 0xFE00u) | ((a & 0x003Fu) << 3) | ((a >> 6) & 7u); break;
    case 3: a = (a & 0xFC00u) | ((a & 0x007Fu) << 3) | ((a >> 7) & 7u); break;
    default: break;
    }
    return (uint16_t)(a & 0x7FFFu);
}

static void vinc(PsnesPpu *p)
{
    static const uint16_t k_inc[4] = {1u, 32u, 128u, 128u};
    p->vmadd = (uint16_t)(p->vmadd + k_inc[p->vmain & 3u]);
}

void psnes_ppu_write(PsnesPpu *p, uint16_t addr, uint8_t v)
{
    unsigned i;
    switch (addr) {
    case 0x2100: p->inidisp = v; break;
    case 0x2101: p->obsel = v; break;
    case 0x2102:
        p->oamadd = (uint16_t)((p->oamadd & 0x8100u) | v);
        p->oamaddr = (uint16_t)((p->oamadd & 0x1FFu) << 1);
        break;
    case 0x2103:
        p->oamadd = (uint16_t)((p->oamadd & 0x00FFu) | ((unsigned)(v & 1u) << 8) | ((unsigned)(v & 0x80u) << 8));
        p->oamaddr = (uint16_t)((p->oamadd & 0x1FFu) << 1);
        break;
    case 0x2104:
        if (p->oamaddr < 0x200u) {
            if ((p->oamaddr & 1u) == 0u) {
                p->oam_latch = v;
            } else {
                p->oam[p->oamaddr - 1u] = p->oam_latch;
                p->oam[p->oamaddr] = v;
            }
        } else {
            p->oam[0x200u + (p->oamaddr & 0x1Fu)] = v;
        }
        p->oamaddr = (uint16_t)((p->oamaddr + 1u) & 0x3FFu);
        break;
    case 0x2105: p->bgmode = v; break;
    case 0x2106: p->mosaic = v; break;
    case 0x2107: case 0x2108: case 0x2109: case 0x210A: p->bgsc[addr - 0x2107u] = v; break;
    case 0x210B: case 0x210C: p->bgnba[addr - 0x210Bu] = v; break;
    case 0x210D: case 0x210F: case 0x2111: case 0x2113:
        i = (addr - 0x210Du) / 2u;
        if (addr == 0x210D) {
            p->m7h = sign13((unsigned)v << 8 | p->m7_latch);
            p->m7_latch = v;
        }
        p->hofs[i] = (uint16_t)((((unsigned)v << 8) | (p->bgofs_latch & ~7u) | ((p->hofs[i] >> 8) & 7u)) & 0x3FFu);
        p->bgofs_latch = v;
        break;
    case 0x210E: case 0x2110: case 0x2112: case 0x2114:
        i = (addr - 0x210Eu) / 2u;
        if (addr == 0x210E) {
            p->m7v = sign13((unsigned)v << 8 | p->m7_latch);
            p->m7_latch = v;
        }
        p->vofs[i] = (uint16_t)((((unsigned)v << 8) | p->bgofs_latch) & 0x3FFu);
        p->bgofs_latch = v;
        break;
    case 0x2115: p->vmain = v; break;
    case 0x2116: case 0x2117:
        p->vmadd = addr == 0x2116 ? (uint16_t)((p->vmadd & 0xFF00u) | v) : (uint16_t)((p->vmadd & 0x00FFu) | v << 8);
        p->vram_read = p->vram[vaddr(p)];
        break;
    case 0x2118: case 0x2119: {
        uint16_t a = vaddr(p);
        p->vram[a] = addr == 0x2118 ? (uint16_t)((p->vram[a] & 0xFF00u) | v)
                                    : (uint16_t)((p->vram[a] & 0x00FFu) | (unsigned)v << 8);
        if (((p->vmain & 0x80u) != 0u) == (addr == 0x2119)) vinc(p);
        break;
    }
    case 0x211A: p->m7sel = v; break;
    case 0x211B: case 0x211C: case 0x211D: case 0x211E: case 0x211F: case 0x2120: {
        int16_t w = (int16_t)((unsigned)v << 8 | p->m7_latch);
        p->m7_latch = v;
        if (addr == 0x211B) p->m7a = w;
        if (addr == 0x211C) { p->m7b = w; p->m7b_last = v; }
        if (addr == 0x211D) p->m7c = w;
        if (addr == 0x211E) p->m7d = w;
        if (addr == 0x211F) p->m7x = sign13((uint16_t)w);
        if (addr == 0x2120) p->m7y = sign13((uint16_t)w);
        break;
    }
    case 0x2121: p->cgadd = v; p->cg_high = 0u; break;
    case 0x2122:
        if (p->cg_high == 0u) {
            p->cg_latch = v;
            p->cg_high = 1u;
        } else {
            p->cgram[p->cgadd] = (uint16_t)((p->cg_latch | (unsigned)v << 8) & 0x7FFFu);
            p->cgadd++;
            p->cg_high = 0u;
        }
        break;
    case 0x2123: p->w12sel = v; break;
    case 0x2124: p->w34sel = v; break;
    case 0x2125: p->wobjsel = v; break;
    case 0x2126: case 0x2127: case 0x2128: case 0x2129: p->wh[addr - 0x2126u] = v; break;
    case 0x212A: p->wbglog = v; break;
    case 0x212B: p->wobjlog = v; break;
    case 0x212C: p->tm = v; break;
    case 0x212D: p->ts = v; break;
    case 0x212E: p->tmw = v; break;
    case 0x212F: p->tsw = v; break;
    case 0x2130: p->cgwsel = v; break;
    case 0x2131: p->cgadsub = v; break;
    case 0x2132:
        if (v & 0x20u) p->coldata = (uint16_t)((p->coldata & ~0x001Fu) | (v & 31u));
        if (v & 0x40u) p->coldata = (uint16_t)((p->coldata & ~0x03E0u) | (unsigned)(v & 31u) << 5);
        if (v & 0x80u) p->coldata = (uint16_t)((p->coldata & ~0x7C00u) | (unsigned)(v & 31u) << 10);
        break;
    case 0x2133: p->setini = v; break;
    default: break;
    }
}

uint8_t psnes_ppu_read(PsnesPpu *p, uint16_t addr, int *ok)
{
    int32_t m = (int32_t)p->m7a * (int8_t)p->m7b_last;
    uint8_t v = 0;
    *ok = 1;
    switch (addr) {
    case 0x2134: v = (uint8_t)m; break;
    case 0x2135: v = (uint8_t)(m >> 8); break;
    case 0x2136: v = (uint8_t)(m >> 16); break;
    case 0x2138:
        v = p->oamaddr < 0x200u ? p->oam[p->oamaddr] : p->oam[0x200u + (p->oamaddr & 0x1Fu)];
        p->oamaddr = (uint16_t)((p->oamaddr + 1u) & 0x3FFu);
        break;
    case 0x2139: case 0x213A:
        v = addr == 0x2139 ? (uint8_t)p->vram_read : (uint8_t)(p->vram_read >> 8);
        if (((p->vmain & 0x80u) != 0u) == (addr == 0x213A)) {
            p->vram_read = p->vram[vaddr(p)];
            vinc(p);
        }
        break;
    case 0x213B:
        if (p->cg_high == 0u) {
            v = (uint8_t)p->cgram[p->cgadd];
            p->cg_high = 1u;
        } else {
            v = (uint8_t)((p->cgram[p->cgadd] >> 8) & 0x7Fu);
            p->cgadd++;
            p->cg_high = 0u;
        }
        break;
    default: *ok = 0; break;
    }
    return v;
}

void psnes_ppu_vblank(PsnesPpu *p)
{
    if ((p->inidisp & 0x80u) == 0u) p->oamaddr = (uint16_t)((p->oamadd & 0x1FFu) << 1);
}

/* ---- one line's layers: a colour index (0 transparent) and a priority per pixel ---- */

typedef struct Layer {
    uint8_t col[PSNES_PPU_W];
    uint8_t pri[PSNES_PPU_W];
    uint8_t on;
} Layer;

/* the bits a pixel of BG `bg` has in `mode` (0: none) */
static int bg_bpp(int mode, int bg)
{
    static const uint8_t k_bpp[8][4] = {
        {2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
        {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}, {8, 0, 0, 0}};
    return k_bpp[mode][bg];
}

static int mosaic_line(const PsnesPpu *p, int bg, int n)
{
    int size = (p->mosaic >> 4) + 1, start = p->mosaic_start;
    if ((p->mosaic & (1u << bg)) == 0u || size == 1 || n < start) return n;
    return start + (n - start) / size * size;
}

static void bg_line(const PsnesPpu *p, int bg, int n, Layer *l)
{
    int mode = p->bgmode & 7, bpp = bg_bpp(mode, bg), x;
    int big = (p->bgmode >> (4 + bg)) & 1, s = big ? 16 : 8, hires = mode == 5 || mode == 6;
    unsigned sc = p->bgsc[bg], map = (sc & 0xFCu) << 8;
    unsigned chr = (unsigned)((bg & 1) ? p->bgnba[bg >> 1] >> 4 : p->bgnba[bg >> 1] & 0x0Fu) << 12;
    int wpx = ((sc & 1u) ? 64 : 32) * s, hpx = ((sc & 2u) ? 64 : 32) * s;
    int msize = (p->mosaic & (1u << bg)) ? (p->mosaic >> 4) + 1 : 1;
    int by = (mosaic_line(p, bg, n) + p->vofs[bg]) % hpx;
    unsigned words = (unsigned)bpp * 4u, palbase = mode == 0 ? (unsigned)bg * 32u : 0u;
    if (hires) s = 16;
    l->on = 1u;
    if (msize == 1 && !hires) {
        /* without mosaic or hi-res, a character's row at a time: the same pixels as the loop below */
        int ty = by / s, py0 = by % s;
        unsigned row = map + (unsigned)(ty & 31) * 32u + (ty >= 32 ? ((sc & 1u) ? 0x800u : 0x400u) : 0u);
        x = 0;
        while (x < PSNES_PPU_W) {
            int bx = (x + p->hofs[bg]) % wpx, tx = bx / s, ux = bx % s, run = 8 - (ux & 7), k, px, py = py0;
            unsigned e = p->vram[(row + (unsigned)(tx & 31) + (tx >= 32 ? 0x400u : 0u)) & 0x7FFFu];
            unsigned tile = e & 0x3FFu, a, w0, w1 = 0u, w2 = 0u, w3 = 0u, pal, pri = (e >> 13) & 1u;
            int hflip = (e & 0x4000u) != 0u;
            px = hflip ? s - 1 - ux : ux;
            if (e & 0x8000u) py = s - 1 - py;
            if (px >= 8) tile = (tile + 1u) & 0x3FFu;
            if (py >= 8) tile = (tile + 16u) & 0x3FFu;
            a = chr + tile * words + (unsigned)(py & 7);
            w0 = p->vram[a & 0x7FFFu];
            if (bpp >= 4) w1 = p->vram[(a + 8u) & 0x7FFFu];
            if (bpp == 8) {
                w2 = p->vram[(a + 16u) & 0x7FFFu];
                w3 = p->vram[(a + 24u) & 0x7FFFu];
            }
            pal = bpp == 2 ? palbase + ((e >> 10) & 7u) * 4u : bpp == 4 ? ((e >> 10) & 7u) * 16u : 0u;
            for (k = 0; k < run && x < PSNES_PPU_W; k++, x++) {
                int sh = hflip ? (ux + k) & 7 : 7 - ((ux + k) & 7);
                unsigned c = ((w0 >> sh) & 1u) | (((w0 >> (sh + 8)) & 1u) << 1);
                if (bpp >= 4) c |= (((w1 >> sh) & 1u) << 2) | (((w1 >> (sh + 8)) & 1u) << 3);
                if (bpp == 8)
                    c |= (((w2 >> sh) & 1u) << 4) | (((w2 >> (sh + 8)) & 1u) << 5) | (((w3 >> sh) & 1u) << 6) |
                         (((w3 >> (sh + 8)) & 1u) << 7);
                if (c == 0u) {
                    l->col[x] = 0u;
                    continue;
                }
                l->col[x] = (uint8_t)(pal + c);
                l->pri[x] = (uint8_t)pri;
            }
        }
        return;
    }
    for (x = 0; x < PSNES_PPU_W; x++) {
        int sx = x - x % msize, bx, tx, ty, px, py;
        unsigned addr, e, tile, a, w, c = 0;
        if (hires) sx *= 2;
        bx = (sx + p->hofs[bg]) % wpx;
        tx = bx / s;
        ty = by / s;
        addr = map + (unsigned)(ty & 31) * 32u + (unsigned)(tx & 31);
        if (tx >= 32) addr += 0x400u;
        if (ty >= 32) addr += (sc & 1u) ? 0x800u : 0x400u;
        e = p->vram[addr & 0x7FFFu];
        px = bx % s;
        py = by % s;
        if (e & 0x4000u) px = s - 1 - px;
        if (e & 0x8000u) py = s - 1 - py;
        tile = e & 0x3FFu;
        if (px >= 8) tile = (tile + 1u) & 0x3FFu;
        if (py >= 8) tile = (tile + 16u) & 0x3FFu;
        px &= 7;
        py &= 7;
        a = chr + tile * words + (unsigned)py;
        w = p->vram[a & 0x7FFFu];
        c = ((w >> (7 - px)) & 1u) | (((w >> (15 - px)) & 1u) << 1);
        if (bpp >= 4) {
            w = p->vram[(a + 8u) & 0x7FFFu];
            c |= (((w >> (7 - px)) & 1u) << 2) | (((w >> (15 - px)) & 1u) << 3);
        }
        if (bpp == 8) {
            w = p->vram[(a + 16u) & 0x7FFFu];
            c |= (((w >> (7 - px)) & 1u) << 4) | (((w >> (15 - px)) & 1u) << 5);
            w = p->vram[(a + 24u) & 0x7FFFu];
            c |= (((w >> (7 - px)) & 1u) << 6) | (((w >> (15 - px)) & 1u) << 7);
        }
        if (c == 0u) {
            l->col[x] = 0u;
            continue;
        }
        if (bpp == 2) c = palbase + ((e >> 10) & 7u) * 4u + c;
        else if (bpp == 4) c = ((e >> 10) & 7u) * 16u + c;
        l->col[x] = (uint8_t)c;
        l->pri[x] = (uint8_t)((e >> 13) & 1u);
    }
}

static int m7clip(int v)
{
    return (v & 0x2000) ? (v | ~1023) : (v & 1023);
}

/* mode 7: BG1 (8 bits) or, ext, BG2 (7 bits and the priority) */
static void m7_line(const PsnesPpu *p, int n, int ext, Layer *l)
{
    int a = p->m7a, b = p->m7b, c = p->m7c, d = p->m7d, cx = p->m7x, cy = p->m7y;
    int y = mosaic_line(p, ext ? 1 : 0, n), x, over = p->m7sel >> 6;
    int msize = (p->mosaic & (ext ? 2u : 1u)) ? (p->mosaic >> 4) + 1 : 1;
    int psx, psy;
    if (p->m7sel & 2u) y = 255 - y;
    psx = ((a * m7clip(p->m7h - cx)) & ~63) + ((b * m7clip(p->m7v - cy)) & ~63) + ((b * y) & ~63) + (cx << 8);
    psy = ((c * m7clip(p->m7h - cx)) & ~63) + ((d * m7clip(p->m7v - cy)) & ~63) + ((d * y) & ~63) + (cy << 8);
    for (x = 0; x < PSNES_PPU_W; x++) {
        int sx = x - x % msize, px, py;
        unsigned tile, pix;
        if (p->m7sel & 1u) sx = 255 - sx;
        px = (psx + a * sx) >> 8;
        py = (psy + c * sx) >> 8;
        if (((px | py) & ~1023) != 0 && over >= 2) {
            if (over == 2) {
                l->col[x] = 0u;
                continue;
            }
            tile = 0u;
        } else {
            tile = p->vram[((unsigned)(py >> 3) & 127u) * 128u + ((unsigned)(px >> 3) & 127u)] & 0xFFu;
        }
        pix = p->vram[(tile * 64u + (unsigned)(py & 7) * 8u + (unsigned)(px & 7)) & 0x7FFFu] >> 8;
        if (ext) {
            l->col[x] = (uint8_t)(pix & 0x7Fu);
            l->pri[x] = (uint8_t)(pix >> 7);
        } else {
            l->col[x] = (uint8_t)pix;
            l->pri[x] = 0u;
        }
    }
    l->on = 1u;
}

static void obj_line(const PsnesPpu *p, int n, Layer *l)
{
    unsigned base = (unsigned)(p->obsel & 7u) << 13, gap = (((unsigned)(p->obsel >> 3) & 3u) + 1u) << 12;
    const uint8_t *sz = k_obj_size[p->obsel >> 5];
    int first = (p->oamadd & 0x8000u) ? (p->oamadd >> 1) & 0x7F : 0, list[32], count = 0, i;
    memset(l->col, 0, sizeof l->col);
    for (i = 0; i < 128 && count < 32; i++) {
        int s = (first + i) & 127, hi = p->oam[0x200 + s / 4] >> ((s & 3) * 2);
        int x = p->oam[s * 4] | ((hi & 1) << 8), y = p->oam[s * 4 + 1], h = sz[(hi & 2) ? 3 : 1];
        int w = sz[(hi & 2) ? 2 : 0];
        if (x >= 256) x -= 512;
        if (((n - 1 - y) & 0xFF) >= h) continue;
        if (x <= -w || x >= 256) continue;
        list[count++] = s;
    }
    for (i = count - 1; i >= 0; i--) {
        int s = list[i], hi = p->oam[0x200 + s / 4] >> ((s & 3) * 2), big = (hi & 2) != 0;
        int x = p->oam[s * 4] | ((hi & 1) << 8), y = p->oam[s * 4 + 1], cx;
        int w = sz[big ? 2 : 0], h = sz[big ? 3 : 1], r = (n - 1 - y) & 0xFF;
        unsigned tile = p->oam[s * 4 + 2], at = p->oam[s * 4 + 3];
        if (x >= 256) x -= 512;
        if (at & 0x80u) r = h - 1 - r;
        for (cx = 0; cx < w; cx++) {
            int sx = x + cx, col = (at & 0x40u) ? w - 1 - cx : cx;
            unsigned ch, addr, wd, c;
            if (sx < 0 || sx >= PSNES_PPU_W) continue;
            ch = ((((tile >> 4) + (unsigned)(r >> 3)) & 0x0Fu) << 4) | ((tile + (unsigned)(col >> 3)) & 0x0Fu);
            addr = base + ((at & 1u) ? gap : 0u) + ch * 16u + (unsigned)(r & 7);
            wd = p->vram[addr & 0x7FFFu];
            c = ((wd >> (7 - (col & 7))) & 1u) | (((wd >> (15 - (col & 7))) & 1u) << 1);
            wd = p->vram[(addr + 8u) & 0x7FFFu];
            c |= (((wd >> (7 - (col & 7))) & 1u) << 2) | (((wd >> (15 - (col & 7))) & 1u) << 3);
            if (c == 0u) continue;
            l->col[sx] = (uint8_t)(128u + ((at >> 1) & 7u) * 16u + c);
            l->pri[sx] = (uint8_t)((at >> 4) & 3u);
        }
    }
    l->on = 1u;
}

/* window: a layer's 4-bit selection (bit 0 W1 inverted, 1 W1 on, 2 W2 inverted, 3 W2 on) and logic at x */
static int win_in(const PsnesPpu *p, unsigned sel, unsigned logic, int x)
{
    int in1 = x >= p->wh[0] && x <= p->wh[1], in2 = x >= p->wh[2] && x <= p->wh[3];
    if (sel & 1u) in1 = !in1;
    if (sel & 4u) in2 = !in2;
    if ((sel & 0x0Au) == 0u) return 0;
    if ((sel & 0x0Au) == 0x02u) return in1;
    if ((sel & 0x0Au) == 0x08u) return in2;
    switch (logic & 3u) {
    case 0: return in1 | in2;
    case 1: return in1 & in2;
    case 2: return in1 ^ in2;
    default: return !(in1 ^ in2);
    }
}

static int layer_win(const PsnesPpu *p, int layer, int x)
{
    unsigned sel, logic;
    switch (layer) {
    case L_BG1: sel = p->w12sel & 15u; logic = p->wbglog; break;
    case L_BG2: sel = p->w12sel >> 4; logic = p->wbglog >> 2; break;
    case L_BG3: sel = p->w34sel & 15u; logic = p->wbglog >> 4; break;
    case L_BG4: sel = p->w34sel >> 4; logic = p->wbglog >> 6; break;
    case L_OBJ: sel = p->wobjsel & 15u; logic = p->wobjlog; break;
    default: sel = p->wobjsel >> 4; logic = p->wobjlog >> 2; break;   /* the colour window */
    }
    return win_in(p, sel, logic, x);
}

/* the front pixel of the screen with layers `mask` and window masks `wmask` at x: its colour index and layer */
static int front(const PsnesPpu *p, const Layer *ls, const uint8_t *order, unsigned mask, unsigned wmask, int x,
                 int *layer)
{
    int i;
    for (i = 0; order[i] != 0xFFu; i++) {
        int code = order[i], lay = code >= 8 ? L_OBJ : code / 2, pri = code >= 8 ? code - 8 : code & 1;
        const Layer *l = &ls[lay];
        if ((mask & (1u << lay)) == 0u || !l->on || l->col[x] == 0u || l->pri[x] != pri) continue;
        if ((wmask & (1u << lay)) != 0u && layer_win(p, lay, x)) continue;
        *layer = lay;
        return l->col[x];
    }
    *layer = L_BACK;
    return 0;
}

static uint16_t colour_of(const PsnesPpu *p, int layer, int col)
{
    int mode = p->bgmode & 7;
    if (layer == L_BACK) return p->cgram[0];
    if ((p->cgwsel & 1u) != 0u && layer == L_BG1 && (mode == 3 || mode == 4 || mode == 7))
        return (uint16_t)(((col & 7) << 2) | (((col >> 3) & 7) << 7) | (((col >> 6) & 3) << 13));   /* direct */
    return p->cgram[col];
}

void psnes_ppu_line(const PsnesPpu *p, int n, uint32_t *out)
{
    Layer ls[5];
    int mode = p->bgmode & 7, x, bg, bright = p->inidisp & 15;
    const uint8_t *order;
    unsigned use = p->tm | p->ts;
    if ((p->inidisp & 0x80u) != 0u) {
        for (x = 0; x < PSNES_PPU_W; x++) out[x] = 0u;
        return;
    }
    memset(ls, 0, sizeof ls);
    if (mode == 7) {
        if (use & 1u) m7_line(p, n, 0, &ls[L_BG1]);
        if ((use & 2u) && (p->setini & 0x40u)) m7_line(p, n, 1, &ls[L_BG2]);
    } else {
        for (bg = 0; bg < 4; bg++)
            if ((use & (1u << bg)) && bg_bpp(mode, bg) != 0) bg_line(p, bg, n, &ls[bg]);
    }
    if (use & 0x10u) obj_line(p, n, &ls[L_OBJ]);
    order = mode == 0 ? k_order0 : mode == 1 ? ((p->bgmode & 8u) ? k_order1h : k_order1) : mode == 7 ? k_order7
                                                                                                   : k_order2;
    for (x = 0; x < PSNES_PPU_W; x++) {
        int ml, sl = L_BACK, mc = front(p, ls, order, p->tm, p->tmw, x, &ml), sc = 0;
        int clip = (p->cgwsel >> 6) & 3, prev = (p->cgwsel >> 4) & 3;
        int cw = (clip == 1 || clip == 2 || prev == 1 || prev == 2) && layer_win(p, -1, x);   /* the colour window */
        int black = clip == 3 || (clip == 2 && cw) || (clip == 1 && !cw);
        int math = prev == 0 || (prev == 1 && cw) || (prev == 2 && !cw);
        uint16_t m = colour_of(p, ml, mc), s;
        unsigned r, g, b;
        int lay_bit = ml == L_BACK ? 5 : ml;
        if (black) m = 0u;
        if (math && (p->cgadsub & (1u << lay_bit)) && (ml != L_OBJ || mc >= 0xC0)) {
            int half = (p->cgadsub & 0x40u) != 0u && !black;
            if (p->cgwsel & 2u) {
                sc = front(p, ls, order, p->ts, p->tsw, x, &sl);
                s = sl == L_BACK ? p->coldata : colour_of(p, sl, sc);
                if (sl == L_BACK) half = 0;
            } else {
                s = p->coldata;
            }
            if (p->cgadsub & 0x80u) {
                int rr = (int)(m & 31u) - (int)(s & 31u), gg = (int)((m >> 5) & 31u) - (int)((s >> 5) & 31u);
                int bb = (int)((m >> 10) & 31u) - (int)((s >> 10) & 31u);
                if (rr < 0) rr = 0;
                if (gg < 0) gg = 0;
                if (bb < 0) bb = 0;
                r = (unsigned)rr;
                g = (unsigned)gg;
                b = (unsigned)bb;
                if (half) { r >>= 1; g >>= 1; b >>= 1; }
            } else {
                r = (m & 31u) + (s & 31u);
                g = ((m >> 5) & 31u) + ((s >> 5) & 31u);
                b = ((m >> 10) & 31u) + ((s >> 10) & 31u);
                if (half) { r >>= 1; g >>= 1; b >>= 1; }
                if (r > 31u) r = 31u;
                if (g > 31u) g = 31u;
                if (b > 31u) b = 31u;
            }
            m = (uint16_t)(r | g << 5 | b << 10);
        }
        r = m & 31u;
        g = (m >> 5) & 31u;
        b = (m >> 10) & 31u;
        if (bright != 15) {
            r = r * (unsigned)bright / 15u;
            g = g * (unsigned)bright / 15u;
            b = b * (unsigned)bright / 15u;
        }
        out[x] = psnes_ppu_xrgb((uint16_t)(r | g << 5 | b << 10));
    }
}
