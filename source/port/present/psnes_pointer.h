/*
 * psnes_pointer.h - the SNES graphics' mouse pointer, the edition's burning torch (docs/snes-graphics-record.md 39).
 *
 * The edition reads the SNES mouse through Nintendo's mouse BIOS (C0:1381 .. C0:1460, "START OF MOUSE BIOS"): with a
 * mouse in a port (7E:0663) its moves add to the pointer's place 7E:009D (x), 7E:009F (y) (C0:1233), without one the
 * joypad's directions move the same place (C0:11F4); either way the pointer is object 0 at that place (tile EEh,
 * attributes 3Fh: 16 x 16, OBJ palette 7, priority 3), and a press is a hit on the area under that place (C0:12ED).
 * Its tiles are a torch whose flame burns in three pictures: every sixth frame (the count 7E:0621 from 5) the next
 * of them (7E:0623 modulo 3) is copied to tiles EEh/EFh and FEh/FFh from the table C0:06D5 (C0:0B82, C0:0C02,
 * C0:0C82, each 128 bytes: the upper two tiles, then the lower two), its colours C0:0B62 (16 BGR words, colour 0
 * clear).  The port shows that torch as the host's mouse pointer: decoded here from the user's cartridge image (no
 * edition byte is kept in the port), its hot spot the object's place (the top left pixel, the flame's tip side),
 * its picture by the time at the edition's pace (60.0988 frames a second).  Portable C.
 */
#ifndef CIV_PSNES_POINTER_H
#define CIV_PSNES_POINTER_H
#include <stdint.h>

#define PSNES_POINTER_SIZE 16           /* 16 x 16 pixels */
#define PSNES_POINTER_FRAMES 3
#define PSNES_POINTER_US 99835u         /* six frames of 16639 microseconds (the edition's NTSC frame) */

typedef struct PsnesPointer {
    int ok;                             /* decoded */
    uint32_t argb[PSNES_POINTER_FRAMES][PSNES_POINTER_SIZE * PSNES_POINTER_SIZE];  /* 0: clear */
} PsnesPointer;

/* decodes the three pictures from the image (rom, size: without a copier header; HiROM, C0:0000 at 0): 1, else 0
 * with p->ok 0 (an image too short) */
int psnes_pointer_init(PsnesPointer *p, const uint8_t *rom, uint32_t size);

/* the picture shown at time `us` (microseconds on the animation clock): 0 .. 2 */
int psnes_pointer_frame(uint64_t us);

#endif
