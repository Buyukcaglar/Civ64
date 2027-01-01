/*
 * pdos_opn.c - the YM2203's FM part (pdos_opn.h; OPT-AUDIO-PC98-02; docs/pc98-audio-record.md 4).  Each sample first
 * steps the envelope's counter, then clocks every operator (its key state, its envelope on every third sample, its
 * phase), then computes the three channels in order, each operator 1 to 4 by the channel's algorithm, and sums
 * them through the DAC.  An operator's output is exp(-(logsin(phase + modulation) + 4 * attenuation)) in the chip's
 * fixed point, the tables pdos_fm_logsin and pdos_fm_exp (pdos_opl.h); the envelope's increments, the detune table
 * and the algorithms' connections are the chip's (chip fact, as its die was analysed and published).  Portable C.
 */
#include <stdint.h>
#include <string.h>

#include "pdos_opl.h"
#include "pdos_opn.h"

enum { ATTACK = 0, DECAY, SUSTAIN, RELEASE };

#define ENV_MAX 0x3FFu                  /* the envelope's full attenuation */
#define ENV_QUIET 0x380u                /* above this the operator outputs nothing */

/* the register offset's operator: offsets 0, 4, 8 and 12 are operators 1, 3, 2 and 4 */
static const uint8_t REG_OP[4] = {0, 2, 1, 3};

/* the low two bits of the key code by the F-number's top four bits */
static const uint8_t FN_NOTE[16] = {0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 3, 3, 3, 3, 3, 3};

/* the detune by key code and DT bits 0-1 (bit 2 subtracts) */
static const uint8_t DETUNE[32][4] = {
    {0, 0, 1, 2},  {0, 0, 1, 2},  {0, 0, 1, 2},  {0, 0, 1, 2},  {0, 1, 2, 2},  {0, 1, 2, 3},  {0, 1, 2, 3},
    {0, 1, 2, 3},  {0, 1, 2, 4},  {0, 1, 3, 4},  {0, 1, 3, 4},  {0, 1, 3, 5},  {0, 2, 4, 5},  {0, 2, 4, 6},
    {0, 2, 4, 6},  {0, 2, 5, 7},  {0, 2, 5, 8},  {0, 3, 6, 8},  {0, 3, 6, 9},  {0, 3, 7, 10}, {0, 4, 8, 11},
    {0, 4, 8, 12}, {0, 4, 9, 13}, {0, 5, 10, 14}, {0, 5, 11, 16}, {0, 6, 12, 17}, {0, 6, 13, 19}, {0, 7, 14, 20},
    {0, 8, 16, 22}, {0, 8, 16, 22}, {0, 8, 16, 22}, {0, 8, 16, 22},
};

/* the envelope's increment by rate: eight 4-bit steps, chosen by the counter's three bits above the rate's shift */
static const uint32_t EG_INC[64] = {
    0x00000000u, 0x00000000u, 0x10101010u, 0x10101010u, 0x10101010u, 0x10101010u, 0x11101110u, 0x11101110u,
    0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u, 0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u,
    0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u, 0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u,
    0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u, 0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u,
    0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u, 0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u,
    0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u, 0x10101010u, 0x10111010u, 0x11101110u, 0x11111110u,
    0x11111111u, 0x21112111u, 0x21212121u, 0x22212221u, 0x22222222u, 0x42224222u, 0x42424242u, 0x44424442u,
    0x44444444u, 0x84448444u, 0x84848484u, 0x88848884u, 0x88888888u, 0x88888888u, 0x88888888u, 0x88888888u,
};

/* the algorithms: the input of operators 2, 3 and 4 (an index of the outputs below: 0 none, 1 op 1, 2 op 2,
 * 3 op 3, 5 ops 1 + 2, 6 ops 1 + 3, 7 ops 2 + 3) and whether operators 1, 2 and 3 also reach the output (4 always
 * does) */
static const uint8_t ALG_IN[8][3] = {{1, 2, 3}, {0, 5, 3}, {0, 2, 6}, {1, 0, 7},
                                     {1, 0, 3}, {1, 1, 1}, {1, 0, 0}, {0, 0, 0}};
static const uint8_t ALG_OUT[8][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0},
                                      {0, 1, 0}, {0, 1, 1}, {0, 1, 1}, {1, 1, 1}};

/* v >> k rounding down, for a negative v too */
static int32_t asr(int32_t v, unsigned k)
{
    return v >= 0 ? v >> k : -((-v - 1) >> k) - 1;
}

void pdos_opn_reset(PdosOpn *o)
{
    unsigned c, k;
    memset(o, 0, sizeof *o);
    for (c = 0; c < 3u; c++) {
        for (k = 0; k < 4u; k++) {
            o->op[c][k].stage = RELEASE;
            o->op[c][k].env = ENV_MAX;
        }
    }
}

uint8_t pdos_opn_status(const PdosOpn *o)
{
    (void)o;
    return 0u;
}

uint8_t pdos_opn_read(const PdosOpn *o, uint8_t reg)
{
    return reg < 0x10u ? o->ssg[reg] : 0xFFu;
}

static void op_write(PdosOpnOp *p, unsigned base, uint8_t v)
{
    switch (base) {
    case 0x30u:
        p->dt = (uint8_t)((v >> 4) & 7u);
        p->mul = (uint8_t)(v & 15u);
        break;
    case 0x40u:
        p->tl = (uint8_t)(v & 0x7Fu);
        break;
    case 0x50u:
        p->ks = (uint8_t)(v >> 6);
        p->ar = (uint8_t)(v & 31u);
        break;
    case 0x60u:
        p->dr = (uint8_t)(v & 31u);
        break;
    case 0x70u:
        p->sr = (uint8_t)(v & 31u);
        break;
    case 0x80u:
        p->sl = (uint8_t)(v >> 4);
        p->rr = (uint8_t)(v & 15u);
        break;
    default:
        p->ssg_eg = (uint8_t)(v & 15u);
        break;
    }
}

void pdos_opn_write(PdosOpn *o, uint8_t reg, uint8_t v)
{
    unsigned c = reg & 3u;
    unsigned k;
    if (reg < 0x10u) {
        o->ssg[reg] = v;
    } else if (reg == 0x28u) {
        if ((v & 3u) != 3u) {           /* channel 3 (v & 3 == 3) does not exist */
            for (k = 0; k < 4u; k++) {
                o->op[v & 3u][k].key = (uint8_t)((v >> (4u + k)) & 1u);
            }
        }
    } else if (reg >= 0x30u && reg < 0xA0u) {
        if (c != 3u) {
            op_write(&o->op[c][REG_OP[(reg >> 2) & 3u]], reg & 0xF0u, v);
        }
    } else if (reg >= 0xA0u && reg <= 0xA2u) {
        if (o->latched) {               /* the high byte waiting in the latch goes to this channel */
            o->block[c] = (uint8_t)((o->latch >> 3) & 7u);
            o->fnum[c] = (uint16_t)((o->latch & 7u) << 8);
            o->latched = 0;
        }
        o->fnum[c] = (uint16_t)((o->fnum[c] & 0x700u) | v);
    } else if (reg >= 0xA4u && reg <= 0xA6u) {
        o->latch = (uint8_t)(v & 0x3Fu);
        o->latched = 1;
    } else if (reg >= 0xB0u && reg <= 0xB2u) {
        o->fb[c] = (uint8_t)((v >> 3) & 7u);
        o->alg[c] = (uint8_t)(v & 7u);
    }
}

/* ---- an operator ------------------------------------------------------------------------------------- */

static unsigned keycode(const PdosOpn *o, unsigned c)
{
    return ((unsigned)o->block[c] << 2) | FN_NOTE[(o->fnum[c] >> 7) & 15u];
}

/* a rate (0..31, or the release's 0..15 as 2R + 1) scaled to 0..63 with the key scaling; 0 stays 0 */
static unsigned rate(unsigned raw, unsigned ksr)
{
    unsigned r;
    if (raw == 0u) {
        return 0u;
    }
    r = raw + ksr;
    return r > 63u ? 63u : r;
}

static unsigned stage_rate(const PdosOpnOp *p, unsigned stage, unsigned kc)
{
    unsigned ksr = kc >> (p->ks ^ 3u);
    switch (stage) {
    case ATTACK:
        return rate(p->ar * 2u, ksr);
    case DECAY:
        return rate(p->dr * 2u, ksr);
    case SUSTAIN:
        return rate(p->sr * 2u, ksr);
    default:
        return rate(p->rr * 4u + 2u, ksr);
    }
}

/* the key state's change: the attack from phase 0 (at once at full level for rates 62 and 63), or the release */
static void op_key(PdosOpnOp *p, unsigned kc)
{
    if (p->key && p->stage == RELEASE) {
        p->stage = ATTACK;
        p->phase = 0u;
        if (stage_rate(p, ATTACK, kc) >= 62u) {
            p->env = 0u;
        }
    } else if (!p->key && p->stage != RELEASE) {
        p->stage = RELEASE;
    }
}

/* one envelope step at step count `n` */
static void op_envelope(PdosOpnOp *p, unsigned kc, uint32_t n)
{
    unsigned r;
    unsigned shift;
    unsigned inc;
    uint32_t sl;
    if (p->stage == ATTACK && p->env == 0u) {
        p->stage = DECAY;
    }
    sl = p->sl | ((p->sl + 1u) & 0x10u);        /* SL 15 is the full 31 (93 dB) */
    if (p->stage == DECAY && p->env >= (sl << 5)) {
        p->stage = SUSTAIN;
    }
    r = stage_rate(p, p->stage, kc);
    shift = r >> 2;
    n <<= shift;
    if ((n & 0x7FFu) != 0u) {
        return;
    }
    inc = (unsigned)((EG_INC[r] >> (4u * ((n >> (shift <= 11u ? 11u : shift)) & 7u))) & 15u);
    if (p->stage == ATTACK) {
        if (r < 62u) {                           /* rates 62, 63 do not move after the key on */
            p->env = (uint16_t)(p->env - (((uint32_t)p->env + 1u) * inc + 15u) / 16u);
        }
    } else {
        uint32_t e = (uint32_t)p->env + inc;
        p->env = (uint16_t)(e > ENV_MAX ? ENV_MAX : e);
    }
}

/* the phase's step a sample: the F-number at its block, the detune, the multiple */
static uint32_t op_step(const PdosOpn *o, unsigned c, const PdosOpnOp *p, unsigned kc)
{
    uint32_t f = ((uint32_t)o->fnum[c] << o->block[c]) >> 1;
    uint32_t d = DETUNE[kc][p->dt & 3u];
    uint32_t mul = p->mul != 0u ? p->mul * 2u : 1u;
    f = ((p->dt & 4u) != 0u ? f - d : f + d) & 0x1FFFFu;
    return ((f * mul) >> 1) & 0xFFFFFu;
}

/* the operator's output (14 bits, signed) at its phase plus `mod` (in tenths of a 10-bit cycle) */
static int32_t op_out(const PdosOpnOp *p, int32_t mod)
{
    unsigned i = ((p->phase >> 10) + (uint32_t)mod) & 0x3FFu;
    unsigned q = (i & 0x100u) != 0u ? (~i & 0xFFu) : (i & 0xFFu);
    uint32_t att = (uint32_t)p->env + ((uint32_t)p->tl << 3);
    uint32_t level;
    int32_t v;
    if (p->env > ENV_QUIET) {
        return 0;
    }
    if (att > ENV_MAX) {
        att = ENV_MAX;
    }
    level = pdos_fm_logsin[q] + (att << 2);
    v = (int32_t)(((uint32_t)pdos_fm_exp[level & 0xFFu] << 2) >> (level >> 8));
    return (i & 0x200u) != 0u ? -v : v;
}

/* ---- a sample ------------------------------------------------------------------------------------------ */

/* the YM3014's 10-bit mantissa and 3-bit exponent: the bits below the mantissa are lost */
static int32_t dac(int32_t v)
{
    uint32_t mag;
    unsigned bits = 0u;
    if (v > 32767) {
        v = 32767;
    } else if (v < -32768) {
        v = -32768;
    }
    mag = (uint32_t)(v < 0 ? -(v + 1) : v);
    while (mag != 0u) {
        bits++;
        mag >>= 1;
    }
    if (bits > 9u) {
        uint32_t mask = (1u << (bits - 9u)) - 1u;
        v = (int32_t)((uint32_t)v & ~mask);
    }
    return v;
}

static int32_t channel(PdosOpn *o, unsigned c)
{
    const uint8_t *in = ALG_IN[o->alg[c]];
    const uint8_t *out = ALG_OUT[o->alg[c]];
    int32_t v[8];
    int32_t mod = 0;
    int32_t r;
    if (o->fb[c] != 0u) {
        mod = asr(o->fbk[c][0] + o->fbk[c][1], 10u - o->fb[c]);
    }
    v[0] = 0;
    v[1] = o->op1[c] = op_out(&o->op[c][0], mod);
    v[2] = op_out(&o->op[c][1], asr(v[in[0]], 1u));
    v[5] = v[1] + v[2];
    v[3] = op_out(&o->op[c][2], asr(v[in[1]], 1u));
    v[6] = v[1] + v[3];
    v[7] = v[2] + v[3];
    v[4] = 0;
    r = op_out(&o->op[c][3], asr(v[in[2]], 1u));
    r += out[0] ? v[1] : 0;
    r += out[1] ? v[2] : 0;
    r += out[2] ? v[3] : 0;
    return r > 32767 ? 32767 : r < -32768 ? -32768 : r;
}

int32_t pdos_opn_sample(PdosOpn *o)
{
    unsigned c, k;
    int32_t sum = 0;
    int eg;
    o->eg_counter++;
    if ((o->eg_counter & 3u) == 3u) {
        o->eg_counter++;                    /* the counter's low bits count 0..2 */
    }
    eg = (o->eg_counter & 3u) == 0u;
    for (c = 0; c < 3u; c++) {
        unsigned kc = keycode(o, c);
        o->fbk[c][0] = o->fbk[c][1];
        o->fbk[c][1] = o->op1[c];
        for (k = 0; k < 4u; k++) {
            PdosOpnOp *p = &o->op[c][k];
            op_key(p, kc);
            if (eg) {
                op_envelope(p, kc, o->eg_counter >> 2);
            }
            p->phase = (p->phase + op_step(o, c, p, kc)) & 0xFFFFFu;
        }
    }
    for (c = 0; c < 3u; c++) {
        sum += channel(o, c);
    }
    o->samples++;
    return dac(sum);
}
