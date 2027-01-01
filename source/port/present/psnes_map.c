/*
 * psnes_map.c - the SNES edition's map squares and units (psnes_map.h; docs/snes-graphics-record.md 12).
 *
 * The composition follows the cartridge's composer C2:0712: the black square of an unexplored square, the hut's
 * whole image, a city's image with its size, or the terrain's image with the roads, the fortress, the pollution and
 * the unexplored edge drawn over it, all in the square's one BG row.  The display codes of the sea, the rivers, the
 * deserts and the mountains depend on the neighbours; the cartridge stores them with its worlds, so their forms are
 * the tables derived from its 61 stored worlds (record 12).  Port decisions: the special of a coastal or river form
 * without its own image is drawn as an overlay (the fish of the open sea's image, the river's of 2Dh's); a size of 30
 * or more draws its tens digit with the right digits' images moved to the left digits' place.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "psnes_map.h"
#include "psnes_ppu.h"

#if CIV_OBSERVER
#include "map/pmap.h"
#endif

#define ROM(b, a) ((((uint32_t)(b) & 0x3Fu) << 16) | (uint32_t)(a))
#define CORE_OCEAN 10
#define CORE_RIVER 11
#define CORE_GRASSLAND 2
#define CITY_SIZE_DIGITS 0xD5u          /* D5 + n: a size below 10 */
#define CITY_TENS 0xDFu                 /* DF '1', E0 '2': the left digits */
#define CITY_UNITS 0xE1u                /* E1..EA: the right digits 0..9 */
#define IMG_BLACK 0xF7u
#define IMG_HUT 0x2Fu
#define IMG_DISORDER 0x6Cu
#define IMG_OCCUPIED_WALLS 0xC0u
#define IMG_FORTRESS 0xC1u
#define IMG_ROAD_CENTRE 0xC2u
#define IMG_RAIL_CENTRE 0xCBu
#define IMG_POLLUTION 0xD4u

static uint16_t word(const uint8_t *rom, uint32_t o)
{
    return (uint16_t)(rom[o] | rom[o + 1u] << 8);
}

/* bits 10..12 of the palette word at CB:a */
static uint8_t row_of(const uint8_t *rom, uint32_t a)
{
    return (uint8_t)((word(rom, ROM(0xCB, a)) >> 10) & 7u);
}

/* an image of a sheet at s: 16 x 16, 4 bits a pixel, its four tiles at +0, +20h, +200h, +220h */
static void image(const uint8_t *rom, uint32_t s, unsigned i, uint8_t out[PSNES_SQ * PSNES_SQ])
{
    static const uint32_t quarter[4] = {0x000u, 0x020u, 0x200u, 0x220u};
    uint32_t b = s + (uint32_t)(i >> 3) * 0x400u + (uint32_t)(i & 7u) * 0x40u;
    unsigned q, y, x;
    for (q = 0; q < 4u; q++) {
        const uint8_t *t = rom + b + quarter[q];
        for (y = 0; y < 8u; y++)
            for (x = 0; x < 8u; x++) {
                unsigned sh = 7u - x;
                unsigned v = ((t[2u * y] >> sh) & 1u) | ((t[2u * y + 1u] >> sh) & 1u) << 1 |
                             ((t[16u + 2u * y] >> sh) & 1u) << 2 | ((t[17u + 2u * y] >> sh) & 1u) << 3;
                out[((q >> 1) * 8u + y) * PSNES_SQ + (q & 1u) * 8u + x] = (uint8_t)v;
            }
    }
}

static void row_rgb(uint32_t *out, const uint8_t *rom, uint32_t o)
{
    unsigned c;
    for (c = 0; c < 16u; c++) out[c] = psnes_ppu_xrgb(word(rom, o + 2u * c));
}

int psnes_map_art_init(PsnesMapArt *a, const uint8_t *rom, uint32_t size)
{
    unsigned i, s;
    uint32_t backdrop;
    int dx, best = -1;
    if (a == NULL || rom == NULL || size < 0x0D0000u) return 0;
    memset(a, 0, sizeof *a);
    for (i = 0; i < PSNES_MAP_IMAGES; i++) image(rom, ROM(0xCB, 0x0160), i, a->sheet[i]);
    for (i = 0; i < PSNES_UNIT_IMAGES; i++) image(rom, ROM(0xCC, 0x000F), i, a->unit[i]);
    for (i = 0; i < 256u; i++) a->base[i] = (uint16_t)(word(rom, ROM(0xC2, 0x0D63) + 2u * i) & 0x1FFu);
    a->row_black = row_of(rom, 0x8560);
    a->row_city = row_of(rom, 0x8562);
    a->row_even = row_of(rom, 0x8564);
    a->row_odd = row_of(rom, 0x8566);
    a->row_ospec = row_of(rom, 0x8568);
    a->row_idesert = (uint8_t)(((word(rom, ROM(0xCB, 0x857C)) - 0x400u) >> 10) & 7u);
    a->row_hut = row_of(rom, 0x8580);
    for (i = 0; i < 12u; i++) a->row_terrain[i] = row_of(rom, word(rom, ROM(0xC2, 0x0F63) + 2u * i));
    for (i = 0; i < 29u; i++) a->first[i] = rom[ROM(0xC2, 0x7922) + i];
    for (i = 1; i < 8u; i++) a->colour[i] = (uint8_t)(rom[ROM(0xC0, 0x4112) + i - 1u] & 7u);
    a->colour[0] = 7;
    for (i = 0; i < 8u; i++) {
        a->road[i] = rom[ROM(0xC2, 0x1018) + 2u * i];
        a->rail[i] = rom[ROM(0xC2, 0x1028) + 2u * i];
    }
    /* the play palettes; colour 0 of every BG row shows the backdrop (row 0's colour 0, CC:4BE7) */
    for (i = 0; i < 8u; i++) row_rgb(a->rgb + 16u * i, rom, ROM(0xCB, 0x0000) + 32u * i);
    backdrop = psnes_ppu_xrgb(word(rom, ROM(0xCC, 0x4BE7)));
    for (i = 0; i < 8u; i++) a->rgb[16u * i] = backdrop;
    for (i = 0; i < 8u; i++) row_rgb(a->rgb + 128u + 16u * i, rom, ROM(0xCC, 0x400F) + 32u * i);
    for (s = 0; s < PSNES_WAVE_STEPS; s++) {
        row_rgb(a->wave[s], rom, ROM(0xCB, word(rom, ROM(0xC0, 0x33C3) + 2u * s)));
        row_rgb(a->wave[s] + 16, rom, ROM(0xCB, word(rom, ROM(0xC0, 0x33CB) + 2u * s)));
        a->wave[s][0] = a->wave[s][16] = backdrop;
    }
    /* the specials of the forms without their own image: what the special's image adds to the plain one */
    for (i = 0; i < PSNES_SQ * PSNES_SQ; i++) {
        uint8_t f = a->sheet[a->base[0x80]][i], r = a->sheet[a->base[0xAD]][i];
        a->fish[i] = (uint8_t)(f != a->sheet[a->base[0x00]][i] ? f : 0u);
        a->river_special[i] = (uint8_t)(r != a->sheet[a->base[0x2D]][i] ? r : 0u);
    }
    /* the left digits' place: DF ('1' left) against E2 ('1' right) */
    for (dx = -15; dx <= 15; dx++) {
        int n = 0, x, y;
        for (y = 0; y < PSNES_SQ; y++)
            for (x = 0; x < PSNES_SQ; x++) {
                int sx = x - dx;
                uint8_t l = a->sheet[CITY_TENS][y * PSNES_SQ + x];
                uint8_t r = (uint8_t)(sx >= 0 && sx < PSNES_SQ ? a->sheet[CITY_UNITS + 1u][y * PSNES_SQ + sx] : 0u);
                if (l != 0u && l == r) n++;
            }
        if (n > best) {
            best = n;
            a->tens_dx = (int8_t)dx;
        }
    }
    psnes_map_wave(a, 0);
    (void)psnes_world_art_init(&a->world, rom, size);
    return 1;
}

void psnes_map_wave(PsnesMapArt *a, unsigned step)
{
    memcpy(a->rgb + 96, a->wave[step % PSNES_WAVE_STEPS], sizeof a->wave[0]);
}

/* ---- the display codes ------------------------------------------------------------------------------------------ */
/* the sea's forms: the land among the neighbours (bit 0 N, 1 E, 2 S, 3 W, 4 NE, 5 SE, 6 SW, 7 NW; a diagonal only
 * when both its sides are water) and the code the stored worlds give it */
static const uint8_t k_sea[][2] = {
    {0x00, 0x00}, {0x60, 0x01}, {0x90, 0x02}, {0x30, 0x03}, {0xC0, 0x04}, {0x20, 0x05}, {0x40, 0x06}, {0xF0, 0x07},
    {0xE0, 0x08}, {0x70, 0x09}, {0xB0, 0x0A}, {0xD0, 0x0B}, {0x10, 0x0C}, {0x80, 0x0D}, {0x04, 0x0E}, {0x01, 0x0F},
    {0x02, 0x10}, {0x08, 0x11}, {0x0B, 0x12}, {0x0E, 0x13}, {0x0D, 0x14}, {0x07, 0x15}, {0x06, 0x16}, {0x0C, 0x17},
    {0x03, 0x18}, {0x09, 0x19}, {0x05, 0x1E}, {0x42, 0x1F}, {0x84, 0x20}, {0x82, 0x21}, {0x14, 0x22}, {0xC2, 0x23},
    {0x94, 0x24}, {0x0F, 0x25}, {0x0A, 0x26}, {0x18, 0x27}, {0x21, 0x28}, {0x28, 0x29}, {0x41, 0x2A}, {0x38, 0x2B},
    {0x61, 0x2C}};

static int bits(unsigned v)
{
    int n = 0;
    for (; v != 0u; v &= v - 1u) n++;
    return n;
}

/* the land among a sea square's neighbours, as the forms' bits */
static unsigned sea_mask(const PsnesSq *q)
{
    static const uint8_t k_bit[8] = {0, 4, 1, 5, 2, 6, 3, 7};   /* N NE E SE S SW W NW -> the form's bits */
    unsigned d, m = 0;
    for (d = 0; d < 8u; d++)
        if (q->tn[d] >= 0 && q->tn[d] != CORE_OCEAN) m |= 1u << k_bit[d];
    if (m & 0x01u) m &= ~0x90u;     /* a diagonal beside land is no corner of its own */
    if (m & 0x02u) m &= ~0x30u;
    if (m & 0x04u) m &= ~0x60u;
    if (m & 0x08u) m &= ~0xC0u;
    return m;
}

/* the form with the fewest differing sides (a side counts four times a corner); *form its land */
static unsigned sea_code(unsigned m, unsigned *form)
{
    unsigned i, code = 0, f = 0;
    int best = 1 << 20;
    for (i = 0; i < sizeof k_sea / sizeof k_sea[0]; i++) {
        unsigned d = m ^ k_sea[i][0];
        int cost = 4 * bits(d & 0x0Fu) + bits(d & 0xF0u);
        if (cost < best) {
            best = cost;
            code = k_sea[i][1];
            f = k_sea[i][0];
        }
    }
    if (form != NULL) *form = f;
    return code;
}

/* The six reachable lands no stored world has (two sides with the opposite corner: 1C, 29, 43, 86; two opposite
 * corners: 50, A0), so the cartridge has no form for them: the nearest form has the sides and lacks a corner.  The
 * stored forms are composed by quarters (each two-part form is its sides' form with each corner's 8 x 8 quarter of
 * the one-corner form 0C NE, 05 SE, 06 SW, 0D NW, within 3 pixels; the specials 8C, 85, 86, 8D likewise), so the
 * missing corners are drawn the same way: without them the coasts of the neighbours ended against open water (the
 * user's report of 2026-11-09: the sea west of Astrakhan, S + W + NE drawn as S + W). */
static void sea_corners(const PsnesMapArt *a, const PsnesSq *q, unsigned code, unsigned row, uint8_t *out)
{
    static const uint8_t k_corner[4][3] = {{0x0C, 8, 0}, {0x05, 8, 8}, {0x06, 0, 8}, {0x0D, 0, 0}};
    unsigned form, m = sea_mask(q), c, y, x;
    (void)sea_code(m, &form);
    for (c = 0; c < 4u; c++) {
        unsigned cc = k_corner[c][0] | (code & 0x80u), ox = k_corner[c][1], oy = k_corner[c][2];
        const uint8_t *img;
        if (!(m & ~form & (0x10u << c))) continue;
        if (a->base[cc] == 0u) cc &= 0x7Fu;
        img = a->sheet[a->base[cc]];
        for (y = 0; y < 8u; y++)
            for (x = 0; x < 8u; x++)
                out[(oy + y) * PSNES_SQ + ox + x] = (uint8_t)(row * 16u + img[(oy + y) * PSNES_SQ + ox + x]);
    }
}

/* a river's form: r the river neighbours, o the sea's (bit 0 N, 1 E, 2 S, 3 W) */
static unsigned river_code(unsigned r, unsigned o)
{
    static const uint8_t k_joined[16] = {0, 0, 0, 0x2F, 0, 0x2F, 0x2D, 0x32, 0, 0x30, 0x35, 0x30, 0x2E, 0x38, 0x2E,
                                         0x2F};
    switch (r) {
    case 0x0u:   /* alone: towards the sea */
        return (o & 4u) ? 0x37u : (o & 1u) ? 0x31u : (o & 2u) ? 0x36u : (o & 8u) ? 0x30u : 0x2Fu;
    case 0x1u:   /* from the north */
        return (o & 4u) ? 0x2Eu : (o & 2u) ? 0x2Fu : (o & 8u) ? 0x30u : 0x31u;
    case 0x2u:   /* from the east */
        return (o & 8u) ? 0x33u : (o & 4u) ? 0x2Du : (o & 1u) ? 0x2Fu : 0x36u;
    case 0x4u:   /* from the south */
        return (o & 1u) ? 0x2Du : (o & 2u) ? 0x2Du : (o & 8u) ? 0x2Eu : 0x37u;
    case 0x8u:   /* from the west */
        return (o & 2u) ? 0x34u : (o & 4u) ? 0x2Eu : 0x30u;
    default:
        return k_joined[r];
    }
}

/* a desert's or mountain's form from base: the same terrain N, E, S, W */
static unsigned ridge_code(unsigned base, unsigned m, int alt)
{
    if ((m & 5u) == 5u) return base + 1u;
    if ((m & 10u) == 10u) return base + 2u;
    if (m & 1u) return base + 5u;
    if (m & 4u) return base + 6u;
    if (m & 2u) return base + 7u;
    if (m & 8u) return base + 3u;
    return base + (alt ? 4u : 0u);
}

/* the SNES terrain (record 12) of the core's */
static const uint8_t k_terrain[12] = {0x0A, 0x02, 0x03, 0x08, 0x04, 0x0B, 0x05, 0x06, 0x07, 0x09, 0x00, 0x01};
static const uint8_t k_plain[10] = {0x51, 0x45, 0x47, 0x4F, 0x49, 0x69, 0x4C, 0x4D, 0x4E, 0x50};

unsigned psnes_map_code(const PsnesMapArt *a, const PsnesSq *q)
{
    unsigned code, d, m = 0, r = 0, o = 0;
    if (q->t == CORE_OCEAN) {
        code = sea_code(sea_mask(q), NULL);
    } else if (q->t == CORE_RIVER) {
        for (d = 0; d < 4u; d++) {
            int n = q->tn[2u * d];
            if (n == CORE_RIVER) r |= 1u << d;
            else if (n == CORE_OCEAN) o |= 1u << d;
        }
        code = river_code(r, o);
        if (q->known & 2u) code += 0x0Cu;
    } else if (q->t >= 0 && q->t < 10) {
        code = k_plain[q->t];
        if (q->t == 0 || q->t == 5) {
            for (d = 0; d < 4u; d++)
                if (q->tn[2u * d] == q->t) m |= 1u << d;
            code = ridge_code(code, m, q->alt);
        }
        /* the irrigation's and the mine's forms (C2:0881) */
        if (q->known & 2u) {
            if (code == 0x45u || code == 0x47u || code == 0x49u) code++;
            else if (code >= 0x51u && code < 0x59u) code += 8u;
        }
        if (q->known & 4u) {
            if (code == 0x49u || code == 0x4Au) code = 0x4Bu;
            else if (code >= 0x51u && code < 0x59u) code += 0x10u;
            else if (code >= 0x59u && code < 0x61u) code += 8u;
            else if (code >= 0x69u && code < 0x71u) code += 8u;
        }
    } else {
        return 0;
    }
    /* the special's own image; of the rivers only 2D..30 and their irrigated forms have one (C2:0D63 at C1h, the
     * irrigated 41h's, holds a sea image) */
    if (q->special && a->base[code | 0x80u] != 0u &&
        (q->t != CORE_RIVER || (code >= 0x2Du && code <= 0x30u) || (code >= 0x39u && code <= 0x3Cu)))
        code |= 0x80u;
    return code;
}

/* ---- the drawing ------------------------------------------------------------------------------------------------ */
static void put(uint8_t *out, const uint8_t *img, unsigned row, int opaque)
{
    unsigned i;
    for (i = 0; i < PSNES_SQ * PSNES_SQ; i++)
        if (opaque || img[i] != 0u) out[i] = (uint8_t)(row * 16u + img[i]);
}

/* an image moved dx to the right (colour 0 transparent) */
static void put_at(uint8_t *out, const uint8_t *img, unsigned row, int dx)
{
    int x, y;
    for (y = 0; y < PSNES_SQ; y++)
        for (x = 0; x < PSNES_SQ; x++) {
            int sx = x - dx;
            uint8_t v = (uint8_t)(sx >= 0 && sx < PSNES_SQ ? img[y * PSNES_SQ + sx] : 0u);
            if (v != 0u) out[y * PSNES_SQ + x] = (uint8_t)(row * 16u + v);
        }
}

static void city(const PsnesMapArt *a, const PsnesSq *q, uint8_t *out)
{
    unsigned row = a->row_city, colour = a->colour[q->owner & 7], n = q->size;
    put(out, a->sheet[(q->cflags & 4u) ? 0x100u + colour : 0xF8u + colour], row, 1);
    if (q->cflags & 1u) {
        put(out, a->sheet[IMG_DISORDER], row, 0);
    } else if (n != 0u) {
        if (n < 10u) {
            put(out, a->sheet[CITY_SIZE_DIGITS + n], row, 0);
        } else {
            unsigned tens = n / 10u % 10u;
            if (tens <= 2u) put(out, a->sheet[CITY_TENS + tens - 1u], row, 0);
            else put_at(out, a->sheet[CITY_UNITS + tens], row, a->tens_dx);
            put(out, a->sheet[CITY_UNITS + n % 10u], row, 0);
        }
    }
    if ((q->cflags & 6u) == 6u) put(out, a->sheet[IMG_OCCUPIED_WALLS], row, 0);
}

/* the unexplored edge (C2:0A3A) from the neighbours not seen */
static unsigned edge(unsigned fog)
{
    unsigned n = fog & 1u, ne = fog & 2u, e = fog & 4u, se = fog & 8u, s = fog & 16u, sw = fog & 32u, w = fog & 64u,
             nw = fog & 128u;
    if (n) return w ? 0xEFu : e ? 0xF0u : 0xEDu;
    if (s) return w ? 0xF1u : e ? 0xF2u : 0xEEu;
    if (w) return 0xEBu;
    if (e) return 0xECu;
    if (nw) return 0xF6u;
    if (ne) return 0xF5u;
    if (sw) return 0xF4u;
    if (se) return 0xF3u;
    return 0;
}

static int unit_form(const PsnesMapArt *a, unsigned type, unsigned flags, unsigned *image)
{
    unsigned first, forms, form = 0;
    if (type >= 28u) return 0;
    first = a->first[type + 1u];
    forms = (type + 2u < 29u ? a->first[type + 2u] : PSNES_UNIT_IMAGES) - first;
    if (forms == 0u || first + forms > PSNES_UNIT_IMAGES) return 0;
    if (type == 0u && (flags & 0xC2u) != 0u) {
        switch (flags & 0xC2u) {
        case 0x02u: form = 4; break;    /* R: a road */
        case 0x40u: form = 5; break;    /* I: irrigation */
        case 0x80u: form = 6; break;    /* M: a mine */
        case 0x82u: form = 7; break;    /* P: the pollution cleared */
        default: form = 3; break;       /* a fortress: F */
        }
    } else if (flags & 0x0Cu) {
        form = 3;                       /* fortified or fortifying: F */
    } else if (flags & 0x01u) {
        form = 2;                       /* sentry: S */
    }
    if (form >= forms) form = 0;
    *image = first + form;
    return 1;
}

int psnes_map_unit(const PsnesMapArt *a, int civ, unsigned type, unsigned flags, int stack,
                   uint8_t out[PSNES_SQ * PSNES_SQ])
{
    unsigned img, row;
    const uint8_t *p;
    int x, y;
    if (a == NULL || civ < 0 || civ > 7 || !unit_form(a, type, flags, &img)) return 0;
    row = 8u + a->colour[civ];
    p = a->unit[img];
    if (stack)
        for (y = PSNES_SQ - 1; y >= 1; y--)
            for (x = PSNES_SQ - 1; x >= 1; x--)
                if (p[(y - 1) * PSNES_SQ + x - 1] != 0u)
                    out[y * PSNES_SQ + x] = (uint8_t)(row * 16u + p[(y - 1) * PSNES_SQ + x - 1]);
    put(out, p, row, 0);
    return 1;
}

void psnes_map_draw(const PsnesMapArt *a, const PsnesSq *q, int unit, uint8_t out[PSNES_SQ * PSNES_SQ])
{
    unsigned code, row, over, img, d;
    if (q->black) {
        put(out, a->sheet[IMG_BLACK], a->row_black, 1);
        return;
    }
    if (q->hut && !q->city) {
        put(out, a->sheet[IMG_HUT], a->row_hut, 1);
    } else if (q->city) {
        city(a, q, out);
    } else {
        code = psnes_map_code(a, q);
        if ((code & 0x7Fu) < 0x2Du && q->t == CORE_OCEAN)
            row = (code & 0x80u) ? a->row_ospec : (code & 1u) ? a->row_odd : a->row_even;
        else if ((code & 0x7Fu) >= 0x59u && (code & 0x7Fu) < 0x61u)
            row = a->row_idesert;
        else
            row = a->row_terrain[q->t >= 0 && q->t < 12 ? k_terrain[q->t] : 0];
        put(out, a->sheet[a->base[code]], row, 1);
        if (q->t == CORE_OCEAN) sea_corners(a, q, code, row, out);
        if (q->special && !(code & 0x80u)) {
            if (q->t == CORE_OCEAN) put(out, a->fish, row, 0);
            else if (q->t == CORE_RIVER) put(out, a->river_special, row, 0);
        }
        /* the improvements in the square's row; on the sea (the core's roads and railroads built by settlers aboard a
         * ship, a game feature kept) in the grassland's row: the sea's rows 6 and 7 are the waves' cycling colours
         * (psnes_map_wave), which would make them blink (the user's direction of 2026-11-02, record 40) */
        over = q->t == CORE_OCEAN ? a->row_terrain[k_terrain[CORE_GRASSLAND]] : row;
        if (q->known & 8u) {
            int rail = (q->known & 0x10u) != 0u;
            for (d = 0; d < 8u; d++) {
                unsigned k = q->kn[d];
                if (!(k & 9u)) continue;
                img = rail && (k & 0x11u) ? a->rail[d] : a->road[d];
                put(out, a->sheet[img], over, 0);
            }
            put(out, a->sheet[rail ? IMG_RAIL_CENTRE : IMG_ROAD_CENTRE], over, 0);
        }
        if (q->known & 0x20u) put(out, a->sheet[IMG_FORTRESS], over, 0);
        if (q->known & 0x40u) put(out, a->sheet[IMG_POLLUTION], over, 0);
        img = edge(q->fog);
        if (img != 0u) put(out, a->sheet[img], row, 0);
    }
    if (unit && q->ucivp1 != 0 && !(q->uflags & 1u))
        (void)psnes_map_unit(a, q->ucivp1 - 1, q->utype, q->ustat, (q->uflags & 2u) != 0u, out);
}

/* ---- the core's snapshot ---------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static int wrap(int x)
{
    int r = x % 80;
    return r < 0 ? r + 80 : r;
}

static int seen(const PmapSrc *s, int x, int y, uint8_t mask)
{
    return y < 0 || y >= 50 || (s->vis(s, wrap(x) * 50 + y) & mask) != 0u;
}

void psnes_map_sq(PsnesSq *q, const PmapSrc *s, int x, int y)
{
    int d, civ = 0, u;
    memset(q, 0, sizeof *q);
    q->ci = -1;
    x = wrap(x);
    if (!seen(s, x, y, (uint8_t)s->viewer_mask) || y < 0 || y >= 50) {
        q->black = 1;
        return;
    }
    q->t = (int8_t)mw_terrain(s, x, y);
    q->known = (uint8_t)mw_known(s, x, y);
    for (d = 1; d <= 8; d++) {
        int nx = wrap(x + s->dir_dx[d]), ny = y + s->dir_dy[d];
        int inside = ny >= 0 && ny < 50;
        q->tn[d - 1] = (int8_t)(inside ? mw_terrain(s, nx, ny) : -1);
        q->kn[d - 1] = (uint8_t)(inside ? mw_known(s, nx, ny) : 0);
        if (!seen(s, nx, ny, (uint8_t)(1u << (s->human & 7)))) q->fog |= (uint8_t)(1u << (d - 1));
    }
    q->special = (uint8_t)((q->t >= 0 && q->t <= 11 && mw_special(s, x, y)) ||
                           (q->t == 2 && ((x * 7 + y * 11) & 2) == 0));
    q->hut = (uint8_t)(mw_hut(s, q->t, x, y) != 0);
    q->alt = (uint8_t)(((x * 7 + y * 11) >> 2) & 1);
    if ((q->known & 1u) && s->draw_mode == 0) {
        int ci = mw_city_at(s, x, y);
        if (ci >= 0) {
            uint8_t cr[28];
            int owner;
            memcpy(cr, s->city(s, ci), sizeof cr);
            owner = (int8_t)cr[0x0B];
            if (!(owner < 0 || owner > 7 || (owner != s->human && !s->reveal && cr[8] == 0u))) {
                q->city = 1;
                q->ci = (int16_t)ci;
                q->owner = (int8_t)owner;
                q->size = (uint8_t)(owner == s->human || s->reveal ? cr[7] : cr[8]);
                q->cflags = (uint8_t)((cr[6] & 1u) |
                                      ((mw_unit_at(s, x, y, &civ) != -1 || cr[0x1A] != 0xFFu) ? 2u : 0u) |
                                      ((cr[0] & 0x80u) ? 4u : 0u));
            }
        }
    }
    u = mw_top_unit(s, x, y, &civ);
    if (u >= 0 && u <= 127 && civ >= 0 && civ <= 7) {
        uint8_t r[12];
        memcpy(r, s->unit(s, civ, u), sizeof r);
        q->ucivp1 = (int8_t)(civ + 1);
        q->utype = r[3];
        q->ustat = r[0];
        q->uflags = (uint8_t)(((mw_terrain(s, r[1], r[2]) == CORE_OCEAN && (r[0] & 1u) && r[3] < 28u &&
                                s->unit_types[r[3] * 22u + 2u] != 2u) ? 1u : 0u) |
                              (r[10] != 0xFFu ? 2u : 0u));
    }
}
#endif
