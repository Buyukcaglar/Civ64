/*
 * pdos_snd.c - a DOS sound driver on the DOS clock (pdos_snd.h; OPT-AUDIO-IBM-02/03;
 * docs/dos-audio-ibm-record.md).  The load follows R:0000:0A76 (the load module at a segment, MZ relocations
 * added) and R:0000:0B70 (the function table at 0032h, its segment the word 0028h); the calls are far cdecl
 * (DRIVER.md 1.6).  The PIT model is the 8253/8254's mode 3 (PC fact): the control word sets the output high
 * and stops the count; the first count starts one clock later with a high half of (N + 1) / 2 clocks, then a
 * low half of N / 2; a count written while counting is loaded at the end of the half under way; gate low holds
 * the output high, gate high restarts the count.  The Tandy chip (OPT-AUDIO-TANDY-02/03): the SN76489 family's
 * register set and dividers (PC fact; pdos_snd.h PdosPsg), clocked from the same 14.31818 MHz crystal as the PIT, so
 * one PIT clock is three PSG clocks and a divider tick (16 PSG clocks) falls on the PIT clock where it is due (at
 * most a third of a PIT clock early, 0.28 us).  Its noise register is the TI SN76489's (15 bits, taps 0 and 1); the
 * Tandy models' own chips (NCR 8496, TI SN76496) may differ in the noise's colour.  The AdLib card
 * (OPT-AUDIO-ADLIB-02/03): the YM3812 (pdos_opl.c) on its own 3.579545 MHz crystal, taken as exactly 3 PIT clocks a
 * chip clock, so a chip sample is 24 PIT clocks, held until the next (the card's DAC); 388h latches the register
 * and reads the status, 389h writes it; the card's other ports and every port not decoded read FFh.  The MPU-401
 * (OPT-AUDIO-MT32-02; docs/dos-audio-mt32-record.md 3): it starts in its intelligent mode, where every command
 * queues an acknowledge (FEh) and 330h writes are not MIDI; 3Fh enters the UART mode, where only a reset (FFh) is
 * taken, without an acknowledge (the MPU-401's documented UART mode); 331h reads bit 7 clear while a byte waits,
 * bit 6 set while the MIDI line has a byte waiting behind the one it sends (10 bits at 31,250 baud).  The driver's
 * time within a call is its instruction count at PDOS_SND_MPU_INSN, from the later of the rendered time and the
 * previous call's end, so its bytes keep their order and spacing; PIT channel 0 counts in mode 3 at the DOS game's
 * divisor (17,024, a quarter in the fast mode; TIMING.md 2.2) in phase with the frames, its latch command and
 * low-then-high reads as the 8254's.  The PC-9801-26 (OPT-AUDIO-PC98-03; docs/pc98-audio-record.md): the YM2203
 * (pdos_opn.c) on its 3.9936 MHz master clock, a sample every 72 of its clocks (21.51 PIT clocks: the sample's
 * time is kept exactly, each sample held from the PIT clock it begins in until the next); 188h latches the
 * register and reads the status, 18Ah writes it (and reads an SSG register); the frame is the PC-98's VSYNC, where
 * the PC-98 game calls S#3 and nothing else.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_snd.h"

#define SKIP_FRAMES 7u           /* DGROUP:005E's start value (TIMING.md 2.5 step 5) */
#define DC_HZ 10.0               /* the DC-blocking filter's corner */
#define LEVEL 20000.0            /* the speaker: the PCM value of a level step of 1 */

/* the PSG's channel swing by attenuation: PDOS_SND_PSG_AMP * 10^(-a/10) (2 dB a step), 15 off */
static const uint16_t PSG_ATT[16] = {10000u, 7943u, 6310u, 5012u, 3981u, 3162u, 2512u, 1995u,
                                     1585u, 1259u, 1000u, 794u, 631u, 501u, 398u, 0u};

static uint16_t rd16(const uint8_t *b, size_t o)
{
    return (uint16_t)(b[o] | (b[o + 1u] << 8));
}

/* ---- the output -------------------------------------------------------------------------------------- */

static void put_sample(PdosSnd *s)
{
    double x = (double)s->acc / (double)PDOS_SND_PIT_HZ;   /* the speaker's level (0..1), else PCM */
    double y = x - s->dc_x + (1.0 - 2.0 * 3.14159265358979 * DC_HZ / (double)s->rate) * s->dc_y;
    double v = y * (s->device == PDOS_SND_SPEAKER ? LEVEL : s->device == PDOS_SND_OPN ? PDOS_SND_OPN_GAIN : 1.0);
    s->dc_x = x;
    s->dc_y = y;
    if (v > 32767.0) {
        v = 32767.0;
    } else if (v < -32768.0) {
        v = -32768.0;
    }
    if (s->out_n < s->out_max) {
        s->out[s->out_n++] = (int16_t)(v < 0.0 ? v - 0.5 : v + 0.5);
    }
    s->acc = 0;
    s->sample_end += PDOS_SND_PIT_HZ;
}

/* the device level `level` from the rendered time to clock `to` */
static void emit(PdosSnd *s, int32_t level, uint64_t to)
{
    uint64_t u1 = to * s->rate;
    while (s->units < u1) {
        uint64_t end = u1 < s->sample_end ? u1 : s->sample_end;
        s->acc += (int64_t)level * (int64_t)(end - s->units);
        s->units = end;
        if (s->units == s->sample_end) {
            put_sample(s);
        }
    }
}

/* ---- the PC speaker ------------------------------------------------------------------------------------ */

static int spk_counting(const PdosSpk *k)
{
    return k->count != 0u && (k->port61 & 1u) != 0u;
}

static int spk_level(const PdosSpk *k)
{
    return (k->port61 & 2u) != 0u && k->out;
}

static uint32_t spk_half(const PdosSpk *k)
{
    uint32_t n = k->count < 2u ? 2u : k->count;
    return k->out ? (n + 1u) / 2u : n / 2u;
}

/* the speaker up to clock `to` */
static void spk_advance(PdosSnd *s, uint64_t to)
{
    PdosSpk *k = &s->spk;
    while (spk_counting(k) && k->edge <= to) {
        emit(s, spk_level(k), k->edge);
        s->now = k->edge;
        k->out = !k->out;
        if (k->pending != 0u) {
            k->count = k->pending;
            k->pending = 0;
        }
        k->edge += spk_half(k);
    }
    emit(s, spk_level(k), to);
    s->now = to;
}

static void spk_start(PdosSpk *k, uint64_t now)
{
    k->out = 1;
    k->edge = now + 1u + spk_half(k);
}

static void spk_out(PdosSnd *s, uint16_t port, uint8_t v)
{
    PdosSpk *k = &s->spk;
    if (port == 0x61u) {
        int gate_was = (k->port61 & 1u) != 0u;
        k->port61 = v;
        if ((v & 1u) == 0u) {
            k->out = 1;                         /* gate low: output high */
        } else if (!gate_was && k->count != 0u) {
            spk_start(k, s->now);               /* gate high: the count restarts */
        }
    } else if (port == 0x43u) {
        if ((v >> 6) == 2u && ((v >> 4) & 3u) != 0u) {   /* channel 2, not a latch command */
            k->access = (uint8_t)((v >> 4) & 3u);
            k->lo_next = 0;
            k->count = 0;
            k->pending = 0;
            k->out = 1;
        }
    } else if (port == 0x42u && k->access != 0u) {
        uint32_t n;
        if (k->access == 3u && !k->lo_next) {
            k->lo = v;
            k->lo_next = 1;
            return;
        }
        n = k->access == 1u ? v : k->access == 2u ? ((uint32_t)v << 8) : (k->lo | ((uint32_t)v << 8));
        k->lo_next = 0;
        if (n == 0u) {
            n = 65536u;
        }
        if (k->count == 0u) {
            k->count = n;
            if ((k->port61 & 1u) != 0u) {
                spk_start(k, s->now);
            }
        } else {
            k->pending = n;
        }
    }
}

/* ---- the Tandy chip ------------------------------------------------------------------------------------- */

static void psg_reset(PdosPsg *g)
{
    unsigned i;
    memset(g, 0, sizeof *g);
    for (i = 0; i < 4u; i++) {
        g->atten[i] = 15u;
        g->count[i] = 1u;
    }
    g->lfsr = 0x4000u;
}

static int32_t psg_level(const PdosPsg *g)
{
    int32_t v = 0;
    unsigned i;
    for (i = 0; i < 4u; i++) {
        if (g->out[i]) {
            v += (int32_t)((uint32_t)PSG_ATT[g->atten[i] & 15u] * PDOS_SND_PSG_AMP / 10000u);
        }
    }
    return v;
}

/* the noise register's shift: white noise feeds back bit 0 xor bit 1, periodic noise bit 0 */
static void psg_shift(PdosPsg *g)
{
    unsigned in = (g->noise & 4u) != 0u ? ((g->lfsr ^ (g->lfsr >> 1)) & 1u) : (g->lfsr & 1u);
    g->lfsr = (uint16_t)((g->lfsr >> 1) | (in << 14));
    g->out[3] = (uint8_t)(g->lfsr & 1u);
}

static void psg_noise(PdosPsg *g, uint8_t v)
{
    g->noise = (uint8_t)(v & 7u);
    g->lfsr = 0x4000u;                          /* a write of the control resets the register */
}

/* one divider tick (16 PSG clocks): a tone output flips after its period; the noise shifts on the rising edge of
 * its divider (16, 32 or 64 ticks a half) or of tone 2 */
static void psg_tick(PdosPsg *g)
{
    unsigned i;
    for (i = 0; i < 3u; i++) {
        if (g->count[i] <= 1u) {
            g->count[i] = g->period[i] == 0u ? 1024u : g->period[i];
            g->out[i] = (uint8_t)(g->out[i] ^ 1u);
            if (i == 2u && (g->noise & 3u) == 3u && g->out[2]) {
                psg_shift(g);
            }
        } else {
            g->count[i]--;
        }
    }
    if ((g->noise & 3u) != 3u) {
        if (g->count[3] <= 1u) {
            g->count[3] = (uint16_t)(16u << (g->noise & 3u));
            g->flip = (uint8_t)(g->flip ^ 1u);
            if (g->flip) {
                psg_shift(g);
            }
        } else {
            g->count[3]--;
        }
    }
}

static void psg_write(PdosPsg *g, uint8_t v)
{
    unsigned ch;
    if ((v & 0x80u) != 0u) {
        g->latch = (uint8_t)((v >> 4) & 7u);
    }
    ch = g->latch >> 1;
    if ((g->latch & 1u) != 0u) {
        g->atten[ch] = (uint8_t)(v & 15u);
    } else if (ch == 3u) {
        psg_noise(g, v);
    } else if ((v & 0x80u) != 0u) {
        g->period[ch] = (uint16_t)((g->period[ch] & 0x3F0u) | (v & 15u));
    } else {
        g->period[ch] = (uint16_t)((g->period[ch] & 15u) | ((unsigned)(v & 0x3Fu) << 4));
    }
}

/* the chip up to clock `to` */
static void psg_advance(PdosSnd *s, uint64_t to)
{
    PdosPsg *g = &s->psg;
    while (s->now < to) {
        uint64_t left = (16u - g->phase + PDOS_SND_PSG_PER_PIT - 1u) / PDOS_SND_PSG_PER_PIT;   /* to the next tick */
        if (s->now + left > to) {
            emit(s, psg_level(g), to);
            g->phase += (unsigned)(to - s->now) * PDOS_SND_PSG_PER_PIT;
            s->now = to;
            return;
        }
        emit(s, psg_level(g), s->now + left);
        s->now += left;
        g->phase = g->phase + (unsigned)left * PDOS_SND_PSG_PER_PIT - 16u;
        psg_tick(g);
    }
}

/* ---- the AdLib card ------------------------------------------------------------------------------------ */

/* the chip up to clock `to`: each sample held for its 24 PIT clocks */
static void opl_advance(PdosSnd *s, uint64_t to)
{
    while (s->now < to) {
        uint64_t left = PDOS_OPL_SAMPLE_PIT - s->opl_phase;
        if (s->now + left > to) {
            emit(s, s->opl_out, to);
            s->opl_phase += (unsigned)(to - s->now);
            s->now = to;
            return;
        }
        emit(s, s->opl_out, s->now + left);
        s->now += left;
        s->opl_phase = 0;
        s->opl_out = pdos_opl_sample(&s->opl);
    }
}

/* ---- the PC-9801-26 ------------------------------------------------------------------------------------ */

#define OPN_PIT_U ((uint64_t)PDOS_OPN_CLOCK)                                 /* a PIT clock */
#define OPN_SAMPLE_U ((uint64_t)PDOS_OPN_SAMPLE_CLOCKS * PDOS_SND_PIT_HZ)    /* a chip sample */

/* the chip up to clock `to`: each sample held from the PIT clock it begins in */
static void opn_advance(PdosSnd *s, uint64_t to)
{
    while (s->now < to) {
        uint64_t left = (OPN_SAMPLE_U - s->opn_phase + OPN_PIT_U - 1u) / OPN_PIT_U;
        if (s->now + left > to) {
            emit(s, s->opn_out, to);
            s->opn_phase += (to - s->now) * OPN_PIT_U;
            s->now = to;
            return;
        }
        emit(s, s->opn_out, s->now + left);
        s->now += left;
        s->opn_phase += left * OPN_PIT_U - OPN_SAMPLE_U;
        s->opn_out = pdos_opn_sample(&s->opn);
    }
}

/* ---- the MPU-401 ---------------------------------------------------------------------------------------- */

/* the driver's time: the instruction clock */
static uint64_t cpu_now(const PdosSnd *s)
{
    return s->mpu.cpu_at + (uint64_t)(uint32_t)(s->x86.steps - s->mpu.steps0) * PDOS_SND_MPU_INSN;
}

/* PIT channel 0's count at clock t: mode 3 counts down by 2 a clock from the divisor, twice a period */
static uint16_t pit0_count(const PdosSnd *s, uint64_t t)
{
    uint32_t n = s->fast ? PDOS_SND_FRAME / PDOS_SND_K : PDOS_SND_FRAME;
    return (uint16_t)(n - 2u * (uint32_t)(t % (n / 2u)));
}

static uint8_t pit0_read(PdosSnd *s)
{
    PdosMpu *u = &s->mpu;
    uint16_t c = u->latched ? u->latch : pit0_count(s, cpu_now(s));
    uint8_t v = (uint8_t)(u->hi ? c >> 8 : c & 0xFFu);
    if (u->hi) {
        u->latched = 0;
    }
    u->hi = (uint8_t)(u->hi ^ 1u);
    return v;
}

/* the MIDI line has a byte waiting behind the one it sends: the MPU-401 takes no more (status bit 6) */
static int mpu_busy(const PdosSnd *s)
{
    return s->mpu.wire > cpu_now(s) * PDOS_SND_MIDI_UNIT + PDOS_SND_PIT_HZ;
}

/* a MIDI byte to the line, after the bytes before it */
static void mpu_send(PdosSnd *s, uint8_t b)
{
    PdosMpu *u = &s->mpu;
    uint64_t at = cpu_now(s) * PDOS_SND_MIDI_UNIT;
    PdosMidi *e;
    if (u->wire < at) {
        u->wire = at;
    }
    u->wire += PDOS_SND_PIT_HZ;
    if (u->n == PDOS_SND_MIDI_MAX) {
        u->lost++;
        return;
    }
    e = &u->midi[(u->head + u->n) % PDOS_SND_MIDI_MAX];
    e->t = (u->wire + PDOS_SND_MIDI_UNIT - 1u) / PDOS_SND_MIDI_UNIT;
    e->b = b;
    u->n++;
}

static uint8_t mpu_in(PdosSnd *s, uint16_t port)
{
    PdosMpu *u = &s->mpu;
    if (port == 0x331u) {
        return (uint8_t)(0x3Fu | (u->ack ? 0u : 0x80u) | (mpu_busy(s) ? 0x40u : 0u));
    }
    if (port == 0x330u && u->ack) {
        u->ack = 0;
        return 0xFEu;
    }
    if (port == 0x40u) {
        return pit0_read(s);
    }
    return 0xFFu;
}

static void mpu_out(PdosSnd *s, uint16_t port, uint8_t v)
{
    PdosMpu *u = &s->mpu;
    if (port == 0x331u) {
        if (u->uart) {
            u->uart = (uint8_t)(v != 0xFFu);    /* the reset leaves the UART mode, without an acknowledge */
        } else {
            u->uart = (uint8_t)(v == 0x3Fu);
            u->ack = 1;
        }
    } else if (port == 0x330u && u->uart) {
        mpu_send(s, v);
    } else if (port == 0x43u && (v & 0xF0u) == 0u) {    /* channel 0's latch command */
        u->latch = pit0_count(s, cpu_now(s));
        u->latched = 1;
        u->hi = 0;
    }
}

/* after a failed call: all notes off on the 16 channels (the machine is silent from then) */
static void mpu_silence(PdosSnd *s)
{
    unsigned ch;
    if (s->mpu.uart) {
        for (ch = 0; ch < 16u; ch++) {
            mpu_send(s, (uint8_t)(0xB0u + ch));
            mpu_send(s, 0x7Bu);
            mpu_send(s, 0u);
        }
    }
}

/* the rendering up to clock `to`: the bytes received by then go to the sink at their clocks */
static void mpu_advance(PdosSnd *s, uint64_t to)
{
    PdosMpu *u = &s->mpu;
    while (u->n > 0u && u->midi[u->head].t <= to) {
        const PdosMidi *e = &u->midi[u->head];
        if (e->t > s->now) {
            emit(s, 0, e->t);
            s->now = e->t;
        }
        if (u->sink != NULL) {
            u->sink(u->sink_ctx, e->t, e->b);
        }
        u->head = (u->head + 1u) % PDOS_SND_MIDI_MAX;
        u->n--;
    }
    emit(s, 0, to);
    s->now = to;
}

void pdos_snd_midi_sink(PdosSnd *s, void (*fn)(void *ctx, uint64_t t, uint8_t b), void *ctx)
{
    s->mpu.sink = fn;
    s->mpu.sink_ctx = ctx;
}

/* the device up to clock `to` */
static void dev_advance(PdosSnd *s, uint64_t to)
{
    if (s->device == PDOS_SND_TANDY) {
        psg_advance(s, to);
    } else if (s->device == PDOS_SND_ADLIB) {
        opl_advance(s, to);
    } else if (s->device == PDOS_SND_MPU) {
        mpu_advance(s, to);
    } else if (s->device == PDOS_SND_OPN) {
        opn_advance(s, to);
    } else {
        spk_advance(s, to);
    }
}

/* ---- the driver ------------------------------------------------------------------------------------------ */

static uint8_t hook_in(void *ctx, uint16_t port)
{
    PdosSnd *s = (PdosSnd *)ctx;
    if (s->device == PDOS_SND_SPEAKER && port == 0x61u) {
        return s->spk.port61;
    }
    if (s->device == PDOS_SND_ADLIB && port == 0x388u) {
        s->bus += PDOS_SND_ADLIB_BUS;
        return pdos_opl_status(&s->opl, s->now + s->bus);
    }
    if (s->device == PDOS_SND_MPU) {
        return mpu_in(s, port);
    }
    if (s->device == PDOS_SND_OPN && port == 0x188u) {
        return pdos_opn_status(&s->opn);
    }
    if (s->device == PDOS_SND_OPN && port == 0x18Au) {
        return pdos_opn_read(&s->opn, s->opn_index);
    }
    return 0xFFu;
}

static void hook_out(void *ctx, uint16_t port, uint8_t v)
{
    PdosSnd *s = (PdosSnd *)ctx;
    if (s->device == PDOS_SND_SPEAKER) {
        spk_advance(s, s->now);
        spk_out(s, port, v);
    } else if (s->device == PDOS_SND_TANDY && port == 0xC0u) {
        psg_write(&s->psg, v);
    } else if (s->device == PDOS_SND_ADLIB && port == 0x388u) {
        s->opl_index = v;
    } else if (s->device == PDOS_SND_ADLIB && port == 0x389u) {
        pdos_opl_write(&s->opl, s->opl_index, v, s->now + s->bus);
    } else if (s->device == PDOS_SND_MPU) {
        mpu_out(s, port, v);
    } else if (s->device == PDOS_SND_OPN && port == 0x188u) {
        s->opn_index = v;
    } else if (s->device == PDOS_SND_OPN && port == 0x18Au) {
        pdos_opn_write(&s->opn, s->opn_index, v);
    }
}

/* INT 1Ah AH = 81h (TSOUND's S#0: the Tandy 1000 SL/TL BIOS's DAC query; PC fact): left as a machine without that
 * DAC answers it, registers unchanged; the byte S#0 sets from it (DGROUP:00FB) is never read (CVL listing) */
static int hook_intr(void *ctx, PdosX86 *m, uint8_t n)
{
    (void)ctx;
    return n == 0x1Au && (m->r[PDOS_AX] >> 8) == 0x81u;
}

void pdos_snd_port_out(PdosSnd *s, uint16_t port, uint8_t v)
{
    if (s->mem != NULL) {
        hook_out(s, port, v);
    }
}

static uint16_t call(PdosSnd *s, unsigned fn, const uint16_t *args, unsigned nargs, int *rc)
{
    int r;
    if (s->fault != 0) {
        *rc = s->fault;
        return 0;
    }
    s->x86.s[PDOS_SS] = PDOS_SND_STACK_SEG;
    s->x86.s[PDOS_DS] = PDOS_SND_STACK_SEG;
    s->x86.r[PDOS_SP] = 0xFFF0u;
    if (s->mpu.cpu_at < s->now) {
        s->mpu.cpu_at = s->now;                 /* the driver's time: on from the rendered time or its last call */
    }
    s->mpu.steps0 = s->x86.steps;
    r = pdos_x86_farcall(&s->x86, s->code_seg, s->fn[fn], args, nargs,
                         fn == 0u ? PDOS_SND_OPEN_BUDGET : PDOS_SND_BUDGET);
    s->mpu.cpu_at = cpu_now(s);
    s->mpu.steps0 = s->x86.steps;
    s->calls++;
    *rc = r;
    if (r != PDOS_X86_OK) {
        s->fault = r;
        s->spk.port61 = (uint8_t)(s->spk.port61 & 0xFCu);   /* silent from now on */
        memset(s->psg.atten, 15, sizeof s->psg.atten);
        pdos_opl_reset(&s->opl);
        pdos_opn_reset(&s->opn);
        s->opn_out = 0;
        if (s->device == PDOS_SND_MPU) {
            mpu_silence(s);
        }
        return 0;
    }
    return s->x86.r[PDOS_AX];
}

int pdos_snd_open(PdosSnd *s, const uint8_t *cvl, size_t size, int device, uint32_t rate)
{
    size_t header;
    size_t end;
    size_t len;
    size_t relocs;
    size_t table;
    size_t i;
    uint32_t base = (uint32_t)PDOS_SND_SEG << 4;
    uint16_t found;
    int rc;
    memset(s, 0, sizeof *s);
    if (device < PDOS_SND_SPEAKER || device > PDOS_SND_OPN || rate < 8000u || rate > 192000u) {
        return PDOS_SND_DEVICE;
    }
    if (cvl == NULL || size < 0x40u || cvl[0] != 'M' || cvl[1] != 'Z') {
        return PDOS_SND_MALFORMED;
    }
    header = (size_t)rd16(cvl, 8) * 16u;
    end = (size_t)rd16(cvl, 4) * 512u;
    if (rd16(cvl, 2) != 0u) {
        if (rd16(cvl, 2) >= 512u || end < 512u) {
            return PDOS_SND_MALFORMED;
        }
        end -= 512u - rd16(cvl, 2);
    }
    if (header < 0x1Cu || end > size || end <= header) {
        return PDOS_SND_MALFORMED;
    }
    len = end - header;
    relocs = rd16(cvl, 6);
    table = rd16(cvl, 0x18);
    if (len < 0x32u + 2u * PDOS_SND_SLOTS || len > 0x60000u || table + 4u * relocs > header ||
        rd16(cvl + header, 0x2E) != 100u || rd16(cvl + header, 0x30) != PDOS_SND_SLOTS) {
        return PDOS_SND_MALFORMED;
    }
    s->mem = (uint8_t *)host_alloc(PDOS_X86_MEM);
    memcpy(s->mem + base, cvl + header, len);
    for (i = 0; i < relocs; i++) {
        size_t at = (size_t)rd16(cvl, table + 4u * i + 2u) * 16u + rd16(cvl, table + 4u * i);
        uint16_t w;
        if (at + 2u > len) {
            host_free(s->mem);
            s->mem = NULL;
            return PDOS_SND_MALFORMED;
        }
        w = (uint16_t)(rd16(s->mem + base, at) + PDOS_SND_SEG);
        s->mem[base + at] = (uint8_t)(w & 0xFFu);
        s->mem[base + at + 1u] = (uint8_t)(w >> 8);
    }
    s->code_seg = rd16(s->mem + base, 0x28);
    for (i = 0; i < PDOS_SND_SLOTS; i++) {
        s->fn[i] = rd16(s->mem + base, 0x32u + 2u * i);
        if (((size_t)(uint16_t)(s->code_seg - PDOS_SND_SEG) << 4) + s->fn[i] >= len) {
            host_free(s->mem);
            s->mem = NULL;
            return PDOS_SND_MALFORMED;
        }
    }
    s->device = device;
    if (device == PDOS_SND_MPU) {
        s->mpu.midi = (PdosMidi *)host_alloc(PDOS_SND_MIDI_MAX * sizeof *s->mpu.midi);
    }
    psg_reset(&s->psg);
    pdos_opl_reset(&s->opl);
    pdos_opn_reset(&s->opn);
    s->rate = rate;
    s->sample_end = PDOS_SND_PIT_HZ;
    s->skip = SKIP_FRAMES;
    s->frame_at = device == PDOS_SND_OPN ? PDOS_SND_PC98_FRAME : PDOS_SND_FRAME;
    s->x86.mem = s->mem;
    s->x86.in = hook_in;
    s->x86.out = hook_out;
    s->x86.intr = hook_intr;
    s->x86.ctx = s;
    s->x86.fl = PDOS_IF;
    found = call(s, 0, NULL, 0, &rc);
    if (rc != PDOS_X86_OK || (device != PDOS_SND_SPEAKER && device != PDOS_SND_TANDY && found != 0u)) {
        pdos_snd_close(s);                      /* ASOUND: 41h, no card; RSOUND: 52h, no MPU-401; YSOUND: 0 */
        return PDOS_SND_FAILED;
    }
    return PDOS_SND_OK;
}

void pdos_snd_close(PdosSnd *s)
{
    if (s->mem != NULL) {
        host_free(s->mem);
    }
    if (s->mpu.midi != NULL) {
        host_free(s->mpu.midi);
    }
    memset(s, 0, sizeof *s);
}

int pdos_snd_start(PdosSnd *s, int16_t n)
{
    uint16_t args[2];
    int rc;
    if (s->mem == NULL) {
        return PDOS_X86_BAD_OPCODE;
    }
    args[0] = (uint16_t)n;
    args[1] = PDOS_SND_PARTS;
    (void)call(s, 1, args, 2, &rc);
    return rc;
}

uint16_t pdos_snd_ticks(PdosSnd *s)
{
    int rc;
    return s->mem == NULL ? 0u : call(s, 5, NULL, 0, &rc);
}

/* the frame interrupt (TIMING.md 2.3, 2.5): the resync keeps the divisor of the mode in effect before the frame
 * routine; S#3 on six of seven frames, its request; S#4 when the mode is fast.  The PC-98's VSYNC (record 2: the
 * PC-98 game's handler 10C0:015F): S#3 every frame, its result ignored */
static void frame(PdosSnd *s)
{
    int pit_fast = s->fast;
    int rc;
    if (s->device == PDOS_SND_OPN) {
        s->frame_at += PDOS_SND_PC98_FRAME;
        (void)call(s, 3, NULL, 0, &rc);
        return;
    }
    s->frame_at += PDOS_SND_FRAME;
    if (--s->skip == 0u) {
        s->skip = SKIP_FRAMES;
    } else {
        int16_t req = (int16_t)call(s, 3, NULL, 0, &rc);
        if (req > 0) {
            s->fast = 1;
        } else if (req < 0) {
            s->fast = 0;
        }
    }
    if (s->fast) {
        (void)call(s, 4, NULL, 0, &rc);
    }
    s->sub_left = pit_fast ? PDOS_SND_K - 1u : 0u;
    s->sub_at = s->now + PDOS_SND_FRAME / PDOS_SND_K;
}

/* a fast-mode interrupt between frames: S#4 while the mode is still fast */
static void sub_interrupt(PdosSnd *s)
{
    int rc;
    if (s->fast) {
        (void)call(s, 4, NULL, 0, &rc);
    }
    s->sub_left--;
    s->sub_at += PDOS_SND_FRAME / PDOS_SND_K;
}

size_t pdos_snd_render(PdosSnd *s, int16_t *pcm, size_t frames)
{
    uint64_t need;
    if (frames == 0u) {
        return 0;
    }
    if (s->mem == NULL) {
        memset(pcm, 0, frames * sizeof *pcm);
        return frames;
    }
    s->out = pcm;
    s->out_n = 0;
    s->out_max = frames;
    need = (s->sample_end + (uint64_t)(frames - 1u) * PDOS_SND_PIT_HZ + s->rate - 1u) / s->rate;
    while (s->out_n < frames && s->now < need) {
        uint64_t next = need;
        if (s->frame_at < next) {
            next = s->frame_at;
        }
        if (s->sub_left != 0u && s->sub_at < next) {
            next = s->sub_at;
        }
        dev_advance(s, next);
        if (s->sub_left != 0u && s->now == s->sub_at) {
            sub_interrupt(s);
        }
        if (s->now == s->frame_at) {
            frame(s);
        }
    }
    while (s->out_n < frames) {         /* rounding guard: the last sample ends within one clock of `need` */
        s->out[s->out_n++] = 0;
    }
    s->out = NULL;
    return frames;
}
