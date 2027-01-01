#ifndef CIV_PAMIGA_WORLD_H
#define CIV_PAMIGA_WORLD_H
#include "pamiga_map.h"
#include "dos/pdos_scn_world.h"
#include "host.h"
struct ObsEvent;
struct ObsProbe;
typedef struct PamigaWorld {
    PamigaMapArt art;
    PamigaCanvas work[2],frame[2];
    PdosWorldState world;
} PamigaWorld;
int pamiga_world_init(PamigaWorld *world,const PamigaAssets *assets);
void pamiga_world_free(PamigaWorld *world);
void pamiga_world_reset(void);
void pamiga_world_probe(PamigaWorld *world,const struct ObsProbe *probe,const PamigaCanvas *background);
void pamiga_world_event(const struct ObsEvent *event);
void pamiga_world_advance(PamigaWorld *world,uint64_t now);
PamigaCanvas *pamiga_world_canvas(PamigaWorld *world);
int pamiga_world_pointer_hidden(void);
int pamiga_world_owned(const HostEvent *event);
int pamiga_world_filter(PamigaWorld *world,const HostEvent *event,HostEvent *out,int max);
int pamiga_world_release(PamigaWorld *world,HostEvent *out,int max);
#endif
