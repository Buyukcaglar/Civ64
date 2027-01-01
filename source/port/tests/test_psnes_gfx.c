/*
 * test_psnes_gfx.c - the SNES graphics profile's parts (OPT-GFX-SNES-01..03, docs/snes-graphics-record.md 3, 4, 10,
 * 11): the main CPU on a hand-written program run by the machine (present/psnes_cpu.c, psnes_machine.c), the picture
 * unit on hand-set registers and memories (present/psnes_ppu.c), and the machine and the profile's preparation on
 * the cartridge (present/psnes_profile.c), the image read at run time from build\snesdata\civilization.sfc, else the
 * local _references\snes copy (that part skipped when neither is there).  No byte of the cartridge is in the
 * repository; the vectors are hand-written.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_audio.h"
#include "../present/psnes_machine.h"
#include "../present/psnes_ppu.h"
#include "../present/psnes_profile.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

static PsnesMachine g_m, g_m2;
static PsnesPpu g_p;
static uint8_t g_prog[0x10000];
static uint32_t g_line[PSNES_PPU_W];

/* ---- the CPU, through the machine ---------------------------------------------------------------------------- */

/* at 00:8000 of a 64 KiB HiROM image (bank 00's 8000h..FFFFh are the file's 8000h..FFFFh) */
static const uint8_t k_main[] = {
    0x78,                   /* 8000 SEI */
    0x18, 0xFB,             /* 8001 CLC, XCE: native */
    0xC2, 0x30,             /* 8003 REP #$30: 16-bit A, X and Y */
    0xA2, 0xFF, 0x1F,       /* 8005 LDX #$1FFF */
    0x9A,                   /* 8008 TXS */
    0xA9, 0x34, 0x12,       /* 8009 LDA #$1234 */
    0x8D, 0x00, 0x00,       /* 800C STA $0000 */
    0x18,                   /* 800F CLC */
    0x69, 0x11, 0x11,       /* 8010 ADC #$1111 */
    0x8D, 0x02, 0x00,       /* 8013 STA $0002 */
    0xF8, 0x18,             /* 8016 SED, CLC */
    0xA9, 0x19, 0x00,       /* 8018 LDA #$0019 */
    0x69, 0x28, 0x00,       /* 801B ADC #$0028: 0047h in decimal */
    0x8D, 0x04, 0x00,       /* 801E STA $0004 */
    0xD8,                   /* 8021 CLD */
    0xA2, 0x05, 0x00,       /* 8022 LDX #$0005 */
    0xCA,                   /* 8025 DEX */
    0xD0, 0xFD,             /* 8026 BNE 8025 */
    0x8E, 0x05, 0x00,       /* 8028 STX $0005: 00 00 */
    0xE2, 0x20,             /* 802B SEP #$20: 8-bit A */
    0xA9, 0x0C,             /* 802D LDA #12 */
    0x8D, 0x02, 0x42,       /* 802F STA $4202 */
    0xA9, 0x0B,             /* 8032 LDA #11 */
    0x8D, 0x03, 0x42,       /* 8034 STA $4203: 132 */
    0xEA, 0xEA, 0xEA, 0xEA, /* 8037 NOP x 4 */
    0xAD, 0x16, 0x42,       /* 803B LDA $4216 */
    0x8D, 0x07, 0x00,       /* 803E STA $0007 */
    0x20, 0x70, 0x80,       /* 8041 JSR $8070 */
    0xC2, 0x20,             /* 8044 REP #$20 */
    0xA9, 0x03, 0x00,       /* 8046 LDA #$0003: 4 bytes */
    0xA2, 0x00, 0x00,       /* 8049 LDX #$0000 */
    0xA0, 0x00, 0x01,       /* 804C LDY #$0100 */
    0x54, 0x00, 0x00,       /* 804F MVN $00,$00 */
    0xE2, 0x20,             /* 8052 SEP #$20 */
    0x9C, 0x10, 0x00,       /* 8054 STZ $0010 */
    0xA9, 0x80,             /* 8057 LDA #$80 */
    0x8D, 0x00, 0x42,       /* 8059 STA $4200: the NMI on */
    0x4C, 0x5C, 0x80,       /* 805C JMP $805C */
};
static const uint8_t k_nmi[] = {0xEE, 0x10, 0x00, 0x40};                 /* 8060 INC $0010, RTI */
static const uint8_t k_sub[] = {0xA9, 0x5A, 0x8D, 0x08, 0x00, 0x60};     /* 8070 LDA #$5A, STA $0008, RTS */

static void test_cpu(void)
{
    static const uint8_t want[] = {0x34, 0x12, 0x45, 0x23, 0x47, 0x00, 0x00, 0x84, 0x5A};
    int ended, i;
    unsigned n0;
    uint64_t m0, d;

    CHECK(sizeof k_main == 0x5Fu, "the program's 95 bytes (%u)", (unsigned)sizeof k_main);
    memset(g_prog, 0, sizeof g_prog);
    memcpy(g_prog + 0x8000, k_main, sizeof k_main);
    memcpy(g_prog + 0x8060, k_nmi, sizeof k_nmi);
    memcpy(g_prog + 0x8070, k_sub, sizeof k_sub);
    g_prog[0xFFEA] = 0x60;                          /* the native NMI vector: 8060h */
    g_prog[0xFFEB] = 0x80;
    g_prog[0xFFFC] = 0x00;                          /* the reset vector: 8000h */
    g_prog[0xFFFD] = 0x80;
    psnes_machine_reset(&g_m, g_prog, (uint32_t)sizeof g_prog);
    CHECK(g_m.cp.e == 1u && g_m.cp.pc == 0x8000u && g_m.cp.pbr == 0u && g_m.cp.s == 0x01FFu && g_m.frame == 0u,
          "the reset: emulation mode, PC %04X from the vector, S %04X", g_m.cp.pc, g_m.cp.s);
    CHECK(g_m.wram[0x0009] == 0x55u && g_m.wram[0x1FFFF] == 0x55u, "the work RAM at the reset: 55h");

    g_m.stop_pc = 0x00805Cu;
    ended = psnes_machine_frame(&g_m, NULL);
    CHECK(!ended && g_m.stopped_at == 1u && g_m.cp.pc == 0x805Cu, "the stop at 805Ch within the first frame");
    CHECK(memcmp(g_m.wram, want, sizeof want) == 0,
          "the stores: %02X %02X %02X %02X %02X %02X %02X %02X %02X (34 12 45 23 47 00 00 84 5A)", g_m.wram[0],
          g_m.wram[1], g_m.wram[2], g_m.wram[3], g_m.wram[4], g_m.wram[5], g_m.wram[6], g_m.wram[7], g_m.wram[8]);
    CHECK(g_m.wram[0x0009] == 0x55u, "the next byte untouched");
    CHECK(memcmp(g_m.wram + 0x0100, want, 4u) == 0 && g_m.wram[0x0104] == 0x55u, "MVN: 4 bytes to 0100h");
    CHECK(g_m.cp.e == 0u && g_m.cp.a == 0xFF80u && g_m.cp.x == 0x0004u && g_m.cp.y == 0x0104u &&
              g_m.cp.s == 0x1FFFu && g_m.cp.dbr == 0u,
          "the registers: A %04X X %04X Y %04X S %04X DBR %02X (FF80 0004 0104 1FFF 00)", g_m.cp.a, g_m.cp.x,
          g_m.cp.y, g_m.cp.s, g_m.cp.dbr);
    CHECK((g_m.cp.p & (PSNES_PF_M | PSNES_PF_X | PSNES_PF_D | PSNES_PF_I)) == (PSNES_PF_M | PSNES_PF_I),
          "the flags: P %02X (M and I set, X and D clear)", g_m.cp.p);
    CHECK(psnes_machine_frame(&g_m, NULL) == 0 && g_m.stopped_at == 1u, "at stop_pc: the call returns at once");

    g_m.stop_pc = 0u;
    ended = 0;
    for (i = 0; i < 3; i++) ended += psnes_machine_frame(&g_m, NULL);
    n0 = g_m.wram[0x0010];
    CHECK(ended == 3 && g_m.frame == 3u && n0 >= 2u && n0 <= 3u, "three frames: %d ended, frame %u, %u NMIs", ended,
          g_m.frame, n0);
    m0 = g_m.master;
    (void)psnes_machine_frame(&g_m, NULL);
    d = g_m.master - m0;
    CHECK(g_m.wram[0x0010] == n0 + 1u && g_m.frame == 4u, "one NMI a frame (%u, then %u)", n0, g_m.wram[0x0010]);
    CHECK(d + 64u > 262u * 1364u && d < 262u * 1364u + 64u, "a frame: 262 lines of 1,364 master cycles (%llu)",
          (unsigned long long)d);
}

/* ---- the picture unit ---------------------------------------------------------------------------------------- */

static void line(int n)
{
    memset(g_line, 0xAA, sizeof g_line);
    psnes_ppu_line(&g_p, n, g_line);
}

static void test_ppu(void)
{
    int i;
    CHECK(psnes_ppu_xrgb(0x7FFFu) == 0xFFFFFFu && psnes_ppu_xrgb(0x0001u) == 0x080000u &&
              psnes_ppu_xrgb(0x0400u) == 0x000008u && psnes_ppu_xrgb(0x0010u) == 0x840000u,
          "BGR555 to RGB: c * 8 + c / 4");
    psnes_ppu_reset(&g_p);
    line(1);
    CHECK(g_line[0] == 0u && g_line[255] == 0u, "the reset: forced blank, black");
    g_p.inidisp = 0x0F;
    g_p.cgram[0] = 0x001F;
    line(1);
    CHECK(g_line[0] == 0xFF0000u && g_line[255] == 0xFF0000u, "nothing on the main screen: the backdrop");
    g_p.inidisp = 0x05;
    g_p.cgram[0] = 0x7FFF;
    line(100);
    CHECK(g_line[100] == 0x525252u, "brightness 5: 31 * 5 / 15 = 10 (%06X)", g_line[100]);

    /* mode 1, BG1: the map at word 0, the characters (4 bits a pixel) at word 1000h */
    g_p.inidisp = 0x0F;
    g_p.cgram[0] = 0;
    g_p.bgmode = 1;
    g_p.tm = 0x01;
    g_p.bgnba[0] = 0x01;
    g_p.vram[0] = 0x0001 | 2u << 10;                /* tile 1, palette 2 */
    g_p.vram[1] = 0x0001 | 2u << 10 | 0x4000u;      /* the same, flipped horizontally */
    g_p.vram[2] = 0x0001 | 2u << 10 | 0x8000u;      /* flipped vertically */
    g_p.vram[0x1000 + 16 + 1] = 0x4080;             /* row 1: pixel 0 plane 0, pixel 1 plane 1 */
    g_p.vram[0x1000 + 16 + 8 + 1] = 0x0020;         /* row 1: pixel 2 plane 2 */
    g_p.vram[0x1000 + 16 + 6] = 0x0001;             /* row 6: pixel 7 plane 0 */
    g_p.cgram[33] = 0x001F;
    g_p.cgram[34] = 0x03E0;
    g_p.cgram[36] = 0x7C00;
    line(1);
    CHECK(g_line[0] == 0xFF0000u && g_line[1] == 0x00FF00u && g_line[2] == 0x0000FFu && g_line[3] == 0u &&
              g_line[7] == 0u,
          "tile 1's row 1 in palette 2: %06X %06X %06X %06X", g_line[0], g_line[1], g_line[2], g_line[3]);
    CHECK(g_line[15] == 0xFF0000u && g_line[14] == 0x00FF00u && g_line[13] == 0x0000FFu && g_line[8] == 0u,
          "flipped horizontally: %06X %06X %06X", g_line[15], g_line[14], g_line[13]);
    CHECK(g_line[23] == 0xFF0000u && g_line[16] == 0u, "flipped vertically: line 1 shows row 6");
    line(6);
    CHECK(g_line[7] == 0xFF0000u && g_line[16] == 0xFF0000u && g_line[17] == 0x00FF00u, "line 6: row 6, and row 1");
    g_p.hofs[0] = 1;
    line(1);
    CHECK(g_line[0] == 0x00FF00u && g_line[14] == 0xFF0000u && g_line[255] == 0xFF0000u,
          "scrolled by 1: the map wraps at 256 pixels");
    g_p.hofs[0] = 0;

    /* an object over BG1: the names at word 2000h, 8 x 8 */
    g_p.obsel = 0x01;
    for (i = 0; i < 128; i++) g_p.oam[i * 4 + 1] = 0xF0;    /* below the screen */
    g_p.oam[0] = 1;                                 /* x 1 */
    g_p.oam[1] = 0;                                 /* y 0: from line 1 */
    g_p.oam[2] = 2;                                 /* tile 2 */
    g_p.oam[3] = 0x32;                              /* palette 1, priority 3 */
    g_p.vram[0x2000 + 2 * 16] = 0x0080;             /* row 0, pixel 0: colour 1 */
    g_p.cgram[128 + 16 + 1] = 0x7FFF;
    g_p.tm = 0x11;
    line(1);
    CHECK(g_line[0] == 0xFF0000u && g_line[1] == 0xFFFFFFu && g_line[2] == 0x0000FFu, "the object in front of BG1");
    line(9);
    CHECK(g_line[1] == 0u, "line 9: below the object");

    /* window 1 masks BG1 at x 0 */
    g_p.w12sel = 0x02;
    g_p.wh[0] = 0;
    g_p.wh[1] = 0;
    g_p.tmw = 0x01;
    line(1);
    CHECK(g_line[0] == 0u && g_line[2] == 0x0000FFu, "window 1 on BG1: x 0 masked");
    g_p.tmw = 0;

    /* colour math with the fixed colour */
    g_p.coldata = 0x7C00;
    g_p.cgadsub = 0x41;                             /* add, half, BG1 */
    line(1);
    CHECK(g_line[0] == 0x7B007Bu && g_line[1] == 0xFFFFFFu && g_line[3] == 0u,
          "BG1 + fixed colour, halved: %06X (the object and the backdrop not)", g_line[0]);
    g_p.coldata = 0x000F;
    g_p.cgadsub = 0x81;                             /* subtract, BG1 */
    line(1);
    CHECK(g_line[0] == 0x840000u, "BG1 - fixed colour: 31 - 15 (%06X)", g_line[0]);
}

/* ---- the cartridge ------------------------------------------------------------------------------------------- */

static uint8_t *g_rom;
static size_t g_rom_size;

static int load(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    if (f == NULL) return -1;
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || n > (long)(PSNES_AUDIO_ROM_SIZE + 512u) ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    g_rom = (uint8_t *)malloc((size_t)n);
    if (g_rom == NULL || fread(g_rom, 1u, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(g_rom);
        g_rom = NULL;
        return -1;
    }
    fclose(f);
    g_rom_size = (size_t)n;
    return 0;
}

static int find_rom(const char *gamedata)
{
    char path[1200];
    snprintf(path, sizeof path, "%s\\..\\snesdata\\civilization.sfc", gamedata);
    if (load(path) == 0) return 0;
    snprintf(path, sizeof path, "%s\\..\\..\\..\\..\\_references\\snes\\Sid Meier's Civilization (USA).sfc", gamedata);
    return load(path);
}

static void test_cartridge(void)
{
    const uint8_t *rom = g_rom;
    uint32_t size = (uint32_t)g_rom_size;
    uint8_t *bad, *copy;
    unsigned f, shown = 0u;
    uint64_t now = 0u;
    int ticks = 0, r = 0;

    if (size == PSNES_AUDIO_ROM_SIZE + 512u) {
        rom += 512;
        size -= 512u;
    }
    /* the machine: the same image and the same calls give the same states (a call can end more than one frame: a
     * transfer of 64 KiB takes longer than a frame) */
    psnes_machine_reset(&g_m, rom, size);
    psnes_machine_reset(&g_m2, rom, size);
    for (f = 0u; f < 600u; f++) {
        (void)psnes_machine_frame(&g_m, NULL);
        (void)psnes_machine_frame(&g_m2, NULL);
        if ((g_m.ppu.inidisp & 0x80u) == 0u && (g_m.ppu.inidisp & 15u) != 0u) shown++;
    }
    CHECK(g_m.frame >= 600u && g_m.frame == g_m2.frame && g_m.master == g_m2.master,
          "two machines on the image: 600 calls, the same frames and cycles (%u, %llu; %u, %llu)", g_m.frame,
          (unsigned long long)g_m.master, g_m2.frame, (unsigned long long)g_m2.master);
    CHECK(memcmp(g_m.wram, g_m2.wram, sizeof g_m.wram) == 0, "the same work RAM");
    CHECK(memcmp(g_m.ppu.vram, g_m2.ppu.vram, sizeof g_m.ppu.vram) == 0 &&
              memcmp(g_m.ppu.cgram, g_m2.ppu.cgram, sizeof g_m.ppu.cgram) == 0 &&
              memcmp(g_m.ppu.oam, g_m2.ppu.oam, sizeof g_m.ppu.oam) == 0,
          "the same video, colour and object memories");
    CHECK(g_m.cp.pc == g_m2.cp.pc && g_m.cp.a == g_m2.cp.a && g_m.cp.s == g_m2.cp.s, "the same CPU registers");
    CHECK(shown > 0u, "the boot shows a picture within 600 frames (%u frames lit)", shown);

    /* the profile */
    bad = (uint8_t *)malloc(g_rom_size);
    memcpy(bad, g_rom, g_rom_size);
    bad[g_rom_size / 2u] ^= 1u;
    CHECK(psnes_gfx_open(bad, g_rom_size) != 0 && !psnes_gfx_ready() && psnes_gfx_prepared() == -1 &&
              !psnes_profile.available(NULL),
          "another image: no profile");
    free(bad);
    copy = (uint8_t *)malloc(PSNES_AUDIO_ROM_SIZE + 512u);
    memset(copy, 0, 512u);
    memcpy(copy + 512u, rom, size);
    CHECK(psnes_gfx_open(copy, PSNES_AUDIO_ROM_SIZE + 512u) == 0 && psnes_gfx_ready(), "with a copier header");
    free(copy);                                     /* the profile keeps its own copy */
    CHECK(psnes_gfx_open(rom, size) == 0 && psnes_gfx_ready() && psnes_profile.available(NULL), "the profile opens");
    CHECK(psnes_gfx_prepared() == -1, "the preparation not started before the profile's reset");
    psnes_profile.reset();
    CHECK(psnes_gfx_prepared() == 0 && psnes_view() == PSNES_VIEW_CORE && !psnes_startup_frame(),
          "the reset: the preparation runs, the core's frame shown");
    while (ticks < 400 && (r = psnes_gfx_prepared()) == 0) {
        now += 16667u;
        psnes_profile.advance(now);
        ticks++;
    }
    /* 1,517 frames to the Birth's start (record 11), 12 a tick */
    CHECK(r == 1 && ticks >= 120 && ticks <= 135, "prepared: the five screens and the Birth's start in %d ticks (%d)",
          ticks, r);
    CHECK(psnes_view() == PSNES_VIEW_CORE && psnes_profile.peek() == pwin_frame(),
          "no scene of the core's: the core's frame");
    psnes_profile.reset();
    CHECK(psnes_gfx_prepared() == 1, "a second reset keeps the preparation");
    psnes_gfx_close();
    CHECK(!psnes_gfx_ready() && psnes_gfx_prepared() == -1 && !psnes_profile.available(NULL), "closed");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_gfx <gamedata> <outdir>\n");
        return 2;
    }
    test_cpu();
    test_ppu();
    CHECK(psnes_gfx_open(NULL, 0u) != 0 && !psnes_gfx_ready(), "no image: no profile");
    if (find_rom(argv[1]) != 0) {
        printf("SKIP: the SNES cartridge (build\\snesdata or _references\\snes) is not there\n");
    } else {
        test_cartridge();
        free(g_rom);
    }
    psnes_gfx_close();
    pwin_reset();                                   /* the Windows profile's frame (the profile's peek) */
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_gfx");
}
