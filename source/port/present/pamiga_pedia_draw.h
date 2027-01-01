#ifndef CIV_PAMIGA_PEDIA_DRAW_H
#define CIV_PAMIGA_PEDIA_DRAW_H
#include "pamiga_map.h"
#include "dos/pdos_scn_pedia.h"
/* Only the shared pure index/detail descriptions are reused. Native data,
 * fonts, palettes and surfaces have independent ownership. */
typedef struct PamigaPediaArt {
    const PamigaAssets *assets;
    PamigaMapArt map;
    PdosPediaData data;
    uint8_t improvements[45*30],units[28*34],rules[12*12];
} PamigaPediaArt;
int pamiga_pedia_art_init(PamigaPediaArt *art,const PamigaAssets *assets);
void pamiga_pedia_index_draw(PamigaCanvas *c,const PamigaPediaArt *art,const PdosPediaIdx *ix,int selected);
/* Native page A/B. Returns0 for malformed/missing resources, never partial
 * admission. has_a receives whether the native first text section exists. */
int pamiga_pedia_page_draw(PamigaCanvas *c,const PamigaPediaArt *art,int cat,int item,int nopic,int option,int second,int *has_a);
#endif
