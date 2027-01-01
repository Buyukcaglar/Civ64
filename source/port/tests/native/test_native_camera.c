/* Complete product gameplay renderer/probe, with read-only semantic and art fixtures. */
#define TEST_CAMERA_STAGE 1
#define main native_bar_fixture_unused_main
#include "test_native_bar.c"
#undef main
#include "observe.h"
static PmapSrc source;
static uint8_t record[12],zero_record[28],picture[320*200],types[28*22];
static AmigaImage image;
static int32_t desired_w=1280,desired_h=764;
static uint16_t args[12];
static int unit_draws,last_x,last_y;
static uint16_t active_hwnd=1;
uint16_t native_camera_active(void){return active_hwnd;}
static int known_map_making,test_level;   /* MODERN-49: the human's advance 8 (the world-bounded view; PA_g_civKnownAdvances 0x12D83F0E + 10 * human 1), pmap_level() */
uint16_t native_camera_rd16(vptr_t p,int *ok){if(ok)*ok=1;if(p==(vptr_t)(0x12D83F0Eu+10u))return known_map_making?256u:0u;return p>=0x90000000u&&p<0x90000018u?args[(p-0x90000000u)/2]:0;}
uint32_t w16q_arg32(const ObsProbe *p,unsigned i){(void)p;(void)i;return 0;}
uint32_t w16q_read(vptr_t p,void *dst,uint32_t n){(void)p;memset(dst,0,n);return n;}
int present_amiga_game_size(int32_t *w,int32_t *h){*w=desired_w;*h=desired_h;return 1;}
int present_view_point(int32_t x,int32_t y,int32_t *ox,int32_t *oy){*ox=x;*oy=y;return 1;}
int pmap_level(void){return test_level;}
const PmapSrc *pmap_src_current(void){return &source;}
const AmigaImage *pamiga_assets_image(const PamigaAssets *a,const char *n){(void)a;(void)n;return &image;}
static const uint8_t *read_unit(const PmapSrc *s,int civ,int u){(void)s;return civ==1&&u==0?record:zero_record;}
static const uint8_t *read_city(const PmapSrc *s,int i){(void)s;(void)i;return zero_record;}
static uint8_t read_vis(const PmapSrc *s,int32_t i){(void)s;(void)i;return 255;}
static const char *read_name(const PmapSrc *s,int i){(void)s;(void)i;return "Fixture";}
int mw_terrain(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return 0;}
int mw_known(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return 0;}
int mw_city_at(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return -1;}
int mw_top_unit(const PmapSrc *s,int x,int y,int *civ){(void)s;*civ=1;return x==record[1]&&y==record[2]?0:-1;}
int pamiga_map_art_init(PamigaMapArt *a,const PamigaAssets *assets){memset(a,0,sizeof *a);a->assets=assets;a->terrain=a->sprites=a->background=a->palette=&image;return 1;}
void pamiga_map_tile(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int wx,int wy,int16_t x,int16_t y){(void)a;(void)s;(void)wx;(void)wy;pamiga_canvas_fill(c,x,y,16,16,2);}
void pamiga_map_unit(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int civ,int u,int16_t x,int16_t y){(void)a;(void)s;(void)civ;(void)u;unit_draws++;last_x=x;last_y=y;pamiga_canvas_fill(c,x,y,16,16,13);}
void pamiga_map_unit_record(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int civ,const uint8_t r[12],int16_t x,int16_t y){(void)a;(void)c;(void)s;(void)civ;(void)r;(void)x;(void)y;}
void pamiga_map_label(const PamigaMapArt *a,PamigaCanvas *c,const char *n,int16_t x,int16_t y){(void)a;(void)c;(void)n;(void)x;(void)y;}
void native_overlay_bridge_set(PamigaCanvas *c,int v){(void)c;(void)v;}
int pamiga_input_local(int v,const HostEvent *e,HostEvent *local){(void)v;*local=*e;return 1;}
static void probe(unsigned id,int phase){ObsProbe p;memset(&p,0,sizeof p);p.id=(uint16_t)id;p.phase=(uint8_t)phase;p.arg_base=0x90000000u;p.t_us=1000000;pamiga_play_probe(&p);}
static void selection(void){args[0]=1;args[1]=0;probe(OBS_P_DrawUnitInfoPanel,OBS_ENTER);probe(OBS_P_DrawUnitInfoPanel,OBS_EXIT);}
static void visible(PamigaPlay *p,const char *why){unit_draws=0;CHECK(pamiga_play_draw(p,1300000),"actual full gameplay draw succeeds");CHECK(unit_draws>0,why);if(!(unit_draws>0&&last_x>=80&&last_y>=8&&last_x+16<=p->canvas.width&&last_y+16<=p->canvas.height))printf("CAMERA %s camera=%d,%d drawn=%d,%d count=%d extent=%d,%d\n",why,p->camera_x,p->camera_y,last_x,last_y,unit_draws,p->canvas.width,p->canvas.height);CHECK(unit_draws>0&&last_x>=80&&last_y>=8&&last_x+16<=p->canvas.width&&last_y+16<=p->canvas.height,"selected unit whole cell lies inside published gameplay viewport");}
static void fresh(PamigaPlay *p,int x,int y,int w,int h){desired_w=w;desired_h=h;tracking=0;view=(PmapView){0};view.hwnd=1;view.gen=1;view.cw=512;view.ch=320;source.gen=1;record[1]=(uint8_t)x;record[2]=(uint8_t)y;pamiga_play_reset();CHECK(pamiga_play_init(p,(PamigaAssets *)&asset_fixture),"actual play initialization succeeds");}
int main(void){PamigaPlay p;int cx,cy;
 font.height=8;image.width=320;image.height=200;image.pixels=picture;memcpy(image.rgb,rgb,sizeof rgb);
 source.human=1;source.reveal=1;source.viewer_mask=2;source.unit=read_unit;source.city=read_city;source.vis=read_vis;source.name=read_name;source.unit_types=types;
 fresh(&p,47,49,1280,764);args[0]=1;args[1]=0;probe(OBS_P_DrawUnitInfoPanel,OBS_ENTER);CHECK(pamiga_play_draw(&p,1300000)&&p.active_unit==-1,"incomplete unit panel cannot publish a camera selection");probe(OBS_P_DrawUnitInfoPanel,OBS_EXIT);visible(&p,"completed initial DrawUnitInfoPanel frames settler before Blink");
 args[0]=1;args[1]=0;probe(OBS_P_BlinkActiveUnitUntilInput,OBS_ENTER);visible(&p,"Blink phase1 renders selected settler");cx=p.camera_x;cy=p.camera_y;
 view.gen++;visible(&p,"same core origin and size publication retains visible selection");CHECK(p.camera_x==cx&&p.camera_y==cy,"generation-only publication preserves native camera");
 p.camera_x=0;p.camera_y=0;cx=0;cy=0;source.gen++;(void)pamiga_play_draw(&p,1300000);CHECK(p.camera_x==cx&&p.camera_y==cy,"source-only refresh preserves manual pan for unchanged selected unit");
 active_hwnd=2;CHECK(!pamiga_play_draw(&p,1300000)&&!p.valid,"foreign modal window refuses gameplay publication and invalidates render cache");active_hwnd=1;source.gen++;(void)pamiga_play_draw(&p,1300000);CHECK(p.camera_x==cx&&p.camera_y==cy,"unrelated modal invalidation and return preserves manual pan");
 view.xv+=256;view.gen++;(void)pamiga_play_draw(&p,1300000);CHECK(p.camera_x==944,"actual core horizontal pan rebases camera without forcing same selected unit");
 desired_w=600;desired_h=400;visible(&p,"viewport resize rechecks selected unit whole-cell visibility");pamiga_play_free(&p);
 fresh(&p,0,0,600,400);selection();visible(&p,"north pole and longitude wrap retain full cell");pamiga_play_free(&p);
 fresh(&p,79,49,600,400);selection();visible(&p,"south pole and wrapped east edge retain full cell");pamiga_play_free(&p);
 fresh(&p,79,49,320,200);selection();visible(&p,"minimum native viewport frames initial selection");pamiga_play_free(&p);
 /* MODERN-49: zoomed in (+2) under a taller world-bounded core view, the game's view requests reach both poles */
 known_map_making=1;test_level=2;fresh(&p,0,0,600,400);view.xv=0;view.yv=50;view.cw=2400;view.ch=1500;view.gen=2;
 (void)pamiga_play_draw(&p,1300000);CHECK(p.camera_y==(50+750)/2-196/2,"first zoomed frame keeps the core view's centre");
 view.yv=0;view.req=1;view.req_col=40;view.req_row=0;view.gen++;(void)pamiga_play_draw(&p,1300000);
 CHECK(p.camera_y==0,"request on row 0 shows the north pole although the core's clamped centre lies at row 23");
 view.yv=100;view.req=2;view.req_row=49;view.gen++;(void)pamiga_play_draw(&p,1300000);
 CHECK(p.camera_y==800-196,"request on row 49 shows the south pole");
 view.req=3;view.req_row=20;view.req_col=10;view.gen++;(void)pamiga_play_draw(&p,1300000);
 CHECK(p.camera_y==16*20+8-98&&p.camera_x==16*10+8-130,"request on an unmoved core view centres on its square");
 view.yv=60;view.gen++;(void)pamiga_play_draw(&p,1300000);
 CHECK(p.camera_y==(60+750)/2-98,"a core pan without a new request still follows the core's centre");
 view.req=4;view.req_row=-3;view.gen++;(void)pamiga_play_draw(&p,1300000);CHECK(p.camera_y==0,"request beyond a pole stays inside the bounded world");
 pamiga_play_free(&p);
 known_map_making=0;fresh(&p,0,0,600,400);view.yv=50;view.cw=2400;view.ch=1500;view.gen=2;(void)pamiga_play_draw(&p,1300000);
 view.req=1;view.req_col=40;view.req_row=0;view.gen++;(void)pamiga_play_draw(&p,1300000);
 CHECK(p.camera_y==8-98,"without advance 8 the request centres row 0 (black rows beyond the pole, as the core)");
 pamiga_play_free(&p);
 test_level=0;fresh(&p,0,0,600,400);view.yv=50;view.cw=2400;view.ch=1500;view.gen=2;(void)pamiga_play_draw(&p,1300000);cy=p.camera_y;
 view.req=7;view.req_col=40;view.req_row=0;view.gen++;(void)pamiga_play_draw(&p,1300000);
 CHECK(p.camera_y==cy,"at the default level the camera keeps following the core view (no request centring)");
 pamiga_play_free(&p);
 printf("native_camera %s: %d checks, %d failures\n",
#ifdef TEST_ATARI
 "Atari",
#else
 "Amiga",
#endif
 checks,failures);return failures?1:0;}
