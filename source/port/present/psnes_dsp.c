/*
 * psnes_dsp.c - the S-DSP (psnes_dsp.h; OPT-AUDIO-SNES-03; docs/snes-audio-record.md 4). Each sample: the rate
 * counter steps; on every second sample KOFF, FLG's soft reset and the latched KON are taken; then each voice in
 * order computes its output (the Gaussian interpolation of its window, or the noise, times its envelope), steps its
 * envelope, advances its pitch counter and decodes four more samples when it passes a window; the voices are mixed
 * into the main and the echo sums; the echo is read, filtered, mixed and written back. Portable C.
 */
#include <string.h>

#include "psnes_dsp.h"

enum { RELEASE = 0, ATTACK, DECAY, SUSTAIN };

/* registers: a voice's are at 10h * voice + these */
#define V_VOLL 0x0
#define V_VOLR 0x1
#define V_PITCHL 0x2
#define V_PITCHH 0x3
#define V_SRCN 0x4
#define V_ADSR1 0x5
#define V_ADSR2 0x6
#define V_GAIN 0x7
#define V_ENVX 0x8
#define V_OUTX 0x9
#define R_MVOLL 0x0C
#define R_MVOLR 0x1C
#define R_EVOLL 0x2C
#define R_EVOLR 0x3C
#define R_KON 0x4C
#define R_KOFF 0x5C
#define R_FLG 0x6C
#define R_ENDX 0x7C
#define R_EFB 0x0D
#define R_PMON 0x2D
#define R_NON 0x3D
#define R_EON 0x4D
#define R_DIR 0x5D
#define R_ESA 0x6D
#define R_EDL 0x7D
#define R_FIR 0x0F                      /* FIR k at 10h * k + 0Fh */

#define FLG_RESET 0x80u
#define FLG_MUTE 0x40u
#define FLG_ECHO_OFF 0x20u

#define COUNTER_RANGE 30720             /* 2048 * 3 * 5: every rate's period divides it */

/* the hardware's Gaussian table (hardware fact, published research) */
static const uint16_t GAUSS[512] = {
    0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
    0x001, 0x001, 0x001, 0x001, 0x001, 0x001, 0x001, 0x001, 0x001, 0x001, 0x001, 0x002, 0x002, 0x002, 0x002, 0x002,
    0x002, 0x002, 0x003, 0x003, 0x003, 0x003, 0x003, 0x004, 0x004, 0x004, 0x004, 0x004, 0x005, 0x005, 0x005, 0x005,
    0x006, 0x006, 0x006, 0x006, 0x007, 0x007, 0x007, 0x008, 0x008, 0x008, 0x009, 0x009, 0x009, 0x00A, 0x00A, 0x00A,
    0x00B, 0x00B, 0x00B, 0x00C, 0x00C, 0x00D, 0x00D, 0x00E, 0x00E, 0x00F, 0x00F, 0x00F, 0x010, 0x010, 0x011, 0x011,
    0x012, 0x013, 0x013, 0x014, 0x014, 0x015, 0x015, 0x016, 0x017, 0x017, 0x018, 0x018, 0x019, 0x01A, 0x01B, 0x01B,
    0x01C, 0x01D, 0x01D, 0x01E, 0x01F, 0x020, 0x020, 0x021, 0x022, 0x023, 0x024, 0x024, 0x025, 0x026, 0x027, 0x028,
    0x029, 0x02A, 0x02B, 0x02C, 0x02D, 0x02E, 0x02F, 0x030, 0x031, 0x032, 0x033, 0x034, 0x035, 0x036, 0x037, 0x038,
    0x03A, 0x03B, 0x03C, 0x03D, 0x03E, 0x040, 0x041, 0x042, 0x043, 0x045, 0x046, 0x047, 0x049, 0x04A, 0x04C, 0x04D,
    0x04E, 0x050, 0x051, 0x053, 0x054, 0x056, 0x057, 0x059, 0x05A, 0x05C, 0x05E, 0x05F, 0x061, 0x063, 0x064, 0x066,
    0x068, 0x06A, 0x06B, 0x06D, 0x06F, 0x071, 0x073, 0x075, 0x076, 0x078, 0x07A, 0x07C, 0x07E, 0x080, 0x082, 0x084,
    0x086, 0x089, 0x08B, 0x08D, 0x08F, 0x091, 0x093, 0x096, 0x098, 0x09A, 0x09C, 0x09F, 0x0A1, 0x0A3, 0x0A6, 0x0A8,
    0x0AB, 0x0AD, 0x0AF, 0x0B2, 0x0B4, 0x0B7, 0x0BA, 0x0BC, 0x0BF, 0x0C1, 0x0C4, 0x0C7, 0x0C9, 0x0CC, 0x0CF, 0x0D2,
    0x0D4, 0x0D7, 0x0DA, 0x0DD, 0x0E0, 0x0E3, 0x0E6, 0x0E9, 0x0EC, 0x0EF, 0x0F2, 0x0F5, 0x0F8, 0x0FB, 0x0FE, 0x101,
    0x104, 0x107, 0x10B, 0x10E, 0x111, 0x114, 0x118, 0x11B, 0x11E, 0x122, 0x125, 0x129, 0x12C, 0x130, 0x133, 0x137,
    0x13A, 0x13E, 0x141, 0x145, 0x148, 0x14C, 0x150, 0x153, 0x157, 0x15B, 0x15F, 0x162, 0x166, 0x16A, 0x16E, 0x172,
    0x176, 0x17A, 0x17D, 0x181, 0x185, 0x189, 0x18D, 0x191, 0x195, 0x19A, 0x19E, 0x1A2, 0x1A6, 0x1AA, 0x1AE, 0x1B2,
    0x1B7, 0x1BB, 0x1BF, 0x1C3, 0x1C8, 0x1CC, 0x1D0, 0x1D5, 0x1D9, 0x1DD, 0x1E2, 0x1E6, 0x1EB, 0x1EF, 0x1F3, 0x1F8,
    0x1FC, 0x201, 0x205, 0x20A, 0x20F, 0x213, 0x218, 0x21C, 0x221, 0x226, 0x22A, 0x22F, 0x233, 0x238, 0x23D, 0x241,
    0x246, 0x24B, 0x250, 0x254, 0x259, 0x25E, 0x263, 0x267, 0x26C, 0x271, 0x276, 0x27B, 0x280, 0x284, 0x289, 0x28E,
    0x293, 0x298, 0x29D, 0x2A2, 0x2A6, 0x2AB, 0x2B0, 0x2B5, 0x2BA, 0x2BF, 0x2C4, 0x2C9, 0x2CE, 0x2D3, 0x2D8, 0x2DC,
    0x2E1, 0x2E6, 0x2EB, 0x2F0, 0x2F5, 0x2FA, 0x2FF, 0x304, 0x309, 0x30E, 0x313, 0x318, 0x31D, 0x322, 0x326, 0x32B,
    0x330, 0x335, 0x33A, 0x33F, 0x344, 0x349, 0x34E, 0x353, 0x357, 0x35C, 0x361, 0x366, 0x36B, 0x370, 0x374, 0x379,
    0x37E, 0x383, 0x388, 0x38C, 0x391, 0x396, 0x39B, 0x39F, 0x3A4, 0x3A9, 0x3AD, 0x3B2, 0x3B7, 0x3BB, 0x3C0, 0x3C5,
    0x3C9, 0x3CE, 0x3D2, 0x3D7, 0x3DC, 0x3E0, 0x3E5, 0x3E9, 0x3ED, 0x3F2, 0x3F6, 0x3FB, 0x3FF, 0x403, 0x408, 0x40C,
    0x410, 0x415, 0x419, 0x41D, 0x421, 0x425, 0x42A, 0x42E, 0x432, 0x436, 0x43A, 0x43E, 0x442, 0x446, 0x44A, 0x44E,
    0x452, 0x455, 0x459, 0x45D, 0x461, 0x465, 0x468, 0x46C, 0x470, 0x473, 0x477, 0x47A, 0x47E, 0x481, 0x485, 0x488,
    0x48C, 0x48F, 0x492, 0x496, 0x499, 0x49C, 0x49F, 0x4A2, 0x4A6, 0x4A9, 0x4AC, 0x4AF, 0x4B2, 0x4B5, 0x4B7, 0x4BA,
    0x4BD, 0x4C0, 0x4C3, 0x4C5, 0x4C8, 0x4CB, 0x4CD, 0x4D0, 0x4D2, 0x4D5, 0x4D7, 0x4D9, 0x4DC, 0x4DE, 0x4E0, 0x4E3,
    0x4E5, 0x4E7, 0x4E9, 0x4EB, 0x4ED, 0x4EF, 0x4F1, 0x4F3, 0x4F5, 0x4F6, 0x4F8, 0x4FA, 0x4FB, 0x4FD, 0x4FF, 0x500,
    0x502, 0x503, 0x504, 0x506, 0x507, 0x508, 0x50A, 0x50B, 0x50C, 0x50D, 0x50E, 0x50F, 0x510, 0x511, 0x511, 0x512,
    0x513, 0x514, 0x514, 0x515, 0x516, 0x516, 0x517, 0x517, 0x517, 0x518, 0x518, 0x518, 0x518, 0x518, 0x519, 0x519,
};

/* the samples between a rate's steps (0: never), and its steps' phase against the counter */
static const uint16_t RATE_PERIOD[32] = {
    0, 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80,
    64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1,
};
static const uint16_t RATE_PHASE[32] = {
    0, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536,
    0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 0, 0,
};

/* v >> k rounding down, for a negative v too */
static int asr(int v, unsigned k)
{
    return v >= 0 ? v >> k : -((-v - 1) >> k) - 1;
}

static int clamp16(int v)
{
    return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}

/* the low 16 bits as a signed value */
static int wrap16(int v)
{
    v &= 0xFFFF;
    return v >= 0x8000 ? v - 0x10000 : v;
}

static int sreg(const PsnesDsp *d, unsigned r)
{
    return (int)(int8_t)d->reg[r];
}

int psnes_dsp_gauss(unsigned i)
{
    return i < 512u ? GAUSS[i] : 0;
}

/* a step of `rate` falls on this sample */
static int rate_due(const PsnesDsp *d, unsigned rate)
{
    if (rate == 0u)
        return 0;
    return (unsigned)(d->counter + RATE_PHASE[rate]) % RATE_PERIOD[rate] == 0u;
}

void psnes_dsp_reset(PsnesDsp *d, uint8_t *ram)
{
    memset(d, 0, sizeof *d);
    d->ram = ram;
    d->reg[R_FLG] = 0xE0u;
    d->noise = 0x4000;
}

uint8_t psnes_dsp_read(const PsnesDsp *d, unsigned addr)
{
    addr &= 0x7Fu;
    return addr == R_ENDX ? d->endx : d->reg[addr];
}

void psnes_dsp_write(PsnesDsp *d, unsigned addr, uint8_t v)
{
    addr &= 0x7Fu;
    d->reg[addr] = v;
    if (addr == R_KON)
        d->new_kon = v;
    else if (addr == R_ENDX) {
        d->endx = 0;
        d->reg[addr] = 0;
    }
}

static uint16_t dir_word(const PsnesDsp *d, unsigned voice, unsigned at)
{
    unsigned a = ((unsigned)d->reg[R_DIR] * 0x100u + (unsigned)d->reg[voice * 16u + V_SRCN] * 4u + at) & 0xFFFFu;
    return (uint16_t)(d->ram[a] | (d->ram[(a + 1u) & 0xFFFFu] << 8));
}

/* four more samples of the voice's BRR data into its window */
static void decode(PsnesDsp *d, unsigned n)
{
    PsnesVoice *v = &d->v[n];
    unsigned header = d->ram[v->brr];
    unsigned shift = header >> 4, filter = (header >> 2) & 3u;
    int i;
    if (v->brr_offset == 1 && (header & 1u))
        d->endx |= (uint8_t)(1u << n);
    for (i = 0; i < 4; i++) {
        unsigned byte = d->ram[(v->brr + (unsigned)v->brr_offset + (unsigned)(i >> 1)) & 0xFFFFu];
        int nib = (int)((i & 1) ? (byte & 15u) : (byte >> 4));
        int s, p1, p2;
        if (nib >= 8)
            nib -= 16;
        s = shift <= 12u ? asr(nib * (1 << shift), 1u) : (nib < 0 ? -2048 : 0);
        p1 = v->buf[(v->buf_pos + i + 11) % 12];
        p2 = v->buf[(v->buf_pos + i + 10) % 12];
        if (filter == 1u)
            s += p1 + asr(-p1, 4u);
        else if (filter == 2u)
            s += p1 * 2 + asr(-p1 * 3, 5u) - p2 + asr(p2, 4u);
        else if (filter == 3u)
            s += p1 * 2 + asr(-p1 * 13, 6u) - p2 + asr(p2 * 3, 4u);
        s = clamp16(s);
        s = asr(wrap16(s * 2), 1u);    /* to 15 bits, the top bit lost */
        v->buf[v->buf_pos + i] = (int16_t)s;
        v->buf[v->buf_pos + i + 12] = (int16_t)s;
    }
    v->buf_pos = (v->buf_pos + 4) % 12;
    v->brr_offset += 2;
    if (v->brr_offset >= 9) {
        v->brr_offset = 1;
        if (header & 1u) {
            v->brr = dir_word(d, n, 2u);
            if (!(header & 2u)) {
                v->mode = RELEASE;
                v->env = 0;
            }
        } else
            v->brr = (uint16_t)((v->brr + 9u) & 0xFFFFu);
    }
}

static void envelope(PsnesDsp *d, unsigned n)
{
    PsnesVoice *v = &d->v[n];
    unsigned adsr1 = d->reg[n * 16u + V_ADSR1], data, rate;
    int env = v->env;
    if (v->mode == RELEASE) {
        env -= 8;
        v->env = env < 0 ? 0 : env;
        return;
    }
    if (adsr1 & 0x80u) {
        data = d->reg[n * 16u + V_ADSR2];
        if (v->mode == ATTACK) {
            rate = (adsr1 & 15u) * 2u + 1u;
            env += rate < 31u ? 0x20 : 0x400;
        } else {
            env -= asr(env - 1, 8u) + 1;
            rate = v->mode == DECAY ? ((adsr1 >> 4) & 7u) * 2u + 16u : data & 31u;
        }
    } else {
        data = d->reg[n * 16u + V_GAIN];
        if (!(data & 0x80u)) {
            env = (int)data * 16;
            rate = 31u;
        } else {
            rate = data & 31u;
            switch ((data >> 5) & 3u) {
            case 0:
                env -= 0x20;
                break;
            case 1:
                env -= asr(env - 1, 8u) + 1;
                break;
            case 2:
                env += 0x20;
                break;
            default:
                env += (unsigned)v->hidden >= 0x600u ? 8 : 0x20;
                break;
            }
        }
    }
    if (v->mode == DECAY && asr(env, 8u) == (int)(data >> 5))
        v->mode = SUSTAIN;
    v->hidden = env & 0x7FF;
    if (env < 0 || env > 0x7FF) {
        env = env < 0 ? 0 : 0x7FF;
        if (v->mode == ATTACK)
            v->mode = DECAY;
    }
    if (rate_due(d, rate))
        v->env = env;
}

static void key_on(PsnesDsp *d, unsigned n)
{
    PsnesVoice *v = &d->v[n];
    v->kon_delay = 5;
    v->mode = ATTACK;
    d->endx = (uint8_t)(d->endx & ~(1u << n));
}

static void voice(PsnesDsp *d, unsigned n, int prev_out)
{
    PsnesVoice *v = &d->v[n];
    unsigned base = n * 16u;
    int pitch = (int)(((d->reg[base + V_PITCHH] & 0x3Fu) << 8) | d->reg[base + V_PITCHL]);
    int out;
    if (n > 0u && (d->reg[R_PMON] & (1u << n)))
        pitch = asr(pitch * (asr(prev_out, 4u) + 0x400), 10u);
    if (v->kon_delay > 0) {
        if (v->kon_delay == 5) {
            v->brr = dir_word(d, n, 0u);
            v->brr_offset = 1;
            v->buf_pos = 0;
        }
        v->env = 0;
        v->hidden = 0;
        v->kon_delay--;
        v->interp = (v->kon_delay & 3) ? 0x4000 : 0;
        pitch = 0;
    }
    if (d->reg[R_NON] & (1u << n))
        out = asr(wrap16(d->noise * 2), 1u);
    else {
        unsigned i = ((unsigned)v->interp >> 4) & 0xFFu;
        const int16_t *in = &v->buf[v->buf_pos + (v->interp >> 12)];
        out = asr(GAUSS[0xFFu - i] * in[0], 10u);
        out += asr(GAUSS[0x1FFu - i] * in[1], 10u);
        out += asr(GAUSS[0x100u + i] * in[2], 10u);
        out = wrap16(out);
        out += asr(GAUSS[i] * in[3], 10u);
        out = asr(clamp16(out), 1u);
    }
    v->out = asr(out * v->env, 11u);
    d->reg[base + V_ENVX] = (uint8_t)(v->env >> 4);
    d->reg[base + V_OUTX] = (uint8_t)(asr(v->out, 7u) & 0xFF);
    if (d->reg[R_FLG] & FLG_RESET) {
        v->mode = RELEASE;
        v->env = 0;
    }
    if (v->kon_delay == 0)
        envelope(d, n);
    v->interp += pitch;
    if (v->interp > 0x7FFF)
        v->interp = 0x7FFF;
    if (v->interp >= 0x4000) {
        decode(d, n);
        v->interp &= 0x3FFF;
    }
}

/* the FIR's output for one side: the seven oldest taps' sum wraps, the newest's addition saturates */
static int fir(const PsnesDsp *d, int side)
{
    int s = 0, k;
    for (k = 0; k < 7; k++)
        s += asr(d->fir[side][(d->fir_pos + 1 + k) & 7] * sreg(d, (unsigned)k * 16u + R_FIR), 6u);
    s = wrap16(s);
    s += asr(d->fir[side][d->fir_pos] * sreg(d, 7u * 16u + R_FIR), 6u);
    return clamp16(s);
}

void psnes_dsp_sample(PsnesDsp *d, int16_t *left, int16_t *right)
{
    int main_l = 0, main_r = 0, echo_l = 0, echo_r = 0, prev = 0, fl, fr, ol, or_;
    unsigned n, addr;
    if (--d->counter < 0)
        d->counter = COUNTER_RANGE - 1;
    if (rate_due(d, d->reg[R_FLG] & 31u))
        d->noise = (d->noise >> 1) | (((d->noise << 14) ^ (d->noise << 13)) & 0x4000);
    d->every_other ^= 1;
    if (d->every_other) {
        uint8_t kon = d->new_kon;
        d->new_kon = 0;
        for (n = 0; n < 8u; n++) {
            if (d->reg[R_KOFF] & (1u << n))
                d->v[n].mode = RELEASE;
            if (kon & (1u << n))
                key_on(d, n);
        }
    }
    for (n = 0; n < 8u; n++) {
        int s;
        voice(d, n, prev);
        prev = d->v[n].out;
        s = d->v[n].out;
        main_l = clamp16(main_l + asr(s * sreg(d, n * 16u + V_VOLL), 6u));
        main_r = clamp16(main_r + asr(s * sreg(d, n * 16u + V_VOLR), 6u));
        if (d->reg[R_EON] & (1u << n)) {
            echo_l = clamp16(echo_l + asr(s * sreg(d, n * 16u + V_VOLL), 6u));
            echo_r = clamp16(echo_r + asr(s * sreg(d, n * 16u + V_VOLR), 6u));
        }
    }
    /* the echo: this sample's entry is read, filtered and replaced */
    addr = ((unsigned)d->reg[R_ESA] * 0x100u + (unsigned)d->echo_offset) & 0xFFFFu;
    d->fir_pos = (d->fir_pos + 1) & 7;
    d->fir[0][d->fir_pos] = asr(wrap16(d->ram[addr] | (d->ram[(addr + 1u) & 0xFFFFu] << 8)), 1u);
    d->fir[1][d->fir_pos] = asr(wrap16(d->ram[(addr + 2u) & 0xFFFFu] | (d->ram[(addr + 3u) & 0xFFFFu] << 8)), 1u);
    fl = fir(d, 0);
    fr = fir(d, 1);
    ol = clamp16(asr(main_l * sreg(d, R_MVOLL), 7u) + asr(fl * sreg(d, R_EVOLL), 7u));
    or_ = clamp16(asr(main_r * sreg(d, R_MVOLR), 7u) + asr(fr * sreg(d, R_EVOLR), 7u));
    echo_l = clamp16(echo_l + asr(fl * sreg(d, R_EFB), 7u));
    echo_r = clamp16(echo_r + asr(fr * sreg(d, R_EFB), 7u));
    if (!(d->reg[R_FLG] & FLG_ECHO_OFF)) {
        /* 15 bits in the top of the word, bit 0 clear */
        unsigned wl = (unsigned)echo_l & 0xFFFEu, wr = (unsigned)echo_r & 0xFFFEu;
        d->ram[addr] = (uint8_t)(wl & 0xFFu);
        d->ram[(addr + 1u) & 0xFFFFu] = (uint8_t)(wl >> 8);
        d->ram[(addr + 2u) & 0xFFFFu] = (uint8_t)(wr & 0xFFu);
        d->ram[(addr + 3u) & 0xFFFFu] = (uint8_t)(wr >> 8);
    }
    if (d->echo_offset == 0)
        d->echo_length = (d->reg[R_EDL] & 15) << 11;
    d->echo_offset += 4;
    if (d->echo_offset >= d->echo_length)
        d->echo_offset = 0;
    if (d->reg[R_FLG] & FLG_MUTE) {
        ol = 0;
        or_ = 0;
    }
    /* the chip's output stage inverts the phase */
    *left = (int16_t)(~ol);
    *right = (int16_t)(~or_);
}
