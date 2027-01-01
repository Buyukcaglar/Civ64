/*
 * pdos_font.h - the DOS font file FONTS.CV (extension D2; design docs/verify/ext-d1-draft-E.md E.7;
 * docs/dos/FORMATS.md 2; the driver MGRAPHIC.EXE, DRIVER 1.7, 3.4).  Mirrors gen/dos/fontcv.py.  The
 * data and the driver's two metric functions G#4 and G#12; glyph drawing is area B's.
 */
#ifndef PDOS_FONT_H
#define PDOS_FONT_H

#include <stdint.h>

#include "pdos_common.h"

#define PDOS_FONT_MAX 64          /* a choice: the pinned file has 9 */

typedef struct PdosFont {
    uint8_t first, last, bpr, fixed, height, spacing, extra, byte7;  /* P-8..P-1 */
    uint16_t k;               /* last - first + 1 */
    uint32_t bitmap;          /* file offset P */
    uint32_t stride;          /* k << (bpr - 1): G:0000:13AA..13AD */
    const uint8_t *widths;    /* k bytes at P - 8 - k when fixed == 0, else NULL */
} PdosFont;

typedef struct PdosFontSet {
    const uint8_t *data;      /* the file, borrowed */
    uint32_t size;
    int count;                /* N */
    PdosFont font[PDOS_FONT_MAX + 1];   /* 1..N */
} PdosFontSet;

/* PDOS_D_OK, PDOS_D_TRUNC or PDOS_D_FONT (E.7 "Parse"). */
int pdos_font_parse(const uint8_t *data, uint32_t size, PdosFontSet *out);

/* The model functions on one set (the store's pdos_font_* use the store's set): */
const PdosFont *pdos_fontset_font(const PdosFontSet *s, int n);          /* NULL: invalid n */
/* the word G:0000:0FAC reads for glyph row `row` (0 .. height + extra - 1) of code: the bytes at
 * P + row * stride + (code - first) * bpr as first << 8 | second, a byte past the file reading 0;
 * 0 for an invalid n, code or row */
uint16_t pdos_fontset_row(const PdosFontSet *s, int n, int code, int row);
/* G#4 (G:0000:115D): 0 for n 0 or above N, a code of 80h or above or outside first..last; else
 * (fixed or widths[code - first]) + spacing as a byte, sign-extended (cbw, G:0000:11AA) */
int16_t pdos_fontset_advance(const PdosFontSet *s, int n, int code);
/* G#12 (G:0000:11AE): height + extra as a byte; 0 for an invalid n */
uint8_t pdos_fontset_line_height(const PdosFontSet *s, int n);

#endif /* PDOS_FONT_H */
