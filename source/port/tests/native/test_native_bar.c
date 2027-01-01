/* Actual gameplay filter + popup + scaler. No game execution or UI. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TEST_ATARI
#include "patari_namespace.h"
#endif
#include "input.h"
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_profile.h"
#include "scale.h"
static int checks,failures,tracking,heading;
static PmapView view;
static AmigaFont font;
static uint8_t asset_fixture,rgb[768];
static const char *const names[]={"Game","Orders","Advisors","World","Civilopedia"};
static const char *const core_names[]={"File","Edit","Orders","Advisors","World","Civilopedia","City","Help"};
static const int core_index[]={0,2,3,4,5};
static const W16Rect rects[]={{20,0,55,18},{60,0,95,18},{100,0,148,18},{155,0,235,18},{240,0,290,18},{295,0,390,18},{395,0,440,18},{445,0,495,18}};
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
void *host_alloc(size_t n){void *p=calloc(1,n?n:1);if(!p)exit(3);return p;}
void host_free(void *p){free(p);}
const uint8_t *patari_fixed_palette(void){return rgb;}
int present_profile_visible(void){return PRESENT_PROFILE_AMIGA;}
int pamiga_modal_popup_ready(void){return 0;}
const PmapView *pmap_view_current(void){return &view;}
int pmap_filter_ring(const HostEvent *e,HostEvent *out,int max){(void)e;(void)out;(void)max;return 0;}
/* MODERN-49 (scroll49): later product dependencies of pamiga_play.c (NW-10's pens) and scale.c (MODERN-23's speed
   log), unused by these fixtures, so that bar and camera link again */
PamigaPlay *pamiga_play(void){return NULL;}
int pspeed_on;
void pspeed_add(int kind,uint64_t t0){(void)kind;(void)t0;}
uint64_t host_now_us(void){return 0;}
#ifdef TEST_CAMERA_STAGE
uint16_t native_camera_active(void);
uint16_t w16q_active(void){return native_camera_active();}
#else
uint16_t w16q_active(void){return 1;}
#endif
uint64_t w16q_now_us(void){return 1000000;}
#ifdef TEST_CAMERA_STAGE
uint16_t native_camera_rd16(vptr_t p,int *ok);
uint16_t w16q_rd16(vptr_t p,int *ok){return native_camera_rd16(p,ok);}
#else
uint16_t w16q_rd16(vptr_t p,int *ok){(void)p;if(ok)*ok=1;return 0;}
uint32_t w16q_read(vptr_t p,void *d,uint32_t n){(void)p;memset(d,0,n);return n;}
/* pamiga_play.c's draw/probe dependencies; the camera stage supplies its own fixtures. */
uint32_t w16q_arg32(const ObsProbe *p,unsigned i){(void)p;(void)i;return 0;}
int present_amiga_game_size(int32_t *w,int32_t *h){*w=600;*h=400;return 1;}
int present_view_point(int32_t x,int32_t y,int32_t *ox,int32_t *oy){*ox=x;*oy=y;return 1;}
int pmap_level(void){return 0;}
const PmapSrc *pmap_src_current(void){return NULL;}
const AmigaImage *pamiga_assets_image(const PamigaAssets *a,const char *n){(void)a;(void)n;return NULL;}
int mw_terrain(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return 0;}
int mw_known(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return 0;}
int mw_city_at(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return -1;}
int mw_top_unit(const PmapSrc *s,int x,int y,int *civ){(void)s;(void)x;(void)y;*civ=0;return -1;}
int pamiga_map_art_init(PamigaMapArt *a,const PamigaAssets *assets){memset(a,0,sizeof *a);a->assets=assets;return 1;}
void pamiga_map_tile(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int wx,int wy,int16_t x,int16_t y){(void)a;(void)c;(void)s;(void)wx;(void)wy;(void)x;(void)y;}
void pamiga_map_unit(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int civ,int u,int16_t x,int16_t y){(void)a;(void)c;(void)s;(void)civ;(void)u;(void)x;(void)y;}
void pamiga_map_unit_record(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int civ,const uint8_t r[12],int16_t x,int16_t y){(void)a;(void)c;(void)s;(void)civ;(void)r;(void)x;(void)y;}
void pamiga_map_label(const PamigaMapArt *a,PamigaCanvas *c,const char *n,int16_t x,int16_t y){(void)a;(void)c;(void)n;(void)x;(void)y;}
#endif
int pamiga_view(void){return PAMIGA_VIEW_PLAY;}
int pamiga_modal_note_ready(void){return 0;}
int w16q_wnd(uint16_t h,W16qWnd *w){if(h!=1)return 0;memset(w,0,sizeof *w);w->hwnd=1;w->shown=w->enabled=1;w->cr=w->wr=(W16Rect){0,0,512,320};return 1;}
int w16q_wnd_vis(uint16_t h,W16qRgn *r){if(h!=1)return -1;memset(r,0,sizeof *r);r->n=1;r->r[0]=(W16Rect){0,0,512,320};return 0;}
int w16q_menu_bar(uint16_t h,uint16_t *menu,W16Rect *bar,W16Rect *items,int max)
{int i;if(h!=1)return 0;*menu=10;*bar=(W16Rect){0,0,512,18};for(i=0;i<8&&i<max;i++)items[i]=rects[i];return 8;}
int w16q_menu_state(W16qMenu *s)
{if(!tracking)return 0;memset(s,0,sizeof *s);s->hwnd=1;s->depth=1;s->lv[0].hmenu=10;s->lv[0].n=8;s->lv[0].sel=(int16_t)(core_index[heading]+1);s->lv[0].sel_rect=rects[core_index[heading]];s->lv[1].hmenu=(uint16_t)(200+core_index[heading]);s->lv[1].n=(int16_t)(heading==2?6:3);return 1;}
int w16q_menu_item(uint16_t menu,int pos,W16qMenuItem *item)
{int k=-1,j;for(j=0;j<5;j++)if((int)menu==200+core_index[j])k=j;memset(item,0,sizeof *item);item->has_rect=1;
 if(menu==10){if(pos<0||pos>=8)return 0;strcpy(item->text,core_names[pos]);item->id=(uint16_t)(200+pos);item->rect=rects[pos];return 1;}
 if(k<0||k>=5||pos<0||pos>=(k==2?6:3))return 0;
 (void)snprintf(item->text,sizeof item->text,"Choice%d",pos);item->id=(uint16_t)(k==2?401+pos:100+10*k+pos);item->rect=(W16Rect){(int16_t)(40+60*k),(int16_t)(30+20*pos),(int16_t)(100+60*k),(int16_t)(48+20*pos)};return 1;}
const AmigaFont *pamiga_assets_font(const PamigaAssets *a,unsigned n){(void)a;(void)n;return &font;}
const uint8_t *pamiga_assets_string(const PamigaAssets *a,unsigned bank,uint32_t offset,uint32_t *n)
{static const unsigned offs[]={0x158,0x15e,0x166,0x170,0x178};unsigned i;const char *s=NULL;(void)a;
 if(bank==4)for(i=0;i<5;i++)if(offset==offs[i])s=names[i];
 if(bank==36&&offset==0x20c)s=" A\n B\n C\n";if(bank==36&&offset==0x268)s=" D\n E\n F\n";
 if(!s){*n=0;return NULL;}*n=(uint32_t)strlen(s);return (const uint8_t *)s;}
int amiga_font_glyph(const AmigaFont *f,unsigned code,AmigaGlyph *g)
{(void)f;if(code<32||code>126)return 0;memset(g,0,sizeof *g);g->width=code==32?1:3;g->advance=(int16_t)(5+(code&1));return 1;}
int amiga_font_pixel(const AmigaFont *f,const AmigaGlyph *g,unsigned x,unsigned y){(void)f;(void)g;return x<3&&y<5;}
void native_overlay_bridge_set(PamigaCanvas *c,int view_id);
static void native_event(PresentLayout *layout,int x,int y,HostEvent *e)
{
    PresentRect logical={x,y,x+1,y+1},host;int32_t lx,ly;
    present_host_rect_inner(layout,&logical,&host);
    CHECK(!present_rect_empty(&host),"native glyph has exact host pixel coverage");
    CHECK(present_map_point(layout,(host.l+host.r)/2,(host.t+host.b)/2,&lx,&ly)&&lx==x&&ly==y,"actual1:1 scaler maps host pixel back to exact native glyph");
    memset(e,0,sizeof *e);e->frame=PI_FRAME_AMIGA;e->x=(int16_t)lx;e->y=(int16_t)ly;
}
static void route_case(unsigned cw,unsigned ch,unsigned w,unsigned h)
{
    PamigaPlay play;PresentLayout layout;HostEvent e,local,out[4];W16qMenu state;W16qMenuItem item;int i,n,target,row;int16_t cx,cy;
    memset(&play,0,sizeof play);CHECK(pamiga_canvas_init(&play.canvas,w,h),"bar gameplay canvas initializes");play.valid=1;play.art.assets=(const PamigaAssets *)&asset_fixture;
    present_layout_compute_k(&layout,(int32_t)cw,(int32_t)ch,(int32_t)w,(int32_t)h,PRESENT_NEAREST,1);
    CHECK(layout.kx==1&&layout.ky==1,"one-to-one layout keeps source pixels unscaled");native_overlay_bridge_set(&play.canvas,PAMIGA_VIEW_PLAY);
    for(i=0;i<5;i++){
        pamiga_play_reset();tracking=0;heading=i;
        native_event(&layout,pamiga_bar_origin(i)+pamiga_text_width(&font,(const uint8_t *)names[i],(uint32_t)strlen(names[i]))-1,2,&e);CHECK(pamiga_bar_hit(play.art.assets,e.x)==i,"actual bar-hit agrees with displayed heading final glyph using native source label width");
        e.type=HOST_EV_LBUTTONDOWN;e.buttons=1;CHECK(pamiga_input_local(PAMIGA_VIEW_PLAY,&e,&local)&&local.x==e.x,"PLAY bridge leaves native bar coordinates unshifted");
        n=pamiga_play_filter(&play,&local,out,4);cx=(int16_t)((rects[core_index[i]].l+rects[core_index[i]].r)/2);cy=9;
        CHECK(n==2&&out[0].type==HOST_EV_MOUSEMOVE&&out[1].type==HOST_EV_LBUTTONDOWN&&out[1].x==cx&&out[1].y==cy,"opening heading routes move/down into actual core menu rectangle");
        tracking=1;{ObsEvent track;memset(&track,0,sizeof track);track.type=OBS_MENU_TRACK;track.hwnd=1;track.u.menu.item=1;pamiga_play_event(&track);}(void)w16q_menu_state(&state);CHECK(pamiga_bar_selected(&state,&item)&&!strcmp(item.text,core_names[core_index[i]]),"actual bar selection resolves eight-title core order and synthetic system slot by rectangle");
        e.type=HOST_EV_LBUTTONUP;e.buttons=0;n=pamiga_play_filter(&play,&e,out,4);CHECK(n==1&&out[0].type==HOST_EV_LBUTTONUP&&out[0].x==cx&&out[0].y==cy,"opening heading keeps paired core release");
        target=(i+1)%5;native_event(&layout,pamiga_bar_origin(target)+1,2,&e);e.type=HOST_EV_MOUSEMOVE;
        n=pamiga_play_filter(&play,&e,out,4);cx=(int16_t)((rects[core_index[target]].l+rects[core_index[target]].r)/2);
        CHECK(n==1&&out[0].type==HOST_EV_MOUSEMOVE&&out[0].frame==0&&out[0].x==cx&&out[0].y==9,"free hover after opening release switches actual heading without held button");
        heading=target;target=(i+2)%5;native_event(&layout,pamiga_bar_origin(target)+1,2,&e);e.type=HOST_EV_LBUTTONDOWN;e.buttons=1;
        n=pamiga_play_filter(&play,&e,out,4);cx=(int16_t)((rects[core_index[target]].l+rects[core_index[target]].r)/2);
        CHECK(n==1&&out[0].type==HOST_EV_LBUTTONDOWN&&out[0].x==cx,"tracked click switches heading without pre-hover echo");
        heading=target;e.type=HOST_EV_LBUTTONUP;e.buttons=0;n=pamiga_play_filter(&play,&e,out,4);CHECK(n==1&&out[0].x==cx,"tracked heading switch retains paired release");
        (void)pamiga_popup_read(&play.popup,play.art.assets,1);row=0;e.x=(int16_t)(play.popup.menu.x+8);e.y=(int16_t)(play.popup.menu.y+5);e.type=HOST_EV_MOUSEMOVE;
        (void)w16q_menu_item((uint16_t)(200+core_index[heading]),play.popup.positions[row],&item);cx=(int16_t)((item.rect.l+item.rect.r)/2);cy=(int16_t)((item.rect.t+item.rect.b)/2);
        n=pamiga_play_filter(&play,&e,out,4);CHECK(n==1&&out[0].x==cx&&out[0].y==cy,"free hover maps native popup row to core item rectangle");
        e.type=HOST_EV_LBUTTONDOWN;e.buttons=1;n=pamiga_play_filter(&play,&e,out,4);CHECK(n==1&&out[0].x==cx&&out[0].y==cy,"popup row down maps through actual popup module");
        e.type=HOST_EV_LBUTTONUP;e.buttons=0;n=pamiga_play_filter(&play,&e,out,4);CHECK(n==1&&out[0].x==cx&&out[0].y==cy,"popup row up remains paired");
        e.type=HOST_EV_LBUTTONDOWN;e.buttons=1;(void)pamiga_play_filter(&play,&e,out,4);e.type=HOST_EV_LBUTTONUP;e.buttons=0;e.frame=0;e.ch=PI_CH_CAPTURE_LOST;tracking=0;
        n=pamiga_play_filter(&play,&e,out,4);CHECK(n==1&&out[0].x==-1&&out[0].y==-1,"capture-lost release cannot activate a stale menu item");
    }
    pamiga_canvas_free(&play.canvas);
}
int main(void)
{
    font.height=8;view.hwnd=1;view.gen=1;view.cw=512;view.ch=320;
    route_case(600,400,600,400);route_case(1280,720,600,400);route_case(801,601,600,400);route_case(1280,720,800,240);
    printf("native_bar %s: %d checks, %d failures\n",
#ifdef TEST_ATARI
    "Atari",
#else
    "Amiga",
#endif
    checks,failures);return failures?1:0;
}
