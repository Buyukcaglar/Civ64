/*
 * psnes_machine.h - a SNES without its sound unit, as the SNES graphics profile runs the cartridge's own intro and
 * Birth on it (OPT-GFX-SNES-03, docs/snes-graphics-record.md 10).
 *
 * The machine is the main CPU (psnes_cpu.c), the picture unit (psnes_ppu.c), the work RAM (128 KiB), the battery
 * RAM (32 KiB, zero: no saved games), the cartridge image mapped as the edition's HiROM board maps it, general and
 * H-blank DMA, the NMI and the H/V timer IRQ, the multiplier and divider and the automatic joypad read (hardware
 * fact). It has no sound unit: the two entry points of the game's sound code are read as RTL (6Bh), so the game
 * never talks to it (port decision; the SNES sound is the audio source's, psnes_audio.c). Its timing is approximate:
 * whole-line picture unit, instruction-level CPU, each DMA byte 8 master cycles.
 *
 * Deterministic: the same image, the same joypad bits frame by frame and the same calls give the same states.
 * Portable C, integer only; nothing is allocated (the caller owns the struct, about 230 KiB).
 */
#ifndef CIV_PSNES_MACHINE_H
#define CIV_PSNES_MACHINE_H
#include <stdint.h>

#include "psnes_cpu.h"
#include "psnes_ppu.h"

/* the joypad bits (the auto-read's word) */
enum { PSNES_PAD_B = 0x8000, PSNES_PAD_Y = 0x4000, PSNES_PAD_SELECT = 0x2000, PSNES_PAD_START = 0x1000,
       PSNES_PAD_UP = 0x0800, PSNES_PAD_DOWN = 0x0400, PSNES_PAD_LEFT = 0x0200, PSNES_PAD_RIGHT = 0x0100,
       PSNES_PAD_A = 0x0080, PSNES_PAD_X = 0x0040, PSNES_PAD_L = 0x0020, PSNES_PAD_R = 0x0010 };

typedef struct PsnesMachine {
    const uint8_t *rom;                 /* the image without a copier header (not owned) */
    uint32_t rom_size;
    PsnesCpu cp;
    PsnesPpu ppu;
    uint8_t wram[0x20000];
    uint8_t sram[0x8000];
    uint64_t master;                    /* master cycles since the reset */
    uint32_t frame;                     /* frames ended since the reset */
    int32_t line_cycle;
    int32_t line;                       /* 0..261 */
    uint8_t mdr;                        /* the open bus */
    /* the CPU's registers 4200h.. */
    uint8_t nmitimen, memsel, wrmpya, wrmpyb, hdmaen;
    uint16_t wrdiv, rddiv, rdmpy, htime, vtime;
    uint8_t dma[8][16];
    uint8_t nmi_flag, irq_flag, vblank, irq_fired, autojoy_busy, frame_done;
    uint8_t hdma_do[8], hdma_term[8];
    uint8_t ophct_ff, opvct_ff;
    uint16_t ophct, opvct;
    uint32_t wmadd;                     /* 2181h..2183h */
    uint16_t pad;                       /* the buttons held (PSNES_PAD_*) */
    uint16_t joy1, ser1;
    uint32_t *px;                       /* the frame being drawn (lines 1..224), NULL: none */
    uint32_t stop_pc;                   /* a 24-bit instruction address that ends psnes_machine_frame early, 0: none */
    uint8_t stopped_at;                 /* 1 when the last psnes_machine_frame ended at stop_pc */
} PsnesMachine;

/* the power-on state on image rom (size bytes, no header; kept, not copied) */
void psnes_machine_reset(PsnesMachine *m, const uint8_t *rom, uint32_t size);
/* runs to the start of the next vertical blank (one frame), drawing lines 1..224 into px[256 * 224] (0x00RRGGBB)
 * when px is not NULL; or until the CPU is about to run the instruction at stop_pc (stop_pc not 0): then
 * stopped_at is 1 and the frame is not complete (the next call continues it; stop_pc should be changed first, or
 * the call returns at once). Returns 1 when a frame ended. */
int psnes_machine_frame(PsnesMachine *m, uint32_t *px);
#endif
