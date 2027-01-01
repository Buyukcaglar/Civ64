/*
 * psnes_cityview.h - the SNES graphics' city picture, the City Menu's "View" (OPT-GFX-SNES-04, sixth part;
 * docs/snes-graphics-record.md 24).
 *
 * The core shows a city's view with ShowCityView (11B0:0000; from 1030:5EB5 with the mode -1 for the city window's
 * View) and waits in WaitForKeyOrClick (1038:0C1D) for a character or a click.  While it does, the profile shows the
 * edition's picture of the city instead (C1:3942 with the mode 0): mode 3, BG1 a 256 x 224 bitmap of 8-bit tiles
 * composed from the cartridge (the backdrop of the city's size, then the improvements, wonders, huts and citizens
 * in their slots), BG2 the box with the city's name and the year, which grows from the centre after the picture has
 * faded in.  The content is the core's (the city's record, the owner's advances, the citizens the core computed for
 * the city window); the picture's layout byte, random at a city's founding on the cartridge, comes from the city's
 * square (port decision).  The keys go to the core as they are, a button is the core's character.  Nothing of the
 * core is written.  Portable C; the observer parts under CIV_OBSERVER only.
 */
#ifndef CIV_PSNES_CITYVIEW_H
#define CIV_PSNES_CITYVIEW_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_ppu.h"

#define PSNES_CV_SLOTS 148              /* the picture's places (C1:2A98), 120.. the citizens' */
#define PSNES_CV_NAME 16
#define PSNES_CV_STAGES 10              /* the box: 9 growing steps, then the whole box with the year */
#define PSNES_CV_FADE_US 500000u        /* 15 steps of brightness, 2 frames each */
#define PSNES_CV_BOX_US 2000000u        /* the box's first step: 90 frames after the fade */
#define PSNES_CV_STEP_US 16667u         /* a frame a step */

typedef struct PsnesCityViewIn {
    int index;                          /* the city's number as the cartridge counts them (1..): the huts' parity */
    int size;                           /* the citizens */
    int style;                          /* the layout byte: bits 4..7 the buildings' places, 1..2 the huts', 3 */
    uint32_t buildings;                 /* bit i: improvement i + 1 (1..21 drawn) */
    uint32_t wonders;                   /* bit i: wonder i + 1 is the city's */
    int advances;                       /* the owner's count of advances (0..255) */
    int roads, modern, people;          /* the owner knows the cartridge's advance 59, 38, 36 (core 58, 37, 35) */
    int happy, content, unhappy;        /* the citizens */
    int specialists;
    uint16_t specialist_types;          /* 2 bits each: 1 entertainer, 2 taxman, 3 scientist (0: none drawn) */
    int year;                           /* the game year (negative: BC) */
    char name[PSNES_CV_NAME];           /* the city's name, folded to 20h..7Eh (its first 10 shown) */
} PsnesCityViewIn;

/* The 32-byte block stream at ROM offset src decompressed (C6:0000) into out (at most cap bytes): its length, or
 * -1 when the stream leaves the image or exceeds cap.  rom: the image without its copier header. */
int psnes_cv_decompress(const uint8_t *rom, uint32_t size, uint32_t src, uint8_t *out, uint32_t cap);
/* The objects of the picture's slots (0: none; else the object's number + 1) for in (C1:376C, C1:37F8, C1:384B,
 * C1:3E3C): 1, or 0 when the image is too small. */
int psnes_cv_slots(const uint8_t *rom, uint32_t size, const PsnesCityViewIn *in, uint8_t slots[PSNES_CV_SLOTS]);
/* p made the picture of in (C1:3398 and C1:3D5A): the bitmap (VRAM 0000h..), BG1's map, BG2's tiles and name, the
 * colours (D1:BB5F set 1) and the registers, without the box; brightness 0..15.  1, or 0 (p black) when the image
 * is too small. */
int psnes_cv_compose(PsnesPpu *p, const uint8_t *rom, uint32_t size, const PsnesCityViewIn *in, int brightness);
/* BG2's map of p: the box at stage 0 (none) .. PSNES_CV_STAGES (D1:B99B's copies 10 .. 1, then the year written by
 * CA:0353: four big digits to column 21, BC or AD at row 6) */
void psnes_cv_box(PsnesPpu *p, const uint8_t *rom, uint32_t size, int stage, int year);
/* the brightness (1..15) and the box's stage at t microseconds after the picture's start */
void psnes_cv_phase(uint64_t t, int *brightness, int *stage);
/* the layout byte of a city at the map square (x, y) (port decision: the cartridge draws it at random) */
int psnes_cv_style(int x, int y);

/* city's (0..127) picture content read from the core: 1, or 0 when it is no shown city or the core is not observed */
int psnes_cityview_read(int city, PsnesCityViewIn *m);

void psnes_cityview_reset(void);
void psnes_cityview_probe(const ObsProbe *p);
/* 1 while the core's city view (mode -1) runs */
int psnes_cityview_ready(void);
const PsnesCityViewIn *psnes_cityview_model(void);
uint32_t psnes_cityview_generation(void);
/* the core's view waits for a character or a click: a button down is the character 20h */
int psnes_cityview_filter(const HostEvent *e, HostEvent *out, int max);
#endif
