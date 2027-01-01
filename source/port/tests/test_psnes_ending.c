/*
 * test_psnes_ending.c - the SNES graphics' endings (OPT-GFX-SNES-06, first part; docs/snes-graphics-record.md 37):
 * the core's years of the turns, the conquests read from a replay log (the tribes' sets flipping, the other
 * conquerors, the limit, a cut record), the copy's work RAM as the setup writes it (the fields, the calls and the
 * CPU) for each kind, the limits, the calls run on a hand-made image (the scene's return, the epilogue's flag, the
 * stop at the end) and the bridge idle.
 * No byte of the cartridge is in the repository: the image is written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_ending.h"
#include "../present/psnes_machine.h"
#include "../present/psnes_play.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x40000u
#define CALL PSNES_ENDING_CALL
#define FILL 0xEEu                      /* the work RAM before the setup */

static PsnesMachine g_m;
static uint8_t *g_rom;

static PsnesEndingIn model(int kind)
{
    PsnesEndingIn e;
    memset(&e, 0, sizeof e);
    e.kind = kind;
    e.tribe = 3;
    strcpy(e.leader, "Onur Bismarck-Long");  /* 18 characters: 15 kept */
    e.year = -3540;
    e.launch_year = 1900;
    e.colonists = 28;
    e.advance = 41;
    e.conquests = 2;
    e.conquered[0] = 5;
    e.conquered[1] = 9;
    e.conquered_year[0] = -1580;
    e.conquered_year[1] = 2024;
    return e;
}

static void test_years(void)
{
    static const int want[][2] = {{0, -4000}, {1, -3980}, {200, 0}, {250, 1000}, {251, 1010}, {300, 1500},
                                  {301, 1505}, {350, 1750}, {351, 1752}, {400, 1850}, {401, 1851}, {460, 1910}};
    unsigned i;
    for (i = 0; i < sizeof want / sizeof want[0]; i++)
        CHECK(psnes_ending_year(want[i][0]) == want[i][1], "turn %d: %d (%d)", want[i][0], want[i][1],
              psnes_ending_year(want[i][0]));
}

static int rec(uint8_t *log, int at, int type, int turn, const uint8_t *data, int n)
{
    log[at++] = (uint8_t)(type << 4 | (turn >> 8 & 0xF));
    log[at++] = (uint8_t)turn;
    memcpy(log + at, data, (size_t)n);
    return at + n;
}

static void test_conquests(void)
{
    static const uint8_t four[4] = {1, 2, 3, 4}, one[1] = {9}, three[3] = {7, 7, 7};
    static const uint8_t d31[2] = {3, 1}, d52[2] = {5, 2}, d51[2] = {5, 1}, d02[2] = {0, 1}, d81[2] = {8, 1};
    uint8_t log[256];
    int tribe[PSNES_ENDING_CONQUESTS], year[PSNES_ENDING_CONQUESTS], n = 0, count, i;
    n = rec(log, n, 1, 5, four, 4);
    n = rec(log, n, 0xD, 300, d31, 2);  /* civilization 3 (its other set: tribe 11, the edition's 10) */
    n = rec(log, n, 0xB, 305, three, 3);
    n = rec(log, n, 0xD, 310, d31, 2);  /* civilization 3 again, now its first set: tribe 3 */
    n = rec(log, n, 0xD, 320, d52, 2);  /* civilization 5 by civilization 2: not the human's; its set flips */
    n = rec(log, n, 2, 330, one, 1);
    n = rec(log, n, 0, 340, one, 0);
    n = rec(log, n, 0xD, 400, d51, 2);  /* civilization 5 by the human: tribe 13, the edition's 12 */
    n = rec(log, n, 0xD, 401, d02, 2);  /* the barbarians and civilization 8: none */
    n = rec(log, n, 0xD, 402, d81, 2);
    count = psnes_ending_conquests(log, n, 1, 0x08u, tribe, year);
    CHECK(count == 3, "three conquests (%d)", count);
    CHECK(tribe[0] == 10 && year[0] == 1500, "the first: 10 in 1500 (%d, %d)", tribe[0], year[0]);
    CHECK(tribe[1] == 3 && year[1] == 1550, "the second: 3 in 1550 (%d, %d)", tribe[1], year[1]);
    CHECK(tribe[2] == 12 && year[2] == 1850, "the third: 12 in 1850 (%d, %d)", tribe[2], year[2]);
    /* a record cut short at the end: the log read to it */
    log[n] = 0xD1u;
    log[n + 1] = 0x00u;
    log[n + 2] = 3u;
    CHECK(psnes_ending_conquests(log, n + 3, 1, 0x08u, tribe, year) == 3, "a cut record: not read");
    CHECK(psnes_ending_conquests(log, 0, 1, 0u, tribe, year) == 0 && psnes_ending_conquests(log, 1, 1, 0u, tribe,
                                                                                               year) == 0,
          "an empty log: none");
    /* at most seven */
    for (n = 0, i = 0; i < 9; i++) n = rec(log, n, 0xD, 10 + i, d31, 2);
    count = psnes_ending_conquests(log, n, 1, 0u, tribe, year);
    CHECK(count == PSNES_ENDING_CONQUESTS, "nine conquests: seven kept (%d)", count);
    CHECK(tribe[0] == 3 && tribe[1] == 10 && tribe[6] == 3 && year[6] == psnes_ending_year(16),
          "the sets flipping in turn");
}

static void test_setup(void)
{
    static const uint8_t epilogue[14] = {0xE2, 0x20, 0xA9, 0x01, 0x8F, 0xE5, 0x06, 0x7E,
                                         0xC2, 0x20, 0x22, 0x6D, 0x0D, 0xC1};
    static const struct { int kind; uint32_t scene; } k_kinds[4] = {{PSNES_ENDING_ARRIVAL, 0xC3746Cu},
                                                                   {PSNES_ENDING_CONQUEST, 0xC37FABu},
                                                                   {PSNES_ENDING_DESTROYED, 0xC36E66u},
                                                                   {PSNES_ENDING_RULE, 0xC37B7Eu}};
    const uint8_t *w = g_m.wram;
    PsnesEndingIn e;
    unsigned i, k;
    for (k = 0; k < 4u; k++) {
        uint32_t done = psnes_ending_done(k_kinds[k].kind);
        unsigned end = done & 0xFFFFu;
        memset(g_m.wram, FILL, sizeof g_m.wram);
        e = model(k_kinds[k].kind);
        CHECK(psnes_ending_setup(&g_m, &e) == 1, "kind %d: set up", e.kind);
        CHECK(w[0x15CF] == 1u && w[0x75DB] == 3u, "kind %d: the player and the tribe", e.kind);
        CHECK(w[0x75D7] == 0x2Cu && w[0x75D8] == 0xF2u, "kind %d: the year -3540", e.kind);
        for (i = 0; i < 15u; i++)
            CHECK(w[0x7622 + i] == psnes_font_code((unsigned char)e.leader[i]), "kind %d: the name's %u", e.kind, i);
        CHECK(w[0x7622 + 15] == 0xFFu && w[0x7622 + 16] == FILL, "kind %d: the name's end after 15", e.kind);
        CHECK(w[0xF735] == 0x6Cu && w[0xF736] == 0x07u && w[0xF743] == 28u, "kind %d: launch, colonists", e.kind);
        CHECK(w[0x7608] == 5u && w[0x7609] == 9u && w[0x760A] == 0u && w[0x760F] == 0u,
              "kind %d: the conquered, then zeros", e.kind);
        CHECK(w[0x7610] == 0xD4u && w[0x7611] == 0xF9u && w[0x7612] == 0xE8u && w[0x7613] == 0x07u &&
                  w[0x7614] == 0u && w[0x761D] == 0u,
              "kind %d: their years", e.kind);
        CHECK(w[0x7620] == 42u, "kind %d: the advance 41 as the edition's 42", e.kind);
        CHECK(w[CALL] == 0x22u && w[CALL + 1u] == (uint8_t)k_kinds[k].scene &&
                  w[CALL + 2u] == (uint8_t)(k_kinds[k].scene >> 8) && w[CALL + 3u] == (uint8_t)(k_kinds[k].scene >> 16),
              "kind %d: the scene's call", e.kind);
        if (e.kind == PSNES_ENDING_CONQUEST)
            CHECK(memcmp(w + CALL + 4u, epilogue, sizeof epilogue) == 0 && end == CALL + 18u,
                  "the throne room: then the Goddess's epilogue");
        else
            CHECK(end == CALL + 4u, "kind %d: one call", e.kind);
        CHECK(done >> 16 == 0x7Eu && w[end] == 0x80u && w[end + 1u] == 0xFEu, "kind %d: a branch to itself", e.kind);
        CHECK(g_m.cp.pbr == 0x7Eu && g_m.cp.pc == CALL && g_m.cp.e == 0 && g_m.cp.p == 0x04u && g_m.cp.d == 0 &&
                  g_m.cp.dbr == 0 && g_m.stopped_at == 0u,
              "kind %d: the CPU at the call", e.kind);
        CHECK(psnes_ending_holds(e.kind) == (e.kind == PSNES_ENDING_ARRIVAL || e.kind == PSNES_ENDING_CONQUEST),
              "kind %d: held for the core's wait or not", e.kind);
    }
    /* no best advance, an out-of-range count of colonists, more conquests than cards */
    e = model(PSNES_ENDING_DESTROYED);
    e.advance = -1;
    e.colonists = 900;
    e.conquests = 9;
    for (i = 0; i < PSNES_ENDING_CONQUESTS; i++) e.conquered[i] = (int)i + 1;
    CHECK(psnes_ending_setup(&g_m, &e) == 1 && w[0x7620] == 0u && w[0xF743] == 255u && w[0x760E] == 7u &&
              w[0x760F] == 0u,
          "no advance: 0; the colonists 255 at most; seven cards");
    /* refused: no kind, a tribe outside 1..14; nothing written */
    memset(g_m.wram, FILL, sizeof g_m.wram);
    e = model(PSNES_ENDING_NONE);
    CHECK(psnes_ending_setup(&g_m, &e) == 0, "no kind: refused");
    e.kind = PSNES_ENDING_RULE;
    e.tribe = 0;
    CHECK(psnes_ending_setup(&g_m, &e) == 0, "the tribe 0: refused");
    e.tribe = 15;
    CHECK(psnes_ending_setup(&g_m, &e) == 0, "the tribe 15: refused");
    CHECK(w[CALL] == FILL && w[0x75DB] == FILL && w[0x7622] == FILL, "refused: nothing written");
}

/* the palace of honor: the tribes of the plurals, the call with the new row's slot, the table */
static void test_fame(void)
{
    const uint8_t *w = g_m.wram;
    PsnesEndingIn e;
    unsigned i;
    CHECK(psnes_ending_tribe_of("Romans") == 1 && psnes_ending_tribe_of("Indians") == 7 &&
              psnes_ending_tribe_of("Russians") == 8 && psnes_ending_tribe_of("Mongols") == 14,
          "the plurals: the edition's tribes");
    CHECK(psnes_ending_tribe_of("zULUS") == 9 && psnes_ending_tribe_of("English") == 13, "case ignored");
    CHECK(psnes_ending_tribe_of("Roman") == 0 && psnes_ending_tribe_of("Romanss") == 0 &&
              psnes_ending_tribe_of("") == 0 && psnes_ending_tribe_of("Barbarians") == 0,
          "other names: none");
    memset(&e, 0, sizeof e);
    e.kind = PSNES_ENDING_FAME;
    e.fame_rank = 1;
    e.fame[0].tribe = 1;
    strcpy(e.fame[0].leader, "Onur");
    e.fame[0].difficulty = 0;
    e.fame[0].year = 2000;
    e.fame[0].population = 12345;
    e.fame[0].score = 1000;
    e.fame[1].tribe = 3;
    strcpy(e.fame[1].leader, "ABCDEFGHIJKL");  /* 12 characters: 10 kept */
    e.fame[1].difficulty = 4;
    e.fame[1].year = -540;
    e.fame[1].population = -5;
    e.fame[1].score = 100;
    e.fame[2].tribe = 14;
    strcpy(e.fame[2].leader, "Temujin");
    e.fame[2].difficulty = 9;           /* out of range: Chieftain */
    e.fame[2].year = 0;                 /* the core's turn 200: 1 AD, not an empty row */
    memset(g_m.wram, FILL, sizeof g_m.wram);
    CHECK(psnes_ending_setup(&g_m, &e) == 1, "the palace: set up (no tribe of its own needed)");
    CHECK(w[CALL] == 0xA9u && w[CALL + 1u] == 1u && w[CALL + 2u] == 0u && w[CALL + 3u] == 0x22u &&
              w[CALL + 4u] == 0xE6u && w[CALL + 5u] == 0x69u && w[CALL + 6u] == 0xC3u && w[CALL + 7u] == 0x80u &&
              w[CALL + 8u] == 0xFEu,
          "LDA #1, JSL C3:69E6, a branch to itself");
    CHECK(psnes_ending_done(PSNES_ENDING_FAME) == (0x7E0000u | (CALL + 7u)) &&
              psnes_ending_fill_at(PSNES_ENDING_FAME) == 0xC36A1Cu && psnes_ending_holds(PSNES_ENDING_FAME),
          "the end, the fill at C3:6A1C, held for the core's wait");
    CHECK(psnes_ending_fill_at(PSNES_ENDING_RULE) == 0u && psnes_ending_fill_at(PSNES_ENDING_CONQUEST) == 0u,
          "the endings: no fill");
    CHECK(w[0x75DB] == FILL && w[0x7622] == FILL && w[0x7563] == FILL, "the setup: no ending fields, no table yet");
    e.fame_rank = -1;
    CHECK(psnes_ending_setup(&g_m, &e) == 1 && w[CALL + 1u] == 0xFFu, "no new entry: FFh");
    e.fame_rank = 6;
    CHECK(psnes_ending_setup(&g_m, &e) == 1 && w[CALL + 1u] == 0xFFu, "slot 6: FFh");
    e.fame_rank = 5;
    CHECK(psnes_ending_setup(&g_m, &e) == 1 && w[CALL + 1u] == 5u, "slot 5: the row below the five");
    psnes_ending_fill(&g_m, &e);
    CHECK(w[0x7563] == 0u && w[0x7564] == 4u && w[0x7565] == 0u && w[0x7566] == 0u, "the difficulties");
    CHECK(w[0x75AB] == 1u && w[0x75AC] == 3u && w[0x75AD] == 14u && w[0x75AE] == 0u && w[0x75B0] == 0u,
          "the tribes, 0 for no entry");
    for (i = 0; i < 4u; i++) CHECK(w[0x7569 + i] == psnes_font_code((unsigned char)"Onur"[i]), "the name's %u", i);
    CHECK(w[0x7569 + 4] == 0xFFu && w[0x7569 + 10] == 0xFFu, "the name's end, FFh to the field's end");
    CHECK(w[0x7574 + 9] == psnes_font_code('J') && w[0x7574 + 10] == 0xFFu, "a long name: 10 kept");
    CHECK(w[0x758A] == 0xFFu && w[0x7594] == 0xFFu, "no entry: an empty name");
    CHECK(w[0x75B1] == 0xD0u && w[0x75B2] == 0x07u && w[0x75B3] == 0xE4u && w[0x75B4] == 0xFDu &&
              w[0x75B5] == 1u && w[0x75B6] == 0u && w[0x75B7] == 0u && w[0x75BB] == 0u && w[0x75BC] == 0u,
          "the years: 2000, -540, 1 for 0, empty rows 0");
    CHECK(w[0x75BD] == 0x39u && w[0x75BE] == 0x30u && w[0x75BF] == 0u && w[0x75C0] == 0u,
          "the populations (a negative one 0)");
    CHECK(w[0x75C9] == 0xE8u && w[0x75CA] == 0x03u && w[0x75CB] == 100u && w[0x75D3] == 0u && w[0x75D4] == 0u,
          "the scores");
}

/* the ranking (record 41): the core's rate and rank, the call through C3:4A16 into C3:65AF, the rank's fill */
static void test_rank(void)
{
    const uint8_t *w = g_m.wram;
    PsnesEndingIn e;
    int rate;
    unsigned back;
    CHECK(psnes_ending_rank(0, 4, &rate) == -1 && rate == 0, "a score of 0: no rank (the core's own page)");
    CHECK(psnes_ending_rank(250, 4, &rate) == 7 && rate == 25, "250 at Emperor: rate 25 %%, rank 7 (8 x 8 / 3 < 25)");
    CHECK(psnes_ending_rank(10, 0, &rate) == -1 && rate == 0, "10 at Chieftain: rate 0, no rank");
    CHECK(psnes_ending_rank(50, 0, &rate) == 0 && rate == 1, "rate 1: rank 0 (1 x 1 / 3 = 0 < 1)");
    CHECK(psnes_ending_rank(2000, 4, &rate) == 19 && rate == 200, "rate 200: the last rank, 19");
    CHECK(psnes_ending_rank(7000, 4, &rate) == -1 && rate == -610,
          "the core's 16-bit product wraps (35000: -30536): no rank");
    memset(&e, 0, sizeof e);
    e.kind = PSNES_ENDING_RANK;
    e.rate = 25;
    e.rank = 7;
    memset(g_m.wram, FILL, sizeof g_m.wram);
    CHECK(psnes_ending_setup(&g_m, &e) == 1, "the ranking: set up (no tribe needed)");
    back = CALL + 20u - 1u;
    CHECK(w[0x010D] == 25u && w[0x010E] == 0u && w[0x151D] == 25u && w[0x151E] == 0u, "the rate at 7E:010D, 151D");
    CHECK(w[CALL] == 0xE2u && w[CALL + 3u] == 0x10u && w[CALL + 4u] == 0xA2u && w[CALL + 5u] == 0x0Au &&
              w[CALL + 8u] == 0x04u && w[CALL + 9u] == 0x4Bu,
          "SEP #20, REP #10, LDX #000A, STX 04, PHK");
    CHECK(w[CALL + 10u] == 0xF4u && w[CALL + 11u] == (uint8_t)back && w[CALL + 12u] == (uint8_t)(back >> 8) &&
              w[CALL + 13u] == 0xF4u && w[CALL + 14u] == 0x2Bu && w[CALL + 15u] == 0x66u && w[CALL + 16u] == 0x5Cu &&
              w[CALL + 17u] == 0x16u && w[CALL + 18u] == 0x4Au && w[CALL + 19u] == 0xC3u,
          "PEA back - 1, PEA 662B, JML C3:4A16 (its RTS to C3:662C's RTL, back here)");
    CHECK(w[CALL + 20u] == 0xE2u && w[CALL + 24u] == 0xA9u && w[CALL + 25u] == 0x01u && w[CALL + 27u] == 0x10u &&
              w[CALL + 34u] == 0xA2u && w[CALL + 35u] == 0x20u && w[CALL + 36u] == 0x24u &&
              w[CALL + 40u] == 0xA9u && w[CALL + 41u] == 0x7Eu,
          "DMA channel 1: 7E:2420 to the picture unit");
    CHECK(w[CALL + 51u] == 0x5Cu && w[CALL + 52u] == 0xAFu && w[CALL + 53u] == 0x65u && w[CALL + 54u] == 0xC3u,
          "JML C3:65AF");
    CHECK(g_m.cp.pbr == 0x7Eu && g_m.cp.pc == CALL, "the CPU at the call");
    CHECK(psnes_ending_done(PSNES_ENDING_RANK) == 0xC36609u && psnes_ending_fill_at(PSNES_ENDING_RANK) == 0xC365EDu &&
              psnes_ending_holds(PSNES_ENDING_RANK),
          "over at C3:6609, filled at C3:65ED, held for the core's wait");
    psnes_ending_fill(&g_m, &e);
    CHECK(w[0x0103] == 8u && w[0x0104] == 0u, "the fill: the core's rank + 1 at 7E:0103");
}

/* the calls on a hand-made image: each scene an RTL, the epilogue an RTL */
static void test_run(void)
{
    PsnesEndingIn e = model(PSNES_ENDING_ARRIVAL);
    int ended;
    memset(g_rom, 0, ROM_SIZE);
    g_rom[0xFFFC] = 0x00;               /* the reset at 00:8000: a branch to itself */
    g_rom[0xFFFD] = 0x80;
    g_rom[0x8000] = 0x80;
    g_rom[0x8001] = 0xFE;
    g_rom[0x3746C] = 0x6B;
    g_rom[0x37FAB] = 0x6B;
    g_rom[0x10D6D] = 0x6B;
    g_rom[0x369E6] = 0x5C;              /* the palace: JML C3:6A1C, RTL there */
    g_rom[0x369E7] = 0x1C;
    g_rom[0x369E8] = 0x6A;
    g_rom[0x369E9] = 0xC3;
    g_rom[0x36A1C] = 0x6B;
    psnes_machine_reset(&g_m, g_rom, ROM_SIZE);
    CHECK(psnes_ending_setup(&g_m, &e) == 1, "the colony on the image");
    g_m.stop_pc = psnes_ending_done(e.kind);
    ended = psnes_machine_frame(&g_m, NULL);
    CHECK(ended == 0 && g_m.stopped_at == 1u && g_m.cp.pbr == 0x7Eu && g_m.cp.pc == CALL + 4u,
          "the scene returned: stopped at the end (%d, %u, %02X:%04X)", ended, g_m.stopped_at, g_m.cp.pbr, g_m.cp.pc);
    e.kind = PSNES_ENDING_CONQUEST;
    g_m.wram[0x06E5] = 0;
    CHECK(psnes_ending_setup(&g_m, &e) == 1, "the throne room on the image");
    g_m.stop_pc = psnes_ending_done(e.kind);
    ended = psnes_machine_frame(&g_m, NULL);
    CHECK(ended == 0 && g_m.stopped_at == 1u && g_m.cp.pc == CALL + 18u && g_m.wram[0x06E5] == 1u,
          "the epilogue's flag set, both returned (%02X:%04X, %u)", g_m.cp.pbr, g_m.cp.pc, g_m.wram[0x06E5]);
    g_m.stop_pc = 0;
    ended = psnes_machine_frame(&g_m, NULL);
    CHECK(ended == 1 && g_m.cp.pc == CALL + 18u, "run on: the frame ends at the end");
    /* the palace: stopped at the fill, then on to the end */
    e.kind = PSNES_ENDING_FAME;
    e.fame_rank = 2;
    CHECK(psnes_ending_setup(&g_m, &e) == 1, "the palace on the image");
    g_m.stop_pc = psnes_ending_fill_at(e.kind);
    ended = psnes_machine_frame(&g_m, NULL);
    CHECK(ended == 0 && g_m.stopped_at == 1u && g_m.cp.pbr == 0xC3u && g_m.cp.pc == 0x6A1Cu,
          "stopped at the fill (%02X:%04X)", g_m.cp.pbr, g_m.cp.pc);
    psnes_ending_fill(&g_m, &e);
    g_m.stop_pc = psnes_ending_done(e.kind);
    ended = psnes_machine_frame(&g_m, NULL);
    CHECK(ended == 0 && g_m.stopped_at == 1u && g_m.cp.pbr == 0x7Eu && g_m.cp.pc == CALL + 7u,
          "then at the end (%02X:%04X)", g_m.cp.pbr, g_m.cp.pc);
}

static void test_bridge(void)
{
    HostEvent out[2];
    uint32_t gen;
    psnes_ending_reset();
    gen = psnes_ending_generation();
    psnes_ending_reset();
    CHECK(psnes_ending_generation() == gen + 1u, "a reset: a new generation");
    CHECK(psnes_ending_ready() == 0, "idle");
    CHECK(psnes_ending_model() != NULL && psnes_ending_model()->kind == PSNES_ENDING_NONE, "idle: no ending");
    psnes_ending_over();
    CHECK(psnes_ending_release(1, out, 2) == 0, "idle: no wait answered");
    CHECK(psnes_ending_release(1, out, 0) == 0, "no room: nothing");
}

/* the Birth's names after the setup (record 43): the tribe and the leader in the font's codes, cut at 15 */
static void test_birth_names(void)
{
    uint8_t *w = g_m.wram;
    unsigned i;
    memset(g_m.wram, FILL, sizeof g_m.wram);
    CHECK(psnes_ending_names(&g_m, 9, "Ieyasu") && w[0x75DB] == 9u && w[0x7622 + 6] == 0xFFu,
          "the Birth's names: tribe 9, Ieyasu");
    for (i = 0; i < 6; i++) CHECK(w[0x7622 + i] == psnes_font_code((unsigned char)"Ieyasu"[i]), "Ieyasu's %u", i);
    CHECK(psnes_ending_names(&g_m, 1, "Abcdefghijklmnopqrst") && w[0x7622 + 15] == 0xFFu &&
              w[0x7622 + 14] == psnes_font_code('o'),
          "the Birth's leader cut at 15");
    memset(g_m.wram, FILL, sizeof g_m.wram);
    CHECK(!psnes_ending_names(&g_m, 0, "X") && !psnes_ending_names(&g_m, 15, "X") && w[0x75DB] == FILL &&
              w[0x7622] == FILL,
          "the Birth's names: no tribe, nothing written");
    CHECK(!psnes_ending_birth(&g_m) && w[0x75DB] == FILL, "the Birth's names without the core: nothing written");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_ending <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    test_years();
    test_conquests();
    test_setup();
    test_fame();
    test_rank();
    test_run();
    test_bridge();
    test_birth_names();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_ending");
}
