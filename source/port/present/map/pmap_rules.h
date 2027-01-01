/*
 * pmap_rules.h - the game's own rules that the map layer and the Modern layer's probes need outside pmap_win.c: which
 * pieces a tile is made of, the meeting of two rectangles, and the order in which the game's copies of a picture go
 * through its pixels.  pmap_rules.c; with it seakey_whole and seakey_quarters (core/seakey.h) and
 * pmod_replay_composite (pmod.h).
 */
#ifndef PMAP_RULES_H
#define PMAP_RULES_H

#include <stdint.h>

#include "map/pmap_int.h"
#include "pmod.h"

/* a cell of the Modern terrain sheet (terrain-definitions.json row_layout) and where it goes: -1 over the whole
 * square, else in its quarter 0 NW, 1 NE, 2 SE, 3 SW */
typedef struct PmapTileCell {
    int row, col;
    int q;
} PmapTileCell;

#define PMAP_TILE_CELLS 10
/* the cells of the pieces that RenderTileFromKey (1118:0000) puts together for a key and a terrain, the first first;
 * those of the sheet only (no improvement and no road).  Their number, at most
 * PMAP_TILE_CELLS.  Any thread. */
int pmap_rule_tile_cells(uint32_t key, int ter, PmapTileCell *out);

/* SectRect (1100:0685): dst the part that both rectangles have, 0 when there is none; rectangles that only touch count
 * as having one.  dst may be one of the two. */
int pmap_rule_sect(const W16Rect *src1, const W16Rect *src2, W16Rect *dst);

/* OverlayTile (11A8:076F) of a shape of sw x sh pixels into one of dw x dh at (x, y): emit as for
 * pmod_replay_composite (pmod.h); sw, sh, dw, dh above 0 */
void pmap_rule_overlay(int16_t sw, int16_t sh, int16_t dw, int16_t dh, int16_t x, int16_t y, PmodEmit emit, void *ctx);

/* DrawTileToPortPixels (11A8:15CE) */
typedef struct PmapPortDraw {
    int16_t tw, th;                /* the shape, above 0 */
    int16_t pw, ph, rb, bl, bt;    /* the port: its size, the bytes of a row, its bounds' left and top */
    int16_t x, y;
    int16_t num, den;              /* the tile scale */
    uint8_t key;                   /* of pmap_rule_port_key */
    uint8_t noclip;                /* not cut at the port's right and bottom */
} PmapPortDraw;

/* the colour that is left out: of the call's key, the display's kind and the shape's first pixel */
uint8_t pmap_rule_port_key(uint8_t key, int is16, uint8_t first);

/* 1: drawn, every byte told to emit (NULL: only asked; nothing is told when the first byte lies before the port's);
 * 0: nothing of it is in the port; -1: a scale that is none */
int pmap_rule_port(const PmapPortDraw *p, PmodEmit emit, void *ctx);

#endif
