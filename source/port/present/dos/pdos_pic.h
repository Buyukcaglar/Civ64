/*
 * pdos_pic.h - DOS pictures (*.PIC) and palettes (*.PAL) (extension D2; design
 * docs/verify/ext-d1-draft-E.md E.6; docs/dos/FORMATS.md 1; DOS listing R:0000:108E..13C5,
 * R:1FA1:05E0/0644).  Mirrors gen/dos/pic.py; refuses where the DOS result would depend on stale
 * memory.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_PIC_H
#define PDOS_PIC_H

#include <stdint.h>

#include "pdos_common.h"

#define PDOS_PIC_MAX_W 320u
#define PDOS_PIC_MAX_H 200u
#define PDOS_PIC_MAX_PX (PDOS_PIC_MAX_W * PDOS_PIC_MAX_H)
#define PDOS_PIC_MAX_CHUNK 6144u   /* DOS copies a chunk over the dictionary DGROUP:BA06..D205 */
#define PDOS_PIC_MAX_M0 770u       /* the m0 array plus first and last */

typedef struct PdosPic {
    uint16_t w, h;            /* 0 x 0: a palette file (the X chunk's width and height are 0) */
    uint8_t x1;               /* 1: 4-bit pixels, values 0..15, low nibble left (R:0000:12F2) */
    uint8_t has_m0, has_e0;   /* an M0 chunk was read; an E0 chunk was read (EGA's dither table, 1.5) */
    uint8_t m0_first, m0_last;
    uint8_t m0[768];          /* the M0 data after first/last, as stored; zero beyond the chunk */
    /* The E0 chunk as EGRAPHIC's slot 28 reads it (E:0000:0500..0539; docs/dos/EGA-DRIVER.md 2.5, 4.2):
     * entries e0_first..e0_last, one byte each, high nibble for even x + y; e0_n = 0 when the length word is
     * 0 (the flag alone).  The VGA driver ignores the chunk, so a chunk DOS would read past its end (stale
     * DGROUP:BA06 bytes), last < first or a second E0 sets e0_bad instead of refusing the picture: only the
     * EGA profile refuses it (pdos_ega_admit). */
    uint8_t e0_bad;
    uint8_t e0_first, e0_last;
    uint16_t e0_n;
    uint8_t e0[256];
    const uint8_t *px;        /* w * h indices, row-major, top-down; NULL for 0 x 0 */
} PdosPic;

/* Decodes p[0..n) into out; the pixels go to px_buf, which holds PDOS_PIC_MAX_PX bytes, and
 * out->px points there.  PDOS_D_OK, or PDOS_D_TRUNC, _CHUNK, _SIZE, _LZW (out undefined). */
int pdos_pic_decode(const uint8_t *p, uint32_t n, PdosPic *out, uint8_t *px_buf);

/* G#28's placement (G:0000:0162/01A1): the m0 triplets go to rgb6[3 * first ..], entries
 * first..last; the other entries are left as they are.  6-bit values as stored. */
void pdos_pal_dac(const PdosPic *p, uint8_t rgb6[768]);

#endif /* PDOS_PIC_H */
