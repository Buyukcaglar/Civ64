/*
 * patari_ym.c - the YM2149F model of the Atari sound source (patari_ym.h, docs/atari-audio-record.md 4).
 */
#include "patari_ym.h"

#include <string.h>

/* the 32 steps of the chip's volume scale, the datasheet's nominal 1.5 dB a step (Q13: 8,191 the loudest); a fixed
 * volume v plays step 2v + 1, volume 0 silence */
static const uint16_t g_level[32] = {
    0, 46, 55, 65, 77, 92, 109, 130, 154, 183, 218, 259, 308, 366, 435, 517,
    614, 730, 868, 1031, 1226, 1457, 1731, 2057, 2445, 2906, 3454, 4105, 4879, 5799, 6892, 8191
};
#define STEP_TICKS ((uint64_t)PATARI_YM_STEP_CYCLES * PATARI_YM_TICKS_PER_CYCLE)
#define HP_ALPHA 795213     /* Q30: 1 - exp(-2 pi 5.2 / 44,100) */

/* v / 2^s rounded toward minus infinity */
static int64_t shr(int64_t v, unsigned s)
{
    return v >= 0 ? v >> s : -(((-v) + (((int64_t)1 << s) - 1)) >> s);
}

void patari_ym_reset(PatariYm *y)
{
    memset(y, 0, sizeof *y);
    y->lfsr = 1u;
    y->rem = STEP_TICKS;
}

void patari_ym_write(PatariYm *y, unsigned reg, uint8_t value)
{
    if (reg < 16u) y->reg[reg] = value;
}

int patari_ym_level(const PatariYm *y)
{
    unsigned c;
    int sum = 0;
    for (c = 0u; c < 3u; c++) {
        unsigned tone_off = (y->reg[7] >> c) & 1u, noise_off = (y->reg[7] >> (c + 3u)) & 1u;
        unsigned on = (y->tone[c] | tone_off) & ((y->lfsr & 1u) | noise_off), v = y->reg[8u + c];
        if (on && (v & 0x10u) == 0u && (v & 0x0Fu) != 0u) sum += g_level[2u * (v & 0x0Fu) + 1u];
    }
    return sum;
}

/* one counter step: the tones, then the noise at half the rate */
static void step(PatariYm *y)
{
    unsigned c;
    for (c = 0u; c < 3u; c++) {
        unsigned period = y->reg[2u * c] | ((y->reg[2u * c + 1u] & 0x0Fu) << 8);
        if (period == 0u) period = 1u;
        if (++y->count[c] >= period) {
            y->count[c] = 0u;
            y->tone[c] ^= 1u;
        }
    }
    y->prescale ^= 1u;
    if (y->prescale == 0u) {
        unsigned period = y->reg[6] & 0x1Fu;
        if (period == 0u) period = 1u;
        if (++y->noise_count >= period) {
            uint32_t bit = (y->lfsr ^ (y->lfsr >> 3)) & 1u;
            y->noise_count = 0u;
            y->lfsr = (y->lfsr >> 1) | (bit << 16);
        }
    }
}

static int16_t output(PatariYm *y, int64_t mean)
{
    int64_t x = mean * 65536, v;
    y->hp += shr((x - y->hp) * HP_ALPHA, 30u);
    v = shr(x - y->hp + 32768, 16u);
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}

size_t patari_ym_run(PatariYm *y, uint64_t ticks, int16_t *out, size_t room)
{
    size_t n = 0u;
    while (ticks > 0u) {
        uint64_t span = PATARI_YM_TICKS_PER_SAMPLE - y->pos;
        if (span > ticks) span = ticks;
        if (y->pos + span == PATARI_YM_TICKS_PER_SAMPLE && n == room) break;
        ticks -= span;
        y->pos += span;
        while (span > 0u) {
            uint64_t dt = span < y->rem ? span : y->rem;
            y->area += (int64_t)patari_ym_level(y) * (int64_t)dt;
            y->rem -= dt;
            span -= dt;
            if (y->rem == 0u) {
                step(y);
                y->rem = STEP_TICKS;
            }
        }
        if (y->pos == PATARI_YM_TICKS_PER_SAMPLE) {
            out[n++] = output(y, y->area / (int64_t)PATARI_YM_TICKS_PER_SAMPLE);
            y->area = 0;
            y->pos = 0u;
        }
    }
    return n;
}
