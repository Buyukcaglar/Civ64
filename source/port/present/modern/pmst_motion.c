/*
 * pmst_motion.c - the Modern Birth and Intro motion (MODERN-16; pmst_int.h), ported from Civ1RE's
 * src/civ_modern_motion.c (GFX-031): per scene a few bands of the fitted art whose pixels of one material (plasma,
 * warm, water, green, light, stone) cycle their colours in phase groups, at the source's 70.1 Hz callback count and
 * each band's period and colour count.  Fixed geometry, no particles; time zero gives the art unchanged.  Portable
 * C (host_alloc).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "modern/pmst_int.h"

enum { M_PLASMA = 0, M_WARM, M_WATER, M_GREEN, M_LIGHT, M_STONE };

typedef struct Band {
    uint16_t l, t, r, b;                /* normalised 0..1000, half open */
    uint8_t period, colours, material;
    int8_t red, green, blue;            /* the largest change of each channel */
} Band;

static const Band k_bands[8][8] = {
    {{100, 210, 900, 560, 14, 7, M_PLASMA, 30, 8, 23},
     {110, 440, 920, 710, 60, 5, M_LIGHT, 19, 14, 22},
     {150, 270, 920, 710, 17, 4, M_PLASMA, 16, 7, 21}},
    {{430, 245, 565, 435, 27, 9, M_WARM, 36, 22, 5},
     {430, 245, 565, 435, 30, 16, M_STONE, 17, 11, 6},
     {100, 300, 910, 550, 23, 8, M_PLASMA, 20, 7, 20},
     {100, 350, 940, 680, 13, 8, M_LIGHT, 20, 15, 23},
     {200, 430, 930, 700, 100, 5, M_STONE, 13, 10, 8},
     {80, 210, 920, 480, 44, 4, M_WARM, 20, 11, 5},
     {430, 270, 560, 445, 20, 16, M_LIGHT, 25, 17, 7}},
    {{500, 220, 615, 505, 17, 16, M_STONE, 14, 11, 7},
     {405, 205, 600, 520, 42, 16, M_PLASMA, 18, 8, 23},
     {480, 175, 530, 290, 10, 16, M_LIGHT, 38, 29, 13},
     {405, 230, 465, 330, 30, 5, M_WARM, 22, 14, 7},
     {335, 285, 700, 565, 27, 5, M_PLASMA, 15, 7, 21}},
    {{405, 440, 565, 590, 60, 5, M_STONE, 16, 12, 7},
     {415, 470, 510, 595, 30, 5, M_WARM, 15, 12, 6},
     {465, 285, 550, 450, 13, 2, M_PLASMA, 18, 7, 22},
     {390, 150, 545, 270, 12, 6, M_GREEN, 9, 24, 10},
     {520, 275, 565, 395, 10, 3, M_PLASMA, 16, 7, 21},
     {465, 180, 655, 570, 25, 6, M_WATER, 7, 16, 27},
     {555, 440, 615, 565, 27, 2, M_LIGHT, 18, 18, 21},
     {380, 145, 530, 285, 14, 4, M_GREEN, 8, 20, 9}},
    {{355, 165, 470, 305, 14, 4, M_PLASMA, 22, 7, 21},
     {380, 235, 465, 350, 18, 4, M_GREEN, 9, 23, 7},
     {565, 485, 655, 635, 25, 6, M_GREEN, 9, 21, 8},
     {365, 145, 675, 320, 14, 2, M_LIGHT, 18, 19, 23},
     {385, 280, 620, 560, 17, 7, M_WATER, 7, 17, 26}},
    {{355, 350, 490, 500, 14, 3, M_WARM, 22, 15, 7},
     {535, 490, 650, 665, 37, 3, M_STONE, 20, 14, 8},
     {350, 220, 440, 375, 14, 4, M_LIGHT, 18, 23, 19},
     {420, 110, 665, 525, 25, 5, M_GREEN, 9, 23, 10}},
    {{405, 80, 525, 200, 14, 4, M_WARM, 29, 19, 6},
     {390, 110, 490, 225, 30, 2, M_LIGHT, 20, 18, 11},
     {315, 330, 415, 435, 27, 3, M_GREEN, 10, 23, 9},
     {555, 155, 650, 285, 18, 4, M_WARM, 30, 17, 5}},
    {{305, 290, 425, 440, 18, 3, M_GREEN, 10, 23, 9},
     {535, 505, 740, 685, 27, 3, M_LIGHT, 19, 23, 25},
     {310, 155, 705, 400, 18, 4, M_WARM, 23, 14, 8},
     {325, 140, 720, 335, 12, 6, M_LIGHT, 24, 24, 21},
     {570, 160, 690, 270, 4, 4, M_STONE, 29, 25, 19}}};
static const uint8_t k_band_counts[8] = {3, 7, 5, 8, 5, 4, 4, 5};

static unsigned ch(uint32_t p, unsigned shift)
{
    return (p >> shift) & 255u;
}

static int material(unsigned m, uint32_t p)
{
    unsigned r = ch(p, 16), g = ch(p, 8), b = ch(p, 0);
    unsigned hi = r > g ? r : g, lo = r < g ? r : g;
    if (b > hi) hi = b;
    if (b < lo) lo = b;
    switch (m) {
    case M_PLASMA:
        return r >= 42u && b >= 32u && r > g + 6u && b > g + 5u;
    case M_WARM:
        return r >= 62u && r > g + 12u && g > b + 7u;
    case M_WATER:
        return b >= 55u && b > r + 13u && g + 16u >= r && b + 14u >= g;
    case M_GREEN:
        return g >= 33u && g > r + 3u && g > b + 5u;
    case M_LIGHT:
        return lo >= 73u && hi - lo <= 92u;
    case M_STONE:
        return r >= 40u && g >= 30u && r >= g && g >= b && r - b <= 100u;
    default:
        return 0;
    }
}

/* the band a pixel belongs to: the smallest containing band of its material (a small detail over a broad region) */
static int band_of(unsigned scene, unsigned count, unsigned x, unsigned y, uint32_t p)
{
    unsigned bx = x * 1000u / PMST_W, by = y * 1000u / PMST_H, at, smallest = UINT32_MAX;
    int sel = -1;
    for (at = 0; at < count; at++) {
        const Band *b = &k_bands[scene][at];
        if (bx >= b->l && bx < b->r && by >= b->t && by < b->b && material(b->material, p)) {
            unsigned area = (unsigned)(b->r - b->l) * (unsigned)(b->b - b->t);
            if (area < smallest) {
                smallest = area;
                sel = (int)at;
            }
        }
    }
    return sel;
}

void pmst_motion_free(PmstMotion *m)
{
    if (m->px != NULL) {
        host_free(m->px);
    }
    memset(m, 0, sizeof *m);
}

int pmst_motion_prepare(const uint32_t *pixels, unsigned scene, int intro, PmstMotion *out)
{
    unsigned count = intro ? 1u : k_band_counts[scene < 8u ? scene : 0u], x, y;
    size_t n = 0, at = 0;
    if (pixels == NULL || scene >= 8u || out->px != NULL) {
        return -1;
    }
    for (y = 0; y < PMST_H; y++) {
        for (x = 0; x < PMST_W; x++) {
            n += band_of(scene, count, x, y, pixels[(size_t)y * PMST_W + x]) >= 0;
        }
    }
    if (n < 32u) {
        return -1;                      /* art without a changing material: no motion is made up (Civ1RE refuses) */
    }
    out->px = (PmstMotionPixel *)host_alloc(n * sizeof *out->px);
    for (y = 0; y < PMST_H; y++) {
        for (x = 0; x < PMST_W; x++) {
            uint32_t p = pixels[(size_t)y * PMST_W + x];
            int sel = band_of(scene, count, x, y, p);
            const Band *b;
            PmstMotionPixel *e;
            unsigned light;
            if (sel < 0) {
                continue;
            }
            b = &k_bands[scene][sel];
            e = &out->px[at++];
            light = (ch(p, 16) * 3u + ch(p, 8) * 6u + ch(p, 0)) / 10u;
            e->offset = y * PMST_W + x;
            e->base = p & 0xFFFFFFu;
            e->band = (uint8_t)sel;
            e->group = (uint8_t)(((x / 9u) + (y / 7u) + light / 13u) % b->colours);
            e->strength = (uint8_t)(112u + (light > 143u ? 143u : light));
            e->reserved = 0;
        }
    }
    out->count = n;
    out->scene = scene;
    out->bands = count;
    out->prepared = 1;
    return 0;
}

static int wave(unsigned v, unsigned colours)
{
    unsigned mid = colours / 2u, ramp = v <= mid ? v : colours - v;
    return (int)(ramp * 32u / mid) - 16;
}

static unsigned shifted(unsigned base, int delta, unsigned strength, unsigned brightness)
{
    int c = (int)base + delta * (int)strength / 255;
    if (c < 0) c = 0;
    else if (c > 255) c = 255;
    return (unsigned)c * brightness / 40u;
}

int pmst_motion_apply(const PmstMotion *m, uint64_t time_ms, unsigned brightness, uint32_t *pixels)
{
    int shifts[8][16][3];
    uint64_t callbacks;
    unsigned bi, g;
    size_t at;
    if (m == NULL || !m->prepared || brightness > 40u) {
        return -1;
    }
    memset(shifts, 0, sizeof shifts);
    /* floor(time_ms * 701 / 10000): the source's 70.1 Hz callbacks */
    callbacks = (time_ms / 10000u) * 701u + (time_ms % 10000u) * 701u / 10000u;
    for (bi = 0; bi < m->bands; bi++) {
        const Band *b = &k_bands[m->scene][bi];
        unsigned phase = (unsigned)((callbacks / b->period) % b->colours);
        for (g = 0; g < b->colours; g++) {
            int d = wave((g + phase) % b->colours, b->colours) - wave(g, b->colours);
            shifts[bi][g][0] = d * b->red / 32;
            shifts[bi][g][1] = d * b->green / 32;
            shifts[bi][g][2] = d * b->blue / 32;
        }
    }
    for (at = 0; at < m->count; at++) {
        const PmstMotionPixel *e = &m->px[at];
        const int *s = shifts[e->band][e->group];
        unsigned r = shifted(ch(e->base, 16), s[0], e->strength, brightness);
        unsigned gg = shifted(ch(e->base, 8), s[1], e->strength, brightness);
        unsigned b = shifted(ch(e->base, 0), s[2], e->strength, brightness);
        pixels[e->offset] = (r << 16) | (gg << 8) | b;
    }
    return 0;
}
