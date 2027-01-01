/*
 * psnes_dsp.h - the SNES sound chip's DSP (S-DSP) as the SNES audio source drives it (OPT-AUDIO-SNES-03,
 * docs/snes-audio-record.md 4).
 *
 * Eight voices play BRR samples from the sound RAM (a directory of start and loop addresses at DIR * 100h, nine-byte
 * blocks of sixteen 4-bit samples), each at its pitch (1000h = 32,000 samples a second; pitch modulation by the
 * voice below) with 4-point Gaussian interpolation, or the shared noise; each has an ADSR or GAIN envelope and a
 * left and right volume. The mix has a master volume and the echo: a ring buffer in the sound RAM (ESA, EDL) through
 * an 8-tap FIR filter, with feedback (EFB) and its own volume. One output sample (stereo, 16-bit) every 32 cycles of
 * the sound CPU, 32,000 a second. KON and KOFF are taken every second sample.
 *
 * The behaviour is the chip's as published hardware research documents it (hardware fact: the Gaussian table, the
 * BRR filters, the envelope's rates and steps, the echo's arithmetic). The model runs a whole sample at a time, not
 * the chip's 32 slots: register changes within a sample take effect at the sample. Integer only. Portable C.
 */
#ifndef CIV_PSNES_DSP_H
#define CIV_PSNES_DSP_H
#include <stdint.h>

#define PSNES_DSP_RATE 32000u           /* the output's samples a second */

typedef struct PsnesVoice {
    int16_t buf[24];            /* the last 12 decoded samples (15-bit), twice: a window never wraps */
    int buf_pos;                /* where the next 4 go: 0, 4 or 8 (the oldest) */
    int interp;                 /* the pitch counter: bits 12..13 the sample in the window, 4..11 the table */
    uint16_t brr;               /* the block being decoded */
    int brr_offset;             /* its next pair of samples: 1, 3, 5, 7 */
    int kon_delay;              /* samples left of the 5 after a key on */
    int mode;                   /* the envelope's phase */
    int env;                    /* 0..7FFh */
    int hidden;                 /* the last computed level (11 bits), for the bent increase */
    int out;                    /* this sample's output after the envelope (15-bit), for PMON and OUTX */
} PsnesVoice;

typedef struct PsnesDsp {
    uint8_t reg[128];
    uint8_t *ram;               /* the sound RAM, 64 KiB, shared with the CPU */
    PsnesVoice v[8];
    uint8_t new_kon;            /* the last KON write, taken at the next poll */
    uint8_t endx;
    int every_other;            /* the KON/KOFF poll's phase */
    int counter;                /* the rate counter */
    int noise;                  /* 15-bit */
    int echo_offset, echo_length;
    int fir_pos;
    int fir[2][8];              /* the FIR's last eight inputs (15-bit), left and right */
} PsnesDsp;

/* The power-on state: every voice silent in release, FLG E0h (soft reset, mute, echo writes off), noise 4000h; the
 * other registers 0. ram stays the caller's. */
void psnes_dsp_reset(PsnesDsp *d, uint8_t *ram);
/* A register read (address 0..7Fh; ENVX, OUTX and ENDX as the chip reports them). */
uint8_t psnes_dsp_read(const PsnesDsp *d, unsigned addr);
/* A register write (address 0..7Fh): KON keys the voices on at the next poll, a write to ENDX clears it. */
void psnes_dsp_write(PsnesDsp *d, unsigned addr, uint8_t v);
/* One output sample. */
void psnes_dsp_sample(PsnesDsp *d, int16_t *left, int16_t *right);
/* The Gaussian table's entry i, 0..511 (tests). */
int psnes_dsp_gauss(unsigned i);
#endif
