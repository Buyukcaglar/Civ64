/*
 * pdos_glyph.h - the DOS text engine and the text helpers of the root (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 10.2, 10.3, 4.3; DRIVER 4 G#4, G#12, G#21; FORMATS 2).  G#21 draws
 * with the fonts of the asset store (area E's pdos_font*) or, in the unit tests, with a PdosFontSet
 * of the test's own; the helpers are the root routines R:0182:002A..00EF, the truncation R:1F4D:04F7,
 * the wrapping R:1F4D:0000/0088 and the `$` tokens R:1F4D:0471.  Widths always come from the DOS
 * metrics (10.3).  Strings are byte strings; the engine never writes the caller's (the cut that DOS
 * makes by writing a 0 is made on a copy).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_GLYPH_H
#define PDOS_GLYPH_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_draw.h"
#include "pdos_font.h"

/* The fonts the engine uses: NULL (the default) the store's (pdos_assets.h), else this set, which
 * the caller keeps alive (tests build one by hand: no DOS bytes). */
void pdos_glyph_fonts(const PdosFontSet *s);

/* G#4 CharWidth G:0000:115D: (fixed width or the table entry) + the character spacing, as a byte
 * sign-extended; 0 for a code of 80h or above, outside first..last, or a bad font */
int16_t pdos_char_width(int font, int ch);
/* G#12 FontLineHeight G:0000:11AE: height + line spacing; 0 for a bad font */
int16_t pdos_line_height(int font);

/* G#21 DrawText G:0000:11D7 (through G#43 G:0000:11F0: right, left and vertical clip, then the glyph
 * rows G:0000:0FAC).  Font = p->font; clip 0..maxx, 0..maxy of the port; codes outside first..last
 * are skipped without advance; a byte of 80h or above sets the colour to byte & 7Fh for the rest of
 * the string; opaque (low byte of p->style is 1): set bits in the colour, clear bits in p->bg, over
 * width + spacing columns, plainly stored; otherwise only set bits, with the raster operation of
 * the colour word, over width columns (width + spacing for the last character).  The row count
 * includes the line spacing when bit 0 of the style is set.  Returns the x after the text in port
 * coordinates, or x - ox on an early exit (empty string, bad font, fully clipped); at the end of a
 * string it stores the final colour in the low byte of p->colour. */
int16_t pdos_draw_text(PdosPort *p, int16_t x, int16_t y, const uint8_t *s);

/* ---- the root's text helpers (R:0182) on a port --------------------------------------------------- */
/* R:0182:002A: p->colour = colour, then G#21 in the port's style */
int16_t pdos_text(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour);
/* R:0182:005C: transparent (style 0), then the style is 1 */
int16_t pdos_text_t(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour);
/* R:0182:0086: transparent in colour 0 at y + 1, then in `colour` at y */
void pdos_text_shadow(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour);
/* R:0182:00B3: transparent, starting at cx - W / 2 with W the width below (W >= 0: floor) */
void pdos_text_centred(PdosPort *p, const uint8_t *s, int16_t cx, int16_t y, uint16_t colour);
/* R:0182:00EF: the sum of G#4 over every byte of the string in p->font (trailing spacing included) */
int16_t pdos_text_width(const PdosPort *p, const uint8_t *s);
/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 3, 4.4): the PC-98 program's centred text (1321:00E0) on a k = 2
 * port, in PC-98 pixels: transparent, from x = cx - W / 2 with W the PC-98 width (twice DOS's, slot 4) at row y.  An
 * odd x or y, between two DOS pixels, is drawn through the port shifted by one PC-98 pixel; the port's colour and
 * style end as pdos_text_centred leaves them. */
void pdos_text98_centred(PdosPort *p, const uint8_t *s, int32_t cx, int32_t y, uint16_t colour);

/* R:1F4D:04F7 on the writable string s (NUL-terminated within `cap`): while its width in p->font
 * exceeds maxw, the last byte goes and, unless the third from last is a space, the second from
 * last becomes '.'.  Choice B12: a byte before the string counts as no space, and an empty string
 * ends the loop. */
void pdos_truncate(const PdosPort *p, uint8_t *s, int16_t maxw);

/* R:1F4D:0000 (columns): over the buffer, NUL-terminated within `cap`: a '^' becomes a space and
 * the byte after it a line feed; a line feed restarts the count; a space becomes a line feed when
 * the count has passed `columns` and the next byte is not a space; a line feed is appended when
 * the last line is not empty. */
void pdos_wrap_prepare(uint8_t *buf, size_t cap, int16_t columns);
/* R:1F4D:0088: draws the buffer transparent in p->font, breaking at '^', a line feed, or before a
 * word that would pass columns * 8 pixels, advancing y by the line height and stopping below
 * y = 192; returns the new y.  The buffer is restored. */
int16_t pdos_wrap_draw(PdosPort *p, uint8_t *buf, int16_t columns, int16_t x, int16_t y,
                       uint16_t colour);

/* R:1F4D:0471: each of the five tokens "$US", "$THEM", "$BUCKS", "$RPLC1", "$RPLC2" in the buffer
 * (NUL-terminated within `cap`) is replaced, every occurrence, by the matching value (what the game
 * keeps in the 22-byte strings at DGROUP:3037.. and the core supplies, rule 4); a NULL value is "". */
#define PDOS_TOKENS 5
void pdos_tokens(uint8_t *buf, size_t cap, const char *const values[PDOS_TOKENS]);

#endif /* PDOS_GLYPH_H */
