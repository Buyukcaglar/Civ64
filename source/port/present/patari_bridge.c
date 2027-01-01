#include "patari_namespace.h"
#include "pamiga_profile.h"
int patari_native_play(void){return patari_view()==PAMIGA_VIEW_PLAY;}
void patari_map_zoom(int level,int anchored,int32_t x,int32_t y)
{patari_play_zoom(patari_play(),level,anchored,x,y);}
int patari_map_hit(int32_t x,int32_t y)
{return patari_native_play()&&patari_play_hit(patari_play(),x,y);}
int patari_map_fine(PNativeZoom *z)
{return patari_play_fine(patari_play(),z);}
