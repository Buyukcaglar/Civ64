/*
 * pdos_shapes.h - the DOS start-up shape cut O5:1455 (extension D2; design
 * docs/verify/ext-d1-draft-E.md E.9; docs/dos/SPRITES.md 1..6).  The store repeats the procedure on a
 * 320x200 page-1 work buffer filled from the decoded pictures, at activation; renderers ask for a
 * shape by the DOS receiver's family and the DOS index.  Two sets are cut, the 256-colour one and the EGA one
 * (OPT-GFX-EGA-04; SPRITES 2 step 6', 5): pdos_shape answers from the set of the program's driver (pdos_ega_active).
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SHAPES_H
#define PDOS_SHAPES_H

#include <stdint.h>

#include "pdos_common.h"
#include "pdos_pic.h"

typedef struct PdosShape {
    uint16_t w, h;            /* G#2's width and height (TORCH: the picture's) */
    const uint8_t *px;        /* w * h palette indices, row-major; 0 is transparent */
    uint8_t k;                /* OPT-GFX-PC98-03: 2 for a shape grabbed from a PC-98 page (pdos_grab): px then holds
                               * 2w x 2h pixels; 0 or 1: w x h */
} PdosShape;

enum PdosShapeFamily {        /* named after the DOS receiver; index i is the DOS word receiver + 2i */
    PDOS_SH_REPORT,           /* DGROUP:DF62, 3: SP299 report portraits */
    PDOS_SH_TERRAIN,          /* DGROUP:B886, 192: T[t][m] at 16t + m, [12][16]; the 256-colour cut fills rows
                                 0..9, the EGA cut rows 0..11 with m 0 and 1 (O5:1667..16B1 stores B886 + 32i and
                                 B888 + 32i for i 0..11, through BA05; no other code uses B9C6..BA05) */
    PDOS_SH_COAST,            /* DGROUP:D294, 32: quarter k of land pattern i at 4i + k */
    PDOS_SH_MOUTH,            /* DGROUP:D2D4, 4: river mouths N, E, S, W */
    PDOS_SH_ROAD,             /* DGROUP:B27A, 8 */
    PDOS_SH_RAIL,             /* DGROUP:B29A, 8 */
    PDOS_SH_CITYTILE,         /* DGROUP:B2BA, 1 */
    PDOS_SH_RIVER,            /* DGROUP:6DFE, 32: 6E1E is entries 16..31; entries 0 and 16 not cut */
    PDOS_SH_PALACE,           /* DGROUP:D21C, 60: [style 0..2][20], D244 = 20, D26C = 40 */
    PDOS_SH_EDGE,             /* DGROUP:7EEC, 4: unexplored edges N, E, S, W */
    PDOS_SH_ICON,             /* DGROUP:D4CE, 320: R:1DC4:009A's table, units at 64 + 32c + j */
    PDOS_SH_CITIZEN,          /* DGROUP:6E96, 9 */
    PDOS_SH_GRASS,            /* DGROUP:B880, 1 */
    PDOS_SH_NEWS,             /* DGROUP:DF0C, 1 */
    PDOS_SH_TORCH,            /* DGROUP:6E92, 1: TORCH.PIC as one shape */
    PDOS_SH_COUNT
};
#define PDOS_SHAPE_ENTRIES 676u   /* the families' entries summed */

int pdos_shape_count(int family);                     /* entries of that DOS table; 0 if invalid */
const PdosShape *pdos_shape(int family, int index);   /* NULL: not cut by DOS, or out of range */

#define PDOS_POINTER_HOT_X 0  /* R:01A8:0139 and every other R:0000:1697 call (FORMATS 4) */
#define PDOS_POINTER_HOT_Y 0
#define PDOS_PAGE2_ART_X 160  /* O5:1484..14A4: G#20 page 1 (160, 50, 160x150) to page 2 (160, 50) */
#define PDOS_PAGE2_ART_Y 50
#define PDOS_PAGE2_ART_W 160
#define PDOS_PAGE2_ART_H 150

/* ---- the cut (E.9.3) ------------------------------------------------------------------------- */
/* the page a row cuts from: page 1 holding SP299.PIC (step 3), TER257.PIC (step 6), SP257.PIC (step 8, 256 colours),
 * SPRITES.PIC (page 3 at step 6', and its copy on page 1 at step 8 on EGA); TORCH.PIC whole */
enum { PDOS_SRC_SP299 = 0, PDOS_SRC_TER257, PDOS_SRC_SP257, PDOS_SRC_SPRITES, PDOS_SRC_TORCH, PDOS_SRC_COUNT };
enum {
    PDOS_CUT_CUT = 0,         /* G#2 of each entry's rectangle from the page */
    PDOS_CUT_COPY_PREV,       /* each entry holds the previous entry's handle (O5:1506..1518) */
    PDOS_CUT_COPY,            /* the entry holds entry x0 of family `source` (O5:1891..1894) */
    PDOS_CUT_UNITS,           /* per civilisation c: the recolouring, then the entries + 32c */
    PDOS_CUT_WHOLE            /* the whole `source` picture as one shape (TORCH, R:01A8:0102) */
};
typedef struct PdosCut {
    uint8_t family, source, kind;         /* source: PDOS_SRC_*, or a family for PDOS_CUT_COPY */
    uint16_t first, step, rstep, count, per_row;
                                          /* entry e (0 .. count - 1), col e % per_row, row
                                             e / per_row: index first + step * col + rstep * row */
    int16_t x0, y0, cx, ry, w, h;         /* x = x0 + cx * col, y = y0 + ry * row */
    uint16_t o5_from, o5_to;              /* provenance, checked by registry.py (E.13.4) */
    uint16_t disp;                        /* the DGROUP displacement of the listing's store */
} PdosCut;

typedef struct PdosShapeStore {
    const PdosShape *entry[PDOS_SHAPE_ENTRIES];   /* by family base + index; NULL: uncut */
    uint16_t owner[PDOS_SHAPE_ENTRIES];           /* the entry that cut the shape an entry holds */
    PdosShape *shapes;        /* the cut shapes (host_alloc) */
    uint32_t nshapes;
    uint8_t *pixels;          /* their pixels, one block (host_alloc) */
    uint32_t pixel_bytes;
    uint32_t filled;          /* entries not NULL */
} PdosShapeStore;

/* The DOS cut table, in DOS order (the 256-colour path). */
const PdosCut *pdos_shapes_table(uint32_t *count);
/* The EGA path's table, in DOS order: the rows before step 6, the two rows of O5:1667..16B1 from page 3 (SPRITES 5),
 * then the rows of step 8 with SPRITES.PIC's copy as their page (O5:165F: page 3 to page 1; step 7 skipped). */
const PdosCut *pdos_shapes_table_ega(uint32_t *count);
/* Runs a cut table on the source pages (src[PDOS_SRC_*]: 320x200 X0 pages, or TORCH) with the civilisation colour
 * words: PDOS_D_OK, or PDOS_D_SHAPE with *bad_row the failing row (a rectangle outside 320x200, an index outside its
 * family, a source of another size, an entry filled twice or copied from an empty one) and nothing allocated. */
int pdos_shapes_build(PdosShapeStore *out, const PdosCut *cuts, uint32_t ncuts,
                      const PdosPic *const src[PDOS_SRC_COUNT], const uint16_t main_colour[8],
                      const uint16_t second_colour[8], uint32_t *bad_row);
void pdos_shapes_free(PdosShapeStore *s);
/* E.9.4 on a 320x200 page: rows 160..191 to 128..159; main colour 15: 15 -> 11; main colour 7:
 * 7 -> 3; 10 -> main; 2 -> second (the low bytes, as G#3 takes them), each a full pass in order. */
void pdos_shapes_unit_recolour(uint8_t *page, uint16_t main_colour, uint16_t second_colour);

/* The EGA pages the EGA table cuts from, 320 * 200 bytes each (the caller's): page 1 at step 3, SP299.PIC written by
 * E#19 at (0, 0) through its E0 table (pdos_ega_pic_px; O5:1474..147C), and page 3 at step 6', SPRITES.PIC, which has
 * no E0 table, so its 4-bit pixels (O5:1637..1644).  0 when either picture is not 320x200. */
int pdos_shapes_ega_pages(const PdosPic *sp299, const PdosPic *sprites, uint8_t *page1, uint8_t *page3);

/* The store's instances (pdos_assets activation step 7): the 256-colour set from the decoded pictures (src: SP299,
 * TER257, SP257, TORCH; SPRITES unused), the EGA set from the same pictures (SP299, SPRITES, TORCH) through
 * pdos_shapes_ega_pages.  Each as pdos_shapes_build. */
int pdos_shapes_open(const PdosPic *const src[PDOS_SRC_COUNT], const uint16_t main_colour[8],
                     const uint16_t second_colour[8], uint32_t *bad_row);
int pdos_shapes_open_ega(const PdosPic *const src[PDOS_SRC_COUNT], const uint16_t main_colour[8],
                         const uint16_t second_colour[8], uint32_t *bad_row);
void pdos_shapes_close(void);                         /* both sets */
const PdosShapeStore *pdos_shapes_store(void);       /* the 256-colour set; NULL when not open */
const PdosShapeStore *pdos_shapes_store_ega(void);   /* the EGA set; NULL when not open */
/* OPT-GFX-PC98-04: the PC-98 driver's set (pdos_shapes98.h), NULL: none.  While one is given and the program's driver
 * is not VGA (pdos_ega_active), pdos_shape answers from it, and from the EGA set for an entry it does not hold. */
void pdos_shapes_use_p98(const PdosShapeStore *s);
/* MODERN-44: the shapes' generation, bumped by every pdos_shapes_build, pdos_shapes_free and pdos_shapes_use_p98 (so
 * by every open and close of a set, the PC-98 set's too): unchanged since a reading, every shape pdos_shape answered
 * then is the same shape with the same pixels (the stores' pixels are written only while they are built, before
 * pdos_shape can answer from them; pdos_cursor.c's key) */
uint32_t pdos_shapes_gen(void);

#endif /* PDOS_SHAPES_H */
