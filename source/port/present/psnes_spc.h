/*
 * psnes_spc.h - the SNES sound CPU, a Sony SPC700, with its 64 KiB of RAM, its three timers, its four ports to the
 * main CPU and its DSP (psnes_dsp.h), as the SNES audio source runs the game's sound program (OPT-AUDIO-SNES-03,
 * docs/snes-audio-record.md 3).
 *
 * The CPU runs at 1,024,000 cycles a second; the DSP gives a sample every 32 cycles. Timers 0 and 1 count at 8 kHz
 * (every 128 cycles), timer 2 at 64 kHz (every 16); a timer's 4-bit counter steps each time its stage reaches the
 * target (0 meaning 256) and is cleared by a read. I/O at F0h..FFh: CONTROL (F1h: the timers' enables, bits 4 and 5
 * clear the input ports), the DSP's address and data (F2h, F3h), the ports (F4h..F7h: reads give the main CPU's
 * writes, writes are the main CPU's reads), the timers' targets (FAh..FCh) and counters (FDh..FFh).
 *
 * Not modelled: the boot ROM at FFC0h (the source loads the program as the boot ROM's transfer would and starts it
 * as the boot ROM does), the TEST register (F0h) and SLEEP/STOP (they halt the CPU). Instruction semantics and cycle
 * counts are the CPU's as published (hardware fact). Portable C.
 */
#ifndef CIV_PSNES_SPC_H
#define CIV_PSNES_SPC_H
#include <stdint.h>
#include "psnes_dsp.h"

#define PSNES_SPC_CLOCK 1024000u        /* the CPU's cycles a second */
#define PSNES_SPC_SAMPLE_CYCLES 32u     /* the cycles of a DSP sample */

typedef struct PsnesSpc {
    uint8_t ram[0x10000];
    uint16_t pc;
    uint8_t a, x, y, sp, psw;
    int halted;
    uint8_t in[4];              /* F4h..F7h as the SPC700 reads them: the main CPU's writes */
    uint8_t out[4];             /* F4h..F7h as the main CPU reads them: the SPC700's writes */
    uint8_t control;
    uint8_t dsp_addr;
    uint8_t target[3], stage[3], counter[3];
    uint32_t divider[3];        /* cycles to the timer's next step */
    uint32_t ahead;             /* cycles run past the last sample */
    PsnesDsp dsp;
} PsnesSpc;

/* The state after the boot ROM's transfer: RAM zero, the DSP reset, CONTROL B0h (timers off), the registers as the
 * boot ROM leaves them (A, X, Y 0; SP EFh; PSW 02h) and PC `start`. The caller loads the program into ram. */
void psnes_spc_reset(PsnesSpc *s, uint16_t start);
/* Runs one instruction: its cycles (2 for a halted CPU). The timers run with it. */
unsigned psnes_spc_step(PsnesSpc *s);
/* Runs whole instructions for 32 cycles (the excess is taken from the next call), then the DSP's sample. */
void psnes_spc_sample(PsnesSpc *s, int16_t *left, int16_t *right);
#endif
