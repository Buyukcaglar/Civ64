#ifndef CIV_PAMIGA_AERIAL_H
#define CIV_PAMIGA_AERIAL_H
#include "pamiga_assets.h"
#include "pamiga_draw.h"
#include "pamiga_fx.h"
#include "host.h"
struct ObsProbe;
struct ObsEvent;
typedef struct PamigaAerial {
    PamigaCanvas canvas,work,base,omitted,hold;
    PamigaDissolve reveal;
    const PamigaAssets *assets;
} PamigaAerial;
int pamiga_aerial_init(PamigaAerial *a,const PamigaAssets *assets);
void pamiga_aerial_free(PamigaAerial *a);
void pamiga_aerial_reset(void);
void pamiga_aerial_probe(PamigaAerial *a,const struct ObsProbe *p);
void pamiga_aerial_event(const struct ObsEvent *e);
/* Guarded update: private PAL animation/reveal clocks, independent of core copies. */
int pamiga_aerial_draw(PamigaAerial *a,uint64_t now);
int pamiga_aerial_ready(void);
int pamiga_aerial_pointer_hidden(void);
int pamiga_aerial_owned(const HostEvent *e);
int pamiga_aerial_filter(const HostEvent *e,HostEvent *out,int max);
/* Natural native animation completion returns a mapped neutral mouse pair. */
int pamiga_aerial_release(HostEvent *out,int max);
#endif
