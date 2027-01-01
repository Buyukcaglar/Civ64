"""Extract whole current layout functions, leaving only queries controlled."""
from pathlib import Path
import sys

port = Path(__file__).resolve().parents[2]
source = Path(sys.argv[2]) if len(sys.argv) > 2 else port/'present/present.c'
s = source.read_text()
result = '''#include <stddef.h>
#include "present.h"
#include "profile.h"
#include "pamiga_profile.h"
#include "patari.h"
#include "scale.h"
#include "wl.h"
static int playing,startup,g_one=1,g_game_on,g_visible,g_policy=PRESENT_INTEGER,g_filter=PRESENT_NEAREST,g_aspect;
static int32_t g_one_maxw=2726,g_one_maxh=1600,g_cw=2560,g_ch=1530,g_lay_w,g_lay_h;
static int g_layout_ready,g_lay_wl,g_lay_one,g_lay_startup,g_lay_aspect;
static PresentScaler g_scaler;
static PresentFrame display={.w=320,.h=200};
static int in_play(void){return playing;}
const PresentProfile present_profile_windows={.in_play=in_play};
static const PresentProfile *g_prof[PRESENT_PROFILES];
int pamiga_in_play(void){return playing;}
int patari_in_play(void){return playing;}
int pamiga_view(void){return playing?20:PAMIGA_VIEW_BRIEFING;}
int patari_view(void){return pamiga_view();}
int pamiga_startup_frame(void){return startup;}
int patari_startup_frame(void){return startup;}
int pwl_showing(void){return 0;}
static int relayout(void){return 1;}
'''
for signature in ['static const PresentProfile *vis(', 'static int one_active(', 'static int lay_policy(',
                  'static int32_t one_k(', 'static void lay(', 'static int32_t amiga_one_k(',
                  'static int native_startup_frame(', 'static void frame_lay(',
                  'int present_layout_aspect(', 'static int frame_aspect(', 'static int relayout_due(']:
    if signature not in s:  # permits a frozen earlier implementation for failure reproduction
        continue
    start = s.index(signature)
    end = s.index('{',start)+1
    depth = 1
    while depth:
        depth += (s[end]=='{')-(s[end]=='}')
        end += 1
    result += s[start:end]+'\n'
result += '''void entry_config(int profile,int play,int retained,int one,int policy,int aspect,int cw,int ch){
 int i;for(i=0;i<PRESENT_PROFILES;i++)g_prof[i]=&present_profile_windows;
 g_visible=profile;playing=g_game_on=play;startup=retained;g_one=one;g_policy=policy;g_aspect=aspect;g_cw=cw;g_ch=ch;
}
void entry_layout(PresentLayout *out){frame_lay(out,g_cw,g_ch,320,200,lay_policy(),frame_aspect(&display));}
void entry_cache(void){entry_layout(&g_scaler.L);g_layout_ready=1;g_lay_w=320;g_lay_h=200;
 g_lay_aspect=frame_aspect(&display);g_lay_wl=0;g_lay_one=one_active();g_lay_startup=startup;}
int entry_due(void){return relayout_due(&display);}
'''
Path(sys.argv[1]).write_text(result)
