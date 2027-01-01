/*
 * psnes_ppu.h - the SNES picture unit (the two PPU chips) as the SNES graphics profile draws with it
 * (OPT-GFX-SNES-01/02, docs/snes-graphics-record.md 3).
 *
 * The unit holds the video RAM (32 K words), the colour RAM (256 BGR555 colours), the object attribute memory (128
 * objects, 544 bytes) and the registers 2100h..2133h, and draws one scan line at a time from them: the background
 * modes 0..4 and 7 (2, 4 and 8 bits a pixel, 8 x 8 and 16 x 16 cells, the four screen sizes, flips, mosaic, mode 7's
 * matrix with its screen-over options and EXTBG), the objects (the eight size pairs, two name tables, priority by
 * index, 32 objects and 34 slivers a line), the two windows with their logic, main and sub screens, colour math
 * (add or subtract, half, the fixed colour, the clip and prevent regions) and the brightness. The behaviour is the
 * hardware's as the public SNES documentation describes it (hardware fact). Not modelled: the hi-res modes 5 and 6
 * and interlace (drawn at 256 pixels from every second column), offset-per-tile (modes 2, 4 and 6) and the
 * read-back timing of the latches. Portable C, integer only.
 *
 * Lines: a frame shows the hardware's lines 1..224 (1..239 with overscan); psnes_ppu_line(p, n, out) draws line n.
 * Registers are written as the main CPU writes them, through psnes_ppu_write (the latches and the address
 * increments included), or set directly in the struct by a caller that composes a screen itself.
 */
#ifndef CIV_PSNES_PPU_H
#define CIV_PSNES_PPU_H
#include <stdint.h>

#define PSNES_PPU_W 256                 /* pixels a line */
#define PSNES_PPU_LINES 224             /* the lines of a frame without overscan */

typedef struct PsnesPpu {
    uint16_t vram[0x8000];              /* the video RAM, words */
    uint16_t cgram[256];                /* the colours, BGR555 */
    uint8_t oam[544];                   /* 128 x 4 bytes, then 32 bytes of size and X bit 8 */
    /* the registers, as written */
    uint8_t inidisp;                    /* 2100h: bit 7 forced blank, 0..3 brightness */
    uint8_t obsel;                      /* 2101h */
    uint8_t bgmode;                     /* 2105h */
    uint8_t mosaic;                     /* 2106h */
    uint8_t bgsc[4];                    /* 2107h..210Ah */
    uint8_t bgnba[2];                   /* 210Bh, 210Ch */
    uint16_t hofs[4], vofs[4];          /* 210Dh..2114h, 10 bits */
    uint8_t vmain;                      /* 2115h */
    uint16_t vmadd;                     /* 2116h/2117h */
    uint8_t m7sel;                      /* 211Ah */
    int16_t m7a, m7b, m7c, m7d;         /* 211Bh..211Eh */
    int16_t m7x, m7y, m7h, m7v;         /* 211Fh, 2120h, and 210Dh/210Eh as mode 7 takes them (13 bits signed) */
    uint8_t w12sel, w34sel, wobjsel;    /* 2123h..2125h */
    uint8_t wh[4];                      /* 2126h..2129h: window 1 left, right, window 2 left, right */
    uint8_t wbglog, wobjlog;            /* 212Ah, 212Bh */
    uint8_t tm, ts, tmw, tsw;           /* 212Ch..212Fh */
    uint8_t cgwsel, cgadsub;            /* 2130h, 2131h */
    uint16_t coldata;                   /* 2132h's fixed colour, BGR555 */
    uint8_t setini;                     /* 2133h */
    /* the latches of the write and read ports */
    uint16_t oamadd, oamaddr;           /* 2102h/2103h as written (bit 15 priority rotation), the current byte */
    uint8_t oam_latch;
    uint8_t cgadd, cg_latch, cg_high;   /* the colour index, the low byte waiting, which byte comes next */
    uint8_t bgofs_latch, m7_latch;
    uint8_t m7b_last;                   /* the last byte written to 211Ch (the multiplication) */
    uint16_t vram_read;                 /* the prefetch of 2139h/213Ah */
    uint8_t mosaic_start;               /* the line where the vertical mosaic counts from (set by the caller) */
} PsnesPpu;

/* the power-on state: memories zero, forced blank, every register zero */
void psnes_ppu_reset(PsnesPpu *p);
/* a main-CPU write of v to 21xxh (addr 2100h..2133h; the others are ignored) */
void psnes_ppu_write(PsnesPpu *p, uint16_t addr, uint8_t v);
/* a main-CPU read of 2134h..213Fh except the counters (2137h, 213Ch..213Fh: the caller's); *ok 0 for the others */
uint8_t psnes_ppu_read(PsnesPpu *p, uint16_t addr, int *ok);
/* at the start of the vertical blank: the OAM address reloaded (when the display is on) */
void psnes_ppu_vblank(PsnesPpu *p);
/* draws line n (1..239) into out[256] as 0x00RRGGBB */
void psnes_ppu_line(const PsnesPpu *p, int n, uint32_t *out);
/* BGR555 to 0x00RRGGBB (each 5-bit component c as c * 8 + c / 4) */
uint32_t psnes_ppu_xrgb(uint16_t bgr);
#endif
