/*
 * dosc.h - the real-mode machine that the C made by recomp/x86_16.py runs on: registers, flags, a megabyte of memory and
 * one hook for everything outside the recompiled routines.  Written for civ64; it holds nothing of any program.
 *
 * The flags are kept as the 8086 computes them, apart from the auxiliary carry and the parity, which no recompiled
 * routine reads.  Portable C.
 */
#ifndef CIV_DOSC_H
#define CIV_DOSC_H
#include <stdint.h>
#include <string.h>

#define DOSC_MEM 0x100000u
enum { DOSC_DONE = 0, DOSC_WAIT = 1, DOSC_STOP = 2, DOSC_LOST = -1 };
/* the return address of the routine entered by dosc_enter: its offset ends the run (a near return leaves cs) */
#define DOSC_END_CS 0xFFFFu
#define DOSC_END_IP 0xFFFFu
/* hook kinds: a far or near call (value: segment << 16 | offset), an interrupt, a probe, a port write or read,
 * a store that goes to the glue (value: segment << 16 | offset) */
enum { DOSC_FAR = 1, DOSC_NEAR, DOSC_INT, DOSC_PROBE, DOSC_OUT, DOSC_IN, DOSC_PLOT };

typedef struct DosCpu DosCpu;
/* Called with cs:ip behind the instruction.  A called routine ends with dosc_ret.  Non-zero: stop (DOSC_WAIT). */
typedef int (*DosHook)(DosCpu *c, int kind, uint32_t value);
struct DosCpu {
    uint16_t ax, bx, cx, dx, si, di, bp, sp, ds, es, ss, cs, ip;
    uint8_t cf, zf, sf, of, df;
    uint8_t *mem;                       /* DOSC_MEM bytes */
    DosHook hook;
    void *ctx;
    uint16_t port, data;                /* DOSC_OUT, DOSC_IN: the port and its value; size in bytes */
                                        /* DOSC_PLOT: the store's opcode and the byte */
    uint8_t psize;
    /* writes to the segments from vseg up to vend go to `video` when it is set (1: done, 0: memory too) */
    uint16_t vseg, vend;
    int (*video)(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v);
    uint32_t lost;                      /* an address that has no recompiled code */
    uint16_t hax, hbx, hcx, hdx, hsi, hdi;      /* the upper halves of the 80386's registers */
};

static inline uint32_t dosc_at(uint32_t seg, uint32_t off)
{
    return ((seg & 0xFFFFu) << 16) | (off & 0xFFFFu);
}

static inline uint32_t dosc_lin(uint16_t seg, uint16_t off)
{
    return (((uint32_t)seg << 4) + off) & (DOSC_MEM - 1u);
}

/* DOSC_OWN_MEMORY: the glue defines how bytes and words are read and written (a protected-mode program's selectors) */
static inline uint32_t dosc_r8(const DosCpu *c, uint16_t seg, uint16_t off);
static inline void dosc_w8(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v);
#ifndef DOSC_OWN_MEMORY
static inline uint32_t dosc_r8(const DosCpu *c, uint16_t seg, uint16_t off)
{
    return c->mem[dosc_lin(seg, off)];
}
#endif

static inline uint32_t dosc_r16(const DosCpu *c, uint16_t seg, uint16_t off);
static inline void dosc_w16(DosCpu *c, uint16_t seg, uint16_t off, uint16_t v);
#ifndef DOSC_OWN_MEMORY
static inline uint32_t dosc_r16(const DosCpu *c, uint16_t seg, uint16_t off)
{
    return dosc_r8(c, seg, off) | (dosc_r8(c, seg, (uint16_t)(off + 1u)) << 8);
}
#endif

#ifndef DOSC_OWN_MEMORY
static inline void dosc_w8(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v)
{
    if (c->video != NULL && seg >= c->vseg && seg < c->vend && c->video(c, seg, off, v) != 0) {
        return;
    }
    c->mem[dosc_lin(seg, off)] = v;
}
#endif

#ifndef DOSC_OWN_MEMORY
static inline void dosc_w16(DosCpu *c, uint16_t seg, uint16_t off, uint16_t v)
{
    dosc_w8(c, seg, off, (uint8_t)v);
    dosc_w8(c, seg, (uint16_t)(off + 1u), (uint8_t)(v >> 8));
}
#endif

static inline void dosc_push(DosCpu *c, uint16_t v)
{
    c->sp = (uint16_t)(c->sp - 2u);
    dosc_w16(c, c->ss, c->sp, v);
}

static inline uint16_t dosc_pop(DosCpu *c)
{
    uint16_t v = (uint16_t)dosc_r16(c, c->ss, c->sp);
    c->sp = (uint16_t)(c->sp + 2u);
    return v;
}

static inline uint16_t dosc_flags(const DosCpu *c)
{
    return (uint16_t)(0xF202u | c->cf | (c->zf << 6) | (c->sf << 7) | (c->df << 10) | (c->of << 11));
}

static inline void dosc_set_flags(DosCpu *c, uint16_t f)
{
    c->cf = (uint8_t)(f & 1u);
    c->zf = (uint8_t)((f >> 6) & 1u);
    c->sf = (uint8_t)((f >> 7) & 1u);
    c->df = (uint8_t)((f >> 10) & 1u);
    c->of = (uint8_t)((f >> 11) & 1u);
}

/* ---- for the glue ---------------------------------------------------------------------------------------------- */
/* the routine at seg:off, its arguments pushed before: the next run starts there and ends with DOSC_DONE */
static inline void dosc_enter(DosCpu *c, uint16_t seg, uint16_t off, int far_)
{
    if (far_) {
        dosc_push(c, DOSC_END_CS);
    }
    dosc_push(c, DOSC_END_IP);
    c->cs = seg;
    c->ip = off;
}

/* in a hook of a call: word argument i of a C routine (the first is 0); far calls have two words above it */
static inline uint16_t dosc_arg(const DosCpu *c, int kind, unsigned i)
{
    return (uint16_t)dosc_r16(c, c->ss, (uint16_t)(c->sp + (kind == DOSC_FAR ? 4u : 2u) + 2u * i));
}

/* in a hook of a call: the routine returns, `pop` bytes of arguments with it (0 for cdecl) */
static inline void dosc_ret(DosCpu *c, int kind, unsigned pop)
{
    c->sp = (uint16_t)(c->sp + (kind == DOSC_FAR ? 4u : 2u) + pop);
}

/* in a hook of DOSC_INT: the machine's own handler of interrupt n, as its vector table says (a divide error's pushed
 * address is the division's own) */
static inline void dosc_vector(DosCpu *c, unsigned n)
{
    dosc_push(c, dosc_flags(c));
    dosc_push(c, c->cs);
    dosc_push(c, c->ip);
    c->ip = (uint16_t)dosc_r16(c, 0u, (uint16_t)(4u * n));
    c->cs = (uint16_t)dosc_r16(c, 0u, (uint16_t)(4u * n + 2u));
}

static inline int dosc_lost(DosCpu *c)
{
    c->lost = dosc_at(c->cs, c->ip);
    return DOSC_LOST;
}

static inline int dosc_out(DosCpu *c, uint16_t port, uint16_t v, uint8_t size)
{
    c->port = port;
    c->data = v;
    c->psize = size;
    return c->hook(c, DOSC_OUT, port);
}

static inline int dosc_in(DosCpu *c, uint16_t port, uint8_t size)
{
    int r;
    c->port = port;
    c->data = 0u;
    c->psize = size;
    r = c->hook(c, DOSC_IN, port);
    c->ax = size == 1u ? (uint16_t)((c->ax & 0xFF00u) | (c->data & 0xFFu)) : c->data;
    return r;
}

/* ---- arithmetic -------------------------------------------------------------------------------------------------- */
#define DOSC_ALU(W, TOP, MASK)                                                                                      \
    static inline uint32_t dosc_zs##W(DosCpu *c, uint32_t r)                                                        \
    {                                                                                                               \
        r &= MASK;                                                                                                  \
        c->zf = (uint8_t)(r == 0u);                                                                                 \
        c->sf = (uint8_t)((r & TOP) != 0u);                                                                         \
        return r;                                                                                                   \
    }                                                                                                               \
    static inline uint32_t dosc_plus##W(DosCpu *c, uint32_t a, uint32_t b, uint32_t k)                              \
    {                                                                                                               \
        uint32_t r = a + b + k;                                                                                     \
        c->cf = (uint8_t)(r > MASK);                                                                                \
        c->of = (uint8_t)((~(a ^ b) & (a ^ r) & TOP) != 0u);                                                        \
        return dosc_zs##W(c, r);                                                                                    \
    }                                                                                                               \
    static inline uint32_t dosc_less##W(DosCpu *c, uint32_t a, uint32_t b, uint32_t k)                              \
    {                                                                                                               \
        uint32_t r = a - b - k;                                                                                     \
        c->cf = (uint8_t)(a < b + k);                                                                               \
        c->of = (uint8_t)(((a ^ b) & (a ^ r) & TOP) != 0u);                                                         \
        return dosc_zs##W(c, r);                                                                                    \
    }                                                                                                               \
    static inline uint32_t dosc_add##W(DosCpu *c, uint32_t a, uint32_t b) { return dosc_plus##W(c, a, b, 0u); }     \
    static inline uint32_t dosc_adc##W(DosCpu *c, uint32_t a, uint32_t b) { return dosc_plus##W(c, a, b, c->cf); }  \
    static inline uint32_t dosc_sub##W(DosCpu *c, uint32_t a, uint32_t b) { return dosc_less##W(c, a, b, 0u); }     \
    static inline uint32_t dosc_sbb##W(DosCpu *c, uint32_t a, uint32_t b) { return dosc_less##W(c, a, b, c->cf); }  \
    static inline uint32_t dosc_neg##W(DosCpu *c, uint32_t a) { return dosc_less##W(c, 0u, a, 0u); }                \
    static inline uint32_t dosc_inc##W(DosCpu *c, uint32_t a)                                                       \
    {                                                                                                               \
        uint8_t k = c->cf;                                                                                          \
        uint32_t r = dosc_plus##W(c, a, 1u, 0u);                                                                    \
        c->cf = k;                                                                                                  \
        return r;                                                                                                   \
    }                                                                                                               \
    static inline uint32_t dosc_dec##W(DosCpu *c, uint32_t a)                                                       \
    {                                                                                                               \
        uint8_t k = c->cf;                                                                                          \
        uint32_t r = dosc_less##W(c, a, 1u, 0u);                                                                    \
        c->cf = k;                                                                                                  \
        return r;                                                                                                   \
    }                                                                                                               \
    static inline uint32_t dosc_logic##W(DosCpu *c, uint32_t r)                                                     \
    {                                                                                                               \
        c->cf = 0u;                                                                                                 \
        c->of = 0u;                                                                                                 \
        return dosc_zs##W(c, r);                                                                                    \
    }                                                                                                               \
    static inline uint32_t dosc_and##W(DosCpu *c, uint32_t a, uint32_t b) { return dosc_logic##W(c, a & b); }       \
    static inline uint32_t dosc_or##W(DosCpu *c, uint32_t a, uint32_t b) { return dosc_logic##W(c, a | b); }        \
    static inline uint32_t dosc_xor##W(DosCpu *c, uint32_t a, uint32_t b) { return dosc_logic##W(c, a ^ b); }       \
    static inline uint32_t dosc_shl##W(DosCpu *c, uint32_t a, uint32_t n)                                           \
    {                                                                                                               \
        uint32_t i;                                                                                                 \
        n &= 31u;                                                                                                   \
        for (i = 0u; i < n; i++) {                                                                                  \
            c->cf = (uint8_t)((a & TOP) != 0u);                                                                     \
            a = (a << 1) & MASK;                                                                                    \
            c->of = (uint8_t)(c->cf != ((a & TOP) != 0u));                                                          \
        }                                                                                                           \
        return n != 0u ? dosc_zs##W(c, a) : a;                                                                      \
    }                                                                                                               \
    static inline uint32_t dosc_shr##W(DosCpu *c, uint32_t a, uint32_t n)                                           \
    {                                                                                                               \
        uint32_t i;                                                                                                 \
        n &= 31u;                                                                                                   \
        for (i = 0u; i < n; i++) {                                                                                  \
            c->of = (uint8_t)((a & TOP) != 0u);                                                                     \
            c->cf = (uint8_t)(a & 1u);                                                                              \
            a >>= 1;                                                                                                \
        }                                                                                                           \
        return n != 0u ? dosc_zs##W(c, a) : a;                                                                      \
    }                                                                                                               \
    static inline uint32_t dosc_sar##W(DosCpu *c, uint32_t a, uint32_t n)                                           \
    {                                                                                                               \
        uint32_t i;                                                                                                 \
        n &= 31u;                                                                                                   \
        for (i = 0u; i < n; i++) {                                                                                  \
            c->of = 0u;                                                                                             \
            c->cf = (uint8_t)(a & 1u);                                                                              \
            a = (a >> 1) | (a & TOP);                                                                               \
        }                                                                                                           \
        return n != 0u ? dosc_zs##W(c, a) : a;                                                                      \
    }                                                                                                               \
    static inline uint32_t dosc_rol##W(DosCpu *c, uint32_t a, uint32_t n)                                           \
    {                                                                                                               \
        uint32_t i;                                                                                                 \
        for (i = 0u; i < (n & 31u); i++) {                                                                          \
            c->cf = (uint8_t)((a & TOP) != 0u);                                                                     \
            a = ((a << 1) | c->cf) & MASK;                                                                          \
            c->of = (uint8_t)(c->cf != ((a & TOP) != 0u));                                                          \
        }                                                                                                           \
        return a;                                                                                                   \
    }                                                                                                               \
    static inline uint32_t dosc_ror##W(DosCpu *c, uint32_t a, uint32_t n)                                           \
    {                                                                                                               \
        uint32_t i;                                                                                                 \
        for (i = 0u; i < (n & 31u); i++) {                                                                          \
            uint32_t was = a & TOP;                                                                                 \
            c->cf = (uint8_t)(a & 1u);                                                                              \
            a = (a >> 1) | (c->cf != 0u ? TOP : 0u);                                                                \
            c->of = (uint8_t)((a & TOP) != was);                                                                    \
        }                                                                                                           \
        return a;                                                                                                   \
    }                                                                                                               \
    static inline uint32_t dosc_rcl##W(DosCpu *c, uint32_t a, uint32_t n)                                           \
    {                                                                                                               \
        uint32_t i;                                                                                                 \
        for (i = 0u; i < (n & 31u); i++) {                                                                          \
            uint8_t top = (uint8_t)((a & TOP) != 0u);                                                               \
            a = ((a << 1) | c->cf) & MASK;                                                                          \
            c->cf = top;                                                                                            \
            c->of = (uint8_t)(c->cf != ((a & TOP) != 0u));                                                          \
        }                                                                                                           \
        return a;                                                                                                   \
    }                                                                                                               \
    static inline uint32_t dosc_rcr##W(DosCpu *c, uint32_t a, uint32_t n)                                           \
    {                                                                                                               \
        uint32_t i;                                                                                                 \
        for (i = 0u; i < (n & 31u); i++) {                                                                          \
            uint32_t was = a & TOP;                                                                                 \
            uint8_t low = (uint8_t)(a & 1u);                                                                        \
            a = (a >> 1) | (c->cf != 0u ? TOP : 0u);                                                                \
            c->cf = low;                                                                                            \
            c->of = (uint8_t)((a & TOP) != was);                                                                    \
        }                                                                                                           \
        return a;                                                                                                   \
    }
DOSC_ALU(8, 0x80u, 0xFFu)
DOSC_ALU(16, 0x8000u, 0xFFFFu)
#undef DOSC_ALU

static inline int32_t dosc_s16(uint32_t v)
{
    return (int32_t)((v & 0xFFFFu) ^ 0x8000u) - 0x8000;
}

static inline int32_t dosc_s8(uint32_t v)
{
    return (int32_t)((v & 0xFFu) ^ 0x80u) - 0x80;
}

static inline void dosc_mul8(DosCpu *c, uint32_t v)
{
    c->ax = (uint16_t)((c->ax & 0xFFu) * v);
    c->cf = c->of = (uint8_t)((c->ax >> 8) != 0u);
}

static inline void dosc_mul16(DosCpu *c, uint32_t v)
{
    uint32_t r = (uint32_t)c->ax * v;
    c->ax = (uint16_t)r;
    c->dx = (uint16_t)(r >> 16);
    c->cf = c->of = (uint8_t)(c->dx != 0u);
}

static inline void dosc_imul8(DosCpu *c, uint32_t v)
{
    int32_t r = dosc_s8(c->ax) * dosc_s8(v);
    c->ax = (uint16_t)(uint32_t)r;
    c->cf = c->of = (uint8_t)(r != dosc_s8((uint32_t)r));
}

static inline void dosc_imul16(DosCpu *c, uint32_t v)
{
    int32_t r = dosc_s16(c->ax) * dosc_s16(v);
    c->ax = (uint16_t)(uint32_t)r;
    c->dx = (uint16_t)((uint32_t)r >> 16);
    c->cf = c->of = (uint8_t)(r != dosc_s16((uint32_t)r));
}

static inline uint32_t dosc_imul_to(DosCpu *c, uint32_t a, uint32_t b)
{
    int32_t r = dosc_s16(a) * dosc_s16(b);
    c->cf = c->of = (uint8_t)(r != dosc_s16((uint32_t)r));
    return (uint32_t)r & 0xFFFFu;
}

/* the divisions: 1 when the quotient does not fit (the divide error, INT 0), the registers unchanged */
static inline int dosc_div8(DosCpu *c, uint32_t v)
{
    uint32_t n = c->ax;
    if (v == 0u || n / v > 0xFFu) {
        return 1;
    }
    c->ax = (uint16_t)((n / v) | ((n % v) << 8));
    return 0;
}

static inline int dosc_div16(DosCpu *c, uint32_t v)
{
    uint32_t n = ((uint32_t)c->dx << 16) | c->ax;
    if (v == 0u || n / v > 0xFFFFu) {
        return 1;
    }
    c->ax = (uint16_t)(n / v);
    c->dx = (uint16_t)(n % v);
    return 0;
}

static inline int dosc_idiv8(DosCpu *c, uint32_t v)
{
    int32_t n = dosc_s16(c->ax);
    int32_t d = dosc_s8(v);
    if (d == 0 || n / d > 127 || n / d < -128) {
        return 1;
    }
    c->ax = (uint16_t)(((uint32_t)(n / d) & 0xFFu) | (((uint32_t)(n % d) & 0xFFu) << 8));
    return 0;
}

static inline int dosc_idiv16(DosCpu *c, uint32_t v)
{
    int64_t n = (int64_t)dosc_s16(c->dx) * 65536 + c->ax;
    int64_t d = dosc_s16(v);
    if (d == 0 || n / d > 32767 || n / d < -32768) {
        return 1;
    }
    c->ax = (uint16_t)(uint64_t)(n / d);
    c->dx = (uint16_t)(uint64_t)(n % d);
    return 0;
}

/* ---- the 80386's 32-bit operands ---------------------------------------------------------------------------------- */
static inline uint32_t dosc_r32(const DosCpu *c, uint16_t seg, uint16_t off)
{
    return dosc_r16(c, seg, off) | (dosc_r16(c, seg, (uint16_t)(off + 2u)) << 16);
}

static inline void dosc_w32(DosCpu *c, uint16_t seg, uint16_t off, uint32_t v)
{
    dosc_w16(c, seg, off, (uint16_t)v);
    dosc_w16(c, seg, (uint16_t)(off + 2u), (uint16_t)(v >> 16));
}

static inline void dosc_set32(uint16_t *low, uint16_t *high, uint32_t v)
{
    *low = (uint16_t)v;
    *high = (uint16_t)(v >> 16);
}

static inline void dosc_push32(DosCpu *c, uint32_t v)
{
    dosc_push(c, (uint16_t)(v >> 16));
    dosc_push(c, (uint16_t)v);
}

static inline uint32_t dosc_pop32(DosCpu *c)
{
    uint32_t v = dosc_pop(c);
    return v | ((uint32_t)dosc_pop(c) << 16);
}

static inline int32_t dosc_s32(uint32_t v)
{
    return v < 0x80000000u ? (int32_t)v : -(int32_t)(~v) - 1;
}

static inline uint32_t dosc_zs32(DosCpu *c, uint32_t r)
{
    c->zf = (uint8_t)(r == 0u);
    c->sf = (uint8_t)(r >> 31);
    return r;
}

static inline uint32_t dosc_plus32(DosCpu *c, uint32_t a, uint32_t b, uint32_t k)
{
    uint32_t r = a + b + k;
    c->cf = (uint8_t)((((uint64_t)a + b + k) >> 32) != 0u);
    c->of = (uint8_t)((~(a ^ b) & (a ^ r)) >> 31);
    return dosc_zs32(c, r);
}

static inline uint32_t dosc_less32(DosCpu *c, uint32_t a, uint32_t b, uint32_t k)
{
    uint32_t r = a - b - k;
    c->cf = (uint8_t)((uint64_t)a < (uint64_t)b + k);
    c->of = (uint8_t)(((a ^ b) & (a ^ r)) >> 31);
    return dosc_zs32(c, r);
}

static inline uint32_t dosc_logic32(DosCpu *c, uint32_t r)
{
    c->cf = 0u;
    c->of = 0u;
    return dosc_zs32(c, r);
}

static inline uint32_t dosc_add32(DosCpu *c, uint32_t a, uint32_t b) { return dosc_plus32(c, a, b, 0u); }
static inline uint32_t dosc_adc32(DosCpu *c, uint32_t a, uint32_t b) { return dosc_plus32(c, a, b, c->cf); }
static inline uint32_t dosc_sub32(DosCpu *c, uint32_t a, uint32_t b) { return dosc_less32(c, a, b, 0u); }
static inline uint32_t dosc_sbb32(DosCpu *c, uint32_t a, uint32_t b) { return dosc_less32(c, a, b, c->cf); }
static inline uint32_t dosc_neg32(DosCpu *c, uint32_t a) { return dosc_less32(c, 0u, a, 0u); }
static inline uint32_t dosc_and32(DosCpu *c, uint32_t a, uint32_t b) { return dosc_logic32(c, a & b); }
static inline uint32_t dosc_or32(DosCpu *c, uint32_t a, uint32_t b) { return dosc_logic32(c, a | b); }
static inline uint32_t dosc_xor32(DosCpu *c, uint32_t a, uint32_t b) { return dosc_logic32(c, a ^ b); }

static inline uint32_t dosc_inc32(DosCpu *c, uint32_t a)
{
    c->of = (uint8_t)(a == 0x7FFFFFFFu);
    return dosc_zs32(c, a + 1u);
}

static inline uint32_t dosc_dec32(DosCpu *c, uint32_t a)
{
    c->of = (uint8_t)(a == 0x80000000u);
    return dosc_zs32(c, a - 1u);
}

/* the overflow flag of a shift by more than one is not defined; here it is that of the last step */
static inline uint32_t dosc_shl32(DosCpu *c, uint32_t a, uint32_t n)
{
    n &= 31u;
    if (n == 0u) {
        return a;
    }
    c->cf = (uint8_t)((a >> (32u - n)) & 1u);
    a <<= n;
    c->of = (uint8_t)(c->cf ^ (a >> 31));
    return dosc_zs32(c, a);
}

static inline uint32_t dosc_shr32(DosCpu *c, uint32_t a, uint32_t n)
{
    n &= 31u;
    if (n == 0u) {
        return a;
    }
    c->cf = (uint8_t)((a >> (n - 1u)) & 1u);
    c->of = (uint8_t)(n == 1u ? a >> 31 : 0u);
    return dosc_zs32(c, a >> n);
}

static inline uint32_t dosc_sar32(DosCpu *c, uint32_t a, uint32_t n)
{
    n &= 31u;
    if (n == 0u) {
        return a;
    }
    c->cf = (uint8_t)((a >> (n - 1u)) & 1u);
    c->of = 0u;
    return dosc_zs32(c, (a >> n) | ((a >> 31) != 0u ? ~(0xFFFFFFFFu >> n) : 0u));
}

/* SHLD with 32-bit operands */
static inline uint32_t dosc_shld32(DosCpu *c, uint32_t a, uint32_t b, uint32_t n)
{
    uint32_t r;
    n &= 31u;
    if (n == 0u) {
        return a;
    }
    r = (a << n) | (b >> (32u - n));
    c->cf = (uint8_t)((a >> (32u - n)) & 1u);
    c->of = (uint8_t)((a ^ r) >> 31);
    return dosc_zs32(c, r);
}

static inline uint32_t dosc_imul_to32(DosCpu *c, uint32_t a, uint32_t b)
{
    int64_t r = (int64_t)dosc_s32(a) * dosc_s32(b);
    c->cf = c->of = (uint8_t)(r != dosc_s32((uint32_t)(uint64_t)r));
    return (uint32_t)(uint64_t)r;
}

static inline int dosc_div32(DosCpu *c, uint32_t v)
{
    uint64_t n = ((uint64_t)(((uint32_t)c->hdx << 16) | c->dx) << 32) | (((uint32_t)c->hax << 16) | c->ax);
    if (v == 0u || n / v > 0xFFFFFFFFu) {
        return 1;
    }
    dosc_set32(&c->ax, &c->hax, (uint32_t)(n / v));
    dosc_set32(&c->dx, &c->hdx, (uint32_t)(n % v));
    return 0;
}

/* the dividend is taken to be a 32-bit number that CDQ has extended; any other raises the divide error here */
static inline int dosc_idiv32(DosCpu *c, uint32_t v)
{
    uint32_t low = ((uint32_t)c->hax << 16) | c->ax, high = ((uint32_t)c->hdx << 16) | c->dx;
    int64_t n = dosc_s32(low), d = dosc_s32(v);
    if (d == 0 || high != (n < 0 ? 0xFFFFFFFFu : 0u) || n / d > 2147483647) {
        return 1;
    }
    dosc_set32(&c->ax, &c->hax, (uint32_t)(uint64_t)(n / d));
    dosc_set32(&c->dx, &c->hdx, (uint32_t)(uint64_t)(n % d));
    return 0;
}

/* a store whose opcode the program has written: MOV, AND, OR, XOR of a byte register */
static inline void dosc_patched(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v, uint32_t opcode)
{
    uint8_t old = (uint8_t)dosc_r8(c, seg, off);
    switch (opcode) {
    case 0x20u: v = (uint8_t)dosc_and8(c, old, v); break;
    case 0x08u: v = (uint8_t)dosc_or8(c, old, v); break;
    case 0x30u: v = (uint8_t)dosc_xor8(c, old, v); break;
    default: break;
    }
    dosc_w8(c, seg, off, v);
}

/* ---- the string instructions: size 1 or 2; rep 0 none, 1 REP or REPE, 2 REPNE ------------------------------------- */
static inline uint16_t dosc_step(const DosCpu *c, uint16_t r, uint32_t size)
{
    return (uint16_t)(c->df != 0u ? r - size : r + size);
}

static inline void dosc_movs(DosCpu *c, uint16_t seg, uint32_t size, uint32_t rep)
{
    while (rep == 0u || c->cx != 0u) {
        if (size == 1u) {
            dosc_w8(c, c->es, c->di, (uint8_t)dosc_r8(c, seg, c->si));
        } else {
            dosc_w16(c, c->es, c->di, (uint16_t)dosc_r16(c, seg, c->si));
        }
        c->si = dosc_step(c, c->si, size);
        c->di = dosc_step(c, c->di, size);
        if (rep == 0u) {
            return;
        }
        c->cx = (uint16_t)(c->cx - 1u);
    }
}

static inline void dosc_stos(DosCpu *c, uint16_t seg, uint32_t size, uint32_t rep)
{
    (void)seg;
    while (rep == 0u || c->cx != 0u) {
        if (size == 1u) {
            dosc_w8(c, c->es, c->di, (uint8_t)c->ax);
        } else {
            dosc_w16(c, c->es, c->di, c->ax);
        }
        c->di = dosc_step(c, c->di, size);
        if (rep == 0u) {
            return;
        }
        c->cx = (uint16_t)(c->cx - 1u);
    }
}

static inline void dosc_lods(DosCpu *c, uint16_t seg, uint32_t size, uint32_t rep)
{
    while (rep == 0u || c->cx != 0u) {
        c->ax = size == 1u ? (uint16_t)((c->ax & 0xFF00u) | dosc_r8(c, seg, c->si)) : (uint16_t)dosc_r16(c, seg, c->si);
        c->si = dosc_step(c, c->si, size);
        if (rep == 0u) {
            return;
        }
        c->cx = (uint16_t)(c->cx - 1u);
    }
}

static inline void dosc_cmps(DosCpu *c, uint16_t seg, uint32_t size, uint32_t rep)
{
    while (rep == 0u || c->cx != 0u) {
        if (size == 1u) {
            (void)dosc_sub8(c, dosc_r8(c, seg, c->si), dosc_r8(c, c->es, c->di));
        } else {
            (void)dosc_sub16(c, dosc_r16(c, seg, c->si), dosc_r16(c, c->es, c->di));
        }
        c->si = dosc_step(c, c->si, size);
        c->di = dosc_step(c, c->di, size);
        if (rep == 0u) {
            return;
        }
        c->cx = (uint16_t)(c->cx - 1u);
        if ((rep == 1u) != (c->zf != 0u)) {
            return;
        }
    }
}

static inline void dosc_scas(DosCpu *c, uint16_t seg, uint32_t size, uint32_t rep)
{
    (void)seg;
    while (rep == 0u || c->cx != 0u) {
        if (size == 1u) {
            (void)dosc_sub8(c, c->ax & 0xFFu, dosc_r8(c, c->es, c->di));
        } else {
            (void)dosc_sub16(c, c->ax, dosc_r16(c, c->es, c->di));
        }
        c->di = dosc_step(c, c->di, size);
        if (rep == 0u) {
            return;
        }
        c->cx = (uint16_t)(c->cx - 1u);
        if ((rep == 1u) != (c->zf != 0u)) {
            return;
        }
    }
}

static inline void dosc_pusha(DosCpu *c)
{
    uint16_t sp = c->sp;
    dosc_push(c, c->ax);
    dosc_push(c, c->cx);
    dosc_push(c, c->dx);
    dosc_push(c, c->bx);
    dosc_push(c, sp);
    dosc_push(c, c->bp);
    dosc_push(c, c->si);
    dosc_push(c, c->di);
}

static inline void dosc_popa(DosCpu *c)
{
    c->di = dosc_pop(c);
    c->si = dosc_pop(c);
    c->bp = dosc_pop(c);
    (void)dosc_pop(c);
    c->bx = dosc_pop(c);
    c->dx = dosc_pop(c);
    c->cx = dosc_pop(c);
    c->ax = dosc_pop(c);
}
#endif
