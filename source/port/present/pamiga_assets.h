/* The Amiga asset store. Independent of the DOS store, game memory and host UI.
 * Open before observer registration; all subsequent access is immutable.
 * File callbacks are read-only, scoped by the host to the chosen Amiga directory
 * or archive. No directory is changed and no original file is written. */
#ifndef CIV_PAMIGA_ASSETS_H
#define CIV_PAMIGA_ASSETS_H
#include <stdint.h>
#include "amiga_resource.h"

/* the Atari namespace (patari_namespace.h) maps these names onto patari.h's typedefs, already declared: a C99
 * parse refuses a typedef repeated */
#ifndef CIV_ATARI_ST
typedef struct PamigaAssets PamigaAssets;
#endif
#ifdef CIV_ATARI_ST
const uint8_t *patari_fixed_palette(void);
void patari_assets_activate(const PamigaAssets *assets);
const char *patari_assets_warning(const PamigaAssets *assets);
const uint8_t *patari_assets_pointer(const PamigaAssets *assets);
#endif
/* buf == NULL queries size. Otherwise read the whole file, returning its size.
 * Negative: missing/read failure. The callback must never write past capacity.
 * Names are registry-owned relative paths; fonts use fonts/civ/1 .. 9. */
#ifndef CIV_ATARI_ST
typedef int (*PamigaRead)(void *ctx, const char *name, uint8_t *buf, uint32_t capacity);
#endif
/* All-or-nothing. error receives a bounded, terminated sentence when size > 0.
 * Accepts either original RNC1 files or their uncompressed contents. The caller
 * owns the returned store; close only when no renderer holds borrowed pointers. */
PamigaAssets *pamiga_assets_open(PamigaRead read, void *ctx, char *error, uint32_t error_size);
void pamiga_assets_close(PamigaAssets *assets);
/* Exact case-insensitive asset name. A game's .pic request resolves to the
 * edition's .pix or .bbm equivalent; .pal always refers to the explicit palette
 * resource, never to an arbitrary picture with a similar name. */
const AmigaImage *pamiga_assets_image(const PamigaAssets *assets, const char *name);
const AmigaFont *pamiga_assets_font(const PamigaAssets *assets, unsigned number);
const uint8_t *pamiga_assets_text(const PamigaAssets *assets, const char *name, uint32_t *length);
/* Newline-separated record; CR before LF excluded. Empty lines retained.
 * A borrowed span, not necessarily NUL terminated. 0 means past the last line. */
int pamiga_assets_line(const PamigaAssets *assets, const char *name, unsigned line,
                      const uint8_t **text, uint32_t *length);
/* Unrelocated, immutable CODE/DATA span. For independently source-located
 * graphics tables and strings only; never execute or mutate it. */
const uint8_t *pamiga_assets_hunk(const PamigaAssets *assets, unsigned index, uint32_t *length);
const uint8_t *pamiga_assets_string(const PamigaAssets *assets, unsigned hunk,
                                   uint32_t offset, uint32_t *length);
#endif
