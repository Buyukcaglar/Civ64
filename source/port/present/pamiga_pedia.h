#ifndef CIV_PAMIGA_PEDIA_H
#define CIV_PAMIGA_PEDIA_H
#include "pamiga_pedia_draw.h"
#include "host.h"
struct ObsEvent;
struct ObsProbe;
typedef struct PamigaPedia {
    PamigaCanvas canvas,index,prior;
    PamigaPediaArt art;
    PdosPediaIdx ix;
} PamigaPedia;
int pamiga_pedia_init(PamigaPedia *p,const PamigaAssets *assets);
void pamiga_pedia_free(PamigaPedia *p);
void pamiga_pedia_reset(void);
void pamiga_pedia_probe(PamigaPedia *pedia,const struct ObsProbe *probe,const PamigaCanvas *background);
void pamiga_pedia_event(const struct ObsEvent *event);
/* Guarded private palette update, before ready/admission. */
void pamiga_pedia_advance(PamigaPedia *pedia,uint64_t now);
int pamiga_pedia_ready(PamigaPedia *pedia);
int pamiga_pedia_pointer_hidden(void);
int pamiga_pedia_owned(const HostEvent *event);
int pamiga_pedia_filter(PamigaPedia *pedia,const HostEvent *event,HostEvent *out,int max);
int pamiga_pedia_release(PamigaPedia *pedia,HostEvent *out,int max);
#endif
