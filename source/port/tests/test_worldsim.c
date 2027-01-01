/*
 * test_worldsim.c - phase 3a gate item "both worldsim vectors are reproduced" (prompt section 9):
 * the translated GenerateWorldMap (1028:0000, core/seg005_1020.c) runs headless from a fresh
 * DGROUP image with the vectors' state injected, and the final RNG state is compared.
 *
 * Vectors (claude/tools/worldsim.py): the seed g_randSeed (1420:4EE0) and g_worldParams
 * (12D8:38F4: landMass, temperature, climate, age) as at 1028:0100; the expected state after the
 * 80 polar RandomBelow(80) draws, which are the last draws of the random path:
 *   0x89ABCDEF, (0,2,0,2) -> 3428805747 (5996 draws)  the main project's observed original state;
 *   0xFFFFFFFF, (2,0,2,0) -> 3527905266 (5555 draws)  the main project's observed original state;
 *   0x0000EA0D, (1,1,1,1) -> 3320891781 (5544 draws)  worldsim.py's model only.
 * worldsim.py models only the random path (the draws and the decisions they feed); the zone
 * links, city-site values and other non-random results are not checked against a reference here.
 * The code before 1028:0100 (g_playOnEarth, SetGameCursor, PlaySoundEffect, the two counters,
 * the EARTH test, UpdateActiveAnimation) neither reads nor writes the seed or the parameters, so
 * the state is injected before the call.  The map buffer g_lpScreenBuffer is allocated with the
 * translated NewPtr(64000), as InitGraphicsAndNameTables does (11E8:0409).
 * The SHA-256 of the 64,000-byte map page and of DGROUP after the call are printed, and a repeat
 * run of the first vector must give the same hashes (port determinism only: hashes produced by
 * the port are not original fixtures).
 * Labels: model (worldsim.py, an independent model from the listing) plus the main project's
 * observed original final states as recorded in worldsim.py; this test does not run the
 * original.
 *
 * Rule 6.6 class (a) site (checked builds, through the step hook): BuildSeaZoneLinks reads its
 * never-initialised dstBodyId (bp-0x1A) at 1028:1896..1899 (findings 8.2 1028:17B9, G62).  On
 * world generation LabelBodiesAndFinalizeMap calls BuildLandZoneLinks(1) and then
 * BuildSeaZoneLinks(1) with the same BP, so the word is BuildLandZoneLinks' last dstTileY
 * (bp-0x1A, store 1028:1492; DESIGN.md 3.4 "UNINIT last writers").  Checked per vector: both
 * frames have the same BP, the slot on entry to BuildSeaZoneLinks holds the word that
 * BuildLandZoneLinks left there, and the first read at 1028:1896 sees that word (the port reads
 * the emulated stack, not a constant).
 *
 * Usage: test_worldsim <gamedata> <outdir>
 */
#include <direct.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_core.h"
#include "../core/gen/civ_dispatch.h"
#include "../core/gen/civ_layout.h"
#include "../platform/w16/clock.h"
#include "../platform/w16/dos.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/sha256.h"
#include "../platform/w16/user.h"
#include "../platform/w16/vm.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u

static int g_checks;
static int g_fail;
static char g_dir[1024];
static uint8_t *g_image;
static uint32_t g_image_size;
static char g_map_sha[65];
static char g_dgroup_sha[65];

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL line %d: ", __LINE__);                                               \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

static NeFile g_ne;

/* the class (a) site watch (checked builds) */
static struct {
    int land_seen, sea_seen, read_seen;
    uint16_t land_bp, sea_bp;
    uint16_t land_last, sea_entry, read_val;
} g_u;

static uint16_t slot_1a(void)
{
    return mem_rd16(VM_PTR(VM_SEL_DGROUP, (uint16_t)(cpu.bp - 0x1Au)));
}

static void watch_step(uint32_t site)
{
    if (site >= 0x102812C6u && site < 0x1028162Cu) {          /* BuildLandZoneLinks */
        g_u.land_seen = 1;
        g_u.land_bp = cpu.bp;
        g_u.land_last = slot_1a();
        g_u.sea_seen = 0;                                      /* a later call pair restarts */
        g_u.read_seen = 0;
    } else if (site >= 0x1028162Cu && site < 0x10281AFDu) {   /* BuildSeaZoneLinks */
        if (!g_u.sea_seen) {
            g_u.sea_seen = 1;
            g_u.sea_bp = cpu.bp;
            g_u.sea_entry = slot_1a();
        }
        if (site == 0x10281896u && !g_u.read_seen) {
            g_u.read_seen = 1;
            g_u.read_val = slot_1a();
        }
    }
}

static int fresh(void)
{
    vm_init();
    if (ne_parse(&g_ne, g_image, g_image_size) != 0 || ne_load(&g_ne) != 0) {
        printf("FAIL: NE load\n");
        return -1;
    }
    hh_set_datadir(g_dir);
    dos_init();
    w16_clock_reset(20000u);
    w16_queue_reset();
    w16_user_cursor_reset();
    disp_clear_test();
    cpu.sp = VM_STACK_TOP;
    cpu.bp = 0;
    cpu.si = 0;
    cpu.di = 0;
    cpu.ds = VM_SEL_DGROUP;
    return 0;
}

/* number of LCG steps (seed = seed*22695477 + 1) from a to b, or -1 beyond `limit` */
static long lcg_steps(uint32_t a, uint32_t b, long limit)
{
    long n;
    for (n = 0; n <= limit; n++) {
        if (a == b) {
            return n;
        }
        a = a * 22695477u + 1u;
    }
    return -1;
}

static void hash_area(vptr_t p, uint32_t n, char out[65])
{
    uint8_t *b = (uint8_t *)malloc(n);
    if (b == NULL) {
        out[0] = 0;
        return;
    }
    mem_read_bytes(p, b, n);
    sha256_hex(b, n, out);
    free(b);
}

static void vector(uint32_t seed, int16_t land, int16_t temp, int16_t clim, int16_t age,
                   uint32_t expect, long expect_draws)
{
    jmp_buf jb;
    uint32_t buffer;
    uint32_t got;
    uint16_t sp0;
    long draws;
    g_map_sha[0] = 0;
    g_dgroup_sha[0] = 0;
    if (fresh() != 0) {
        g_fail++;
        return;
    }
    hh_fault_jmp = &jb;
    if (setjmp(jb) != 0) {
        hh_fault_jmp = NULL;
        CHECK(0, "vector %08X: fault kind %d at %08X (site %08X): %s", (unsigned)seed,
              hh_fault_kind, (unsigned)hh_fault_address, (unsigned)hh_fault_site, hh_fault_what);
        return;
    }
    /* the map buffer, as InitGraphicsAndNameTables allocates it */
    stk_push32(64000u);
    buffer = NewPtr(RA_TEST, 64000);
    stk_drop(4u);
    CHECK(buffer != 0u && VM_OFF(buffer) == 0u, "NewPtr(64000) = %08X", (unsigned)buffer);
    mem_wr32(VA_g_lpScreenBuffer, buffer);
    /* the injected state */
    mem_wr32(VA_g_randSeed, seed);
    mem_wr16(VA_g_worldParams + OF_WorldParams_landMass, (uint16_t)land);
    mem_wr16(VA_g_worldParams + OF_WorldParams_temperature, (uint16_t)temp);
    mem_wr16(VA_g_worldParams + OF_WorldParams_climate, (uint16_t)clim);
    mem_wr16(VA_g_worldParams + OF_WorldParams_age, (uint16_t)age);
    sp0 = cpu.sp;
    memset(&g_u, 0, sizeof g_u);
    vm_set_step_fn(watch_step);
    stk_push16(0u);                             /* useEarthMap = 0 */
    GenerateWorldMap(RA_TEST, 0);
    stk_drop(2u);
    vm_set_step_fn(NULL);
    hh_fault_jmp = NULL;
#if CIV_CHECKED
    CHECK(g_u.land_seen && g_u.sea_seen && g_u.read_seen,
          "vector %08X: UNINIT site 1028:1896 not reached (land %d, sea %d, read %d)",
          (unsigned)seed, g_u.land_seen, g_u.sea_seen, g_u.read_seen);
    CHECK(g_u.land_bp == g_u.sea_bp, "vector %08X: BuildLandZoneLinks BP %04X, BuildSeaZoneLinks "
          "BP %04X", (unsigned)seed, g_u.land_bp, g_u.sea_bp);
    CHECK(g_u.sea_entry == g_u.land_last, "vector %08X: bp-0x1A on entry %04X, BuildLandZoneLinks "
          "left %04X", (unsigned)seed, g_u.sea_entry, g_u.land_last);
    CHECK(g_u.read_val == g_u.sea_entry, "vector %08X: first dstBodyId read %04X, slot on entry "
          "%04X", (unsigned)seed, g_u.read_val, g_u.sea_entry);
    printf("  UNINIT 1028:1896 (class a): BP %04X, last dstTileY %u, first dstBodyId read %u\n",
           g_u.sea_bp, g_u.land_last, g_u.read_val);
#else
    printf("  UNINIT 1028:1896 (class a): checked builds only (step hook)\n");
#endif
    CHECK(cpu.sp == sp0, "SP restored (%04X, expected %04X)", cpu.sp, sp0);
    got = mem_rd32(VA_g_randSeed);
    draws = lcg_steps(seed, got, 200000L);
    CHECK(got == expect, "vector %08X (%d,%d,%d,%d): final seed %u, expected %u (%ld draws, "
          "expected %ld)", (unsigned)seed, land, temp, clim, age, (unsigned)got,
          (unsigned)expect, draws, expect_draws);
    CHECK(draws == expect_draws, "vector %08X: %ld draws, expected %ld", (unsigned)seed, draws,
          expect_draws);
    hash_area(buffer, 64000u, g_map_sha);
    hash_area(VM_PTR(VM_SEL_DGROUP, 0u), VM_DGROUP_SIZE, g_dgroup_sha);
    printf("vector %08X (%d,%d,%d,%d): final seed %u after %ld draws; steps %llu; sp_min %04X\n"
           "  map page sha256 %s\n  DGROUP sha256   %s\n",
           (unsigned)seed, land, temp, clim, age, (unsigned)got, draws,
           (unsigned long long)vm_steps, cpu.sp_min, g_map_sha, g_dgroup_sha);
}

int main(int argc, char **argv)
{
    char path[1024];
    char map1[65];
    char dg1[65];
    if (argc < 3) {
        fprintf(stderr, "usage: test_worldsim <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &g_image, &g_image_size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return 1;
    }
    snprintf(g_dir, sizeof g_dir, "%s/worldsim", argv[2]);
    (void)_mkdir(g_dir);
    vector(0x89ABCDEFu, 0, 2, 0, 2, 3428805747u, 5996L);
    memcpy(map1, g_map_sha, sizeof map1);
    memcpy(dg1, g_dgroup_sha, sizeof dg1);
    vector(0xFFFFFFFFu, 2, 0, 2, 0, 3527905266u, 5555L);
    vector(0x0000EA0Du, 1, 1, 1, 1, 3320891781u, 5544L);
    /* determinism: the first vector again from a fresh VM */
    vector(0x89ABCDEFu, 0, 2, 0, 2, 3428805747u, 5996L);
    CHECK(map1[0] != 0 && strcmp(map1, g_map_sha) == 0 && strcmp(dg1, g_dgroup_sha) == 0,
          "repeat run of vector 89ABCDEF: different map page or DGROUP hash");
    vm_shutdown();
    free(g_image);
    printf("test_worldsim: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks,
           g_fail);
    return g_fail ? 1 : 0;
}
