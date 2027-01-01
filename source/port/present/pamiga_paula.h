/*
 * pamiga_paula.h - the Amiga's sound chip as the Amiga sound source drives it (OPT-AUDIO-AMIGA-03,
 * docs/amiga-audio-record.md 4): Paula's four audio DMA channels over chip memory, mixed to mono, through the A500's
 * output filters.
 *
 * A channel plays 8-bit signed samples, two to a word, from its pointer: each sample lasts `per` colour clocks
 * (PAL 3,546,895 Hz) at volume 0..64.  The registers are latches: turning a channel's DMA on loads LC and LEN and
 * starts at the first word; when the length runs out the channel loads LC and LEN again, as they are then.  So the
 * player writes a sample's loop after the start and it plays when the first pass ends; a synth sound's waveform,
 * written while it plays, takes over at the end of the waveform playing.  Period and volume act on the next sample.
 * A channel whose DMA is off gives 0 (the coupling capacitor's level).
 *
 * The output: the sum of the channels' sample * volume (each -8,192..8,128, the 16-bit scale), averaged over each
 * output sample, then the A500's fixed low-pass (one pole, 4,421 Hz), the LED filter while CIA-A PRA bit 1 is 0 (a
 * two-pole low-pass, 3,091 Hz, Q 0.66) and the high-pass (one pole, 5.2 Hz), at PAMIGA_PAULA_RATE.  Integer only.
 * Portable C.
 */
#ifndef CIV_PAMIGA_PAULA_H
#define CIV_PAMIGA_PAULA_H
#include <stddef.h>
#include <stdint.h>

#define PAMIGA_PAULA_CLOCK 3546895u     /* colour clocks a second (PAL) */
#define PAMIGA_PAULA_RATE 44100u        /* the output's samples a second (16-bit mono) */
/* time in ticks: a colour clock is PAMIGA_PAULA_RATE ticks, so an output sample is PAMIGA_PAULA_CLOCK ticks */
#define PAMIGA_PAULA_TICKS_PER_CLOCK ((uint64_t)PAMIGA_PAULA_RATE)
#define PAMIGA_PAULA_TICKS_PER_SAMPLE ((uint64_t)PAMIGA_PAULA_CLOCK)

typedef struct PamigaPaulaChannel {
    uint32_t lc;        /* AUDxLC: the next pass's start (a byte address; bit 0 is not wired) */
    uint16_t len;       /* AUDxLEN: the next pass's words (0: 65,536) */
    uint16_t per;       /* AUDxPER: colour clocks a sample (0 taken as 65,536) */
    uint16_t vol;       /* AUDxVOL: 0..64; bit 6 set gives 64 */
    uint8_t on;         /* DMA on */
    uint8_t half;       /* which byte of `word` plays: 0 the high, 1 the low */
    uint16_t word;      /* the word fetched */
    uint32_t pt;        /* the next word's address */
    uint32_t left;      /* words of the pass after `word` */
    int8_t sample;      /* the sample on the output */
    uint64_t rem;       /* ticks until the next sample */
} PamigaPaulaChannel;

typedef struct PamigaPaula {
    const uint8_t *mem;         /* chip memory, `size` bytes; a word outside reads 0 */
    uint32_t size;
    PamigaPaulaChannel ch[4];
    uint8_t led;                /* the LED filter on (CIA-A PRA bit 1 clear) */
    uint64_t pos;               /* ticks into the current output sample */
    int64_t area;               /* sum of level * ticks in the current output sample */
    int64_t lp, l1, l2, m1, m2, hp;   /* the filters' states (Q16) */
} PamigaPaula;

/* All channels off, the registers 0, the LED filter off, the filters at rest; memory `mem`, `size` bytes (kept). */
void pamiga_paula_reset(PamigaPaula *p, const uint8_t *mem, uint32_t size);
/* DMACON: bit 15 sets (1) or clears (0) the channels of bits 0..3; a channel turned on loads LC and LEN and starts;
 * one already on is not restarted. */
void pamiga_paula_dmacon(PamigaPaula *p, uint16_t value);
void pamiga_paula_lc(PamigaPaula *p, unsigned ch, uint32_t address);
void pamiga_paula_len(PamigaPaula *p, unsigned ch, uint16_t words);
void pamiga_paula_per(PamigaPaula *p, unsigned ch, uint16_t period);
void pamiga_paula_vol(PamigaPaula *p, unsigned ch, uint16_t volume);
void pamiga_paula_led(PamigaPaula *p, int on);
/* Runs `ticks` ticks of the four channels; every output sample completed is written to out (at most `room`).
 * Returns the samples written; a run that would complete more than `room` stops at the last one. */
size_t pamiga_paula_run(PamigaPaula *p, uint64_t ticks, int16_t *out, size_t room);
#endif
