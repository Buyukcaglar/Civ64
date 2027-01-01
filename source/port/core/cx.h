/*
 * cx.h - expression helpers of the translated game code (x64-port-prompt.md rules 6.2 and 6.3;
 * DESIGN.md section 7).
 *
 * Every Borland `int` operation is computed in 32-bit host arithmetic and wrapped to its 16-bit
 * result; `long` operations are computed in uint32_t and converted with vm_s32.  The wraps use
 * only defined conversions (an integer converted to an unsigned type is reduced modulo 2^n).
 * Division follows the 386 `idiv`/`div` instructions, including the divide error (5.3), and
 * shifts follow the 386: the count is masked to 5 bits, a 16-bit or 8-bit shift by more than
 * the operand width yields 0 (shl/shr) or the sign fill (sar).
 *
 * Portable C (common subset of C99 and C11/C17).  Never apply these to floating values.
 */
#ifndef CIV_CX_H
#define CIV_CX_H

#include <stdint.h>

#include "vm.h"

/* ---- wraps: x modulo 2^n as the n-bit type ------------------------------------------------ */
#define W8(x) vm_s8((uint32_t)(x))
#define W16(x) vm_s16((uint32_t)(x))
#define W32(x) vm_s32((uint32_t)(x))
#define U8(x) ((uint8_t)((uint32_t)(x) & 0xFFu))
#define U16(x) ((uint16_t)((uint32_t)(x) & 0xFFFFu))
#define U32(x) ((uint32_t)(x))

/* ---- checked build: the argument slots hold the C arguments (DESIGN.md 3.4) ---------------
 * The translator checks every stack argument in the prologue, which catches a caller that
 * pushed the wrong words.  A char argument is checked in its low byte (callers push a word).
 * rt_check_arg is shared with the run-time layer (rt/rt_check.c). */
void rt_check_arg(uint16_t bp, uint16_t off, uint32_t value, uint16_t width, const char *what);
#if CIV_CHECKED
#define CX_CHK8(bp, off, v, what) rt_check_arg((bp), (off), (uint32_t)(uint8_t)(v), 1u, (what))
#define CX_CHK16(bp, off, v, what) rt_check_arg((bp), (off), (uint32_t)(uint16_t)(v), 2u, (what))
#define CX_CHK32(bp, off, v, what) rt_check_arg((bp), (off), (uint32_t)(v), 4u, (what))
#else
#define CX_CHK8(bp, off, v, what) ((void)(v))
#define CX_CHK16(bp, off, v, what) ((void)(v))
#define CX_CHK32(bp, off, v, what) ((void)(v))
#endif

/* ---- division (rule 6.3): `idiv`/`div` with the listing's operand widths ------------------- */
static inline void cx_divide_error(void)
{
    vm_fault(VM_FAULT_DIVIDE, 0u, "divide error");
}

/* idiv r16 with DX:AX = num: the quotient must fit in 16 bits (else divide error) */
static inline int16_t cx_idiv16(int32_t num, int16_t den, int16_t *rem)
{
    int32_t q;
    if (den == 0) {
        cx_divide_error();
        return 0;
    }
    q = num / den;                  /* C truncates toward zero, as idiv does; |num| < 2^31 */
    if (q < -32768 || q > 32767) {
        cx_divide_error();
        return 0;
    }
    if (rem != NULL) {
        *rem = (int16_t)(num - q * den);
    }
    return (int16_t)q;
}

/* div r16 with DX:AX = num */
static inline uint16_t cx_div16(uint32_t num, uint16_t den, uint16_t *rem)
{
    uint32_t q;
    if (den == 0u) {
        cx_divide_error();
        return 0u;
    }
    q = num / den;
    if (q > 0xFFFFu) {
        cx_divide_error();
        return 0u;
    }
    if (rem != NULL) {
        *rem = (uint16_t)(num % den);
    }
    return (uint16_t)q;
}

/* idiv r8 with AX = num: the quotient must fit in 8 bits */
static inline int8_t cx_idiv8(int16_t num, int8_t den, int8_t *rem)
{
    int32_t q;
    if (den == 0) {
        cx_divide_error();
        return 0;
    }
    q = (int32_t)num / den;
    if (q < -128 || q > 127) {
        cx_divide_error();
        return 0;
    }
    if (rem != NULL) {
        *rem = (int8_t)((int32_t)num - q * den);
    }
    return (int8_t)q;
}

/* div r8 with AX = num */
static inline uint8_t cx_div8(uint16_t num, uint8_t den, uint8_t *rem)
{
    uint32_t q;
    if (den == 0u) {
        cx_divide_error();
        return 0u;
    }
    q = (uint32_t)num / den;
    if (q > 0xFFu) {
        cx_divide_error();
        return 0u;
    }
    if (rem != NULL) {
        *rem = (uint8_t)((uint32_t)num % den);
    }
    return (uint8_t)q;
}

/* idiv r32 with EDX:EAX = num: the quotient must fit in 32 bits */
static inline int32_t cx_idiv32(int64_t num, int32_t den, int32_t *rem)
{
    int64_t q;
    if (den == 0 || (den == -1 && num == INT64_MIN)) {
        cx_divide_error();
        return 0;
    }
    q = num / den;
    if (q < INT32_MIN || q > INT32_MAX) {
        cx_divide_error();
        return 0;
    }
    if (rem != NULL) {
        *rem = (int32_t)(num - q * den);
    }
    return (int32_t)q;
}

/* div r32 with EDX:EAX = num */
static inline uint32_t cx_div32(uint64_t num, uint32_t den, uint32_t *rem)
{
    uint64_t q;
    if (den == 0u) {
        cx_divide_error();
        return 0u;
    }
    q = num / den;
    if (q > 0xFFFFFFFFu) {
        cx_divide_error();
        return 0u;
    }
    if (rem != NULL) {
        *rem = (uint32_t)(num % den);
    }
    return (uint32_t)q;
}

/* the common forms: `cwd; idiv` (int / int), `xor dx,dx; div` (unsigned / unsigned) */
#define IDIV16(a, b) cx_idiv16((int32_t)(a), (int16_t)(b), NULL)
#define IMOD16(a, b) cx_imod16((int32_t)(a), (int16_t)(b))
#define DIV16(a, b) cx_div16((uint32_t)(uint16_t)(a), (uint16_t)(b), NULL)
#define UMOD16(a, b) cx_umod16((uint32_t)(uint16_t)(a), (uint16_t)(b))
static inline int16_t cx_imod16(int32_t num, int16_t den)
{
    int16_t r = 0;
    (void)cx_idiv16(num, den, &r);
    return r;
}
static inline uint16_t cx_umod16(uint32_t num, uint16_t den)
{
    uint16_t r = 0u;
    (void)cx_div16(num, den, &r);
    return r;
}
/* the 386 forms `cdq; idiv r32` / `xor edx,edx; div r32`, remainder in EDX (AdvanceMovie
 * 10B0:0689..068E: (curFrame - startFrame) % param3) */
static inline int32_t cx_imod32(int64_t num, int32_t den)
{
    int32_t r = 0;
    (void)cx_idiv32(num, den, &r);
    return r;
}
static inline uint32_t cx_umod32(uint64_t num, uint32_t den)
{
    uint32_t r = 0u;
    (void)cx_div32(num, den, &r);
    return r;
}

/* ---- shifts (rule 6.3): 386 semantics ------------------------------------------------------ */
static inline uint16_t cx_shl16(uint32_t v, uint32_t n)
{
    n &= 31u;
    return n >= 16u ? 0u : (uint16_t)(((uint32_t)(uint16_t)v << n) & 0xFFFFu);
}
static inline uint16_t cx_shr16(uint32_t v, uint32_t n)
{
    n &= 31u;
    return n >= 16u ? 0u : (uint16_t)((uint16_t)v >> n);
}
static inline int16_t cx_sar16(uint32_t v, uint32_t n)
{
    uint32_t u = v & 0xFFFFu;
    n &= 31u;
    if (n > 15u) {
        n = 15u;
    }
    if ((u & 0x8000u) != 0u) {
        u |= 0xFFFF0000u;           /* sign-extend to 32 bits: bits 16..31 are the sign */
    }
    return vm_s16(u >> n);          /* bits n..n+15 of the extended value */
}
static inline uint8_t cx_shl8(uint32_t v, uint32_t n)
{
    n &= 31u;
    return n >= 8u ? 0u : (uint8_t)(((uint32_t)(uint8_t)v << n) & 0xFFu);
}
static inline uint8_t cx_shr8(uint32_t v, uint32_t n)
{
    n &= 31u;
    return n >= 8u ? 0u : (uint8_t)((uint8_t)v >> n);
}
static inline int8_t cx_sar8(uint32_t v, uint32_t n)
{
    int16_t w = cx_sar16((uint32_t)(uint16_t)vm_s8(v), (n & 31u) > 7u ? 7u : (n & 31u));
    return vm_s8((uint32_t)(uint16_t)w);
}
static inline uint32_t cx_shl32(uint32_t v, uint32_t n)
{
    return v << (n & 31u);
}
static inline uint32_t cx_shr32(uint32_t v, uint32_t n)
{
    return v >> (n & 31u);
}
static inline int32_t cx_sar32(uint32_t v, uint32_t n)
{
    n &= 31u;
    if (n == 0u) {
        return vm_s32(v);
    }
    return vm_s32((v >> n) | ((v & 0x80000000u) != 0u ? ~(0xFFFFFFFFu >> n) : 0u));
}

#endif /* CIV_CX_H */
