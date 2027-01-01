/*
 * psnes_play.h - the SNES graphics' play frame (OPT-GFX-SNES-04, first part; docs/snes-graphics-record.md 13).
 *
 * The frame is the core's (the Windows profile's frame, its size and places) with the map window's visible client
 * drawn again in the SNES edition's squares and units (psnes_map.h), each SNES pixel 2 x 2 frame pixels, so that a
 * square covers the core's 32 x 32 one and every point keeps the core's meaning (the input stays the core's).  The
 * squares come from the core's latest map snapshot and the view's origin (map/pmap.h); the active unit blinks while
 * the core waits for the player (BlinkActiveUnitUntilInput), a moving unit slides across its eight steps as the core
 * shows them (AnimateUnitMove), the sea's rows follow the waves' steps, and the city
 * names are drawn under their squares in the edition's in-game font.  At the map's zoom levels the layer draws the
 * client mirror's indices and, out, the world's (psnes_zoom.h; map/pmap.h pmap_snes_source).  The menu bar and the
 * open menus are the
 * edition's (psnes_menu.h, in place over the core's).  What else the map's visible region does not cover (the other
 * windows, dialogs) is the core's.  Portable C; the map and the menus are drawn under the observer only.
 */
#ifndef CIV_PSNES_PLAY_H
#define CIV_PSNES_PLAY_H
#include <stdint.h>

#include "frame.h"
#include "psnes_map.h"

typedef struct PsnesBlink {
    int on;                             /* between BlinkActiveUnitUntilInput's entry and its exit */
    int civ, unit;
    uint64_t t0;                        /* its entry (the presentation's time) */
} PsnesBlink;

/* AnimateUnitMove 11C0:2C32 (its steps: CopyPortToWindow returning to 11C0:2F65; pamiga_play.c reads them alike) */
typedef struct PsnesMove {
    int active;                         /* between its entry and its exit */
    int civ, unit, dx, dy;              /* the unit and its direction's steps (g_dirDX, g_dirDY) */
    int frame;                          /* the core's steps shown so far (-1: none yet; 8: the whole square) */
    uint8_t record[12];                 /* the unit's record at the entry (its square: the one it leaves) */
} PsnesMove;

void psnes_play_reset(void);
void psnes_play_free(void);
/* Brings the frame up to date at a tick: the core frame's damage copied, the map drawn again where anything it shows
 * changed.  rom: the cartridge image (the in-game font D2:0000).  0 when there is no frame (no core frame). */
int psnes_play_update(const PsnesMapArt *a, const uint8_t *rom, const PresentFrame *core,
                      const PresentRect *core_damage, uint64_t now_us, const PsnesBlink *blink,
                      const PsnesMove *move);
PresentFrame *psnes_play_frame(void);
/* the map client's SNES pixels with the parts other windows cover (the windowless canvas's covered parts, wl.c): 1
 * with the client's place (frame) and its cw x ch XRGB pixels when the frame shows map window hwnd, else 0 */
int psnes_play_mirror(uint16_t hwnd, int32_t *cx, int32_t *cy, int32_t *cw, int32_t *ch, const uint32_t **px);
/* the in-game font's code of character c (0: a blank) */
unsigned psnes_font_code(int c);

/* The indices of the client mirror and of the world (psnes_zoom.h) beyond the art's squares: the city names' stroke
 * and black (their shadow, beyond the poles), two entries of the art's table no square uses (colour 0 of the unit
 * rows 8 and 9, which a unit leaves transparent). */
#define PSNES_IX_LABEL 128u
#define PSNES_IX_BLACK 144u
/* text in the in-game font (8 x 16 a character) into an index image of `stride` pixels a row at (x, y): the stroke
 * PSNES_IX_LABEL, the shadow PSNES_IX_BLACK, inside clip */
void psnes_text_ix(const uint8_t *rom, const char *s, int32_t x, int32_t y, uint8_t *px, int32_t stride,
                   const PresentRect *clip);
#endif
