#ifndef CIV_PAMIGA_PRODUCTION_H
#define CIV_PAMIGA_PRODUCTION_H
#include "pamiga_ui.h"
#include "pamiga_assets.h"
#include "host.h"
struct ObsProbe;
struct ObsEvent;
typedef struct PamigaProduction {
    PamigaCanvas canvas,base;
    PamigaMenu menu;
    const PamigaAssets *assets;
    uint8_t heading[128],label[72][192];
    int16_t code[72],row[32];
    uint32_t generation;
} PamigaProduction;
int pamiga_production_init(PamigaProduction *p,const PamigaAssets *assets);
void pamiga_production_free(PamigaProduction *p);
void pamiga_production_reset(void);
void pamiga_production_probe(PamigaProduction *p,const struct ObsProbe *probe,const PamigaCanvas *background);
void pamiga_production_event(const struct ObsEvent *event);
int pamiga_production_draw(PamigaProduction *p);
int pamiga_production_owned(const HostEvent *event);
int pamiga_production_filter(PamigaProduction *p,const HostEvent *event,HostEvent *out,int max);
int pamiga_production_release(PamigaProduction *p,HostEvent *out,int max);
#endif
