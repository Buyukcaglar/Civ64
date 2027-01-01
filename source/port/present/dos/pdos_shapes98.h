/*
 * pdos_shapes98.h - the PC-98 driver's shape set (OPT-GFX-PC98-04; docs/pc98-graphics-record.md 4.5).  The DOS
 * shape families (pdos_shapes.h) are fed from the PC-98 map sprite files BASE1.SPC, BASE2.SPC, ARMY1.SPC and
 * ARMY2.SPC, entry for entry as OVL07 1000:18C0..21C8 fills the PC-98 program's tables (the PC-98 tables' readers
 * are DOS's with the constants doubled).  Each shape keeps the sprite's full resolution (k = 2: a DOS pixel is 2 x 2
 * of the sprite's pixels, an odd width or height padded with transparent pixels) and takes each colour c (1..15) as
 * PDOS_P98_MAP_DAC + c: the play palette's entries 16..31 hold BASE.PIC's palette (pdos_ega_set_p98), the palette the
 * PC-98 program draws its map sprites in; entries 0..15 keep the DOS program's colours.  A family entry the PC-98
 * program does not fill (the report portraits, the torch, icon 7, the barbarians' other units, terrain rows 10 and
 * 11) is left out: pdos_shape then answers from the EGA set.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SHAPES98_H
#define PDOS_SHAPES98_H

#include <stdint.h>

#include "pdos_shapes.h"

#define PDOS_P98_MAP_DAC 16u          /* the play palette's first entry of BASE.PIC's 16 colours */

enum { PDOS_SPC98_BASE1 = 0, PDOS_SPC98_BASE2, PDOS_SPC98_ARMY1, PDOS_SPC98_ARMY2, PDOS_SPC98_FILES };

typedef struct PdosShapeRow98 {
    uint8_t family;                   /* PDOS_SH_* */
    uint16_t index;                   /* the family's first DOS index */
    uint16_t count;                   /* its entries */
    uint8_t file;                     /* PDOS_SPC98_* */
    uint8_t sprite;                   /* entry e (0 .. count - 1) takes sprite `sprite + e % period` of the file */
    uint8_t period;
    uint16_t ovl07;                   /* provenance: OVL07 1000:xxxx, the fill's loop */
} PdosShapeRow98;

/* the rows, in OVL07's order */
const PdosShapeRow98 *pdos_shapes98_table(uint32_t *count);

/* Builds the set from the PC-98 store (pdos_p98st.h) and installs it for pdos_shape (pdos_shapes_use_p98):
 * PDOS_D_OK, or PDOS_D_SHAPE with nothing installed and *bad_row the failing row (a sprite file the store does not
 * hold or that does not open, a sprite index past its file, an entry filled twice). */
int pdos_shapes98_open(uint32_t *bad_row);
void pdos_shapes98_close(void);
const PdosShapeStore *pdos_shapes98_store(void);   /* NULL when not open */
/* The city screen's building icon of improvement n (DOS R:0D12:7045's n, 1..45) as the PC-98's OVL01 1000:693E draws
 * it: ARMY2.SPC 37h + n for n 1..21, 37h + n - 3 for n 25..45 (DOS: page 2's 18 x 10 cells); NULL for 22..24, another
 * n, or when the set is not open. */
const PdosShape *pdos_shapes98_building(int n);
/* BASE2.SPC's sprites that the PC-98 program reads outside the families, at full resolution as the set's: the advisor
 * portraits 181..188 (D:C342.., OVL07 21CA), the research bulbs 189..192 and the warming discs 193..196 (the status
 * panel, root 1358:12AF and 1303); NULL for another sprite or when the set is not open. */
const PdosShape *pdos_shapes98_base2(int sprite);
/* The PC-98's colour of civilization civ (0..7) for the map's city box, D:1A2A + 2 civ (root 2016:0B48; the World
 * Map's dots, 2016:0DA8): BASE.PIC's colour as the map's value PDOS_P98_MAP_DAC + c; 0 for another civ. */
uint8_t pdos_shapes98_civ_colour(int civ);

#endif /* PDOS_SHAPES98_H */
