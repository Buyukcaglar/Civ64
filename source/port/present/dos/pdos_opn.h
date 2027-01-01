/*
 * pdos_opn.h - the Yamaha YM2203 (OPN), the FM chip of NEC's PC-9801-26 sound board, as the PC-98 audio source
 * plays it (OPT-AUDIO-PC98-02; docs/pc98-audio-record.md 4).  Three four-operator FM channels: the eight
 * algorithms, operator 1's feedback, detune, multiple, total level, key scaling of the rates, the envelope's four
 * stages, the shared latch of the frequencies' high bytes, one sample at a time at the chip's own rate:
 * 3.9936 MHz / 72 = 55,466.7 Hz (the power-on prescaler), then the YM3014 DAC's 10-bit mantissa.  The operator's
 * log-sine and exponent tables are the YM3812's ROMs (pdos_opl.h: the same tables); the phase, the detune table,
 * the envelope's rate steps and the algorithms follow the chip as its die was analysed and published (chip fact).
 * Not modelled, since the PC-98 game's YSOUND.CVL never uses them (record 3): the SSG part (its registers 00h..0Fh
 * are held; YSOUND writes only 07h = BFh, every tone and noise off, and 08h = 0, so it is silent), the timers and
 * their status flags (the status reads 0: never busy), SSG-EG, channel 3's special mode and the prescaler
 * registers.  No floating point; deterministic.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_OPN_H
#define PDOS_OPN_H

#include <stdint.h>

#define PDOS_OPN_CLOCK 3993600u         /* the PC-9801-26's master clock, Hz */
#define PDOS_OPN_SAMPLE_CLOCKS 72u      /* master clocks a sample (the prescaler's /6 times 12 operator slots) */

/* one operator; slot 0..3 is operator 1..4 (S1, S2, S3, S4), whose registers are at channel + 0, 8, 4 and 12 of
 * 30h, 40h, 50h, 60h, 70h, 80h and 90h */
typedef struct PdosOpnOp {
    uint8_t dt, mul;                    /* 30h: detune (3 bits: bit 2 the sign), multiple */
    uint8_t tl;                         /* 40h: total level (7 bits of 0.75 dB) */
    uint8_t ks, ar;                     /* 50h: key scale (2 bits), attack rate (5 bits) */
    uint8_t dr, sr;                     /* 60h, 70h: decay and sustain rates (5 bits) */
    uint8_t sl, rr;                     /* 80h: sustain level, release rate (4 bits each) */
    uint8_t ssg_eg;                     /* 90h: held only */
    uint8_t key;                        /* 28h's bit: keyed on */
    uint8_t stage;                      /* attack, decay, sustain, release */
    uint16_t env;                       /* the envelope's attenuation, 10 bits of 0.09375 dB */
    uint32_t phase;                     /* 20 bits: bits 10-19 the wave's position */
} PdosOpnOp;

typedef struct PdosOpn {
    PdosOpnOp op[3][4];                 /* [channel][operator 1..4] */
    uint16_t fnum[3];                   /* A0h..A2h with A4h..A6h bits 0-2: 11 bits */
    uint8_t block[3];                   /* A4h..A6h bits 3-5 */
    uint8_t latch;                      /* the last A4h..A6h value (bits 0-5) ... */
    uint8_t latched;                    /* ... which the next A0h..A2h write applies to its channel */
    uint8_t fb[3], alg[3];              /* B0h..B2h bits 3-5 and 0-2 */
    int32_t fbk[3][2];                  /* operator 1's two previous outputs (its feedback) */
    int32_t op1[3];                     /* operator 1's output this sample */
    uint32_t eg_counter;                /* the envelope's counter: bits 0-1 count samples 0..2, then a step */
    uint8_t ssg[16];                    /* 00h..0Fh, the SSG's registers: held, not played */
    uint32_t samples;                   /* samples made (diagnostic and tests) */
} PdosOpn;

/* the chip after its reset: every register 0, every envelope released at full attenuation */
void pdos_opn_reset(PdosOpn *o);

/* a write of register `reg` (the address latched at the index port) */
void pdos_opn_write(PdosOpn *o, uint8_t reg, uint8_t v);

/* the status register: 0 (never busy; the timers are not modelled) */
uint8_t pdos_opn_status(const PdosOpn *o);

/* a read of register `reg` at the data port: an SSG register's value, FFh for the others */
uint8_t pdos_opn_read(const PdosOpn *o, uint8_t reg);

/* the next sample: the three channels' sum through the DAC (16 bits) */
int32_t pdos_opn_sample(PdosOpn *o);

#endif /* PDOS_OPN_H */
