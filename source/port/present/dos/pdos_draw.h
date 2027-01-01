/*
 * pdos_draw.h - the DOS graphics driver in portable C (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 4.1, 4.2; DRIVER 3.3, 4).  One function for each driver entry or
 * root routine the DOS program's drawing reaches, working on a PdosPort over a PdosSurf.  The
 * contracts are DRIVER.md's; each function's comment cites the listing address.
 *
 * Rules for every function (4.1): coordinates are 16-bit as on DOS (a product or sum that DOS forms
 * in 16 bits wraps in 16 bits here); on a DOS page the pixel offset is the 16-bit sum rowtab[y] + x
 * and a write at an offset of 64000 or more is dropped and counted (PDOS_DIAG_OOB); a loop that DOS
 * would run 65536 times (a zero count) runs here and stops at PDOS_LOOP_CAP passes (PDOS_DIAG_LOOP_
 * CAP); every function adds what it changed to the surface's damage and bumps its gen.  A port of
 * k = 2 draws every DOS pixel as a 2 x 2 block (pdos_mach.h).  No function reads an emulation.
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_DRAW_H
#define PDOS_DRAW_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_p98.h"
#include "pdos_pic.h"
#include "pdos_shapes.h"

#define PDOS_LOOP_CAP (1u << 24)  /* passes of a 65536 x 65536 DOS loop the model runs */

enum { PDOS_OP_STORE = 0, PDOS_OP_AND, PDOS_OP_OR, PDOS_OP_XOR };   /* G#41's raster operations */

/* ---- pixel access (also used by pdos_glyph and pdos_ui) ------------------------------------------ */
/* G:0000:0208 (G#41): the operation a colour word names, bits 0..1 of its high byte */
static inline int pdos_colour_op(uint16_t colour)
{
    return (int)((colour >> 8) & 3u);
}
/* the pixel at port coordinates (x, y), origin added: 0 and a diagnostic outside the surface */
uint8_t pdos_get(const PdosPort *p, int32_t x, int32_t y);
/* writes the pixel at port coordinates with a raster operation; extends *bb (surface pixels, may
 * be NULL) by what it wrote; a write outside the surface is dropped and counted */
void pdos_put(PdosPort *p, int32_t x, int32_t y, uint8_t v, int op, PresentRect *bb);
/* MODERN-40: pdos_put(p, x + i, y, v[i], PDOS_OP_STORE, bb) for i = 0 .. n - 1 in that order (nothing for n <= 0):
 * the same bytes, box and diagnostics, a row wholly on the surface in one loop */
void pdos_put_row(PdosPort *p, int32_t x, int32_t y, const uint8_t *v, int32_t n, PresentRect *bb);

/* ---- G#2 .. G#32 ---------------------------------------------------------------------------------- */
/* a grabbed copy of a page rectangle: the DOS save-under of a scene renderer */
typedef struct PdosShapeBuf {
    PdosShape sh;             /* w, h, px (0 is transparent when drawn) */
    uint8_t *own;             /* host_alloc; NULL for an empty grab */
} PdosShapeBuf;
/* G#2 GrabSprite G:0000:0B85: absolute coordinates, no clip (a read outside the surface is 0).
 * The DOS sprite-arena capacity is not modelled (review F2): DOS builds into the arena that G#18
 * opened, BeginSprite G:0000:0A78/0A84 builds nothing when it is closed or full, and AddSpriteRow
 * G:0000:0AF9..0B14 drops the rows that do not fit; here every row is grabbed into a host buffer. */
void pdos_grab(const PdosSurf *s, int16_t x, int16_t y, int16_t w, int16_t h, PdosShapeBuf *out);
void pdos_shapebuf_free(PdosShapeBuf *b);
/* G#3 RecolourRect G:0000:009A: origin added, no clip; every pixel equal to `old` becomes `nw`.
 * w = 0 or h = 0 runs 65536 passes (the DOS loop count). */
void pdos_recolour(PdosPort *p, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t old, uint8_t nw);
/* G#6 DrawSpriteClipped G:0000:0C3E, clip G:0000:0C77, draw G:0000:0D68: clip 0..maxx, 0..maxy of
 * the port, colour 0 transparent; returns the rectangle of the clipped sprite in port coordinates
 * (G:CS:08C2: x, y of the first drawn pixel, drawn width and height), empty when nothing shows */
PresentRect pdos_sprite_clipped(PdosPort *p, int16_t x, int16_t y, const PdosShape *sh);
/* G#32 DrawSprite G:0000:0D47: no clip, colour 0 transparent; NULL, a width or a height of 0 draw
 * nothing (G:0000:0D12) */
void pdos_sprite(PdosPort *p, int16_t x, int16_t y, const PdosShape *sh);
/* G#14 GetPixel G:0000:038C: absolute coordinates (no origin) */
uint8_t pdos_get_pixel(const PdosSurf *s, int16_t x, int16_t y);
/* G#19 WriteRow G:0000:03DF: (count + 1) / 2 words from src to the surface at (x, y), so an odd
 * count writes one byte more, read from src[count] (the caller's buffer holds it); absolute.  The
 * word count is 16-bit (G:0000:03F4..03F8), so count FFFFh writes nothing.  On an EGA surface E#19
 * (EGA-DRIVER 4.1): from x AND NOT 7, (count + 15) >> 4 words of 16 pixels read from src (from the
 * rounded start), each index through the machine's E0 table by (x + y) parity. */
void pdos_write_row(PdosSurf *s, int16_t x, int16_t y, const uint8_t *src, uint16_t count);
/* R:1FA1:0220 / 0254 / 026C, the root's picture reader, on machine m.  The chunk walk R:0000:1096..112D runs for
 * every load (on EGA it loads the picture's E0 table, pdos_ega_chunks); then with `pixels` the 200 rows go into page
 * `page` (VGA: as they are; EGA: E#19 through the table, pdos_write_row), and with `palette` the M0 chunk into the
 * DAC (VGA only: EGRAPHIC's slot 28 takes no M0, EGA-DRIVER 4.2).  A picture or page that is not 320 x 200 leaves
 * the page as it is (PDOS_DIAG_FILE, 0 returned); else 1. */
int pdos_load_pic(PdosMach *m, int page, const PdosPic *pic, int pixels, int palette);
/* OPT-GFX-PC98-03: on the PC-98 driver's machine (PdosMach.p98) pdos_load_pic takes the PC-98 picture of the DOS
 * picture's name (pdos_p98_pic_for) through this: with `pixels` its 640 x 400 pixels into page `page` (640 x 400),
 * with `palette` its palette into the DAC's entries 0..15 (pdos_p98_dac).  No picture, or another page size: the
 * page as it is (PDOS_DIAG_FILE, 0 returned); else 1. */
int pdos_load_p98_pic(PdosMach *m, int page, const PdosP98Pic *q, int pixels, int palette);
/* OPT-GFX-PC98-03 (G#33, NGRAPHIC 1000:195F): sprite i of a PC-98 sprite file with its top-left corner at PC-98 pixel
 * (x, y) of a page of the PC-98 driver, at full resolution (pdos_p98_spc_draw: colour 0 transparent, clipped), its
 * damage noted.  An index the file lacks draws nothing (PDOS_DIAG_FILE). */
void pdos_p98_sprite(PdosSurf *s, const PdosP98Spc *spc, uint32_t i, int32_t x, int32_t y);
/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 4.3): the PC-98 program's own rectangles at PC-98 pixels from the
 * origin of a port of k 2 (a page of the PC-98 driver), each pixel written plainly, clipped (PDOS_DIAG_OOB), damage
 * noted; a port of k 1 draws nothing (PDOS_DIAG_OOB).
 *   - pdos_p98_fill: FillRect 0000:33BA, the w x h pixels from (x, y);
 *   - pdos_p98_frame: DrawRect 2243:09B8, its four lines (x, y)-(x + w, y), (x, y + h)-(x + w, y + h),
 *     (x + w, y)-(x + w, y + h), (x, y)-(x, y + h) through DrawLine 1321:0008, both ends drawn (inferred: as DOS's
 *     G# line);
 *   - pdos_p98_recolour: the pixels of colour `old` among the w x h from (x, y) to `nw` (the name field's cursor,
 *     root 0000:5450, taken as DOS's recolour; OPT-GFX-PC98-05: the menu's bar, 1358:1ED0);
 *   - pdos_p98_bevel (OPT-GFX-PC98-05): 2243:0A20(x, y, w, h, c1, c2), the bottom (x .. x + w, y + h) and the left
 *     (x, y + 1 .. y + h) in c1, then the top (x .. x + w, y) and the right (x + w, y .. y + h) in c2;
 *   - pdos_p98_line (OPT-GFX-PC98-06): DrawLine 1321:0008, (x1, y1)-(x2, y2) one pixel wide, both ends drawn, in DOS's
 *     G# line steps (inferred: NGRAPHIC's own steps were not read).
 * On a page of the PC-98 driver colours keep bits 0..3 (as NGRAPHIC's four planes), so the colour PDOS_P98_MAP_DAC + c
 * lands there as c; on another surface of k 2 it is stored as it is. */
void pdos_p98_fill(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t colour);
void pdos_p98_frame(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t colour);
void pdos_p98_recolour(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t old, uint8_t nw);
void pdos_p98_bevel(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t c1, uint8_t c2);
void pdos_p98_line(PdosPort *p, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t colour);
/* OPT-GFX-PC98-05: p's copy on which DOS pixel (*x, *y) has its top-left at PC-98 pixel (px, py) of p (an odd value
 * through the origin), for DOS's text and sprites at the PC-98 program's places */
PdosPort pdos_p98_at(const PdosPort *p, int32_t px, int32_t py, int16_t *x, int16_t *y);
/* G#20 CopyRect G:0000:07D8: origins added, opaque, no clip, no overlap handling: each row words
 * then the odd byte, top to bottom, left to right (so an overlap copies as the DOS loop does);
 * w = 0 or h = 0 copy nothing */
void pdos_copy_rect(const PdosPort *src, int16_t sx, int16_t sy, uint16_t w, uint16_t h,
                    PdosPort *dst, int16_t dx, int16_t dy);
/* G#31 ShowPage G:0000:063C: page `page` to page 0 (the pointer is not drawn: ext-d1-draft-B.md
 * 6.7); page 0 does nothing.  DOS first draws the shown pointer into page n (G#9 from G:0000:064D)
 * and restores the save-under into page 0 only (G#15, G:0000:0251), so page n keeps a "ghost"
 * pointer that a later CopyRect from it carries; not modelled (host cursor; review F5). */
void pdos_show_page(PdosMach *m, int page);
/* G#5 ClearPage G:0000:0696: the page filled with a colour */
void pdos_clear_page(PdosMach *m, int page, uint8_t colour);

/* G#10 DissolveToScreen G:0000:06B7: the copy of a page to page 0 in the order of a 16-bit Galois
 * register (mask B400h, start 1, a value above FA00h skipped, offset = value - 1): every offset
 * 0..63999 exactly once.  The state is the caller's so that area C steps it per DOS frame. */
typedef struct PdosDissolve {
    int src_page;
    uint16_t lfsr;            /* the register (si) */
    uint32_t done;            /* offsets copied */
    uint32_t per_frame;       /* pixels a frame copies */
} PdosDissolve;
/* duration 0: the whole page in the first frame; else 8800 / duration pixels a frame (at least 1;
 * G:0000:06EF: 2260h / duration), 146 frames for duration 20 */
void pdos_dissolve_start(PdosDissolve *d, int src_page, uint16_t duration);
/* one DOS frame; 1 when every pixel has been copied (a started page 0 finishes at once) */
int pdos_dissolve_frame(PdosDissolve *d, PdosMach *m);
/* all remaining frames (an abandoned timeline, C.5.2) */
void pdos_dissolve_finish(PdosDissolve *d, PdosMach *m);

/* ---- root routines -------------------------------------------------------------------------------- */
/* R:0000:0BFA FillRect through G#48 and G#39 FillSpansReg (G:0000:040A): w <= 0 or h <= 0 draw
 * nothing; the rows are y + oy .. y + oy + h - 1 (nothing when the first is negative), a row whose
 * left is above its right is skipped, and a one-pixel row is skipped at column 0 and at the surface's
 * span column (G:0000:1986: 319 at start, the port's largest x after a line or pixel); the colour is
 * the low byte, stored plainly (the raster operation of the colour word is ignored by G#39). */
void pdos_fill_rect(PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t colour);
/* R:0000:100A DrawLine with the clip R:0000:0E3C (Cohen-Sutherland against 0..maxx, 0..maxy with
 * the listing's rounding and the +-7F00h substitution of a divide overflow, R:0000:0FE9) and G#41,
 * G#42 LineReg (G:0000:0599): the raster operation of the colour word, the end points ordered by y,
 * max(|dx|, |dy|) + 1 pixels with the error starting at -((major + 1) / 2) */
void pdos_line(PdosPort *p, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t colour);
/* R:0000:104F PutPixel: nothing outside 0..maxx, 0..maxy; the colour word's raster operation */
void pdos_pixel(PdosPort *p, int16_t x, int16_t y, uint16_t colour);

#endif /* PDOS_DRAW_H */
