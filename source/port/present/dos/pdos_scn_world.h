/*
 * pdos_scn_world.h - the World reports and the historian (extension D7c; docs/verify/BRIEF-d7.md unit D7c; design
 * docs/verify/ext-d1-draft-B.md 6.3, 8.1, 8.5, 12.2, B17; docs/dos/SCENES-PLAY.md 7.14, 7.15; SPRITES.md 7;
 * DOS-PROFILE.md rows 73..77 and 123).
 *
 * The DOS parts of the six screens that pdos_scn_report.c's frame (D7a) does not draw as the core's primitives:
 *   - the World Map (O12:0000, F10; ShowWorldMap 1188:013F): DOS draws the explored squares 4 x 4 on the whole screen,
 *     Windows 6 x 6 in a frame.  The core's drawing is dropped; the DOS map is drawn from the core's world state as
 *     D6e's small map reads it (B 12.2, B17): g_humanPlayer, g_revealAll (DOS DGROUP:D806, the pairing inferred),
 *     g_capitalX, g_tileVisibility, the map page (g_lpScreenBuffer: the terrain colour at (x, y) through
 *     g_terrainByMapColor, the improvements at (x, y + 100), the occupancy at (x + 160, y)), g_cities and g_units.
 *     The layout is O12:0048..0177: x offset 28h - the human's capital x (0 with DGROUP:D806), y offset
 *     19h - (min + max) / 2 (truncated) over the y of the human's units (type not FFh) and cities (owner the human),
 *     0..31h when row 0 or 49 is seen anywhere.  A square (O12:02AD..0361, 01A8..02A7) is drawn when the human has
 *     seen it (visibility & 1 << human) and its row y + y offset is on the map, or always with D806: at
 *     (4 WrapMapX(x + xoff), 4 (y + yoff)) the 4 x 4 terrain tile of page 2 (160 + 4t, 111 + 4((x + y) & 1)) by G#20
 *     (O12:032A..0359); a city square (improvements bit 0; R:1DC4:00BA's city) unless its knownSize is 0, D806 is 0
 *     and its owner is not the human: R:0000:0BFA(sx, sy, 4, 4, [1946h + 2 owner]) with the occupancy's owner;
 *     otherwise the units' civilization (occupancy bit 3), a foreign one only when the unit R:1AEA:1458 finds there
 *     was seen by the human (+9 visibleTo, sign-extended) or D806: R:0000:0BFA(sx + 1, sy + 1, 3, 3, 0) then
 *     (sx, sy, 3, 3, [1946h + 2 civ]).  Both callers pass 1 (R:0403:3492, R:1C84:079C): terrain tiles, not the
 *     argument-0 fills of O12:0182..01A5.  The key wait follows (CloseReportScreen's, I-report);
 *   - the historian's mini palace (O12:0CAD..0CCD: R:0238:14A3(civ, size, 80h, y - 0Dh)): R:0238:14A3's ground line
 *     (x - 5, y + 13)..(x + 44h, y + 13) in colour 2 (R:0238:14B1..14C5), then each built slot i at (x + 7i, y - 1)
 *     (G#32, R:0238:16B6..16CD), the slot's shape the core's DrawTile handle by provenance (S7, as D6e's status
 *     panel draws it);
 *   - Top 5's wonder icons (O3:0BA5..0C25): left to right from x 30h + clamp(8 size, 0, A0h) + 8, 13h apart, drawn
 *     while x < 125h (the core's from 119h right to left, 18h apart);
 *   - the Score's wonder icon (O20:0F80..0F8C: R:0D12:7045(id, x, y - 2) on DOS's line, 2 above the core's) .
 * Pure: the state is read through an injected function; the drawing is into the ports given.  No random number,
 * no emulation write (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_WORLD_H
#define PDOS_SCN_WORLD_H

#include <stdint.h>

#include "pdos_mach.h"

#define PDOS_WORLD_W 80
#define PDOS_WORLD_H 50

/* the core's world state the World Map reads (pdos_world_read) */
typedef struct PdosWorldState {
    int16_t human;                              /* g_humanPlayer 12D8:4300 (DOS DGROUP:D7EE) */
    int16_t reveal;                             /* g_revealAll 12D8:4302 (DOS DGROUP:D806, inferred) */
    int16_t capital_x;                          /* g_capitalX[human] 12D8:391E (DOS DGROUP:DCEC) */
    uint8_t vis[PDOS_WORLD_W * PDOS_WORLD_H];   /* g_tileVisibility 13E8:000A, x * 50 + y (DOS seg [6434h]:0740h) */
    int16_t terrain[PDOS_WORLD_H][PDOS_WORLD_W];  /* GetTerrainType 1110:16C0's rule (R:1AEA:134A) */
    uint8_t impr[PDOS_WORLD_H][PDOS_WORLD_W];   /* the map page's pixel (x, y + 100) (R:1AEA:1585's low nibble) */
    uint8_t occ[PDOS_WORLD_H][PDOS_WORLD_W];    /* the map page's pixel (x + 160, y): civ bits 0..2, units bit 3 */
    uint8_t cities[128 * 28];                   /* g_cities 1420:54FC (DOS DGROUP:70EC) */
    uint8_t units[8 * 128 * 12];                /* g_units 1420:62FC (DOS DGROUP:81D4) */
    uint8_t before[8];                          /* the visibleTo byte of unit -1 of each civilization (the byte 3
                                                   below its first unit: an index -1 from a stale occupancy) */
    uint8_t colour[8];                          /* the DOS civilization colours [1946h + 2 civ] */
} PdosWorldState;

/* the state through `read` (emulated memory: the bytes copied) and the colours through `colour`: 1, or 0 when a read
 * failed (nothing is drawn then) */
int pdos_world_read(PdosWorldState *st, uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n),
                    uint16_t (*colour)(int civ));

/* O12:0048..0177: the offsets */
void pdos_world_layout(const PdosWorldState *st, int16_t *xoff, int16_t *yoff);

/* what O12:0000(1) draws for the square (x, y) with the offsets given */
typedef struct PdosWorldSquare {
    uint8_t drawn;                              /* 0: not drawn */
    int16_t sx, sy;                             /* its screen position (4 WrapMapX(x + xoff), 4 (y + yoff)) */
    int16_t tx, ty;                             /* the page-2 tile (160 + 4t, 111 + 4((x + y) & 1)); tx < 0: none (t
                                                   outside 0..15) */
    uint8_t mark;                               /* 0 none, 1 a city (4 x 4), 2 units (3 x 3 and its shadow) */
    uint8_t colour;                             /* the mark's colour */
} PdosWorldSquare;
void pdos_world_square(const PdosWorldState *st, int16_t xoff, int16_t yoff, int x, int y, PdosWorldSquare *out);

/* the whole map into dst (O12:002D's fill (0, 0, 320, 200, 0), then every square), the tiles from page2 (page 2 of
 * the A machine); the squares drawn */
int pdos_world_draw(const PdosWorldState *st, const PdosPort *page2, PdosPort *dst);
/* OPT-GFX-PC98-05 (docs/pc98-graphics-record.md 4.10): the PC-98's OVL13 1000:0000 into dst (a port of k 2, PC-98
 * pixels): the fill in 0, every square's flat 8 x 8 fill (ocean 10, land 8: no tiles), a city's 8 x 8 in its colour
 * with black frames at its edge and two pixels in, units 5 x 5 at (+1, +1) over a black 5 x 5 at (+2, +2); st's
 * colours are the caller's (the PC-98's D:1AE2[D:1A2A[civ]]); the squares drawn */
int pdos_world_draw98(const PdosWorldState *st, PdosPort *dst);

/* the historian's mini palace R:0238:14A3(civ, size, x, y) into p: the ground line, then slot i's handle h[i] (0:
 * none) by provenance at (x + 7i, y - 1); the slots drawn */
int pdos_world_palace(PdosPort *p, int16_t x, int16_t y, const uint16_t h[9]);

/* Top 5's j-th wonder icon (0-based, in wonder order) of a city of size `size`: its DOS x (O3:0BA5..0C1A), or -1 when
 * DOS does not draw it (x >= 125h) */
int16_t pdos_world_top5_icon_x(int size, int j);

/* the Score's wonder icon: the core's y (line + o, o -2, 0 or 1 by g_scoreRowSpacing at 1040:152E..1545) to DOS's
 * (O20:0F80..0F8C: DOS's line, 2 above the core's, - 2) */
int16_t pdos_world_score_icon_y(int16_t core_y, int16_t spacing);

#endif /* PDOS_SCN_WORLD_H */
