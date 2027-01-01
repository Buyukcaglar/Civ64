/*
 * psnes_cityview.c - the SNES graphics' city picture (psnes_cityview.h; docs/snes-graphics-record.md 24).
 *
 * The picture is composed as the cartridge composes it (C1:3942, mode 0) in a copy of its work bank 7F: the
 * backdrop's tiles (a 32 x 28 map of the city's size, C1:320C), then each slot's object blended in slot order
 * (C1:35CC: the object's 8-bit tiles, packed by C6:0000 or raw, their pixels with a low nibble 0 transparent).  The
 * slots are filled as C1:376C (improvements), C1:37F8 (wonders), C1:384B (the huts, level by level of the city's
 * size) and C1:3E3C (the citizens) fill them.  BG2 holds the box (D0:B528's tiles, D0:B728's map), the name in the
 * in-game font and the year in the big digits (CC:4C67).  The core's city view is followed from ShowCityView's
 * entry to its exit; nothing of the core is written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "pamiga_core.h"
#include "psnes_cityview.h"
#include "psnes_menu.h"
#include "psnes_names.h"
#include "psnes_play.h"
#include "w16_obs.h"

#define ROM(b, o) ((uint32_t)(b) << 16 | (uint32_t)(o))
#define BACKDROP ROM(0xC1, 0x320C)      /* the backdrop maps (bank CF) of the sizes 0..28 */
#define TILES ROM(0xCF, 0x62B1)         /* the backdrop's tiles 000h..0BFh (64 bytes each) */
#define TILES_HI ROM(0xCF, 0xA6B1)      /* its tiles 0C0h.., */
#define TILES_ROADS ROM(0xCF, 0x92B1)   /* the same once the owner knows the cartridge's advance 59 */
#define OBJECTS ROM(0xC1, 0x2834)       /* 7 bytes each: the tiles' address (3), width, height (words) */
#define SPECIALIST ROM(0xC1, 0x2A95)    /* the entertainer's, taxman's and scientist's objects + 1 */
#define SLOTS ROM(0xC1, 0x2A98)         /* the slots' places: two words, their sum the place below the object */
#define BUILDING_SLOTS ROM(0xC1, 0x2CE8)    /* by the layout's bits 4..7: the improvements' slots (21 bytes) */
#define WONDER_SLOTS ROM(0xC1, 0x2E58)  /* the same for the wonders */
#define HUT_OBJECTS ROM(0xC1, 0x2F9E)   /* the huts' objects + 1 by variant and kind */
#define HUT_KINDS ROM(0xC1, 0x2FBB)     /* by the hut's number: two kinds (bits 0..3, 4..7: the layout's bit 3) */
#define HUT_LISTS ROM(0xC1, 0x301B)     /* by the layout's bits 1, 2: the levels' slot groups (FEh, FFh ended) */
#define PALETTES ROM(0xD1, 0xBB5F)      /* the colour sets (bank D1); the picture's is set 1 */
#define BOX_STEPS ROM(0xD1, 0xB99B)     /* the box's copies by step 1..10 */
#define BOX_TILES ROM(0xD0, 0xB528)     /* BG2 tiles 0C0h..0CFh */
#define DIGITS ROM(0xCC, 0x4C67)        /* packed; from its 200h, BG2 tiles 090h..0BFh (the big digits, BC, AD) */
#define ROM_END ROM(0xD3, 0x0000)
#define HUT_LEVELS 28                   /* each list's levels */
#define WORK 0xE000u                    /* the work bank's unpacking place, below the bitmap */
#define BITMAP 0xE000u                  /* the bitmap's bytes: 32 x 28 tiles of 64 */
#define BG1_MAP 0x7000u                 /* VRAM words */
#define BG2_MAP 0x7400u
#define BG2_DIGITS 0x7900u
#define BG2_BOX 0x7C00u
#define BG2_NAME 0x7E00u                /* the name's top halves; 7F00h the lower */
#define MAP_FILL 0x00C0u                /* BG2's empty entry */
#define YEAR_AT 178                     /* BG2's entry of the year's first digit: row 5, column 18 */
#define E(t) ((uint16_t)(0x2000u | (unsigned)(t)))      /* BG2's box entries: palette 0, priority */

static uint8_t s_bank[0x10000];         /* the work bank 7F: the bitmap and the unpacking place */

/* ---- the cartridge ---------------------------------------------------------------------------------------------- */
typedef struct Rom {
    const uint8_t *p;
    uint32_t size;
    int ok;
} Rom;

/* the byte at the cartridge's address a (banks C0h..FFh), 0 and ok cleared beyond the image */
static unsigned rb(Rom *r, uint32_t a)
{
    uint32_t off;
    if ((a >> 16) < 0xC0u) {
        r->ok = 0;
        return 0u;
    }
    off = ((a >> 16) - 0xC0u) << 16 | (a & 0xFFFFu);
    if (off >= r->size) {
        r->ok = 0;
        return 0u;
    }
    return r->p[off];
}

/* a + k within a's bank (the CPU's 16-bit address arithmetic) */
static uint32_t at(uint32_t a, uint32_t k)
{
    return (a & 0xFF0000u) | ((a + k) & 0xFFFFu);
}

static unsigned rw(Rom *r, uint32_t a)
{
    return rb(r, a) | rb(r, at(a, 1u)) << 8;
}

/* C6:0000 from src into out at dst: 32-byte blocks, each its count of runs (FFh: the end), a run its byte and four
 * masks of the block's bytes it fills (bit 7 first), then the bytes no run filled.  wrap: dst within out's 64 K
 * (the work bank), else the length must stay within cap.  The length, or -1. */
static long unpack(Rom *r, uint32_t src, uint8_t *out, uint32_t cap, uint32_t dst, int wrap)
{
    long len = 0;
    unsigned blocks = 0;
    for (;;) {
        unsigned n = rb(r, src), y = 1u, x, k;
        uint8_t mask[4] = {0, 0, 0, 0};
        if (!r->ok) return -1;
        if (n == 0xFFu) return len;
        if (++blocks > 2048u || (!wrap && dst + 32u > cap)) return -1;
        while (n-- > 0u) {
            unsigned v = rb(r, at(src, y++));
            for (x = 0; x < 4u; x++) {
                unsigned m = rb(r, at(src, y++));
                mask[x] = (uint8_t)(mask[x] | m);
                for (k = 0; k < 8u; k++)
                    if (m & 0x80u >> k) out[(dst + 8u * x + k) & (wrap ? 0xFFFFu : 0xFFFFFFFFu)] = (uint8_t)v;
            }
        }
        for (x = 0; x < 4u; x++)
            for (k = 0; k < 8u; k++)
                if (!(mask[x] & 0x80u >> k))
                    out[(dst + 8u * x + k) & (wrap ? 0xFFFFu : 0xFFFFFFFFu)] = (uint8_t)rb(r, at(src, y++));
        if (!r->ok) return -1;
        src = at(src, y);
        dst = wrap ? (dst + 32u) & 0xFFFFu : dst + 32u;
        len += 32;
    }
}

int psnes_cv_decompress(const uint8_t *rom, uint32_t size, uint32_t src, uint8_t *out, uint32_t cap)
{
    Rom r;
    long n;
    r.p = rom;
    r.size = size;
    r.ok = 1;
    n = unpack(&r, ((src >> 16) + 0xC0u) << 16 | (src & 0xFFFFu), out, cap, 0u, 0);
    return n < 0 || n > 0x7FFFFFFFL ? -1 : (int)n;
}

/* ---- the slots -------------------------------------------------------------------------------------------------- */
typedef struct Huts {
    int fe;                             /* the huts placed (8 bits) */
    int half, low, high;                /* the owner's advances / 2, its sixth, the kinds' bound by the size */
} Huts;

/* the next hut's object + 1 (C1:38C4: its kind by its number and the owner's advances, kept within the city's
 * bounds; the variant by its number's parity, or the city's for the plainest kinds) */
static unsigned hut(Rom *r, Huts *h, const PsnesCityViewIn *in)
{
    unsigned v = rb(r, at(HUT_KINDS, (uint32_t)h->fe)), x = in->style & 8 ? v >> 4 : v & 15u;
    int a = h->half - (int)x, k;
    if (a < 0) a = 0;
    a /= 3;
    if (a < h->low) a = h->low;
    if (a >= h->high) a = h->high;
    k = ((((a >= 2 ? h->fe : in->index) & 1) + (a & 1) * 2) * 8) + (a >> 1);
    h->fe = (h->fe + 1) & 255;
    return rb(r, at(HUT_OBJECTS, (uint32_t)k));
}

static void put(uint8_t slots[PSNES_CV_SLOTS], unsigned s, unsigned v)
{
    if (s < PSNES_CV_SLOTS) slots[s] = (uint8_t)v;
}

static void fill(Rom *r, const PsnesCityViewIn *in, uint8_t slots[PSNES_CV_SLOTS])
{
    uint32_t t = ROM(0xC1, rw(r, at(BUILDING_SLOTS, (uint32_t)(in->style & 0xF0) >> 3))), p;
    unsigned i, v, off = 0, step = in->size < 15 ? 2u : 1u, era = in->people ? 9u : 0u, flip = 0, bits;
    int level = 0, guard = 0, n, kind;
    Huts h;
    memset(slots, 0, PSNES_CV_SLOTS);
    for (i = 1; i <= 21u; i++)
        if (in->buildings & 1u << (i - 1u)) {
            v = i;
            if ((v == 2u || v == 3u || v == 5u) && in->modern) v += 0x40u;   /* C1:37C7 */
            put(slots, rb(r, at(t, i - 1u)), v);
        }
    t = ROM(0xC1, rw(r, at(WONDER_SLOTS, (uint32_t)(in->style & 0xF0) >> 3)));
    for (i = 0; i < 21u; i++)
        if (in->wonders & 1u << i) put(slots, rb(r, at(t, i)), i + 0x19u);
    h.fe = 0;
    h.half = (in->advances & 255) >> 1;
    h.low = h.half / 6;
    h.high = (in->size & 255) / 4 + 6;
    if (h.high >= 9) h.high = 9;
    p = ROM(0xC1, rw(r, at(HUT_LISTS, (uint32_t)(in->style & 6))));
    while (level != (in->size & 255) && level < HUT_LEVELS && r->ok && guard++ < 4096) {
        v = rb(r, p);
        if (v == 0xFFu) {
            p = at(p, 1u);
            level++;
        } else if (v < PSNES_CV_SLOTS && slots[v] != 0u) {
            while (rb(r, p) != 0xFEu && r->ok && guard++ < 4096) p = at(p, 1u);   /* the group's place taken */
            p = at(p, 1u);
        } else {
            while ((v = rb(r, p)) != 0xFEu && r->ok && guard++ < 4096) {
                put(slots, v, hut(r, &h, in));
                p = at(p, 1u);
            }
            p = at(p, 1u);
        }
    }
    /* the citizens from slot 120, a man and a woman in turn: happy, content, unhappy, then the specialists */
    for (kind = 0; kind < 3; kind++)
        for (n = kind == 0 ? in->happy : kind == 1 ? in->content : in->unhappy; n > 0; n--) {
            put(slots, 120u + off, 0x46u + 2u * (unsigned)kind + flip + era);
            flip ^= 1u;
            off += step;
        }
    bits = in->specialist_types;
    for (n = 0; n < (in->specialists & 255); n++, bits >>= 2) {
        if (n >= 8) v = 0x4Cu;
        else if ((bits & 3u) == 0u) continue;
        else v = rb(r, at(SPECIALIST, (bits & 3u) - 1u));
        put(slots, 120u + off, v + era);
        off += step;
    }
}

int psnes_cv_slots(const uint8_t *rom, uint32_t size, const PsnesCityViewIn *in, uint8_t slots[PSNES_CV_SLOTS])
{
    Rom r;
    r.p = rom;
    r.size = size;
    r.ok = size >= ROM_END - ROM(0xC0, 0);
    if (!r.ok) {
        memset(slots, 0, PSNES_CV_SLOTS);
        return 0;
    }
    fill(&r, in, slots);
    return r.ok;
}

/* ---- the picture ------------------------------------------------------------------------------------------------ */
/* w x h tiles of 8 bits a pixel from src (the work bank's when rom_src is 0) blended into the bitmap at dest
 * (C1:326E: a source pixel whose low nibble is 0 keeps the bitmap's, the masks of each row's four low planes) */
static void blit(Rom *r, uint32_t src, int rom_src, unsigned dest, unsigned w, unsigned h)
{
    static const unsigned k_plane[8] = {0, 1, 16, 17, 32, 33, 48, 49};
    unsigned tx, ty, row, k, s = 0;
    for (ty = 0; ty < h; ty++)
        for (tx = 0; tx < w; tx++, s += 64u) {
            unsigned d = (dest + ty * 0x800u + tx * 64u) & 0xFFFFu;
            for (row = 0; row < 8u; row++) {
                unsigned o = s + 2u * row, m = 0;
                for (k = 0; k < 4u; k++)
                    m |= rom_src ? rb(r, at(src, o + k_plane[k])) : s_bank[(src + o + k_plane[k]) & 0xFFFFu];
                m = ~m & 0xFFu;
                for (k = 0; k < 8u; k++) {
                    unsigned a = (d + 2u * row + k_plane[k]) & 0xFFFFu;
                    unsigned v = rom_src ? rb(r, at(src, o + k_plane[k])) : s_bank[(src + o + k_plane[k]) & 0xFFFFu];
                    s_bank[a] = (uint8_t)((s_bank[a] & m) | v);
                }
            }
        }
}

static void objects(Rom *r, const uint8_t slots[PSNES_CV_SLOTS])
{
    unsigned s, k;
    for (s = 0; s < PSNES_CV_SLOTS && r->ok; s++) {
        unsigned v = slots[s], w, h, dest;
        uint32_t e, src;
        if (v == 0u) continue;
        e = at(OBJECTS, 7u * (v - 1u));
        src = (uint32_t)rb(r, at(e, 2u)) << 16 | rw(r, e);
        w = rw(r, at(e, 3u));
        h = rw(r, at(e, 5u));
        dest = (rw(r, at(SLOTS, 4u * s)) + rw(r, at(SLOTS, 4u * s + 2u)) - (h << 11)) & 0xFFFFu;
        if (w > 32u || h > 28u) {
            r->ok = 0;
            return;
        }
        if (v == 0x13u) {               /* the power plant's pylons: raw, eight times across (C1:369E) */
            for (k = 0; k < 8u; k++) blit(r, src, 1, (dest + 0x100u * k) & 0xFFFFu, w, h);
        } else if (v >= 0x2Eu && v < 0x42u) {
            blit(r, src, 1, dest, w, h);    /* the huts: raw */
        } else {
            if (unpack(r, src, s_bank, 0x10000u, WORK, 1) < 0) {
                r->ok = 0;
                return;
            }
            blit(r, WORK, 0, dest, w, h);
        }
    }
}

static void colours(Rom *r, PsnesPpu *p)
{
    uint32_t t = ROM(0xD1, rw(r, at(PALETTES, 2u))), e;
    uint8_t cg[512];
    unsigned n = rw(r, t), i, x, k;
    memset(cg, 0, sizeof cg);
    for (i = 0, e = at(t, 2u); i < n && i < 16u; i++, e = at(e, 13u)) {
        uint32_t src = (uint32_t)rb(r, at(e, 2u)) << 16 | rw(r, e);
        unsigned dst = rw(r, at(e, 3u)) & 0xFF00u;
        for (x = 0; x < 8u; x++) {
            unsigned row = rb(r, at(e, 5u + x));
            if (row == 0xFFu || dst + 32u * x + 32u > sizeof cg) continue;
            for (k = 0; k < 32u; k++) cg[dst + 32u * x + k] = (uint8_t)rb(r, at(src, 32u * row + k));
        }
    }
    for (i = 0; i < 256u; i++) p->cgram[i] = (uint16_t)(cg[2u * i] | cg[2u * i + 1u] << 8);
}

/* the name's first 10 characters in the in-game font: tiles 0E0h + i (glyph rows 0..7) over 0F0h + i (8..15),
 * the fill 3, the stroke 1, the shadow 2 (C2:4D1A as the dump shows it) */
static void name_tiles(PsnesPpu *p, const uint8_t *rom, const char *name)
{
    unsigned i, half, row, c;
    for (i = 0; i < 10u; i++) {
        unsigned code = name[0] != '\0' && i < strlen(name) ? psnes_font_code((unsigned char)name[i]) : 0u;
        for (half = 0; half < 2u; half++)
            for (row = 0; row < 8u; row++) {
                unsigned pl[4] = {0, 0, 0, 0};
                for (c = 0; c < 8u; c++) {
                    unsigned v = code != 0u ? psnes_glyph_px(rom, code, c, 8u * half + row) : 0u;
                    unsigned ix = v == 0u ? 3u : v;
                    pl[0] |= (ix & 1u) << (7u - c);
                    pl[1] |= (ix >> 1 & 1u) << (7u - c);
                }
                p->vram[BG2_NAME + 0x100u * half + 16u * i + row] = (uint16_t)(pl[0] | pl[1] << 8);
                p->vram[BG2_NAME + 0x100u * half + 16u * i + 8u + row] = 0u;
            }
    }
}

int psnes_cv_compose(PsnesPpu *p, const uint8_t *rom, uint32_t size, const PsnesCityViewIn *in, int brightness)
{
    Rom r;
    uint8_t slots[PSNES_CV_SLOTS];
    uint32_t map, hi;
    unsigned cell, k, i;
    int sz = in->size < 0 ? 0 : in->size > 28 ? 28 : in->size;
    psnes_ppu_reset(p);
    r.p = rom;
    r.size = size;
    r.ok = size >= ROM_END - ROM(0xC0, 0);
    if (!r.ok) return 0;
    memset(s_bank, 0, sizeof s_bank);
    map = ROM(0xCF, rw(&r, at(BACKDROP, 2u * (unsigned)sz)));
    hi = in->roads ? TILES_ROADS : TILES_HI;
    for (cell = 0; cell < 0x380u; cell++) {
        unsigned t = rw(&r, at(map, 2u * cell)) & 0x3FFu;
        uint32_t src = t < 0xC0u ? at(TILES, 64u * t) : at(hi, 64u * (t - 0xC0u));
        for (k = 0; k < 64u; k++) s_bank[64u * cell + k] = (uint8_t)rb(&r, at(src, k));
    }
    fill(&r, in, slots);
    objects(&r, slots);
    if (!r.ok) {
        psnes_ppu_reset(p);
        return 0;
    }
    for (i = 0; i < BITMAP / 2u; i++) p->vram[i] = (uint16_t)(s_bank[2u * i] | s_bank[2u * i + 1u] << 8);
    for (i = 0; i < 0x380u; i++) p->vram[BG1_MAP + i] = (uint16_t)i;
    for (i = 0; i < 32u; i++) p->vram[BG1_MAP + 0x380u + i] = 0x8360u;     /* C1:350F's row 28 */
    /* BG2: the digits (unpacked where the objects were), the box's tiles, the name, the empty map */
    if (unpack(&r, DIGITS, s_bank, 0x10000u, WORK, 1) < 0) {
        psnes_ppu_reset(p);
        return 0;
    }
    for (i = 0; i < 0x300u; i++)
        p->vram[BG2_DIGITS + i] = (uint16_t)(s_bank[WORK + 0x200u + 2u * i] | s_bank[WORK + 0x201u + 2u * i] << 8);
    for (i = 0; i < 0x100u; i++) p->vram[BG2_BOX + i] = (uint16_t)rw(&r, at(BOX_TILES, 2u * i));
    name_tiles(p, rom, in->name);
    for (i = 0; i < 0x400u; i++) p->vram[BG2_MAP + i] = MAP_FILL;
    colours(&r, p);
    memset(p->oam, 0xEF, 512u);         /* the objects off the screen */
    p->inidisp = (uint8_t)(brightness < 0 ? 0 : brightness > 15 ? 15 : brightness);
    p->obsel = 0x03u;
    p->bgmode = 0x03u;
    p->bgsc[0] = 0x70u;
    p->bgsc[1] = 0x74u;
    p->bgnba[0] = 0x70u;
    p->tm = 0x13u;
    return r.ok;
}

/* step k's copies of the box's map (D1:B99B, C1:43B1: each its source, its place in the map's buffer 7E:2C20, its
 * width and height in entries) */
static void box_step(Rom *r, PsnesPpu *p, unsigned k)
{
    uint32_t t = ROM(0xD1, rw(r, at(BOX_STEPS, 2u * k))), e;
    unsigned n = rw(r, t), i, x, y;
    for (i = 0, e = at(t, 2u); i < n && i < 8u && r->ok; i++, e = at(e, 10u)) {
        uint32_t src = (uint32_t)rb(r, at(e, 2u)) << 16 | rw(r, e);
        unsigned dest = rw(r, at(e, 3u)), w = rw(r, at(e, 6u)), h = rw(r, at(e, 8u)), base;
        if (dest < 0x2C20u || (dest & 1u) || w > 32u || h > 32u) continue;
        base = (dest - 0x2C20u) / 2u;
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++, src = at(src, 2u))
                if (base + 32u * y + x < 0x400u) p->vram[BG2_MAP + base + 32u * y + x] = (uint16_t)rw(r, src);
    }
}

void psnes_cv_box(PsnesPpu *p, const uint8_t *rom, uint32_t size, int stage, int year)
{
    Rom r;
    unsigned i, k, d[4], y;
    r.p = rom;
    r.size = size;
    r.ok = size >= ROM_END - ROM(0xC0, 0);
    for (i = 0; i < 0x400u; i++) p->vram[BG2_MAP + i] = MAP_FILL;
    if (!r.ok || stage <= 0) return;
    if (stage > PSNES_CV_STAGES) stage = PSNES_CV_STAGES;
    for (k = 10u; k >= (unsigned)(11 - stage) && k >= 1u; k--) box_step(&r, p, k);
    if (stage < PSNES_CV_STAGES) return;
    /* CA:0353: the era first (BC 0AAh 0ABh, AD 0BAh 0BBh at row 6, columns 23, 24), the digits' leading zeros
     * blank (093h), a digit 0A0h + d over 0B0h + d */
    y = (unsigned)(year < 0 ? -year : year) % 10000u;
    p->vram[BG2_MAP + YEAR_AT + 37u] = E(year < 0 ? 0xAAu : 0xBAu);
    p->vram[BG2_MAP + YEAR_AT + 38u] = E(year < 0 ? 0xABu : 0xBBu);
    for (i = 0; i < 4u; i++, y /= 10u) d[3u - i] = y % 10u;
    for (i = 0, k = 0; i < 4u; i++) {
        if (!k && d[i] == 0u && i < 3u) {
            p->vram[BG2_MAP + YEAR_AT + i] = p->vram[BG2_MAP + YEAR_AT + 32u + i] = E(0x93u);
            continue;
        }
        k = 1;
        p->vram[BG2_MAP + YEAR_AT + i] = E(0xA0u + d[i]);
        p->vram[BG2_MAP + YEAR_AT + 32u + i] = E(0xB0u + d[i]);
    }
}

void psnes_cv_phase(uint64_t t, int *brightness, int *stage)
{
    *brightness = t < PSNES_CV_FADE_US ? 1 + (int)(t * 15u / PSNES_CV_FADE_US) : 15;
    if (t < PSNES_CV_BOX_US) *stage = 0;
    else {
        uint64_t s = 1u + (t - PSNES_CV_BOX_US) / PSNES_CV_STEP_US;
        *stage = s > PSNES_CV_STAGES ? PSNES_CV_STAGES : (int)s;
    }
}

int psnes_cv_style(int x, int y)
{
    return (x * 37 + y * 101) & 255;
}

/* ---- the core's city view --------------------------------------------------------------------------------------- */
static struct {
    int depth, owner, active;
    uint32_t generation;
    PsnesCityViewIn m;
} g;

void psnes_cityview_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
}

#if CIV_OBSERVER
static int knows(int owner, int advance, int *ok)
{
    return (core_word(PA_g_civKnownAdvances + 10u * (unsigned)owner + 2u * (unsigned)(advance / 16), ok) &
            1 << (advance % 16)) != 0;
}
#endif

/* the city's picture's content: its record, the owner's advances, the citizens the core computed for the city
 * window (its scratch, when it holds this city) */
int psnes_cityview_read(int city, PsnesCityViewIn *m)
{
#if CIV_OBSERVER
    uint8_t rec[28], scratch[54], raw[33];
    int ok = 1, i, owner, count;
    if (city < 0 || city > 127 || w16q_read((vptr_t)(PA_g_cities + 28u * (unsigned)city), rec, 28) != 28) return 0;
    owner = rec[11];
    if (rec[6] == 255u || rec[7] == 0u || owner > 7) return 0;
    memset(m, 0, sizeof *m);
    m->index = city + 1;
    m->size = rec[7];
    m->style = psnes_cv_style(rec[4], rec[5]);
    m->buildings = ((uint32_t)rec[0] | (uint32_t)rec[1] << 8 | (uint32_t)rec[2] << 16) & 0x1FFFFFu;
    for (i = 1; i <= 21; i++)
        if (core_word(PA_g_wonderCities + 2u * (unsigned)i, &ok) == city) m->wonders |= 1u << (i - 1);
    count = core_word(PA_g_civTechCount + 2u * (unsigned)owner, &ok);
    m->advances = count < 0 ? 0 : count > 255 ? 255 : count;
    m->roads = knows(owner, 58, &ok);
    m->modern = knows(owner, 37, &ok);
    m->people = knows(owner, 35, &ok);
    m->specialists = (int)(((uint32_t)rec[16] | (uint32_t)rec[17] << 8 | (uint32_t)rec[18] << 16 |
                            (uint32_t)rec[19] << 24) >> 26);
    m->specialist_types = (uint16_t)(rec[20] | rec[21] << 8);
    if (w16q_read((vptr_t)PA_g_unhappyOverflow, scratch, sizeof scratch) == (int)sizeof scratch &&
        (scratch[4] | scratch[5] << 8) == city) {
        m->happy = scratch[48] | scratch[49] << 8;
        m->unhappy = scratch[50] | scratch[51] << 8;
    }
    if (m->specialists > m->size || m->happy < 0 || m->unhappy < 0 ||
        m->happy + m->unhappy + m->specialists > m->size)
        m->happy = m->unhappy = 0;
    if (m->specialists > m->size) m->specialists = m->size;
    m->content = m->size - m->happy - m->unhappy - m->specialists;
    m->year = core_word(PA_g_gameYear, &ok);
    raw[32] = 0;
    if (w16q_read((vptr_t)(PA_g_cityNames + 32u * rec[22]), raw, 32) == 32) {
        raw[31] = 0;
        (void)psnes_fold(raw, strlen((const char *)raw), (uint8_t *)m->name, sizeof m->name - 1u);
    }
    return ok;
#else
    (void)city;
    (void)m;
    return 0;
#endif
}

void psnes_cityview_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->id != OBS_P_ShowCityView) return;
    if (p->phase == OBS_ENTER) {
        g.depth++;
        if (g.depth == 1 && !g.active && (int16_t)w16q_arg16(p, 1) == -1 &&
            psnes_cityview_read((int16_t)w16q_arg16(p, 0), &g.m)) {
            g.active = 1;
            g.owner = g.depth;
            g.generation++;
        }
    } else {
        OBS_AT_EXIT(OBS_P_ShowCityView);
        if (g.active && g.depth == g.owner) {
            g.active = 0;
            g.generation++;
        }
        if (g.depth > 0) g.depth--;
    }
#else
    (void)p;
#endif
}

int psnes_cityview_ready(void)
{
    return g.active;
}

const PsnesCityViewIn *psnes_cityview_model(void)
{
    return &g.m;
}

uint32_t psnes_cityview_generation(void)
{
    return g.generation;
}

int psnes_cityview_filter(const HostEvent *e, HostEvent *out, int max)
{
    if (max < 1 || !g.active || (e->type != HOST_EV_LBUTTONDOWN && e->type != HOST_EV_RBUTTONDOWN)) return 0;
    memset(out, 0, sizeof *out);
    out[0].type = HOST_EV_CHAR;
    out[0].ch = (uint16_t)(0x8000u | 0x20u);
    return 1;
}
