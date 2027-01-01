#ifndef CIV_PAMIGA_DIPLOMACY_H
#define CIV_PAMIGA_DIPLOMACY_H
#include "pamiga_assets.h"
#include "pamiga_ui.h"
#include "host.h"
struct ObsEvent;
struct ObsProbe;

typedef struct PamigaDiplomacy {
    PamigaCanvas canvas,base,hold,fade;
    PamigaMenu menu;
    const PamigaAssets *assets;
    uint32_t generation;
} PamigaDiplomacy;
int pamiga_diplomacy_init(PamigaDiplomacy *d,const PamigaAssets *assets);
void pamiga_diplomacy_free(PamigaDiplomacy *d);
void pamiga_diplomacy_reset(void);
void pamiga_diplomacy_probe(PamigaDiplomacy *d,const struct ObsProbe *probe,const PamigaCanvas *background);
void pamiga_diplomacy_event(const struct ObsEvent *event);
/* Guarded advance/filter only. Cache the result in the profile; frame/peek
 * must not call this function because it validates the emulated window. */
PamigaCanvas *pamiga_diplomacy_canvas(PamigaDiplomacy *d);
int pamiga_diplomacy_owned(const HostEvent *event);
int pamiga_diplomacy_filter(PamigaDiplomacy *d,const HostEvent *event,HostEvent *out,int max);
int pamiga_diplomacy_release(PamigaDiplomacy *d,HostEvent *out,int max);
#endif
