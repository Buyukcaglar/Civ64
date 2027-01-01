/* Common native modal placement through the real modal/canvas/place code.
 * Controlled queries only: no game, original runtime, or desktop automation. */
#define TEST_OVERLAY_STAGE 1
#define main unused_modal_fixture_main
#define w16q_screen base_screen
#define w16q_desktop base_desktop
#define w16q_lb_count base_lb_count
#define w16q_lb_sel base_lb_sel
#define w16q_lb_top base_lb_top
#define w16q_lb_item base_lb_item
#define w16q_msgbox base_msgbox
#define pmap_src_live base_map_src_live
#include "../native/test_native_modal.c"
#undef main
#undef w16q_screen
#undef w16q_desktop
#undef w16q_lb_count
#undef w16q_lb_sel
#undef w16q_lb_top
#undef w16q_lb_item
#undef w16q_msgbox
#undef pmap_src_live
static int32_t screen_width=640,screen_height=400;
static int list_fixture,msg_fixture,map_fixture;
static W16qMsgBox message;
static PmapSrc map_source;
static uint8_t units[2][12];
static PamigaModal *input_owner;
const uint8_t *w16q_screen(int32_t *w,int32_t *h){static uint8_t p;*w=screen_width;*h=screen_height;return &p;}
uint16_t w16q_desktop(void){return 7;}
int w16q_lb_count(uint16_t h){return list_fixture&&h==2?3:-1;}
int w16q_lb_sel(uint16_t h){return list_fixture&&h==2?0:-1;}
int w16q_lb_top(uint16_t h){(void)h;return 0;}
int w16q_lb_item(uint16_t h,int i,char *b,int n){if(!list_fixture||h!=2||i<0||i>=3||n<8)return -1;strcpy(b,"Rome");return 4;}
int w16q_msgbox(uint16_t h,W16qMsgBox *b){if(!msg_fixture||h!=1)return 0;*b=message;return 1;}
const PmapSrc *pmap_src_live(void){return map_fixture?&map_source:NULL;}
static const uint8_t *stack_unit(const PmapSrc *s,int c,int u){(void)s;(void)c;return u>=0&&u<2?units[u]:NULL;}
static const uint8_t *stack_city(const PmapSrc *s,int i){(void)s;(void)i;return NULL;}
static const char *stack_name(const PmapSrc *s,int i){(void)s;(void)i;return "";}
#pragma warning(push)
#pragma warning(disable:4459)
#include MODAL_SOURCE
#pragma warning(pop)
#ifndef TEST_ATARI
uint64_t pamiga_now_us(void){return w16q_now_us();}
#endif
void native_overlay_bridge_set(PamigaCanvas *canvas,int view){(void)canvas;(void)view;}
int pamiga_input_local(int view,const HostEvent *event,HostEvent *local)
{(void)view;*local=*event;return input_owner&&pamiga_canvas_point(pamiga_modal_canvas(input_owner),&local->x,&local->y);}
static void owner(PamigaModal *m,PamigaCanvas *parent,unsigned tmpl,int with_edit,W16Rect r)
{
    setup(m,tmpl,with_edit);list_fixture=msg_fixture=map_fixture=0;wnd[1].wr=wnd[1].cr=r;
    wnd[7].hwnd=7;wnd[7].shown=wnd[7].enabled=1;wnd[7].wr=wnd[7].cr=(W16Rect){0,0,(int16_t)screen_width,(int16_t)screen_height};
    CHECK(pamiga_canvas_capture(&m->base,parent,PAMIGA_ANCHOR_CENTER),"owner retains full parent");
    input_owner=m;
}
static void position(PamigaModal *m,PamigaCanvas *parent,int x,int y,int w,int h,int map,const char *label)
{
    PamigaCanvas *c=pamiga_modal_canvas(m);const PresentFrame *f=c?pamiga_canvas_peek(c):NULL,*p=pamiga_canvas_peek(parent);
    int left=x+(parent->width-320)/2,top=y+(parent->height-200)/2,xx,yy,unchanged=1;
    if(map){left=(int)((int64_t)((wnd[1].wr.l+wnd[1].wr.r)/2)*parent->width/screen_width)-w/2;
        top=(int)((int64_t)((wnd[1].wr.t+wnd[1].wr.b)/2)*parent->height/screen_height)-h/2;
        if(left>parent->width-w)left=parent->width-w;if(top>parent->height-h)top=parent->height-h;
        if(left<0)left=0;if(top<0)top=0;}
    checks++;if(!c||c->origin_x+x!=left||c->origin_y+y!=top){failures++;printf("FAIL %s anchor expected%d,%d got%d,%d\n",label,left,top,c?c->origin_x+x:-999,c?c->origin_y+y:-999);}
    CHECK(f&&f->w==parent->width&&f->h==parent->height,"dialog retains complete parent dimensions");
    if(f&&p&&f->w==p->w&&f->h==p->h)for(yy=0;yy<f->h;yy++)for(xx=0;xx<f->w;xx++)
        if((xx<left||xx>=left+w||yy<top||yy>=top+h)&&f->px[yy*f->w+xx]!=p->px[yy*p->w+xx])unchanged=0;
    CHECK(unchanged,"pixels outside actual modal bounds remain exact parent pixels");
    if(c&&g.nhit){HostEvent in,local;ModalHit *hitbox=&g.hit[g.nhit-1];
        memset(&in,0,sizeof in);in.type=HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;
        in.x=(int16_t)(c->origin_x+hitbox->x+hitbox->w/2);in.y=(int16_t)(c->origin_y+hitbox->y+hitbox->h/2);
        (void)pamiga_input_local(PAMIGA_VIEW_MODAL,&in,&local);
        CHECK(point(local.x,local.y)==g.nhit-1,"composed pointer transforms back into actual modal hit region");}
}
static void cases(PamigaModal *m,PamigaCanvas *parent,W16Rect r)
{
    ModalWindow *v;int kind;ModalMenu *a;
    for(kind=1;kind<=2;kind++){
        owner(m,parent,135,0,r);v=window(1);v->body_ready=1;v->note_kind=kind;v->note_rows=1;
        strcpy(v->body,"FIRST ADVICE");strcpy(v->title,"Civilization Note");
        CHECK(pamiga_modal_draw(m),"Advice/Error native frame draws");position(m,parent,56,16,209,17,parent->map_frame,"note");
    }
    owner(m,parent,135,0,r);v=window(1);v->body_ready=1;v->note_kind=3;strcpy(v->body,"HELP CONTENT");strcpy(v->title,"TOPIC");
    CHECK(pamiga_modal_draw(m),"native Help page draws");
    if(parent->map_frame)position(m,parent,0,0,320,200,1,"gameplay Help");
    else {PamigaCanvas *c=pamiga_modal_canvas(m);const PresentFrame *f=pamiga_canvas_peek(c);
        CHECK(f&&f->w==320&&f->h==200&&!c->map_frame,"N Help remains source full-screen replacement");}
    owner(m,parent,132,0,r);CHECK(pamiga_modal_draw(m),"generic form draws");
    {ModalHit *h=&g.hit[g.nhit-1];position(m,parent,h->x,h->y,h->w,h->h,parent->map_frame,"form");}
    owner(m,parent,131,0,r);list_fixture=1;wnd[2].hwnd=2;wnd[2].parent=1;wnd[2].shown=wnd[2].enabled=1;strcpy(wnd[2].cls,"LISTBOX");
    CHECK(pamiga_modal_draw(m),"Find City draws");position(m,parent,64,8,227,45,parent->map_frame,"find city");
    owner(m,parent,0,0,r);msg_fixture=1;strcpy(wnd[1].cls,"#MsgBox");wnd[1].text[0]=0;
    memset(&message,0,sizeof message);message.hwnd=1;message.nlines=1;strcpy(message.line[0],"Message");message.nbtn=1;
    strcpy(message.btn[0].label,"OK");message.btn[0].hwnd=2;message.btn[0].id=101;m->popup_parent=parent;
    CHECK(pamiga_modal_draw(m),"message box draws");
    {int x=(320-39)/2,y=(200-35)/2;if(!parent->map_frame){
        int nx=10*(r.l-(screen_width-512)/2)+9,ny=10*(r.t-(screen_height-320)/2)+9;
        x=nx/16-(nx<0&&nx%16!=0);y=(ny/16-(ny<0&&ny%16!=0))&~1;
        if(x>281)x=281;if(x<0)x=0;if(y>165)y=164;if(y<0)y=0;}
     position(m,parent,x,y,39,35,parent->map_frame,"message box");}
    owner(m,parent,141,0,r);map_fixture=1;g.unit_first=0;g.unit_civ=1;wnd[1].cr=(W16Rect){0,0,200,76};
    CHECK(pamiga_modal_draw(m),"unit stack draws");position(m,parent,100,80,123,40,parent->map_frame,"stack");
    owner(m,parent,0,1,r);
    {ObsProbe p;memset(&p,0,sizeof p);p.id=OBS_P_PromptCityName;p.phase=OBS_ENTER;pamiga_modal_probe(m,&p,parent);register_dialog(137);}
    CHECK(pamiga_modal_draw(m),"founding city name draws");position(m,parent,80,80,161,33,parent->map_frame,"city name");
    if(parent->map_frame){wnd[1].wr=(W16Rect){20,20,140,100};CHECK(pamiga_modal_draw(m),"city name invalidates cache after core-window move");position(m,parent,80,80,161,33,1,"moved city name");}
    owner(m,parent,136,0,r);g.depth=1;a=&g.menu[0];memset(a,0,sizeof *a);a->valid=a->ready=1;a->window=1;a->picture=-1;a->n=1;
    strcpy(a->title,"Choose");strcpy(a->item[0],"Option");a->origin_valid=1;a->origin_x=100;a->origin_y=80;
    CHECK(pamiga_canvas_capture(&m->stack[0],parent,PAMIGA_ANCHOR_CENTER),"menu parent capture");
    CHECK(pamiga_modal_draw(m),"ordinary MenuZ draws");
    {PamigaMenu menu;CHECK(pamiga_menu_build(&menu,&font,(const uint8_t *)"Choose\n Option\n",15,0,0),"independent native menu metrics");
     position(m,parent,100,80,menu.width+3,menu.height+3,parent->map_frame,"menu");}
    a->picture=0;CHECK(pamiga_modal_draw(m),"portrait MenuZ draws");
    position(m,parent,58,72,133,64,parent->map_frame,"portrait menu including its entire frame");
}
int main(void)
{
    PamigaModal m;PamigaCanvas parent;int mode,i,j;static const int sizes[][2]={{320,200},{600,400},{1024,768}};
    static const W16Rect positions[]={{220,40,420,120},{40,260,240,380},{-80,-40,120,80},{600,360,760,480}};
    atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,7,64000);font.height=8;
    for(i=0;i<256;i++){atlas.rgb[3*i]=(uint8_t)(i*17);atlas.rgb[3*i+1]=(uint8_t)(i*11);atlas.rgb[3*i+2]=(uint8_t)(i*7);}
    CHECK(pamiga_modal_init(&m,(const PamigaAssets *)&fixture),"modal initializes");
    map_source.unit=stack_unit;map_source.city=stack_city;map_source.name=stack_name;
    units[0][10]=1;units[1][10]=255;units[0][11]=units[1][11]=255;
    for(i=0;i<3;i++){CHECK(pamiga_canvas_init(&parent,(unsigned)sizes[i][0],(unsigned)sizes[i][1]),"parent canvas initializes");
        pamiga_canvas_palette(&parent,atlas.rgb);for(j=0;j<sizes[i][0]*sizes[i][1];j++)parent.pixels[j]=(uint8_t)(j%16);
        for(mode=0;mode<2;mode++){parent.map_frame=mode;for(j=0;j<4;j++)cases(&m,&parent,positions[j]);}
        pamiga_canvas_free(&parent);}
    pamiga_modal_free(&m);host_free(atlas.pixels);
    printf("modal_placement %s: %d checks, %d failures\n",
#ifdef TEST_ATARI
           "Atari",
#else
           "Amiga",
#endif
           checks,failures);return failures?1:0;
}
