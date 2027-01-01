/*
 * test_psnes_cityview.c - the SNES graphics' city picture (OPT-GFX-SNES-04, sixth part; docs/snes-graphics-record.md
 * 24): a hand-made image laid out as the cartridge's tables (the backdrop maps and tiles, the objects, the slots,
 * the improvements', wonders' and huts' slot lists, the colour sets, the box's steps and tiles, the packed digits,
 * a glyph of the in-game font) made the picture (present/psnes_cityview.c): the unpacking, the slots of the
 * improvements (the modern ones), wonders, huts (the levels, a taken group, the kinds, the cap) and citizens (the
 * turns, the specialists, the era, the step), the backdrop's tiles (the roads' set), the blending, the pylons, BG1's
 * map, the colours, the name's tiles, the box's steps, the year and its era, the fade's and box's timing, the
 * layout byte, the bridge idle.
 * No byte of the cartridge is in the repository: the image is written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_cityview.h"
#include "../present/psnes_ppu.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x180000u
#define A(b, o) ((uint32_t)((b) - 0xC0) << 16 | (uint32_t)(o))
#define PACKED A(0xD1, 0x0000)          /* the objects' tile: two blocks */
#define HUT_TILE A(0xD0, 0x8000)
#define PYLON_TILE A(0xD0, 0x9000)

static uint8_t *g_rom;
static PsnesPpu g_p;

static void w8(uint32_t a, unsigned v)
{
    g_rom[a] = (uint8_t)v;
}

static void w16(uint32_t a, unsigned v)
{
    g_rom[a] = (uint8_t)v;
    g_rom[a + 1u] = (uint8_t)(v >> 8);
}

static void object(unsigned id, unsigned bank, unsigned addr, unsigned w, unsigned h)
{
    uint32_t e = A(0xC1, 0x2834) + 7u * (id - 1u);
    w16(e, addr);
    w8(e + 2u, bank);
    w16(e + 3u, w);
    w16(e + 5u, h);
}

/* the box's step k: one copy of w x h entries (first + i) to the map's (row, col) */
static void box_step(unsigned k, unsigned row, unsigned col, unsigned w, unsigned h, unsigned first)
{
    uint32_t t = A(0xD1, 0xD000) + 0x20u * k, src = A(0xD0, 0xC000) + 0x100u * k;
    unsigned i;
    w16(A(0xD1, 0xB99B) + 2u * k, 0xD000u + 0x20u * k);
    w16(t, 1u);
    w16(t + 2u, 0xC000u + 0x100u * k);
    w8(t + 4u, 0xD0u);
    w16(t + 5u, 0x2C20u + 2u * (32u * row + col));
    w8(t + 7u, 0x7Eu);
    w16(t + 8u, w);
    w16(t + 10u, h);
    for (i = 0; i < w * h; i++) w16(src + 2u * i, first + i);
}

static void make_image(void)
{
    unsigned i, k, s;
    uint32_t p;
    /* the backdrop: every size's map at CF:B000, its cell 0 tile 1, cell 1 tile 0C1h */
    for (i = 0; i <= 28u; i++) w16(A(0xC1, 0x320C) + 2u * i, 0xB000u);
    w16(A(0xCF, 0xB000), 1u);
    w16(A(0xCF, 0xB002), 0xC1u);
    memset(g_rom + A(0xCF, 0x62B1) + 64u, 0x11, 64);
    memset(g_rom + A(0xCF, 0xA6B1) + 64u, 0x22, 64);
    memset(g_rom + A(0xCF, 0x92B1) + 64u, 0x33, 64);
    /* the objects: all one packed tile, the huts and the pylons raw */
    for (i = 1; i <= 87u; i++) object(i, 0xD1u, 0x0000u, 1u, 1u);
    for (i = 0x2Eu; i < 0x42u; i++) object(i, 0xD0u, 0x8000u, 1u, 1u);
    object(0x13u, 0xD0u, 0x9000u, 1u, 1u);
    p = PACKED;                         /* a run of 05h over bytes 0..15, 16 bytes 0; a block of 32 bytes 0 */
    w8(p++, 1u);
    w8(p++, 0x05u);
    w8(p++, 0xFFu);
    w8(p++, 0xFFu);
    w8(p++, 0u);
    w8(p++, 0u);
    p += 16u;
    w8(p++, 0u);
    p += 32u;
    w8(p, 0xFFu);
    for (i = 0; i < 8u; i++) {
        w8(HUT_TILE + 2u * i, 0x80u);   /* the hut: column 0 in colour 1 */
        w8(PYLON_TILE + 2u * i, 0x01u);
    }
    /* slot s: the bitmap's tile s + 32 (two words summed, an object's height above) */
    for (s = 0; s < PSNES_CV_SLOTS; s++) {
        w16(A(0xC1, 0x2A98) + 4u * s, 0x800u + 64u * (s + 32u));
        w16(A(0xC1, 0x2A98) + 4u * s + 2u, 0u);
    }
    w8(A(0xC1, 0x2A95), 0x4Cu);
    w8(A(0xC1, 0x2A96), 0x4Du);
    w8(A(0xC1, 0x2A97), 0x4Eu);
    /* improvement i in slot i; wonder i in slot 30 + i (every layout) */
    for (i = 0; i < 16u; i++) {
        w16(A(0xC1, 0x2CE8) + 2u * i, 0x2D08u);
        w16(A(0xC1, 0x2E58) + 2u * i, 0x2E78u);
    }
    for (i = 0; i < 21u; i++) {
        w8(A(0xC1, 0x2D08) + i, i + 1u);
        w8(A(0xC1, 0x2E78) + i, 30u + i);
    }
    for (i = 0; i < 29u; i++) w8(A(0xC1, 0x2F9E) + i, 0x2Eu + i);   /* the hut's object: 2Eh + its index */
    w8(A(0xC1, 0x2FBB), 0xF0u);         /* the first hut's kinds 0 and 15 */
    w16(A(0xC1, 0x301B), 0x3023u);
    w16(A(0xC1, 0x301D), 0x30C6u);
    w16(A(0xC1, 0x301F), 0x3169u);
    w16(A(0xC1, 0x3021), 0x3023u);
    w8(A(0xC1, 0x30C6), 70u);
    w8(A(0xC1, 0x30C7), 0xFEu);
    w8(A(0xC1, 0x30C8), 0xFFu);
    /* the levels: 1 the groups (60, 61) and (1, 62); 2..28 the slot 62 + level; then one more */
    p = A(0xC1, 0x3023);
    w8(p++, 60u);
    w8(p++, 61u);
    w8(p++, 0xFEu);
    w8(p++, 1u);
    w8(p++, 62u);
    w8(p++, 0xFEu);
    w8(p++, 0xFFu);
    for (k = 2; k <= 29u; k++) {
        w8(p++, 62u + k);
        w8(p++, 0xFEu);
        w8(p++, 0xFFu);
    }
    /* the colour set 1: rows 0 and 1 of D1:C100 into the colours' rows 0 and 2 */
    w16(A(0xD1, 0xBB61), 0xC000u);
    w16(A(0xD1, 0xC000), 1u);
    w16(A(0xD1, 0xC002), 0xC100u);
    w8(A(0xD1, 0xC004), 0xD1u);
    w16(A(0xD1, 0xC005), 0u);
    for (i = 0; i < 8u; i++) w8(A(0xD1, 0xC007) + i, i == 0u ? 0u : i == 2u ? 1u : 0xFFu);
    for (i = 0; i < 32u; i++) w16(A(0xD1, 0xC100) + 2u * i, 0x100u + i);
    /* the box: step 10 a 2 x 2 at (5, 15), step 1 the 20 x 4 at (4, 6); its tiles; the packed digits */
    for (k = 1; k <= 10u; k++) w16(A(0xD1, 0xB99B) + 2u * k, 0xCF00u);
    w16(A(0xD1, 0xCF00), 0u);
    box_step(10u, 5u, 15u, 2u, 2u, 0x2001u);
    box_step(1u, 4u, 6u, 20u, 4u, 0x2100u);
    for (i = 0; i < 0x200u; i++) w8(A(0xD0, 0xB528) + i, i);
    p = A(0xCC, 0x4C67);
    for (k = 0; k < 64u; k++) {
        w8(p++, 0u);
        for (i = 0; i < 32u; i++) w8(p++, k);
    }
    w8(p, 0xFFu);
    /* the font's A (0Bh): its top row's column 0 the stroke, the second row's column 1 the shadow */
    w8(0x120000u + 0x0Bu * 16u, 0x80u);
    w8(0x120000u + 0x0Bu * 16u + 3u, 0x40u);
}

static void base(PsnesCityViewIn *in)
{
    memset(in, 0, sizeof *in);
    in->index = 1;
    in->size = 1;
    in->content = 1;
    in->year = -3980;
    strcpy(in->name, "A");
}

static void test_unpack(void)
{
    uint8_t out[128];
    int n = psnes_cv_decompress(g_rom, ROM_SIZE, PACKED, out, sizeof out), i, ok = 1;
    CHECK(n == 64, "the packed tile: %d bytes", n);
    for (i = 0; i < 64; i++)
        if (out[i] != (i < 16 ? 0x05u : 0u)) ok = 0;
    CHECK(ok, "the run fills bytes 0..15, the literals the rest");
    CHECK(psnes_cv_decompress(g_rom, ROM_SIZE, PACKED, out, 32u) == -1, "beyond the room: -1");
    CHECK(psnes_cv_decompress(g_rom, 0x100u, PACKED, out, sizeof out) == -1, "beyond the image: -1");
}

static void test_slots(void)
{
    PsnesCityViewIn in;
    uint8_t s[PSNES_CV_SLOTS];
    int i, n;
    base(&in);
    in.buildings = 1u | 2u | 4u | 16u | 1u << 18;
    in.wonders = 1u | 1u << 20;
    CHECK(psnes_cv_slots(g_rom, ROM_SIZE, &in, s) == 1, "the slots filled");
    CHECK(s[1] == 1u && s[2] == 2u && s[3] == 3u && s[5] == 5u && s[19] == 0x13u && s[4] == 0u,
          "the improvements in their slots: %u %u %u %u %u", s[1], s[2], s[3], s[5], s[19]);
    CHECK(s[30] == 0x19u && s[50] == 0x2Du, "the wonders: %02X %02X", s[30], s[50]);
    /* level 1: (60, 61) huts; (1, 62) skipped, its first slot the Palace's; the city 1: the plainest kind's odd
     * variant (8) */
    CHECK(s[60] == 0x36u && s[61] == 0x36u && s[62] == 0u, "the huts of level 1: %02X %02X %02X", s[60], s[61],
          s[62]);
    CHECK(s[64] == 0u, "level 2 beyond the size: %02X", s[64]);
    CHECK(s[120] == 0x48u && s[122] == 0u, "one content citizen: %02X", s[120]);
    in.modern = 1;
    in.index = 2;
    (void)psnes_cv_slots(g_rom, ROM_SIZE, &in, s);
    CHECK(s[2] == 0x42u && s[3] == 0x43u && s[5] == 0x45u && s[1] == 1u, "the modern barracks, granary, market");
    CHECK(s[60] == 0x2Eu, "the city 2: the even variant: %02X", s[60]);
    /* the advances: the kinds by the hut's number and the layout's bit 3, within the size's bounds */
    in.advances = 30;
    (void)psnes_cv_slots(g_rom, ROM_SIZE, &in, s);
    CHECK(s[60] == 0x2Eu + 18u && s[61] == 0x2Eu + 26u, "kind 5: %02X %02X", s[60], s[61]);
    in.style = 8;
    (void)psnes_cv_slots(g_rom, ROM_SIZE, &in, s);
    CHECK(s[60] == 0x2Eu + 1u && s[61] == 0x2Eu + 26u, "the first hut's other kind: %02X %02X", s[60], s[61]);
    in.style = 0;
    in.advances = 200;
    (void)psnes_cv_slots(g_rom, ROM_SIZE, &in, s);
    CHECK(s[60] == 0x2Eu + 3u && s[61] == 0x2Eu + 11u, "the size's bound 6: %02X %02X", s[60], s[61]);
    in.style = 2;
    (void)psnes_cv_slots(g_rom, ROM_SIZE, &in, s);
    CHECK(s[60] == 0u && s[70] != 0u, "another hut list: %02X %02X", s[60], s[70]);
    /* the levels: one each, at most 28 */
    base(&in);
    in.size = 30;
    in.content = 0;
    in.specialists = 0;
    (void)psnes_cv_slots(g_rom, ROM_SIZE, &in, s);
    CHECK(s[64] != 0u && s[90] != 0u && s[91] == 0u, "levels 2..28, not 29: %02X %02X %02X", s[64], s[90], s[91]);
    /* the citizens: happy, content, unhappy, a man and a woman in turn across them, then the specialists */
    base(&in);
    in.size = 9;
    in.happy = 1;
    in.content = 2;
    in.unhappy = 1;
    in.specialists = 4;
    in.specialist_types = 1u | 0u << 2 | 2u << 4 | 3u << 6;
    in.people = 1;
    (void)psnes_cv_slots(g_rom, ROM_SIZE, &in, s);
    CHECK(s[120] == 0x46u + 9u && s[122] == 0x49u + 9u && s[124] == 0x48u + 9u && s[126] == 0x4Bu + 9u,
          "happy, content, content, unhappy in turn: %02X %02X %02X %02X", s[120], s[122], s[124], s[126]);
    CHECK(s[128] == 0x4Cu + 9u && s[130] == 0x4Du + 9u && s[132] == 0x4Eu + 9u && s[134] == 0u,
          "the specialists (type 0 none): %02X %02X %02X %02X", s[128], s[130], s[132], s[134]);
    base(&in);
    in.size = 16;
    in.content = 6;
    in.specialists = 10;
    (void)psnes_cv_slots(g_rom, ROM_SIZE, &in, s);
    for (i = 120, n = 0; i < 136; i++) n += s[i] != 0u;
    CHECK(n == 8 && s[125] == 0x49u && s[126] == 0x4Cu && s[127] == 0x4Cu,
          "size 16: a slot each; the ninth and tenth specialists entertainers: %d %02X %02X %02X", n, s[125], s[126],
          s[127]);
    CHECK(psnes_cv_slots(g_rom, 0x1000u, &in, s) == 0, "a small image: 0");
}

static uint8_t px_byte(unsigned tile, unsigned off)
{
    uint16_t v = g_p.vram[(64u * tile + off) / 2u];
    return (uint8_t)(off & 1u ? v >> 8 : v);
}

static void test_compose(void)
{
    PsnesCityViewIn in;
    int i, ok;
    base(&in);
    in.buildings = 1u;
    CHECK(psnes_cv_compose(&g_p, g_rom, ROM_SIZE, &in, 7) == 1, "composed");
    CHECK(px_byte(0, 0) == 0x11u && px_byte(0, 63) == 0x11u && px_byte(1, 0) == 0x22u && px_byte(2, 0) == 0u,
          "the backdrop's tiles: %02X %02X %02X", px_byte(0, 0), px_byte(1, 0), px_byte(2, 0));
    /* the Palace (slot 1: tile 33) over the empty tile: the packed tile; the huts at 60, 61 raw */
    CHECK(px_byte(33, 0) == 0x05u && px_byte(33, 16) == 0u, "the Palace: %02X", px_byte(33, 0));
    CHECK(px_byte(92, 0) == 0x80u, "a hut: %02X", px_byte(92, 0));
    CHECK(px_byte(152, 0) == 0x05u, "the citizen at slot 120: %02X", px_byte(152, 0));
    CHECK(g_p.vram[0x7000u] == 0u && g_p.vram[0x7000u + 0x37Fu] == 0x37Fu && g_p.vram[0x7380u] == 0x8360u &&
          g_p.vram[0x73A0u] == 0u, "BG1's map: the bitmap's tiles, row 28 8360h");
    CHECK(g_p.cgram[0] == 0x100u && g_p.cgram[15] == 0x10Fu && g_p.cgram[16] == 0u && g_p.cgram[32] == 0x110u,
          "the colours: %04X %04X %04X", g_p.cgram[0], g_p.cgram[16], g_p.cgram[32]);
    CHECK(g_p.bgmode == 3u && g_p.bgsc[0] == 0x70u && g_p.bgsc[1] == 0x74u && g_p.bgnba[0] == 0x70u &&
          g_p.tm == 0x13u && g_p.inidisp == 7u, "the registers");
    CHECK(g_p.vram[0x7E00u] == 0x7FFFu && g_p.vram[0x7E01u] == 0xFFBFu && g_p.vram[0x7E10u] == 0xFFFFu &&
          g_p.vram[0x7E08u] == 0u && g_p.vram[0x7F00u] == 0xFFFFu,
          "the name's tiles: %04X %04X %04X", g_p.vram[0x7E00u], g_p.vram[0x7E01u], g_p.vram[0x7E10u]);
    CHECK(g_p.vram[0x7C00u] == 0x0100u && g_p.vram[0x7C01u] == 0x0302u, "the box's tiles");
    CHECK(g_p.vram[0x7900u] == 0x1010u && g_p.vram[0x7910u] == 0x1111u, "the digits from the unpacked 200h");
    for (i = 0, ok = 1; i < 0x400; i++)
        if (g_p.vram[0x7400u + (unsigned)i] != 0x00C0u) ok = 0;
    CHECK(ok, "BG2's map empty");
    /* the roads' set; the blending over the backdrop; the pylons */
    in.roads = 1;
    in.buildings = 1u << 18;
    in.content = 0;
    w16(A(0xC1, 0x2A98) + 4u * 19u, 0x800u);    /* the power plant at tile 0 */
    (void)psnes_cv_compose(&g_p, g_rom, ROM_SIZE, &in, 15);
    CHECK(px_byte(1, 0) == 0x33u, "the roads' tiles: %02X", px_byte(1, 0));
    CHECK(px_byte(0, 0) == 0x11u && px_byte(4, 0) == 0x01u && px_byte(28, 0) == 0x01u && px_byte(29, 0) == 0u,
          "the pylons every fourth tile: %02X %02X %02X", px_byte(0, 0), px_byte(4, 0), px_byte(28, 0));
    CHECK(px_byte(0, 1) == 0x10u && px_byte(0, 2) == 0x11u, "tile 0's pylon pixel opaque, the next row kept");
    w16(A(0xC1, 0x2A98) + 4u * 19u, 0x800u + 64u * 51u);
    in.buildings = 1u;
    w16(A(0xC1, 0x2A98) + 4u * 1u, 0x800u);     /* the Palace over the backdrop's tile 0 */
    (void)psnes_cv_compose(&g_p, g_rom, ROM_SIZE, &in, 15);
    CHECK(px_byte(0, 0) == 0x15u && px_byte(0, 16) == 0x10u && px_byte(0, 32) == 0x10u,
          "the blend: the transparent pixels keep the backdrop: %02X %02X %02X", px_byte(0, 0), px_byte(0, 16),
          px_byte(0, 32));
    w16(A(0xC1, 0x2A98) + 4u * 1u, 0x800u + 64u * 33u);
    CHECK(psnes_cv_compose(&g_p, g_rom, 0x1000u, &in, 15) == 0, "a small image: 0");
}

static void test_box(void)
{
    PsnesCityViewIn in;
    uint16_t *m = g_p.vram + 0x7400u;
    base(&in);
    (void)psnes_cv_compose(&g_p, g_rom, ROM_SIZE, &in, 15);
    psnes_cv_box(&g_p, g_rom, ROM_SIZE, 1, -3980);
    CHECK(m[5 * 32 + 15] == 0x2001u && m[6 * 32 + 16] == 0x2004u && m[4 * 32 + 6] == 0x00C0u, "stage 1: step 10");
    psnes_cv_box(&g_p, g_rom, ROM_SIZE, 9, -3980);
    CHECK(m[5 * 32 + 15] == 0x2001u && m[4 * 32 + 6] == 0x00C0u && m[5 * 32 + 18] == 0x00C0u,
          "stage 9: steps 10..2");
    psnes_cv_box(&g_p, g_rom, ROM_SIZE, 10, -3980);
    CHECK(m[4 * 32 + 6] == 0x2100u && m[7 * 32 + 25] == 0x2100u + 79u, "stage 10: step 1's box");
    CHECK(m[5 * 32 + 18] == 0x20A3u && m[5 * 32 + 21] == 0x20A0u && m[6 * 32 + 19] == 0x20B9u,
          "3980: the digits: %04X %04X %04X", m[5 * 32 + 18], m[5 * 32 + 21], m[6 * 32 + 19]);
    CHECK(m[6 * 32 + 23] == 0x20AAu && m[6 * 32 + 24] == 0x20ABu && m[5 * 32 + 23] == 0x2100u + 37u, "BC");
    psnes_cv_box(&g_p, g_rom, ROM_SIZE, 10, 50);
    CHECK(m[5 * 32 + 18] == 0x2093u && m[6 * 32 + 19] == 0x2093u && m[5 * 32 + 20] == 0x20A5u &&
          m[6 * 32 + 21] == 0x20B0u, "50: two blank, then 5 0");
    CHECK(m[6 * 32 + 23] == 0x20BAu && m[6 * 32 + 24] == 0x20BBu, "AD");
    psnes_cv_box(&g_p, g_rom, ROM_SIZE, 10, 0);
    CHECK(m[5 * 32 + 20] == 0x2093u && m[5 * 32 + 21] == 0x20A0u, "0: the last digit kept");
    psnes_cv_box(&g_p, g_rom, ROM_SIZE, 0, 0);
    CHECK(m[5 * 32 + 15] == 0x00C0u, "stage 0: no box");
}

static void test_phase(void)
{
    int b, s;
    psnes_cv_phase(0u, &b, &s);
    CHECK(b == 1 && s == 0, "the start: %d %d", b, s);
    psnes_cv_phase(33334u, &b, &s);
    CHECK(b == 2, "a step of the fade: %d", b);
    psnes_cv_phase(470000u, &b, &s);
    CHECK(b == 15 && s == 0, "the fade over: %d %d", b, s);
    psnes_cv_phase(1999999u, &b, &s);
    CHECK(s == 0, "the box not yet: %d", s);
    psnes_cv_phase(2000000u, &b, &s);
    CHECK(s == 1, "its first step: %d", s);
    psnes_cv_phase(2000000u + 9u * 16667u, &b, &s);
    CHECK(s == 10, "the box whole with the year: %d", s);
    psnes_cv_phase(60000000u, &b, &s);
    CHECK(b == 15 && s == 10, "later: %d %d", b, s);
    CHECK(psnes_cv_style(0, 0) == 0 && psnes_cv_style(1, 0) == 37 && psnes_cv_style(0, 1) == 101 &&
          psnes_cv_style(7, 3) == (7 * 37 + 303) % 256, "the layout byte");
}

static void test_bridge(void)
{
    HostEvent e, out[2];
    psnes_cityview_reset();
    CHECK(psnes_cityview_ready() == 0, "idle");
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_LBUTTONDOWN;
    CHECK(psnes_cityview_filter(&e, out, 2) == 0, "idle: a click not taken");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_cityview <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    make_image();
    test_unpack();
    test_slots();
    test_compose();
    test_box();
    test_phase();
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_cityview");
}
