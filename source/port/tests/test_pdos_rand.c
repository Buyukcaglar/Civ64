/*
 * test_pdos_rand.c - the presentation-local DOS generator of extension D4a (present/dos/pdos_rand.c;
 * design docs/verify/ext-d1-draft-B.md 9.3, Choice B11; DOS-PROFILE 0.6 rule 2).
 *
 * The expected values are computed here from the stated formulas, and checked against the well-known
 * Microsoft C run-time sequence for srand(1) (a PC fact, not a DOS byte).
 * Usage: test_pdos_rand <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/dos/pdos_rand.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

/* independent model: s := s * 000343FDh + 00269EC3h; result (s >> 16) & 7FFFh */
static uint32_t m_s;
static void m_srand(uint16_t seed)
{
    m_s = seed;
}
static uint16_t m_rand(void)
{
    m_s = m_s * 0x000343FDu + 0x00269EC3u;
    return (uint16_t)((m_s >> 16) & 0x7FFFu);
}

static int64_t floor_div(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        q--;
    }
    return q;
}

static uint32_t fnv1a(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0u; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static void test_rand(void)
{
    static const uint16_t msvc1[10] = {41, 18467, 6334, 26500, 19169, 15724, 11478, 29358, 26962, 24464};
    PdosRand r;
    PdosRand r2;
    int i;
    int bad = 0;
    uint32_t seed;
    pdos_srand(&r, 1u);
    for (i = 0; i < 10; i++) {
        bad += pdos_rand(&r) != msvc1[i];
    }
    CHECK(bad == 0, "srand(1) gives the C run time's 41, 18467, 6334, 26500, ... (R:2045:2AEA)");
    for (seed = 0u; seed <= 0xFFFFu; seed += 4099u) {
        pdos_srand(&r, (uint16_t)seed);
        m_srand((uint16_t)seed);
        for (i = 0; i < 200; i++) {
            bad += pdos_rand(&r) != m_rand();
        }
        CHECK(r.s == m_s, "state %08X after seed %u", (unsigned)r.s, (unsigned)seed);
    }
    CHECK(bad == 0, "16-bit seeds 0..FFFFh against the model (%d differ)", bad);
    pdos_srand(&r, 0xFFFFu);
    CHECK(r.s == 0xFFFFu, "the seed is the low word, the high word 0 (R:2045:2AD8)");
    pdos_srand(&r, 5u);
    pdos_srand(&r2, 5u);
    (void)pdos_rand(&r);
    CHECK(r2.s == 5u && pdos_rand(&r2) != 0xFFFFu, "two generators are independent");
    {
        uint32_t m = 0u;
        pdos_srand(&r, 12345u);
        for (i = 0; i < 100000; i++) {
            uint16_t v = pdos_rand(&r);
            m |= v;
            bad += v > 0x7FFFu;
        }
        CHECK(bad == 0 && (m & 0x4000u) != 0u, "results are 0..7FFFh");
    }
}

static void test_random(void)
{
    static const int16_t ns[] = {1, 2, 3, 7, 16, 100, 1000, 0x7FFF, 0, -1, -5, -16, -1000, -32768};
    size_t k;
    int bad = 0;
    int range = 0;
    for (k = 0u; k < sizeof ns / sizeof ns[0]; k++) {
        PdosRand r;
        int i;
        pdos_srand(&r, (uint16_t)(31u * (unsigned)k + 7u));
        m_srand((uint16_t)(31u * (unsigned)k + 7u));
        for (i = 0; i < 2000; i++) {
            int32_t prod = (int32_t)ns[k] * (int32_t)m_rand();
            int16_t want = (int16_t)(uint16_t)(floor_div(prod, 32768) & 0xFFFF);
            int16_t got = pdos_random(&r, ns[k]);
            bad += got != want;
            if (ns[k] > 0) {
                range += got < 0 || got >= ns[k];
            }
        }
    }
    CHECK(bad == 0, "R:1DC4:005D: the low word of (n * rand()) >> 15, arithmetic (%d differ)", bad);
    CHECK(range == 0, "for n > 0 the result is 0 .. n - 1");
    {
        PdosRand r;
        int i;
        int hi = 0;
        int seen[16];
        memset(seen, 0, sizeof seen);
        pdos_srand(&r, 3u);
        for (i = 0; i < 4000; i++) {
            int16_t v = pdos_random(&r, 16);
            seen[v & 15]++;
            hi |= v == 15;
        }
        CHECK(hi != 0, "n = 16 reaches 15");
        for (i = 0; i < 16; i++) {
            CHECK(seen[i] > 100, "n = 16: value %d seen %d times", i, seen[i]);
        }
    }
    {
        PdosRand r;
        int i;
        int nz = 0;
        pdos_srand(&r, 9u);
        for (i = 0; i < 100; i++) {
            nz += pdos_random(&r, 1) != 0;
        }
        CHECK(nz == 0, "n = 1 is always 0");
        pdos_srand(&r, 1u);
        CHECK(pdos_random(&r, -5) == -1, "a negative n: 41 * -5 = -205, >> 15 = -1 (arithmetic)");
        CHECK(pdos_random(&r, -5) == -3, "18467 * -5 >> 15 = -3");
    }
}

static uint32_t model_seed(const char *name, uint32_t ordinal)
{
    uint8_t buf[256];
    size_t n = strlen(name);
    uint32_t h;
    memcpy(buf, name, n);
    buf[n] = (uint8_t)(ordinal & 0xFFu);
    buf[n + 1] = (uint8_t)((ordinal >> 8) & 0xFFu);
    buf[n + 2] = (uint8_t)((ordinal >> 16) & 0xFFu);
    buf[n + 3] = (uint8_t)((ordinal >> 24) & 0xFFu);
    h = fnv1a(buf, n + 4u);
    return (h ^ (h >> 16)) & 0xFFFFu;
}

static void test_seed(void)
{
    uint8_t a = 'a';
    static const uint8_t foobar[6] = {'f', 'o', 'o', 'b', 'a', 'r'};
    static const char *const names[] = {"newspaper", "border", "torn-edge", "", "x", "intro"};
    size_t k;
    uint32_t ord;
    int bad = 0;
    int distinct = 0;
    uint16_t last = 0u;
    CHECK(fnv1a(&a, 1u) == 0xE40C292Cu && fnv1a(foobar, 6u) == 0xBF9CF968u && fnv1a(&a, 0u) == 0x811C9DC5u,
          "the model's FNV-1a-32 matches the published vectors");
    for (k = 0u; k < sizeof names / sizeof names[0]; k++) {
        for (ord = 0u; ord < 300u; ord += (ord < 20u ? 1u : 37u)) {
            uint16_t got = pdos_effect_seed(names[k], ord);
            bad += got != model_seed(names[k], ord);
            distinct += got != last;
            last = got;
        }
    }
    bad += pdos_effect_seed("newspaper", 0xFFFFFFFFu) != model_seed("newspaper", 0xFFFFFFFFu);
    bad += pdos_effect_seed("newspaper", 0x01020304u) != model_seed("newspaper", 0x01020304u);
    CHECK(bad == 0, "B11: FNV-1a-32 of the name then the ordinal's four little-endian bytes, folded to 16 bits (%d differ)", bad);
    CHECK(distinct > 100, "seeds vary with the ordinal and the name");
    /* pure: the same inputs give the same seed whatever was asked before */
    {
        uint16_t first = pdos_effect_seed("border", 7u);
        (void)pdos_effect_seed("newspaper", 3u);
        (void)pdos_effect_seed("border", 8u);
        CHECK(pdos_effect_seed("border", 7u) == first, "the seed depends only on the name and the ordinal");
    }
    /* the sequence of an instance is independent of how many other effects ran */
    {
        PdosRand r1;
        PdosRand r2;
        int i;
        int d = 0;
        pdos_srand(&r1, pdos_effect_seed("border", 4u));
        for (i = 0; i < 50; i++) {
            PdosRand other;
            pdos_srand(&other, pdos_effect_seed("newspaper", (uint32_t)i));
            (void)pdos_rand(&other);
        }
        pdos_srand(&r2, pdos_effect_seed("border", 4u));
        for (i = 0; i < 100; i++) {
            d += pdos_rand(&r1) != pdos_rand(&r2);
        }
        CHECK(d == 0, "an effect instance's sequence does not depend on other effects (ordinal independence)");
    }
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    (void)argc;
    (void)argv;
    test_rand();
    test_random();
    test_seed();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_rand");
}
