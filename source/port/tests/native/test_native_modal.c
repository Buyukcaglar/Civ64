/* Focused public-API modal integration regression. No game, original data,
 * emulated execution or UI: deterministic query/font fixtures surround the
 * real modal, canvas, menu and transition implementations. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TEST_ATARI
#include "patari_namespace.h"
#endif
#include "observe.h"
#include "w16_obs.h"
#include "input.h"
#include "pamiga_modal.h"
#include "pamiga_profile.h"
#include "pamiga_popup.h"

static W16qWnd wnd[8];
static W16qEdit edit;
static W16qMenu popup;
static unsigned active_window=1;
static int popup_open,failures,checks,last_edit_index=-1;
static int shown_profile=PRESENT_PROFILE_AMIGA,shown_view=PAMIGA_VIEW_MODAL;
static unsigned edit_handle=2,edit_point_max=255,offscreen_requests;
static uint64_t now_us=1000000;
static AmigaImage atlas;
static AmigaFont font;
static uint8_t fixture;
static unsigned allocation_calls;
static uint64_t allocation_bytes;
#ifdef TEST_OVERLAY_STAGE
#define QUERY_BASE 0x90000000u
void native_overlay_bridge_set(PamigaCanvas *canvas,int view);
static uint8_t query_memory[1024];
static uint16_t query_args[8];
static int query_on;
static int selected_map_title;
#endif
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
void *host_alloc(size_t n){void *p=calloc(1,n?n:1);allocation_calls++;allocation_bytes+=n;if(!p)exit(3);return p;}
void host_free(void *p){free(p);}
int present_profile_visible(void){return shown_profile;}
int present_windowless(void){return 0;}
const uint8_t *w16q_screen(int32_t *w,int32_t *h){static uint8_t screen;*w=640;*h=400;return &screen;}
uint16_t w16q_desktop(void){return 0;}
int pamiga_view(void){return shown_view;}
#ifndef TEST_REAL_ASSETS
const uint8_t *patari_fixed_palette(void){return atlas.rgb;}
int amiga_font_glyph(const AmigaFont *f,unsigned code,AmigaGlyph *g)
{(void)f;if(code<32||code>126)return 0;memset(g,0,sizeof *g);g->width=code==32?1:3;g->advance=4;return 1;}
int amiga_font_pixel(const AmigaFont *f,const AmigaGlyph *g,unsigned x,unsigned y)
{(void)f;(void)g;return x<3&&y<5;}
const AmigaFont *pamiga_assets_font(const PamigaAssets *a,unsigned i){(void)a;return i>=1&&i<=9?&font:NULL;}
const AmigaImage *pamiga_assets_image(const PamigaAssets *a,const char *s){(void)a;(void)s;return &atlas;}
const uint8_t *pamiga_assets_hunk(const PamigaAssets *a,unsigned i,uint32_t *n){static uint8_t empty[10512];(void)a;(void)i;*n=sizeof empty;return empty;}
const uint8_t *pamiga_assets_string(const PamigaAssets *a,unsigned b,uint32_t o,uint32_t *n)
#ifdef TEST_REAL_POPUP
;
#else
{static const uint8_t prompt[]="City Name...";(void)a;(void)b;(void)o;*n=sizeof prompt-1;return prompt;}
#endif
const uint8_t *pamiga_assets_text(const PamigaAssets *a,const char *s,uint32_t *n){(void)a;(void)s;*n=0;return NULL;}
#endif
int pamiga_map_art_init(PamigaMapArt *a,const PamigaAssets *s)
{memset(a,0,sizeof *a);a->assets=s;a->background=a->sprites=a->terrain=a->palette=&atlas;return 1;}
void pamiga_map_unit_record(const PamigaMapArt *a,PamigaCanvas *c,const PmapSrc *s,int civ,const uint8_t r[12],int16_t x,int16_t y)
{(void)a;(void)c;(void)s;(void)civ;(void)r;(void)x;(void)y;}
const PmapSrc *pmap_src_live(void){return NULL;}
#ifndef TEST_REAL_POPUP
int pamiga_popup_root(PamigaPopup *p,const PamigaAssets *a,const W16qMenu *m){(void)p;(void)a;(void)m;return -1;}
void pamiga_popup_draw(const PamigaPopup *p,PamigaCanvas *c,const AmigaImage *t){(void)p;(void)c;(void)t;}
int pamiga_popup_neutral(const W16qMenu *m,int level,int16_t *x,int16_t *y){if(level<1||level>m->depth||m->lv[level].frame.r<=m->lv[level].frame.l)return 0;*x=m->lv[level].frame.l;*y=m->lv[level].frame.t;return 1;}
int pamiga_bar_hit(const PamigaAssets *a,int x){(void)a;(void)x;return -1;}
int pamiga_bar_origin(int i){return 20*i;}
int pamiga_bar_width(const PamigaAssets *a,int i){(void)a;(void)i;return 24;}
const char *pamiga_bar_name(int i){return i==0?"File":"Other";}
int pamiga_bar_selected(const W16qMenu *m,W16qMenuItem *i){(void)m;
#ifdef TEST_OVERLAY_STAGE
if(selected_map_title){memset(i,0,sizeof *i);strcpy(i->text,"File");return 1;}
#endif
(void)i;return 0;}
#endif
uint64_t w16q_now_us(void){return now_us;}
uint8_t w16q_rd8(vptr_t p,int *ok){if(ok)*ok=1;
#ifdef TEST_OVERLAY_STAGE
if(query_on&&p>=QUERY_BASE&&p<QUERY_BASE+sizeof query_memory)return query_memory[p-QUERY_BASE];
#endif
(void)p;return 0;}
uint16_t w16q_rd16(vptr_t p,int *ok){if(ok)*ok=1;
#ifdef TEST_OVERLAY_STAGE
if(query_on){if(p==0x14180006u)return 65535u;return (uint16_t)(w16q_rd8(p,ok)+256u*w16q_rd8(p+1,ok));}
#endif
(void)p;return 0;}
uint32_t w16q_rd32(vptr_t p,int *ok){(void)p;if(ok)*ok=1;return 0;}
uint32_t w16q_read(vptr_t p,void *d,uint32_t n){(void)p;memset(d,0,n);return n;}
int16_t w16q_arg16(const ObsProbe *p,unsigned i){(void)p;
#ifdef TEST_OVERLAY_STAGE
if(query_on&&i<8)return (int16_t)query_args[i];
#endif
(void)i;return 0;}
uint32_t w16q_arg32(const ObsProbe *p,unsigned i){return (uint16_t)w16q_arg16(p,i)|((uint32_t)(uint16_t)w16q_arg16(p,i+1)<<16);}
uint16_t w16q_ret_ax(void){return 0;}
uint16_t w16q_active(void){return (uint16_t)active_window;}
uint16_t w16q_focus(void){return edit.focus?(uint16_t)edit_handle:1;}
int w16q_wnd(uint16_t h,W16qWnd *w){if(h>=8||!wnd[h].hwnd)return 0;*w=wnd[h];return 1;}
uint16_t w16q_wnd_first(uint16_t h){unsigned i;for(i=2;i<8;i++)if(wnd[i].hwnd&&wnd[i].parent==h)return (uint16_t)i;return 0;}
uint16_t w16q_wnd_next(uint16_t h){unsigned i;for(i=h+1;i<8;i++)if(wnd[i].hwnd&&wnd[i].parent==wnd[h].parent)return (uint16_t)i;return 0;}
int w16q_wnd_vis(uint16_t h,W16qRgn *r){if(h>=8||!wnd[h].hwnd)return -1;memset(r,0,sizeof *r);r->n=1;r->r[0]=wnd[h].wr;return 0;}
int w16q_wnd_client_vis(uint16_t h,int32_t *x,int32_t *y,W16qRgn *r)
{if(w16q_wnd_vis(h,r))return -1;*x=wnd[h].cr.l;*y=wnd[h].cr.t;r->r[0]=wnd[h].cr;return 0;}
int w16q_btn(uint16_t h,W16qBtn *b){if(h>=8||strcmp(wnd[h].cls,"BUTTON"))return 0;memset(b,0,sizeof *b);return 1;}
int w16q_edit(uint16_t h,W16qEdit *e){if(h!=edit_handle||!wnd[h].hwnd)return 0;*e=edit;return 1;}
int w16q_edit_point(uint16_t h,uint16_t index,int16_t *x,int16_t *y)
{if(h!=edit_handle||index>edit.len)return 0;if(index>edit_point_max){offscreen_requests++;return 0;}last_edit_index=index;*x=(int16_t)(2+5*index);*y=8;return 1;}
int w16q_lb_count(uint16_t h){(void)h;return -1;}
int w16q_lb_sel(uint16_t h){(void)h;return -1;}
int w16q_lb_top(uint16_t h){(void)h;return 0;}
int w16q_lb_item(uint16_t h,int i,char *b,int n){(void)h;(void)i;(void)b;(void)n;return -1;}
int w16q_msgbox(uint16_t h,W16qMsgBox *b){(void)h;(void)b;return 0;}
int w16q_menu_state(W16qMenu *m){int level;if(!popup_open)return 0;*m=popup;for(level=1;level<=m->depth;level++)if(m->lv[level].frame.r<=m->lv[level].frame.l){int i;W16Rect r={32767,32767,-32768,-32768};for(i=0;i<m->lv[level].n;i++){W16qMenuItem it;if(w16q_menu_item(m->lv[level].hmenu,i,&it)&&it.has_rect){if(it.rect.l<r.l)r.l=it.rect.l;if(it.rect.t<r.t)r.t=it.rect.t;if(it.rect.r>r.r)r.r=it.rect.r;if(it.rect.b>r.b)r.b=it.rect.b;}}if(r.r>r.l)m->lv[level].frame=(W16Rect){(int16_t)(r.l-1),(int16_t)(r.t-1),(int16_t)(r.r+1),(int16_t)(r.b+1)};}return 1;}
int w16q_menu_item(uint16_t m,int i,W16qMenuItem *o)
#ifdef TEST_REAL_POPUP
;
#else
{if(i)return 0;memset(o,0,sizeof *o);strcpy(o->text,"Continue");o->id=101;o->has_rect=1;o->rect=(W16Rect){(int16_t)(m==8?110:10),10,(int16_t)(m==8?190:90),20};return 1;}
#endif

static void register_dialog(unsigned tmpl)
{ObsEvent e;memset(&e,0,sizeof e);e.type=OBS_DLG_CREATE;e.hwnd=1;e.u.create.tmpl=(uint16_t)tmpl;pamiga_modal_event(&e);
 if(tmpl==137&&wnd[edit_handle].hwnd){wnd[edit_handle].id=103;e.type=OBS_EDIT;e.hwnd=(uint16_t)edit_handle;e.u.edit.what=OBS_EDIT_SEL;pamiga_modal_event(&e);}}
static void setup(PamigaModal *m,unsigned tmpl,int with_edit)
{
    memset(wnd,0,sizeof wnd);memset(&edit,0,sizeof edit);popup_open=0;last_edit_index=-1;
    edit_handle=2;edit_point_max=255;offscreen_requests=0;shown_profile=PRESENT_PROFILE_AMIGA;shown_view=PAMIGA_VIEW_MODAL;
#ifdef TEST_OVERLAY_STAGE
    query_on=selected_map_title=0;memset(query_memory,0,sizeof query_memory);memset(query_args,0,sizeof query_args);
#endif
    pamiga_modal_reset();wnd[1].hwnd=1;wnd[1].shown=wnd[1].enabled=1;
    strcpy(wnd[1].cls,"#32770");strcpy(wnd[1].text,"Build City");
    wnd[1].wr=wnd[1].cr=(W16Rect){0,0,512,320};active_window=1;
    if(with_edit){wnd[2].hwnd=2;wnd[2].parent=1;wnd[2].id=100;wnd[2].shown=wnd[2].enabled=1;
        strcpy(wnd[2].cls,"EDIT");wnd[2].wr=wnd[2].cr=(W16Rect){100,100,300,116};
        strcpy(edit.text,"ROME");edit.len=edit.caret=4;edit.limit=31;edit.focus=1;
        wnd[3].hwnd=3;wnd[3].parent=1;wnd[3].id=102;wnd[3].shown=wnd[3].enabled=1;
        strcpy(wnd[3].cls,"BUTTON");strcpy(wnd[3].text,"Cancel");wnd[3].wr=wnd[3].cr=(W16Rect){350,250,430,270};}
    pamiga_canvas_fill(&m->base,0,0,320,200,6);
    if(tmpl)register_dialog(tmpl);
}
#ifndef TEST_BEFORE
static void open_name(PamigaModal *m,const PamigaCanvas *background,int long_name)
{
    ObsProbe p;setup(m,0,1);
    if(long_name){memset(edit.text,'W',31);edit.text[31]=0;edit.len=edit.caret=edit.anchor=31;}
    memset(&p,0,sizeof p);p.id=OBS_P_PromptCityName;p.phase=OBS_ENTER;p.t_us=now_us;
    pamiga_modal_probe(m,&p,background);register_dialog(137);CHECK(pamiga_modal_draw(m),"focused name fixture opens");
}
static int start_seek(PamigaModal *m,const PamigaCanvas *background,int target,HostEvent out[4])
{
    HostEvent in;int n;open_name(m,background,1);edit_point_max=4;
    memset(&in,0,sizeof in);in.type=HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;in.x=(int16_t)(target==31?190:119);in.y=99;
    n=pamiga_modal_filter(m,&in,out,4);
    CHECK(n==3&&offscreen_requests==1&&last_edit_index==0&&out[0].x==102,"offscreen byte first queues real visible byte-zero click");
    return n;
}
/* A tiny event consumer, deliberately separate from the tested observer:
 * query state changes only when emitted events are explicitly delivered. */
static void deliver_zero_click(void){edit.focus=1;edit.caret=edit.anchor=0;}
static void deliver_pair(const HostEvent out[4])
{
    if(out[0].vk==39&&edit.caret<edit.len)edit.caret++;
    if(out[0].vk==37&&edit.caret)edit.caret--;
    edit.anchor=edit.caret;
}
static void finish_seek(PamigaModal *m,unsigned target)
{
    HostEvent out[4];int n,steps=0;
    for(;steps<40;steps++){
        now_us+=2000;n=pamiga_modal_release(m,out,4);if(!n)break;
        CHECK(n==2&&out[0].type==HOST_EV_KEYDOWN&&out[1].type==HOST_EV_KEYUP&&
              out[0].vk==out[1].vk&&(out[0].vk==37||out[0].vk==39),"seek emits ordinary paired Left/Right keys");
        if(n!=2)break;deliver_pair(out);
    }
    CHECK(edit.caret==target&&steps<40,"seek stops at observed raw-byte target");
    now_us+=2000;CHECK(pamiga_modal_release(m,out,4)==0,"completed seek emits no extra keys");
}
static void final_cases(PamigaModal *m,PamigaCanvas *background,PamigaCanvas *full)
{
    ObsProbe p;ObsEvent event;HostEvent in,out[4],first[4];PamigaCanvas *c;int n,i;
    static const int cancel_types[]={HOST_EV_KEYDOWN,HOST_EV_CHAR,HOST_EV_LBUTTONDOWN,HOST_EV_RBUTTONDOWN,HOST_EV_KEYUP};
    memset(&p,0,sizeof p);p.id=OBS_P_IsKeyPending;p.phase=OBS_ENTER;
    pamiga_canvas_fill(background,0,0,320,200,9);
    setup(m,148,0);pamiga_modal_probe(m,&p,background);CHECK(m->base.pixels[0]==6,"148 polling does not copy discarded base");
    p.id=OBS_P_GR_DialogOpen;pamiga_modal_probe(m,&p,background);CHECK(m->base.pixels[0]==9,"148 dialog-open entry captures base once");
    pamiga_canvas_fill(background,0,0,320,200,10);p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,background);
    CHECK(m->base.pixels[0]==9,"148 dialog-open exit does not recopy base");p.phase=OBS_ENTER;pamiga_canvas_fill(background,0,0,320,200,9);
    setup(m,135,0);m->scene_window=1;p.id=OBS_P_IsKeyPending;
    pamiga_modal_probe(m,&p,background);CHECK(m->base.pixels[0]==6,"owned startup polling skips discarded base copy");
    CHECK(!pamiga_modal_draw(m),"owned startup scene refuses generic raster");
    m->popup_parent=background;popup_open=1;memset(&popup,0,sizeof popup);popup.hwnd=1;popup.depth=1;popup.lv[1].n=1;popup.lv[1].hmenu=7;
    CHECK(pamiga_modal_draw(m),"tracked popup wins above owned startup suppression");
    popup_open=0;CHECK(!pamiga_modal_draw(m),"owned startup resumes after popup closes");
    p.id=OBS_P_GR_DialogOpen;pamiga_modal_probe(m,&p,background);CHECK(m->base.pixels[0]==9,"owned startup dialog-open still captures background");
    pamiga_canvas_fill(background,0,0,320,200,10);p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,background);
    CHECK(m->base.pixels[0]==9,"owned startup dialog-open exit skips base copy");p.phase=OBS_ENTER;pamiga_canvas_fill(background,0,0,320,200,9);
    setup(m,135,0);p.id=OBS_P_IsKeyPending;pamiga_modal_probe(m,&p,background);
    CHECK(m->base.pixels[0]==6,"ordinary probes leave generic fallback unchanged until an owner entry");
    pamiga_canvas_fill(background,0,0,320,200,6);

    open_name(m,background,0);c=pamiga_modal_canvas(m);(void)pamiga_canvas_peek(c);
    CHECK(pamiga_modal_draw(m)&&present_rect_empty(&c->dirty),"stable edit and blink reuse clean naming canvas");
    now_us+=80000;CHECK(pamiga_modal_draw(m)&&!present_rect_empty(&c->dirty),"focused blink transition redraws naming canvas");
    (void)pamiga_canvas_peek(c);CHECK(pamiga_modal_draw(m)&&present_rect_empty(&c->dirty),"repeated blink phase stays clean after peek");
    edit.focus=0;(void)pamiga_modal_draw(m);(void)pamiga_canvas_peek(c);now_us+=80000;
    CHECK(pamiga_modal_draw(m)&&present_rect_empty(&c->dirty),"unfocused name ignores blink-time changes");
    pamiga_canvas_free(&m->name_overlay);open_name(m,full,0);
    {const PresentFrame *shown=pamiga_canvas_peek(pamiga_modal_canvas(m));
     CHECK(m->name_base.pixels&&m->name_base.width==600&&shown&&shown->w==600&&shown->h==400,
           "native naming page retains the complete composed map snapshot");}

    open_name(m,background,0);memset(&in,0,sizeof in);in.type=HOST_EV_KEYDOWN;in.frame=PI_FRAME_AMIGA;in.vk=27;
    CHECK(pamiga_modal_filter(m,&in,out,4)==0&&pamiga_modal_owned(&in),"native Escape is owned and queued instead of forwarded");
    n=pamiga_modal_release(m,out,4);
    CHECK(n==3&&out[0].x==390&&out[0].y==260,"native Escape clicks real visible control102");
    memset(&event,0,sizeof event);event.type=OBS_WND_DESTROY;event.hwnd=1;pamiga_modal_event(&event);
    in.type=HOST_EV_KEYUP;CHECK(pamiga_modal_owned(&in),"Escape release stays owned after its dialog closes");
    CHECK(pamiga_modal_filter(m,&in,out,4)==0&&!pamiga_modal_owned(&in),"Escape physical release remains owned and clears");

    (void)start_seek(m,full,31,out);
    CHECK(edit.caret==31,"old core caret already equals requested offscreen tail");
    now_us+=2000;CHECK(pamiga_modal_release(m,out,4)==0,"seek waits before fallback click is dispatched");
    deliver_zero_click();now_us+=2000;n=pamiga_modal_release(m,first,4);
    CHECK(n==2&&first[0].vk==39,"tail seek survives delayed byte-zero click dispatch");
    now_us+=2000;CHECK(pamiga_modal_release(m,out,4)==0,"seek waits for each emitted pair to be observed");
    if(n==2)deliver_pair(first);finish_seek(m,31);
    (void)start_seek(m,full,14,out);deliver_zero_click();edit.focus=0;
    now_us+=2000;CHECK(pamiga_modal_release(m,out,4)==0,"seek waits for core focus");edit.focus=1;finish_seek(m,14);
    (void)start_seek(m,full,14,out);deliver_zero_click();
    now_us+=2000;n=pamiga_modal_release(m,out,4);if(n==2)deliver_pair(out);
    edit.caret=edit.anchor=20;finish_seek(m,14);

    for(i=0;i<5;i++){
        (void)start_seek(m,full,14,out);deliver_zero_click();
        memset(&in,0,sizeof in);in.type=(uint8_t)cancel_types[i];in.frame=PI_FRAME_AMIGA;in.vk='A';in.ch='A';in.x=220;in.y=180;
        if(i==4){in.vk=16;in.ch=0;}
        (void)pamiga_modal_filter(m,&in,out,4);now_us+=2000;
        CHECK(pamiga_modal_release(m,out,4)==0,"new physical key/char/click or Shift release cancels queued seek");
    }
    (void)start_seek(m,full,14,out);deliver_zero_click();shown_profile=PRESENT_PROFILE_WINDOWS;now_us+=2000;
    CHECK(pamiga_modal_release(m,out,4)==0,"profile switch cancels queued edit seek");shown_profile=PRESENT_PROFILE_AMIGA;
    CHECK(pamiga_modal_release(m,out,4)==0,"cancelled seek does not resume when profile returns");
    (void)start_seek(m,full,14,out);deliver_zero_click();shown_view=PAMIGA_VIEW_PLAY;now_us+=2000;
    CHECK(pamiga_modal_release(m,out,4)==0,"leaving modal view cancels queued edit seek");shown_view=PAMIGA_VIEW_MODAL;
    (void)start_seek(m,full,14,out);deliver_zero_click();active_window=5;now_us+=2000;
    CHECK(pamiga_modal_release(m,out,4)==0,"active-window change cancels queued edit seek");active_window=1;
    CHECK(pamiga_modal_release(m,out,4)==0,"cancelled seek does not resume when window returns");
    (void)start_seek(m,full,14,out);deliver_zero_click();wnd[4]=wnd[2];wnd[4].hwnd=4;wnd[2].hwnd=0;edit_handle=4;
    (void)pamiga_modal_draw(m);now_us+=2000;CHECK(pamiga_modal_release(m,out,4)==0,"replacement edit control cancels old queued seek");
    (void)start_seek(m,full,14,out);deliver_zero_click();edit.len=10;now_us+=2000;
    CHECK(pamiga_modal_release(m,out,4)==0,"shortened text cancels now-invalid raw target");
    (void)start_seek(m,full,14,out);deliver_zero_click();now_us+=8000001;
    CHECK(pamiga_modal_release(m,out,4)==0,"expired seek emits no stale events");
    (void)start_seek(m,full,14,out);deliver_zero_click();memset(&event,0,sizeof event);event.type=OBS_WND_DESTROY;event.hwnd=1;
    pamiga_modal_event(&event);now_us+=2000;CHECK(pamiga_modal_release(m,out,4)==0,"closing name window cancels queued edit seek");
    CHECK(pamiga_modal_canvas(m)==NULL,"closed name owner stops publishing its overlay");
}
#endif
#ifdef TEST_OVERLAY_STAGE
static void gold_menu_case(PamigaModal *m,unsigned tmpl)
{
    PamigaCanvas map;PamigaCanvas *c;const PresentFrame *f,*parent;ObsProbe p;ObsEvent child;HostEvent in,local,out[4];uint32_t *gold_pixels=NULL;unsigned x,y;int n,good=1;
    CHECK(pamiga_canvas_init(&map,600,400),"gold-message expanded map initializes");
    for(x=0;x<256;x++){atlas.rgb[3*x]=(uint8_t)(17*x);atlas.rgb[3*x+1]=(uint8_t)(11*x);atlas.rgb[3*x+2]=(uint8_t)(7*x);}
    pamiga_canvas_palette(&map,atlas.rgb);for(y=0;y<400;y++)for(x=0;x<600;x++)map.pixels[y*600+x]=(uint8_t)((x+3*y)%16);
    parent=pamiga_canvas_peek(&map);setup(m,0,0);query_on=1;query_memory[0]=1;
    strcpy((char *)query_memory+256,"Your exploring party found 50 pieces of gold. The treasure has been added to your treasury._Continue");
    query_args[0]=0;query_args[1]=0x9000;query_args[2]=256;query_args[3]=0x9000;
    wnd[2].hwnd=2;wnd[2].parent=1;wnd[2].id=500;wnd[2].shown=wnd[2].enabled=1;strcpy(wnd[2].cls,"BUTTON");wnd[2].wr=wnd[2].cr=(W16Rect){200,200,260,220};
    wnd[3].hwnd=3;wnd[3].parent=1;wnd[3].id=101;wnd[3].shown=wnd[3].enabled=1;strcpy(wnd[3].cls,"BUTTON");wnd[3].wr=wnd[3].cr=(W16Rect){350,250,430,270};
    memset(&p,0,sizeof p);p.id=OBS_P_ShowTextDialog;p.phase=OBS_ENTER;p.ra=0x99990001u;pamiga_modal_probe(m,&p,&map);
    p.id=OBS_P_GR_DialogOpen;pamiga_modal_probe(m,&p,&map);register_dialog(tmpl);
    p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,NULL);p.phase=OBS_ENTER;
    CHECK(!pamiga_modal_draw(m)&&pamiga_modal_canvas(m)==NULL,"136/145 menu container publishes no provisional generic form before MenuZ");
    p.id=OBS_P_MenuZ;p.ra=0x12200130u;pamiga_modal_probe(m,&p,NULL);
    p.id=OBS_P_IsKeyPending;p.ra=0x12200aa5u;pamiga_modal_probe(m,&p,&map);
    CHECK(pamiga_modal_draw(m),"actual gold-text MenuZ stream is admitted");c=pamiga_modal_canvas(m);f=c?pamiga_canvas_peek(c):NULL;
    CHECK(f&&f->w==600&&f->h==400,"gold-message keeps complete expanded map frame");
    if(f&&f->w==600&&f->h==400){for(y=0;y<400;y++)for(x=0;x<600;x++)if((x<140||x>=460||y<100||y>=300)&&f->px[y*600+x]!=parent->px[y*600+x])good=0;
        CHECK(good,"gold-message preserves every outer map RGB pixel");
        CHECK(f->px[100*600+140]==parent->px[100*600+140],"gold-message uses centered map crop inside native page");
        gold_pixels=host_alloc(600u*400u*sizeof *gold_pixels);memcpy(gold_pixels,f->px,600u*400u*sizeof *gold_pixels);}
    p.id=OBS_P_GR_DialogOpen;p.phase=OBS_ENTER;pamiga_modal_probe(m,&p,c);
    wnd[4]=wnd[1];wnd[4].hwnd=4;wnd[4].owner=1;active_window=4;
    wnd[5]=wnd[2];wnd[5].hwnd=5;wnd[5].parent=4;wnd[6]=wnd[3];wnd[6].hwnd=6;wnd[6].parent=4;
    memset(&child,0,sizeof child);child.type=OBS_DLG_CREATE;child.hwnd=4;child.u.create.tmpl=(uint16_t)(tmpl==136?145:136);pamiga_modal_event(&child);
    p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,NULL);
    CHECK(!pamiga_modal_draw(m),"new child menu window refuses provisional form before MenuZ binding");
    query_memory[0]=4;strcpy((char *)query_memory+256,"Nested child window._Continue");
    p.id=OBS_P_MenuZ;p.phase=OBS_ENTER;p.ra=0x12200130u;pamiga_modal_probe(m,&p,NULL);
    p.id=OBS_P_IsKeyPending;p.ra=0x12200aa5u;pamiga_modal_probe(m,&p,NULL);
    CHECK(pamiga_modal_draw(m),"child window first MenuZ binds to its GR-open parent with NULL current background");
    f=pamiga_canvas_peek(pamiga_modal_canvas(m));good=1;
    if(gold_pixels&&f&&f->w==600&&f->h==400){for(y=0;y<400;y++)for(x=0;x<600;x++)if((x<152||x>=449||y<184||y>=217)&&f->px[y*600+x]!=gold_pixels[y*600+x])good=0;}
    else good=0;
    CHECK(good,"child MenuZ retains actual outer-menu RGB outside its own panel");
    p.id=OBS_P_MenuZ;p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,NULL);child.type=OBS_WND_DESTROY;pamiga_modal_event(&child);active_window=1;wnd[4].hwnd=0;query_memory[0]=1;
    CHECK(pamiga_modal_draw(m),"destroying child menu restores original outer window owner");f=pamiga_canvas_peek(pamiga_modal_canvas(m));
    CHECK(gold_pixels&&f&&f->w==600&&!memcmp(gold_pixels,f->px,600u*400u*sizeof *gold_pixels),"child window lifecycle restores every outer-menu RGB pixel");
    p.id=OBS_P_GR_DialogOpen;p.phase=OBS_ENTER;pamiga_modal_probe(m,&p,c);wnd[4]=wnd[1];wnd[4].hwnd=4;wnd[4].owner=1;active_window=4;
    child.type=OBS_DLG_CREATE;child.hwnd=4;child.u.create.tmpl=135;pamiga_modal_event(&child);p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,NULL);
    CHECK(pamiga_modal_draw(m),"generic135 child binds its own full GR-open parent");f=pamiga_canvas_peek(pamiga_modal_canvas(m));
    CHECK(f&&f->w==600&&f->h==400&&f->px[350*600+500]==gold_pixels[350*600+500],"generic child keeps expanded outer map RGB");
    child.type=OBS_WND_DESTROY;pamiga_modal_event(&child);active_window=1;wnd[4].hwnd=0;
    CHECK(pamiga_modal_draw(m),"closing generic child returns to outer menu");
    strcpy((char *)query_memory+256,"Nested gold-message detail._Continue");
    p.id=OBS_P_MenuZ;p.phase=OBS_ENTER;p.ra=0x12200130u;pamiga_modal_probe(m,&p,c);
    p.id=OBS_P_IsKeyPending;p.ra=0x12200aa5u;pamiga_modal_probe(m,&p,c);
    CHECK(pamiga_modal_draw(m),"nested actual MenuZ is admitted over gold-message owner");
    f=pamiga_canvas_peek(pamiga_modal_canvas(m));CHECK(f&&f->w==600&&f->h==400,"nested gold-message keeps complete expanded parent");
    p.id=OBS_P_MenuZ;p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,c);
    CHECK(pamiga_modal_draw(m),"closing nested MenuZ restores original gold owner");f=pamiga_canvas_peek(pamiga_modal_canvas(m));
    CHECK(gold_pixels&&f&&f->w==600&&f->h==400&&!memcmp(gold_pixels,f->px,600u*400u*sizeof *gold_pixels),"nested return restores every original gold-frame RGB pixel");
    native_overlay_bridge_set(pamiga_modal_canvas(m),PAMIGA_VIEW_MODAL);
    memset(&in,0,sizeof in);in.type=HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;in.x=10;in.y=10;
    CHECK(!pamiga_input_local(PAMIGA_VIEW_MODAL,&in,&local),"actual bridge suppresses fresh gold-message margin press");
    in.type=HOST_EV_LBUTTONUP;if(pamiga_input_local(PAMIGA_VIEW_MODAL,&in,&local))(void)pamiga_modal_filter(m,&local,out,4);now_us+=500001;
    CHECK(pamiga_modal_release(m,out,4)==0,"outer map margin does not activate gold-message choice");
    in.type=HOST_EV_LBUTTONDOWN;in.x=170;in.y=203;CHECK(pamiga_input_local(PAMIGA_VIEW_MODAL,&in,&local)&&local.x==30&&local.y==103,"actual bridge maps centered gold choice into native coordinates");
    (void)pamiga_modal_filter(m,&local,out,4);in.type=HOST_EV_LBUTTONUP;if(pamiga_input_local(PAMIGA_VIEW_MODAL,&in,&local))(void)pamiga_modal_filter(m,&local,out,4);now_us+=400001;
    n=pamiga_modal_release(m,out,4);CHECK(n==3&&out[0].x==390&&out[0].y==260,"centered gold-message choice routes to real core button101");
    host_free(gold_pixels);pamiga_canvas_free(&map);query_on=0;
}
static void fresh_popup_case(PamigaModal *m)
{
    PamigaCanvas fresh;PamigaCanvas *c;const PresentFrame *f,*parent;ObsEvent track;unsigned x,y,before;int good=1;
    CHECK(pamiga_canvas_init(&fresh,600,400),"fresh popup parent initializes");
    for(x=0;x<256;x++){atlas.rgb[3*x]=(uint8_t)(17*x);atlas.rgb[3*x+1]=(uint8_t)(11*x);atlas.rgb[3*x+2]=(uint8_t)(7*x);}
    pamiga_canvas_palette(&fresh,atlas.rgb);for(y=0;y<400;y++)for(x=0;x<600;x++)fresh.pixels[y*600+x]=(uint8_t)((5*x+y)%16);
    parent=pamiga_canvas_peek(&fresh);setup(m,135,0);m->popup_parent=&fresh;
    popup_open=1;memset(&popup,0,sizeof popup);popup.hwnd=1;popup.depth=1;popup.lv[1].n=1;popup.lv[1].hmenu=7;
    CHECK(pamiga_modal_draw(m)&&pamiga_modal_popup_ready(),"fresh tracked popup exposes explicit priority getter");
    c=pamiga_modal_canvas(m);f=pamiga_canvas_peek(c);CHECK(f&&f->w==600&&f->h==400,"popup uses fresh borrowed owner instead of stale320x200 generic base");
    if(f&&f->w==600&&f->h==400){for(y=0;y<400;y++)for(x=0;x<600;x++)if((x>=320||y>=200)&&f->px[y*600+x]!=parent->px[y*600+x])good=0;
        CHECK(good&&f->px[0]==parent->px[0],"fresh ROOT popup preserves owner RGB and top-left crop");}
    before=allocation_calls;CHECK(pamiga_modal_draw(m),"same popup redraw remains ready");(void)pamiga_canvas_peek(pamiga_modal_canvas(m));
    CHECK(allocation_calls==before,"same popup redraw reuses ROOT snapshot without new allocations");
    memset(&track,0,sizeof track);track.type=OBS_MENU_TRACK;track.hwnd=1;pamiga_modal_event(&track);
    pamiga_canvas_fill(&fresh,0,0,600,400,3);parent=pamiga_canvas_peek(&fresh);track.u.menu.item=1;pamiga_modal_event(&track);
    CHECK(pamiga_modal_draw(m),"new tracking session reopens popup without requiring an intermediate draw");f=pamiga_canvas_peek(pamiga_modal_canvas(m));
    CHECK(f&&f->w==600&&f->px[350*600+500]==parent->px[350*600+500],"new popup tracking session refreshes immutable owner snapshot");
    popup_open=0;(void)pamiga_modal_draw(m);CHECK(!pamiga_modal_popup_ready(),"popup priority getter clears after tracking ends");
    popup_open=1;selected_map_title=1;m->map_popup_owned=1;(void)pamiga_modal_draw(m);
    CHECK(!pamiga_modal_popup_ready(),"map-owned first-level File popup is not claimed by common modal owner");
    m->map_popup_owned=0;CHECK(pamiga_modal_draw(m)&&pamiga_modal_popup_ready(),"same first-level title is claimed when current map does not own it");
    m->map_popup_owned=1;popup.depth=2;popup.lv[2].n=1;popup.lv[2].hmenu=8;
    CHECK(pamiga_modal_draw(m)&&pamiga_modal_popup_ready(),"nested tracked popup remains common-owner priority above map root");
    pamiga_canvas_free(&fresh);m->popup_parent=NULL;
}
static void generic_popup_refresh(PamigaModal *m)
{
    PamigaCanvas map;PamigaCanvas *c;const PresentFrame *f;ObsProbe p;ObsEvent event;HostEvent in,local,out[4];unsigned i;uint32_t background_pixel;int n;
    CHECK(pamiga_canvas_init(&map,600,400),"generic popup parent initializes");pamiga_canvas_palette(&map,atlas.rgb);pamiga_canvas_fill(&map,0,0,600,400,6);
    setup(m,0,1);memset(&p,0,sizeof p);p.id=OBS_P_GR_DialogOpen;p.phase=OBS_ENTER;pamiga_modal_probe(m,&p,&map);register_dialog(135);
    p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,NULL);CHECK(pamiga_modal_draw(m),"generic parent renders before initial popup");
    background_pixel=pamiga_canvas_peek(&map)->px[0];popup_open=1;memset(&popup,0,sizeof popup);popup.hwnd=1;popup.depth=2;
    for(i=1;i<=2;i++){popup.lv[i].n=1;popup.lv[i].hmenu=(uint16_t)(6+i);}
    m->popup_parent=NULL;CHECK(pamiga_modal_draw(m),"generic parent supplies initial nested ROOT popup without specialized owner");
    memset(&event,0,sizeof event);event.type=OBS_MENU_TRACK;event.hwnd=1;pamiga_modal_event(&event);
    strcpy(edit.text,"UPDATEDNAME");edit.len=edit.caret=edit.anchor=11;strcpy(wnd[3].text,"New action");
    event.u.menu.item=1;pamiga_modal_event(&event);popup.depth=1;
    CHECK(pamiga_modal_draw(m),"same-HWND reopened popup redraws updated generic content");c=pamiga_modal_canvas(m);f=pamiga_canvas_peek(c);
    CHECK(f&&f->w==600&&f->h==400&&f->px[244*600+191]==0,"reopened popup snapshot contains updated edit text");
    CHECK(f&&f->w==600&&f->px[20*600+110]==background_pixel,"old nested popup does not echo into new generic parent snapshot");
    native_overlay_bridge_set(c,PAMIGA_VIEW_MODAL);memset(&in,0,sizeof in);in.type=HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;in.x=500;in.y=350;
    CHECK(pamiga_input_local(PAMIGA_VIEW_MODAL,&in,&local),"generic ROOT popup receives exterior press for core cancellation");
    n=pamiga_modal_filter(m,&local,out,4);CHECK(n==1&&out[0].type==HOST_EV_LBUTTONDOWN&&out[0].frame==0&&out[0].x==-1&&out[0].y==-1,"generic popup exterior press maps to core outside cancel");
    in.type=HOST_EV_LBUTTONUP;CHECK(pamiga_input_local(PAMIGA_VIEW_MODAL,&in,&local),"generic popup exterior physical release remains routed");
    n=pamiga_modal_filter(m,&local,out,4);CHECK(n==1&&out[0].type==HOST_EV_LBUTTONUP&&out[0].frame==0&&out[0].x==-1&&out[0].y==-1,"generic popup exterior cancel retains paired release");
    pamiga_canvas_free(&map);
}
#endif
int main(void)
{
    PamigaModal m;PamigaCanvas background,full;const PamigaCanvas *drawn;ObsProbe p;HostEvent in,out[4];int n;
    atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,7,64000);
    font.height=8;CHECK(pamiga_modal_init(&m,(const PamigaAssets *)&fixture),"modal initializes");
    setup(&m,148,0);
    CHECK(!pamiga_modal_draw(&m),"custom-painted148 refuses generic replacement");
    CHECK(pamiga_modal_canvas(&m)==NULL,"refused148 leaves core/specialized fallback available");
    m.popup_parent=&m.base;popup_open=1;memset(&popup,0,sizeof popup);popup.hwnd=1;popup.depth=1;popup.lv[1].n=1;popup.lv[1].hmenu=7;
    CHECK(pamiga_modal_draw(&m),"tracked popup retains priority above148");
    setup(&m,132,0);CHECK(pamiga_modal_draw(&m),"ordinary unowned dialog retains generic fallback");
    setup(&m,132,1);CHECK(pamiga_modal_draw(&m),"ordinary edit dialog remains available");
    /* Current measured120-wide generic form: edit begins at103,88. */
    memset(&in,0,sizeof in);in.type=HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;in.x=120;in.y=92;
    n=pamiga_modal_filter(&m,&in,out,4);CHECK(n==3,"ordinary edit retains its existing core click bridge");
    CHECK(pamiga_canvas_init(&background,320,200),"map fixture initializes");pamiga_canvas_fill(&background,0,0,320,200,6);
    setup(&m,0,1);memset(&p,0,sizeof p);p.id=OBS_P_PromptCityName;p.phase=OBS_ENTER;p.t_us=now_us;
    pamiga_modal_probe(&m,&p,&background);register_dialog(137);CHECK(pamiga_modal_draw(&m),"city name dialog draws");
    drawn=pamiga_modal_canvas(&m);CHECK(drawn!=NULL,"city name publishes its native canvas");
    if(drawn){CHECK(drawn->pixels[4*drawn->width+8]==6,"city name preserves map outside native dialog");
        CHECK(drawn->pixels[80*drawn->width+80]!=6,"city name occupies native80,80 box");}
    memset(&in,0,sizeof in);in.type=HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;in.x=120;in.y=99;
    n=pamiga_modal_filter(&m,&in,out,4);CHECK(n==3,"native name edit click emits focus/caret click");
    if(n==3){CHECK(out[1].type==HOST_EV_LBUTTONDOWN&&out[2].type==HOST_EV_LBUTTONUP,"edit click has paired press/release");
        CHECK(out[0].x>=100&&out[0].x<300&&out[0].y>=100&&out[0].y<116,"native edit click maps into real core edit client");
        CHECK(last_edit_index==4&&out[0].x==122,"native end-of-name click uses raw byte4 core glyph point");}
    memset(&in,0,sizeof in);in.type=HOST_EV_KEYDOWN;in.frame=PI_FRAME_AMIGA;in.vk=39;
    n=pamiga_modal_filter(&m,&in,out,4);CHECK(n==1&&out[0].frame==0&&out[0].vk==39,"city name caret movement remains core-owned");
    in.type=HOST_EV_KEYUP;n=pamiga_modal_filter(&m,&in,out,4);CHECK(n==1&&out[0].type==HOST_EV_KEYUP,"raw caret key retains paired release");
    p.phase=OBS_EXIT;pamiga_modal_probe(&m,&p,NULL);
    setup(&m,0,1);memcpy(edit.text,"A\xdf" "B",4);edit.len=edit.caret=edit.anchor=3;
    p.phase=OBS_ENTER;pamiga_modal_probe(&m,&p,&background);register_dialog(137);CHECK(pamiga_modal_draw(&m),"folded name remains admitted");
    memset(&in,0,sizeof in);in.type=HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;in.x=100;in.y=99;
    n=pamiga_modal_filter(&m,&in,out,4);CHECK(n==3&&last_edit_index==2&&out[0].x==112,"expanded ss glyph maps to raw CP1252 byte boundary2");
    p.phase=OBS_EXIT;pamiga_modal_probe(&m,&p,NULL);
    setup(&m,0,1);CHECK(pamiga_canvas_init(&full,600,400),"large map fixture initializes");
    pamiga_canvas_fill(&full,0,0,600,400,6);p.phase=OBS_ENTER;pamiga_modal_probe(&m,&p,&full);register_dialog(137);
    CHECK(pamiga_modal_draw(&m),"city name draws over full map fixture");drawn=pamiga_modal_canvas(&m);
    {const PresentFrame *shown=drawn?pamiga_canvas_peek((PamigaCanvas *)drawn):NULL,*parent=pamiga_canvas_peek(&full);
     CHECK(shown&&shown->w==600&&shown->h==400,"city name preserves complete composed map dimensions");
     if(shown&&shown->w==600&&shown->h==400){CHECK(drawn->origin_x==140&&drawn->origin_y==100&&drawn->pixels[80*320+80]!=6,
         "native dialog stays one-to-one at centered scene offset");
         CHECK(parent&&shown->px[4*600+8]==parent->px[4*600+8]&&shown->px[390*600+590]==parent->px[390*600+590],
               "full map margins remain intact");}}
    memset(edit.text,'W',31);edit.text[31]=0;edit.len=edit.caret=edit.anchor=31;edit.focus=0;
    CHECK(pamiga_modal_draw(&m),"31-byte core name remains admitted in narrow native field");
    memset(&in,0,sizeof in);in.type=HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;in.x=119;in.y=99;
    n=pamiga_modal_filter(&m,&in,out,4);CHECK(n==3,"centered native edit click maps through large map offset");
    if(n==3){CHECK(out[0].x>=100&&out[0].x<300&&out[0].y>=100&&out[0].y<116,"centered edit maps back into real core client");
        CHECK(last_edit_index==14&&out[0].x==172,"scrolled unfocused name click uses raw byte14 core glyph point");}
#ifndef TEST_BEFORE
    final_cases(&m,&background,&full);
#endif
#ifdef TEST_OVERLAY_STAGE
    gold_menu_case(&m,136);gold_menu_case(&m,145);fresh_popup_case(&m);generic_popup_refresh(&m);
#endif
    pamiga_canvas_free(&full);pamiga_canvas_free(&background);
    pamiga_modal_free(&m);host_free(atlas.pixels);
    printf("native_modal %s: %d checks, %d failures\n",
#ifdef TEST_ATARI
        "Atari",
#else
        "Amiga",
#endif
        checks,failures);return failures?1:0;
}
