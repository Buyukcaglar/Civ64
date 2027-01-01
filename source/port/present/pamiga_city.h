#ifndef CIV_PAMIGA_CITY_H
#define CIV_PAMIGA_CITY_H
#include "pamiga_city_draw.h"
#include "host.h"
struct ObsEvent;
struct ObsProbe;
typedef struct PamigaCity {
    PamigaCanvas canvas, base;
    PamigaMapArt art;
    PamigaCityView view;
    uint32_t generation;
} PamigaCity;
int pamiga_city_init(PamigaCity *city, const PamigaAssets *assets);
void pamiga_city_free(PamigaCity *city);
void pamiga_city_reset(void);
void pamiga_city_event(const struct ObsEvent *event);
void pamiga_city_probe(const struct ObsProbe *probe);
int pamiga_city_draw_current(PamigaCity *city, uint64_t now);
int pamiga_city_owned(const HostEvent *event);
int pamiga_city_pointer_hidden(void);
int pamiga_city_filter(PamigaCity *city, const HostEvent *event, HostEvent *out, int max);
/* Guarded deferred sale: real scroll buttons, exact list readback, real row click. */
int pamiga_city_release(HostEvent *out,int max);
#endif
