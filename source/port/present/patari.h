/* Public Atari interface. Internal compositions compile in their own namespace. */
#ifndef CIV_PATARI_H
#define CIV_PATARI_H
#include "profile.h"
#include "host.h"
typedef struct PatariAssets PatariAssets;
typedef int (*PatariRead)(void *,const char *,uint8_t *,uint32_t);
PatariAssets *patari_assets_open(PatariRead read,void *context,char *error,uint32_t capacity);
void patari_assets_close(PatariAssets *assets);
int patari_open(PatariRead read,void *context);
void patari_close(void);
const char *patari_message(void);
const char *patari_warning(void);
uint64_t patari_now_us(void);
uint64_t patari_animation_time(uint64_t virtual_now_us);
const char *patari_assets_warning(const PatariAssets *assets);
extern const PresentProfile patari_profile;
int patari_view(void);
int patari_in_play(void);
int patari_startup_frame(void);
/* MODERN-47: pamiga_profile.h pamiga_page_rect's (the shared composition) */
int patari_page_rect(PresentRect *r);
/* MODERN-56: pamiga_profile.h pamiga_tool_rects's */
int patari_tool_rects(PresentRect tf[2]);
int patari_native_play(void);
void patari_map_zoom(int level,int anchored,int32_t x,int32_t y);
int patari_map_hit(int32_t x,int32_t y);
/* unit ZF: pamiga_play.h pamiga_play_fine */
struct PNativeZoom;
int patari_map_fine(struct PNativeZoom *z);
/* NW-10: the play page's pens and title font for the OS native panels (pamiga_play.h pamiga_play_pens, _title) */
int patari_play_pens(uint32_t rgb[4]);
int patari_play_title(const char *text,uint32_t ink,uint32_t paper,uint32_t *dst,int32_t w,int32_t h,int32_t *tw);
enum { PATARI_VIEW_CORE=0, PATARI_VIEW_INTRO, PATARI_VIEW_TITLE, PATARI_VIEW_BIRTH };
int patari_input_owned(const HostEvent *event);
int patari_input_filter(const HostEvent *event,HostEvent *out,int max);
int patari_input_release(HostEvent *out,int max);
enum { PATARI_SLOTS_NONE=0,PATARI_SLOTS_LOAD=1,PATARI_SLOTS_SAVE=2 };
int patari_slots_pending(void);
int patari_slots_open(void);
int patari_slots_input(const HostEvent *event,char name[13]);
int patari_slots_key_filter(const HostEvent *event);
int patari_handoff_active(void);
void patari_slots_close(void);
#endif
