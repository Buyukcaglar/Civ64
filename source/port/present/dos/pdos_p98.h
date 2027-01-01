/*
 * pdos_p98.h - the PC-98 edition's pictures (*.PIC) and sprite files (*.SPC) (OPT-GFX-PC98-02;
 * docs/pc98-graphics-record.md 2).  The PC-98 CIV.EXE (475.02) reads a picture's header at 10dc:2161
 * and its four planes at 2a1b:019a, each through the plane decoder 2ab6:000e; its graphics driver
 * NGRAPHIC.EXE draws a sprite of a *.SPC file at 1000:1982.  Refuses where the PC-98 result would
 * depend on stale memory.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_P98_GUARD
#define PDOS_P98_GUARD

#include <stdint.h>

#include "pdos_common.h"

#define PDOS_P98_WIDTH 640u       /* the picture header's width and height (10dc:2161) */
#define PDOS_P98_HEIGHT 400u
#define PDOS_P98_PX (PDOS_P98_WIDTH * PDOS_P98_HEIGHT)
#define PDOS_P98_PLANE 32000u     /* 80 bytes x 400 rows of a plane, most significant bit leftmost */
/* pdos_p98_pic_decode's buffer: the pixels, then the four planes it decodes them from */
#define PDOS_P98_BUF (PDOS_P98_PX + 4u * PDOS_P98_PLANE)

typedef struct PdosP98Pic {
    uint8_t rgb4[16][3];      /* the header's palette: 16 x red, green, blue, 4-bit (0..15) */
    uint8_t overrun;          /* 1: the last plane's code ran past its length word to the file's end
                               * (ARCH.PIC; the record's 2.2) */
    const uint8_t *px;        /* 640 x 400 colour numbers 0..15 (bit k from plane k: blue, red, green,
                               * intensity), row-major, top-down */
} PdosP98Pic;

/* Decodes the picture p[0..n) into out; buf holds PDOS_P98_BUF bytes and out->px points to its start.
 * PDOS_D_OK, or PDOS_D_TRUNC (the header or a chunk past the file), _SIZE (not 640 x 400, or a plane
 * shorter than 32000 bytes), _CHUNK (the signature or header size, a plane's code past its length
 * word but the last's), _LZW (a copy from before the plane's start, which reads stale memory). */
int pdos_p98_pic_decode(const uint8_t *p, uint32_t n, PdosP98Pic *out, uint8_t *buf);

/* A sprite file: u16 count, count u16 paragraph offsets; sprite i at 16 x offset: u16 width (pixels),
 * u16 height, then per row u16 bytes n, u16 first byte column, n x 4 bytes (one byte of each plane,
 * in the order red, blue, intensity, green: NGRAPHIC 1000:1e50). */
typedef struct PdosP98Spc {
    const uint8_t *p;
    uint32_t n;
    uint16_t count;
} PdosP98Spc;

/* Checks the table and every sprite's rows inside p[0..n) (the bytes stay the caller's).  PDOS_D_OK, or
 * PDOS_D_TRUNC (a table entry, header or row past the file), _SIZE (no sprite, or one of 0 width or
 * height). */
int pdos_p98_spc_open(const uint8_t *p, uint32_t n, PdosP98Spc *out);

/* Sprite i's width and height; 0 and 0 for an index out of range. */
void pdos_p98_spc_size(const PdosP98Spc *s, uint32_t i, uint16_t *w, uint16_t *h);

/* Draws sprite i with its top-left corner at (x, y) of an indexed surface of dw x dh pixels (stride
 * bytes a row): its pixels of colour 1..15 inside its width, clipped to the surface; colour 0 is
 * transparent (1000:1ba4: the mask is the four planes' OR).  An index out of range draws nothing. */
void pdos_p98_spc_draw(const PdosP98Spc *s, uint32_t i, uint8_t *dst, int32_t stride, int32_t dw, int32_t dh,
                       int32_t x, int32_t y);

#endif /* PDOS_P98_GUARD */
