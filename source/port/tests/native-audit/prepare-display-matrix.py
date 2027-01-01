"""Extract complete current layout functions; control only profile/host queries."""
from pathlib import Path
import sys

port = Path(__file__).resolve().parents[2]
source = Path(sys.argv[2]) if len(sys.argv) > 2 else port / 'present/present.c'
s = source.read_text()
result = r'''#include <stddef.h>
#include "present.h"
#include "profile.h"
#include "pamiga_profile.h"
#include "patari.h"
#include "scale.h"
#include "crt.h"
#include "wl.h"
#define CORE_W 640
#define CORE_H 480
static int playing,startup,native_core,windowless,g_one,g_game_on,g_visible,g_policy,g_filter,g_aspect;
static int32_t g_one_maxw=2726,g_one_maxh=1600,g_cw,g_ch,g_lay_w,g_lay_h,g_mon_w,g_mon_h;
static int g_layout_ready,g_lay_wl,g_lay_one,g_lay_startup,g_lay_aspect;
static uint32_t dummy_view,*g_view=&dummy_view;
static PresentScaler g_scaler;
static PresentFrame display;
static int in_play(void){return playing;}
const PresentProfile present_profile_windows={.in_play=in_play};
static const PresentProfile native_profile={.in_play=in_play};
static const PresentProfile *g_prof[PRESENT_PROFILES];
int pamiga_in_play(void){return playing;}
int patari_in_play(void){return playing;}
int pamiga_view(void){return native_core?PAMIGA_VIEW_CORE:PAMIGA_VIEW_MODAL;}
int patari_view(void){return pamiga_view();}
int pamiga_startup_frame(void){return startup;}
int patari_startup_frame(void){return startup;}
int pwl_showing(void){return windowless;}
static int relayout(void){return 1;}
'''
for signature in [
    'static const PresentProfile *vis(', 'static int one_active(', 'static int lay_policy(',
    'static int32_t one_k(', 'static void lay(', 'static int32_t amiga_one_k(',
    'static int native_startup_frame(', 'static void frame_lay(',
    'int present_amiga_game_size(', 'int present_layout_aspect(',
    'static int frame_aspect(', 'static int relayout_due(',
    'static int32_t frame_period_rows(', 'static void crt_base(',
]:
    start = s.index(signature)
    end = s.index('{', start) + 1
    depth = 1
    while depth:
        depth += (s[end] == '{') - (s[end] == '}')
        end += 1
    result += s[start:end] + '\n'
result += r'''
void matrix_config(int profile,int play,int retained,int one,int policy,int filter,int aspect,
                   int cw,int ch,int w,int h,int core,int wl){
 int i;for(i=0;i<PRESENT_PROFILES;i++)g_prof[i]=i?&native_profile:&present_profile_windows;
 g_visible=profile;playing=g_game_on=play;startup=retained;g_one=one;g_policy=policy;
 g_filter=filter;g_aspect=aspect;g_cw=cw;g_ch=ch;display.w=w;display.h=h;
 native_core=core;windowless=wl;g_mon_w=g_mon_h=0;
}
void matrix_layout(PresentLayout *out){frame_lay(out,g_cw,g_ch,display.w,display.h,lay_policy(),frame_aspect(&display));}
void matrix_cache(void){matrix_layout(&g_scaler.L);g_layout_ready=1;g_lay_w=display.w;g_lay_h=display.h;
 g_lay_aspect=frame_aspect(&display);g_lay_wl=windowless;g_lay_one=one_active();g_lay_startup=native_startup_frame();}
int matrix_due(void){return relayout_due(&display);}
void matrix_crt(int monw,int monh,int *lines,int *period){
 g_mon_w=monw;g_mon_h=monh;matrix_cache();crt_base(display.h,lines,period);
}
'''
Path(sys.argv[1]).write_text(result)
