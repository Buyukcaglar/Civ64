#ifndef CIV_PAMIGA_SPACE_H
#define CIV_PAMIGA_SPACE_H
#include "pamiga_map.h"
#include "host.h"
struct ObsProbe;
struct ObsEvent;
typedef struct PamigaSpace {
    PamigaCanvas work,canvas;
    PamigaMapArt art;
    const AmigaImage *docker;
    int16_t rect[10][4];
} PamigaSpace;
int pamiga_space_init(PamigaSpace *space,const PamigaAssets *assets);
void pamiga_space_free(PamigaSpace *space);
void pamiga_space_reset(void);
void pamiga_space_probe(PamigaSpace *space,const struct ObsProbe *probe);
void pamiga_space_event(const struct ObsEvent *event);
/* Guarded advance/input callbacks only; frame callbacks use the admitted canvas.
 * Native close retains its cleared page only over the owned ship/underlying
 * window, until its gameplay-palette RGB4 fade completes. */
int pamiga_space_draw(PamigaSpace *space,uint64_t now);
int pamiga_space_owned(const HostEvent *event);
int pamiga_space_filter(PamigaSpace *space,const HostEvent *event,HostEvent *out,int max);
#endif
