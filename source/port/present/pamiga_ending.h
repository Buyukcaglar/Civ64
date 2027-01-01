#ifndef CIV_PAMIGA_ENDING_H
#define CIV_PAMIGA_ENDING_H
#include "pamiga_map.h"
#include "pamiga_palace.h"
#include "host.h"
struct ObsProbe;
struct ObsEvent;
typedef struct PamigaEnding {
    PamigaMapArt art;
    PamigaCanvas work,base,canvas,arrival_scene;
    PamigaPalace palace;
} PamigaEnding;
int pamiga_ending_init(PamigaEnding *ending,const PamigaAssets *assets);
void pamiga_ending_free(PamigaEnding *ending);
void pamiga_ending_reset(void);
void pamiga_ending_probe(PamigaEnding *ending,const struct ObsProbe *probe,const PamigaCanvas *background);
void pamiga_ending_event(PamigaEnding *ending,const struct ObsEvent *event);
/* Guarded queries only. Cache the returned pointer for host frame callbacks. */
PamigaCanvas *pamiga_ending_canvas(PamigaEnding *ending,uint64_t now);
int pamiga_ending_owned(const HostEvent *event);
int pamiga_ending_pointer_hidden(void);
/* Apply only when canvas() admitted a page. Native clock owners may outlast
 * core animation steps; foreign active windows always reject admission. */
int pamiga_ending_foreground(void);
int pamiga_ending_filter(PamigaEnding *ending,const HostEvent *event,HostEvent *out,int max);
int pamiga_ending_release(PamigaEnding *ending,HostEvent *out,int max);
#endif
