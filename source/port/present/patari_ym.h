/*
 * patari_ym.h - the Atari ST's sound chip, a Yamaha YM2149F, as the Atari sound source drives it (OPT-AUDIO-ATARI-03,
 * docs/atari-audio-record.md 4).
 *
 * Three square-wave tone channels (registers 0..5: a 12-bit period each), one noise generator (register 6: a 5-bit
 * period; a 17-bit shift register, bit 0 XOR bit 3 shifted in), the mixer (register 7: bits 0..2 turn a channel's
 * tone off, bits 3..5 its noise; a channel with both off gives a constant 1) and the volumes (registers 8..10: 0..15
 * on the chip's logarithmic scale, bit 4 the envelope).  The Atari game never writes the envelope's registers
 * (11..13), so an envelope volume gives the level the envelope holds, 0.
 *
 * The chip's clock is the ST's CPU clock / 4 (PAL ST: 8,021,247 Hz / 4); its counters step at clock / 8 (32 CPU
 * cycles): a tone's output turns over every `period` steps, the noise shifts every 2 * `period` steps (period 0 as
 * 1).  The output: the three channels' levels summed (mono, as the ST's three outputs are joined), averaged over each
 * output sample, then a one-pole high-pass (5.2 Hz) that removes the chip's DC, at PATARI_YM_RATE.  Integer only.
 * Portable C.
 */
#ifndef CIV_PATARI_YM_H
#define CIV_PATARI_YM_H
#include <stddef.h>
#include <stdint.h>
#define PATARI_YM_CPU 8021247u          /* the PAL ST's CPU cycles a second */
#define PATARI_YM_RATE 44100u           /* the output's samples a second (16-bit mono) */
#define PATARI_YM_STEP_CYCLES 32u       /* CPU cycles a counter step (the chip's clock / 8) */
/* time in ticks: a CPU cycle is PATARI_YM_RATE ticks, so an output sample is PATARI_YM_CPU ticks */
#define PATARI_YM_TICKS_PER_CYCLE ((uint64_t)PATARI_YM_RATE)
#define PATARI_YM_TICKS_PER_SAMPLE ((uint64_t)PATARI_YM_CPU)
typedef struct PatariYm {
    uint8_t reg[16];
    uint16_t count[3];          /* the tone counters */
    uint8_t tone[3];            /* the tone outputs */
    uint8_t prescale;           /* the noise's half rate */
    uint8_t noise_count;
    uint32_t lfsr;              /* the noise's shift register (17 bits) */
    uint64_t rem;               /* ticks to the next counter step */
    uint64_t pos;               /* ticks into the current output sample */
    int64_t area;               /* sum of level * ticks in the current output sample */
    int64_t hp;                 /* the high-pass's state (Q16) */
} PatariYm;
/* The registers 0 (the mixer's 7 too), the counters and outputs 0, the noise register 1, the filter at rest. */
void patari_ym_reset(PatariYm *y);
/* A register write; registers 16 and above are not the chip's (no effect). */
void patari_ym_write(PatariYm *y, unsigned reg, uint8_t value);
/* The level of the three channels now (0..3 * 8,191; tests). */
int patari_ym_level(const PatariYm *y);
/* Runs `ticks` ticks and stores each output sample completed, at most `room`: the number stored.  It stops early
 * only when an output sample would complete with no room left. */
size_t patari_ym_run(PatariYm *y, uint64_t ticks, int16_t *out, size_t room);
#endif
