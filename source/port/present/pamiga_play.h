#ifndef CIV_PAMIGA_PLAY_H
#define CIV_PAMIGA_PLAY_H
#include "pamiga_map.h"
#include "pamiga_popup.h"
#include "host.h"
#include "pnative_zoom.h"
struct ObsEvent;
struct ObsProbe;
typedef struct PamigaPlay {
    PamigaCanvas canvas, sidebar,field,menu_base;
    PamigaMapArt art;
    int left, top, minimap_left, minimap_top;
    uint32_t source_generation, view_generation, hud_generation;
    uint64_t phase;
    int valid;
    int active_unit;
    int zoom,camera_x,camera_y,camera_valid,zoom_pending;
    int fine_x,fine_y;   /* unit ZF: the field pixel at the map's top left corner */
    int core_x,core_y,core_width,core_height;
    uint32_t core_req;   /* MODERN-49: the game's view request (PmapView req) the camera last took */
    PamigaPopup popup;
    uint32_t popup_generation;
} PamigaPlay;
int pamiga_play_init(PamigaPlay *play, const PamigaAssets *assets);
void pamiga_play_free(PamigaPlay *play);
void pamiga_play_reset(void);
void pamiga_play_event(const struct ObsEvent *event);
void pamiga_play_probe(const struct ObsProbe *probe);
/* Guarded callbacks only. No emulated writes, RNG, or posted events. */
int pamiga_play_draw(PamigaPlay *play, uint64_t now);
int pamiga_play_filter(PamigaPlay *play, const HostEvent *event, HostEvent *out, int max);
int pamiga_play_release(PamigaPlay *play,HostEvent *out,int max);
int pamiga_play_owned(const HostEvent *event);
/* Compatible ROOT-menu gestures may cross PLAY/MODAL without losing their
 * original mouse owner. Context is an exact HWND and tracking-session serial. */
int pamiga_play_menu_context(const HostEvent *event,uint16_t *window,uint32_t *serial);
int pamiga_play_menu_point(PamigaPlay *play,const HostEvent *event,HostEvent *out,int max);
void pamiga_play_menu_finish(const HostEvent *event);
int pamiga_play_pointer_hidden(void);
/* Private presentation state only; safe at host arrival without VM queries. */
int pamiga_play_hit(const PamigaPlay *play,int32_t host_x,int32_t host_y);
void pamiga_play_zoom(PamigaPlay *play,int level,int anchored,int32_t host_x,int32_t host_y);
/* unit ZF: the zoomed map for pnative_zoom.c; 0 at level 0 or without a page */
int pamiga_play_fine(const PamigaPlay *play,PNativeZoom *z);
/* NW-10 (docs/native-windows-record.md 16): the play page's own pens and font for the OS native panels' title strips.
 * pens: XRGB of the page's light (15), dark (8), black (0) and panel (11) pens; 0 before the page has its palette.
 * title: text in the page's font1 (its panels' text), ink on paper, at 1:1 into dst (w x h XRGB, the text from
 * x 0, its cell centred vertically); *tw its width. 0 without the page's art (nothing written). */
int pamiga_play_pens(uint32_t rgb[4]);
int pamiga_play_title(const char *text,uint32_t ink,uint32_t paper,uint32_t *dst,int32_t w,int32_t h,int32_t *tw);
#endif
