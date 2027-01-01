/*
 * pdos_ega.h - the EGA driver's colours (OPT-GFX-EGA-02; docs/dos-gfx-ega-record.md 2; docs/dos/EGA-DRIVER.md 2.4,
 * 2.5, 4.2): the E0 dither table that every picture load sets (E#28), the reductions of a 256-colour index to an EGA
 * colour (E#19 rows, sprites built from rows, E#39 fills, the other primitives), the 16 palette registers and the
 * overscan (E#27) with their colours, and the DOS EGA profile's admission of the DOS store.  Nothing here draws or
 * keeps a page: the EGA paths of the DOS machine (EGA-03..06) use it.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_EGA_H
#define PDOS_EGA_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"

#define PDOS_EGA_COLOURS 16       /* PDOS_EGA_REGS and PdosEgaTable are in pdos_mach.h, part of the machine */

/* the file's state: the flag clear, every pair 0 */
void pdos_ega_table_init(PdosEgaTable *t);
/* the root's picture reader (R:0000:1096, 112D): E#28 with a null pointer (flag clear), then with the picture's E0
 * chunk if it has one (E:0000:0500..0539: flag set, entries e0_first..e0_last replaced, the others kept).  A
 * picture with e0_bad changes nothing past the clear (pdos_ega_admit refuses such a store). */
void pdos_ega_table_load(PdosEgaTable *t, const PdosPic *p);

/* E#19 WriteRow (E:0000:0A23): index c written at screen (x, y) */
static inline uint8_t pdos_ega_row(const PdosEgaTable *t, uint8_t c, int32_t x, int32_t y)
{
    return t->on ? t->pair[c][((uint32_t)x + (uint32_t)y) & 1u] : (uint8_t)(c & 0x0Fu);
}
/* E#35/34/33, a sprite built from rows (E:0000:1A3C, 18BC): sprite pixel (i, r) takes the high nibble when i + r
 * is odd, the opposite phase to E#19's (EGA-DRIVER.md 2.5, open point 1) */
static inline uint8_t pdos_ega_sprite(const PdosEgaTable *t, uint8_t c, int32_t i, int32_t r)
{
    return t->on ? t->pair[c][(((uint32_t)i + (uint32_t)r) & 1u) ^ 1u] : (uint8_t)(c & 0x0Fu);
}
/* the pixel a picture's index c leaves at screen (x, y) when the root's reader writes it with E#19 on EGA: through
 * the picture's own E0 table, or the low nibble for a picture without one.  The table that E#19 uses is the
 * picture's alone because the release's E0 chunks all cover entries 0..255 (tests/dos-decoded.txt), so no earlier
 * load shows through (pdos_ega_table_load keeps the entries a chunk leaves out). */
static inline uint8_t pdos_ega_pic_px(const PdosPic *p, uint8_t c, int32_t x, int32_t y)
{
    if (p->has_e0 && !p->e0_bad && p->e0_n != 0u && c >= p->e0_first && c <= p->e0_last) {
        uint8_t e = p->e0[c - p->e0_first];
        return (((uint32_t)x + (uint32_t)y) & 1u) == 0u ? (uint8_t)(e >> 4) : (uint8_t)(e & 0x0Fu);
    }
    return (uint8_t)(c & 0x0Fu);
}
/* E#38 pixels, E#42 lines, text, E#5 clear, E#3 recolour: the low nibble (set/reset, colour compare and write
 * mode 2 use bits 0..3) */
static inline uint8_t pdos_ega_plain(uint8_t c)
{
    return (uint8_t)(c & 0x0Fu);
}
/* E#39 FillSpans' colour (the list at data:0482): 1 and the pair for a dithered colour (80h: 2 and 3; FFh: 0Fh and
 * 0Eh), else 0 and the solid colour in both (c itself up to 0Fh, else its low nibble).  A row of the fill draws
 * *hi at the pixels with x + phase even and *lo at the others, phase = (first row + the rows drawn before it) & 1:
 * a skipped row does not advance it (E:0000:0CA7..0D0D). */
int pdos_ega_fill(uint8_t c, uint8_t *hi, uint8_t *lo);
static inline uint8_t pdos_ega_dither(uint8_t hi, uint8_t lo, int32_t x, uint32_t phase)
{
    return (((uint32_t)x + phase) & 1u) != 0u ? lo : hi;
}

/* a 4-bit IRGB colour in the 200-line register format (E:0000:0493..0499, 04BA..04BE): ((v AND 0Fh) + 8) AND 17h,
 * 0..7 kept, 8..15 to 10h..17h */
static inline uint8_t pdos_ega_reg(uint8_t v)
{
    return (uint8_t)((((unsigned)v & 0x0Fu) + 8u) & 0x17u);
}
/* the BIOS's registers after mode 0Dh: 0..7, 10h..17h, the overscan 0 */
void pdos_ega_regs_bios(uint8_t reg[PDOS_EGA_REGS]);
/* E#27 (E:0000:04A3, 053F): registers 0..15 and the overscan from a 17-byte map, each byte converted */
void pdos_ega_regs_map(uint8_t reg[PDOS_EGA_REGS], const uint8_t map[PDOS_EGA_REGS]);
/* the BIOS's registers, then E#27 with the root's map DGROUP:19FE (O2:020E; PALETTE.md 2.1: the identity except
 * entry 5 = 0, the border 0) from the store's image: 0, or -1 (registers as the BIOS's) when the store does not
 * give the map */
int pdos_ega_regs_root(uint8_t reg[PDOS_EGA_REGS]);
/* a register's colour on a 200-line monitor as 6-bit RGB: bits 0, 1, 2 blue, green, red (2Ah), bit 4 the
 * intensity (+15h); red and green without blue or intensity is brown (green 15h).  PC fact. */
void pdos_ega_rgb6(uint8_t reg, uint8_t rgb6[3]);
/* the DAC an EGA page (EGA colours 0..15) is composed with: entries 0..15 the colours of registers 0..15, the
 * others black; bumps d->gen */
void pdos_ega_dac(PdosDac *d, const uint8_t reg[PDOS_EGA_REGS]);

/* ---- the machine on the EGA driver (OPT-GFX-EGA-03) ---- */
/* The machine on the EGA driver (on 1: vga := 0) or the VGA driver (on 0: vga := 1).  On EGA the DAC the composer
 * reads holds the palette registers' colours (pdos_ega_dac); on VGA page 0 is shown again (PdosMach.shown 0).  The
 * pages keep what they hold. */
void pdos_ega_mode(PdosMach *m, int on);
/* E#27 MapLow16Colours on machine m with a 17-byte map: the registers and, on EGA, the DAC */
void pdos_ega_set_map(PdosMach *m, const uint8_t map[PDOS_EGA_REGS]);
/* O2:020E, G#27 with the root's map DGROUP:19FE on an EGA machine (pdos_ega_regs_root; the BIOS's registers and
 * PDOS_DIAG_TABLE when the store does not give the map) and its DAC; nothing on VGA, where LOGO.PIC's M0 replaces
 * entries 0..15 at O2:02BE (pdos_intro.c) */
void pdos_ega_root_map(PdosMach *m);
/* the root's picture reader's chunk walk on machine m (R:0000:1096..112D) for every load, picture-only and
 * palette-only included: on EGA the picture's E0 table (pdos_ega_table_load); nothing on VGA (MGRAPHIC takes
 * only M0, which is the caller's palette load) */
void pdos_ega_chunks(PdosMach *m, const PdosPic *pic);

/* ---- the program's driver (OPT-GFX-EGA-04) ---- */
/* DGROUP:D762 == 0 for the code that has no machine of its own (the shape set, the map's squares, the play palette):
 * the A machine, whose DAC is the play palette, runs the EGA driver.  The profile keeps both machines on one driver
 * (pdos_ega_select). */
int pdos_ega_active(void);
/* both machines (pdos_mn, pdos_ma) on the EGA driver (on 1) or the VGA driver (on 0), pdos_ega_mode each */
void pdos_ega_select(int on);
/* OPT-GFX-PC98-04: the PC-98 map sprites' palette (BASE.PIC's, 16 x red, green, blue, 4-bit) in the entries
 * PDOS_P98_MAP_DAC.. (16..31) of every DAC pdos_ega_dac writes, each v as (63 v + 7) / 15 (pdos_shapes98.h); NULL: none,
 * those entries black.  The A machine's DAC takes it at once (when on the EGA driver). */
void pdos_ega_set_p98(const uint8_t rgb4[16][3]);
int pdos_ega_p98_on(void);                    /* 1 while a palette is set */

/* The DOS EGA profile's admission of the opened DOS store (docs/dos-gfx-ega-record.md 1): the same pinned files
 * as the VGA profile, no picture with a malformed E0 chunk (PdosPic.e0_bad), the root's palette map.  0, or -1
 * with one sentence in err ("" when OK). */
int pdos_ega_admit(char *err, size_t n);

#endif /* PDOS_EGA_H */
