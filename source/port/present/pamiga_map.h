#ifndef CIV_PAMIGA_MAP_H
#define CIV_PAMIGA_MAP_H
#include "pamiga_assets.h"
#include "pamiga_draw.h"
#include "map/pmap.h"
typedef struct PamigaMapArt {
    const PamigaAssets *assets;
    const AmigaImage *terrain, *sprites, *background, *palette;
    uint8_t primary[8], secondary[8];
} PamigaMapArt;
int pamiga_map_art_init(PamigaMapArt *art, const PamigaAssets *assets);
/* Amiga drawing rules on the core's read-only semantic snapshot. The caller
 * owns clipping/layout, visibility admission and a stable snapshot lifetime. */
void pamiga_map_tile(const PamigaMapArt *art, PamigaCanvas *canvas, const PmapSrc *source,
                      int world_x, int world_y, int16_t x, int16_t y);
void pamiga_map_unit(const PamigaMapArt *art, PamigaCanvas *canvas, const PmapSrc *source,
                      int civilization, int unit, int16_t x, int16_t y);
void pamiga_map_unit_record(const PamigaMapArt *art, PamigaCanvas *canvas, const PmapSrc *source,
                             int civilization, const uint8_t record[12], int16_t x, int16_t y);
void pamiga_map_label(const PamigaMapArt *art, PamigaCanvas *canvas, const char *name, int16_t x, int16_t y);
#endif
