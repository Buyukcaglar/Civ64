/*
 * rt_float.c - exact IEEE bit-pattern conversions (see rt_float.h).  Portable C99 with <math.h>:
 * ldexp/frexp are exact for the values used here (the significand has at most 53 bits, and the
 * results are representable), so no rounding happens anywhere.  Signs are applied with copysign,
 * never by negation: the NAN macro itself may carry a sign bit (MSVC's does), and negating a NaN
 * need not flip its sign on every implementation.
 */
#include <math.h>

#include "rt_float.h"

static double with_sign(double magnitude, int negative)
{
    return copysign(magnitude, negative ? -1.0 : 1.0);
}

double rt_f64_from_bits(uint32_t lo, uint32_t hi)
{
    uint32_t e = (hi >> 20) & 0x7FFu;
    uint32_t mhi = hi & 0xFFFFFu;
    double m;
    double x;
    if (e == 0x7FFu) {
        if (mhi == 0u && lo == 0u) {
            x = HUGE_VAL;
        } else {
            x = NAN;
        }
    } else {
        /* the 52-bit fraction as an exact double: high 20 bits * 2^32 + low 32 bits */
        m = ldexp((double)mhi, 32) + (double)lo;
        if (e == 0u) {
            x = ldexp(m, -1074);                         /* subnormal or zero */
        } else {
            x = ldexp(m + 4503599627370496.0, (int)e - 1075);   /* 2^52 hidden bit */
        }
    }
    return with_sign(x, (hi & 0x80000000u) != 0u);
}

void rt_f64_to_bits(double x, uint32_t *lo, uint32_t *hi)
{
    uint32_t sign = signbit(x) ? 0x80000000u : 0u;
    double a = fabs(x);
    int e;
    double f;
    double m;
    uint32_t mhi;
    uint32_t mlo;
    if (isnan(x)) {
        *hi = sign | 0x7FF80000u;
        *lo = 0u;
        return;
    }
    if (isinf(x)) {
        *hi = sign | 0x7FF00000u;
        *lo = 0u;
        return;
    }
    if (a == 0.0) {
        *hi = sign;
        *lo = 0u;
        return;
    }
    f = frexp(a, &e);                  /* a = f * 2^e, 0.5 <= f < 1 */
    if (e + 1022 > 0) {
        /* normal: biased exponent e + 1022, significand f * 2^53 (exact, 53 bits) */
        m = ldexp(f, 53) - 4503599627370496.0;     /* drop the hidden bit: 52-bit fraction */
        mhi = (uint32_t)ldexp(m, -32);
        mlo = (uint32_t)(m - ldexp((double)mhi, 32));
        *hi = sign | ((uint32_t)(e + 1022) << 20) | mhi;
        *lo = mlo;
    } else {
        /* subnormal: fraction = a * 2^1074 (exact) */
        m = ldexp(a, 1074);
        mhi = (uint32_t)ldexp(m, -32);
        mlo = (uint32_t)(m - ldexp((double)mhi, 32));
        *hi = sign | mhi;
        *lo = mlo;
    }
}

double rt_f32_from_bits(uint32_t bits)
{
    uint32_t e = (bits >> 23) & 0xFFu;
    uint32_t frac = bits & 0x7FFFFFu;
    double x;
    if (e == 0xFFu) {
        x = (frac == 0u) ? HUGE_VAL : NAN;
    } else if (e == 0u) {
        x = ldexp((double)frac, -149);
    } else {
        x = ldexp((double)(frac | 0x800000u), (int)e - 150);
    }
    return with_sign(x, (bits & 0x80000000u) != 0u);
}

double mem_rd_f32(vptr_t p)
{
    return rt_f32_from_bits(mem_rd32(p));
}

double mem_rd_f64(vptr_t p)
{
    uint32_t lo = mem_rd32(p);
    return rt_f64_from_bits(lo, mem_rd32(fp_add(p, 4u)));
}

void mem_wr_f64(vptr_t p, double x)
{
    uint32_t lo;
    uint32_t hi;
    rt_f64_to_bits(x, &lo, &hi);
    mem_wr32(p, lo);
    mem_wr32(fp_add(p, 4u), hi);
}

void mem_wr_f80(vptr_t p, double x)
{
    uint32_t sign = signbit(x) ? 0x8000u : 0u;
    uint32_t hi = 0u;
    uint32_t lo = 0u;
    uint32_t exp = 0u;
    if (isnan(x)) {
        exp = 0x7FFFu;
        hi = 0xC0000000u;
    } else if (isinf(x)) {
        exp = 0x7FFFu;
        hi = 0x80000000u;
    } else if (x != 0.0) {
        int e;
        double f = frexp(fabs(x), &e);              /* |x| = f * 2^e, 0.5 <= f < 1 */
        double s32 = ldexp(f, 32);                  /* [2^31, 2^32): integer bit at bit 31 */
        hi = (uint32_t)s32;
        lo = (uint32_t)ldexp(s32 - (double)hi, 32); /* exact: f has at most 53 bits */
        exp = (uint32_t)(e - 1 + 16383);
    }
    mem_wr32(p, lo);
    mem_wr32(fp_add(p, 4u), hi);
    mem_wr16(fp_add(p, 8u), (uint16_t)(sign | exp));
}

double mem_rd_f80(vptr_t p)
{
    uint32_t lo = mem_rd32(p);
    uint32_t hi = mem_rd32(fp_add(p, 4u));
    uint16_t se = mem_rd16(fp_add(p, 8u));
    uint32_t exp = se & 0x7FFFu;
    double x;
    if (exp == 0x7FFFu) {
        x = ((hi & 0x7FFFFFFFu) == 0u && lo == 0u) ? HUGE_VAL : NAN;
    } else {
        int e = (exp == 0u) ? 1 - 16383 - 63 : (int)exp - 16383 - 63;
        x = ldexp((double)hi, e + 32) + ldexp((double)lo, e);
    }
    return with_sign(x, (se & 0x8000u) != 0u);
}
