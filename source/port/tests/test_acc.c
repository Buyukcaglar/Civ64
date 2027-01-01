/*
 * test_acc.c - accessor tests (phase 2): the 16-bit effective-address arithmetic of core/acc.h
 * in both builds, and in the checked build the out-of-object records of review findings M3/m4/m5
 * (per-index and member-array checks, one-past-the-end addresses, the caller's site restored
 * after a call).  The images are zero-filled segments of the original sizes; no original bytes.
 *
 * Usage: test_acc <gamedata> <outdir>   (the arguments are not used)
 */
#include <stdio.h>
#include <string.h>

#include "../core/acc.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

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

static void setup(void)
{
    vm_init();
    if (vm_define_segment((uint16_t)VM_SEL_DGROUP, VM_SEG_DATA, NULL, 0u, VM_DGROUP_SIZE) != 0 ||
        vm_define_segment(0x12D8u, VM_SEG_DATA, NULL, 0u, 0x4610u) != 0) {
        printf("FAIL: segments\n");
        g_fail++;
    }
}

#if CIV_CHECKED
/* the record for (site, obj, what), or NULL */
static const VmOobHit *hit(uint32_t site, uint32_t obj, uint32_t what)
{
    uint32_t i;
    for (i = 0; i < vm_oob_count; i++) {
        if (vm_oob_hits[i].site == site && vm_oob_hits[i].obj == obj && vm_oob_hits[i].what == what) {
            return &vm_oob_hits[i];
        }
    }
    return NULL;
}
#endif

static const FrameDesc FR_CALLEE = {0x7FF00200u, "test_callee", 0u, 0u, FR_FAR_BP, 1u, 0u, 0u,
                                    {0, 0, 0, 0}, 0u, 0u};

static void callee(uint32_t ra)
{
    uint16_t bp = fr_enter(&FR_CALLEE, ra);
    VM_SITE(0x11111111u);
    (void)G_RD(g_messageTimerId);
    fr_leave(&FR_CALLEE, bp);
}

int main(int argc, char **argv)
{
    int16_t civ = 1;
    int16_t minus1 = -1;
    vptr_t p;
    (void)argc;
    (void)argv;
    setup();

    /* effective addresses (both builds) */
    CHECK(G_IX(g_cities, -1) == 0x142054E0u, "g_cities[-1] = %08X", (unsigned)G_IX(g_cities, -1));
    CHECK(G_IX(g_cities, 128) == 0x142054FCu + 128u * 0x1Cu, "one past the end");
    G_WRX2(g_activeUnits, 7, 27, 0x1234);
    CHECK(mem_rd16(VM_PTR(0x12D8u, 0x412Eu + 7u * 0x38u + 27u * 2u)) == 0x1234u, "G_WRX2 address");
    GF_WR2(g_units, civ, minus1, Unit, status, 0x5A);
    CHECK(mem_rd8(VM_PTR(0x1420u, 0x62FCu + 0x600u - 0xCu)) == 0x5Au, "g_units[1][-1].status (U3)");
    GF_WRX(g_cities, 2, City, tradeRoutes, 1, 0x77);
    CHECK(mem_rd8(VM_PTR(0x1420u, 0x54FCu + 2u * 0x1Cu + 0x17u + 1u)) == 0x77u, "GF_WRX address");
    CHECK(G_RDX(g_treasury, 0xE7) == 0, "g_treasury[0xE7] reads the C1 bytes (12D8:4612)");
    p = G_IX(g_cities, 3);
    F_WRX(City, tradeRoutes, p, 2, 0x66);
    CHECK(GF_RDX(g_cities, 3, City, tradeRoutes, 2) == 0x66, "pointer and global forms agree");
    /* frame objects: ChooseCityProduction's items[0x1030] at BP D58A (verify/seg047_1170_p2.md
     * round 7) is 1420:F504; the key does not depend on BP */
    CHECK(acc_fx1(FR_PTR(0xD58Au, -230), FR_KEY(-230), 0x1030u, 2u, 73u, 0u, 2u,
                  VM_OOB_INDEX1) == 0x1420F504u, "frame object effective address");
    CHECK(FR_KEY(-230) == 0xFFFFFF1Au && FR_KEY(0x10) == 0xFFFF0010u, "frame object key");
    /* three-index globals (verify/round8-R8D.md G-1): the last byte of g_spaceshipGrid[8][15][12] */
    CHECK(acc_ix3(VA_g_spaceshipGrid, 7u, GS_g_spaceshipGrid, GN_g_spaceshipGrid, 14u,
                  GS2_g_spaceshipGrid, GN2_g_spaceshipGrid, 11u, GS3_g_spaceshipGrid,
                  GN3_g_spaceshipGrid, 0u, SZ_g_spaceshipGrid, 1u) == 0x12900751u,
          "acc_ix3 address");

#if CIV_CHECKED
    /* the checked records */
    vm_oob_count = 0u;
    VM_SITE(0x11880140u);
    (void)GF_RD2(g_units, civ, minus1, Unit, status);
    CHECK(hit(0x11880140u, VA_g_units, VM_OOB_INDEX2) != NULL, "U3: second index -1 recorded");
    CHECK(hit(0x11880140u, VA_g_units, VM_OOB_EXTENT) == NULL, "U3 stays inside g_units");
    VM_SITE(0x1030299Au);
    (void)G_RDX(g_treasury, 0xE7);
    CHECK(hit(0x1030299Au, VA_g_treasury, VM_OOB_INDEX1) != NULL &&
              hit(0x1030299Au, VA_g_treasury, VM_OOB_EXTENT) != NULL, "C2: index and extent");
    VM_SITE(0x10000001u);
    (void)G_IX(g_cities, 128);
    CHECK(vm_oob_count == 3u, "one past the end is not recorded (%u records)", (unsigned)vm_oob_count);
    (void)G_IX(g_cities, 129);
    CHECK(hit(0x10000001u, VA_g_cities, VM_OOB_INDEX1) != NULL, "two past the end recorded");
    VM_SITE(0x10000002u);
    (void)GF_RDX(g_cities, 0, City, tradeRoutes, 3);
    CHECK(hit(0x10000002u, VA_g_cities, VM_OOB_MEMBER) != NULL &&
              hit(0x10000002u, VA_g_cities, VM_OOB_EXTENT) == NULL, "member index 3 of 3");
    VM_SITE(0x10000003u);
    (void)F_RDX(City, tradeRoutes, p, 5);
    CHECK(hit(0x10000003u, OF_City_tradeRoutes, VM_OOB_MEMBER) != NULL, "pointer member index");
    /* member arrays as the translator emits them (verify/round9-R9A.md G-2): an address (width
     * 0) admits index mn, an element access does not */
    VM_SITE(0x1000000Du);
    (void)acc_ix1m(VA_g_cities, 0u, GS_g_cities, GN_g_cities, OF_City_tradeRoutes, 3u,
                   FS_City_tradeRoutes, FN_City_tradeRoutes, SZ_g_cities, 0u);
    (void)acc_pm(p, 3u, FS_City_tradeRoutes, FN_City_tradeRoutes, OF_City_tradeRoutes, 0u);
    CHECK(hit(0x1000000Du, VA_g_cities, VM_OOB_MEMBER) == NULL &&
              hit(0x1000000Du, OF_City_tradeRoutes, VM_OOB_MEMBER) == NULL,
          "member array: address one past the end not recorded");
    VM_SITE(0x1000000Eu);
    CHECK(acc_pm(p, 3u, FS_City_tradeRoutes, FN_City_tradeRoutes, OF_City_tradeRoutes,
                 FS_City_tradeRoutes) == va_ix(fp_add(p, OF_City_tradeRoutes), 3u,
                                               FS_City_tradeRoutes, 0u) &&
              hit(0x1000000Eu, OF_City_tradeRoutes, VM_OOB_MEMBER) != NULL,
          "acc_pm: the former address, index mn recorded with a width");
    /* verify/round10-R10A.md N5: k = mn + 1 at width 0, the first index i = n of acc_ix1m, and a
     * row of a two-dimensional member array (acc_pm with key 0) */
    VM_SITE(0x1000000Fu);
    (void)acc_pm(p, 4u, FS_City_tradeRoutes, FN_City_tradeRoutes, OF_City_tradeRoutes, 0u);
    (void)acc_ix1m(VA_g_cities, GN_g_cities, GS_g_cities, GN_g_cities, OF_City_tradeRoutes, 0u,
                   FS_City_tradeRoutes, FN_City_tradeRoutes, SZ_g_cities, 1u);
    (void)acc_pm(acc_pm(p, 1u, 3u, 4u, OF_City_tradeRoutes, 0u), 3u, 1u, 3u, 0u, 1u);
    CHECK(hit(0x1000000Fu, OF_City_tradeRoutes, VM_OOB_MEMBER) != NULL &&
              hit(0x1000000Fu, OF_City_tradeRoutes, VM_OOB_MEMBER)->index == 4u &&
              hit(0x1000000Fu, VA_g_cities, VM_OOB_INDEX1) != NULL &&
              hit(0x1000000Fu, 0u, VM_OOB_MEMBER) != NULL &&
              hit(0x1000000Fu, 0u, VM_OOB_MEMBER)->index == 3u,
          "member arrays: k = mn + 1 at width 0, i = n, and a row's column index recorded");
    VM_SITE(0x10000004u);
    (void)F_RDO(City, owner, G_IX(g_cities, 128), g_cities);
    CHECK(hit(0x10000004u, VA_g_cities, VM_OOB_EXTENT) != NULL, "pointer related to g_cities");
    /* acc_ix3: the third index against its own dimension, then the extent */
    VM_SITE(0x1000000Au);
    (void)acc_ix3(VA_g_spaceshipGrid, 7u, GS_g_spaceshipGrid, GN_g_spaceshipGrid, 14u,
                  GS2_g_spaceshipGrid, GN2_g_spaceshipGrid, 11u, GS3_g_spaceshipGrid,
                  GN3_g_spaceshipGrid, 0u, SZ_g_spaceshipGrid, 1u);
    (void)acc_ix3(VA_g_spaceshipGrid, 0u, GS_g_spaceshipGrid, GN_g_spaceshipGrid, 0u,
                  GS2_g_spaceshipGrid, GN2_g_spaceshipGrid, 12u, GS3_g_spaceshipGrid,
                  GN3_g_spaceshipGrid, 0u, SZ_g_spaceshipGrid, 0u);
    CHECK(hit(0x1000000Au, VA_g_spaceshipGrid, VM_OOB_INDEX3) == NULL &&
              hit(0x1000000Au, VA_g_spaceshipGrid, VM_OOB_EXTENT) == NULL,
          "acc_ix3: last element and a width-0 address at k = n3 not recorded");
    VM_SITE(0x1000000Bu);
    (void)acc_ix3(VA_g_spaceshipGrid, 0u, GS_g_spaceshipGrid, GN_g_spaceshipGrid, 0u,
                  GS2_g_spaceshipGrid, GN2_g_spaceshipGrid, 12u, GS3_g_spaceshipGrid,
                  GN3_g_spaceshipGrid, 0u, SZ_g_spaceshipGrid, 1u);
    CHECK(hit(0x1000000Bu, VA_g_spaceshipGrid, VM_OOB_INDEX3) != NULL &&
              hit(0x1000000Bu, VA_g_spaceshipGrid, VM_OOB_INDEX3)->index == 12u &&
              hit(0x1000000Bu, VA_g_spaceshipGrid, VM_OOB_EXTENT) == NULL,
          "acc_ix3: third index recorded inside the object");
    VM_SITE(0x1000000Cu);
    (void)acc_ix3(VA_g_spaceshipGrid, 7u, GS_g_spaceshipGrid, GN_g_spaceshipGrid, 14u,
                  GS2_g_spaceshipGrid, GN2_g_spaceshipGrid, 12u, GS3_g_spaceshipGrid,
                  GN3_g_spaceshipGrid, 0u, SZ_g_spaceshipGrid, 1u);
    CHECK(hit(0x1000000Cu, VA_g_spaceshipGrid, VM_OOB_INDEX3) != NULL &&
              hit(0x1000000Cu, VA_g_spaceshipGrid, VM_OOB_EXTENT) != NULL,
          "acc_ix3: third index and extent past the end");
    /* m4: an access after a call is recorded at the caller's statement */
    VM_SITE(0x10000005u);
    callee(0x7FF00010u);
    (void)G_RDX(g_treasury, 9);
    CHECK(hit(0x10000005u, VA_g_treasury, VM_OOB_INDEX1) != NULL &&
              hit(0x11111111u, VA_g_treasury, VM_OOB_INDEX1) == NULL, "site restored after a call");
    /* records count hits per (site, object, what) */
    VM_SITE(0x11880140u);
    (void)GF_RD2(g_units, civ, minus1, Unit, status);
    CHECK(hit(0x11880140u, VA_g_units, VM_OOB_INDEX2)->count == 2u, "hit count");
    /* frame objects (array locals): one record per (site, displacement) whatever BP is */
    VM_SITE(0x1170187Cu);
    (void)acc_fx1(FR_PTR(0xD58Au, -230), FR_KEY(-230), 72u, 2u, 73u, 0u, 2u, VM_OOB_INDEX1);
    (void)acc_fx1(FR_PTR(0xD58Au, -230), FR_KEY(-230), 73u, 2u, 73u, 0u, 0u, VM_OOB_INDEX1);
    CHECK(hit(0x1170187Cu, FR_KEY(-230), VM_OOB_INDEX1) == NULL,
          "frame object: last element and one-past-the-end address not recorded");
    (void)acc_fx1(FR_PTR(0xD58Au, -230), FR_KEY(-230), 0x1030u, 2u, 73u, 0u, 2u, VM_OOB_INDEX1);
    (void)acc_fx1(FR_PTR(0xD400u, -230), FR_KEY(-230), (uint32_t)(int32_t)-1, 2u, 73u, 0u, 2u,
                  VM_OOB_INDEX1);
    CHECK(hit(0x1170187Cu, FR_KEY(-230), VM_OOB_INDEX1) != NULL &&
              hit(0x1170187Cu, FR_KEY(-230), VM_OOB_INDEX1)->count == 2u &&
              hit(0x1170187Cu, FR_KEY(-230), VM_OOB_INDEX1)->index == 0x1030u,
          "frame object: out-of-range indexes recorded under the key at two BPs");
    VM_SITE(0x10E8000Au);
    (void)acc_fx1(fp_add(FR_PTR(0xD000u, -38), 0u), FR_KEY(-38), 16u, 1u, 16u, 0u, 1u,
                  VM_OOB_MEMBER);
    CHECK(hit(0x10E8000Au, FR_KEY(-38), VM_OOB_MEMBER) != NULL, "frame member array index");
    /* boundaries (verify/round8-R8A.md N5): with a width, index n is recorded; a member array
     * at a nonzero offset keeps its own key (structure local -40, member at +6, 4 words) */
    VM_SITE(0x10000006u);
    (void)acc_fx1(FR_PTR(0xD58Au, -230), FR_KEY(-230), 73u, 2u, 73u, 0u, 2u, VM_OOB_INDEX1);
    CHECK(hit(0x10000006u, FR_KEY(-230), VM_OOB_INDEX1) != NULL &&
              hit(0x10000006u, FR_KEY(-230), VM_OOB_INDEX1)->index == 73u,
          "frame object: index n recorded when the access has a width");
    VM_SITE(0x10000007u);
    CHECK(acc_fx1(fp_add(FR_PTR(0xD000u, -40), 6u), FR_KEY(-40 + 6), 3u, 2u, 4u, 0u, 2u,
                  VM_OOB_MEMBER) == 0x1420CFE4u &&
              hit(0x10000007u, FR_KEY(-34), VM_OOB_MEMBER) == NULL,
          "frame member at an offset: last element's address, not recorded");
    (void)acc_fx1(fp_add(FR_PTR(0xD000u, -40), 6u), FR_KEY(-40 + 6), 4u, 2u, 4u, 0u, 2u,
                  VM_OOB_MEMBER);
    CHECK(hit(0x10000007u, FR_KEY(-34), VM_OOB_MEMBER) != NULL &&
              hit(0x10000007u, FR_KEY(-40), VM_OOB_MEMBER) == NULL,
          "frame member at an offset: index n recorded under the member's key");
    /* `local[i].member` (lval_member): 4 structures of 6 bytes at -40, a word member at +4 */
    VM_SITE(0x10000008u);
    CHECK(acc_fx1(FR_PTR(0xD000u, -40), FR_KEY(-40), 3u, 6u, 4u, 4u, 2u, VM_OOB_INDEX1) ==
                  0x1420CFEEu &&
              hit(0x10000008u, FR_KEY(-40), VM_OOB_INDEX1) == NULL,
          "local[3].member: address with the member offset, not recorded");
    (void)acc_fx1(FR_PTR(0xD000u, -40), FR_KEY(-40), 4u, 6u, 4u, 4u, 2u, VM_OOB_INDEX1);
    CHECK(hit(0x10000008u, FR_KEY(-40), VM_OOB_INDEX1) != NULL &&
              hit(0x10000008u, FR_KEY(-40), VM_OOB_INDEX1)->index == 4u,
          "local[n].member recorded under the array's key");
    /* width 0 (an address, `&a[i]` of a structure element) admits n, not n + 1 */
    VM_SITE(0x10000009u);
    (void)acc_fx1(FR_PTR(0xD000u, -40), FR_KEY(-40), 5u, 6u, 4u, 0u, 0u, VM_OOB_INDEX1);
    CHECK(hit(0x10000009u, FR_KEY(-40), VM_OOB_INDEX1) != NULL &&
              hit(0x10000009u, FR_KEY(-40), VM_OOB_INDEX1)->index == 5u,
          "frame object: index n + 1 recorded with width 0");
#else
    VM_SITE(0x10000005u);
    callee(0x7FF00010u);
    CHECK(vm_site == 0x10000005u, "site restored after a call");
#endif

    vm_shutdown();
    printf("test_acc: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
