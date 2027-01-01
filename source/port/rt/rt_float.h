/*
 * rt_float.h - exact conversions between IEEE bit patterns in emulated memory and host doubles
 * (review finding m7; x64-port-prompt.md 5.4 "Floating point").  Portable C; the implementation
 * uses <math.h> (allowed in rt only), so core reaches floating-point values through these
 * functions and the F32/F64 accessor forms of core/acc.h.
 *
 * Encoding rule: a `double` in an image, an argument slot or a local is its IEEE binary64 bit
 * pattern, little-endian, exactly as `fstp qword ptr` writes it; a `float` is its binary32 bit
 * pattern (`fstp dword ptr`).  The host double is IEEE binary64 (MSVC; checked by test_float),
 * and the conversions are exact for every finite value, both zeros, the infinities and NaNs
 * (NaN payloads: quiet NaN with the sign kept).  A `long double` (x87 80-bit) value has no host
 * type: mem_wr_f80/mem_rd_f80 below move host doubles through 80-bit memory temporaries, and any
 * site that computes in extended precision needs its own exactness proof (DESIGN.md 4).
 */
#ifndef RT_FLOAT_H
#define RT_FLOAT_H

#include <stdint.h>

#include "vm.h"

double rt_f64_from_bits(uint32_t lo, uint32_t hi);
void rt_f64_to_bits(double x, uint32_t *lo, uint32_t *hi);
double rt_f32_from_bits(uint32_t bits);         /* exact widening (FLD m32) */

double mem_rd_f32(vptr_t p);
double mem_rd_f64(vptr_t p);
void mem_wr_f64(vptr_t p, double x);
/* x87 extended (80-bit: 64-bit significand with explicit integer bit, 15-bit exponent) as
 * `fstp tbyte ptr` / `fld tbyte ptr` use it.  Every double (subnormals included) widens exactly
 * to a normal extended value.  A read is exact whenever the stored value is a double, which is
 * every value this port stores; any other pattern is rounded (an unnormal is read by value, not
 * rejected as the 387 does) - such patterns never reach the port. */
double mem_rd_f80(vptr_t p);
void mem_wr_f80(vptr_t p, double x);

#endif /* RT_FLOAT_H */
