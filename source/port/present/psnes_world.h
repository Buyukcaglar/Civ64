/*
 * psnes_world.h - the SNES graphics' World Map window (OPT-GFX-SNES-04, fifth part; docs/snes-graphics-record.md
 * 17).
 *
 * The edition's World Map (C2:EF7C) shows each square as a 4 x 4 entry of 8-bit colour numbers: the table D2:9916
 * (96 entries of 32 bytes: rows 0..3 of planes 0..3, then of planes 4..7, the pixels in bits 7..4), the entry of a
 * display code C2:F413[code] (256 bytes; the codes from 80h, a special's, their own half), 2Fh for a square never
 * seen, 57h + the owner for a city (58h..5Eh the civilizations' colours 31h..37h, 5Fh the barbarians' red 38h) and
 * 0Fh, a white and black cross, for the active unit's square while it blinks.  The colours are D2:A516's 128 words
 * with 31h..37h each civilization's from C2:F20A.  The window here keeps the core's geometry (DrawSmTiles 1210:09B4:
 * scale s 1 or 2, the image's origin, the copy 80 s to one side, the view's frame), so a square is s x s pixels: its
 * entry's most frequent colour (s 1) or each quarter's (s 2; a tie to the first in reading order).  The view's frame
 * is the edition's rounded one (white, its corner pixels' neighbours gray), on the core's FrameRect.
 */
#ifndef CIV_PSNES_WORLD_H
#define CIV_PSNES_WORLD_H
#include <stdint.h>

#include "present.h"
#include "vm.h"                         /* CIV_OBSERVER */

#define PSNES_WORLD_ENTRIES 96u         /* D2:9916: 0C00h bytes */
#define PSNES_WORLD_W 80
#define PSNES_WORLD_H 50                /* the core's world (the edition's has 40 rows) */
#define PSNES_WORLD_UNSEEN 0x2Fu
#define PSNES_WORLD_BLINK 0x0Fu
#define PSNES_WORLD_CITY 0x57u          /* + the owner 1..7; the barbarians 5Fh */
#define PSNES_WORLD_FRAMES 3
#define PSNES_WORLD_INK 0x00FFFFFFu     /* the view's frame (the World Map dump's object colours) */
#define PSNES_WORLD_EDGE 0x00CECECEu    /* its corners' neighbours */
#define PSNES_WORLD_CORNER 0x00084231u  /* its corner pixels */

typedef struct PsnesWorldArt {
    int ok;                             /* read (the image large enough) */
    uint8_t px[PSNES_WORLD_ENTRIES][16];        /* each entry's colour numbers 0..7Fh, rows of 4 */
    uint8_t one[PSNES_WORLD_ENTRIES];           /* the most frequent (scale 1) */
    uint8_t four[PSNES_WORLD_ENTRIES][4];       /* each quarter's (scale 2): top left, top right, bottom left, right */
    uint8_t entry[256];                 /* C2:F413: each display code's entry */
    uint32_t rgb[128];                  /* XRGB */
} PsnesWorldArt;

typedef struct PsnesWorldModel {
    int32_t scale;                      /* g_smMapScale: 1 or 2 */
    int32_t ox, oy;                     /* the image's origin on the client (1210:0EBD) */
    int nframe;
    PresentRect frame[PSNES_WORLD_FRAMES];      /* the view's frames as FrameRect's rectangles (the border inside) */
    uint8_t sq[PSNES_WORLD_H][PSNES_WORLD_W];   /* each square's entry */
} PsnesWorldModel;

/* Reads the art from the cartridge image (size bytes, no copier header): 1, or 0 when the image is too small. */
int psnes_world_art_init(PsnesWorldArt *w, const uint8_t *rom, uint32_t size);
/* A square's entry: never seen (unseen), a city of owner 0..7, else the display code's (a special's code whose own
 * entry is none or a city's, codes the edition never stores, takes the plain code's). */
unsigned psnes_world_entry(const PsnesWorldArt *w, int unseen, int city, int owner, unsigned code);
/* The client's image (cw x ch XRGB) from the model: black where the image does not reach. */
void psnes_world_draw(uint32_t *px, int32_t cw, int32_t ch, const PsnesWorldModel *m, const PsnesWorldArt *w);

struct PsnesMapArt;
struct PmapSrc;
void psnes_world_force(void);
void psnes_world_free(void);
/* The core's World Map window drawn over f when it is shown and drawn (1 when drawn): its squares from the map
 * snapshot s as the play frame's, the blinking cross on square (bx, by) (bx -1: none), the frame from the World Map's
 * geometry or the zoom levels' rectangle (map/pmap_smrect.c); again at a change of either or at core damage dmg on its
 * client.  Under the observer only (else 0). */
int psnes_world_update(PresentFrame *f, const struct PsnesMapArt *a, const struct PmapSrc *s, const PresentRect *dmg,
                       int bx, int by);
#endif
