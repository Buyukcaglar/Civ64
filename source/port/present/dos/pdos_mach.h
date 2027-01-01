/*
 * pdos_mach.h - the DOS machine model (extension D4a; design docs/verify/ext-d1-draft-B.md 3; DRIVER
 * 3.1, 3.2, 3.5).  Indexed surfaces, the DOS view port, the DAC and the machine of four 320 x 200
 * pages; nothing here knows an emulation.  Area C's timelines and area B's renderers draw on a
 * machine through pdos_draw / pdos_glyph; pdos_compose converts a page 0 or a shadow to a frame.
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_MACH_H
#define PDOS_MACH_H

#include <stdint.h>

#include "frame.h"

#define PDOS_SCR_W 320                /* mode 13h (G#37, G:0000:04E8): 320 x 200, one byte a pixel */
#define PDOS_SCR_H 200
#define PDOS_PAGE_BYTES 64000u    /* G#0 allocates 0FA0h paragraphs (G:0000:04AE) */
#define PDOS_PAGES 4              /* pages 0..3: page 0 is the screen (DRIVER 3.1) */

struct PdosMach;

/* An indexed surface: a page, a shadow, an element.  `page` marks a DOS page: 320 x 200, stride
 * 320, whose pixel offset is the 16-bit sum rowtab[y] + x of the driver (rowtab[y] = 320 y, G:0000:
 * 17D6), so a coordinate past a row wraps into the next one and an offset of 64000 or more (the
 * other bytes of the 64 KB segment) is dropped (4.1).  Other surfaces clip by coordinates. */
typedef struct PdosSurf {
    uint8_t *px;                  /* stride * h bytes, DOS palette indices */
    int32_t w, h, stride;
    PresentRect damage;           /* changed since pdos_surf_take_damage */
    uint32_t gen;                 /* bumped on every change */
    uint8_t page;                 /* 1: a DOS page */
    /* The span skip column G:0000:1986 (4.2, G#39) that G#49 writes and G#39 reads: one driver
     * variable in DOS, so a page of a machine uses its machine's (`span` = &PdosMach.span_x, set by
     * pdos_mach_init/reset); a surface outside a machine (NULL) keeps its own `span_x`, 0FFFFh at
     * init (no DOS counterpart; review F3). */
    uint16_t *span;
    uint16_t span_x;
    struct PdosMach *mach;        /* the machine of a page (pdos_mach_init); NULL for other surfaces (OPT-GFX-EGA-03:
                                   * a page of an EGA machine draws by the EGA driver's rules, pdos_surf_ega) */
    uint8_t drv;                  /* 1: a surface outside a machine that DOS's code draws on, a DOS shadow: it draws
                                   * by the program's driver, pdos_mach_set_driver's machine (OPT-GFX-EGA-05) */
    uint8_t k;                    /* OPT-GFX-PC98-03: surface pixels per DOS pixel, 2 on the pages of the PC-98
                                   * driver's machine (pdos_mach_set_p98: 640 x 400, NGRAPHIC's resolution), else 1;
                                   * every port on it has k = 2 and every grab from it keeps its full resolution */
} PdosSurf;

/* A black surface of w x h pixels, wholly damaged (host_alloc: zero-filled, never fails). */
void pdos_surf_init(PdosSurf *s, int32_t w, int32_t h, int page);
void pdos_surf_free(PdosSurf *s);
/* black, the surface's own span column as at init (a machine's is reset by pdos_mach_reset);
 * damaged whole */
void pdos_surf_clear(PdosSurf *s);
/* a surface of a new size, black, the old pixels dropped (a window resize; the engine's on_resize);
 * `page` and `span` are kept */
void pdos_surf_resize(PdosSurf *s, int32_t w, int32_t h);
/* adds [l, r) x [t, b) (clipped) to the damage and bumps gen; an empty rectangle only bumps gen */
void pdos_surf_dirty(PdosSurf *s, int32_t l, int32_t t, int32_t r, int32_t b);
/* returns the damage and empties it */
PresentRect pdos_surf_take_damage(PdosSurf *s);
/* OPT-GFX-PC98-05: a surface addressed by DOS pixels whatever its k (a DOS-resolution shadow and the PC-98 driver's
 * page of k 2 alike):
 *   - pdos_surf_unit: its pixels a DOS pixel, 2 when s->k is 2, else 1;
 *   - pdos_surf_unit_get: DOS pixel (x, y), its block's top-left pixel (no clip);
 *   - pdos_surf_unit_put: DOS pixel (x, y) set to v, its k x k block (no clip, no damage);
 *   - pdos_surf_copy_units: [l, r) x [t, b) of src to dst at (dx, dy), clipped to both (a clipped source edge moves
 *     the destination with it), damage noted; 1 when the destination clipped it.  Equal k copies the rows; a k 1
 *     source onto k 2 doubles each pixel, a k 2 source onto k 1 takes each block's top-left pixel. */
int32_t pdos_surf_unit(const PdosSurf *s);
uint8_t pdos_surf_unit_get(const PdosSurf *s, int32_t x, int32_t y);
void pdos_surf_unit_put(PdosSurf *s, int32_t x, int32_t y, uint8_t v);
int pdos_surf_copy_units(PdosSurf *dst, int32_t dx, int32_t dy, const PdosSurf *src, int32_t l, int32_t t, int32_t r,
                         int32_t b);

/* The DOS view port, DRIVER 3.2: a DGROUP structure of words.  `k` is the port's own: surface
 * pixels per DOS pixel (1 on DOS pages and DOS-resolution elements, 2 on area D's map shadows,
 * Choice B23); with k = 2 a DOS coordinate (x, y) is the 2 x 2 block at (ox + 2x, oy + 2y) of the
 * surface, the origin is in surface pixels and every size and clip limit stays in DOS pixels. */
typedef struct PdosPort {
    PdosSurf *s;                  /* 00h: the page (or a shadow) */
    int16_t ox, oy;               /* 02h, 04h: origin */
    int16_t maxx, maxy;           /* 06h, 08h: largest x, y relative to the origin */
    uint16_t style;               /* 0Ah: low byte 1 = opaque text; bit 0 adds the line spacing */
    uint16_t colour;              /* 0Ch: low byte text colour; high byte bits 0..1 raster op */
    uint16_t bg;                  /* 0Eh: text background (low byte) */
    uint16_t font;                /* 10h: 1-based */
    uint8_t k;                    /* 1 or 2 */
} PdosPort;

/* A port on any surface: origin 0, largest x, y = the surface's size in DOS pixels less 1, opaque
 * text style, colour 15, background 0, font 1.  k is 2 on a surface of k 2 whatever is asked (OPT-GFX-PC98-03). */
void pdos_port_init(PdosPort *p, PdosSurf *s, int k);

typedef struct PdosDac {          /* the 256 DAC registers, 6-bit values (PALETTE 1) */
    uint8_t v[256][3];
    uint32_t gen;                 /* bumped by every writer in pdos_pal.c */
} PdosDac;

/* The EGA driver's dither table (OPT-GFX-EGA-02; pdos_ega.h): E:0000:0189 (the flag) and E:0000:018A..0389 (256
 * pairs), both 0 in the file */
#define PDOS_EGA_REGS 17          /* attribute registers 0..15, then 11h (the overscan), as E#27 writes them */
typedef struct PdosEgaTable {
    uint8_t on;                   /* FFh in DOS */
    uint8_t pair[256][2];         /* [c][0] the high nibble, for even x + y; [c][1] the low nibble, for odd */
} PdosEgaTable;

typedef struct PdosMach {
    PdosSurf page[PDOS_PAGES];    /* 320 x 200, stride 320; page 0 is the screen */
    PdosPort port[PDOS_PAGES];    /* [0] DGROUP:0098 (the screen), [1..3] DGROUP:19C2/19D6/19EA */
    PdosPort *cur;                /* DGROUP:00AA, the current port: the screen at start-up */
    PdosDac dac;
    uint8_t vga;                  /* DGROUP:D762: 1 on VGA (the texture tiles; R:1DC4:03DA) */
    uint8_t box_texture;          /* DGROUP:2F98: 0 at start-up (R:1D05:0975) */
    uint16_t span_x;              /* G:0000:1986, one per machine (013Fh in the file): G#49 SetPortReg
                                   * (G:0000:047E) writes it from any line or pixel call, G#39 reads it
                                   * (G:0000:0436) for a fill on any page (review F3) */
    /* ---- the EGA driver's state (OPT-GFX-EGA-02, docs/dos-gfx-ega-record.md 2), used when vga is 0: the pages
     * then hold EGA colours 0..15 ---- */
    PdosEgaTable ega_table;       /* set by every picture load (pdos_ega_table_load) */
    uint8_t ega_reg[PDOS_EGA_REGS];   /* the palette registers and the overscan: the BIOS's at start-up */
    uint8_t shown;                /* the page the CRT controller shows (E#31 ShowPage, CRTC 0Ch := 20h * page);
                                   * 0 on VGA, where ShowPage copies a page into page 0 */
    /* ---- OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 7): the PC-98 driver NGRAPHIC, vga 0 (the program's 16-colour
     * branches, as on EGA) with 640 x 400 pages of k 2, colours 0..15 and the DAC's entries 0..15 from the PC-98's
     * palettes; none of EGRAPHIC's rules (pdos_surf_ega gives NULL) ---- */
    uint8_t p98;
} PdosMach;

/* Black pages, the ports as the DGROUP file holds them (page, origin 0 0, largest 319 199; the
 * screen opaque, colour 15, background 4, font 1 from O2:015E; the others style 0 and font 0),
 * black DAC, vga 1, box_texture 0; the EGA state as the driver file and the BIOS leave it (the table's flag
 * clear and its pairs 0, the BIOS's registers, page 0 shown).  Allocates the pages. */
void pdos_mach_init(PdosMach *m);
void pdos_mach_free(PdosMach *m);
/* a new run: the same state as pdos_mach_init without freeing the pages */
void pdos_mach_reset(PdosMach *m);
PdosPort *pdos_mach_port(PdosMach *m, int page);   /* the page's port; NULL for a bad page */
/* the span skip column G:0000:1986 that a draw on s uses: its machine's, else its own */
uint16_t *pdos_surf_span(PdosSurf *s);
/* the machine of s when s is a page of a machine on the EGA driver (vga 0; OPT-GFX-EGA-03), or a drv surface while
 * the driver's machine is on it (OPT-GFX-EGA-05), else NULL: its pixels are EGA colours 0..15 and pdos_draw /
 * pdos_glyph draw on it by EGRAPHIC's rules (pdos_ega.h) */
PdosMach *pdos_surf_ega(const PdosSurf *s);
/* the machine whose driver (vga, DGROUP:D762) the drv surfaces follow; NULL: none (they draw by MGRAPHIC's rules).
 * The composer names its A machine, whose flag pdos_ega_active reads. */
void pdos_mach_set_driver(PdosMach *m);
/* OPT-GFX-PC98-03: the PC-98 driver on (its pages 640 x 400 of k 2, black; p98 1) or off (320 x 200 of k 1); every
 * port's surface and k follow, its other fields stay.  Nothing when the pages already have the size. */
void pdos_mach_set_p98(PdosMach *m, int on);

#endif /* PDOS_MACH_H */
