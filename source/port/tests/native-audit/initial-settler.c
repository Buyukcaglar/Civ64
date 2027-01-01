/* Complete native play/map/fog renderers and actual read-only native resources.
 * Only observer queries and game state are controlled fixtures. No game/UI run. */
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
#include "pmap_int.h"

static int checks,failures;
static PmapSrc source;
static PmapView view;
static int32_t desired_w=1280,desired_h=765;
static uint16_t args[12];
typedef struct Fixture {
    uint8_t pixels[320*200],visibility[4002],units[8][128][12],cities[128][28];
    uint8_t unit_types[28*22],terrain_types[24*8];
    int16_t terrain[256];
} Fixture;
static Fixture fixture;
PmapState pmap_g;
static const int16_t dx[9]={0,-1,0,1,1,1,0,-1,-1};
static const int16_t dy[9]={0,-1,-1,-1,0,1,1,1,0};
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
void *host_alloc(size_t n){void *p=calloc(1,n?n:1);if(!p)exit(3);return p;}
void host_free(void *p){free(p);}
int present_profile_visible(void){return PRESENT_PROFILE_AMIGA;}
int pamiga_view(void){return PAMIGA_VIEW_PLAY;}
int pamiga_modal_popup_ready(void){return 0;}
const PmapView *pmap_view_current(void){return &view;}
const PmapSrc *pmap_src_current(void){return &source;}
int pmap_level(void){return 0;}
int present_amiga_game_size(int32_t *w,int32_t *h){*w=desired_w;*h=desired_h;return 1;}
int present_view_point(int32_t x,int32_t y,int32_t *ox,int32_t *oy){*ox=x;*oy=y;return 1;}
uint16_t w16q_active(void){return 1;}
uint64_t w16q_now_us(void){return 1000000;}
#ifndef TEST_ATARI
uint64_t pamiga_now_us(void){return w16q_now_us();}
#endif
uint16_t w16q_rd16(vptr_t p,int *ok){if(ok)*ok=1;return p>=0x90000000u&&p<0x90000018u?args[(p-0x90000000u)/2]:0;}
uint32_t w16q_arg32(const ObsProbe *p,unsigned i){(void)p;(void)i;return 0;}
uint32_t w16q_read(vptr_t p,void *dst,uint32_t n){(void)p;memset(dst,0,n);return n;}
int w16q_wnd(uint16_t h,W16qWnd *w){if(h!=1)return 0;memset(w,0,sizeof *w);w->hwnd=1;w->shown=w->enabled=1;w->cr=w->wr=(W16Rect){0,0,512,320};return 1;}
int w16q_wnd_vis(uint16_t h,W16qRgn *r){(void)h;(void)r;return -1;}
int pmap_filter_ring(const HostEvent *e,HostEvent *out,int max){(void)e;(void)out;(void)max;return 0;}
uint8_t w16q_rd8(vptr_t p,int *ok){(void)p;if(ok)*ok=0;CHECK(0,"unused Windows art reader remains uncalled");return 0;}
int w16q_block(uint16_t h,vptr_t *b,uint32_t *s){(void)h;(void)b;(void)s;CHECK(0,"unused Windows art block remains uncalled");return 0;}
int w16q_dc(uint16_t h,W16qDc *out){(void)h;(void)out;CHECK(0,"unused Windows art DC remains uncalled");return 0;}
int w16q_font(uint16_t h,W16qFont *out){(void)h;(void)out;CHECK(0,"unused Windows art font remains uncalled");return 0;}
int w16q_draw_on(const W16Surf *dst,W16qOp *op){(void)dst;(void)op;CHECK(0,"unused Windows art draw remains uncalled");return 0;}
int w16q_menu_state(W16qMenu *s){(void)s;return 0;}
int w16q_menu_item(uint16_t m,int p,W16qMenuItem *i){(void)m;(void)p;(void)i;return 0;}
int w16q_menu_bar(uint16_t h,uint16_t *m,W16Rect *b,W16Rect *i,int n){(void)h;(void)m;(void)b;(void)i;(void)n;return 0;}
static uint8_t pixel(const PmapSrc *s,int x,int y){const Fixture *f=s->ctx;return x>=0&&x<320&&y>=0&&y<200?f->pixels[y*320+x]:0;}
static uint8_t visibility(const PmapSrc *s,int32_t i){const Fixture *f=s->ctx;return i>=0&&i<4002?f->visibility[i]:0;}
static const uint8_t *unit(const PmapSrc *s,int c,int u){const Fixture *f=s->ctx;return f->units[c][u];}
static const uint8_t *city(const PmapSrc *s,int i){const Fixture *f=s->ctx;return f->cities[i];}
static const char *name(const PmapSrc *s,int i){(void)s;(void)i;return "Fixture";}
static int read_file(void *ctx,const char *name_,uint8_t *dst,uint32_t cap)
{
    char path[1024];FILE *file;long length;int result;
    (void)snprintf(path,sizeof path,"%s/%s",(const char *)ctx,name_);
    file=fopen(path,"rb");if(!file)return -1;
    if(fseek(file,0,SEEK_END)||(length=ftell(file))<0||fseek(file,0,SEEK_SET)){fclose(file);return -1;}
    result=(int)length;
    if(dst&&(cap<(uint32_t)length||fread(dst,1,(size_t)length,file)!=(size_t)length))result=-1;
    fclose(file);return result;
}
static void selection(void)
{
    ObsProbe p;memset(&p,0,sizeof p);p.id=OBS_P_DrawUnitInfoPanel;p.arg_base=0x90000000u;p.t_us=1000000;
    args[0]=(uint16_t)source.human;args[1]=0;p.phase=OBS_ENTER;pamiga_play_probe(&p);p.phase=OBS_EXIT;pamiga_play_probe(&p);
}
static void fresh(PamigaPlay *p,const PamigaAssets *assets,int human,int w,int h)
{
    int c,u,x,y;uint8_t *r;
    memset(&fixture,0,sizeof fixture);fixture.terrain[0]=2;
    for(c=0;c<8;c++)for(u=0;u<128;u++)fixture.units[c][u][3]=255;
    for(c=0;c<128;c++)fixture.cities[c][6]=255;
    r=fixture.units[human][0];r[1]=47;r[2]=25;r[3]=0;r[10]=255;
    fixture.pixels[25*320+160+47]=(uint8_t)(8|human);
    for(x=46;x<=48;x++)for(y=24;y<=26;y++)fixture.visibility[x*50+y]=(uint8_t)(1u<<(unsigned)human);
    for(x=50;x<=52;x++)for(y=24;y<=26;y++)fixture.visibility[x*50+y]=(uint8_t)(1u<<(unsigned)(human==2?3:2));
    memset(&source,0,sizeof source);source.px=pixel;source.vis=visibility;source.unit=unit;source.city=city;source.name=name;
    source.human=(int16_t)human;source.ctx=&fixture;source.tbm=fixture.terrain;source.dir_dx=dx;source.dir_dy=dy;
    source.unit_types=fixture.unit_types;source.terrain_types=fixture.terrain_types;source.gen=1;
    memset(&view,0,sizeof view);view.hwnd=1;view.gen=1;view.cw=512;view.ch=320;view.constructor_initial=1;
    desired_w=w;desired_h=h;pamiga_play_reset();CHECK(pamiga_play_init(p,assets),"real native resource play initialization");selection();
}
static int cell_xy(const PamigaPlay *p,int wx,int wy,int *x,int *y)
{
    *x=80+(wx*16-p->camera_x+1280)%1280;*y=8+wy*16-p->camera_y;
    return *x>=80&&*x+16<=p->canvas.width&&*y>=8&&*y+16<=p->canvas.height;
}
static int cell_nonzero(const PamigaPlay *p,int wx,int wy)
{
    int x,y,i,j,count=0;if(!cell_xy(p,wx,wy,&x,&y))return -1;
    for(j=0;j<16;j++)for(i=0;i<16;i++)count+=p->canvas.pixels[(y+j)*p->canvas.width+x+i]!=0;
    return count;
}
static int field_nonzero(const PamigaPlay *p)
{
    int x,y,count=0;for(y=8;y<p->canvas.height;y++)for(x=80;x<p->canvas.width;x++)count+=p->canvas.pixels[y*p->canvas.width+x]!=0;return count;
}
static void hidden_pixels(const PamigaPlay *p)
{
    int x,y,leaked=0,hidden=0;unsigned mask=1u<<(unsigned)source.human;
    for(y=8;y<p->canvas.height;y++)for(x=80;x<p->canvas.width;x++) {
        int wx=((x-80+p->camera_x)/16)%80,wy=(y-8+p->camera_y)/16;
        if(wy<0||wy>=50||!(visibility(&source,wx*50+wy)&mask)) {
            hidden++;leaked+=p->canvas.pixels[y*p->canvas.width+x]!=0;
        }
    }
    CHECK(hidden>0&&!leaked,"every unknown, foreign-only or out-of-world field pixel remains black");
}
static void draw(PamigaPlay *p)
{
    PmapSrc before=source;Fixture data_before=fixture;PmapView view_before=view;
    CHECK(pamiga_play_draw(p,1300000),"complete native play draw succeeds");
    CHECK(!memcmp(&before,&source,sizeof source)&&!memcmp(&data_before,&fixture,sizeof fixture)&&!memcmp(&view_before,&view,sizeof view),"draw leaves source snapshot, fog, records and view immutable");
}
static void settler_pixels(PamigaPlay *p)
{
    PamigaCanvas expected;PmapSrc s=source;uint8_t terrain[256];int x,y,j,equal=1;
    s.viewer_mask=(int16_t)(1u<<(unsigned)s.human);
    CHECK(cell_xy(p,47,25,&x,&y),"initial settler whole cell lies in camera viewport");
    CHECK(pamiga_canvas_init(&expected,16,16),"expected native cell allocates");
    pamiga_map_tile(&p->art,&expected,&s,47,25,0,0);memcpy(terrain,expected.pixels,sizeof terrain);
    pamiga_map_unit(&p->art,&expected,&s,s.human,0,0,0);
    CHECK(memcmp(terrain,expected.pixels,sizeof terrain)!=0,"real settler atlas and recolouring visibly change terrain");
    for(j=0;j<16;j++)if(memcmp(expected.pixels+16*j,p->canvas.pixels+(y+j)*p->canvas.width+x,16))equal=0;
    CHECK(equal,"initial actual field matches real terrain and settler sprite pixels");pamiga_canvas_free(&expected);
}
static void raster_equivalent(PamigaPlay *p,int16_t mask,int marker)
{
    size_t n=(size_t)p->canvas.width*p->canvas.height;uint8_t *pixels=host_alloc(n);int cx=p->camera_x,cy=p->camera_y;
    memcpy(pixels,p->canvas.pixels,n);source.viewer_mask=mask;source.gen++;view.constructor_initial=(uint8_t)marker;view.gen++;draw(p);
    CHECK(!memcmp(pixels,p->canvas.pixels,n),"initial fallback equals actual authoritative mask raster including minimap");
    CHECK(p->camera_x==cx&&p->camera_y==cy,"mask publication does not move established camera");host_free(pixels);
}
static void cases(const PamigaAssets *assets,int human,int w,int h)
{
    PamigaPlay p;int cx,cy;fresh(&p,assets,human,w,h);draw(&p);settler_pixels(&p);hidden_pixels(&p);
    CHECK(cell_nonzero(&p,51,25)==0,"enemy-only visibility remains completely black");
    CHECK(cell_nonzero(&p,45,25)==0,"unknown tile next to starting visibility remains completely black");
    CHECK(cell_nonzero(&p,47,25)>0,"non-reveal initial observed settler is visible");
    cx=p.camera_x;cy=p.camera_y;view.gen++;draw(&p);CHECK(p.camera_x==cx&&p.camera_y==cy,"same-origin constructor redraw retains camera");
    raster_equivalent(&p,(int16_t)(1u<<(unsigned)human),0);
    source.viewer_mask=0;source.gen++;draw(&p);CHECK(field_nonzero(&p)==0,"zero mask after provenance retirement stays authoritative black");
    view.constructor_initial=1;view.gen++;draw(&p);CHECK(cell_nonzero(&p,47,25)>0,"constructor provenance admits initial zero human view");
    desired_w=w==320?600:320;desired_h=w==320?400:200;view.gen++;draw(&p);settler_pixels(&p);hidden_pixels(&p);
    raster_equivalent(&p,(int16_t)(1u<<(unsigned)human),0);
    source.viewer_mask=0;source.gen++;view.constructor_initial=1;view.gen++;
    source.draw_mode=2;draw(&p);CHECK(field_nonzero(&p)==0,"overview mode does not receive main-map fallback");
    source.draw_mode=0;source.city_mode=1;source.gen++;draw(&p);CHECK(field_nonzero(&p)==0,"city mode does not receive main-map fallback");
    source.city_mode=0;source.human=0;source.gen++;draw(&p);CHECK(field_nonzero(&p)==0,"invalid human zero does not receive fallback");
    source.human=8;source.gen++;draw(&p);CHECK(field_nonzero(&p)==0,"invalid human eight does not receive fallback");
    source.human=(int16_t)human;source.viewer_mask=(int16_t)(1u<<(unsigned)(human==2?3:2));source.gen++;draw(&p);
    CHECK(cell_nonzero(&p,47,25)==0,"nonzero other viewer mask is never replaced by human fallback");
    raster_equivalent(&p,source.viewer_mask,0);
    source.reveal=1;source.viewer_mask=0;source.gen++;view.constructor_initial=1;view.gen++;draw(&p);
    raster_equivalent(&p,0,0);CHECK(field_nonzero(&p)>0,"explicit reveal retains original rendering behavior");
    pamiga_play_free(&p);
}
int main(int argc,char **argv)
{
    static const int sizes[][2]={{320,200},{600,400},{1280,765},{1360,808}};
    PamigaAssets *assets;char error[256];int i,human;
    if(argc!=2){printf("usage: initial-settler RESOURCE_DIRECTORY\n");return 2;}
    assets=pamiga_assets_open(read_file,argv[1],error,sizeof error);if(!assets){printf("RESOURCE FAILURE %s\n",error);return 3;}
#ifdef TEST_ATARI
    patari_assets_activate(assets);
#endif
    for(human=1;human<8;human++)for(i=0;i<4;i++)cases(assets,human,sizes[i][0],sizes[i][1]);
    pamiga_assets_close(assets);printf("native_initial_settler: %d checks, %d failures; 28 human/viewport cases using actual native art\n",checks,failures);return failures?1:0;
}
