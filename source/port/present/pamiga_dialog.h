#ifndef CIV_PAMIGA_DIALOG_H
#define CIV_PAMIGA_DIALOG_H
#include "pamiga_ui.h"
#include "pamiga_assets.h"
#include "host.h"
struct ObsEvent;
struct ObsProbe;
typedef struct PamigaDialog {
    PamigaCanvas canvas,base;
    PamigaMenu menu;
    const PamigaAssets *assets;
    uint32_t generation;
} PamigaDialog;
int pamiga_dialog_init(PamigaDialog *dialog,const PamigaAssets *assets);
void pamiga_dialog_free(PamigaDialog *dialog);
void pamiga_dialog_reset(void);
void pamiga_dialog_probe(PamigaDialog *dialog,const struct ObsProbe *probe,const PamigaCanvas *background);
void pamiga_dialog_event(const struct ObsEvent *event);
int pamiga_dialog_draw(PamigaDialog *dialog);
int pamiga_dialog_owned(const HostEvent *event);
int pamiga_dialog_filter(PamigaDialog *dialog,const HostEvent *event,HostEvent *out,int max);
int pamiga_dialog_release(PamigaDialog *dialog,HostEvent *out,int max);
#endif
