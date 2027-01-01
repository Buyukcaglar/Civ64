/*
 * psnes_cpu.h - the SNES main CPU (a WDC 65C816) as the SNES graphics profile runs the cartridge's own intro and
 * Birth with it (OPT-GFX-SNES-03, docs/snes-graphics-record.md 4, 10).
 *
 * The interpreter runs the published instruction set in both modes (emulation and native, 8- and 16-bit
 * accumulator and index registers), decimal arithmetic, the block moves, the interrupts and WAI/STP (hardware fact).
 * Each memory access goes through the bus of the machine that owns the CPU (psnes_machine.c; the tests give their
 * own), which adds that access's cycles. Portable C, integer only. One CPU is stepped at a time.
 */
#ifndef CIV_PSNES_CPU_H
#define CIV_PSNES_CPU_H
#include <stdint.h>

enum { PSNES_PF_C = 1, PSNES_PF_Z = 2, PSNES_PF_I = 4, PSNES_PF_D = 8, PSNES_PF_X = 16, PSNES_PF_M = 32,
       PSNES_PF_V = 64, PSNES_PF_N = 128 };

struct PsnesMachine;

typedef struct PsnesCpu {
    uint16_t a, x, y, s, d, pc;
    uint8_t dbr, pbr, p, e;             /* e: 1 in emulation mode */
    uint8_t stopped, waiting;           /* after STP; after WAI until an interrupt */
    uint8_t nmi;                        /* an NMI is pending (the edge) */
    uint8_t irq;                        /* the IRQ line is asserted */
    uint32_t last_pc;                   /* the 24-bit address of the instruction being run */
    struct PsnesMachine *bus;           /* the bus's owner, passed to the three functions below */
} PsnesCpu;

/* the bus (psnes_machine.c): each access adds its own master cycles */
uint8_t psnes_bus_read(struct PsnesMachine *m, uint32_t addr);
void psnes_bus_write(struct PsnesMachine *m, uint32_t addr, uint8_t v);
void psnes_bus_idle(struct PsnesMachine *m);           /* an internal cycle */

/* the reset: emulation mode, the stack at 01FFh, PC from the vector at 00:FFFC (the other registers kept) */
void psnes_cpu_reset(PsnesCpu *c);
/* one instruction, or an interrupt's entry, or one idle cycle while stopped or waiting */
void psnes_cpu_step(PsnesCpu *c);
#endif
