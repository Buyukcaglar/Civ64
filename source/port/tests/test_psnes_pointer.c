/*
 * test_psnes_pointer.c - the SNES graphics' mouse pointer, the edition's torch (docs/snes-graphics-record.md 39):
 * the three pictures decoded through the table C0:06D5 (the upper and the lower tile pairs, the 4-bit planes), the
 * colours C0:0B62 (colour 0 clear), a picture every six edition frames, an image too short refused.
 * No byte of the cartridge is in the repository: the colours, the table and the tiles are written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/psnes_pointer.h"
#include "../present/psnes_ppu.h"
#include "pdos_check.h"

#define ROM_SIZE 0x10000u

static uint8_t g_rom[ROM_SIZE];

static void put16(uint32_t at, unsigned v)
{
    g_rom[at] = (uint8_t)v;
    g_rom[at + 1u] = (uint8_t)(v >> 8);
}

/* pixel (x, y) of the 4-bit tile at `t` set to colour c */
static void set_px(uint32_t t, unsigned x, unsigned y, unsigned c)
{
    unsigned b = 0x80u >> x, i;
    for (i = 0; i < 4u; i++) {
        uint32_t at = t + (i >= 2u ? 16u : 0u) + 2u * y + (i & 1u);
        if (c >> i & 1u) g_rom[at] |= (uint8_t)b;
    }
}

int main(void)
{
    PsnesPointer p;
    unsigned f;
    memset(g_rom, 0, sizeof g_rom);
    for (f = 0; f < 16u; f++) put16(0x0B62u + 2u * f, f * 0x0421u);              /* grey f */
    for (f = 0; f < 3u; f++) {
        uint32_t upper = 0x2000u + 0x100u * f, lower = upper + 0x40u;
        put16(0x06D5u + 4u * f, upper);
        put16(0x06D7u + 4u * f, lower);
        set_px(upper, 0, 0, 1u + f);            /* the left upper tile's top left */
        set_px(upper + 32u, 7, 7, 15u);         /* the right upper tile's last pixel: (15, 7) */
        set_px(lower, 3, 2, 9u);                /* the left lower tile: (3, 10) */
        set_px(lower + 32u, 0, 7, 6u);          /* the right lower tile: (8, 15) */
    }
    CHECK(psnes_pointer_init(&p, g_rom, ROM_SIZE) == 1 && p.ok, "decoded");
    for (f = 0; f < 3u; f++) {
        CHECK(p.argb[f][0] == (0xFF000000u | psnes_ppu_xrgb((uint16_t)((1u + f) * 0x0421u))),
              "picture %u: its own colour at the top left (%08X)", f, p.argb[f][0]);
        CHECK(p.argb[f][7 * 16 + 15] == (0xFF000000u | psnes_ppu_xrgb((uint16_t)(15u * 0x0421u))),
              "picture %u: colour 15 at (15, 7)", f);
        CHECK(p.argb[f][10 * 16 + 3] == (0xFF000000u | psnes_ppu_xrgb((uint16_t)(9u * 0x0421u))),
              "picture %u: the lower pair at (3, 10)", f);
        CHECK(p.argb[f][15 * 16 + 8] == (0xFF000000u | psnes_ppu_xrgb((uint16_t)(6u * 0x0421u))),
              "picture %u: the lower right tile at (8, 15)", f);
        CHECK(p.argb[f][1] == 0u && p.argb[f][8 * 16] == 0u, "picture %u: colour 0 clear", f);
    }
    CHECK(psnes_pointer_frame(0) == 0 && psnes_pointer_frame(PSNES_POINTER_US - 1u) == 0, "picture 0 for six frames");
    CHECK(psnes_pointer_frame(PSNES_POINTER_US) == 1 && psnes_pointer_frame(2u * PSNES_POINTER_US) == 2,
          "then 1, then 2");
    CHECK(psnes_pointer_frame(3u * PSNES_POINTER_US) == 0, "then 0 again");
    put16(0x06D5u, 0xFFF0u);
    CHECK(psnes_pointer_init(&p, g_rom, ROM_SIZE) == 0 && !p.ok, "a picture past the image's end refused");
    CHECK(psnes_pointer_init(&p, g_rom, 0x8000u) == 0 && !p.ok, "an image too short refused");
    return pdos_check_finish("test_psnes_pointer");
}
