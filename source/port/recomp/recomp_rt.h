/*
 * recomp_rt.h - the machine of the recompiled run-time segment (recomp_1000.c): flags, arithmetic and
 * string instructions on the emulated registers.  Portable C.
 */
#ifndef CIV_RECOMP_RT_H
#define CIV_RECOMP_RT_H

#include "recomp.h"
#include "rt_int.h"

#if defined(__GNUC__) || defined(__clang__)
#define M_UNUSED __attribute__((unused))
#else
#define M_UNUSED
#endif

/* carry, zero, sign, overflow, direction: 0 or 1 */
static struct { uint32_t c, z, s, o, d; } F;

#define M_MASK(w) ((w) == 8u ? 0xFFu : 0xFFFFu)
#define M_FN static inline M_UNUSED

M_FN void m_lo(uint16_t *r, uint32_t v)
{
    *r = (uint16_t)((*r & 0xFF00u) | (v & 0xFFu));
}

M_FN void m_hi(uint16_t *r, uint32_t v)
{
    *r = (uint16_t)((*r & 0x00FFu) | ((v & 0xFFu) << 8));
}

M_FN uint32_t m_zs(uint32_t r, uint32_t w)
{
    r &= M_MASK(w);
    F.z = r == 0u;
    F.s = (r >> (w - 1u)) & 1u;
    return r;
}

M_FN uint32_t m_addc(uint32_t a, uint32_t b, uint32_t c, uint32_t w)
{
    uint32_t r = a + b + c;
    F.c = (r >> w) & 1u;
    F.o = (((a ^ r) & (b ^ r)) >> (w - 1u)) & 1u;
    return m_zs(r, w);
}

M_FN uint32_t m_subc(uint32_t a, uint32_t b, uint32_t c, uint32_t w)
{
    uint32_t r = a - b - c;
    F.c = (r >> w) & 1u;
    F.o = (((a ^ b) & (a ^ r)) >> (w - 1u)) & 1u;
    return m_zs(r, w);
}

M_FN uint32_t m_add(uint32_t a, uint32_t b, uint32_t w) { return m_addc(a, b, 0u, w); }
M_FN uint32_t m_adc(uint32_t a, uint32_t b, uint32_t w) { return m_addc(a, b, F.c, w); }
M_FN uint32_t m_sub(uint32_t a, uint32_t b, uint32_t w) { return m_subc(a, b, 0u, w); }
M_FN uint32_t m_sbb(uint32_t a, uint32_t b, uint32_t w) { return m_subc(a, b, F.c, w); }

M_FN uint32_t m_and(uint32_t a, uint32_t b, uint32_t w) { F.c = F.o = 0u; return m_zs(a & b, w); }
M_FN uint32_t m_or(uint32_t a, uint32_t b, uint32_t w) { F.c = F.o = 0u; return m_zs(a | b, w); }
M_FN uint32_t m_xor(uint32_t a, uint32_t b, uint32_t w) { F.c = F.o = 0u; return m_zs(a ^ b, w); }

M_FN uint32_t m_inc(uint32_t a, uint32_t w)
{
    uint32_t c = F.c, r = m_addc(a, 1u, 0u, w);
    F.c = c;
    return r;
}

M_FN uint32_t m_dec(uint32_t a, uint32_t w)
{
    uint32_t c = F.c, r = m_subc(a, 1u, 0u, w);
    F.c = c;
    return r;
}

/* shifts: the count's low 5 bits; a count of 0 leaves the flags; O as for a count of 1 */
M_FN uint32_t m_shl(uint32_t a, uint32_t n, uint32_t w)
{
    n &= 31u;
    if (n == 0u) {
        return a;
    }
    F.c = n <= w ? (a >> (w - n)) & 1u : 0u;
    a = n < w ? a << n : 0u;
    F.o = ((a >> (w - 1u)) & 1u) ^ F.c;
    return m_zs(a, w);
}

M_FN uint32_t m_shr(uint32_t a, uint32_t n, uint32_t w)
{
    n &= 31u;
    if (n == 0u) {
        return a;
    }
    F.o = (a >> (w - 1u)) & 1u;
    F.c = (a >> (n - 1u)) & 1u;
    return m_zs(a >> n, w);
}

M_FN uint32_t m_sar(uint32_t a, uint32_t n, uint32_t w)
{
    n &= 31u;
    if (n == 0u) {
        return a;
    }
    if (((a >> (w - 1u)) & 1u) != 0u) {
        a |= ~M_MASK(w);
    }
    F.o = 0u;
    F.c = (rc_sar(vm_s32(a), n - 1u)) & 1u;
    return m_zs(rc_sar(vm_s32(a), n), w);
}

M_FN uint32_t m_rcl(uint32_t a, uint32_t n, uint32_t w)
{
    for (n &= 31u; n != 0u; n--) {
        a = (a << 1) | F.c;
        F.c = (a >> w) & 1u;
        a &= M_MASK(w);
    }
    return a;
}

M_FN uint32_t m_rcr(uint32_t a, uint32_t n, uint32_t w)
{
    for (n &= 31u; n != 0u; n--) {
        uint32_t c = a & 1u;
        a = (a >> 1) | (F.c << (w - 1u));
        F.c = c;
    }
    return a;
}

M_FN void m_mul16(uint32_t b)
{
    uint32_t r = (uint32_t)cpu.ax * b;
    cpu.ax = (uint16_t)(r & 0xFFFFu);
    cpu.dx = (uint16_t)(r >> 16);
    F.c = F.o = cpu.dx != 0u;
}

M_FN void m_mul8(uint32_t b)
{
    cpu.ax = (uint16_t)((cpu.ax & 0xFFu) * b);
    F.c = F.o = cpu.ax > 0xFFu;
}

M_FN void m_imul16(uint32_t b)
{
    uint32_t r = (uint32_t)((int32_t)vm_s16(cpu.ax) * (int32_t)vm_s16(b));
    cpu.ax = (uint16_t)(r & 0xFFFFu);
    cpu.dx = (uint16_t)(r >> 16);
    F.c = F.o = cpu.dx != ((cpu.ax & 0x8000u) != 0u ? 0xFFFFu : 0u);
}

M_FN void m_div16(uint32_t d)
{
    uint16_t m = 0u;
    uint16_t q = cx_div16(((uint32_t)cpu.dx << 16) | cpu.ax, (uint16_t)d, &m);
    cpu.ax = q;
    cpu.dx = m;
}

M_FN void m_idiv16(uint32_t d)
{
    int16_t m = 0;
    int16_t q = cx_idiv16(vm_s32(((uint32_t)cpu.dx << 16) | cpu.ax), vm_s16(d), &m);
    cpu.ax = (uint16_t)q;
    cpu.dx = (uint16_t)m;
}

M_FN void m_div8(uint32_t d)
{
    uint8_t m = 0u;
    uint8_t q = cx_div8(cpu.ax, (uint8_t)d, &m);
    cpu.ax = (uint16_t)(q | ((uint32_t)m << 8));
}

M_FN void m_aam(uint32_t base)
{
    uint32_t v = cpu.ax & 0xFFu;
    cpu.ax = (uint16_t)(((v / base) << 8) | (v % base));
    (void)m_zs(cpu.ax, 8u);
}

/* daa: only its use after `add al, 90h` and `adc al, 40h` (a nibble to its hexadecimal digit) */
M_FN void m_daa(uint32_t aux)
{
    uint32_t al = cpu.ax & 0xFFu, old = al, c = F.c;
    F.c = 0u;
    if ((al & 0xFu) > 9u || aux != 0u) {
        al += 6u;
        F.c = c | (al >> 8);
        al &= 0xFFu;
    }
    if (old > 0x99u || c != 0u) {
        al = (al + 0x60u) & 0xFFu;
        F.c = 1u;
    }
    m_lo(&cpu.ax, m_zs(al, 8u));
}

/* string instructions of n bytes; rep: 0 once, 1 rep/repe, 2 repne; seg: the source's segment */
M_FN uint16_t m_step(uint16_t r, uint32_t n)
{
    return (uint16_t)(F.d != 0u ? r - n : r + n);
}

M_FN uint32_t m_get(vptr_t p, uint32_t n)
{
    return n == 1u ? mem_rd8(p) : mem_rd16(p);
}

M_FN void m_put(vptr_t p, uint32_t n, uint32_t v)
{
    if (n == 1u) {
        mem_wr8(p, (uint8_t)(v & 0xFFu));
    } else {
        mem_wr16(p, (uint16_t)v);
    }
}

M_FN void m_movs(uint16_t seg, uint32_t n, int rep)
{
    while (rep == 0 || cpu.cx != 0u) {
        m_put(VM_PTR(cpu.es, cpu.di), n, m_get(VM_PTR(seg, cpu.si), n));
        cpu.si = m_step(cpu.si, n);
        cpu.di = m_step(cpu.di, n);
        if (rep == 0) {
            break;
        }
        cpu.cx = (uint16_t)(cpu.cx - 1u);
    }
}

M_FN void m_stos(uint32_t n, int rep)
{
    while (rep == 0 || cpu.cx != 0u) {
        m_put(VM_PTR(cpu.es, cpu.di), n, cpu.ax);
        cpu.di = m_step(cpu.di, n);
        if (rep == 0) {
            break;
        }
        cpu.cx = (uint16_t)(cpu.cx - 1u);
    }
}

M_FN void m_lods(uint16_t seg, uint32_t n, int rep)
{
    uint32_t v = m_get(VM_PTR(seg, cpu.si), n);
    (void)rep;
    if (n == 1u) {
        m_lo(&cpu.ax, v);
    } else {
        cpu.ax = (uint16_t)v;
    }
    cpu.si = m_step(cpu.si, n);
}

M_FN void m_scas(uint32_t n, int rep)
{
    while (rep == 0 || cpu.cx != 0u) {
        (void)m_sub(cpu.ax & M_MASK(8u * n), m_get(VM_PTR(cpu.es, cpu.di), n), 8u * n);
        cpu.di = m_step(cpu.di, n);
        if (rep == 0) {
            break;
        }
        cpu.cx = (uint16_t)(cpu.cx - 1u);
        if ((F.z != 0u) == (rep == 2)) {
            break;
        }
    }
}

M_FN void m_cmps(uint16_t seg, uint32_t n, int rep)
{
    while (rep == 0 || cpu.cx != 0u) {
        uint32_t a = m_get(VM_PTR(seg, cpu.si), n);
        (void)m_sub(a, m_get(VM_PTR(cpu.es, cpu.di), n), 8u * n);
        cpu.si = m_step(cpu.si, n);
        cpu.di = m_step(cpu.di, n);
        if (rep == 0) {
            break;
        }
        cpu.cx = (uint16_t)(cpu.cx - 1u);
        if ((F.z != 0u) == (rep == 2)) {
            break;
        }
    }
}

/* rt_port.c: imports that civ64 replaces, interrupts besides INT 21h, the check of SP after an entry */
void rc_import_KERNEL_91(uint32_t ra);    /* InitTask */
void rc_import_KERNEL_30(uint32_t ra);    /* WaitEvent */
void rc_import_KERNEL_95(uint32_t ra);    /* LoadLibrary */
void rc_import_USER_5(uint32_t ra);       /* InitApp */
void rc_import_WIN87EM_1(uint32_t ra);    /* __fpMath */
void rc_int(uint32_t n, uint32_t at);
void rc_check_sp(uint16_t sp, uint32_t fn);
void rc_x87(uint32_t fn);

#endif
