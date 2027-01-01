/* Complete actual play + modal + popup + input translation units. No game/UI. */
#define TEST_HANDOFF 1
#include "test_native_submenu.c"
static PamigaPlay live_play;
static PamigaModal live_modal;
static PamigaCanvas clean_parent;
static PmapView map_view;
static PamigaFlow flow;
static PamigaMenu startup_menu;
static const PamigaMenu *menu_source;
PamigaPlay *pamiga_play(void){return &live_play;}
PamigaModal *pamiga_modal(void){return &live_modal;}
const PamigaFlow *pamiga_flow(void){return &flow;}
const PamigaMenu *pamiga_menu(void){return menu_source;}
int pamiga_selected(void){return 0;}
void pamiga_select(int i){(void)i;}
void pamiga_skip(void){}
const PmapView *pmap_view_current(void){return &map_view;}
const PmapSrc *pmap_src_current(void){return NULL;}
int pmap_level(void){return 0;}
int pmap_filter_ring(const HostEvent *e,HostEvent *out,int max){(void)e;(void)out;(void)max;return 0;}
int present_amiga_game_size(int32_t *w,int32_t *h){*w=600;*h=400;return 1;}
int present_view_point(int32_t x,int32_t y,int32_t *ox,int32_t *oy){*ox=x;*oy=y;return 1;}
int mw_terrain(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return 0;}
int mw_known(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return 0;}
int mw_city_at(const PmapSrc *s,int x,int y){(void)s;(void)x;(void)y;return -1;}
int mw_top_unit(const PmapSrc *s,int x,int y,int *civ){(void)s;(void)x;(void)y;*civ=0;return -1;}
void pamiga_map_tile(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int wx,int wy,int16_t x,int16_t y){(void)a;(void)c;(void)s;(void)wx;(void)wy;(void)x;(void)y;}
void pamiga_map_unit(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int civ,int u,int16_t x,int16_t y){(void)a;(void)c;(void)s;(void)civ;(void)u;(void)x;(void)y;}
void pamiga_map_label(const PamigaMapArt *a,PamigaCanvas *c,const char *n,int16_t x,int16_t y){(void)a;(void)c;(void)n;(void)x;(void)y;}
#define OTHER_OWNER(name,type) type *pamiga_##name(void){return NULL;} int pamiga_##name##_owned(const HostEvent *e){(void)e;return 0;} int pamiga_##name##_filter(type *p,const HostEvent *e,HostEvent *o,int n){(void)p;(void)e;(void)o;(void)n;return 0;}
OTHER_OWNER(world,PamigaWorld)
OTHER_OWNER(ending,PamigaEnding)
OTHER_OWNER(diplomacy,PamigaDiplomacy)
OTHER_OWNER(palace,PamigaPalace)
OTHER_OWNER(space,PamigaSpace)
OTHER_OWNER(reports,PamigaReports)
OTHER_OWNER(pedia,PamigaPedia)
OTHER_OWNER(production,PamigaProduction)
OTHER_OWNER(dialog,PamigaDialog)
OTHER_OWNER(city,PamigaCity)
#define OTHER_RELEASE(name,type) int pamiga_##name##_release(type *p,HostEvent *o,int n){(void)p;(void)o;(void)n;return 0;}
OTHER_RELEASE(world,PamigaWorld)
OTHER_RELEASE(ending,PamigaEnding)
OTHER_RELEASE(diplomacy,PamigaDiplomacy)
OTHER_RELEASE(palace,PamigaPalace)
OTHER_RELEASE(reports,PamigaReports)
OTHER_RELEASE(pedia,PamigaPedia)
OTHER_RELEASE(production,PamigaProduction)
OTHER_RELEASE(dialog,PamigaDialog)
int pamiga_city_release(HostEvent *o,int n){(void)o;(void)n;return 0;}
int pamiga_aerial_release(HostEvent *o,int n){(void)o;(void)n;return 0;}
int pamiga_aerial_owned(const HostEvent *e){(void)e;return 0;}
int pamiga_aerial_filter(const HostEvent *e,HostEvent *o,int n){(void)e;(void)o;(void)n;return 0;}
static void track(int start){ObsEvent e;memset(&e,0,sizeof e);e.type=OBS_MENU_TRACK;e.hwnd=1;e.u.menu.item=(int16_t)start;pamiga_play_event(&e);pamiga_modal_event(&e);}
static void current(int v){shown_view=v;native_overlay_bridge_set(v==PAMIGA_VIEW_PLAY?&live_play.canvas:(PamigaCanvas *)pamiga_modal_canvas(&live_modal),v);}
static HostEvent mouse(int type,int x,int y){HostEvent e;memset(&e,0,sizeof e);e.type=(uint16_t)type;e.frame=PI_FRAME_AMIGA;e.x=(int16_t)x;e.y=(int16_t)y;e.buttons=(uint16_t)(type==HOST_EV_LBUTTONUP?0:1);return e;}
static void reset_case(void){setup(&live_modal,0,0);pamiga_play_reset();pamiga_input_reset();menu_source=NULL;memset(&flow,0,sizeof flow);map_view=(PmapView){0};map_view.hwnd=1;map_view.gen=1;map_view.cw=512;map_view.ch=320;live_play.valid=1;live_play.art.assets=(PamigaAssets *)&fixture;live_play.art.background=&atlas;live_play.camera_x=live_play.camera_y=live_play.zoom=0;live_modal.popup_parent=&clean_parent;live_modal.map_popup_owned=1;current(PAMIGA_VIEW_PLAY);}
static void queue_startup(void){HostEvent e,out[4];reset_case();(void)pamiga_menu_build(&startup_menu,&font,(const uint8_t *)" Start\n",7,16,8);menu_source=&startup_menu;shown_view=PAMIGA_VIEW_TITLE;flow.scene=PAMIGA_CORE_TITLE;flow.menu_ready=1;flow.menu_kind=PAMIGA_MENU_TITLE;flow.menu_items=1;flow.menu_dialog=1;flow.menu_item[0]=2;flow.menu_polls=1;flow.menu_selection=0;wnd[2].hwnd=2;wnd[2].parent=1;wnd[2].id=200;wnd[2].shown=wnd[2].enabled=1;strcpy(wnd[2].cls,"BUTTON");wnd[2].cr=wnd[2].wr=(W16Rect){40,40,100,60};wnd[3]=wnd[2];wnd[3].hwnd=3;wnd[3].id=101;wnd[3].cr=wnd[3].wr=(W16Rect){120,40,180,60};memset(&e,0,sizeof e);e.type=HOST_EV_KEYDOWN;e.frame=PI_FRAME_AMIGA;e.vk=13;CHECK(!pamiga_input_filter(&e,out,4),"startup selection queues through actual input filter");}
static void hidden_startup(void){HostEvent out[4];queue_startup();shown_profile=0;CHECK(!pamiga_input_release(out,4),"hidden startup profile cannot emit queued option click");shown_profile=PRESENT_PROFILE_AMIGA;CHECK(!pamiga_input_release(out,4),"restoring profile does not revive canceled startup selection");queue_startup();CHECK(pamiga_input_release(out,4)==3,"visible startup option still emits actual paired click");flow.menu_polls++;shown_profile=0;CHECK(!pamiga_input_release(out,4),"hidden startup profile cannot emit queued confirmation click");shown_profile=PRESENT_PROFILE_AMIGA;CHECK(!pamiga_input_release(out,4),"restoring profile does not revive canceled startup confirmation");menu_source=NULL;}
static void unready_briefing(void){HostEvent e,out[4];reset_case();shown_view=PAMIGA_VIEW_BRIEFING;flow.scene=PAMIGA_CORE_PLAY;flow.brief_ready=0;e=mouse(HOST_EV_MOUSEMOVE,20,20);e.type=HOST_EV_KEYDOWN;e.vk=13;CHECK(!pamiga_input_filter(&e,out,4),"retained not-ready briefing cannot emit keyboard acknowledgment");e=mouse(HOST_EV_LBUTTONDOWN,20,20);CHECK(!pamiga_input_filter(&e,out,4),"retained not-ready briefing cannot emit mouse acknowledgment");CHECK(!pamiga_input_release(out,4),"not-ready briefing leaves no delayed acknowledgment");reset_case();shown_view=PAMIGA_VIEW_BRIEFING;flow.brief_ready=1;e=mouse(HOST_EV_MOUSEMOVE,20,20);e.type=HOST_EV_KEYDOWN;e.vk=13;CHECK(pamiga_input_filter(&e,out,4)==2,"ready briefing keeps ordinary paired acknowledgment");}
static void begin_play_hold(void){HostEvent e,out[4];reset_case();e=mouse(HOST_EV_LBUTTONDOWN,9,2);CHECK(pamiga_input_filter(&e,out,4)==2,"actual input opens native File with physical down");tracking_depth(2);track(1);CHECK(pamiga_modal_draw(&live_modal),"actual nested modal page becomes ready");current(PAMIGA_VIEW_MODAL);}
static void positive_cases(void){HostEvent e,out[4];W16qMenuItem item;int n,x=-1,y=-1;
 begin_play_hold();(void)native_submenu_locate(&live_modal,201,0,&x,&y);e=mouse(HOST_EV_MOUSEMOVE,x,y);(void)w16q_menu_item(201,0,&item);n=pamiga_input_filter(&e,out,4);CHECK(n==1&&out[0].x==(item.rect.l+item.rect.r)/2&&out[0].y==(item.rect.t+item.rect.b)/2,"held PLAY opening move maps through current MODAL child");CHECK(pamiga_play_owned(&e),"PLAY keeps physical ownership during cross-view move");e.type=HOST_EV_LBUTTONUP;e.buttons=0;n=pamiga_input_filter(&e,out,4);CHECK(n==1&&out[0].x==(item.rect.l+item.rect.r)/2&&out[0].y==(item.rect.t+item.rect.b)/2,"held PLAY release maps through current MODAL child");CHECK(!pamiga_play_owned(&e),"PLAY physical ownership clears on cross-view up");
 reset_case();tracking_depth(2);track(1);CHECK(pamiga_modal_draw(&live_modal),"reverse handoff nested page becomes ready");current(PAMIGA_VIEW_MODAL);(void)native_submenu_locate(&live_modal,201,0,&x,&y);e=mouse(HOST_EV_LBUTTONDOWN,x,y);CHECK(pamiga_input_filter(&e,out,4)==1,"MODAL child physical down reaches core");tracking_depth(1);(void)pamiga_modal_draw(&live_modal);current(PAMIGA_VIEW_PLAY);e=mouse(HOST_EV_MOUSEMOVE,24,13);(void)w16q_menu_item(200,0,&item);n=pamiga_input_filter(&e,out,4);CHECK(n==1&&out[0].x==(item.rect.l+item.rect.r)/2&&out[0].y==(item.rect.t+item.rect.b)/2,"held MODAL child move maps through restored PLAY root");CHECK(pamiga_modal_owned(&e),"MODAL keeps physical ownership during return move");e.type=HOST_EV_LBUTTONUP;e.buttons=0;n=pamiga_input_filter(&e,out,4);CHECK(n==1&&out[0].x==(item.rect.l+item.rect.r)/2&&out[0].y==(item.rect.t+item.rect.b)/2,"held MODAL child release maps through restored PLAY root");CHECK(!pamiga_modal_owned(&e),"MODAL physical ownership clears on cross-view up");}
static void negative_cases(void){HostEvent e,out[4];int n,i;for(i=0;i<4;i++){begin_play_hold();e=mouse(HOST_EV_LBUTTONUP,69,21);if(i==0)e.ch=PI_CH_CAPTURE_LOST;if(i==1){popup.hwnd=2;active_window=2;}if(i==2){popup_open=0;track(0);tracking_depth(2);track(1);(void)pamiga_modal_draw(&live_modal);}if(i==3)shown_profile=0;n=pamiga_input_filter(&e,out,4);CHECK(n==1&&out[0].x==-1&&out[0].y==-1,"capture loss, foreign HWND, reopened serial and foreign profile cannot cross sessions");CHECK(!pamiga_play_owned(&e),"rejected cross-session release still clears original owner");}
 reset_case();e=mouse(HOST_EV_LBUTTONDOWN,200,100);n=pamiga_input_filter(&e,out,4);CHECK(n==2,"ordinary map gesture fixture owns delivered down");if(n==2){tracking_depth(2);track(1);(void)pamiga_modal_draw(&live_modal);current(PAMIGA_VIEW_MODAL);e=mouse(HOST_EV_LBUTTONUP,69,21);n=pamiga_input_filter(&e,out,4);CHECK(n==1&&out[0].x==-1&&out[0].y==-1&&!pamiga_play_owned(&e),"ordinary non-menu map gesture retains foreign-view cancellation and clears original owner");}}
int main(void){atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,7,64000);font.height=8;run_case(320,200);CHECK(pamiga_modal_init(&live_modal,(PamigaAssets *)&fixture)&&pamiga_canvas_init(&live_play.canvas,600,400)&&pamiga_canvas_init(&clean_parent,600,400),"handoff owners and clean expanded parent initialize");pamiga_canvas_fill(&clean_parent,0,0,600,400,6);positive_cases();negative_cases();hidden_startup();unready_briefing();pamiga_modal_free(&live_modal);pamiga_canvas_free(&live_play.canvas);pamiga_canvas_free(&clean_parent);printf("native_menu_handoff %s: %d checks, %d failures\n",
#ifdef TEST_ATARI
 "Atari",
#else
 "Amiga",
#endif
 checks,failures);host_free(atlas.pixels);return failures?1:0;}
