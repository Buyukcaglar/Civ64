/* Exact specialized draw functions + actual native resources and shared
 * placement/canvas code. Controlled lifecycle and observer window queries. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TEST_ATARI
#include "patari_namespace.h"
#endif
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_profile.h"
#include "pamiga_place.h"
#include "dos/pdos_charmap.h"
static int checks,failures,news_mode;
static W16qWnd window;
static int32_t screen_w=1600,screen_h=1000;
static PamigaMenu last_menu;
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
void *host_alloc(size_t n){void *p=calloc(1,n?n:1);if(!p)exit(3);return p;}
void host_free(void *p){free(p);}
uint16_t w16q_active(void){return 1;}
int present_windowless(void){return 0;}
int w16q_wnd(uint16_t h,W16qWnd *w){if(h!=1)return 0;*w=window;return 1;}
const uint8_t *w16q_screen(int32_t *w,int32_t *h){static uint8_t unused;*w=screen_w;*h=screen_h;return &unused;}
uint16_t w16q_rd16(vptr_t p,int *ok){if(ok)*ok=1;return p==0x12d84300u?1:0;}
uint8_t w16q_rd8(vptr_t p,int *ok){static const char s[]="Fixture headline";unsigned i=p-0x12d824fau;if(ok)*ok=1;return i<sizeof s?(uint8_t)s[i]:0;}
int16_t w16q_arg16(const ObsProbe *p,unsigned i){(void)p;(void)i;return (int16_t)news_mode;}
static int tested_menu_build(PamigaMenu *m,const AmigaFont *f,const uint8_t *s,uint32_t n,int16_t x,int16_t y);
#undef pamiga_menu_build
#define pamiga_menu_build tested_menu_build
#pragma warning(push)
#pragma warning(disable:4459)
#include SPECIAL_SOURCE
#pragma warning(pop)
#undef pamiga_menu_build
#ifdef TEST_ATARI
#define pamiga_menu_build patari_menu_build
#endif
static int tested_menu_build(PamigaMenu *m,const AmigaFont *f,const uint8_t *s,uint32_t n,int16_t x,int16_t y)
{int ok=pamiga_menu_build(m,f,s,n,x,y);if(ok)last_menu=*m;return ok;}
static int read_file(void *ctx,const char *name,uint8_t *dst,uint32_t cap)
{
    char path[1024];FILE *file;long length;int result;(void)snprintf(path,sizeof path,"%s/%s",(const char *)ctx,name);
    file=fopen(path,"rb");if(!file)return -1;
    if(fseek(file,0,SEEK_END)||(length=ftell(file))<0||fseek(file,0,SEEK_SET)){fclose(file);return -1;}
    result=(int)length;if(dst&&(cap<(uint32_t)length||fread(dst,1,(size_t)length,file)!=(size_t)length))result=-1;
    fclose(file);return result;
}
static void parent_init(PamigaCanvas *p,int w,int h,int map)
{
    unsigned i;CHECK(pamiga_canvas_init(p,(unsigned)w,(unsigned)h),"parent canvas initializes");
    for(i=0;i<768;i++)p->rgb[i]=(uint8_t)(i%32*7);
    pamiga_canvas_fill(p,0,0,(int16_t)w,(int16_t)h,6);p->map_frame=map;
}
static void page_init(PamigaCanvas *p,const PamigaCanvas *parent)
{CHECK(pamiga_canvas_init(p,320,200)&&pamiga_canvas_capture(p,parent,PAMIGA_ANCHOR_CENTER),"retained native parent page initializes");}
static void box_check(PamigaCanvas *c,int x,int y,int w,int h,int map,int pw,int ph)
{
    int expected_x=x,expected_y=y;int16_t px,py;const PresentFrame *frame=pamiga_canvas_peek(c);
    if(map){expected_x=(window.wr.l+window.wr.r)*pw/(2*screen_w)-w/2;expected_y=(window.wr.t+window.wr.b)*ph/(2*screen_h)-h/2;
        if(expected_x>pw-w)expected_x=pw-w;if(expected_y>ph-h)expected_y=ph-h;if(expected_x<0)expected_x=0;if(expected_y<0)expected_y=0;}
    CHECK(c->origin_x+x==expected_x&&c->origin_y+y==expected_y,"complete specialized box follows DOS window-center/clamp or fixed-scene anchor");
    CHECK(frame&&frame->w==pw&&frame->h==ph,"specialized draw retains complete parent frame");
    px=(int16_t)(c->origin_x+x+5);py=(int16_t)(c->origin_y+y+5);
    CHECK(pamiga_canvas_point(c,&px,&py)&&px==x+5&&py==y+5,"shown hit maps back to unchanged specialized local coordinates");
}
#if SPECIAL_KIND<=3
static void small_case(const PamigaAssets *assets,int map,int width,int height,int special)
{
    PamigaCanvas parent;int x,y,w,h;static const uint8_t rows[]="A native dialog\n Yes\n No\n";
    parent_init(&parent,width,height,map);memset(&g,0,sizeof g);
    window=(W16qWnd){0};window.hwnd=1;window.shown=window.enabled=1;window.wr=(W16Rect){300,240,900,640};
#if SPECIAL_KIND==1
    {PamigaDialog d;memset(&d,0,sizeof d);d.assets=assets;page_init(&d.base,&parent);page_init(&d.canvas,&parent);
    g.kind=special?RESEARCH:BUY;g.valid=g.ready=1;g.window=1;g.depth=g.owner_depth=g.menus=g.owner_menu=1;g.generation=1;
    x=special?80:100;y=special?64:80;CHECK(pamiga_menu_build(&d.menu,pamiga_assets_font(assets,1),rows,sizeof rows-1,(int16_t)x,(int16_t)y),"specialized menu builds");
    d.menu.external_frame=d.menu.textured=1;w=d.menu.width;h=d.menu.height;
    if(special){uint32_t n;const uint8_t *s=pamiga_assets_string(assets,39,0x5e,&n);int caption=pamiga_text_width(d.menu.font,s,n)+8;if(w<caption)w=caption;x-=42;y-=8;w+=42;h+=8;if(h<61)h=61;}
    CHECK(pamiga_dialog_draw(&d),"complete specialized dialog draw succeeds");box_check(&d.canvas,x,y,w+3,h+3,map,width,height);
    window.wr=(W16Rect){-300,-200,30,40};CHECK(pamiga_dialog_draw(&d),"unchanged-generation dialog responds to core window movement");box_check(&d.canvas,x,y,w+3,h+3,map,width,height);
    pamiga_canvas_free(&d.base);pamiga_canvas_free(&d.canvas);}
#elif SPECIAL_KIND==2
    {PamigaProduction p;memset(&p,0,sizeof p);p.assets=assets;page_init(&p.base,&parent);page_init(&p.canvas,&parent);
    g.ready=1;g.depth=1;g.window=1;g.generation=1;x=80;y=8;
    CHECK(pamiga_menu_build(&p.menu,pamiga_assets_font(assets,1),rows,sizeof rows-1,(int16_t)x,(int16_t)y),"production menu builds");
    p.menu.external_frame=p.menu.textured=1;w=p.menu.width;h=p.menu.height;
    CHECK(pamiga_production_draw(&p),"complete production draw succeeds");box_check(&p.canvas,x,y,w+3,h+3,map,width,height);
    window.wr=(W16Rect){1550,960,1900,1300};CHECK(pamiga_production_draw(&p),"unchanged-generation production follows moved window");box_check(&p.canvas,x,y,w+3,h+3,map,width,height);
    pamiga_canvas_free(&p.base);pamiga_canvas_free(&p.canvas);}
#else
    {PamigaDiplomacy d;memset(&d,0,sizeof d);d.assets=assets;page_init(&d.hold,&parent);page_init(&d.base,&parent);page_init(&d.canvas,&parent);
    g.kind=QUESTION;g.menu_valid=1;g.window=1;x=100;y=80;
    CHECK(pamiga_menu_build(&d.menu,pamiga_assets_font(assets,1),rows,sizeof rows-1,(int16_t)x,(int16_t)y),"audience request menu builds");w=d.menu.width;h=d.menu.height;
    redraw(&d);box_check(&d.canvas,x,y,w+3,h+3,map,width,height);
    window.wr=(W16Rect){1550,960,1900,1300};redraw(&d);box_check(&d.canvas,x,y,w+3,h+3,map,width,height);
    pamiga_canvas_free(&d.hold);pamiga_canvas_free(&d.base);pamiga_canvas_free(&d.canvas);}
#endif
    (void)special;pamiga_canvas_free(&parent);
}
#elif SPECIAL_KIND==4
static void news_case(const PamigaAssets *assets,int map,int cabinet)
{
    PamigaCanvas parent;PamigaEnding e;ObsProbe p={0};int width=map?1280:320,height=map?765:200;
    parent_init(&parent,width,height,map);memset(&e,0,sizeof e);e.art.assets=assets;e.art.palette=pamiga_assets_image(assets,"sp256.pal");
    page_init(&e.base,&parent);page_init(&e.work,&parent);news_mode=cabinet?-2:1;
    fixture_news_start(&e,&p,&parent);if(!cabinet)news_prompt(&e);
    CHECK(g.valid,"actual newspaper draw and native resources admitted");
    CHECK(!e.work.origin_x&&!e.work.origin_y,"ordinary newspaper anchors map root; cabinet stays scene root");
    {const PresentFrame *frame=pamiga_canvas_peek(&e.work);CHECK(frame&&frame->w==(cabinet?320:width)&&frame->h==(cabinet?200:height),"ordinary news retains map while cabinet replaces complete scene");}
    pamiga_canvas_free(&e.base);pamiga_canvas_free(&e.work);pamiga_canvas_free(&parent);
}
#else
static void aerial_case(const PamigaAssets *assets,int long_text)
{
    PamigaAerial a;uint8_t text[384];unsigned n=long_text?383:35,i,letters=0;int outside=0;
    memset(&a,0,sizeof a);a.assets=assets;parent_init(&a.work,320,200,0);parent_init(&a.omitted,320,200,0);
    memset(text,'W',n);text[n]=0;memset(&g,0,sizeof g);g.valid=g.collecting=1;memset(&last_menu,0,sizeof last_menu);message(&a,text,n);
    CHECK(g.valid&&last_menu.x==80&&last_menu.y==8,"aerial message uses DOS80,8 with complete native rendering");
    for(i=0;i<last_menu.lines;i++){unsigned j;for(j=0;j<last_menu.line[i].length;j++)letters+=last_menu.text[last_menu.line[i].offset+j]=='W';}
    CHECK(letters==n,"aerial long-message layout preserves every content character");
    CHECK(last_menu.x+last_menu.width+3<=320&&last_menu.y+last_menu.height+3<=200,"aerial message frame and all rows fit scene");
    for(i=0;i<320*200;i++)if((i%320<80||i/320<8)&&a.work.pixels[i]!=6)outside++;
    CHECK(!outside&&!memcmp(a.work.pixels,a.omitted.pixels,320*200),"aerial placement keeps outside art and construction omitted page consistent");
    pamiga_canvas_free(&a.work);pamiga_canvas_free(&a.omitted);
}
#endif
int main(int argc,char **argv)
{
    PamigaAssets *assets;char error[256];if(argc!=2)return 2;
    assets=pamiga_assets_open(read_file,argv[1],error,sizeof error);if(!assets){printf("RESOURCE FAILURE %s\n",error);return 3;}
#ifdef TEST_ATARI
    patari_assets_activate(assets);
#endif
#if SPECIAL_KIND<=3
    {int special;for(special=0;special<(SPECIAL_KIND==1?2:1);special++){small_case(assets,0,320,200,special);small_case(assets,1,320,200,special);small_case(assets,1,1280,765,special);}}
#elif SPECIAL_KIND==4
    news_case(assets,0,0);news_case(assets,1,0);news_case(assets,1,1);
#else
    aerial_case(assets,0);aerial_case(assets,1);
#endif
    pamiga_assets_close(assets);printf("specialized_placement kind%d: %d checks, %d failures\n",SPECIAL_KIND,checks,failures);return failures?1:0;
}
