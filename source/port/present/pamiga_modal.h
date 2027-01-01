/* Remaining common Amiga UI. All core queries are confined to the guarded
 * probe/event/draw/filter/release callbacks. canvas() is a cached accessor. */
#ifndef CIV_PAMIGA_MODAL_H
#define CIV_PAMIGA_MODAL_H
#include "pamiga_assets.h"
#include "pamiga_map.h"
#include "pamiga_ui.h"
#include "host.h"
struct ObsProbe;
struct ObsEvent;
#define PAMIGA_MODAL_DEPTH 8
typedef struct PamigaModal {
    PamigaCanvas canvas,base,transition,popup_base,stack[PAMIGA_MODAL_DEPTH];
    PamigaCanvas name_base,name_overlay;
    PamigaCanvas opening[PAMIGA_MODAL_DEPTH],window_base[32];
    int name_display;
    uint16_t scene_window; /* Already represented startup owner; popup still wins. */
    const PamigaCanvas *popup_parent; /* Borrowed current owner, guarded draw only. */
    int map_popup_owned;
    const PamigaAssets *assets;
    PamigaMapArt map;
} PamigaModal;
int pamiga_modal_init(PamigaModal *modal,const PamigaAssets *assets);
void pamiga_modal_free(PamigaModal *modal);
void pamiga_modal_reset(void);
void pamiga_modal_probe(PamigaModal *modal,const struct ObsProbe *probe,const PamigaCanvas *background);
void pamiga_modal_event(const struct ObsEvent *event);
/* Guarded presentation update; caller gives specialized native owners priority. */
int pamiga_modal_draw(PamigaModal *modal);
PamigaCanvas *pamiga_modal_canvas(PamigaModal *modal);
int pamiga_modal_pointer_hidden(void);
int pamiga_modal_popup_ready(void);
int pamiga_modal_note_ready(void);
int pamiga_modal_owned(const HostEvent *event);
int pamiga_modal_menu_context(const HostEvent *event,uint16_t *window,uint32_t *serial);
int pamiga_modal_menu_point(PamigaModal *modal,const HostEvent *event,HostEvent *out,int max);
void pamiga_modal_menu_finish(const HostEvent *event);
int pamiga_modal_filter(PamigaModal *modal,const HostEvent *event,HostEvent *out,int max);
int pamiga_modal_release(PamigaModal *modal,HostEvent *out,int max);
#endif
