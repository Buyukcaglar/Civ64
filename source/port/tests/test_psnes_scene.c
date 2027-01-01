/*
 * test_psnes_scene.c - the SNES graphics' city scenes (OPT-GFX-SNES-04, sixth part; docs/snes-graphics-record.md
 * 25): the cartridge's modes of each scene, the item code of the core's modes, the copy's work RAM as the setup
 * writes it (the city's record, the owner's block, the wonders, the year, the citizens, the calls and the CPU), the
 * limits, the calls run on a hand-made image (C1:3942 a routine keeping its mode; the stop at its exit and the run
 * on from it) and the bridge idle.
 * No byte of the cartridge is in the repository: the image is written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_machine.h"
#include "../present/psnes_play.h"
#include "../present/psnes_scene.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x20000u
#define RECORDS 0x7839u                 /* the cities' records, 41 bytes each */
#define RECORD 41u
#define CIVS 0x7654u                    /* the civilizations' blocks, 67 bytes each */
#define CIV 67u
#define WONDERS 0x75E3u
#define YEAR 0x75D7u
#define CITIZENS 0x1990u
#define CALL PSNES_SCENE_CALL
#define FILL 0xEEu                      /* the work RAM before the setup */
#define CITY 7

static PsnesMachine g_m;
static uint8_t *g_rom;

static PsnesSceneIn model(int kind)
{
    PsnesSceneIn s;
    unsigned i;
    memset(&s, 0, sizeof s);
    s.kind = kind;
    s.city.index = CITY;
    s.city.size = 12;
    s.city.style = 0x5A;
    s.city.buildings = 0xFFBCDEu;
    s.city.wonders = 1u | 1u << 20;
    s.city.advances = 42;
    s.city.specialists = 3;
    s.city.specialist_types = 0x1B6Cu;
    s.city.happy = 4;
    s.city.content = 3;
    s.city.unhappy = 2;
    s.city.year = -3540;
    strcpy(s.city.name, "Rome");
    s.built = 16;
    for (i = 0; i < 10u; i++) s.known[i] = (uint8_t)(0x11u * (i + 1u));
    return s;
}

static void test_modes(void)
{
    static const int want[6][3] = {{PSNES_SCENE_NONE, -1, -1},       {PSNES_SCENE_FOUNDED, 4, 5},
                                   {PSNES_SCENE_BUILT, 0, -1},       {PSNES_SCENE_CELEBRATION, 1, -1},
                                   {PSNES_SCENE_DISORDER, 2, -1},    {PSNES_SCENE_CAPTURED, 3, -1}};
    int i, first, second;
    for (i = 0; i < 6; i++) {
        psnes_scene_modes(want[i][0], &first, &second);
        CHECK(first == want[i][1] && second == want[i][2], "kind %d: modes %d, %d", want[i][0], first, second);
    }
    psnes_scene_modes(99, &first, &second);
    CHECK(first == -1 && second == -1, "an unknown kind: no modes");
    /* the core's item codes: the improvements 2..21 as they are, the wonders 25..45 as 40h + 1..21 */
    CHECK(psnes_scene_item(2) == 2 && psnes_scene_item(16) == 16 && psnes_scene_item(21) == 21, "improvements");
    CHECK(psnes_scene_item(25) == 0x41 && psnes_scene_item(45) == 0x55, "wonders");
    CHECK(psnes_scene_item(1) == 0 && psnes_scene_item(22) == 0 && psnes_scene_item(24) == 0 &&
              psnes_scene_item(46) == 0,
          "the Palace, the spaceship's parts and beyond: none");
    CHECK(psnes_scene_item(-1) == 0 && psnes_scene_item(-2) == 0 && psnes_scene_item(-3) == 0, "the views: none");
}

static void test_setup(void)
{
    static const uint8_t k_call[12] = {0xA9, CITY, 0, 0xA2, 0, 0, 0x22, 0x42, 0x39, 0xC1, 0x80, 0x08};
    PsnesSceneIn s = model(PSNES_SCENE_BUILT);
    const uint8_t *w = g_m.wram, *rec = w + RECORDS + RECORD * (CITY - 1u);
    unsigned i;
    int ok;
    memset(&g_m, 0, sizeof g_m);
    memset(g_m.wram, FILL, sizeof g_m.wram);
    g_m.stopped_at = 1;
    g_m.cp.waiting = 1;
    CHECK(psnes_scene_setup(&g_m, &s) == 1, "the built scene's setup");
    /* the record: civilization 1's, the name in the font's codes ending in FFh, the fields, the rest zero */
    CHECK(rec[0] == 1u && rec[1] == 0u, "the record's owner: civilization 1");
    CHECK(rec[2] == psnes_font_code('R') && rec[3] == psnes_font_code('o') && rec[4] == psnes_font_code('m') &&
              rec[5] == psnes_font_code('e') && rec[6] == 0xFFu,
          "the name: %02X %02X %02X %02X %02X", rec[2], rec[3], rec[4], rec[5], rec[6]);
    for (ok = 1, i = 7; i <= 0x10u; i++) ok &= rec[i] == 0u;
    CHECK(ok, "the name's rest cleared");
    CHECK(rec[0x11] == 12u, "the size");
    CHECK(rec[0x15] == 3u && rec[0x16] == 0x6Cu && rec[0x17] == 0x1Bu, "the specialists and their kinds");
    CHECK(rec[0x18] == 0xDEu && rec[0x19] == 0xBCu && rec[0x1A] == 0x1Fu, "the improvements (21 bits)");
    CHECK(rec[0x20] == 0x5Au, "the layout byte");
    CHECK(rec[0x22] == 16u, "the item made: %02X", rec[0x22]);
    CHECK(rec[0x12] == 0u && rec[0x1F] == 0u && rec[0x21] == 0u && rec[RECORD - 1u] == 0u, "the other fields zero");
    CHECK(rec[-1] == FILL && rec[RECORD] == FILL, "the records around untouched");
    /* the owner's block: the count, the ten bytes of advances, the rest zero */
    CHECK(w[CIVS] == 42u, "the count of advances");
    for (ok = 1, i = 0; i < 10u; i++) ok &= w[CIVS + 1u + i] == (uint8_t)(0x11u * (i + 1u));
    CHECK(ok, "the advances' bits");
    CHECK(w[CIVS + 11u] == 0u && w[CIVS + CIV - 1u] == 0u && w[CIVS + CIV] == FILL, "the block's rest; the next's");
    CHECK(w[WONDERS] == CITY && w[WONDERS + 1u] == 0u && w[WONDERS + 20u] == CITY && w[WONDERS + 21u] == FILL,
          "the wonders: the city's number for its own, else 0");
    CHECK((w[YEAR] | w[YEAR + 1u] << 8) == 0xF22Cu, "the year (3540 BC)");
    CHECK(w[CITIZENS] == 4u && w[CITIZENS + 1u] == 3u && w[CITIZENS + 2u] == 2u, "the citizens");
    /* the call, a branch over the second's place, the branch to itself */
    CHECK(memcmp(w + CALL, k_call, sizeof k_call) == 0, "the call: LDA #7, LDX #0, JSL C1:3942, BRA +8");
    CHECK(w[0x1E14] == 0x80u && w[0x1E15] == 0xFEu, "the end: BRA to itself");
    CHECK(g_m.cp.pbr == 0x7Eu && g_m.cp.pc == CALL && g_m.cp.e == 0u && g_m.cp.p == 0x04u, "the CPU at the call");
    CHECK(g_m.cp.d == 0u && g_m.cp.dbr == 0u && g_m.cp.waiting == 0u && g_m.cp.stopped == 0u && g_m.stopped_at == 0u,
          "the CPU's banks and states");

    /* the founding: two calls (modes 4 and 5), no item */
    memset(g_m.wram, FILL, sizeof g_m.wram);
    s.kind = PSNES_SCENE_FOUNDED;
    CHECK(psnes_scene_setup(&g_m, &s) == 1, "the founding's setup");
    CHECK(w[CALL + 4u] == 4u && w[CALL + 10u] == 0xA9u && w[CALL + 11u] == CITY && w[CALL + 14u] == 5u &&
              w[CALL + 16u] == 0x22u && w[CALL + 19u] == 0xC1u,
          "the founding's calls: modes 4 then 5");
    CHECK(w[0x1E14] == 0x80u && w[0x1E15] == 0xFEu, "the founding's end");
    CHECK(rec[0x22] == 0u, "the founding: no item");
    s.kind = PSNES_SCENE_CELEBRATION;
    CHECK(psnes_scene_setup(&g_m, &s) == 1 && w[CALL + 4u] == 1u && w[CALL + 10u] == 0x80u && rec[0x22] == 0u,
          "the celebration: mode 1, one call, no item");

    /* the limits: the fields clamped to a byte, a long name cut at 14 characters */
    s = model(PSNES_SCENE_DISORDER);
    s.city.size = 300;
    s.city.specialists = -1;
    s.city.happy = 999;
    s.city.unhappy = -2;
    s.city.advances = -5;
    strcpy(s.city.name, "Abcdefghijklmno");    /* 15 characters: the buffer's most */
    CHECK(psnes_scene_setup(&g_m, &s) == 1, "the disorder's setup");
    CHECK(rec[0x11] == 255u && rec[0x15] == 0u && w[CIVS] == 0u, "the size, specialists, count clamped");
    CHECK(w[CITIZENS] == 255u && w[CITIZENS + 2u] == 0u, "the citizens clamped");
    CHECK(rec[2] == psnes_font_code('A') && rec[15] == psnes_font_code('n') && rec[16] == 0xFFu,
          "the name: its first 14 characters, then FFh (+10h; the size follows)");
    CHECK(w[CALL + 4u] == 2u, "the disorder: mode 2");
    s.city.index = 128;
    CHECK(psnes_scene_setup(&g_m, &s) == 1 && w[RECORDS + RECORD * 127u] == 1u, "the city 128: the last record");

    /* refused: no kind, a city outside 1..128; nothing written */
    memset(g_m.wram, FILL, sizeof g_m.wram);
    s = model(PSNES_SCENE_NONE);
    CHECK(psnes_scene_setup(&g_m, &s) == 0, "no kind: refused");
    s.kind = PSNES_SCENE_CAPTURED;
    s.city.index = 0;
    CHECK(psnes_scene_setup(&g_m, &s) == 0, "the city 0: refused");
    s.city.index = 129;
    CHECK(psnes_scene_setup(&g_m, &s) == 0, "the city 129: refused");
    CHECK(w[CALL] == FILL && w[RECORDS] == FILL && w[CIVS] == FILL, "refused: nothing written");
}

/* the calls on a hand-made image: C1:3942 STX $1A23, RTL (the mode kept where the cartridge keeps it) */
static void test_run(void)
{
    PsnesSceneIn s = model(PSNES_SCENE_FOUNDED);
    int ended;
    memset(g_rom, 0, ROM_SIZE);
    g_rom[0xFFFC] = 0x00;               /* the reset at 00:8000: a branch to itself */
    g_rom[0xFFFD] = 0x80;
    g_rom[0x8000] = 0x80;
    g_rom[0x8001] = 0xFE;
    g_rom[0x13942] = 0x8E;
    g_rom[0x13943] = 0x23;
    g_rom[0x13944] = 0x1A;
    g_rom[0x13945] = 0x6B;
    psnes_machine_reset(&g_m, g_rom, ROM_SIZE);
    g_m.wram[PSNES_SCENE_MODE] = 0xEEu;
    CHECK(psnes_scene_setup(&g_m, &s) == 1, "the founding on the image");
    (void)psnes_machine_frame(&g_m, NULL);
    CHECK(g_m.cp.pbr == 0x7Eu && g_m.cp.pc == 0x1E14u, "both calls returned: at the end (%02X:%04X)", g_m.cp.pbr,
          g_m.cp.pc);
    CHECK(psnes_scene_mode(&g_m) == 5, "the mode kept: the second's 5 (%d)", psnes_scene_mode(&g_m));
    s.kind = PSNES_SCENE_BUILT;
    CHECK(psnes_scene_setup(&g_m, &s) == 1, "the built scene on the image");
    (void)psnes_machine_frame(&g_m, NULL);
    CHECK(g_m.cp.pc == 0x1E14u && psnes_scene_mode(&g_m) == 0, "the built scene's mode 0, at the end");

    /* the exit: C1:3942 JML C1:39BD, RTL there; the frame stops before it, then runs on with no stop */
    g_rom[0x13942] = 0x5C;
    g_rom[0x13943] = 0xBD;
    g_rom[0x13944] = 0x39;
    g_rom[0x13945] = 0xC1;
    g_rom[0x139BD] = 0x6B;
    CHECK(psnes_scene_setup(&g_m, &s) == 1, "the setup again");
    g_m.stop_pc = PSNES_SCENE_EXIT;
    ended = psnes_machine_frame(&g_m, NULL);
    CHECK(ended == 0 && g_m.stopped_at == 1u && g_m.cp.pbr == 0xC1u && g_m.cp.pc == 0x39BDu,
          "stopped at the exit (%d, %u, %02X:%04X)", ended, g_m.stopped_at, g_m.cp.pbr, g_m.cp.pc);
    g_m.stop_pc = 0;
    ended = psnes_machine_frame(&g_m, NULL);
    CHECK(ended == 1 && g_m.cp.pbr == 0x7Eu && g_m.cp.pc == 0x1E14u, "run on: the frame ends at the end");
}

static void test_bridge(void)
{
    HostEvent e, out[2];
    uint32_t gen;
    psnes_scene_reset();
    gen = psnes_scene_generation();
    psnes_scene_reset();
    CHECK(psnes_scene_generation() == gen + 1u, "a reset: a new generation");
    CHECK(psnes_scene_ready() == 0 && psnes_scene_second() == 0, "idle");
    CHECK(psnes_scene_model() != NULL && psnes_scene_model()->kind == PSNES_SCENE_NONE, "idle: no scene");
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_LBUTTONDOWN;
    CHECK(psnes_scene_filter(&e, out, 2) == 0, "idle: a click not taken");
    e.type = HOST_EV_KEYDOWN;
    CHECK(psnes_scene_filter(&e, out, 2) == 0, "idle: a key not taken");
    e.type = HOST_EV_RBUTTONDOWN;
    CHECK(psnes_scene_filter(&e, out, 0) == 0, "no room: nothing");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_scene <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    test_modes();
    test_setup();
    test_run();
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_scene");
}
