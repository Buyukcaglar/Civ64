#ifndef CIV_ATARI_RESOURCE_H
#define CIV_ATARI_RESOURCE_H
#include "amiga_resource.h" /* shared owned indexed-image/font representations */
/* Atari iff_decomp + ConvertPic: visible prefix only; no executable code runs. */
int atari_image_decode(const uint8_t *data, uint32_t size, const uint8_t rgb[768], AmigaImage *out);
int atari_font_extent(const uint8_t *program, uint32_t size, uint32_t offset, uint32_t *length);
#endif
