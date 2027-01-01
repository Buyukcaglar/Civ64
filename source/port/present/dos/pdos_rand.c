/*
 * pdos_rand.c - the presentation-local DOS generator (pdos_rand.h; extension D4a; ext-d1-draft-B.md
 * 9.3).  The constants are the immediates of R:2045:2AEA (mov ax, 43FDh; mov dx, 3; add ax, 9EC3h;
 * adc dx, 26h).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>

#include "pdos_rand.h"

/* calls of pdos_srand and pdos_rand (pdos_random through pdos_rand): C.15.1 item 7's counter */
static uint32_t g_calls;

uint32_t pdos_rand_calls(void)
{
    return g_calls;
}

void pdos_srand(PdosRand *r, uint16_t seed)
{
    g_calls++;
    r->s = seed;
}

uint16_t pdos_rand(PdosRand *r)
{
    g_calls++;
    r->s = (uint32_t)(r->s * 0x000343FDu + 0x00269EC3u);
    return (uint16_t)((r->s >> 16) & 0x7FFFu);
}

int16_t pdos_random(PdosRand *r, int16_t n)
{
    int32_t v = (int32_t)(int16_t)pdos_rand(r);       /* cwd: 0 .. 7FFFh */
    int64_t prod = (int64_t)n * (int64_t)v;           /* R:2045:31DE: 32-bit product */
    int32_t p32 = (int32_t)(uint32_t)((uint64_t)prod & 0xFFFFFFFFu);
    int32_t sh = p32 >= 0 ? p32 / 32768 : -((-(int64_t)p32 + 32767) / 32768);   /* sar 15: floor */
    return (int16_t)(uint16_t)((uint32_t)sh & 0xFFFFu);
}

uint16_t pdos_effect_seed(const char *effect, uint32_t ordinal)
{
    uint32_t h = 2166136261u;                         /* FNV-1a, 32 bits */
    int i;
    if (effect != NULL) {
        for (; *effect != '\0'; effect++) {
            h = (h ^ (uint8_t)*effect) * 16777619u;
        }
    }
    for (i = 0; i < 4; i++) {
        h = (h ^ (uint8_t)(ordinal >> (8 * i))) * 16777619u;
    }
    return (uint16_t)((h ^ (h >> 16)) & 0xFFFFu);
}
