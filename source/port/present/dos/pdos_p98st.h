/*
 * pdos_p98st.h - the PC-98 edition's files for the DOS profile's PC-98 driver (OPT-GFX-PC98-03;
 * docs/pc98-graphics-record.md 5, 7 item 3).  Opened once per process, before the emulation starts, from the files
 * tests/pc98-files.txt pins (gen/dos/p98pins.py: pdos_p98_pins), each checked by its size and SHA-256 and read
 * through the host's reader (civ64: Civ-PC98.zip in GameData, or the pc98_data source).  Every picture is decoded at
 * 640 x 400 at the open; the sprite files and the text are kept as read.  All or nothing: a file missing, of another
 * size or hash, or a picture that does not decode leaves the store closed.  After the open every accessor is a pure
 * read.
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_P98ST_H
#define PDOS_P98ST_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_p98.h"
#include "pdos_pic.h"

typedef struct PdosP98Pin {
    const char *name;         /* the 8.3 name, upper case */
    uint32_t size;
    uint8_t pic;              /* 1: a picture (*.PIC), 0: a sprite file (*.SPC), a text (CREDITS.TXT) or data (SPDATA.DAT) */
    const char *sha256;       /* 64 lower-case hex digits */
} PdosP98Pin;
#define PDOS_P98_PINS 133u
extern const PdosP98Pin pdos_p98_pins[PDOS_P98_PINS];   /* pdos_p98pins.c, in name order */

/* The host's reader: name read whole into buf (capacity bytes), returning its size, or -1; buf NULL asks for the
 * size (civ64_main.c's amiga_read). */
typedef int (*PdosP98Read)(void *ctx, const char *name, uint8_t *buf, uint32_t capacity);

/* 1 when every pinned file was read, matched its pin and (a picture) decoded; else 0, the store closed and *bad (may
 * be NULL) the first failing file's name. */
int pdos_p98_store_open(PdosP98Read read, void *ctx, const char **bad);
void pdos_p98_store_close(void);
int pdos_p98_store_ready(void);

/* "LOGO.PIC" (ASCII case ignored): the decoded picture; NULL (and a diagnostic) when closed or not pinned */
const PdosP98Pic *pdos_p98_pic(const char *name);
/* "BASE1.SPC", "CREDITS.TXT": the file's bytes as read, *len its size; NULL (and a diagnostic) when closed or not
 * pinned */
const uint8_t *pdos_p98_file(const char *name, uint32_t *len);
/* the PC-98 picture of the DOS picture's name (a picture pdos_pic returned: pdos_pic_file_id), or of the name the
 * PC-98 program loads in that scene instead (CUSTOM.PIC: CHANGE.PIC; docs/pc98-graphics-record.md 4.3); NULL (and a
 * diagnostic) when the PC-98 edition has none (the record's 5) */
const PdosP98Pic *pdos_p98_pic_for(const PdosPic *dos);
/* The picture's palette into the DAC's entries 0..15: each 4-bit value v as the 6-bit (63 v + 7) / 15; the other
 * entries stay; bumps gen. */
void pdos_p98_dac(PdosDac *dac, const PdosP98Pic *q);
/* the same from a palette of 16 x red, green, blue, 4-bit (the PC-98 program's palette buffers, NGRAPHIC slot 27) */
void pdos_p98_dac_rgb4(PdosDac *dac, const uint8_t rgb4[16][3]);
/* the inverse: the DAC's entries 0..15 as 4-bit values, the v whose (63 v + 7) / 15 is nearest (port choice; exact for
 * the DAC values pdos_p98_dac_rgb4 writes) */
void pdos_p98_rgb4_of_dac(const PdosDac *dac, uint8_t rgb4[16][3]);

/* The PC-98 program's fade, root 1000:06A6(mode, palette) (docs/pc98-graphics-record.md 4.2): PDOS_P98_FADE_PASSES
 * passes, `out` 1 (mode 1) from pal to black, 0 (mode 0) from black to pal.  begin: the colours (pal, or black) and the
 * error terms (0Fh, 0706..0712); pass: each component's term less its value in pal, below 0 15 more and the colour
 * one step on (down when out), so a component v moves v steps in all.  The caller writes cur into the DAC. */
#define PDOS_P98_FADE_PASSES 16
void pdos_p98_fade_begin(uint8_t cur[16][3], uint8_t err[16][3], const uint8_t pal[16][3], int out);
void pdos_p98_fade_pass(uint8_t cur[16][3], uint8_t err[16][3], const uint8_t pal[16][3], int out);

#endif /* PDOS_P98ST_H */
