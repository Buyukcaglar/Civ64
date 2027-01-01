/*
 * pdos_x86.c - the bounded 8086 interpreter (pdos_x86.h; OPT-AUDIO-IBM-02).  Instruction semantics are the
 * 8086's (PC fact: Intel's 8086 family user's manual): flags as each instruction defines them; for the flags it
 * leaves undefined, logic instructions clear AF, multiplications keep SF/ZF/PF/AF, shifts keep AF.  8086
 * specifics: POP CS (0Fh), 82h as 80h, D6h SALC, shift counts not masked, F6/F7 /1 as TEST, PUSHF stores bits
 * 12..15 and 1 set, PUSH SP pushes the decremented SP.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>

#include "pdos_x86.h"

typedef struct Ins {
    int seg;                  /* segment override (PDOS_ES..PDOS_DS) or -1 */
    int rep;                  /* 0, 0xF2 (REPNE) or 0xF3 (REP/REPE) */
    uint8_t mod, reg, rm;
    uint16_t ea_seg, ea_off;  /* the memory operand when mod != 3 */
} Ins;

uint32_t pdos_x86_linear(uint16_t seg, uint16_t off)
{
    return (((uint32_t)seg << 4) + off) & (PDOS_X86_MEM - 1u);
}

uint8_t pdos_x86_rd8(const PdosX86 *m, uint16_t seg, uint16_t off)
{
    return m->mem[pdos_x86_linear(seg, off)];
}

uint16_t pdos_x86_rd16(const PdosX86 *m, uint16_t seg, uint16_t off)
{
    return (uint16_t)(m->mem[pdos_x86_linear(seg, off)] | (m->mem[pdos_x86_linear(seg, (uint16_t)(off + 1u))] << 8));
}

void pdos_x86_wr8(PdosX86 *m, uint16_t seg, uint16_t off, uint8_t v)
{
    m->mem[pdos_x86_linear(seg, off)] = v;
}

void pdos_x86_wr16(PdosX86 *m, uint16_t seg, uint16_t off, uint16_t v)
{
    m->mem[pdos_x86_linear(seg, off)] = (uint8_t)(v & 0xFFu);
    m->mem[pdos_x86_linear(seg, (uint16_t)(off + 1u))] = (uint8_t)(v >> 8);
}

/* ---- fetch, stack, registers ------------------------------------------------------------------- */

static uint8_t fetch8(PdosX86 *m)
{
    uint8_t v = pdos_x86_rd8(m, m->s[PDOS_CS], m->ip);
    m->ip = (uint16_t)(m->ip + 1u);
    return v;
}

static uint16_t fetch16(PdosX86 *m)
{
    uint16_t v = pdos_x86_rd16(m, m->s[PDOS_CS], m->ip);
    m->ip = (uint16_t)(m->ip + 2u);
    return v;
}

static void push16(PdosX86 *m, uint16_t v)
{
    m->r[PDOS_SP] = (uint16_t)(m->r[PDOS_SP] - 2u);
    pdos_x86_wr16(m, m->s[PDOS_SS], m->r[PDOS_SP], v);
}

static uint16_t pop16(PdosX86 *m)
{
    uint16_t v = pdos_x86_rd16(m, m->s[PDOS_SS], m->r[PDOS_SP]);
    m->r[PDOS_SP] = (uint16_t)(m->r[PDOS_SP] + 2u);
    return v;
}

static uint8_t get_r8(const PdosX86 *m, unsigned i)
{
    return i < 4u ? (uint8_t)(m->r[i] & 0xFFu) : (uint8_t)(m->r[i - 4u] >> 8);
}

static void set_r8(PdosX86 *m, unsigned i, uint8_t v)
{
    if (i < 4u) {
        m->r[i] = (uint16_t)((m->r[i] & 0xFF00u) | v);
    } else {
        m->r[i - 4u] = (uint16_t)((m->r[i - 4u] & 0x00FFu) | ((unsigned)v << 8));
    }
}

/* ---- the ModRM operand --------------------------------------------------------------------------- */

static void modrm(PdosX86 *m, Ins *d)
{
    uint8_t b = fetch8(m);
    uint16_t off = 0;
    int def = PDOS_DS;
    d->mod = (uint8_t)(b >> 6);
    d->reg = (uint8_t)((b >> 3) & 7u);
    d->rm = (uint8_t)(b & 7u);
    if (d->mod == 3u) {
        return;
    }
    switch (d->rm) {
    case 0: off = (uint16_t)(m->r[PDOS_BX] + m->r[PDOS_SI]); break;
    case 1: off = (uint16_t)(m->r[PDOS_BX] + m->r[PDOS_DI]); break;
    case 2: off = (uint16_t)(m->r[PDOS_BP] + m->r[PDOS_SI]); def = PDOS_SS; break;
    case 3: off = (uint16_t)(m->r[PDOS_BP] + m->r[PDOS_DI]); def = PDOS_SS; break;
    case 4: off = m->r[PDOS_SI]; break;
    case 5: off = m->r[PDOS_DI]; break;
    case 6:
        if (d->mod == 0u) {
            off = fetch16(m);
        } else {
            off = m->r[PDOS_BP];
            def = PDOS_SS;
        }
        break;
    default: off = m->r[PDOS_BX]; break;
    }
    if (d->mod == 1u) {
        off = (uint16_t)(off + (uint16_t)(int16_t)(int8_t)fetch8(m));
    } else if (d->mod == 2u) {
        off = (uint16_t)(off + fetch16(m));
    }
    d->ea_off = off;
    d->ea_seg = m->s[d->seg >= 0 ? d->seg : def];
}

static uint32_t get_rm(const PdosX86 *m, const Ins *d, int w)
{
    if (d->mod == 3u) {
        return w ? m->r[d->rm] : get_r8(m, d->rm);
    }
    return w ? pdos_x86_rd16(m, d->ea_seg, d->ea_off) : pdos_x86_rd8(m, d->ea_seg, d->ea_off);
}

static void set_rm(PdosX86 *m, const Ins *d, int w, uint32_t v)
{
    if (d->mod == 3u) {
        if (w) {
            m->r[d->rm] = (uint16_t)v;
        } else {
            set_r8(m, d->rm, (uint8_t)v);
        }
    } else if (w) {
        pdos_x86_wr16(m, d->ea_seg, d->ea_off, (uint16_t)v);
    } else {
        pdos_x86_wr8(m, d->ea_seg, d->ea_off, (uint8_t)v);
    }
}

static uint32_t get_reg(const PdosX86 *m, unsigned i, int w)
{
    return w ? m->r[i] : get_r8(m, i);
}

static void set_reg(PdosX86 *m, unsigned i, int w, uint32_t v)
{
    if (w) {
        m->r[i] = (uint16_t)v;
    } else {
        set_r8(m, i, (uint8_t)v);
    }
}

/* ---- flags and arithmetic ------------------------------------------------------------------------- */

static void set_flag(PdosX86 *m, uint16_t f, int on)
{
    m->fl = (uint16_t)(on ? (m->fl | f) : (m->fl & ~f));
}

static void szp(PdosX86 *m, uint32_t res, int w)
{
    uint32_t v = res & (w ? 0xFFFFu : 0xFFu);
    uint32_t p = v & 0xFFu;
    p ^= p >> 4;
    p ^= p >> 2;
    p ^= p >> 1;
    set_flag(m, PDOS_ZF, v == 0u);
    set_flag(m, PDOS_SF, (v & (w ? 0x8000u : 0x80u)) != 0u);
    set_flag(m, PDOS_PF, (p & 1u) == 0u);
}

/* op: 0 ADD, 1 OR, 2 ADC, 3 SBB, 4 AND, 5 SUB, 6 XOR, 7 CMP; the result (stored by the caller unless CMP) */
static uint32_t alu(PdosX86 *m, unsigned op, uint32_t a, uint32_t b, int w)
{
    uint32_t mask = w ? 0xFFFFu : 0xFFu;
    uint32_t sign = w ? 0x8000u : 0x80u;
    uint32_t res;
    uint32_t c;
    a &= mask;
    b &= mask;
    switch (op) {
    case 0:
    case 2:
        c = (op == 2u && (m->fl & PDOS_CF) != 0u) ? 1u : 0u;
        res = a + b + c;
        set_flag(m, PDOS_CF, res > mask);
        set_flag(m, PDOS_AF, ((a ^ b ^ res) & 0x10u) != 0u);
        set_flag(m, PDOS_OF, ((a ^ res) & (b ^ res) & sign) != 0u);
        break;
    case 3:
    case 5:
    case 7:
        c = (op == 3u && (m->fl & PDOS_CF) != 0u) ? 1u : 0u;
        res = a - b - c;
        set_flag(m, PDOS_CF, a < b + c);
        set_flag(m, PDOS_AF, ((a ^ b ^ res) & 0x10u) != 0u);
        set_flag(m, PDOS_OF, ((a ^ b) & (a ^ res) & sign) != 0u);
        break;
    default:
        res = op == 1u ? (a | b) : op == 4u ? (a & b) : (a ^ b);
        set_flag(m, PDOS_CF, 0);
        set_flag(m, PDOS_AF, 0);
        set_flag(m, PDOS_OF, 0);
        break;
    }
    res &= mask;
    szp(m, res, w);
    return res;
}

static uint32_t incdec(PdosX86 *m, uint32_t a, int dec, int w)
{
    uint16_t cf = (uint16_t)(m->fl & PDOS_CF);
    uint32_t r = alu(m, dec ? 5u : 0u, a, 1u, w);
    m->fl = (uint16_t)((m->fl & ~PDOS_CF) | cf);
    return r;
}

/* group 2: 0 ROL, 1 ROR, 2 RCL, 3 RCR, 4 SHL, 5 SHR, 6 SHL (SAL), 7 SAR */
static uint32_t shift(PdosX86 *m, unsigned op, uint32_t v, unsigned count, int w)
{
    uint32_t mask = w ? 0xFFFFu : 0xFFu;
    uint32_t sign = w ? 0x8000u : 0x80u;
    uint32_t orig = v & mask;
    unsigned cf = (m->fl & PDOS_CF) != 0u;
    unsigned i;
    v = orig;
    if (count == 0u) {
        return v;
    }
    for (i = 0; i < count; i++) {
        unsigned out;
        switch (op) {
        case 0: out = (v & sign) != 0u; v = ((v << 1) | out) & mask; cf = out; break;
        case 1: out = v & 1u; v = (v >> 1) | (out ? sign : 0u); cf = out; break;
        case 2: out = (v & sign) != 0u; v = ((v << 1) | cf) & mask; cf = out; break;
        case 3: out = v & 1u; v = (v >> 1) | (cf ? sign : 0u); cf = out; break;
        case 5: cf = v & 1u; v >>= 1; break;
        case 7: cf = v & 1u; v = (v >> 1) | (v & sign); break;
        default: cf = (v & sign) != 0u; v = (v << 1) & mask; break;
        }
    }
    set_flag(m, PDOS_CF, cf != 0u);
    switch (op) {
    case 0:
    case 2:
        set_flag(m, PDOS_OF, (((v & sign) != 0u) ? 1u : 0u) != cf);
        break;
    case 1:
    case 3:
        set_flag(m, PDOS_OF, (((v ^ (v << 1)) & sign) != 0u));
        break;
    case 5:
        set_flag(m, PDOS_OF, count == 1u ? (orig & sign) != 0u : 0);
        szp(m, v, w);
        break;
    case 7:
        set_flag(m, PDOS_OF, 0);
        szp(m, v, w);
        break;
    default:
        set_flag(m, PDOS_OF, (((v & sign) != 0u) ? 1u : 0u) != cf);
        szp(m, v, w);
        break;
    }
    return v;
}

static int cond(const PdosX86 *m, unsigned c)
{
    int cf = (m->fl & PDOS_CF) != 0u, zf = (m->fl & PDOS_ZF) != 0u, sf = (m->fl & PDOS_SF) != 0u;
    int of = (m->fl & PDOS_OF) != 0u, pf = (m->fl & PDOS_PF) != 0u;
    int r;
    switch (c >> 1) {
    case 0: r = of; break;
    case 1: r = cf; break;
    case 2: r = zf; break;
    case 3: r = cf || zf; break;
    case 4: r = sf; break;
    case 5: r = pf; break;
    case 6: r = sf != of; break;
    default: r = zf || sf != of; break;
    }
    return (c & 1u) ? !r : r;
}

/* ---- string instructions ----------------------------------------------------------------------- */

static void string_op(PdosX86 *m, const Ins *d, uint8_t op)
{
    int w = op & 1;
    uint16_t step = (uint16_t)(w ? 2u : 1u);
    uint16_t src_seg = m->s[d->seg >= 0 ? d->seg : PDOS_DS];
    int cmp = op == 0xA6u || op == 0xA7u || op == 0xAEu || op == 0xAFu;
    if ((m->fl & PDOS_DF) != 0u) {
        step = (uint16_t)(0u - step);
    }
    for (;;) {
        uint32_t a;
        if (d->rep != 0 && m->r[PDOS_CX] == 0u) {
            break;
        }
        switch (op) {
        case 0xA4:
        case 0xA5:
            a = w ? pdos_x86_rd16(m, src_seg, m->r[PDOS_SI]) : pdos_x86_rd8(m, src_seg, m->r[PDOS_SI]);
            if (w) {
                pdos_x86_wr16(m, m->s[PDOS_ES], m->r[PDOS_DI], (uint16_t)a);
            } else {
                pdos_x86_wr8(m, m->s[PDOS_ES], m->r[PDOS_DI], (uint8_t)a);
            }
            m->r[PDOS_SI] = (uint16_t)(m->r[PDOS_SI] + step);
            m->r[PDOS_DI] = (uint16_t)(m->r[PDOS_DI] + step);
            break;
        case 0xA6:
        case 0xA7:
            a = w ? pdos_x86_rd16(m, src_seg, m->r[PDOS_SI]) : pdos_x86_rd8(m, src_seg, m->r[PDOS_SI]);
            (void)alu(m, 7u, a, w ? pdos_x86_rd16(m, m->s[PDOS_ES], m->r[PDOS_DI])
                                  : pdos_x86_rd8(m, m->s[PDOS_ES], m->r[PDOS_DI]), w);
            m->r[PDOS_SI] = (uint16_t)(m->r[PDOS_SI] + step);
            m->r[PDOS_DI] = (uint16_t)(m->r[PDOS_DI] + step);
            break;
        case 0xAA:
        case 0xAB:
            if (w) {
                pdos_x86_wr16(m, m->s[PDOS_ES], m->r[PDOS_DI], m->r[PDOS_AX]);
            } else {
                pdos_x86_wr8(m, m->s[PDOS_ES], m->r[PDOS_DI], get_r8(m, 0));
            }
            m->r[PDOS_DI] = (uint16_t)(m->r[PDOS_DI] + step);
            break;
        case 0xAC:
        case 0xAD:
            set_reg(m, 0, w, w ? pdos_x86_rd16(m, src_seg, m->r[PDOS_SI]) : pdos_x86_rd8(m, src_seg, m->r[PDOS_SI]));
            m->r[PDOS_SI] = (uint16_t)(m->r[PDOS_SI] + step);
            break;
        default:   /* AE, AF: SCAS */
            (void)alu(m, 7u, get_reg(m, 0, w), w ? pdos_x86_rd16(m, m->s[PDOS_ES], m->r[PDOS_DI])
                                                 : pdos_x86_rd8(m, m->s[PDOS_ES], m->r[PDOS_DI]), w);
            m->r[PDOS_DI] = (uint16_t)(m->r[PDOS_DI] + step);
            break;
        }
        if (d->rep == 0) {
            break;
        }
        m->r[PDOS_CX] = (uint16_t)(m->r[PDOS_CX] - 1u);
        if (cmp && ((d->rep == 0xF3 && (m->fl & PDOS_ZF) == 0u) || (d->rep == 0xF2 && (m->fl & PDOS_ZF) != 0u))) {
            break;
        }
    }
}

/* ---- ports and interrupts ------------------------------------------------------------------------ */

static uint8_t port_in(PdosX86 *m, uint16_t port)
{
    return m->in != NULL ? m->in(m->ctx, port) : 0xFFu;
}

static void port_out(PdosX86 *m, uint16_t port, uint8_t v)
{
    if (m->out != NULL) {
        m->out(m->ctx, port, v);
    }
}

static int interrupt(PdosX86 *m, uint8_t n, uint16_t start)
{
    if (m->intr != NULL && m->intr(m->ctx, m, n)) {
        return PDOS_X86_OK;
    }
    m->fault_cs = m->s[PDOS_CS];
    m->fault_ip = start;
    m->fault_op = n;
    m->ip = start;
    return n == 0u ? PDOS_X86_DIVIDE : PDOS_X86_INT;
}

/* ---- groups 3, 4, 5 ------------------------------------------------------------------------------ */

static int group3(PdosX86 *m, const Ins *d, int w, uint16_t start)
{
    uint32_t v = get_rm(m, d, w);
    switch (d->reg) {
    case 0:
    case 1:
        (void)alu(m, 4u, v, w ? fetch16(m) : fetch8(m), w);
        return PDOS_X86_OK;
    case 2:
        set_rm(m, d, w, ~v);
        return PDOS_X86_OK;
    case 3:
        set_rm(m, d, w, alu(m, 5u, 0u, v, w));
        return PDOS_X86_OK;
    case 4:
        if (w) {
            uint32_t p = (uint32_t)m->r[PDOS_AX] * v;
            m->r[PDOS_AX] = (uint16_t)(p & 0xFFFFu);
            m->r[PDOS_DX] = (uint16_t)(p >> 16);
            set_flag(m, PDOS_CF, m->r[PDOS_DX] != 0u);
        } else {
            uint32_t p = (uint32_t)get_r8(m, 0) * v;
            m->r[PDOS_AX] = (uint16_t)p;
            set_flag(m, PDOS_CF, (p & 0xFF00u) != 0u);
        }
        set_flag(m, PDOS_OF, (m->fl & PDOS_CF) != 0u);
        return PDOS_X86_OK;
    case 5:
        if (w) {
            int32_t p = (int32_t)(int16_t)m->r[PDOS_AX] * (int32_t)(int16_t)(uint16_t)v;
            m->r[PDOS_AX] = (uint16_t)((uint32_t)p & 0xFFFFu);
            m->r[PDOS_DX] = (uint16_t)((uint32_t)p >> 16);
            set_flag(m, PDOS_CF, p != (int32_t)(int16_t)m->r[PDOS_AX]);
        } else {
            int32_t p = (int32_t)(int8_t)get_r8(m, 0) * (int32_t)(int8_t)(uint8_t)v;
            m->r[PDOS_AX] = (uint16_t)(int16_t)p;
            set_flag(m, PDOS_CF, p != (int32_t)(int8_t)get_r8(m, 0));
        }
        set_flag(m, PDOS_OF, (m->fl & PDOS_CF) != 0u);
        return PDOS_X86_OK;
    case 6:
        if (v == 0u) {
            return interrupt(m, 0, start);
        }
        if (w) {
            uint32_t n = ((uint32_t)m->r[PDOS_DX] << 16) | m->r[PDOS_AX];
            if (n / v > 0xFFFFu) {
                return interrupt(m, 0, start);
            }
            m->r[PDOS_AX] = (uint16_t)(n / v);
            m->r[PDOS_DX] = (uint16_t)(n % v);
        } else {
            uint32_t n = m->r[PDOS_AX];
            if (n / v > 0xFFu) {
                return interrupt(m, 0, start);
            }
            m->r[PDOS_AX] = (uint16_t)(((n % v) << 8) | (n / v));
        }
        return PDOS_X86_OK;
    default:
        if (v == 0u) {
            return interrupt(m, 0, start);
        }
        if (w) {
            int32_t n = (int32_t)(((uint32_t)m->r[PDOS_DX] << 16) | m->r[PDOS_AX]);
            int32_t dv = (int32_t)(int16_t)(uint16_t)v;
            int32_t q;
            if (n == INT32_MIN && dv == -1) {
                return interrupt(m, 0, start);
            }
            q = n / dv;
            if (q > 32767 || q < -32767) {
                return interrupt(m, 0, start);
            }
            m->r[PDOS_AX] = (uint16_t)(int16_t)q;
            m->r[PDOS_DX] = (uint16_t)(int16_t)(n % dv);
        } else {
            int32_t n = (int32_t)(int16_t)m->r[PDOS_AX];
            int32_t dv = (int32_t)(int8_t)(uint8_t)v;
            int32_t q = n / dv;
            if (q > 127 || q < -127) {
                return interrupt(m, 0, start);
            }
            m->r[PDOS_AX] = (uint16_t)(((uint32_t)(uint8_t)(int8_t)(n % dv) << 8) | (uint8_t)(int8_t)q);
        }
        return PDOS_X86_OK;
    }
}

static int group5(PdosX86 *m, const Ins *d, uint16_t start, uint8_t op)
{
    uint16_t seg;
    uint16_t off;
    switch (d->reg) {
    case 0:
        set_rm(m, d, 1, incdec(m, get_rm(m, d, 1), 0, 1));
        return PDOS_X86_OK;
    case 1:
        set_rm(m, d, 1, incdec(m, get_rm(m, d, 1), 1, 1));
        return PDOS_X86_OK;
    case 2:
        off = (uint16_t)get_rm(m, d, 1);
        push16(m, m->ip);
        m->ip = off;
        return PDOS_X86_OK;
    case 4:
        m->ip = (uint16_t)get_rm(m, d, 1);
        return PDOS_X86_OK;
    case 6:
        push16(m, (uint16_t)get_rm(m, d, 1));
        return PDOS_X86_OK;
    case 3:
    case 5:
        if (d->mod == 3u) {
            break;
        }
        off = pdos_x86_rd16(m, d->ea_seg, d->ea_off);
        seg = pdos_x86_rd16(m, d->ea_seg, (uint16_t)(d->ea_off + 2u));
        if (d->reg == 3u) {
            push16(m, m->s[PDOS_CS]);
            push16(m, m->ip);
        }
        m->s[PDOS_CS] = seg;
        m->ip = off;
        return PDOS_X86_OK;
    default:
        break;
    }
    m->fault_cs = m->s[PDOS_CS];
    m->fault_ip = start;
    m->fault_op = op;
    m->ip = start;
    return PDOS_X86_BAD_OPCODE;
}

/* ---- decimal adjust -------------------------------------------------------------------------------- */

static void decimal(PdosX86 *m, uint8_t op)
{
    uint8_t al = get_r8(m, 0);
    uint8_t old = al;
    int cf = (m->fl & PDOS_CF) != 0u;
    int af = (m->fl & PDOS_AF) != 0u;
    if (op == 0x27u || op == 0x2Fu) {           /* DAA, DAS */
        int ncf = 0;
        if ((al & 0x0Fu) > 9u || af) {
            ncf = op == 0x27u ? (al > 0xF9u) : (al < 6u);
            al = (uint8_t)(op == 0x27u ? al + 6u : al - 6u);
            af = 1;
        } else {
            af = 0;
        }
        if (old > 0x99u || cf) {
            al = (uint8_t)(op == 0x27u ? al + 0x60u : al - 0x60u);
            ncf = 1;
        } else if (op == 0x27u) {
            ncf = 0;
        }
        set_r8(m, 0, al);
        set_flag(m, PDOS_CF, ncf || (op == 0x2Fu && cf));
        set_flag(m, PDOS_AF, af);
        szp(m, al, 0);
    } else {                                    /* AAA 37h, AAS 3Fh */
        if ((al & 0x0Fu) > 9u || af) {
            uint8_t ah = get_r8(m, 4);
            set_r8(m, 0, (uint8_t)((op == 0x37u ? al + 6u : al - 6u) & 0x0Fu));
            set_r8(m, 4, (uint8_t)(op == 0x37u ? ah + 1u : ah - 1u));
            set_flag(m, PDOS_CF, 1);
            set_flag(m, PDOS_AF, 1);
        } else {
            set_r8(m, 0, (uint8_t)(al & 0x0Fu));
            set_flag(m, PDOS_CF, 0);
            set_flag(m, PDOS_AF, 0);
        }
    }
}

/* ---- one instruction ------------------------------------------------------------------------------- */

/* a LOOP (its displacement fetched) to itself, or to a `JMP $+2` just before it: an idle loop that changes only CX
 * and the time.  It runs to its end as one step, its instructions counted in steps (the budget counts one). */
static int idle_loop(const PdosX86 *m, int8_t rel)
{
    return rel == -2 || (rel == -4 && pdos_x86_rd8(m, m->s[PDOS_CS], (uint16_t)(m->ip - 4u)) == 0xEBu &&
                         pdos_x86_rd8(m, m->s[PDOS_CS], (uint16_t)(m->ip - 3u)) == 0u);
}

static int bad(PdosX86 *m, uint16_t start, uint8_t op)
{
    m->fault_cs = m->s[PDOS_CS];
    m->fault_ip = start;
    m->fault_op = op;
    m->ip = start;
    return PDOS_X86_BAD_OPCODE;
}

int pdos_x86_step(PdosX86 *m)
{
    Ins d;
    uint16_t start = m->ip;
    uint8_t op;
    int w;
    uint32_t v;
    uint16_t t;
    d.seg = -1;
    d.rep = 0;
    d.mod = d.reg = d.rm = 0;
    d.ea_seg = d.ea_off = 0;
    for (;;) {                                  /* prefixes */
        op = fetch8(m);
        if (op == 0x26u || op == 0x2Eu || op == 0x36u || op == 0x3Eu) {
            d.seg = (op >> 3) & 3;
        } else if (op == 0xF2u || op == 0xF3u) {
            d.rep = op;
        } else if (op != 0xF0u) {
            break;
        }
    }
    m->steps++;
    w = op & 1;
    if (op < 0x40u && (op & 7u) < 6u) {         /* ALU */
        unsigned alu_op = op >> 3;
        switch (op & 7u) {
        case 0:
        case 1:
            modrm(m, &d);
            v = alu(m, alu_op, get_rm(m, &d, w), get_reg(m, d.reg, w), w);
            if (alu_op != 7u) {
                set_rm(m, &d, w, v);
            }
            break;
        case 2:
        case 3:
            modrm(m, &d);
            v = alu(m, alu_op, get_reg(m, d.reg, w), get_rm(m, &d, w), w);
            if (alu_op != 7u) {
                set_reg(m, d.reg, w, v);
            }
            break;
        default:
            v = alu(m, alu_op, get_reg(m, 0, w), w ? fetch16(m) : fetch8(m), w);
            if (alu_op != 7u) {
                set_reg(m, 0, w, v);
            }
            break;
        }
        return PDOS_X86_OK;
    }
    if (op < 0x40u) {
        switch (op) {
        case 0x06: case 0x0E: case 0x16: case 0x1E:
            push16(m, m->s[(op >> 3) & 3u]);
            return PDOS_X86_OK;
        case 0x07: case 0x0F: case 0x17: case 0x1F:
            m->s[(op >> 3) & 3u] = pop16(m);
            return PDOS_X86_OK;
        case 0x27: case 0x2F: case 0x37: case 0x3F:
            decimal(m, op);
            return PDOS_X86_OK;
        default:
            return bad(m, start, op);
        }
    }
    if (op < 0x50u) {                           /* INC, DEC r16 */
        m->r[op & 7u] = (uint16_t)incdec(m, m->r[op & 7u], op >= 0x48u, 1);
        return PDOS_X86_OK;
    }
    if (op < 0x58u) {                           /* PUSH r16 (SP: the decremented value) */
        if ((op & 7u) == PDOS_SP) {
            push16(m, (uint16_t)(m->r[PDOS_SP] - 2u));
        } else {
            push16(m, m->r[op & 7u]);
        }
        return PDOS_X86_OK;
    }
    if (op < 0x60u) {
        m->r[op & 7u] = pop16(m);
        return PDOS_X86_OK;
    }
    if (op >= 0x70u && op < 0x80u) {
        int8_t rel = (int8_t)fetch8(m);
        if (cond(m, op & 0x0Fu)) {
            m->ip = (uint16_t)(m->ip + (uint16_t)(int16_t)rel);
        }
        return PDOS_X86_OK;
    }
    if (op >= 0x90u && op < 0x98u) {            /* XCHG AX, r16 (90h NOP) */
        t = m->r[op & 7u];
        m->r[op & 7u] = m->r[PDOS_AX];
        m->r[PDOS_AX] = t;
        return PDOS_X86_OK;
    }
    if (op >= 0xB0u && op < 0xC0u) {            /* MOV r, imm */
        if (op < 0xB8u) {
            set_r8(m, op & 7u, fetch8(m));
        } else {
            m->r[op & 7u] = fetch16(m);
        }
        return PDOS_X86_OK;
    }
    switch (op) {
    case 0x60:                                  /* PUSHA (80186) */
        t = m->r[PDOS_SP];
        push16(m, m->r[PDOS_AX]); push16(m, m->r[PDOS_CX]); push16(m, m->r[PDOS_DX]); push16(m, m->r[PDOS_BX]);
        push16(m, t); push16(m, m->r[PDOS_BP]); push16(m, m->r[PDOS_SI]); push16(m, m->r[PDOS_DI]);
        return PDOS_X86_OK;
    case 0x61:                                  /* POPA */
        m->r[PDOS_DI] = pop16(m); m->r[PDOS_SI] = pop16(m); m->r[PDOS_BP] = pop16(m); (void)pop16(m);
        m->r[PDOS_BX] = pop16(m); m->r[PDOS_DX] = pop16(m); m->r[PDOS_CX] = pop16(m); m->r[PDOS_AX] = pop16(m);
        return PDOS_X86_OK;
    case 0x68:
        push16(m, fetch16(m));
        return PDOS_X86_OK;
    case 0x6A:
        push16(m, (uint16_t)(int16_t)(int8_t)fetch8(m));
        return PDOS_X86_OK;
    case 0x69:
    case 0x6B: {                                /* IMUL r16, rm16, imm */
        int32_t a;
        int32_t b;
        int32_t p;
        modrm(m, &d);
        a = (int32_t)(int16_t)(uint16_t)get_rm(m, &d, 1);
        b = op == 0x69u ? (int32_t)(int16_t)fetch16(m) : (int32_t)(int8_t)fetch8(m);
        p = a * b;
        m->r[d.reg] = (uint16_t)((uint32_t)p & 0xFFFFu);
        set_flag(m, PDOS_CF, p != (int32_t)(int16_t)m->r[d.reg]);
        set_flag(m, PDOS_OF, (m->fl & PDOS_CF) != 0u);
        return PDOS_X86_OK;
    }
    case 0x80:
    case 0x81:
    case 0x82:
    case 0x83:
        modrm(m, &d);
        w = op != 0x80u && op != 0x82u;
        v = op == 0x81u ? fetch16(m) : op == 0x83u ? (uint16_t)(int16_t)(int8_t)fetch8(m) : fetch8(m);
        v = alu(m, d.reg, get_rm(m, &d, w), v, w);
        if (d.reg != 7u) {
            set_rm(m, &d, w, v);
        }
        return PDOS_X86_OK;
    case 0x84:
    case 0x85:
        modrm(m, &d);
        (void)alu(m, 4u, get_rm(m, &d, w), get_reg(m, d.reg, w), w);
        return PDOS_X86_OK;
    case 0x86:
    case 0x87:
        modrm(m, &d);
        v = get_rm(m, &d, w);
        set_rm(m, &d, w, get_reg(m, d.reg, w));
        set_reg(m, d.reg, w, v);
        return PDOS_X86_OK;
    case 0x88:
    case 0x89:
        modrm(m, &d);
        set_rm(m, &d, w, get_reg(m, d.reg, w));
        return PDOS_X86_OK;
    case 0x8A:
    case 0x8B:
        modrm(m, &d);
        set_reg(m, d.reg, w, get_rm(m, &d, w));
        return PDOS_X86_OK;
    case 0x8C:
        modrm(m, &d);
        set_rm(m, &d, 1, m->s[d.reg & 3u]);
        return PDOS_X86_OK;
    case 0x8D:
        modrm(m, &d);
        if (d.mod == 3u) {
            return bad(m, start, op);
        }
        m->r[d.reg] = d.ea_off;
        return PDOS_X86_OK;
    case 0x8E:
        modrm(m, &d);
        m->s[d.reg & 3u] = (uint16_t)get_rm(m, &d, 1);
        return PDOS_X86_OK;
    case 0x8F:
        modrm(m, &d);
        set_rm(m, &d, 1, pop16(m));
        return PDOS_X86_OK;
    case 0x98:
        m->r[PDOS_AX] = (uint16_t)(int16_t)(int8_t)get_r8(m, 0);
        return PDOS_X86_OK;
    case 0x99:
        m->r[PDOS_DX] = (uint16_t)((m->r[PDOS_AX] & 0x8000u) ? 0xFFFFu : 0u);
        return PDOS_X86_OK;
    case 0x9A: {
        uint16_t off = fetch16(m);
        uint16_t seg = fetch16(m);
        push16(m, m->s[PDOS_CS]);
        push16(m, m->ip);
        m->s[PDOS_CS] = seg;
        m->ip = off;
        return PDOS_X86_OK;
    }
    case 0x9B:                                  /* WAIT */
        return PDOS_X86_OK;
    case 0x9C:
        push16(m, (uint16_t)(m->fl | 0xF002u));
        return PDOS_X86_OK;
    case 0x9D:
        m->fl = (uint16_t)(pop16(m) & 0x0FD5u);
        return PDOS_X86_OK;
    case 0x9E:
        m->fl = (uint16_t)((m->fl & 0xFF00u) | (get_r8(m, 4) & 0xD5u));
        return PDOS_X86_OK;
    case 0x9F:
        set_r8(m, 4, (uint8_t)((m->fl & 0xD5u) | 0x02u));
        return PDOS_X86_OK;
    case 0xA0:
    case 0xA1:
        t = fetch16(m);
        set_reg(m, 0, w, w ? pdos_x86_rd16(m, m->s[d.seg >= 0 ? d.seg : PDOS_DS], t)
                           : pdos_x86_rd8(m, m->s[d.seg >= 0 ? d.seg : PDOS_DS], t));
        return PDOS_X86_OK;
    case 0xA2:
    case 0xA3:
        t = fetch16(m);
        if (w) {
            pdos_x86_wr16(m, m->s[d.seg >= 0 ? d.seg : PDOS_DS], t, m->r[PDOS_AX]);
        } else {
            pdos_x86_wr8(m, m->s[d.seg >= 0 ? d.seg : PDOS_DS], t, get_r8(m, 0));
        }
        return PDOS_X86_OK;
    case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
        string_op(m, &d, op);
        return PDOS_X86_OK;
    case 0xA8:
    case 0xA9:
        (void)alu(m, 4u, get_reg(m, 0, w), w ? fetch16(m) : fetch8(m), w);
        return PDOS_X86_OK;
    case 0xC0:
    case 0xC1:
        modrm(m, &d);
        v = fetch8(m);
        set_rm(m, &d, w, shift(m, d.reg, get_rm(m, &d, w), v, w));
        return PDOS_X86_OK;
    case 0xC2:
        t = fetch16(m);
        m->ip = pop16(m);
        m->r[PDOS_SP] = (uint16_t)(m->r[PDOS_SP] + t);
        return PDOS_X86_OK;
    case 0xC3:
        m->ip = pop16(m);
        return PDOS_X86_OK;
    case 0xC4:
    case 0xC5:
        modrm(m, &d);
        if (d.mod == 3u) {
            return bad(m, start, op);
        }
        m->r[d.reg] = pdos_x86_rd16(m, d.ea_seg, d.ea_off);
        m->s[op == 0xC4u ? PDOS_ES : PDOS_DS] = pdos_x86_rd16(m, d.ea_seg, (uint16_t)(d.ea_off + 2u));
        return PDOS_X86_OK;
    case 0xC6:
    case 0xC7:
        modrm(m, &d);
        set_rm(m, &d, w, w ? fetch16(m) : fetch8(m));
        return PDOS_X86_OK;
    case 0xC8: {                                /* ENTER (80186) */
        uint16_t size = fetch16(m);
        uint8_t level = (uint8_t)(fetch8(m) & 0x1Fu);
        uint16_t frame;
        uint8_t i;
        push16(m, m->r[PDOS_BP]);
        frame = m->r[PDOS_SP];
        for (i = 1; i < level; i++) {
            m->r[PDOS_BP] = (uint16_t)(m->r[PDOS_BP] - 2u);
            push16(m, pdos_x86_rd16(m, m->s[PDOS_SS], m->r[PDOS_BP]));
        }
        if (level > 0u) {
            push16(m, frame);
        }
        m->r[PDOS_BP] = frame;
        m->r[PDOS_SP] = (uint16_t)(m->r[PDOS_SP] - size);
        return PDOS_X86_OK;
    }
    case 0xC9:
        m->r[PDOS_SP] = m->r[PDOS_BP];
        m->r[PDOS_BP] = pop16(m);
        return PDOS_X86_OK;
    case 0xCA:
    case 0xCB:
        t = (uint16_t)(op == 0xCAu ? fetch16(m) : 0u);
        m->ip = pop16(m);
        m->s[PDOS_CS] = pop16(m);
        m->r[PDOS_SP] = (uint16_t)(m->r[PDOS_SP] + t);
        return PDOS_X86_OK;
    case 0xCC:
        return interrupt(m, 3, start);
    case 0xCD:
        return interrupt(m, fetch8(m), start);
    case 0xCE:
        return (m->fl & PDOS_OF) != 0u ? interrupt(m, 4, start) : PDOS_X86_OK;
    case 0xCF:
        m->ip = pop16(m);
        m->s[PDOS_CS] = pop16(m);
        m->fl = (uint16_t)(pop16(m) & 0x0FD5u);
        return PDOS_X86_OK;
    case 0xD0:
    case 0xD1:
    case 0xD2:
    case 0xD3:
        modrm(m, &d);
        v = op >= 0xD2u ? get_r8(m, 1) : 1u;
        set_rm(m, &d, w, shift(m, d.reg, get_rm(m, &d, w), v, w));
        return PDOS_X86_OK;
    case 0xD4: {                                /* AAM */
        uint8_t base = fetch8(m);
        uint8_t al = get_r8(m, 0);
        if (base == 0u) {
            return interrupt(m, 0, start);
        }
        set_r8(m, 4, (uint8_t)(al / base));
        set_r8(m, 0, (uint8_t)(al % base));
        szp(m, get_r8(m, 0), 0);
        return PDOS_X86_OK;
    }
    case 0xD5: {                                /* AAD */
        uint8_t base = fetch8(m);
        uint8_t al = (uint8_t)(get_r8(m, 4) * base + get_r8(m, 0));
        m->r[PDOS_AX] = al;
        szp(m, al, 0);
        return PDOS_X86_OK;
    }
    case 0xD6:                                  /* SALC */
        set_r8(m, 0, (uint8_t)((m->fl & PDOS_CF) != 0u ? 0xFFu : 0u));
        return PDOS_X86_OK;
    case 0xD7:
        set_r8(m, 0, pdos_x86_rd8(m, m->s[d.seg >= 0 ? d.seg : PDOS_DS],
                                  (uint16_t)(m->r[PDOS_BX] + get_r8(m, 0))));
        return PDOS_X86_OK;
    case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF:
        modrm(m, &d);                           /* ESC: no coprocessor */
        return PDOS_X86_OK;
    case 0xE0:
    case 0xE1:
    case 0xE2:
    case 0xE3: {
        int8_t rel = (int8_t)fetch8(m);
        int jump;
        if (op == 0xE3u) {
            jump = m->r[PDOS_CX] == 0u;
        } else if (op == 0xE2u && idle_loop(m, rel)) {
            uint32_t left = (uint16_t)(m->r[PDOS_CX] - 1u);
            m->steps += rel == -2 ? left : 2u * left;
            m->r[PDOS_CX] = 0;
            jump = 0;
        } else {
            m->r[PDOS_CX] = (uint16_t)(m->r[PDOS_CX] - 1u);
            jump = m->r[PDOS_CX] != 0u;
            if (op == 0xE0u) {
                jump = jump && (m->fl & PDOS_ZF) == 0u;
            } else if (op == 0xE1u) {
                jump = jump && (m->fl & PDOS_ZF) != 0u;
            }
        }
        if (jump) {
            m->ip = (uint16_t)(m->ip + (uint16_t)(int16_t)rel);
        }
        return PDOS_X86_OK;
    }
    case 0xE4:
    case 0xE5:
    case 0xEC:
    case 0xED:
        t = (uint16_t)(op < 0xE8u ? fetch8(m) : m->r[PDOS_DX]);
        if (w) {
            uint8_t lo = port_in(m, t);
            m->r[PDOS_AX] = (uint16_t)(lo | (port_in(m, (uint16_t)(t + 1u)) << 8));
        } else {
            set_r8(m, 0, port_in(m, t));
        }
        return PDOS_X86_OK;
    case 0xE6:
    case 0xE7:
    case 0xEE:
    case 0xEF:
        t = (uint16_t)(op < 0xE8u ? fetch8(m) : m->r[PDOS_DX]);
        port_out(m, t, get_r8(m, 0));
        if (w) {
            port_out(m, (uint16_t)(t + 1u), get_r8(m, 4));
        }
        return PDOS_X86_OK;
    case 0xE8:
        t = fetch16(m);
        push16(m, m->ip);
        m->ip = (uint16_t)(m->ip + t);
        return PDOS_X86_OK;
    case 0xE9:
        t = fetch16(m);
        m->ip = (uint16_t)(m->ip + t);
        return PDOS_X86_OK;
    case 0xEA: {
        uint16_t off = fetch16(m);
        m->s[PDOS_CS] = fetch16(m);
        m->ip = off;
        return PDOS_X86_OK;
    }
    case 0xEB: {
        int8_t rel = (int8_t)fetch8(m);
        m->ip = (uint16_t)(m->ip + (uint16_t)(int16_t)rel);
        return PDOS_X86_OK;
    }
    case 0xF4:
        m->ip = start;
        m->fault_cs = m->s[PDOS_CS];
        m->fault_ip = start;
        m->fault_op = op;
        return PDOS_X86_HALT;
    case 0xF5:
        m->fl = (uint16_t)(m->fl ^ PDOS_CF);
        return PDOS_X86_OK;
    case 0xF6:
    case 0xF7:
        modrm(m, &d);
        return group3(m, &d, w, start);
    case 0xF8: case 0xF9:
        set_flag(m, PDOS_CF, op & 1u);
        return PDOS_X86_OK;
    case 0xFA: case 0xFB:
        set_flag(m, PDOS_IF, op & 1u);
        return PDOS_X86_OK;
    case 0xFC: case 0xFD:
        set_flag(m, PDOS_DF, op & 1u);
        return PDOS_X86_OK;
    case 0xFE:
        modrm(m, &d);
        if (d.reg > 1u) {
            return bad(m, start, op);
        }
        set_rm(m, &d, 0, incdec(m, get_rm(m, &d, 0), d.reg == 1u, 0));
        return PDOS_X86_OK;
    case 0xFF:
        modrm(m, &d);
        return group5(m, &d, start, op);
    default:
        return bad(m, start, op);
    }
}

int pdos_x86_run(PdosX86 *m, uint16_t stop_cs, uint16_t stop_ip, uint32_t budget)
{
    uint32_t n;
    for (n = 0; n < budget; n++) {
        int rc;
        if (m->s[PDOS_CS] == stop_cs && m->ip == stop_ip) {
            return PDOS_X86_OK;
        }
        rc = pdos_x86_step(m);
        if (rc != PDOS_X86_OK) {
            return rc;
        }
    }
    if (m->s[PDOS_CS] == stop_cs && m->ip == stop_ip) {
        return PDOS_X86_OK;
    }
    m->fault_cs = m->s[PDOS_CS];
    m->fault_ip = m->ip;
    m->fault_op = 0;
    return PDOS_X86_BUDGET;
}

int pdos_x86_farcall(PdosX86 *m, uint16_t cs, uint16_t ip, const uint16_t *args, unsigned nargs, uint32_t budget)
{
    unsigned i;
    int rc;
    for (i = nargs; i-- > 0u;) {
        push16(m, args[i]);
    }
    push16(m, PDOS_X86_SENTINEL_CS);
    push16(m, PDOS_X86_SENTINEL_IP);
    m->s[PDOS_CS] = cs;
    m->ip = ip;
    rc = pdos_x86_run(m, PDOS_X86_SENTINEL_CS, PDOS_X86_SENTINEL_IP, budget);
    if (rc == PDOS_X86_OK) {
        m->r[PDOS_SP] = (uint16_t)(m->r[PDOS_SP] + 2u * nargs);
    }
    return rc;
}
