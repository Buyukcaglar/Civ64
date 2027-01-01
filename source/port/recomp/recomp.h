/*
 * recomp.h - what the recompiled game core (core/recomp_SSSS.c, made by recomp/recomp.py) uses besides
 * the emulated machine: register writes of part of a register, a few 386 and x87 helpers, and the far
 * call through a pointer.  Portable C (common subset of C99 and C11/C17).
 */
#ifndef CIV_RECOMP_H
#define CIV_RECOMP_H

#include "vm.h"
#include "cx.h"
#include "rt_float.h"
#include "rt_api.h"
#include "civ_core.h"
#include "civ_api.h"
#include "civ_dispatch.h"
#include "civ_frames.h"
#include "civ_layout.h"
#include "seakey.h"

/* the general registers are 32-bit C variables */
#define SET16(r, v) ((r) = ((r) & 0xFFFF0000u) | ((uint32_t)(v) & 0xFFFFu))
#define SETL(r, v) ((r) = ((r) & 0xFFFFFF00u) | ((uint32_t)(v) & 0xFFu))
#define SETH(r, v) ((r) = ((r) & 0xFFFF00FFu) | (((uint32_t)(v) & 0xFFu) << 8))

/* sar: the count is masked to 5 bits, the sign fills */
static inline uint32_t rc_sar(int32_t v, uint32_t n)
{
    n &= 31u;
    return v < 0 ? ~(~(uint32_t)v >> n) : (uint32_t)v >> n;
}

static inline int64_t rc_s64(uint64_t u)
{
    return u < 0x8000000000000000u ? (int64_t)u : -(int64_t)(0xFFFFFFFFFFFFFFFFu - u) - 1;
}

/* les, lds: the two words of a far pointer */
static inline uint32_t rc_rdfp(vptr_t p)
{
    return mem_rd32(p);
}

static inline uint32_t rc_pop32(void)
{
    uint32_t lo = stk_pop16();
    return lo | ((uint32_t)stk_pop16() << 16);
}

/* fild m64 */
static inline double rc_rd_i64(vptr_t p)
{
    return (double)rc_s64((uint64_t)mem_rd32(p) | ((uint64_t)mem_rd32(fp_add(p, 4u)) << 32));
}

/* a word of a table that stands in a code segment (the case values of a sparse switch) */
static inline uint16_t rc_cs16(const uint8_t *tab, uint32_t at, size_t n, uint32_t off)
{
    uint32_t k = ((off & 0xFFFFu) - at) & 0xFFFFu;
    if ((size_t)k + 2u > n) {
        vm_fault(VM_FAULT_CODESEL, off, "read of a code segment outside its table");
        return 0u;
    }
    return (uint16_t)(tab[k] | ((uint32_t)tab[k + 1u] << 8));
}

/* call far through a pointer variable: the arguments are on the emulated stack */
void rc_call_far(uint32_t to, uint32_t ra);

#endif
