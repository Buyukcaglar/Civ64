/* Pure public canvas composition regression; synthetic pixels only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TEST_ATARI
#include "patari_namespace.h"
#endif
#include "pamiga_draw.h"
#include "pamiga_profile.h"
#include "input.h"
void native_overlay_bridge_set(PamigaCanvas *canvas,int view);
static int checks,failures;
static uint8_t fixed_rgb[768];
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
void *host_alloc(size_t n){void *p=calloc(1,n?n:1);if(!p)exit(3);return p;}
void host_free(void *p){free(p);}
const uint8_t *patari_fixed_palette(void){return fixed_rgb;}
int pamiga_modal_popup_ready(void){return 0;}
int pamiga_modal_note_ready(void){return 0;}
int amiga_font_glyph(const AmigaFont *f,unsigned code,AmigaGlyph *g){(void)f;(void)code;(void)g;return 0;}
int amiga_font_pixel(const AmigaFont *f,const AmigaGlyph *g,unsigned x,unsigned y){(void)f;(void)g;(void)x;(void)y;return 0;}
static void palette(unsigned seed,uint8_t rgb[768])
{unsigned i;for(i=0;i<256;i++){rgb[3*i]=(uint8_t)i;rgb[3*i+1]=(uint8_t)(seed+3*i);rgb[3*i+2]=(uint8_t)(seed*7+5*i);}}
static uint32_t color(const uint8_t *rgb,unsigned i)
{return ((uint32_t)rgb[3*i]<<16)|((uint32_t)rgb[3*i+1]<<8)|rgb[3*i+2];}
static void pattern(PamigaCanvas *c,unsigned seed,unsigned colors)
{
    unsigned x,y;palette(seed,fixed_rgb);pamiga_canvas_palette(c,fixed_rgb);
    for(y=0;y<c->height;y++)for(x=0;x<c->width;x++)c->pixels[y*c->width+x]=(uint8_t)((x+3*y+seed)%colors);
}
static uint32_t *snapshot(PamigaCanvas *c,unsigned *w,unsigned *h)
{const PresentFrame *f=pamiga_canvas_peek(c);uint32_t *p;if(!f)return NULL;*w=(unsigned)f->w;*h=(unsigned)f->h;p=host_alloc((size_t)*w * *h * sizeof *p);memcpy(p,f->px,(size_t)*w * *h * sizeof *p);return p;}
static int indexed_matches(PamigaCanvas *c)
{
    const uint8_t *p;uint8_t rgb[768];int32_t w,h;const PresentFrame *f=pamiga_canvas_peek(c);unsigned i;
    if(!pamiga_canvas_indexed(c,&p,&w,&h,rgb)||w!=f->w||h!=f->h)return 0;
    for(i=0;i<(unsigned)(w*h);i++)if(color(rgb,p[i])!=f->px[i])return 0;return 1;
}
static void compare_composite(PamigaCanvas *c,const uint32_t *parent,unsigned w,unsigned h,int ox,int oy)
{
    const PresentFrame *f=pamiga_canvas_peek(c);unsigned x,y;int good=1;
    CHECK(f&&f->w==(int32_t)w&&f->h==(int32_t)h,"composed frame retains complete parent extent");
    if(!f||f->w!=(int32_t)w||f->h!=(int32_t)h)return;
    for(y=0;y<h;y++)for(x=0;x<w;x++){
        uint32_t expected=parent[y*w+x];
        if((int)x>=ox&&(int)x<ox+c->width&&(int)y>=oy&&(int)y<oy+c->height)
            expected=color(c->rgb,c->pixels[(y-(unsigned)oy)*c->width+x-(unsigned)ox]);
        if(f->px[y*w+x]!=expected)good=0;
    }
    CHECK(good,"every native and outer RGB pixel matches one-to-one composition");
}
static void size_case(unsigned w,unsigned h,int anchor)
{
    PamigaCanvas parent,child,copy,replacement;uint32_t *before;unsigned pw,ph,x,y;int ox,oy;int16_t px,py;PresentRect damage;HostEvent event,local;
    CHECK(pamiga_canvas_init(&parent,w,h)&&pamiga_canvas_init(&child,320,200)&&pamiga_canvas_init(&copy,320,200)&&pamiga_canvas_init(&replacement,320,200),"size fixtures initialize");
    pattern(&parent,11,16);before=snapshot(&parent,&pw,&ph);ox=anchor==PAMIGA_ANCHOR_ROOT?0:((int)w-320)/2;oy=anchor==PAMIGA_ANCHOR_ROOT?0:((int)h-200)/2;
    CHECK(pamiga_canvas_capture(&child,&parent,anchor),"capture accepts full parent");
    {int good=1;for(y=0;y<200;y++)for(x=0;x<320;x++)if(child.pixels[y*320+x]!=parent.pixels[(y+(unsigned)oy)*w+x+(unsigned)ox])good=0;
        CHECK(good,"local native page captures correct anchored crop");}
    pamiga_canvas_fill(&child,23,17,7,9,12);compare_composite(&child,before,pw,ph,ox,oy);
    CHECK(indexed_matches(&child),"indexed export matches composed RGB frame");
    px=(int16_t)(ox+24);py=(int16_t)(oy+19);CHECK(pamiga_canvas_point(&child,&px,&py)&&px==24&&py==19,"shown coordinates translate to exact native point");
    px=(int16_t)(ox-1);py=(int16_t)(oy+10);CHECK(!pamiga_canvas_point(&child,&px,&py)&&px==-1&&py==10,"outside point remains outside without clamping");
    px=(int16_t)(ox+320);py=(int16_t)(oy+199);CHECK(!pamiga_canvas_point(&child,&px,&py)&&px==320,"right edge is half-open");
    native_overlay_bridge_set(&child,PAMIGA_VIEW_DIALOG);memset(&event,0,sizeof event);event.type=HOST_EV_LBUTTONDOWN;event.frame=PI_FRAME_AMIGA;event.x=(int16_t)(ox+24);event.y=(int16_t)(oy+19);
    CHECK(pamiga_input_local(PAMIGA_VIEW_DIALOG,&event,&local)&&local.x==24&&local.y==19,"actual profile bridge translates shown press");
    event.x=(int16_t)(ox-1);CHECK(!pamiga_input_local(PAMIGA_VIEW_DIALOG,&event,&local),"actual profile bridge suppresses exterior fresh press");
    event.type=HOST_EV_LBUTTONUP;CHECK(pamiga_input_local(PAMIGA_VIEW_PLAY,&event,&local)&&local.frame==0&&local.ch==PI_CH_CAPTURE_LOST,"stale owned release becomes capture-lost instead of map action");
    event.type=HOST_EV_LBUTTONDOWN;event.frame=PI_FRAME_WINDOWS;CHECK(!pamiga_input_local(PAMIGA_VIEW_DIALOG,&event,&local),"wrong-frame fresh press is refused");
    event.type=HOST_EV_KEYUP;CHECK(pamiga_input_local(PAMIGA_VIEW_PLAY,&event,&local)&&local.type==HOST_EV_KEYUP,"physical key release survives view change");
    (void)pamiga_canvas_frame(&child,&damage);CHECK(damage.l==0&&damage.t==0&&damage.r==(int32_t)w&&damage.b==(int32_t)h,"first composed damage covers full extent");
    (void)pamiga_canvas_frame(&child,&damage);CHECK(present_rect_empty(&damage),"unchanged composed frame remains clean");
    pamiga_canvas_fill(&child,25,21,1,1,14);(void)pamiga_canvas_frame(&child,&damage);
    CHECK(!present_rect_empty(&damage)&&damage.l<=ox+25&&damage.t<=oy+21&&damage.r>ox+25&&damage.b>oy+21,"local dirty pixel maps into shown damage");
    pamiga_canvas_palette(&copy,child.rgb);pamiga_canvas_copy(&copy,&child,0,0,320,200,0,0);compare_composite(&copy,before,pw,ph,ox,oy);
    pamiga_canvas_fill(&parent,0,0,(int16_t)w,(int16_t)h,1);pamiga_canvas_fill(&copy,26,22,1,1,5);
    compare_composite(&copy,before,pw,ph,ox,oy);
    pamiga_canvas_free(&child);pamiga_canvas_free(&parent);compare_composite(&copy,before,pw,ph,ox,oy);
    pamiga_canvas_fill(&replacement,0,0,320,200,3);pamiga_canvas_copy(&copy,&replacement,0,0,320,200,0,0);
    CHECK(pamiga_canvas_peek(&copy)->w==320&&pamiga_canvas_peek(&copy)->h==200,"copying true replacement clears prior backdrop");
    pamiga_canvas_free(&copy);pamiga_canvas_free(&replacement);host_free(before);
}
enum Policy { BYPASS,REPLACE,OVERLAY,HOLD_REPLACE,MIXED };
static void policy_bridge(PamigaCanvas *c,int view)
{
    const PresentFrame *f=pamiga_canvas_peek(c);HostEvent event,local;
    native_overlay_bridge_set(c,view);memset(&event,0,sizeof event);event.type=HOST_EV_LBUTTONDOWN;event.frame=PI_FRAME_AMIGA;
    event.x=(int16_t)((f->w-c->width)/2+10);event.y=(int16_t)((f->h-c->height)/2+11);
    CHECK(pamiga_input_local(view,&event,&local)&&local.x==10&&local.y==11,"actual input bridge accepts representative coordinates for every view ID");
}
static void policies(void)
{
    static const unsigned policy[]={BYPASS,REPLACE,REPLACE,REPLACE,REPLACE,BYPASS,REPLACE,REPLACE,OVERLAY,OVERLAY,REPLACE,HOLD_REPLACE,HOLD_REPLACE,REPLACE,REPLACE,HOLD_REPLACE,HOLD_REPLACE,HOLD_REPLACE,MIXED,REPLACE};
    unsigned i;PamigaCanvas parent,local,page;int16_t x,y;
    CHECK(sizeof policy/sizeof policy[0]==PAMIGA_VIEW_SLOTS+1u,"policy inventory enumerates all native views");
    CHECK(pamiga_canvas_init(&parent,600,400)&&pamiga_canvas_init(&local,320,200)&&pamiga_canvas_init(&page,320,200),"view policy fixtures initialize");pattern(&parent,5,16);
    for(i=0;i<sizeof policy/sizeof policy[0];i++){
        if(policy[i]==BYPASS){x=550;y=350;CHECK(pamiga_canvas_point(&parent,&x,&y)&&x==550&&y==350,"uncomposed full-size representative remains unshifted");policy_bridge(&parent,(int)i);continue;}
        CHECK(pamiga_canvas_capture(&local,&parent,PAMIGA_ANCHOR_CENTER),"view captures complete parent before admission");
        if(policy[i]==REPLACE){pamiga_canvas_fill(&local,0,0,320,200,2);CHECK(pamiga_canvas_peek(&local)->w==320,"true full-page view fill detaches backdrop");}
        else if(policy[i]==HOLD_REPLACE){CHECK(pamiga_canvas_peek(&local)->w==600,"pre-ready view hold retains expanded parent");pamiga_canvas_fill(&page,0,0,320,200,4);pamiga_canvas_copy(&local,&page,0,0,320,200,0,0);CHECK(pamiga_canvas_peek(&local)->w==320,"ready complete-page copy replaces pre-ready hold");}
        else{pamiga_canvas_fill(&local,30,40,20,10,7);CHECK(pamiga_canvas_peek(&local)->w==600,"overlay view retains full parent");}
        policy_bridge(&local,(int)i);
    }
    pamiga_canvas_free(&parent);pamiga_canvas_free(&local);pamiga_canvas_free(&page);
}
static void nested_and_palette(void)
{
    PamigaCanvas parent,a,b,name,other;uint32_t *base,*first;unsigned w,h,fw,fh;const PresentFrame *f;const uint8_t *px;int32_t iw,ih;uint8_t rgb[768];int16_t x,y;
    CHECK(pamiga_canvas_init(&parent,600,400)&&pamiga_canvas_init(&a,320,200)&&pamiga_canvas_init(&b,320,200)&&pamiga_canvas_init(&name,600,400)&&pamiga_canvas_init(&other,320,200),"nested fixtures initialize");
    pattern(&parent,8,16);base=snapshot(&parent,&w,&h);CHECK(pamiga_canvas_capture(&a,&parent,PAMIGA_ANCHOR_CENTER),"first nested capture");
    palette(73,fixed_rgb);pamiga_canvas_palette(&a,fixed_rgb);pamiga_canvas_fill(&a,10,10,20,20,9);compare_composite(&a,base,w,h,140,100);
    CHECK(indexed_matches(&a),"different child palette merges without outer recoloring");
    palette(91,fixed_rgb);pamiga_canvas_palette(&a,fixed_rgb);compare_composite(&a,base,w,h,140,100);
    CHECK(indexed_matches(&a),"palette-only update regenerates matching indexed composition");first=snapshot(&a,&fw,&fh);
    CHECK(pamiga_canvas_capture(&b,&a,PAMIGA_ANCHOR_CENTER),"nested child captures composed ancestor");pamiga_canvas_fill(&b,60,50,20,20,3);
    compare_composite(&b,first,fw,fh,140,100);pamiga_canvas_free(&a);pamiga_canvas_free(&parent);compare_composite(&b,first,fw,fh,140,100);
    CHECK(pamiga_canvas_snapshot(&name,&b),"full-size name snapshots shown parent");x=550;y=350;
    CHECK(pamiga_canvas_point(&name,&x,&y)&&x==550&&y==350,"already full-size name has no second offset");
    CHECK(pamiga_canvas_capture(&other,&b,PAMIGA_ANCHOR_ROOT),"independent root context captures ancestor");pamiga_canvas_free(&b);
    CHECK(pamiga_canvas_peek(&name)->w==600&&pamiga_canvas_peek(&other)->w==600,"independent references survive source free");
    pamiga_canvas_fill(&other,0,0,320,200,1);CHECK(pamiga_canvas_peek(&other)->w==320&&pamiga_canvas_peek(&name)->w==600,"resetting one context preserves another");
    pamiga_canvas_free(&other);pamiga_canvas_free(&name);host_free(base);host_free(first);
    CHECK(pamiga_canvas_init(&parent,600,400)&&pamiga_canvas_init(&a,320,200),"overflow fixtures initialize");pattern(&parent,1,256);
    CHECK(pamiga_canvas_capture(&a,&parent,PAMIGA_ANCHOR_CENTER),"overflow parent capture");palette(99,fixed_rgb);pamiga_canvas_palette(&a,fixed_rgb);pamiga_canvas_fill(&a,10,10,10,10,7);
    f=pamiga_canvas_peek(&a);CHECK(f&&f->w==600,"RGB composition survives over256 merged colors");
    CHECK(!pamiga_canvas_indexed(&a,&px,&iw,&ih,rgb),"indexed export refuses more than256 distinct colors");
    pamiga_canvas_free(&a);pamiga_canvas_free(&parent);
}
static void cleared(PamigaCanvas *c)
{
    const PresentFrame *f=pamiga_canvas_peek(c);unsigned i;int zero=1;
    for(i=0;i<320u*200u;i++)if(c->pixels[i])zero=0;
    CHECK(f&&f->w==320&&f->h==200&&zero,"failed capture clears native page and removes stale expanded backdrop");
}
static void failure_and_replacement(void)
{
    PamigaCanvas parent,source,dst,small,invalid;AmigaImage image;
    CHECK(pamiga_canvas_init(&parent,600,400)&&pamiga_canvas_init(&source,320,200)&&pamiga_canvas_init(&dst,320,200)&&pamiga_canvas_init(&small,319,200),"failure fixtures initialize");
    memset(&invalid,0,sizeof invalid);pattern(&parent,3,16);
    CHECK(pamiga_canvas_capture(&dst,&parent,PAMIGA_ANCHOR_CENTER)&&!pamiga_canvas_capture(&dst,NULL,PAMIGA_ANCHOR_CENTER),"NULL capture is refused after a valid prior owner");cleared(&dst);
    CHECK(pamiga_canvas_capture(&dst,&parent,PAMIGA_ANCHOR_CENTER)&&!pamiga_canvas_capture(&dst,&invalid,PAMIGA_ANCHOR_CENTER),"uninitialized source capture is refused");cleared(&dst);
    CHECK(pamiga_canvas_capture(&dst,&parent,PAMIGA_ANCHOR_CENTER)&&!pamiga_canvas_capture(&dst,&small,PAMIGA_ANCHOR_CENTER),"undersized source capture is refused");cleared(&dst);
    pattern(&parent,1,256);CHECK(pamiga_canvas_capture(&source,&parent,PAMIGA_ANCHOR_CENTER),"overflow source captures first parent palette");
    palette(99,fixed_rgb);pamiga_canvas_palette(&source,fixed_rgb);
    CHECK(pamiga_canvas_capture(&dst,&parent,PAMIGA_ANCHOR_CENTER)&&!pamiga_canvas_capture(&dst,&source,PAMIGA_ANCHOR_ROOT),"ROOT capture refuses more than256 actual crop colors");cleared(&dst);
    memset(&image,0,sizeof image);image.width=320;image.height=200;image.pixels=host_alloc(64000);memset(image.pixels,7,64000);
    CHECK(pamiga_canvas_capture(&dst,&parent,PAMIGA_ANCHOR_CENTER),"opaque replacement begins over captured parent");
    pamiga_canvas_image(&dst,&image,0,0,320,200,0,0,PAMIGA_BLIT_OPAQUE);
    CHECK(pamiga_canvas_peek(&dst)->w==320&&pamiga_canvas_peek(&dst)->h==200,"full opaque artwork replaces expanded parent without stale border");
    CHECK(pamiga_canvas_capture(&dst,&parent,PAMIGA_ANCHOR_CENTER),"masked artwork begins over captured parent");
    pamiga_canvas_image(&dst,&image,0,0,320,200,0,0,PAMIGA_BLIT_ZERO);
    CHECK(pamiga_canvas_peek(&dst)->w==600,"masked artwork remains an overlay rather than implicit replacement");
    host_free(image.pixels);pamiga_canvas_free(&small);pamiga_canvas_free(&dst);pamiga_canvas_free(&source);pamiga_canvas_free(&parent);
}
int main(void)
{
    static const unsigned sizes[][2]={{320,200},{600,400},{800,240},{360,600},{601,401}};unsigned i;
    for(i=0;i<sizeof sizes/sizeof sizes[0];i++){size_case(sizes[i][0],sizes[i][1],PAMIGA_ANCHOR_CENTER);size_case(sizes[i][0],sizes[i][1],PAMIGA_ANCHOR_ROOT);}
    policies();nested_and_palette();failure_and_replacement();printf("native_overlay %s: %d checks, %d failures\n",
#ifdef TEST_ATARI
    "Atari",
#else
    "Amiga",
#endif
    checks,failures);return failures?1:0;
}
