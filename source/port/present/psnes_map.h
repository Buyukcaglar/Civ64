/*
 * psnes_map.h - the SNES edition's map squares and units (OPT-GFX-SNES-04; docs/snes-graphics-record.md 12).
 *
 * The art is read from the user's cartridge image (the pinned one: psnes_profile.h) at fixed addresses: the map sheet
 * CB:0160 and its tables (the base image of each display code C2:0D63, the palette words CB:8560.. and C2:0F63, the
 * road and rail pieces C2:1018/1028), the play palettes CB:0000.. with the waves' rows, the object sheet CC:000F with
 * the unit palettes CC:400F, each type's first image C2:7922 and the tribes' colours C0:4112.  A square is composed as
 * the cartridge's composer C2:0712 composes it (record 12): one 16 x 16 picture of colour numbers in one BG palette
 * row; the display code it needs is derived from the core's terrain and its neighbours (the stored worlds' forms).
 * The top unit is the object of its type, form and colour.
 *
 * The output is 16 x 16 indices of the art's 256-colour table (rgb): 0..127 the BG rows 0..7 (colour 0 of every row
 * the backdrop), 128..255 the eight unit colours.  Rows 6 and 7 (the sea) take the wave step's colours
 * (psnes_map_wave).  Pure C over the given image and square descriptions; psnes_map_sq reads the core's map
 * snapshot (map/pmap.h) under the observer only.  Portable C.
 */
#ifndef CIV_PSNES_MAP_H
#define CIV_PSNES_MAP_H
#include <stdint.h>

#include "psnes_world.h"
#include "vm.h"                         /* CIV_OBSERVER */

#define PSNES_MAP_IMAGES 0x108u         /* the map sheet's images 000..107h */
#define PSNES_UNIT_IMAGES 0x70u         /* the object sheet's images 00..6Fh (the cursor, the 28 units' forms) */
#define PSNES_SQ 16                     /* a square's side in SNES pixels */
#define PSNES_WAVE_STEPS 4u
#define PSNES_WAVE_FRAMES 31u           /* C0:337A: a step every 31 frames */

typedef struct PsnesMapArt {
    uint8_t sheet[PSNES_MAP_IMAGES][PSNES_SQ * PSNES_SQ];   /* colour numbers 0..15 */
    uint8_t unit[PSNES_UNIT_IMAGES][PSNES_SQ * PSNES_SQ];
    uint8_t fish[PSNES_SQ * PSNES_SQ], river_special[PSNES_SQ * PSNES_SQ];  /* the specials as overlays (0: none) */
    uint16_t base[256];                 /* C2:0D63: each display code's image (0: none) */
    uint8_t row_black, row_hut, row_city, row_even, row_odd, row_ospec, row_idesert;   /* BG rows of the words */
    uint8_t row_terrain[12];            /* C2:0F63: each SNES terrain's row */
    uint8_t first[29];                  /* C2:7922: each type's first image (index type + 1) */
    uint8_t colour[8];                  /* a civilization's colour 0..7 (0: the barbarians' 7) */
    uint8_t road[8], rail[8];           /* the pieces towards the directions N, NE, E, SE, S, SW, W, NW */
    int8_t tens_dx;                     /* the left size digits (DF, E0) against the right ones (E1..EA) */
    uint32_t rgb[256];                  /* XRGB; rows 6 and 7 at the current wave step */
    uint32_t wave[PSNES_WAVE_STEPS][32];/* rows 6 and 7 at each step */
    PsnesWorldArt world;                /* the World Map's (psnes_world.c; ok 0: the image too small for it) */
} PsnesMapArt;

/* One square as the core shows it to the human (psnes_map_sq fills it from the core's snapshot). */
typedef struct PsnesSq {
    uint8_t black;                      /* not seen: the black square, nothing else */
    int8_t t;                           /* the core's terrain 0..11 (10 the ocean, 11 a river) */
    int8_t tn[8];                       /* the neighbours' terrain, directions N, NE, E, SE, S, SW, W, NW; -1 off */
    uint8_t known;                      /* the improvements known (1 city, 2 irrigation, 4 mine, 8 road, 10h
                                           railroad, 20h fortress, 40h pollution) */
    uint8_t kn[8];                      /* the neighbours' */
    uint8_t fog;                        /* bit d: neighbour d not seen by the human */
    uint8_t special, hut, alt;          /* alt: the second form of a lone desert or mountain square */
    uint8_t city;                       /* 1: a city, with: */
    int8_t owner;
    uint8_t size, cflags;               /* 1 disorder, 2 units inside, 4 walls */
    int16_t ci;                         /* its index in the city records (-1: no city) */
    int8_t ucivp1;                      /* the top unit's civilization + 1 (0: no unit), with: */
    uint8_t utype, ustat, uflags;       /* the record's type and flags; 1 carried (not drawn), 2 a stack */
} PsnesSq;

/* Reads the art from the cartridge image (size bytes, no copier header): 1, or 0 when the image is too small. */
int psnes_map_art_init(PsnesMapArt *a, const uint8_t *rom, uint32_t size);
/* Rows 6 and 7 of rgb at the wave step (any number: step mod 4). */
void psnes_map_wave(PsnesMapArt *a, unsigned step);
/* The display code of a square's terrain (bit 80h: the special's image), as the cartridge would store it. */
unsigned psnes_map_code(const PsnesMapArt *a, const PsnesSq *q);
/* The square into out (16 x 16 indices of rgb), with its top unit when `unit` is 1. */
void psnes_map_draw(const PsnesMapArt *a, const PsnesSq *q, int unit, uint8_t out[PSNES_SQ * PSNES_SQ]);
/* A unit of civilization civ (0..7) over out: type, the record's flags; 0 when nothing is drawn (type >= 28). */
int psnes_map_unit(const PsnesMapArt *a, int civ, unsigned type, unsigned flags, int stack,
                   uint8_t out[PSNES_SQ * PSNES_SQ]);

#if CIV_OBSERVER
struct PmapSrc;
/* The square (x, y) (x wrapped, 0 <= y < 50) of the core's map snapshot, as the human sees it. */
void psnes_map_sq(PsnesSq *q, const struct PmapSrc *s, int x, int y);
#endif
#endif
