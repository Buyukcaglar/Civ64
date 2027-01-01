/*
 * psnes_spc.c - the SPC700 (psnes_spc.h; OPT-AUDIO-SNES-03; docs/snes-audio-record.md 3): the instruction set, the
 * I/O registers, the timers and the DSP's clock. An instruction runs whole, then its cycles run the timers. Portable C.
 */
#include <string.h>

#include "psnes_spc.h"

#define FN 0x80u
#define FV 0x40u
#define FP 0x20u
#define FB 0x10u
#define FH 0x08u
#define FI 0x04u
#define FZ 0x02u
#define FC 0x01u

/* each opcode's cycles (a taken branch adds 2) */
static const uint8_t CYCLES[256] = {
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 4, 6, 8,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 6, 5, 2, 2, 4, 6,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 4, 5, 4,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 6, 5, 2, 2, 3, 8,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 4, 6, 6,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 4, 5, 2, 2, 4, 3,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 4, 5, 5,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 3, 6,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 2, 4, 5,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 12, 5,
    3, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 2, 4, 4,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 3, 4,
    3, 8, 4, 5, 4, 5, 4, 7, 2, 5, 6, 4, 5, 2, 4, 9,  2, 8, 4, 5, 5, 6, 6, 7, 4, 5, 5, 5, 2, 2, 6, 3,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 4, 5, 3, 4, 3, 4, 3,  2, 8, 4, 5, 4, 5, 5, 6, 3, 4, 5, 4, 2, 2, 4, 3,
};

static void timers(PsnesSpc *s, unsigned cycles)
{
    unsigned i;
    for (i = 0; i < 3u; i++) {
        uint32_t period = i == 2u ? 16u : 128u;
        s->divider[i] += cycles;
        while (s->divider[i] >= period) {
            s->divider[i] -= period;
            if ((s->control & (1u << i)) && ++s->stage[i] == s->target[i]) {
                s->stage[i] = 0;
                s->counter[i] = (uint8_t)((s->counter[i] + 1u) & 15u);
            }
        }
    }
}

static uint8_t rd(PsnesSpc *s, unsigned a)
{
    uint8_t v;
    a &= 0xFFFFu;
    if (a < 0xF0u || a > 0xFFu)
        return s->ram[a];
    switch (a) {
    case 0xF2:
        return s->dsp_addr;
    case 0xF3:
        return psnes_dsp_read(&s->dsp, s->dsp_addr & 0x7Fu);
    case 0xF4:
    case 0xF5:
    case 0xF6:
    case 0xF7:
        return s->in[a - 0xF4u];
    case 0xF8:
    case 0xF9:
        return s->ram[a];
    case 0xFD:
    case 0xFE:
    case 0xFF:
        v = s->counter[a - 0xFDu];
        s->counter[a - 0xFDu] = 0;
        return v;
    default:
        return 0;               /* TEST, CONTROL and the targets read back as 0 */
    }
}

static void wr(PsnesSpc *s, unsigned a, unsigned v)
{
    unsigned i;
    a &= 0xFFFFu;
    v &= 0xFFu;
    if (a < 0xF0u || a > 0xFFu) {
        s->ram[a] = (uint8_t)v;
        return;
    }
    switch (a) {
    case 0xF1:
        for (i = 0; i < 3u; i++)
            if ((v & (1u << i)) && !(s->control & (1u << i))) {
                s->stage[i] = 0;
                s->counter[i] = 0;
            }
        if (v & 0x10u)
            s->in[0] = s->in[1] = 0;
        if (v & 0x20u)
            s->in[2] = s->in[3] = 0;
        s->control = (uint8_t)v;
        break;
    case 0xF2:
        s->dsp_addr = (uint8_t)v;
        break;
    case 0xF3:
        if (s->dsp_addr < 0x80u)
            psnes_dsp_write(&s->dsp, s->dsp_addr, (uint8_t)v);
        break;
    case 0xF4:
    case 0xF5:
    case 0xF6:
    case 0xF7:
        s->out[a - 0xF4u] = (uint8_t)v;
        break;
    case 0xF8:
    case 0xF9:
        s->ram[a] = (uint8_t)v;
        break;
    case 0xFA:
    case 0xFB:
    case 0xFC:
        s->target[a - 0xFAu] = (uint8_t)v;
        break;
    default:
        break;                  /* TEST and the counters */
    }
}

static unsigned fetch(PsnesSpc *s)
{
    unsigned v = rd(s, s->pc);
    s->pc = (uint16_t)(s->pc + 1u);
    return v;
}

static unsigned fetch16(PsnesSpc *s)
{
    unsigned lo = fetch(s);
    return lo | (fetch(s) << 8);
}

/* a direct-page address: page 0, or page 1 with P */
static unsigned dp(const PsnesSpc *s, unsigned d)
{
    return ((s->psw & FP) ? 0x100u : 0u) | (d & 0xFFu);
}

/* a word in the direct page: its high byte wraps within the page */
static unsigned rd16dp(PsnesSpc *s, unsigned d)
{
    unsigned lo = rd(s, dp(s, d));
    return lo | (rd(s, dp(s, d + 1u)) << 8);
}

static void push(PsnesSpc *s, unsigned v)
{
    wr(s, 0x100u | s->sp, v);
    s->sp = (uint8_t)(s->sp - 1u);
}

static unsigned pop(PsnesSpc *s)
{
    s->sp = (uint8_t)(s->sp + 1u);
    return rd(s, 0x100u | s->sp);
}

static void set_flag(PsnesSpc *s, unsigned f, int on)
{
    s->psw = (uint8_t)(on ? (s->psw | f) : (s->psw & ~f));
}

static void nz(PsnesSpc *s, unsigned v)
{
    set_flag(s, FN, (v & 0x80u) != 0u);
    set_flag(s, FZ, (v & 0xFFu) == 0u);
}

static unsigned adc(PsnesSpc *s, unsigned a, unsigned b)
{
    unsigned r = a + b + (s->psw & FC);
    set_flag(s, FC, r > 0xFFu);
    set_flag(s, FV, (~(a ^ b) & (a ^ r) & 0x80u) != 0u);
    set_flag(s, FH, ((a ^ b ^ r) & 0x10u) != 0u);
    nz(s, r);
    return r & 0xFFu;
}

static void cmp(PsnesSpc *s, unsigned a, unsigned b)
{
    set_flag(s, FC, a >= b);
    nz(s, (a - b) & 0xFFu);
}

/* the six ALU operations of rows 0..B: OR, AND, EOR, CMP (a unchanged), ADC, SBC */
static unsigned alu(PsnesSpc *s, unsigned k, unsigned a, unsigned b)
{
    unsigned r;
    switch (k) {
    case 0:
        r = a | b;
        break;
    case 1:
        r = a & b;
        break;
    case 2:
        r = a ^ b;
        break;
    case 3:
        cmp(s, a, b);
        return a;
    case 4:
        return adc(s, a, b);
    default:
        return adc(s, a, b ^ 0xFFu);
    }
    nz(s, r);
    return r;
}

static unsigned asl(PsnesSpc *s, unsigned v)
{
    set_flag(s, FC, (v & 0x80u) != 0u);
    v = (v << 1) & 0xFFu;
    nz(s, v);
    return v;
}

static unsigned rol(PsnesSpc *s, unsigned v)
{
    unsigned c = s->psw & FC;
    set_flag(s, FC, (v & 0x80u) != 0u);
    v = ((v << 1) | c) & 0xFFu;
    nz(s, v);
    return v;
}

static unsigned lsr(PsnesSpc *s, unsigned v)
{
    set_flag(s, FC, (v & 1u) != 0u);
    v >>= 1;
    nz(s, v);
    return v;
}

static unsigned ror(PsnesSpc *s, unsigned v)
{
    unsigned c = s->psw & FC;
    set_flag(s, FC, (v & 1u) != 0u);
    v = (v >> 1) | (c << 7);
    nz(s, v);
    return v;
}

/* a relative branch's offset is fetched; taken: the extra cycles */
static unsigned branch(PsnesSpc *s, int cond)
{
    unsigned r = fetch(s);
    if (!cond)
        return 0;
    s->pc = (uint16_t)(s->pc + (r ^ 0x80u) - 0x80u);
    return 2;
}

/* [d+X] and [d]+Y */
static unsigned ind_x(PsnesSpc *s, unsigned d)
{
    return rd16dp(s, d + s->x);
}

static unsigned ind_y(PsnesSpc *s, unsigned d)
{
    return (rd16dp(s, d) + s->y) & 0xFFFFu;
}

static void call(PsnesSpc *s, unsigned target)
{
    push(s, s->pc >> 8);
    push(s, s->pc & 0xFFu);
    s->pc = (uint16_t)target;
}

static unsigned word_at(PsnesSpc *s, unsigned a)
{
    unsigned lo = rd(s, a);
    return lo | (rd(s, a + 1u) << 8);
}

/* the 16-bit add of ADDW and SUBW: carry in c */
static void addw(PsnesSpc *s, unsigned m, unsigned c)
{
    unsigned ya = ((unsigned)s->y << 8) | s->a, r = ya + m + c;
    set_flag(s, FC, r > 0xFFFFu);
    set_flag(s, FV, (~(ya ^ m) & (ya ^ r) & 0x8000u) != 0u);
    set_flag(s, FH, ((ya ^ m ^ r) & 0x1000u) != 0u);
    r &= 0xFFFFu;
    s->a = (uint8_t)(r & 0xFFu);
    s->y = (uint8_t)(r >> 8);
    set_flag(s, FN, (r & 0x8000u) != 0u);
    set_flag(s, FZ, r == 0u);
}

static void div_ya(PsnesSpc *s)
{
    unsigned ya = ((unsigned)s->y << 8) | s->a, x = s->x;
    set_flag(s, FV, s->y >= x);
    set_flag(s, FH, (s->y & 15u) >= (x & 15u));
    if (s->y < (x << 1)) {
        s->a = (uint8_t)((ya / x) & 0xFFu);
        s->y = (uint8_t)(ya % x);
    } else {
        s->a = (uint8_t)((255u - (ya - (x << 9)) / (256u - x)) & 0xFFu);
        s->y = (uint8_t)((x + (ya - (x << 9)) % (256u - x)) & 0xFFu);
    }
    nz(s, s->a);
}

void psnes_spc_reset(PsnesSpc *s, uint16_t start)
{
    memset(s, 0, sizeof *s);
    psnes_dsp_reset(&s->dsp, s->ram);
    s->control = 0xB0u;
    s->pc = start;
    s->sp = 0xEFu;
    s->psw = FZ;
}

unsigned psnes_spc_step(PsnesSpc *s)
{
    unsigned op, cyc, d, a, m, t, w, bit;
    if (s->halted) {
        timers(s, 2u);
        return 2u;
    }
    op = fetch(s);
    cyc = CYCLES[op];
    if (op < 0xC0u && (op & 0x0Fu) >= 4u && (op & 0x0Fu) <= 9u) {
        unsigned k = op >> 5;
        switch (op & 0x1Fu) {
        case 0x04:
            s->a = (uint8_t)alu(s, k, s->a, rd(s, dp(s, fetch(s))));
            break;
        case 0x05:
            s->a = (uint8_t)alu(s, k, s->a, rd(s, fetch16(s)));
            break;
        case 0x06:
            s->a = (uint8_t)alu(s, k, s->a, rd(s, dp(s, s->x)));
            break;
        case 0x07:
            s->a = (uint8_t)alu(s, k, s->a, rd(s, ind_x(s, fetch(s))));
            break;
        case 0x08:
            s->a = (uint8_t)alu(s, k, s->a, fetch(s));
            break;
        case 0x09:
            m = rd(s, dp(s, fetch(s)));
            a = dp(s, fetch(s));
            t = alu(s, k, rd(s, a), m);
            if (k != 3u)
                wr(s, a, t);
            break;
        case 0x14:
            s->a = (uint8_t)alu(s, k, s->a, rd(s, dp(s, fetch(s) + s->x)));
            break;
        case 0x15:
            s->a = (uint8_t)alu(s, k, s->a, rd(s, fetch16(s) + s->x));
            break;
        case 0x16:
            s->a = (uint8_t)alu(s, k, s->a, rd(s, fetch16(s) + s->y));
            break;
        case 0x17:
            s->a = (uint8_t)alu(s, k, s->a, rd(s, ind_y(s, fetch(s))));
            break;
        case 0x18:
            m = fetch(s);
            a = dp(s, fetch(s));
            t = alu(s, k, rd(s, a), m);
            if (k != 3u)
                wr(s, a, t);
            break;
        default:                /* 19h: (X), (Y) */
            m = rd(s, dp(s, s->y));
            a = dp(s, s->x);
            t = alu(s, k, rd(s, a), m);
            if (k != 3u)
                wr(s, a, t);
            break;
        }
        timers(s, cyc);
        return cyc;
    }
    switch (op & 0x0Fu) {
    case 0x01:                  /* TCALL n */
        call(s, word_at(s, 0xFFDEu - 2u * (op >> 4)));
        timers(s, cyc);
        return cyc;
    case 0x02:                  /* SET1 / CLR1 d.b */
        a = dp(s, fetch(s));
        m = rd(s, a);
        wr(s, a, (op & 0x10u) ? (m & ~(1u << (op >> 5))) : (m | (1u << (op >> 5))));
        timers(s, cyc);
        return cyc;
    case 0x03:                  /* BBS / BBC d.b, r */
        m = rd(s, dp(s, fetch(s)));
        bit = (m >> (op >> 5)) & 1u;
        cyc += branch(s, (op & 0x10u) ? !bit : (int)bit);
        timers(s, cyc);
        return cyc;
    default:
        break;
    }
    switch (op) {
    case 0x00:
        break;
    case 0x0A:
    case 0x2A:
    case 0x4A:
    case 0x6A:
    case 0x8A:
    case 0xAA:
    case 0xCA:
    case 0xEA:
        w = fetch16(s);
        a = w & 0x1FFFu;
        bit = w >> 13;
        m = rd(s, a);
        t = (m >> bit) & 1u;
        switch (op) {
        case 0x0A:
            if (t)
                s->psw |= FC;
            break;
        case 0x2A:
            if (!t)
                s->psw |= FC;
            break;
        case 0x4A:
            if (!t)
                s->psw = (uint8_t)(s->psw & ~FC);
            break;
        case 0x6A:
            if (t)
                s->psw = (uint8_t)(s->psw & ~FC);
            break;
        case 0x8A:
            s->psw ^= (uint8_t)t;
            break;
        case 0xAA:
            set_flag(s, FC, t != 0u);
            break;
        case 0xCA:
            wr(s, a, (s->psw & FC) ? (m | (1u << bit)) : (m & ~(1u << bit)));
            break;
        default:
            wr(s, a, m ^ (1u << bit));
            break;
        }
        break;
    case 0x0B:
        a = dp(s, fetch(s));
        wr(s, a, asl(s, rd(s, a)));
        break;
    case 0x0C:
        a = fetch16(s);
        wr(s, a, asl(s, rd(s, a)));
        break;
    case 0x0D:
        push(s, s->psw);
        break;
    case 0x0E:
    case 0x4E:
        a = fetch16(s);
        m = rd(s, a);
        nz(s, (s->a - m) & 0xFFu);
        wr(s, a, op == 0x0Eu ? (m | s->a) : (m & ~(unsigned)s->a));
        break;
    case 0x0F:
        call(s, word_at(s, 0xFFDEu));
        push(s, s->psw);
        s->psw = (uint8_t)((s->psw | FB) & ~FI);
        break;
    case 0x10:
        cyc += branch(s, !(s->psw & FN));
        break;
    case 0x1A:
    case 0x3A:
        d = fetch(s);
        w = rd16dp(s, d);
        w = (op == 0x1Au ? w - 1u : w + 1u) & 0xFFFFu;
        wr(s, dp(s, d), w & 0xFFu);
        wr(s, dp(s, d + 1u), w >> 8);
        set_flag(s, FN, (w & 0x8000u) != 0u);
        set_flag(s, FZ, w == 0u);
        break;
    case 0x1B:
        a = dp(s, fetch(s) + s->x);
        wr(s, a, asl(s, rd(s, a)));
        break;
    case 0x1C:
        s->a = (uint8_t)asl(s, s->a);
        break;
    case 0x1D:
        s->x = (uint8_t)(s->x - 1u);
        nz(s, s->x);
        break;
    case 0x1E:
        cmp(s, s->x, rd(s, fetch16(s)));
        break;
    case 0x1F:
        a = (fetch16(s) + s->x) & 0xFFFFu;
        s->pc = (uint16_t)word_at(s, a);
        break;
    case 0x20:
        s->psw = (uint8_t)(s->psw & ~FP);
        break;
    case 0x2B:
        a = dp(s, fetch(s));
        wr(s, a, rol(s, rd(s, a)));
        break;
    case 0x2C:
        a = fetch16(s);
        wr(s, a, rol(s, rd(s, a)));
        break;
    case 0x2D:
        push(s, s->a);
        break;
    case 0x2E:
        m = rd(s, dp(s, fetch(s)));
        cyc += branch(s, s->a != m);
        break;
    case 0x2F:
        branch(s, 1);
        break;
    case 0x30:
        cyc += branch(s, (s->psw & FN) != 0u);
        break;
    case 0x3B:
        a = dp(s, fetch(s) + s->x);
        wr(s, a, rol(s, rd(s, a)));
        break;
    case 0x3C:
        s->a = (uint8_t)rol(s, s->a);
        break;
    case 0x3D:
        s->x = (uint8_t)(s->x + 1u);
        nz(s, s->x);
        break;
    case 0x3E:
        cmp(s, s->x, rd(s, dp(s, fetch(s))));
        break;
    case 0x3F:
        call(s, fetch16(s));
        break;
    case 0x40:
        s->psw |= FP;
        break;
    case 0x4B:
        a = dp(s, fetch(s));
        wr(s, a, lsr(s, rd(s, a)));
        break;
    case 0x4C:
        a = fetch16(s);
        wr(s, a, lsr(s, rd(s, a)));
        break;
    case 0x4D:
        push(s, s->x);
        break;
    case 0x4F:
        call(s, 0xFF00u | fetch(s));
        break;
    case 0x50:
        cyc += branch(s, !(s->psw & FV));
        break;
    case 0x5A:
        w = rd16dp(s, fetch(s));
        a = ((unsigned)s->y << 8) | s->a;
        set_flag(s, FC, a >= w);
        set_flag(s, FN, ((a - w) & 0x8000u) != 0u);
        set_flag(s, FZ, ((a - w) & 0xFFFFu) == 0u);
        break;
    case 0x5B:
        a = dp(s, fetch(s) + s->x);
        wr(s, a, lsr(s, rd(s, a)));
        break;
    case 0x5C:
        s->a = (uint8_t)lsr(s, s->a);
        break;
    case 0x5D:
        s->x = s->a;
        nz(s, s->x);
        break;
    case 0x5E:
        cmp(s, s->y, rd(s, fetch16(s)));
        break;
    case 0x5F:
        s->pc = (uint16_t)fetch16(s);
        break;
    case 0x60:
        s->psw = (uint8_t)(s->psw & ~FC);
        break;
    case 0x6B:
        a = dp(s, fetch(s));
        wr(s, a, ror(s, rd(s, a)));
        break;
    case 0x6C:
        a = fetch16(s);
        wr(s, a, ror(s, rd(s, a)));
        break;
    case 0x6D:
        push(s, s->y);
        break;
    case 0x6E:
        a = dp(s, fetch(s));
        m = (rd(s, a) - 1u) & 0xFFu;
        wr(s, a, m);
        cyc += branch(s, m != 0u);
        break;
    case 0x6F:
        m = pop(s);
        s->pc = (uint16_t)(m | (pop(s) << 8));
        break;
    case 0x70:
        cyc += branch(s, (s->psw & FV) != 0u);
        break;
    case 0x7A:
        addw(s, rd16dp(s, fetch(s)), 0u);
        break;
    case 0x7B:
        a = dp(s, fetch(s) + s->x);
        wr(s, a, ror(s, rd(s, a)));
        break;
    case 0x7C:
        s->a = (uint8_t)ror(s, s->a);
        break;
    case 0x7D:
        s->a = s->x;
        nz(s, s->a);
        break;
    case 0x7E:
        cmp(s, s->y, rd(s, dp(s, fetch(s))));
        break;
    case 0x7F:
        s->psw = (uint8_t)pop(s);
        m = pop(s);
        s->pc = (uint16_t)(m | (pop(s) << 8));
        break;
    case 0x80:
        s->psw |= FC;
        break;
    case 0x8B:
        a = dp(s, fetch(s));
        m = (rd(s, a) - 1u) & 0xFFu;
        wr(s, a, m);
        nz(s, m);
        break;
    case 0x8C:
        a = fetch16(s);
        m = (rd(s, a) - 1u) & 0xFFu;
        wr(s, a, m);
        nz(s, m);
        break;
    case 0x8D:
        s->y = (uint8_t)fetch(s);
        nz(s, s->y);
        break;
    case 0x8E:
        s->psw = (uint8_t)pop(s);
        break;
    case 0x8F:
        m = fetch(s);
        a = dp(s, fetch(s));
        (void)rd(s, a);
        wr(s, a, m);
        break;
    case 0x90:
        cyc += branch(s, !(s->psw & FC));
        break;
    case 0x9A:
        addw(s, rd16dp(s, fetch(s)) ^ 0xFFFFu, 1u);
        break;
    case 0x9B:
        a = dp(s, fetch(s) + s->x);
        m = (rd(s, a) - 1u) & 0xFFu;
        wr(s, a, m);
        nz(s, m);
        break;
    case 0x9C:
        s->a = (uint8_t)(s->a - 1u);
        nz(s, s->a);
        break;
    case 0x9D:
        s->x = s->sp;
        nz(s, s->x);
        break;
    case 0x9E:
        div_ya(s);
        break;
    case 0x9F:
        s->a = (uint8_t)((s->a >> 4) | ((s->a << 4) & 0xF0u));
        nz(s, s->a);
        break;
    case 0xA0:
        s->psw |= FI;
        break;
    case 0xAB:
        a = dp(s, fetch(s));
        m = (rd(s, a) + 1u) & 0xFFu;
        wr(s, a, m);
        nz(s, m);
        break;
    case 0xAC:
        a = fetch16(s);
        m = (rd(s, a) + 1u) & 0xFFu;
        wr(s, a, m);
        nz(s, m);
        break;
    case 0xAD:
        cmp(s, s->y, fetch(s));
        break;
    case 0xAE:
        s->a = (uint8_t)pop(s);
        break;
    case 0xAF:
        wr(s, dp(s, s->x), s->a);
        s->x = (uint8_t)(s->x + 1u);
        break;
    case 0xB0:
        cyc += branch(s, (s->psw & FC) != 0u);
        break;
    case 0xBA:
        d = fetch(s);
        s->a = rd(s, dp(s, d));
        s->y = rd(s, dp(s, d + 1u));
        set_flag(s, FN, (s->y & 0x80u) != 0u);
        set_flag(s, FZ, (s->a | s->y) == 0u);
        break;
    case 0xBB:
        a = dp(s, fetch(s) + s->x);
        m = (rd(s, a) + 1u) & 0xFFu;
        wr(s, a, m);
        nz(s, m);
        break;
    case 0xBC:
        s->a = (uint8_t)(s->a + 1u);
        nz(s, s->a);
        break;
    case 0xBD:
        s->sp = s->x;
        break;
    case 0xBE:
        if (!(s->psw & FC) || s->a > 0x99u) {
            s->a = (uint8_t)(s->a - 0x60u);
            s->psw = (uint8_t)(s->psw & ~FC);
        }
        if (!(s->psw & FH) || (s->a & 15u) > 9u)
            s->a = (uint8_t)(s->a - 6u);
        nz(s, s->a);
        break;
    case 0xBF:
        s->a = rd(s, dp(s, s->x));
        s->x = (uint8_t)(s->x + 1u);
        nz(s, s->a);
        break;
    case 0xC0:
        s->psw = (uint8_t)(s->psw & ~FI);
        break;
    case 0xC4:
        a = dp(s, fetch(s));
        (void)rd(s, a);
        wr(s, a, s->a);
        break;
    case 0xC5:
        a = fetch16(s);
        (void)rd(s, a);
        wr(s, a, s->a);
        break;
    case 0xC6:
        a = dp(s, s->x);
        (void)rd(s, a);
        wr(s, a, s->a);
        break;
    case 0xC7:
        a = ind_x(s, fetch(s));
        (void)rd(s, a);
        wr(s, a, s->a);
        break;
    case 0xC8:
        cmp(s, s->x, fetch(s));
        break;
    case 0xC9:
        a = fetch16(s);
        (void)rd(s, a);
        wr(s, a, s->x);
        break;
    case 0xCB:
        a = dp(s, fetch(s));
        (void)rd(s, a);
        wr(s, a, s->y);
        break;
    case 0xCC:
        a = fetch16(s);
        (void)rd(s, a);
        wr(s, a, s->y);
        break;
    case 0xCD:
        s->x = (uint8_t)fetch(s);
        nz(s, s->x);
        break;
    case 0xCE:
        s->x = (uint8_t)pop(s);
        break;
    case 0xCF:
        w = (unsigned)s->y * s->a;
        s->a = (uint8_t)(w & 0xFFu);
        s->y = (uint8_t)(w >> 8);
        nz(s, s->y);
        break;
    case 0xD0:
        cyc += branch(s, !(s->psw & FZ));
        break;
    case 0xD4:
        a = dp(s, fetch(s) + s->x);
        (void)rd(s, a);
        wr(s, a, s->a);
        break;
    case 0xD5:
        a = (fetch16(s) + s->x) & 0xFFFFu;
        (void)rd(s, a);
        wr(s, a, s->a);
        break;
    case 0xD6:
        a = (fetch16(s) + s->y) & 0xFFFFu;
        (void)rd(s, a);
        wr(s, a, s->a);
        break;
    case 0xD7:
        a = ind_y(s, fetch(s));
        (void)rd(s, a);
        wr(s, a, s->a);
        break;
    case 0xD8:
        a = dp(s, fetch(s));
        (void)rd(s, a);
        wr(s, a, s->x);
        break;
    case 0xD9:
        a = dp(s, fetch(s) + s->y);
        (void)rd(s, a);
        wr(s, a, s->x);
        break;
    case 0xDA:
        d = fetch(s);
        (void)rd(s, dp(s, d));
        wr(s, dp(s, d), s->a);
        wr(s, dp(s, d + 1u), s->y);
        break;
    case 0xDB:
        a = dp(s, fetch(s) + s->x);
        (void)rd(s, a);
        wr(s, a, s->y);
        break;
    case 0xDC:
        s->y = (uint8_t)(s->y - 1u);
        nz(s, s->y);
        break;
    case 0xDD:
        s->a = s->y;
        nz(s, s->a);
        break;
    case 0xDE:
        m = rd(s, dp(s, fetch(s) + s->x));
        cyc += branch(s, s->a != m);
        break;
    case 0xDF:
        if ((s->psw & FC) || s->a > 0x99u) {
            s->a = (uint8_t)(s->a + 0x60u);
            s->psw |= FC;
        }
        if ((s->psw & FH) || (s->a & 15u) > 9u)
            s->a = (uint8_t)(s->a + 6u);
        nz(s, s->a);
        break;
    case 0xE0:
        s->psw = (uint8_t)(s->psw & ~(FV | FH));
        break;
    case 0xE4:
        s->a = rd(s, dp(s, fetch(s)));
        nz(s, s->a);
        break;
    case 0xE5:
        s->a = rd(s, fetch16(s));
        nz(s, s->a);
        break;
    case 0xE6:
        s->a = rd(s, dp(s, s->x));
        nz(s, s->a);
        break;
    case 0xE7:
        s->a = rd(s, ind_x(s, fetch(s)));
        nz(s, s->a);
        break;
    case 0xE8:
        s->a = (uint8_t)fetch(s);
        nz(s, s->a);
        break;
    case 0xE9:
        s->x = rd(s, fetch16(s));
        nz(s, s->x);
        break;
    case 0xEB:
        s->y = rd(s, dp(s, fetch(s)));
        nz(s, s->y);
        break;
    case 0xEC:
        s->y = rd(s, fetch16(s));
        nz(s, s->y);
        break;
    case 0xED:
        s->psw ^= FC;
        break;
    case 0xEE:
        s->y = (uint8_t)pop(s);
        break;
    case 0xEF:
    case 0xFF:
        s->halted = 1;
        break;
    case 0xF0:
        cyc += branch(s, (s->psw & FZ) != 0u);
        break;
    case 0xF4:
        s->a = rd(s, dp(s, fetch(s) + s->x));
        nz(s, s->a);
        break;
    case 0xF5:
        s->a = rd(s, fetch16(s) + s->x);
        nz(s, s->a);
        break;
    case 0xF6:
        s->a = rd(s, fetch16(s) + s->y);
        nz(s, s->a);
        break;
    case 0xF7:
        s->a = rd(s, ind_y(s, fetch(s)));
        nz(s, s->a);
        break;
    case 0xF8:
        s->x = rd(s, dp(s, fetch(s)));
        nz(s, s->x);
        break;
    case 0xF9:
        s->x = rd(s, dp(s, fetch(s) + s->y));
        nz(s, s->x);
        break;
    case 0xFA:
        m = rd(s, dp(s, fetch(s)));
        wr(s, dp(s, fetch(s)), m);
        break;
    case 0xFB:
        s->y = rd(s, dp(s, fetch(s) + s->x));
        nz(s, s->y);
        break;
    case 0xFC:
        s->y = (uint8_t)(s->y + 1u);
        nz(s, s->y);
        break;
    case 0xFD:
        s->y = s->a;
        nz(s, s->y);
        break;
    case 0xFE:
        s->y = (uint8_t)(s->y - 1u);
        cyc += branch(s, s->y != 0u);
        break;
    default:
        break;
    }
    timers(s, cyc);
    return cyc;
}

void psnes_spc_sample(PsnesSpc *s, int16_t *left, int16_t *right)
{
    while (s->ahead < PSNES_SPC_SAMPLE_CYCLES)
        s->ahead += psnes_spc_step(s);
    s->ahead -= PSNES_SPC_SAMPLE_CYCLES;
    psnes_dsp_sample(&s->dsp, left, right);
}
