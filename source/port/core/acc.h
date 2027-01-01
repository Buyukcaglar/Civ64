/*
 * acc.h - typed accessors on original offsets (x64-port-prompt.md 5.2 items 2 and 3; DESIGN.md 3.2).
 *
 * Every image access of the translated game code goes through these macros.  Each macro
 * argument appears exactly once in its expansion (C99 6.10.3), and the computed parts are passed
 * to inline functions, so each argument expression is evaluated once.  Addresses are virtual far
 * pointers sel:off; indexed addresses are computed as the 16-bit effective address of the
 * listing: off = (base + index*stride + disp) mod 0x10000, which never carries into the selector.
 * The type of each global and member comes from the tags that gen/layout.py writes into
 * civ_layout.h (GT_, GE_, FT_, FE_: ACC_T_<kind>), with strides (GS_, GS2_, GS3_, FS_) and element
 * counts per index (GN_, GN2_, GN3_, FN_).
 *
 * Evaluation order (rule 6.4): the address arguments and the value argument of a store are
 * arguments of one function call, whose evaluation order C leaves unspecified.  The translator
 * linearizes every store whose index and value expressions could affect each other (side
 * effects or calls) into temporaries first, in listing order.
 *
 * Checked build (CIV_CHECKED, review finding M3): an access through a named object is checked
 * index by index against the dimension it indexes (first, second and third index of a global
 * array, member-array index) and as a whole against the object's extent; each violation is
 * recorded with the current statement site (acc_chk / acc_chk_index in vm.c) and triaged against
 * the allowlist (DESIGN.md 3.2).  The access itself always proceeds unchanged; only a selector limit faults.
 * Pointer accesses check member-array indexes, and the F_*O forms also check the address against
 * the extent of the object the translator relates the pointer to.  Array locals (frame objects)
 * check their index (acc_fx1), recorded under the key FR_KEY(bp displacement).
 */
#ifndef CIV_ACC_H
#define CIV_ACC_H

#include "vm.h"
#include "civ_layout.h"
#include "rt_float.h"

/* ---- typed loads and stores by tag ------------------------------------------------ */
#define RD_ACC_T_I8(a) vm_s8(mem_rd8(a))
#define RD_ACC_T_U8(a) mem_rd8(a)
#define RD_ACC_T_I16(a) vm_s16(mem_rd16(a))
#define RD_ACC_T_U16(a) mem_rd16(a)
#define RD_ACC_T_I32(a) vm_s32(mem_rd32(a))
#define RD_ACC_T_U32(a) mem_rd32(a)
#define RD_ACC_T_FP(a) mem_rd32(a)
#define RD_ACC_T_NP(a) mem_rd16(a)
/* floating point (rt_float.h; review finding m7): IEEE bit patterns in memory, host double */
#define RD_ACC_T_F32(a) mem_rd_f32(a)
#define RD_ACC_T_F64(a) mem_rd_f64(a)
#define RD_ACC_T_F80(a) mem_rd_f80(a)

/* stores convert to the unsigned width first: defined for every value (C99 6.3.1.3p2) */
#define WR_ACC_T_I8(a, v) mem_wr8((a), (uint8_t)(v))
#define WR_ACC_T_U8(a, v) mem_wr8((a), (uint8_t)(v))
#define WR_ACC_T_I16(a, v) mem_wr16((a), (uint16_t)(v))
#define WR_ACC_T_U16(a, v) mem_wr16((a), (uint16_t)(v))
#define WR_ACC_T_I32(a, v) mem_wr32((a), (uint32_t)(v))
#define WR_ACC_T_U32(a, v) mem_wr32((a), (uint32_t)(v))
#define WR_ACC_T_FP(a, v) mem_wr32((a), (uint32_t)(v))
#define WR_ACC_T_NP(a, v) mem_wr16((a), (uint16_t)(v))
#define WR_ACC_T_F64(a, v) mem_wr_f64((a), (v))
#define WR_ACC_T_F80(a, v) mem_wr_f80((a), (v))
/* no game code stores a float (FST m32): WR_ACC_T_F32 is deliberately absent */

/* access widths by tag */
#define W_ACC_T_I8 1u
#define W_ACC_T_U8 1u
#define W_ACC_T_I16 2u
#define W_ACC_T_U16 2u
#define W_ACC_T_I32 4u
#define W_ACC_T_U32 4u
#define W_ACC_T_FP 4u
#define W_ACC_T_NP 2u
#define W_ACC_T_F32 4u
#define W_ACC_T_F64 8u
#define W_ACC_T_F80 10u

#define ACC_CAT_(a, b) a##b
#define ACC_CAT(a, b) ACC_CAT_(a, b)
#define ACC_RD(t) ACC_CAT(RD_, t)
#define ACC_WR(t) ACC_CAT(WR_, t)
#define ACC_W(t) ACC_CAT(W_, t)

/* ---- address arithmetic (16-bit effective address, no carry into the selector) ----- */
/* Indexes are taken as uint32_t: a negative int16_t index converts modulo 2^32 (defined), and
 * the product and sum wrap modulo 2^32 before the offset keeps its low 16 bits. */
static inline vptr_t va_ix(vptr_t base, uint32_t i, uint32_t stride, uint32_t disp)
{
    return VM_PTR(VM_SEL(base), (uint32_t)VM_OFF(base) + i * stride + disp);
}

static inline vptr_t va_ix2(vptr_t base, uint32_t i, uint32_t s1, uint32_t j, uint32_t s2,
                            uint32_t disp)
{
    return VM_PTR(VM_SEL(base), (uint32_t)VM_OFF(base) + i * s1 + j * s2 + disp);
}

/* ---- checked address forms ---------------------------------------------------------- */
/* element i (count n) of the object [obj, obj + size), plus disp, accessed with `width` bytes;
 * width 0 admits i = n (one past the end): the address-only form G_IX, and an accessed object
 * (the element, or for g[i].m the member: `w()` in gen/translate.py) that is a structure or an
 * array; an address of a scalar gets its width (verify/round12-R12A.md N3) */
static inline vptr_t acc_ix1(vptr_t obj, uint32_t i, uint32_t stride, uint32_t n, uint32_t disp,
                             uint32_t size, uint32_t width)
{
    vptr_t a = va_ix(obj, i, stride, disp);
#if CIV_CHECKED
    acc_chk_index(a, obj, i, width == 0u ? n + 1u : n, 1u);
    (void)acc_chk(a, obj, size, width);
#else
    (void)n;
    (void)size;
    (void)width;
#endif
    return a;
}

static inline vptr_t acc_ix2(vptr_t obj, uint32_t i, uint32_t s1, uint32_t n1, uint32_t j,
                             uint32_t s2, uint32_t n2, uint32_t disp, uint32_t size, uint32_t width)
{
    vptr_t a = va_ix2(obj, i, s1, j, s2, disp);
#if CIV_CHECKED
    acc_chk_index(a, obj, i, n1, 1u);
    acc_chk_index(a, obj, j, n2, 2u);
    (void)acc_chk(a, obj, size, width);
#else
    (void)n1;
    (void)n2;
    (void)size;
    (void)width;
#endif
    return a;
}

/* three-index global g[i][j][k] (verify/round8-R8D.md G-1): each index against its own
 * dimension, the last one as acc_ix1 does (width 0 admits n3), then the extent; the
 * address is the one va_ix(va_ix2(...), k, s3, 0) gives */
static inline vptr_t acc_ix3(vptr_t obj, uint32_t i, uint32_t s1, uint32_t n1, uint32_t j,
                             uint32_t s2, uint32_t n2, uint32_t k, uint32_t s3, uint32_t n3,
                             uint32_t disp, uint32_t size, uint32_t width)
{
    vptr_t a = va_ix(va_ix2(obj, i, s1, j, s2, disp), k, s3, 0u);
#if CIV_CHECKED
    acc_chk_index(a, obj, i, n1, 1u);
    acc_chk_index(a, obj, j, n2, 2u);
    acc_chk_index(a, obj, k, width == 0u ? n3 + 1u : n3, VM_OOB_INDEX3);
    (void)acc_chk(a, obj, size, width);
#else
    (void)n1;
    (void)n2;
    (void)n3;
    (void)size;
    (void)width;
#endif
    return a;
}

/* member array element k (count mn) of element i (count n) of a one-index object array; width 0
 * (an element that is a structure or an array) admits k = mn, as acc_ix1 does
 * (verify/round9-R9A.md G-2; round11-R11A.md N1, N6) */
static inline vptr_t acc_ix1m(vptr_t obj, uint32_t i, uint32_t stride, uint32_t n, uint32_t moff,
                              uint32_t k, uint32_t mstride, uint32_t mn, uint32_t size,
                              uint32_t width)
{
    vptr_t a = va_ix2(obj, i, stride, k, mstride, moff);
#if CIV_CHECKED
    acc_chk_index(a, obj, i, n, 1u);
    acc_chk_index(a, obj, k, width == 0u ? mn + 1u : mn, 3u);
    (void)acc_chk(a, obj, size, width);
#else
    (void)n;
    (void)mn;
    (void)size;
    (void)width;
#endif
    return a;
}

/* member array element k (count mn) of the structure at p; the object is unknown, so the record
 * is keyed by the member offset (0 for a row of a two-dimensional member array, whose offset is
 * already in p); width 0 (an element that is a structure or an array) admits k = mn */
static inline vptr_t acc_pm(vptr_t p, uint32_t k, uint32_t mstride, uint32_t mn, uint32_t moff,
                            uint32_t width)
{
    vptr_t a = va_ix(p, k, mstride, moff);
#if CIV_CHECKED
    acc_chk_index(a, moff, k, width == 0u ? mn + 1u : mn, 3u);
#else
    (void)mn;
    (void)width;
#endif
    return a;
}

/* a pointer access related by the translator to the object [obj, obj + size) */
static inline vptr_t acc_po(vptr_t a, vptr_t obj, uint32_t size, uint32_t width)
{
#if CIV_CHECKED
    (void)acc_chk(a, obj, size, width);
#else
    (void)obj;
    (void)size;
    (void)width;
#endif
    return a;
}

/* ---- frame objects (array locals, stack-resident under 5.2 item 2(a)) ----------------- */
/* The record key of a frame object: its bp displacement under the pseudo-selector 0xFFFF.  The
 * object's address changes with BP, so the key, not the address, identifies it in the records
 * (one record per statement site, object and kind). */
#define FR_KEY(disp) (0xFFFF0000u | ((uint32_t)(int32_t)(disp) & 0xFFFFu))

/* element i (count n) of the frame array at obj (key FR_KEY of its displacement), plus disp,
 * accessed with `width` bytes; width 0 (the accessed object, the element or for local[i].m the
 * member, is a structure or an array) admits i = n.
 * `what` is VM_OOB_INDEX1 for an array local and VM_OOB_MEMBER for an array member of a
 * structure local.  The element stride covers the access, so the index test is the extent test. */
static inline vptr_t acc_fx1(vptr_t obj, uint32_t key, uint32_t i, uint32_t stride, uint32_t n,
                             uint32_t disp, uint32_t width, uint32_t what)
{
    vptr_t a = va_ix(obj, i, stride, disp);
#if CIV_CHECKED
    acc_chk_index(a, key, i, width == 0u ? n + 1u : n, what);
#else
    (void)key;
    (void)n;
    (void)width;
    (void)what;
#endif
    return a;
}

/* ---- globals ----------------------------------------------------------------------- */
/* scalar global g */
#define G_RD(g) ACC_RD(GT_##g)(VA_##g)
#define G_WR(g, v) ACC_WR(GT_##g)(VA_##g, (v))
/* address of element i of global array g (one past the end allowed) */
#define G_IX(g, i) acc_ix1(VA_##g, (uint32_t)(i), GS_##g, GN_##g, 0u, SZ_##g, 0u)
/* element i of a global array of scalars */
#define G_RDX(g, i) \
    ACC_RD(GE_##g)(acc_ix1(VA_##g, (uint32_t)(i), GS_##g, GN_##g, 0u, SZ_##g, ACC_W(GE_##g)))
#define G_WRX(g, i, v) \
    ACC_WR(GE_##g)(acc_ix1(VA_##g, (uint32_t)(i), GS_##g, GN_##g, 0u, SZ_##g, ACC_W(GE_##g)), (v))
/* element [i][j] of a two-index global array of scalars */
#define G_RDX2(g, i, j) \
    ACC_RD(GE_##g)(acc_ix2(VA_##g, (uint32_t)(i), GS_##g, GN_##g, (uint32_t)(j), GS2_##g, GN2_##g, \
                           0u, SZ_##g, ACC_W(GE_##g)))
#define G_WRX2(g, i, j, v) \
    ACC_WR(GE_##g)(acc_ix2(VA_##g, (uint32_t)(i), GS_##g, GN_##g, (uint32_t)(j), GS2_##g, GN2_##g, \
                           0u, SZ_##g, ACC_W(GE_##g)), (v))

/* member m of element i of a global array g of structures S */
#define GF_RD(g, i, S, m) \
    ACC_RD(FT_##S##_##m)(acc_ix1(VA_##g, (uint32_t)(i), GS_##g, GN_##g, OF_##S##_##m, SZ_##g, \
                                 ACC_W(FT_##S##_##m)))
#define GF_WR(g, i, S, m, v) \
    ACC_WR(FT_##S##_##m)(acc_ix1(VA_##g, (uint32_t)(i), GS_##g, GN_##g, OF_##S##_##m, SZ_##g, \
                                 ACC_W(FT_##S##_##m)), (v))
/* member m of element [i][j] of a two-index global array g of structures S */
#define GF_RD2(g, i, j, S, m) \
    ACC_RD(FT_##S##_##m)(acc_ix2(VA_##g, (uint32_t)(i), GS_##g, GN_##g, (uint32_t)(j), GS2_##g, \
                                 GN2_##g, OF_##S##_##m, SZ_##g, ACC_W(FT_##S##_##m)))
#define GF_WR2(g, i, j, S, m, v) \
    ACC_WR(FT_##S##_##m)(acc_ix2(VA_##g, (uint32_t)(i), GS_##g, GN_##g, (uint32_t)(j), GS2_##g, \
                                 GN2_##g, OF_##S##_##m, SZ_##g, ACC_W(FT_##S##_##m)), (v))
/* element k of array member m of element i of a global array g of structures S */
#define GF_RDX(g, i, S, m, k) \
    ACC_RD(FE_##S##_##m)(acc_ix1m(VA_##g, (uint32_t)(i), GS_##g, GN_##g, OF_##S##_##m, (uint32_t)(k), \
                                  FS_##S##_##m, FN_##S##_##m, SZ_##g, ACC_W(FE_##S##_##m)))
#define GF_WRX(g, i, S, m, k, v) \
    ACC_WR(FE_##S##_##m)(acc_ix1m(VA_##g, (uint32_t)(i), GS_##g, GN_##g, OF_##S##_##m, (uint32_t)(k), \
                                  FS_##S##_##m, FN_##S##_##m, SZ_##g, ACC_W(FE_##S##_##m)), (v))

/* ---- structures through a far pointer p --------------------------------------------- */
#define F_RD(S, m, p) ACC_RD(FT_##S##_##m)(fp_add((p), OF_##S##_##m))
#define F_WR(S, m, p, v) ACC_WR(FT_##S##_##m)(fp_add((p), OF_##S##_##m), (v))
/* element k of array member m of the structure at p (the member index is checked) */
#define F_AX(S, m, p, k) acc_pm((p), (uint32_t)(k), FS_##S##_##m, FN_##S##_##m, OF_##S##_##m, FS_##S##_##m)
#define F_RDX(S, m, p, k) ACC_RD(FE_##S##_##m)(F_AX(S, m, p, k))
#define F_WRX(S, m, p, k, v) ACC_WR(FE_##S##_##m)(F_AX(S, m, p, k), (v))
/* member m of the structure at p, where the translator relates p to global object g */
#define F_RDO(S, m, p, g) \
    ACC_RD(FT_##S##_##m)(acc_po(fp_add((p), OF_##S##_##m), VA_##g, SZ_##g, ACC_W(FT_##S##_##m)))
#define F_WRO(S, m, p, g, v) \
    ACC_WR(FT_##S##_##m)(acc_po(fp_add((p), OF_##S##_##m), VA_##g, SZ_##g, ACC_W(FT_##S##_##m)), (v))

#endif /* CIV_ACC_H */
