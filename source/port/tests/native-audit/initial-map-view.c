/* Complete map observer, snapshot copy and snapshot reader, with controlled
 * read-only core/window queries. Models the first-turn fence, not a live game. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "observe.h"
#include "pmap_int.h"
#ifndef PMAP_SOURCE
#define PMAP_SOURCE "../../present/map/pmap_inview.c"
#endif
#include PMAP_SOURCE

PmapState pmap_g;
static W16qWnd fixture_window;
static int checks, failures, query_ok = 1;
static uint16_t fixture_hwnd, fixture_locked, fixture_city, fixture_width, fixture_height;
static uint16_t fixture_cols, fixture_rows;
static vptr_t failed_address, fixture_argptr;
static PmapSnap fixture_state;
#define CHECK(c,s) do { checks++; if (!(c)) { failures++; printf("FAIL: %s\n",s); } } while(0)
uint16_t w16q_rd16(vptr_t p,int *ok)
{
    *ok=p!=failed_address;
    switch(p) {
    case 0x12b00000u:return fixture_locked;
    case 0x13300000u:return fixture_city;
    case 0x12b00004u:return fixture_hwnd;
    case 0x12b0000eu:case 0x12b00010u:return 0;
    case 0x12b00012u:return fixture_width;
    case 0x12b00014u:return fixture_height;
    case 0x13304010u:return 12;
    case 0x1330400eu:return 7;
    case 0x140800c6u:return 3;
    case 0x140800c4u:return 5;
    case 0x140800cau:return fixture_cols;
    case 0x140800c8u:return fixture_rows;
    case 0x12d84300u:return (uint16_t)fixture_state.human;
    case 0x12d84302u:return (uint16_t)fixture_state.reveal;
    case 0x1330400cu:return (uint16_t)fixture_state.draw_mode;
    case 0x140800ccu:return (uint16_t)fixture_state.viewer_mask;
    case 0x13c00000u:return (uint16_t)fixture_state.seed;
    default:*ok=0;return 0;
    }
}
uint8_t w16q_rd8(vptr_t p,int *ok){(void)p;*ok=0;return 0;}
uint32_t w16q_rd32(vptr_t p,int *ok){*ok=p==0x1420b394u;return *ok?0x20000000u:0;}
uint32_t w16q_strn(vptr_t p,char *dst,uint32_t max){(void)p;if(max)dst[0]=0;return 0;}
uint32_t w16q_read(vptr_t p,void *out,uint32_t n)
{
    const void *data=NULL;size_t size=0;
#define BLOCK(a,f) case a:data=fixture_state.f;size=sizeof fixture_state.f;break
    switch(p) {
    BLOCK(0x20000000u,scr);BLOCK(0x13e80009u,vis);BLOCK(0x142062fcu,units);
    BLOCK(0x142054fcu,cities);BLOCK(0x12d804dau,names);BLOCK(0x12d80000u,tbm);
    BLOCK(0x12c80000u,dir_dx);BLOCK(0x12d00000u,dir_dy);
    BLOCK(0x14201a38u,unit_types);BLOCK(0x142017d4u,terrain_types);
    default:return 0;
    }
#undef BLOCK
    if(n>size)n=(uint32_t)size;memcpy(out,data,n);return n;
}
int w16q_wnd(uint16_t h,W16qWnd *out){if(!query_ok||h!=fixture_window.hwnd)return 0;*out=fixture_window;return 1;}
int16_t w16q_arg16(const ObsProbe *p,unsigned i){(void)p;(void)i;return 0;}
vptr_t w16q_argptr(const ObsProbe *p,unsigned i){(void)p;(void)i;return fixture_argptr;}
void pmap_check_probe(const ObsProbe *p){(void)p;}
void pmap_model_probe(const ObsProbe *p){(void)p;}
void pmap_dos_blink_stale(void){}
void pmap_dos_blink_begin(int civ,int unit){(void)civ;(void)unit;}
void pmap_layer_update(void){}
void pmap_follow_square(int32_t x,int32_t y){(void)x;(void)y;}
int pmap_centre_unit(int32_t x,int32_t y){(void)x;(void)y;return 0;}
int64_t pmap_fdiv(int64_t a,int64_t b){return a/b;}
void *host_alloc(size_t n){return malloc(n);}
void host_free(void *p){free(p);}
int w16q_wnd_client_vis(uint16_t h,int32_t *x,int32_t *y,W16qRgn *r){(void)h;(void)x;(void)y;(void)r;return -1;}
int w16q_wnd_client_vis_skip(uint16_t h,const uint16_t *skip,int n,int32_t *x,int32_t *y,W16qRgn *r){(void)skip;(void)n;return w16q_wnd_client_vis(h,x,y,r);}
int w16q_bitmap(uint16_t h,W16qBitmap *b){(void)h;(void)b;return 0;}
int w16q_sys_track(W16Rect *r,int *w){(void)r;(void)w;return 0;}
int pdos_reskin_hidden_wnds(uint16_t *out,int max){(void)out;(void)max;return 0;}
void pmap_layer_damage_world(int64_t a,int64_t b,int64_t c,int64_t d){(void)a;(void)b;(void)c;(void)d;}
void pmap_layer_damage_all(int r){(void)r;}
void pmap_world_update(void){}
void pmap_smrect_event(const ObsEvent *e){(void)e;}
void pmap_model_event(const ObsEvent *e){(void)e;}
void pmap_smrect_present(PresentRect r){(void)r;}
void pmap_check_present(const uint8_t *s,int32_t w,int32_t h,const PresentRect *r){(void)s;(void)w;(void)h;(void)r;}
void pmap_dos_present(void){}
void pmap_dos_inview_present(void){}
int pmap_dos_blink_apply(void){return 0;}
static void reset_case(int width,int height)
{
    memset(&pmap_g,0,sizeof pmap_g);memset(&fixture_window,0,sizeof fixture_window);
    memset(&fixture_state,0,sizeof fixture_state);pmap_snap_reset();
    fixture_state.human=1;
    fixture_state.vis[1+12*50+7]=2;fixture_state.vis[1+13*50+7]=4;
    fixture_state.units[12*128+1]=12;fixture_state.units[12*128+2]=7;
    pmap_g.ready=1;fixture_hwnd=fixture_window.hwnd=123;
    fixture_window.shown=fixture_window.enabled=1;strcpy(fixture_window.cls,"CIV");
    fixture_width=(uint16_t)width;fixture_height=(uint16_t)height;
    fixture_window.cr=(W16Rect){0,0,(int16_t)width,(int16_t)height};fixture_cols=(uint16_t)(width/32);fixture_rows=(uint16_t)(height/32);
    failed_address=fixture_argptr=0;query_ok=1;fixture_city=fixture_locked=0;
}
static void turn(unsigned phase,uint32_t ra)
{
    ObsProbe p;memset(&p,0,sizeof p);p.id=OBS_P_ProcessGameTurn;p.phase=(uint8_t)phase;p.ra=ra;pmap_on_probe(&p);
}
static void redraw(unsigned id)
{
    ObsProbe p;memset(&p,0,sizeof p);p.id=(uint16_t)id;p.phase=OBS_EXIT;
    fixture_argptr=id==OBS_P_DrawTilesToPort?0x12d84542u:0x12b00004u;pmap_on_probe(&p);
}
int main(void)
{
    static const int dimensions[][2]={{454,421},{1120,720},{2240,1440},{2560,1600}};
    unsigned i;
    for(i=0;i<sizeof dimensions/sizeof dimensions[0];i++) {
        reset_case(dimensions[i][0],dimensions[i][1]);turn(OBS_ENTER,0x10080309u);
        CHECK(pmap_g.n_turns==1,"existing first-turn state snapshot retained");
        CHECK(pmap_g.view.gen==1&&pmap_g.view.hwnd==123,"settled initial map view admitted without an earlier redraw");
        CHECK(pmap_g.view.constructor_initial,"only completed constructor view marks absent initial viewer");
        {const PmapSrc *s=pmap_src_current();const uint8_t *u=s->unit(s,1,0);
         CHECK(s->gen==1&&s->human==1&&s->viewer_mask==0&&!s->reveal,"actual snapshot and reader preserve raw zero viewer without revealing the map");
         CHECK(s->vis(s,12*50+7)==2&&s->vis(s,13*50+7)==4&&s->vis(s,14*50+7)==0,"actual snapshot preserves human, foreign and unexplored visibility bytes");
         CHECK(u[1]==12&&u[2]==7&&pmap_g.n_bad_read==0,"actual snapshot retains selected settler position without failed reads");}
        CHECK(pmap_g.view.cw==dimensions[i][0]&&pmap_g.view.ch==dimensions[i][1],"actual constructor dimensions retained across density extents");
        CHECK(pmap_g.view.xv==387&&pmap_g.view.yv==229,"actual core origin and scroll copied");
        {PmapView before=pmap_g.view;fixture_width=111;turn(OBS_ENTER,0x10080309u);
         CHECK(!memcmp(&before,&pmap_g.view,sizeof before),"existing view never overwritten at later turn entries");}
    }
    reset_case(454,421);turn(OBS_EXIT,0x10080309u);CHECK(!pmap_g.n_turns&&!pmap_g.view.gen&&!pmap_g.view.constructor_initial,"turn exit is not an initialization fence");
    reset_case(454,421);turn(OBS_ENTER,0x12340309u);CHECK(pmap_g.n_turns==1&&!pmap_g.view.gen&&!pmap_g.view.constructor_initial,"unrelated caller does not synthesize a view");
    reset_case(454,421);fixture_hwnd=0;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"missing map refused");
    reset_case(454,421);query_ok=0;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"failed window query refused");
    reset_case(454,421);strcpy(fixture_window.cls,"OTHER");turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"unrelated window class refused");
    reset_case(454,421);fixture_window.shown=0;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"hidden map refused");
    reset_case(454,421);fixture_window.enabled=0;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"disabled map refused");
    reset_case(454,421);fixture_window.style=0x20000000u;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"minimized map refused");
    reset_case(454,421);fixture_width=0;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"empty dimensions refused");
    reset_case(454,421);fixture_width=453;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"partially published dimensions refused");
    reset_case(454,421);fixture_rows=0;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"missing row metrics refused");
    reset_case(454,421);fixture_cols=0;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"missing column metrics refused");
    reset_case(454,421);fixture_locked=1;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"locked map refused");
    reset_case(454,421);fixture_city=1;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"temporary city map refused");
    reset_case(454,421);failed_address=0x12b00012u;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"failed extent read refused");
    reset_case(454,421);failed_address=0x13304010u;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen,"failed origin read refused");
    CHECK(!pmap_g.view.constructor_initial,"failed constructor publication never marks a view");
    reset_case(454,421);failed_address=0x140800ccu;turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.gen&&!pmap_g.view.constructor_initial,"failed initial viewer read cannot be treated as zero");
    reset_case(454,421);fixture_state.viewer_mask=2;turn(OBS_ENTER,0x10080309u);CHECK(pmap_g.view.gen==1&&!pmap_g.view.constructor_initial,"already initialized core viewer needs no constructor marker");
    reset_case(454,421);turn(OBS_ENTER,0x10080309u);fixture_width=640;redraw(OBS_P_DrawTilesToPort);
    CHECK(pmap_g.view.gen==2&&pmap_g.view.cw==640&&pmap_g.view.constructor_initial,"same-map resize redraw with zero viewer preserves initial provenance");
    redraw(OBS_P_RedrawMapRect);CHECK(pmap_g.view.gen==3&&pmap_g.view.constructor_initial,"same-map paint redraw with zero viewer preserves initial provenance");
    CHECK(pmap_snap_latest()->viewer_mask==0&&pmap_src_current()->viewer_mask==0&&fixture_state.viewer_mask==0,"constructor marker never changes copied or fixture core viewer mask");
    {PmapView before=pmap_g.view;failed_address=0x140800ccu;redraw(OBS_P_RedrawMapRect);
     CHECK(!memcmp(&before,&pmap_g.view,sizeof before),"failed viewer read does not retire or replace constructor view");}
    failed_address=0;fixture_state.viewer_mask=2;redraw(OBS_P_RedrawMapRect);
    CHECK(pmap_g.view.gen==4&&!pmap_g.view.constructor_initial&&pmap_src_current()->viewer_mask==2,"observed nonzero core viewer retires constructor provenance");
    fixture_state.viewer_mask=0;redraw(OBS_P_DrawTilesToPort);
    CHECK(pmap_g.view.gen==5&&!pmap_g.view.constructor_initial,"later zero mask remains authoritative after provenance retires");
    turn(OBS_ENTER,0x10080309u);CHECK(!pmap_g.view.constructor_initial,"later turn cannot rearm an existing ordinary view");
    reset_case(454,421);turn(OBS_ENTER,0x10080309u);fixture_hwnd=456;redraw(OBS_P_RedrawMapRect);
    CHECK(pmap_g.view.hwnd==456&&!pmap_g.view.constructor_initial,"replacement map identity cannot inherit initial provenance");
    printf("initial_map_view: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
