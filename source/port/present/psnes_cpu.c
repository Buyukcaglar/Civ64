/*
 * psnes_cpu.c - the SNES main CPU, a WDC 65C816 (psnes_cpu.h; OPT-GFX-SNES-03, docs/snes-graphics-record.md 10).
 * The instructions, their flags and their internal cycles are the CPU's as published (hardware fact); decimal
 * arithmetic follows the published per-nibble rules.
 */
#include "psnes_cpu.h"

#define PF_C PSNES_PF_C
#define PF_Z PSNES_PF_Z
#define PF_I PSNES_PF_I
#define PF_D PSNES_PF_D
#define PF_X PSNES_PF_X
#define PF_M PSNES_PF_M
#define PF_V PSNES_PF_V
#define PF_N PSNES_PF_N

static PsnesCpu *C;                     /* the CPU being stepped (one at a time) */

#define M8 ((C->p & PF_M) != 0u)
#define X8 ((C->p & PF_X) != 0u)
#define RD(a) psnes_bus_read(C->bus, (a))
#define WR(a, v) psnes_bus_write(C->bus, (a), (v))
#define IDLE() psnes_bus_idle(C->bus)

typedef struct Ea {
    uint32_t a;
    int dpw;            /* 1: the next byte wraps within bank 0 (direct page, stack) */
} Ea;

static uint8_t fetch8(void)
{
    uint8_t v = RD((uint32_t)C->pbr << 16 | C->pc);
    C->pc++;
    return v;
}

static uint16_t fetch16(void)
{
    uint16_t lo = fetch8();
    return (uint16_t)(lo | fetch8() << 8);
}

static uint32_t fetch24(void)
{
    uint32_t lo = fetch16();
    return lo | (uint32_t)fetch8() << 16;
}

static void fix_s(void)
{
    if (C->e) C->s = (uint16_t)(0x100u | (C->s & 0xFFu));
}

static void push8(uint8_t v)
{
    WR(C->s, v);
    C->s--;
    fix_s();
}

static uint8_t pull8(void)
{
    C->s++;
    fix_s();
    return RD(C->s);
}

static void push16(uint16_t v)
{
    push8((uint8_t)(v >> 8));
    push8((uint8_t)v);
}

static uint16_t pull16(void)
{
    uint16_t lo = pull8();
    return (uint16_t)(lo | pull8() << 8);
}

/* a direct-page address: in emulation mode with DL zero the page wraps */
static uint16_t dpa(unsigned off)
{
    if (C->e && (C->d & 0xFFu) == 0u) return (uint16_t)((C->d & 0xFF00u) | (off & 0xFFu));
    return (uint16_t)(C->d + off);
}

static uint16_t ptr16(uint16_t a)
{
    uint16_t lo = RD(a);
    return (uint16_t)(lo | RD((uint16_t)(a + 1u)) << 8);
}

static uint32_t ptr24(uint16_t a)
{
    uint32_t lo = ptr16(a);
    return lo | (uint32_t)RD((uint16_t)(a + 2u)) << 16;
}

static uint32_t nexta(Ea e)
{
    return e.dpw ? (e.a & 0xFF0000u) | ((e.a + 1u) & 0xFFFFu) : (e.a + 1u) & 0xFFFFFFu;
}

static uint16_t rdv(Ea e, int w8)
{
    uint16_t v = RD(e.a);
    if (!w8) v = (uint16_t)(v | RD(nexta(e)) << 8);
    return v;
}

static void wrv(Ea e, int w8, uint16_t v)
{
    WR(e.a, (uint8_t)v);
    if (!w8) WR(nexta(e), (uint8_t)(v >> 8));
}

/* the addressing modes by the low five bits of the ALU group's opcodes; use_y: dp,Y and abs,Y for the index
 * instructions' 0x15 and 0x1D */
static Ea ea_mode(unsigned mode, int use_y)
{
    Ea e = {0u, 0};
    uint8_t o;
    uint16_t t;
    uint32_t base;
    switch (mode) {
    case 0x01u:  /* (dp,X) */
        o = fetch8();
        IDLE();
        t = ptr16(dpa((unsigned)o + C->x));
        e.a = (uint32_t)C->dbr << 16 | t;
        break;
    case 0x03u:  /* sr,S */
        o = fetch8();
        IDLE();
        e.a = (uint16_t)(C->s + o);
        e.dpw = 1;
        break;
    case 0x05u:  /* dp */
        o = fetch8();
        if (C->d & 0xFFu) IDLE();
        e.a = dpa(o);
        e.dpw = 1;
        break;
    case 0x07u:  /* [dp] */
        o = fetch8();
        e.a = ptr24(dpa(o));
        break;
    case 0x0Du:  /* abs */
        e.a = (uint32_t)C->dbr << 16 | fetch16();
        break;
    case 0x0Fu:  /* long */
        e.a = fetch24();
        break;
    case 0x11u:  /* (dp),Y */
        o = fetch8();
        t = ptr16(dpa(o));
        IDLE();
        e.a = (((uint32_t)C->dbr << 16 | t) + C->y) & 0xFFFFFFu;
        break;
    case 0x12u:  /* (dp) */
        o = fetch8();
        e.a = (uint32_t)C->dbr << 16 | ptr16(dpa(o));
        break;
    case 0x13u:  /* (sr,S),Y */
        o = fetch8();
        IDLE();
        t = ptr16((uint16_t)(C->s + o));
        IDLE();
        e.a = (((uint32_t)C->dbr << 16 | t) + C->y) & 0xFFFFFFu;
        break;
    case 0x15u:  /* dp,X (dp,Y) */
        o = fetch8();
        IDLE();
        e.a = dpa((unsigned)o + (use_y ? C->y : C->x));
        e.dpw = 1;
        break;
    case 0x17u:  /* [dp],Y */
        o = fetch8();
        e.a = (ptr24(dpa(o)) + C->y) & 0xFFFFFFu;
        break;
    case 0x19u:  /* abs,Y */
        base = (uint32_t)C->dbr << 16 | fetch16();
        IDLE();
        e.a = (base + C->y) & 0xFFFFFFu;
        break;
    case 0x1Du:  /* abs,X (abs,Y) */
        base = (uint32_t)C->dbr << 16 | fetch16();
        IDLE();
        e.a = (base + (use_y ? C->y : C->x)) & 0xFFFFFFu;
        break;
    case 0x1Fu:  /* long,X */
        e.a = (fetch24() + C->x) & 0xFFFFFFu;
        break;
    default:
        break;
    }
    return e;
}

static void set_p(uint8_t v)
{
    C->p = v;
    if (C->e) C->p |= PF_M | PF_X;
    if (C->p & PF_X) {
        C->x &= 0xFFu;
        C->y &= 0xFFu;
    }
}

static void nz8(unsigned v)
{
    C->p = (uint8_t)((C->p & ~(PF_N | PF_Z)) | (v & 0x80u) | ((v & 0xFFu) ? 0u : PF_Z));
}

static void nz16(unsigned v)
{
    C->p = (uint8_t)((C->p & ~(PF_N | PF_Z)) | ((v >> 8) & 0x80u) | ((v & 0xFFFFu) ? 0u : PF_Z));
}

static void nz(unsigned v, int w8)
{
    if (w8) nz8(v);
    else nz16(v);
}

static void seta(unsigned v)
{
    if (M8) C->a = (uint16_t)((C->a & 0xFF00u) | (v & 0xFFu));
    else C->a = (uint16_t)v;
    nz(v, M8);
}

static void setc(int on)
{
    C->p = (uint8_t)(on ? (C->p | PF_C) : (C->p & ~PF_C));
}

static void setv(int on)
{
    C->p = (uint8_t)(on ? (C->p | PF_V) : (C->p & ~PF_V));
}

static void adc(unsigned v)
{
    int cf = (C->p & PF_C) != 0, d = (C->p & PF_D) != 0, r;
    if (M8) {
        int a = C->a & 0xFF;
        if (!d) {
            r = a + (int)v + cf;
        } else {
            r = (a & 0x0F) + (int)(v & 0x0Fu) + cf;
            if (r > 0x09) r += 0x06;
            cf = r > 0x0F;
            r = (a & 0xF0) + (int)(v & 0xF0u) + (cf << 4) + (r & 0x0F);
        }
        setv((~(a ^ (int)v) & (a ^ r) & 0x80) != 0);
        if (d && r > 0x9F) r += 0x60;
        setc(r > 0xFF);
        seta((unsigned)r & 0xFFu);
    } else {
        int a = C->a;
        if (!d) {
            r = a + (int)v + cf;
        } else {
            r = (a & 0x000F) + (int)(v & 0x000Fu) + cf;
            if (r > 0x0009) r += 0x0006;
            cf = r > 0x000F;
            r = (a & 0x00F0) + (int)(v & 0x00F0u) + (cf << 4) + (r & 0x000F);
            if (r > 0x009F) r += 0x0060;
            cf = r > 0x00FF;
            r = (a & 0x0F00) + (int)(v & 0x0F00u) + (cf << 8) + (r & 0x00FF);
            if (r > 0x09FF) r += 0x0600;
            cf = r > 0x0FFF;
            r = (a & 0xF000) + (int)(v & 0xF000u) + (cf << 12) + (r & 0x0FFF);
        }
        setv((~(a ^ (int)v) & (a ^ r) & 0x8000) != 0);
        if (d && r > 0x9FFF) r += 0x6000;
        setc(r > 0xFFFF);
        seta((unsigned)r & 0xFFFFu);
    }
}

static void sbc(unsigned v)
{
    int cf = (C->p & PF_C) != 0, d = (C->p & PF_D) != 0, r;
    if (M8) {
        int a = C->a & 0xFF;
        v = ~v & 0xFFu;
        if (!d) {
            r = a + (int)v + cf;
        } else {
            r = (a & 0x0F) + (int)(v & 0x0Fu) + cf;
            if (r <= 0x0F) r -= 0x06;
            cf = r > 0x0F;
            r = (a & 0xF0) + (int)(v & 0xF0u) + (cf << 4) + (r & 0x0F);
        }
        setv((~(a ^ (int)v) & (a ^ r) & 0x80) != 0);
        if (d && r <= 0xFF) r -= 0x60;
        setc(r > 0xFF);
        seta((unsigned)r & 0xFFu);
    } else {
        int a = C->a;
        v = ~v & 0xFFFFu;
        if (!d) {
            r = a + (int)v + cf;
        } else {
            r = (a & 0x000F) + (int)(v & 0x000Fu) + cf;
            if (r <= 0x000F) r -= 0x0006;
            cf = r > 0x000F;
            r = (a & 0x00F0) + (int)(v & 0x00F0u) + (cf << 4) + (r & 0x000F);
            if (r <= 0x00FF) r -= 0x0060;
            cf = r > 0x00FF;
            r = (a & 0x0F00) + (int)(v & 0x0F00u) + (cf << 8) + (r & 0x00FF);
            if (r <= 0x0FFF) r -= 0x0600;
            cf = r > 0x0FFF;
            r = (a & 0xF000) + (int)(v & 0xF000u) + (cf << 12) + (r & 0x0FFF);
        }
        setv((~(a ^ (int)v) & (a ^ r) & 0x8000) != 0);
        if (d && r <= 0xFFFF) r -= 0x6000;
        setc(r > 0xFFFF);
        seta((unsigned)r & 0xFFFFu);
    }
}

static void cmp(unsigned reg, unsigned v, int w8)
{
    unsigned mask = w8 ? 0xFFu : 0xFFFFu;
    reg &= mask;
    v &= mask;
    setc(reg >= v);
    nz((reg - v) & mask, w8);
}

/* kind 0 ASL, 1 ROL, 2 LSR, 3 ROR */
static unsigned shift(unsigned kind, unsigned v, int w8)
{
    unsigned msb = w8 ? 0x80u : 0x8000u, mask = w8 ? 0xFFu : 0xFFFFu, cin = (C->p & PF_C) != 0u;
    switch (kind) {
    case 0u: setc((v & msb) != 0u); v = (v << 1) & mask; break;
    case 1u: setc((v & msb) != 0u); v = ((v << 1) | cin) & mask; break;
    case 2u: setc((v & 1u) != 0u); v >>= 1; break;
    default: setc((v & 1u) != 0u); v = (v >> 1) | (cin ? msb : 0u); break;
    }
    nz(v, w8);
    return v;
}

static void interrupt(uint16_t vec, int brk)
{
    IDLE();
    if (!C->e) push8(C->pbr);
    push16(C->pc);
    push8(C->e ? (uint8_t)(brk ? (C->p | 0x10u) : (C->p & ~0x10u)) : C->p);
    C->p = (uint8_t)((C->p | PF_I) & ~PF_D);
    C->pbr = 0;
    C->pc = ptr16(vec);
}

static void branch(int cond)
{
    int8_t r = (int8_t)fetch8();
    if (cond) {
        IDLE();
        C->pc = (uint16_t)(C->pc + r);
    }
}

static uint16_t index_mask(void)
{
    return X8 ? 0xFFu : 0xFFFFu;
}

void psnes_cpu_reset(PsnesCpu *c)
{
    C = c;
    c->e = 1;
    c->p = PF_M | PF_X | PF_I;
    c->s = 0x01FF;
    c->d = 0;
    c->dbr = 0;
    c->pbr = 0;
    c->x &= 0xFFu;
    c->y &= 0xFFu;
    c->stopped = 0;
    c->waiting = 0;
    c->pc = ptr16(0xFFFC);
}

/* the ALU group (ORA AND EOR ADC STA LDA CMP SBC) by the opcode's top three bits */
static void alu(uint8_t op)
{
    unsigned kind = (unsigned)op >> 5, v;
    if ((op & 0x1Fu) == 0x09u) {
        v = M8 ? fetch8() : fetch16();
    } else {
        Ea e = ea_mode(op & 0x1Fu, 0);
        if (kind == 4u) {
            wrv(e, M8, C->a);
            return;
        }
        v = rdv(e, M8);
    }
    switch (kind) {
    case 0u: seta(C->a | v); break;
    case 1u: seta(C->a & v); break;
    case 2u: seta(C->a ^ v); break;
    case 3u: adc(v); break;
    case 5u: seta(v); break;
    case 6u: cmp(C->a, v, M8); break;
    case 7u: sbc(v); break;
    default: break;
    }
}

static void jumps(uint8_t op)
{
    unsigned t, v;
    switch (op) {
    case 0x82:
        t = fetch16();
        IDLE();
        C->pc = (uint16_t)(C->pc + t);
        break;
    case 0x4C: C->pc = fetch16(); break;
    case 0x5C: t = fetch24(); C->pc = (uint16_t)t; C->pbr = (uint8_t)(t >> 16); break;
    case 0x6C: C->pc = ptr16(fetch16()); break;
    case 0x7C:
        t = (uint16_t)(fetch16() + C->x);
        IDLE();
        C->pc = (uint16_t)(RD((uint32_t)C->pbr << 16 | t) | RD((uint32_t)C->pbr << 16 | (uint16_t)(t + 1u)) << 8);
        break;
    case 0xDC:
        t = ptr24(fetch16());
        C->pc = (uint16_t)t;
        C->pbr = (uint8_t)(t >> 16);
        break;
    case 0x20:
        t = fetch16();
        IDLE();
        push16((uint16_t)(C->pc - 1u));
        C->pc = (uint16_t)t;
        break;
    case 0xFC:
        t = fetch16();
        push16((uint16_t)(C->pc - 1u));
        t = (uint16_t)(t + C->x);
        IDLE();
        C->pc = (uint16_t)(RD((uint32_t)C->pbr << 16 | t) | RD((uint32_t)C->pbr << 16 | (uint16_t)(t + 1u)) << 8);
        break;
    case 0x22:
        t = fetch16();
        push8(C->pbr);
        v = fetch8();
        IDLE();
        push16((uint16_t)(C->pc - 1u));
        C->pbr = (uint8_t)v;
        C->pc = (uint16_t)t;
        break;
    case 0x60: IDLE(); C->pc = (uint16_t)(pull16() + 1u); IDLE(); break;
    case 0x6B: IDLE(); C->pc = (uint16_t)(pull16() + 1u); C->pbr = pull8(); break;
    case 0x40:
        IDLE();
        set_p(pull8());
        C->pc = pull16();
        if (!C->e) C->pbr = pull8();
        break;
    case 0x00: (void)fetch8(); interrupt(C->e ? 0xFFFEu : 0xFFE6u, 1); break;
    case 0x02: (void)fetch8(); interrupt(C->e ? 0xFFF4u : 0xFFE4u, 1); break;
    default: break;
    }
}

static void block_move(uint8_t op)
{
    uint8_t dst = fetch8(), src = fetch8(), v;
    uint16_t mask = index_mask();
    C->dbr = dst;
    v = RD((uint32_t)src << 16 | C->x);
    WR((uint32_t)dst << 16 | C->y, v);
    IDLE();
    IDLE();
    if (op == 0x54) {
        C->x = (uint16_t)((C->x + 1u) & mask);
        C->y = (uint16_t)((C->y + 1u) & mask);
    } else {
        C->x = (uint16_t)((C->x - 1u) & mask);
        C->y = (uint16_t)((C->y - 1u) & mask);
    }
    C->a--;
    if (C->a != 0xFFFFu) C->pc = (uint16_t)(C->pc - 3u);
}

/* the stack, transfer, flag and index-step instructions; 1 when op was one of them */
static int misc(uint8_t op)
{
    unsigned v;
    int w;
    switch (op) {
    case 0x48: IDLE(); if (M8) push8((uint8_t)C->a); else push16(C->a); break;
    case 0xDA: IDLE(); if (X8) push8((uint8_t)C->x); else push16(C->x); break;
    case 0x5A: IDLE(); if (X8) push8((uint8_t)C->y); else push16(C->y); break;
    case 0x08: IDLE(); push8(C->p); break;
    case 0x8B: IDLE(); push8(C->dbr); break;
    case 0x4B: IDLE(); push8(C->pbr); break;
    case 0x0B: IDLE(); push16(C->d); break;
    case 0xF4: push16(fetch16()); break;
    case 0xD4: push16(ptr16(dpa(fetch8()))); break;
    case 0x62: v = fetch16(); IDLE(); push16((uint16_t)(C->pc + v)); break;
    case 0x68: IDLE(); IDLE(); seta(M8 ? pull8() : pull16()); break;
    case 0xFA: IDLE(); IDLE(); C->x = (uint16_t)(X8 ? pull8() : pull16()); nz(C->x, X8); break;
    case 0x7A: IDLE(); IDLE(); C->y = (uint16_t)(X8 ? pull8() : pull16()); nz(C->y, X8); break;
    case 0x28: IDLE(); IDLE(); set_p(pull8()); break;
    case 0xAB: IDLE(); IDLE(); C->dbr = pull8(); nz8(C->dbr); break;
    case 0x2B: IDLE(); IDLE(); C->d = pull16(); nz16(C->d); break;
    case 0xAA: IDLE(); C->x = (uint16_t)(C->a & index_mask()); nz(C->x, X8); break;
    case 0xA8: IDLE(); C->y = (uint16_t)(C->a & index_mask()); nz(C->y, X8); break;
    case 0x8A: IDLE(); seta(C->x); break;
    case 0x98: IDLE(); seta(C->y); break;
    case 0x9B: IDLE(); C->y = C->x; nz(C->y, X8); break;
    case 0xBB: IDLE(); C->x = C->y; nz(C->x, X8); break;
    case 0x9A: IDLE(); C->s = C->x; fix_s(); break;
    case 0xBA: IDLE(); C->x = (uint16_t)(C->s & index_mask()); nz(C->x, X8); break;
    case 0x1B: IDLE(); C->s = C->a; fix_s(); break;
    case 0x3B: IDLE(); C->a = C->s; nz16(C->a); break;
    case 0x5B: IDLE(); C->d = C->a; nz16(C->d); break;
    case 0x7B: IDLE(); C->a = C->d; nz16(C->a); break;
    case 0xEB:
        IDLE();
        IDLE();
        C->a = (uint16_t)(C->a >> 8 | C->a << 8);
        nz8(C->a & 0xFFu);
        break;
    case 0xFB:
        IDLE();
        w = (C->p & PF_C) != 0;
        setc(C->e != 0);
        C->e = (uint8_t)w;
        if (C->e) {
            C->p |= PF_M | PF_X;
            C->x &= 0xFFu;
            C->y &= 0xFFu;
            fix_s();
        }
        break;
    case 0x18: IDLE(); C->p &= (uint8_t)~PF_C; break;
    case 0x38: IDLE(); C->p |= PF_C; break;
    case 0x58: IDLE(); C->p &= (uint8_t)~PF_I; break;
    case 0x78: IDLE(); C->p |= PF_I; break;
    case 0xB8: IDLE(); C->p &= (uint8_t)~PF_V; break;
    case 0xD8: IDLE(); C->p &= (uint8_t)~PF_D; break;
    case 0xF8: IDLE(); C->p |= PF_D; break;
    case 0xC2: v = fetch8(); IDLE(); set_p((uint8_t)(C->p & ~v)); break;
    case 0xE2: v = fetch8(); IDLE(); set_p((uint8_t)(C->p | v)); break;
    case 0xE8: IDLE(); C->x = (uint16_t)((C->x + 1u) & index_mask()); nz(C->x, X8); break;
    case 0xC8: IDLE(); C->y = (uint16_t)((C->y + 1u) & index_mask()); nz(C->y, X8); break;
    case 0xCA: IDLE(); C->x = (uint16_t)((C->x - 1u) & index_mask()); nz(C->x, X8); break;
    case 0x88: IDLE(); C->y = (uint16_t)((C->y - 1u) & index_mask()); nz(C->y, X8); break;
    case 0xEA: IDLE(); break;
    case 0x42: (void)fetch8(); break;
    case 0xCB: IDLE(); C->waiting = 1; break;
    case 0xDB: IDLE(); C->stopped = 1; break;
    default: return 0;
    }
    return 1;
}

/* the read-modify-write, bit test, store and index load/compare instructions; 1 when op was one of them */
static int memory_ops(uint8_t op)
{
    Ea e;
    unsigned v, t;
    switch (op) {
    case 0x06: case 0x0E: case 0x16: case 0x1E: case 0x26: case 0x2E: case 0x36: case 0x3E:
    case 0x46: case 0x4E: case 0x56: case 0x5E: case 0x66: case 0x6E: case 0x76: case 0x7E:
        e = ea_mode((op & 0x1Fu) - 1u, 0);
        v = rdv(e, M8);
        IDLE();
        wrv(e, M8, (uint16_t)shift((unsigned)op >> 5, v, M8));
        break;
    case 0xC6: case 0xCE: case 0xD6: case 0xDE: case 0xE6: case 0xEE: case 0xF6: case 0xFE:
        e = ea_mode((op & 0x1Fu) - 1u, 0);
        v = rdv(e, M8);
        IDLE();
        v = (op >= 0xE6 ? v + 1u : v - 1u) & (M8 ? 0xFFu : 0xFFFFu);
        nz(v, M8);
        wrv(e, M8, (uint16_t)v);
        break;
    case 0x0A: case 0x2A: case 0x4A: case 0x6A:
        IDLE();
        v = shift((unsigned)op >> 5, M8 ? (C->a & 0xFFu) : C->a, M8);
        if (M8) C->a = (uint16_t)((C->a & 0xFF00u) | v);
        else C->a = (uint16_t)v;
        break;
    case 0x1A: case 0x3A:
        IDLE();
        v = op == 0x1A ? C->a + 1u : C->a - 1u;
        seta(M8 ? (v & 0xFFu) : (v & 0xFFFFu));
        break;
    case 0x04: case 0x0C: case 0x14: case 0x1C:             /* TSB, TRB */
        e = ea_mode((op & 0x08u) ? 0x0Du : 0x05u, 0);
        v = rdv(e, M8);
        IDLE();
        C->p = (uint8_t)((C->p & ~PF_Z) | ((C->a & v & (M8 ? 0xFFu : 0xFFFFu)) ? 0u : PF_Z));
        v = op < 0x10 ? (v | C->a) : (v & ~(unsigned)C->a);
        wrv(e, M8, (uint16_t)v);
        break;
    case 0x24: case 0x2C: case 0x34: case 0x3C:             /* BIT */
        e = ea_mode(op == 0x24 ? 0x05u : op == 0x2C ? 0x0Du : op == 0x34 ? 0x15u : 0x1Du, 0);
        v = rdv(e, M8);
        t = M8 ? 0x80u : 0x8000u;
        C->p = (uint8_t)((C->p & ~(PF_N | PF_V | PF_Z)) | ((v & t) ? PF_N : 0u) | ((v & (t >> 1)) ? PF_V : 0u) |
                         ((C->a & v & (M8 ? 0xFFu : 0xFFFFu)) ? 0u : PF_Z));
        break;
    case 0x64: case 0x74: case 0x9C: case 0x9E:             /* STZ */
        e = ea_mode(op == 0x64 ? 0x05u : op == 0x74 ? 0x15u : op == 0x9C ? 0x0Du : 0x1Du, 0);
        wrv(e, M8, 0);
        break;
    case 0x86: case 0x8E: case 0x96:                        /* STX */
        e = ea_mode(op == 0x86 ? 0x05u : op == 0x8E ? 0x0Du : 0x15u, 1);
        wrv(e, X8, C->x);
        break;
    case 0x84: case 0x8C: case 0x94:                        /* STY */
        e = ea_mode(op == 0x84 ? 0x05u : op == 0x8C ? 0x0Du : 0x15u, 0);
        wrv(e, X8, C->y);
        break;
    case 0xA2: case 0xA6: case 0xAE: case 0xB6: case 0xBE:  /* LDX */
        if (op == 0xA2) {
            v = X8 ? fetch8() : fetch16();
        } else {
            e = ea_mode(op == 0xA6 ? 0x05u : op == 0xAE ? 0x0Du : op == 0xB6 ? 0x15u : 0x1Du, 1);
            v = rdv(e, X8);
        }
        C->x = (uint16_t)v;
        nz(v, X8);
        break;
    case 0xA0: case 0xA4: case 0xAC: case 0xB4: case 0xBC:  /* LDY */
        if (op == 0xA0) {
            v = X8 ? fetch8() : fetch16();
        } else {
            e = ea_mode(op == 0xA4 ? 0x05u : op == 0xAC ? 0x0Du : op == 0xB4 ? 0x15u : 0x1Du, 0);
            v = rdv(e, X8);
        }
        C->y = (uint16_t)v;
        nz(v, X8);
        break;
    case 0xE0: case 0xE4: case 0xEC: case 0xC0: case 0xC4: case 0xCC:   /* CPX, CPY */
        if ((op & 0x0Fu) == 0u) {
            v = X8 ? fetch8() : fetch16();
        } else {
            e = ea_mode((op & 0x0Fu) == 4u ? 0x05u : 0x0Du, 0);
            v = rdv(e, X8);
        }
        cmp(op >= 0xE0 ? C->x : C->y, v, X8);
        break;
    default:
        return 0;
    }
    return 1;
}

void psnes_cpu_step(PsnesCpu *c)
{
    uint8_t op;
    C = c;
    if (C->stopped) {
        IDLE();
        return;
    }
    if (C->nmi) {
        C->nmi = 0;
        C->waiting = 0;
        interrupt(C->e ? 0xFFFAu : 0xFFEAu, 0);
        return;
    }
    if (C->irq && !(C->p & PF_I)) {
        C->waiting = 0;
        interrupt(C->e ? 0xFFFEu : 0xFFEEu, 0);
        return;
    }
    if (C->waiting) {
        if (!C->irq) {
            IDLE();
            return;
        }
        C->waiting = 0;     /* an IRQ ends WAI even while masked */
    }
    C->last_pc = (uint32_t)C->pbr << 16 | C->pc;
    op = fetch8();
    if (op == 0x89) {                                       /* BIT # */
        unsigned v = M8 ? fetch8() : fetch16();
        C->p = (uint8_t)((C->p & ~PF_Z) | (((C->a & (M8 ? 0xFFu : 0xFFFFu)) & v) ? 0u : PF_Z));
        return;
    }
    switch (op & 0x1Fu) {
    case 0x01: case 0x03: case 0x05: case 0x07: case 0x09: case 0x0D: case 0x0F: case 0x11: case 0x12: case 0x13:
    case 0x15: case 0x17: case 0x19: case 0x1D: case 0x1F:
        alu(op);
        return;
    default:
        break;
    }
    switch (op) {
    case 0x10: branch(!(C->p & PF_N)); return;
    case 0x30: branch((C->p & PF_N) != 0); return;
    case 0x50: branch(!(C->p & PF_V)); return;
    case 0x70: branch((C->p & PF_V) != 0); return;
    case 0x90: branch(!(C->p & PF_C)); return;
    case 0xB0: branch((C->p & PF_C) != 0); return;
    case 0xD0: branch(!(C->p & PF_Z)); return;
    case 0xF0: branch((C->p & PF_Z) != 0); return;
    case 0x80: branch(1); return;
    case 0x54: case 0x44: block_move(op); return;
    default: break;
    }
    if (memory_ops(op) || misc(op)) return;
    jumps(op);
}
