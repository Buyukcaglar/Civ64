#ifndef CIV_PAMIGA_REPORTS_H
#define CIV_PAMIGA_REPORTS_H
#include "pamiga_map.h"
#include "host.h"
struct ObsProbe;
struct ObsEvent;
typedef struct PamigaReports {PamigaCanvas work[2],frame[2];PamigaMapArt art;} PamigaReports;
int pamiga_reports_init(PamigaReports *reports,const PamigaAssets *assets);
void pamiga_reports_free(PamigaReports *reports);
void pamiga_reports_reset(void);
void pamiga_reports_probe(PamigaReports *reports,const struct ObsProbe *probe,const PamigaCanvas *background);
void pamiga_reports_event(const struct ObsEvent *event);
void pamiga_reports_advance(PamigaReports *reports,uint64_t now);
PamigaCanvas *pamiga_reports_canvas(PamigaReports *reports);
int pamiga_reports_owned(const HostEvent *event);
int pamiga_reports_filter(PamigaReports *reports,const HostEvent *event,HostEvent *out,int max);
int pamiga_reports_release(PamigaReports *reports,HostEvent *out,int max);
#endif
