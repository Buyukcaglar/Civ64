/*
 * pdos_assets.h - the DOS asset store (extension D2; design docs/verify/ext-d1-draft-E.md E.1..E.4,
 * E.10; extension prompt 5.9): activation, status and message, file ids, and the accessors renderers
 * use for pictures, palettes, fonts, texts, tables and shapes.  The only E header renderers include.
 *
 * The store is built once per process before the emulation starts (civ64: civ64_main.c; harness:
 * hh_run before vm_init), all or nothing, from the files of the DOS source that host_dos_read reads
 * and that tests/dos-files.txt pins.  After a successful activation nothing in the store allocates,
 * frees, reads a file or a clock; every accessor is a pure read that never faults (an invalid
 * request returns 0, NULL or -1 and counts a diagnostic, pdos_common.h).  No emulation state is
 * touched (E.14).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_ASSETS_H
#define PDOS_ASSETS_H

#include <stdint.h>

#include "pdos_common.h"
#include "pdos_exe.h"
#include "pdos_font.h"
#include "pdos_pic.h"
#include "pdos_registry.h"
#include "pdos_shapes.h"
#include "pdos_text.h"

enum PdosStatus { PDOS_OK = 0, PDOS_E_NONE, PDOS_E_MISSING, PDOS_E_SIZE, PDOS_E_HASH, PDOS_E_READ,
                  PDOS_E_FORMAT, PDOS_E_REGISTRY, PDOS_E_BUILD };
int pdos_assets_open(void);            /* once per process before the emulation (civ64); tests and
                                          the harness may close and reopen between runs; returns a
                                          PdosStatus */
int pdos_assets_status(void);          /* the last result; PDOS_E_NONE before any open */
const char *pdos_assets_message(void); /* one sentence naming the file and the source; "" when OK */
void pdos_assets_close(void);          /* frees everything (tests, the harness; never during a run) */
/* the pinned file the last failure names (a PdosFileId; -1 for PDOS_OK and PDOS_E_NONE) */
int pdos_assets_failed_file(void);

/* files */
int pdos_file_id(const char *name);    /* ASCII case ignored; -1 and a diagnostic when unknown */
/* the raw bytes the store keeps (CIV.EXE or CIV_UNP.EXE, MGRAPHIC.EXE, FONTS.CV, the texts); NULL
 * for pictures and palettes, whose raw bytes are freed after decoding (E.4.2 step 6) */
const uint8_t *pdos_file(int file_id, uint32_t *len);

/* pictures and palettes (E.6) */
const PdosPic *pdos_pic(int file_id);  /* NULL (and a diagnostic) for a non-picture id */
int pdos_pic_file_id(const PdosPic *pic);   /* OPT-GFX-PC98-03: the id of a picture pdos_pic returned, else -1 */
/* MODERN-52: the shape sets' sources (pdos_shapes_open's arguments) from the open store, for the DOS profile's EGA and
 * PC-98 instances, which cut their own sets (pdos_profile.c): 0, or -1 while the store is not open */
int pdos_assets_shape_args(const PdosPic *src[PDOS_SRC_COUNT], uint16_t main_colour[8], uint16_t second_colour[8]);

/* fonts (E.7) */
int pdos_font_count(void);                                /* N (9) */
const PdosFont *pdos_font(int n);                         /* 1..N; NULL otherwise */
uint16_t pdos_font_row(int n, int code, int row);         /* the word G:0000:0FAC reads */
int16_t pdos_font_advance(int n, int code);               /* G#4, G:0000:115D */
uint8_t pdos_font_line_height(int n);                     /* G#12, G:0000:11AE */

/* texts (E.8) */
uint32_t pdos_text_count(int file_id);                                  /* records */
const uint8_t *pdos_text_line(int file_id, uint32_t i, uint32_t *len);  /* NULL past the end */
/* name as the DOS callers pass it, '*' included (for example "*ARCH"); returns the number of text
 * records and the joined text (each record followed by one space), or -1 when not found */
int pdos_text_section(int file_id, const char *name, const uint8_t **text, uint32_t *len);
const PdosSections *pdos_text_sections(int file_id);    /* the kept lookups (tests); NULL if none */

/* data tables (E.10.2): pointers into the immutable image, never copies */
const uint8_t *pdos_table(int table_id, uint32_t *len);      /* NULL + diagnostic when invalid */
uint8_t pdos_table_u8(int table_id, uint32_t i);             /* 0 + diagnostic out of range */
uint16_t pdos_table_u16(int table_id, uint32_t i);
const uint8_t *pdos_table_str(int table_id, uint32_t i, uint32_t *len);

/* the program image (tests, the registry negatives of E.13.1 item 8) */
const PdosImage *pdos_assets_image(void);                    /* NULL when not open */
int pdos_image_is_reloc(uint32_t linear);

/* shapes: pdos_shape_count, pdos_shape (pdos_shapes.h) */

#endif /* PDOS_ASSETS_H */
