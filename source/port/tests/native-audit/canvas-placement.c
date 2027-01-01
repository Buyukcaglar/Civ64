/* Actual native canvas and DOS-anchor helper; controlled core-window queries,
 * synthetic pixels, guarded allocations. No native game or original execution. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TEST_ATARI
#include "patari_namespace.h"
#endif
#include "pamiga_place.h"
#include "w16_obs.h"
static int checks,failures,live_allocations,total_allocations;
static uint8_t colours[768],screen_byte;
static W16qWnd dialog,status_window;
static int32_t screen_w=1280,screen_h=800;
static int screen_available=1,window_available=1,status_available=1,windowless;
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
void *host_alloc(size_t n)
{
    unsigned char *p=(unsigned char *)malloc(n+64);if(!p)exit(3);
    memset(p,0xa5,n+64);memcpy(p,&n,sizeof n);memset(p+32,0,n);live_allocations++;total_allocations++;return p+32;
}
void host_free(void *ptr)
{
    unsigned char *p;size_t n,i;int good=1;if(!ptr)return;p=(unsigned char *)ptr-32;memcpy(&n,p,sizeof n);
    for(i=sizeof n;i<32;i++)if(p[i]!=0xa5)good=0;
    for(i=0;i<32;i++)if(p[32+n+i]!=0xa5)good=0;
    CHECK(good,"canvas allocation guards remain intact");live_allocations--;free(p);
}
const uint8_t *patari_fixed_palette(void){return colours;}
int amiga_font_glyph(const AmigaFont *f,unsigned code,AmigaGlyph *g){(void)f;(void)code;(void)g;return 0;}
int amiga_font_pixel(const AmigaFont *f,const AmigaGlyph *g,unsigned x,unsigned y){(void)f;(void)g;(void)x;(void)y;return 0;}
int w16q_wnd(uint16_t h,W16qWnd *out)
{if(h==10&&window_available){*out=dialog;return 1;}if(h==11&&status_available){*out=status_window;return 1;}return 0;}
const uint8_t *w16q_screen(int32_t *w,int32_t *h){*w=screen_w;*h=screen_h;return screen_available?&screen_byte:NULL;}
uint16_t w16q_rd16(vptr_t p,int *ok){*ok=p==0x12b00034u;return *ok?11:0;}
int present_windowless(void){return windowless;}
static uint32_t colour(unsigned p){return ((uint32_t)colours[3*p]<<16)|((uint32_t)colours[3*p+1]<<8)|colours[3*p+2];}
static unsigned pattern(int x,int y){return 1u+(unsigned)((x/11+y/7)%10);}
static void parent_init(PamigaCanvas *p,int w,int h,int map)
{
    int x,y;memset(p,0,sizeof *p);CHECK(pamiga_canvas_init(p,(unsigned)w,(unsigned)h),"parent initializes");
    pamiga_canvas_palette(p,colours);for(y=0;y<h;y++)for(x=0;x<w;x++)p->pixels[y*w+x]=(uint8_t)pattern(x,y);
    p->map_frame=map;
}
static void check_composite(PamigaCanvas *c,int w,int h,int ox,int oy,int painted)
{
    const PresentFrame *f=pamiga_canvas_peek(c);int x,y,good=1;
    CHECK(f&&f->w==w&&f->h==h,"capture keeps the complete parent extent");if(!f)return;
    for(y=0;y<h;y++)for(x=0;x<w;x++) {
        unsigned pen=painted&&x>=ox+40&&x<ox+80&&y>=oy+30&&y<oy+50?13u:pattern(x,y);
        if(f->px[y*w+x]!=colour(pen))good=0;
    }
    CHECK(good,"composition preserves every parent pixel except the clipped local painting");
}
static void capture_cases(void)
{
    static const int sizes[][2]={{320,200},{600,400},{601,401},{1280,764},{1472,864}};
    static const int origins[][2]={{0,0},{-40,-30},{25,17},{290,185},{-400,100},{500,900},{-32768,-32768},{32767,32767}};
    unsigned i,j;PamigaCanvas p,c,n,s;int16_t x,y;
    for(i=0;i<sizeof sizes/sizeof sizes[0];i++) {
        parent_init(&p,sizes[i][0],sizes[i][1],1);memset(&c,0,sizeof c);CHECK(pamiga_canvas_init(&c,320,200),"local page initializes");
        for(j=0;j<sizeof origins/sizeof origins[0];j++) {
            int ox=origins[j][0],oy=origins[j][1],sx=ox+50,sy=oy+40,inside=sx>=0&&sy>=0&&sx<sizes[i][0]&&sy<sizes[i][1];
            CHECK(pamiga_canvas_capture_at(&c,&p,ox,oy),"signed page origin captures safely");
            CHECK(c.origin_x==ox&&c.origin_y==oy&&c.map_frame,"origin and map policy survive capture");
            if(ox<0||oy<0||ox>=sizes[i][0]||oy>=sizes[i][1])CHECK(c.pixels[0]==0,"off-parent samples use pen zero");
            check_composite(&c,sizes[i][0],sizes[i][1],ox,oy,0);
            pamiga_canvas_fill(&c,40,30,40,20,13);check_composite(&c,sizes[i][0],sizes[i][1],ox,oy,1);
            if(sx>=-32768&&sx<=32767&&sy>=-32768&&sy<=32767){x=(int16_t)sx;y=(int16_t)sy;
                CHECK(pamiga_canvas_point(&c,&x,&y)==inside&&x==50&&y==40,"input inverse uses the same signed origin and parent clip");}
            x=-1;y=-1;CHECK(!pamiga_canvas_point(&c,&x,&y),"outside-parent point never enters a shifted local page");
            (void)pamiga_canvas_frame(&c,NULL);pamiga_canvas_fill(&c,0,0,1,1,14);
            {PresentRect d;(void)pamiga_canvas_frame(&c,&d);CHECK(d.l>=0&&d.t>=0&&d.r<=sizes[i][0]&&d.b<=sizes[i][1],"published damage remains inside the parent");}
        }
        CHECK(!pamiga_canvas_capture_at(&c,&p,32768,0)&&!pamiga_canvas_capture_at(&c,&p,0,-32769),"unrepresentable origins are refused without wrapping");
        pamiga_canvas_free(&c);pamiga_canvas_free(&p);
    }
    parent_init(&p,600,400,1);memset(&c,0,sizeof c);memset(&n,0,sizeof n);memset(&s,0,sizeof s);
    CHECK(pamiga_canvas_init(&c,320,200)&&pamiga_canvas_init(&n,320,200),"nested pages initialize");
    CHECK(pamiga_canvas_capture_at(&c,&p,-40,-30),"negative parent capture succeeds");pamiga_canvas_fill(&c,40,30,40,20,13);
    CHECK(pamiga_canvas_capture_at(&n,&c,100,90)&&n.map_frame,"nested capture uses the full composed parent and map policy");
    {const PresentFrame *f=pamiga_canvas_peek(&n);CHECK(f&&f->px[0]==colour(13)&&f->px[30*600+100]==colour(pattern(100,30)),"nested recapture retains the earlier overlay exactly once");}
    CHECK(pamiga_canvas_snapshot(&s,&n)&&s.map_frame&&!s.backdrop&&s.width==600,"full snapshot flattens signed capture with map provenance");
    pamiga_canvas_free(&p);pamiga_canvas_free(&c);pamiga_canvas_free(&n);
    CHECK(pamiga_canvas_peek(&s)->px[0]==colour(13)&&s.map_frame,"snapshot is independent of all freed parent canvases");pamiga_canvas_free(&s);
}
static void metadata_cases(void)
{
    PamigaCanvas p,c,n;AmigaImage im;uint8_t pixels[64000];memset(&c,0,sizeof c);memset(&n,0,sizeof n);memset(&im,0,sizeof im);
    parent_init(&p,600,400,1);p.startup_frame=1;CHECK(pamiga_canvas_init(&c,320,200)&&pamiga_canvas_init(&n,320,200),"metadata pages initialize");
    CHECK(pamiga_canvas_capture(&c,&p,PAMIGA_ANCHOR_CENTER)&&c.origin_x==140&&c.origin_y==100&&c.map_frame&&c.startup_frame,"existing center capture retains both policies");
    pamiga_canvas_copy(&n,&c,0,0,320,200,0,0);CHECK(n.map_frame&&n.startup_frame&&n.origin_x==140,"whole copy retains source policies and origin");
    pamiga_canvas_fill(&n,1,1,318,198,2);CHECK(n.map_frame&&n.startup_frame,"partial painting retains scene policies");
    memset(pixels,1,sizeof pixels);im.width=320;im.height=200;im.pixels=pixels;
    pamiga_canvas_image(&n,&im,0,0,320,200,0,0,PAMIGA_BLIT_ZERO);CHECK(n.map_frame&&n.startup_frame,"masked full image remains an overlay");
    pamiga_canvas_image(&n,&im,0,0,320,200,0,0,PAMIGA_BLIT_OPAQUE);CHECK(!n.map_frame&&!n.startup_frame&&!n.backdrop,"opaque full scene clears both policies and parent");
    CHECK(pamiga_canvas_capture(&n,&p,PAMIGA_ANCHOR_ROOT)&&n.origin_x==0&&n.origin_y==0&&n.map_frame,"existing root capture remains unchanged");
    pamiga_canvas_fill(&n,0,0,320,200,0);CHECK(!n.map_frame&&!n.startup_frame&&!n.backdrop,"full replacement fill clears both policies");
    CHECK(pamiga_canvas_capture(&n,&p,PAMIGA_ANCHOR_CENTER)&&n.map_frame,"recapture reestablishes scene policy");
    CHECK(pamiga_canvas_resize(&n,200,100)&&!n.map_frame&&!n.startup_frame&&!n.backdrop,"changed extent clears both policies");
    pamiga_canvas_free(&p);pamiga_canvas_free(&c);pamiga_canvas_free(&n);
}
static void capture_cache_cases(void)
{
    PamigaCanvas p,c,n;const PresentFrame *f;int allocations,i;uint32_t old_colour;
    parent_init(&p,600,400,1);memset(&c,0,sizeof c);memset(&n,0,sizeof n);
    CHECK(pamiga_canvas_init(&c,320,200)&&pamiga_canvas_init(&n,320,200),"cache test pages initialize");
    CHECK(pamiga_canvas_capture_at(&c,&p,41,23)&&p.capture_cache,"nontrivial capture creates one source-owned private cache");
    (void)pamiga_canvas_peek(&c);allocations=total_allocations;
    for(i=0;i<4;i++) {
        pamiga_canvas_fill(&c,10,10,20,20,13);(void)pamiga_canvas_peek(&c);
        CHECK(pamiga_canvas_capture_at(&c,&p,41,23),"same capture remains available after caller painting");
        f=pamiga_canvas_peek(&c);
        CHECK(f->px[33*600+51]==colour(pattern(51,33)),"private cached background never contains caller paint");
    }
    CHECK(total_allocations==allocations,"unchanged repeated capture and composition allocate nothing");
    CHECK(pamiga_canvas_capture_at(&n,&p,41,23),"another destination shares the cached immutable parent");
    old_colour=colour(pattern(590,390));allocations=total_allocations;
    pamiga_canvas_fill(&p,590,390,1,1,14);
    CHECK(pamiga_canvas_capture_at(&c,&p,41,23)&&total_allocations>allocations,"changed parent pixel outside the sampled page invalidates cache");
    CHECK(pamiga_canvas_peek(&c)->px[390*600+590]==colour(14),"invalidated capture publishes changed complete-parent pixel");
    CHECK(pamiga_canvas_peek(&n)->px[390*600+590]==old_colour,"older child retains immutable parent after cache replacement");
    allocations=total_allocations;p.rgb[45]^=64; /* Unused native pen: full-parent RGB remains identical. */
    CHECK(pamiga_canvas_capture_at(&c,&p,41,23)&&total_allocations>allocations&&c.rgb[45]==p.rgb[45],"unused native palette change invalidates cache independently of RGB pixels");
    allocations=total_allocations;p.startup_frame=1;
    CHECK(pamiga_canvas_capture_at(&c,&p,41,23)&&total_allocations>allocations&&c.startup_frame,"startup metadata change invalidates cache");
    allocations=total_allocations;p.map_frame=0;
    CHECK(pamiga_canvas_capture_at(&c,&p,41,23)&&total_allocations>allocations&&!c.map_frame,"map metadata change invalidates cache");
    allocations=total_allocations;
    CHECK(pamiga_canvas_capture_at(&c,&p,-25,17)&&total_allocations>allocations&&c.origin_x==-25&&c.origin_y==17,"signed-origin change invalidates cache");
    (void)pamiga_canvas_peek(&c);allocations=total_allocations;
    CHECK(pamiga_canvas_capture_at(&c,&p,-25,17)&&total_allocations==allocations,"new signed origin is reusable without allocation");
    CHECK(pamiga_canvas_resize(&p,500,300),"cache owner can change frame dimensions in place");allocations=total_allocations;
    CHECK(pamiga_canvas_capture_at(&c,&p,-25,17)&&total_allocations>allocations,"full-parent dimension change invalidates cache");
    CHECK(pamiga_canvas_peek(&c)->w==500&&pamiga_canvas_peek(&c)->h==300,"recapture publishes resized parent bounds");
    allocations=total_allocations;
    CHECK(!pamiga_canvas_capture_at(&c,&p,32768,0)&&total_allocations==allocations,"refused capture does not allocate or replace cache");
    pamiga_canvas_fill(&c,25,0,10,10,13);
    CHECK(pamiga_canvas_capture_at(&n,&c,100,70)&&c.capture_cache,"painted child can own an independent nested capture cache");
    CHECK(pamiga_canvas_peek(&n)->px[17*500]==colour(13),"nested cache includes actual composed parent overlay");
    pamiga_canvas_free(&p);pamiga_canvas_free(&c);
    CHECK(pamiga_canvas_peek(&n)->px[17*500]==colour(13),"nested child survives freeing both source caches");
    pamiga_canvas_free(&n);CHECK(live_allocations==0,"source caches and shared backdrops release every allocation");
}
static void caller_capture_cycle(void)
{
    PamigaCanvas p,base,c;const PresentFrame *f;int i,j,allocations,ox,oy,good;
    parent_init(&p,600,400,1);memset(&base,0,sizeof base);memset(&c,0,sizeof c);
    CHECK(pamiga_canvas_init(&base,320,200)&&pamiga_canvas_init(&c,320,200),"actual caller-cycle pages initialize");
    CHECK(pamiga_canvas_capture(&base,&p,PAMIGA_ANCHOR_CENTER),"actual caller starts from a center-captured parent");
    memset(&dialog,0,sizeof dialog);dialog.shown=1;dialog.wr=(W16Rect){220,100,420,300};
    pamiga_canvas_copy(&c,&base,0,0,320,200,0,0);
    CHECK(pamiga_place_dialog(&c,&base,10,56,16,209,41,PAMIGA_PLACE_WINDOW),"actual caller places a shifted dialog");
    ox=c.origin_x;oy=c.origin_y;pamiga_canvas_fill(&c,60,20,1,1,13);(void)pamiga_canvas_peek(&c);
    allocations=total_allocations;
    for(i=1;i<=12;i++) {
        pamiga_canvas_copy(&c,&base,0,0,320,200,0,0);
        CHECK(pamiga_place_dialog(&c,&base,10,56,16,209,41,PAMIGA_PLACE_WINDOW),"actual center-copy then placement cycle succeeds");
        pamiga_canvas_fill(&c,(int16_t)(60+i),20,1,1,13);f=pamiga_canvas_peek(&c);good=1;
        for(j=0;j<=12;j++)if(f->px[(oy+20)*600+ox+60+j]!=(j==i?colour(13):colour(pattern(ox+60+j,oy+20))))good=0;
        CHECK(good,"reused composition removes every previous dialog pixel before painting current content");
    }
    CHECK(total_allocations==allocations,"actual center-copy shifted-place paint peek cycle allocates nothing after warmup");
    {PresentRect damage;uint32_t *buffer=c.composed.px;int old_x=ox+72,old_y=oy+20;
     (void)pamiga_canvas_frame(&c,NULL);dialog.wr=(W16Rect){840,500,1040,700};
     pamiga_canvas_copy(&c,&base,0,0,320,200,0,0);
     CHECK(pamiga_place_dialog(&c,&base,10,56,16,209,41,PAMIGA_PLACE_WINDOW),"window movement changes the dialog placement");
     pamiga_canvas_fill(&c,60,20,1,1,13);f=pamiga_canvas_frame(&c,&damage);
     CHECK(c.composed.px==buffer,"moved dialog reuses the same-sized composed output allocation");
     CHECK(f->px[old_y*600+old_x]==colour(pattern(old_x,old_y))&&
           f->px[(c.origin_y+20)*600+c.origin_x+60]==colour(13),"moved dialog clears its old position and paints its new position");
     CHECK(damage.l==0&&damage.t==0&&damage.r==600&&damage.b==400,"moved dialog publishes damage covering both old and new positions");}
    /* Reuse the output buffer with a different immutable parent of the same
       extent: pixels outside the local page must change and report damage. */
    (void)pamiga_canvas_frame(&c,NULL);pamiga_canvas_fill(&p,590,390,1,1,14);
    CHECK(pamiga_canvas_capture(&base,&p,PAMIGA_ANCHOR_CENTER),"changed parent replaces caller base");
    pamiga_canvas_copy(&c,&base,0,0,320,200,0,0);
    CHECK(pamiga_place_dialog(&c,&base,10,56,16,209,41,PAMIGA_PLACE_WINDOW),"changed parent recomputes shifted capture");
    {PresentRect damage;f=pamiga_canvas_frame(&c,&damage);
     CHECK(f->px[390*600+590]==colour(14),"reused composed allocation restores changed pixels outside local page");
     CHECK(damage.l==0&&damage.t==0&&damage.r==600&&damage.b==400,"replacing immutable parent damages the complete reused frame");}
    pamiga_canvas_free(&p);pamiga_canvas_free(&base);pamiga_canvas_free(&c);
    CHECK(live_allocations==0,"actual caller cycle releases cached pages and reused output allocations");
}
static int clamp(int v,int max){return v<0?0:v>max?max:v;}
static void placement_cases(void)
{
    static const int sizes[][2]={{320,200},{600,400},{1280,764},{1360,808}};
    static const W16Rect windows[]={{540,30,740,130},{540,300,740,500},{220,100,420,300},{-200,-100,0,100},{1180,700,1380,900}};
    unsigned i,j;PamigaCanvas p,c,n;int16_t x,y;
    memset(&dialog,0,sizeof dialog);memset(&status_window,0,sizeof status_window);dialog.shown=status_window.shown=1;
    status_window.wr=(W16Rect){0,100,160,800};status_window.cr=(W16Rect){4,124,156,796};
    for(i=0;i<sizeof sizes/sizeof sizes[0];i++) {
        int w=sizes[i][0],h=sizes[i][1];parent_init(&p,w,h,1);memset(&c,0,sizeof c);memset(&n,0,sizeof n);
        CHECK(pamiga_canvas_init(&c,320,200)&&pamiga_canvas_init(&n,320,200),"placement pages initialize");
        for(j=0;j<sizeof windows/sizeof windows[0];j++) {
            int cx,cy,left,top;dialog.wr=windows[j];cx=(dialog.wr.l+dialog.wr.r)/2;cy=(dialog.wr.t+dialog.wr.b)/2;
            /* Independent DOS rule: center complete element, then clamp;
             * converting the core center uses the native frame's relative axes. */
            left=clamp((int)((double)cx*w/screen_w)-209/2,w-209);top=clamp((int)((double)cy*h/screen_h)-41/2,h-41);
            CHECK(pamiga_place_dialog(&c,&p,10,56,16,209,41,PAMIGA_PLACE_WINDOW),"actual helper admits a map-backed dialog");
            CHECK(c.origin_x+56==left&&c.origin_y+16==top,"complete native box matches independently computed DOS anchor and clamp");
            x=(int16_t)(left+10);y=(int16_t)(top+10);CHECK(pamiga_canvas_point(&c,&x,&y)&&x==66&&y==26,"placed visual body and local input agree");
            CHECK(pamiga_place_dialog(&n,&c,10,56,16,209,41,PAMIGA_PLACE_WINDOW)&&n.origin_x==c.origin_x&&n.origin_y==c.origin_y,"nested map-backed dialogs do not add parent offset twice");
        }
        dialog.wr=windows[1];CHECK(pamiga_place_dialog(&c,&p,10,8,140,100,50,PAMIGA_PLACE_STATUS)&&c.origin_x+8==0&&c.origin_y+140==h-50,"recommendation aligns with Status left and bottom");
        windowless=1;CHECK(pamiga_place_dialog(&c,&p,10,8,140,100,50,PAMIGA_PLACE_STATUS)&&c.origin_x+8==(int)((double)4*w/1280)&&c.origin_y+140==(int)((double)796*h/800)-50,"windowless recommendation follows Status client instead of chrome");windowless=0;
        CHECK(pamiga_place_dialog(&c,&p,10,38,56,200,90,PAMIGA_PLACE_WINDOW)&&c.origin_x+38==w/2-100&&c.origin_y+56==h/2-45,"advisor portrait and header extent center as one complete element");
        status_available=0;CHECK(pamiga_place_dialog(&c,&p,10,8,140,100,50,PAMIGA_PLACE_STATUS)&&c.origin_x+8==w/2-50&&c.origin_y+140==h/2-25,"missing Status falls back to window-centered placement");status_available=1;
        CHECK(pamiga_place_dialog(&c,&p,0,80,8,240,180,PAMIGA_PLACE_MAP_ROOT)&&c.origin_x==0&&c.origin_y==0,"map-root family retains the native field origin");
        window_available=0;CHECK(!pamiga_place_dialog(&c,&p,10,56,16,209,41,PAMIGA_PLACE_WINDOW),"unavailable owner cannot invent an anchor");window_available=1;
        screen_available=0;CHECK(!pamiga_place_dialog(&c,&p,10,56,16,209,41,PAMIGA_PLACE_WINDOW),"unavailable core extent is refused");screen_available=1;
        p.map_frame=0;CHECK(pamiga_canvas_capture_at(&c,&p,7,9),"fixed scene base captured");
        CHECK(pamiga_place_dialog(&c,&p,10,56,16,209,41,PAMIGA_PLACE_WINDOW)&&c.origin_x==7&&c.origin_y==9&&!c.map_frame,"native scene placement is preserved even with a large retained frame");
        pamiga_canvas_free(&p);pamiga_canvas_free(&c);pamiga_canvas_free(&n);
    }
    parent_init(&p,1360,808,1);memset(&c,0,sizeof c);CHECK(pamiga_canvas_init(&c,320,200),"resize case page initializes");dialog.wr=windows[1];
    CHECK(pamiga_place_dialog(&c,&p,10,56,16,209,41,PAMIGA_PLACE_WINDOW)&&c.origin_x==520&&c.origin_y==368,"initial large frame centers complete box");
    CHECK(pamiga_canvas_resize(&p,600,400),"parent extent changes in place");p.map_frame=1;
    CHECK(pamiga_place_dialog(&c,&p,10,56,16,209,41,PAMIGA_PLACE_WINDOW)&&c.origin_x==140&&c.origin_y==164&&pamiga_canvas_peek(&c)->w==600,"live resize replaces retained extent and recomputes placement");
    dialog.wr=windows[2];CHECK(pamiga_place_dialog(&c,&p,10,56,16,209,41,PAMIGA_PLACE_WINDOW)&&c.origin_x==-10&&c.origin_y==64,"owner movement after resize recomputes signed origin");
    pamiga_canvas_free(&p);pamiga_canvas_free(&c);
}
int main(void)
{
    unsigned i;for(i=0;i<256;i++){colours[3*i]=(uint8_t)i;colours[3*i+1]=(uint8_t)(i/2);colours[3*i+2]=(uint8_t)(i/3);}
    capture_cases();metadata_cases();capture_cache_cases();caller_capture_cycle();placement_cases();CHECK(live_allocations==0,"all capture, composed and snapshot allocations released");
    printf("canvas_placement: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
