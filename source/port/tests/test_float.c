/*
 * test_float.c - floating-point encodings of rt_float.c (phase 2, review finding m7): IEEE
 * binary32/binary64 bit patterns in emulated memory against the host's own representation, the
 * x87 80-bit temporaries against an independent integer-only encoder, and the F32/F64/F80
 * accessor forms of core/acc.h.  The patterns are hand-written vectors and a fixed xorshift
 * sweep; no original bytes.
 *
 * Usage: test_float <gamedata> <outdir>   (the arguments are not used)
 */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../core/acc.h"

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

/* scratch slots in a zero-filled DGROUP (offsets below the first global the tests touch) */
#define SLOT64 VM_PTR(VM_SEL_DGROUP, 0x0100u)
#define SLOT80 VM_PTR(VM_SEL_DGROUP, 0x0200u)

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;

static uint64_t next64(void)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return g_rng;
}

static uint64_t bits_of(double x)
{
    uint64_t b;
    memcpy(&b, &x, sizeof b);
    return b;
}

static double double_of(uint64_t b)
{
    double x;
    memcpy(&x, &b, sizeof x);
    return x;
}

/* independent x87 extended encoding of a binary64 pattern (integer arithmetic only) */
static void ref_f80(uint64_t b, uint8_t out[10])
{
    uint32_t sign = (uint32_t)(b >> 63);
    uint32_t e = (uint32_t)(b >> 52) & 0x7FFu;
    uint64_t f = b & 0xFFFFFFFFFFFFFull;
    uint64_t sig;
    uint32_t ex;
    uint32_t i;
    if (e == 0x7FFu) {
        ex = 0x7FFFu;
        sig = f ? 0xC000000000000000ull : 0x8000000000000000ull;   /* NaN payload dropped */
    } else if (e == 0u) {
        if (f == 0u) {
            ex = 0u;
            sig = 0u;
        } else {
            int k = 51;
            while (((f >> k) & 1u) == 0u) {
                k--;
            }
            sig = f << (63 - k);
            ex = (uint32_t)(k - 1074 + 16383);
        }
    } else {
        ex = e - 1023u + 16383u;
        sig = (1ull << 63) | (f << 11);
    }
    for (i = 0; i < 8u; i++) {
        out[i] = (uint8_t)(sig >> (8u * i));
    }
    out[8] = (uint8_t)ex;
    out[9] = (uint8_t)((sign << 7) | (ex >> 8));
}

static int mem_equals(vptr_t p, const uint8_t *bytes, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        if (mem_rd8(fp_add(p, i)) != bytes[i]) {
            return 0;
        }
    }
    return 1;
}

static void put_bytes(vptr_t p, const uint8_t *bytes, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        mem_wr8(fp_add(p, i), bytes[i]);
    }
}

/* one binary64 pattern through every path; returns 1 when all agree */
static int one64(uint64_t b)
{
    uint32_t lo = (uint32_t)b;
    uint32_t hi = (uint32_t)(b >> 32);
    uint32_t e = (hi >> 20) & 0x7FFu;
    int is_nan = (e == 0x7FFu) && ((b & 0xFFFFFFFFFFFFFull) != 0u);
    int neg = (hi & 0x80000000u) != 0u;
    double x = rt_f64_from_bits(lo, hi);
    uint32_t rlo;
    uint32_t rhi;
    uint8_t le[8];
    uint8_t ext[10];
    uint32_t i;
    rt_f64_to_bits(x, &rlo, &rhi);
    if (is_nan) {
        /* any NaN reads as a quiet NaN with its sign; it writes back canonical */
        return isnan(x) && (signbit(x) != 0) == neg && rlo == 0u &&
               rhi == ((neg ? 0x80000000u : 0u) | 0x7FF80000u);
    }
    if (bits_of(x) != b || rlo != lo || rhi != hi) {
        return 0;
    }
    for (i = 0; i < 8u; i++) {
        le[i] = (uint8_t)(b >> (8u * i));
    }
    mem_wr_f64(SLOT64, x);
    if (!mem_equals(SLOT64, le, 8u) || bits_of(mem_rd_f64(SLOT64)) != b) {
        return 0;
    }
    ref_f80(b, ext);
    mem_wr_f80(SLOT80, x);
    if (!mem_equals(SLOT80, ext, 10u) || bits_of(mem_rd_f80(SLOT80)) != b) {
        return 0;
    }
    return 1;
}

/* the host double this module assumes (rt_float.h); a function, so no constant condition */
static int host_is_binary64(void)
{
    return sizeof(double) == 8u && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024 && FLT_RADIX == 2;
}

static int one32(uint32_t bits)
{
    float f;
    double x = rt_f32_from_bits(bits);
    memcpy(&f, &bits, sizeof f);
    if (((bits >> 23) & 0xFFu) == 0xFFu && (bits & 0x7FFFFFu) != 0u) {
        return isnan(x) && (signbit(x) != 0) == ((bits & 0x80000000u) != 0u);
    }
    return bits_of(x) == bits_of((double)f);          /* float -> double is exact in C */
}

int main(int argc, char **argv)
{
    static const uint64_t vec64[] = {
        0x0000000000000000ull, 0x8000000000000000ull,   /* +0, -0 */
        0x3FF0000000000000ull, 0xC004000000000000ull,   /* 1, -2.5 */
        0x3FB999999999999Aull, 0x400921FB54442D18ull,   /* 0.1, pi */
        0x7FEFFFFFFFFFFFFFull, 0x0010000000000000ull,   /* DBL_MAX, DBL_MIN */
        0x0000000000000001ull, 0x800FFFFFFFFFFFFFull,   /* smallest subnormal, -largest subnormal */
        0x7FF0000000000000ull, 0xFFF0000000000000ull,   /* +inf, -inf */
        0x7FF8000000000000ull, 0xFFF8000000000000ull,   /* quiet NaNs */
        0x7FF0000000000001ull, 0xFFF4000000000000ull,   /* signalling NaNs */
        0x41E0000000000000ull, 0x4070000000000000ull,   /* 2^31, 256 */
    };
    static const uint32_t vec32[] = {
        0x00000000u, 0x80000000u, 0x3FC00000u, 0x43800000u, 0x7F7FFFFFu, 0x00800000u,
        0x007FFFFFu, 0x00000001u, 0x7F800000u, 0xFF800000u, 0x7FC00000u, 0xFFC00000u,
        0x7F800001u, 0x4CBEBC20u, 0xC2F6E979u,
    };
    static const uint8_t one_le[8] = {0, 0, 0, 0, 0, 0, 0xF0, 0x3F};
    static const uint8_t pi80[10] = {0x00, 0xC0, 0x68, 0x21, 0xA2, 0xDA, 0x0F, 0xC9, 0x00, 0x40};
    static const uint8_t two_minus80[10] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                                            0xFF, 0x3F};
    static const uint8_t huge80[10] = {0, 0, 0, 0, 0, 0, 0, 0x80, 0xFE, 0x7F};
    static const uint8_t flt15[4] = {0x00, 0x00, 0xC0, 0x3F};
    uint32_t i;
    uint32_t bad;
    (void)argc;
    (void)argv;

    CHECK(host_is_binary64(), "host double is not IEEE binary64");
    CHECK(bits_of(1.0) == 0x3FF0000000000000ull, "host 1.0 = %016llX",
          (unsigned long long)bits_of(1.0));

    vm_init();
    CHECK(vm_define_segment((uint16_t)VM_SEL_DGROUP, VM_SEG_DATA, NULL, 0u, VM_DGROUP_SIZE) == 0,
          "DGROUP");

    /* hand-written vectors */
    for (i = 0; i < sizeof vec64 / sizeof vec64[0]; i++) {
        CHECK(one64(vec64[i]), "binary64 %016llX", (unsigned long long)vec64[i]);
    }
    for (i = 0; i < sizeof vec32 / sizeof vec32[0]; i++) {
        CHECK(one32(vec32[i]), "binary32 %08X", (unsigned)vec32[i]);
    }
    CHECK(rt_f32_from_bits(0x3FC00000u) == 1.5, "1.5f");
    CHECK(rt_f32_from_bits(0x43800000u) == 256.0, "256.0f");
    CHECK(rt_f32_from_bits(0x00000001u) == ldexp(1.0, -149), "smallest float subnormal");
    CHECK(rt_f64_from_bits(1u, 0u) == ldexp(1.0, -1074), "smallest double subnormal");
    CHECK(isinf(rt_f32_from_bits(0xFF800000u)) && rt_f32_from_bits(0xFF800000u) < 0.0, "-inf f");

    /* sweeps: uniform patterns, and uniform exponents (subnormals and extremes) */
    bad = 0u;
    for (i = 0; i < 400000u; i++) {
        uint64_t b = next64();
        if (!one64(b)) {
            if (bad++ < 5u) {
                printf("  binary64 sweep mismatch %016llX\n", (unsigned long long)b);
            }
        }
        b = (b & 0x800FFFFFFFFFFFFFull) | ((uint64_t)(next64() % 2048u) << 52);
        if (!one64(b)) {
            if (bad++ < 5u) {
                printf("  binary64 exponent sweep mismatch %016llX\n", (unsigned long long)b);
            }
        }
    }
    CHECK(bad == 0u, "binary64 sweeps: %u mismatches", (unsigned)bad);
    bad = 0u;
    for (i = 0; i < 1000000u; i++) {
        uint32_t b = (uint32_t)next64();
        if (!one32(b)) {
            if (bad++ < 5u) {
                printf("  binary32 sweep mismatch %08X\n", (unsigned)b);
            }
        }
    }
    CHECK(bad == 0u, "binary32 sweep: %u mismatches", (unsigned)bad);

    /* memory layout: low dword first, little-endian, as fstp writes it */
    mem_wr_f64(SLOT64, 1.0);
    CHECK(mem_equals(SLOT64, one_le, 8u), "1.0 in memory");
    put_bytes(SLOT64, flt15, 4u);
    CHECK(mem_rd_f32(SLOT64) == 1.5, "1.5f from memory");
    mem_wr_f80(SLOT80, 3.141592653589793);
    CHECK(mem_equals(SLOT80, pi80, 10u), "double pi as an 80-bit temporary");
    /* an extended value that is not a double rounds to nearest; beyond range it overflows */
    put_bytes(SLOT80, two_minus80, 10u);
    CHECK(mem_rd_f80(SLOT80) == 2.0, "2 - 2^-63 reads as 2.0");
    put_bytes(SLOT80, huge80, 10u);
    CHECK(isinf(mem_rd_f80(SLOT80)), "2^16383 reads as +inf");

    /* accessor forms (core/acc.h): F32 read, F64 read/write, F80 read/write */
    mem_wr32(VA_g_flt256, 0x43800000u);
    CHECK(G_RD(g_flt256) == 256.0, "G_RD(g_flt256)");
    G_WR(g_hugeVal, HUGE_VAL);
    CHECK(mem_rd32(VA_g_hugeVal) == 0u && mem_rd32(fp_add(VA_g_hugeVal, 4u)) == 0x7FF00000u,
          "G_WR(g_hugeVal, HUGE_VAL)");
    CHECK(isinf(G_RD(g_hugeVal)), "G_RD(g_hugeVal)");
    G_WR(g_ld1e32, 1e32);
    CHECK(bits_of(G_RD(g_ld1e32)) == bits_of(1e32), "g_ld1e32 round trip of a double");
    CHECK(mem_rd16(fp_add(VA_g_ld1e32, 8u)) == (uint16_t)(16383u + 106u), "1e32 exponent");

    vm_shutdown();
    printf("test_float: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
