/*
 * psnes_pointer.c - the SNES graphics' mouse pointer, the edition's torch (psnes_pointer.h).
 */
#include <string.h>

#include "psnes_pointer.h"
#include "psnes_ppu.h"

#define COLOURS 0x0B62u                 /* C0:0B62, OBJ palette 7 */
#define TABLE 0x06D5u                   /* C0:06D5: two words a picture, its upper and lower tile pairs */

/* pixel (x, y) of the 4-bit-plane tile at `t` */
static unsigned pixel(const uint8_t *t, unsigned x, unsigned y)
{
    unsigned s = 7u - x;
    return ((t[2u * y] >> s) & 1u) | ((t[2u * y + 1u] >> s) & 1u) << 1 | ((t[16u + 2u * y] >> s) & 1u) << 2 |
           ((t[17u + 2u * y] >> s) & 1u) << 3;
}

int psnes_pointer_init(PsnesPointer *p, const uint8_t *rom, uint32_t size)
{
    uint32_t pal[16];
    unsigned f, i, x, y;
    memset(p, 0, sizeof *p);
    if (rom == NULL || size < 0x10000u) return 0;
    for (i = 0; i < 16u; i++)
        pal[i] = 0xFF000000u | psnes_ppu_xrgb((uint16_t)(rom[COLOURS + 2u * i] | rom[COLOURS + 2u * i + 1u] << 8));
    for (f = 0; f < PSNES_POINTER_FRAMES; f++) {
        for (y = 0; y < 16u; y++) {
            unsigned half = rom[TABLE + 4u * f + 2u * (y / 8u)] | rom[TABLE + 4u * f + 2u * (y / 8u) + 1u] << 8;
            if (half + 64u > size) return 0;
            for (x = 0; x < 16u; x++) {
                unsigned c = pixel(rom + half + 32u * (x / 8u), x % 8u, y % 8u);
                p->argb[f][y * 16u + x] = c == 0u ? 0u : pal[c];
            }
        }
    }
    p->ok = 1;
    return 1;
}

int psnes_pointer_frame(uint64_t us)
{
    return (int)(us / PSNES_POINTER_US % PSNES_POINTER_FRAMES);
}
