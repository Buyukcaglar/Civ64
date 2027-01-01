/* Native spaceship display, HUNK93 A4000/A4288/A4DB6, HUNK94 tables.
 * The shared core owns layout, connectivity, statistics and the launch action.
 * Only its completed semantic draws are translated to the Amiga presentation. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "input.h"
#include "dos/pdos_charmap.h"
#include "pamiga_profile.h"
#include "pamiga_space.h"
#include "pamiga_fx.h"
#include "pamiga_core.h"
static struct {
    int active,collecting,valid,ready,civ,ticks,waiting,sent,stars_ready,redraw,mouse,closing;
    uint16_t window,button,under,close_window;
    uint8_t keys[256],x[20],y[20];
    uint32_t seed,steps;
    uint64_t last,close_start;
} g;
static unsigned be16(const uint8_t *b){return ((unsigned)b[0]<<8)|b[1];}
int pamiga_space_init(PamigaSpace *s,const PamigaAssets *assets)
{
    const uint8_t *h;uint32_t n;int i,j;
    if(!s)return 0;memset(s,0,sizeof *s);
    if(!pamiga_map_art_init(&s->art,assets))return 0;
    s->docker=pamiga_assets_image(assets,"docker.pic");h=pamiga_assets_hunk(assets,94,&n);
    if(!s->docker||!h||n<260||!pamiga_assets_font(assets,1))return 0;
    for(i=0;i<10;i++)for(j=0;j<4;j++)s->rect[i][j]=(int16_t)be16(h+26*i+18+2*j);
    for(i=0;i<10;i++)if(s->rect[i][0]<0||s->rect[i][1]<0||s->rect[i][2]<1||s->rect[i][3]<1||
        s->rect[i][0]+s->rect[i][2]>s->docker->width||s->rect[i][1]+s->rect[i][3]>s->docker->height)return 0;
    return pamiga_canvas_init(&s->work,320,200)&&pamiga_canvas_init(&s->canvas,320,200);
}
void pamiga_space_free(PamigaSpace *s)
{
    if(!s)return;pamiga_canvas_free(&s->work);pamiga_canvas_free(&s->canvas);memset(s,0,sizeof *s);
}
void pamiga_space_reset(void){memset(&g,0,sizeof g);}
#if CIV_OBSERVER
static int string(uint32_t a,uint8_t out[512])
{
    uint8_t raw[128];unsigned i;int ok=1;
    for(i=0;i<sizeof raw;i++){raw[i]=w16q_rd8((vptr_t)((a&0xffff0000u)|((a+i)&65535u)),&ok);if(!ok)return 0;if(!raw[i])break;}
    if(i==sizeof raw)return 0;pdos_fold(raw,i,out,512);return 1;
}
static void fill(PamigaSpace *s,int x,int y,int w,int h,int color)
{pamiga_canvas_fill(&s->work,(int16_t)x,(int16_t)y,(int16_t)w,(int16_t)h,(uint8_t)color);}
static void outline(PamigaSpace *s,int x,int y,int w,int h,int color)
{fill(s,x,y,w+1,1,color);fill(s,x,y+h,w+1,1,color);fill(s,x,y,1,h+1,color);fill(s,x+w,y,1,h+1,color);}
static void text(PamigaSpace *s,const uint8_t *t,int x,int y,int pen,int center)
{
    const AmigaFont *f=pamiga_assets_font(s->art.assets,1);uint32_t n=(uint32_t)strlen((const char *)t);
    if(center)x-=pamiga_text_width(f,t,n)/2;
    pamiga_canvas_text(&s->work,f,(int16_t)x,(int16_t)y,t,n,(uint8_t)pen,0,0);
}
static void part(PamigaSpace *s,int type,int x,int y)
{
    int16_t *r=s->rect[type];pamiga_canvas_image(&s->work,s->docker,r[0],r[1],r[2],r[3],(int16_t)x,(int16_t)y,PAMIGA_BLIT_ZERO);
}
static void seed_stars(void)
{
    int i,ok=1;g.seed=0x414d4947u;
    for(i=0;i<20;i++) {
        int x=core_word(PA_g_starX+2u*(unsigned)i,&ok),y=core_word(PA_g_starY+2u*(unsigned)i,&ok);
        x=(10*x+9)/16;y=(10*y+9)/16;
        if(x<0||x>239||y<8||y>199)ok=0;
        g.x[i]=(uint8_t)x;g.y[i]=(uint8_t)y;g.seed=(g.seed^((unsigned)g.x[i]+256u*g.y[i]))*1664525u+1013904223u;
    }
    g.stars_ready=ok;g.steps=0;g.last=0;
}
static uint16_t control(unsigned id)
{
    uint16_t h;int n=0;for(h=w16q_wnd_first(g.window);h&&n++<128;h=w16q_wnd_next(h)) {
        W16qWnd w;if(w16q_wnd(h,&w)&&w.id==id)return h;
    }return 0;
}
static int admitted(void)
{
    W16qWnd w;return g.active&&g.valid&&g.ready&&g.window&&w16q_active()==g.window&&w16q_wnd(g.window,&w)&&w.shown&&w.enabled;
}
static int close_admitted(void)
{
    W16qWnd w;uint16_t active=w16q_active();
    return g.closing&&present_profile_visible()==PRESENT_PROFILE_AMIGA&&active&&
           (active==g.close_window||active==g.under)&&w16q_wnd(active,&w)&&w.shown&&w.enabled;
}
static int click(uint16_t h,int neutral,HostEvent *out,int max)
{
    W16qWnd w;W16qRgn vis;int i,x,y;
    if(max<3||!h||!w16q_wnd(h,&w)||!w.shown||!w.enabled||w16q_wnd_vis(h,&vis)!=0||!vis.n)return 0;
    x=neutral?w.cr.l+32:(vis.r[0].l+vis.r[0].r)/2;y=neutral?w.cr.t+32:(vis.r[0].t+vis.r[0].b)/2;
    for(i=0;i<vis.n;i++)if(x>=vis.r[i].l&&x<vis.r[i].r&&y>=vis.r[i].t&&y<vis.r[i].b)break;if(i==vis.n)return 0;
    return core_click_at(x,y,out);
}
static void launch_label(PamigaSpace *s)
{
    uint32_t n;const uint8_t *t=pamiga_assets_string(s->art.assets,94,0x29e,&n);
    if(!t){g.valid=0;return;}text(s,t,256,190,0,0);outline(s,242,188,76,9,0);
}
#endif
void pamiga_space_probe(PamigaSpace *s,const ObsProbe *p)
{
#if CIV_OBSERVER
    if(p->id==OBS_P_OpenSpaceshipScreen&&p->phase==OBS_ENTER) {
        /* Keep input-release tombstones across scene lifetimes. */
        g.closing=0;g.close_window=0;g.under=w16q_active();
        g.active=1;g.window=g.button=0;g.ready=g.valid=g.waiting=g.stars_ready=g.sent=0;
    }
    if(p->id==OBS_P_CloseSpaceshipScreen&&p->phase==OBS_ENTER){
        /* A4184 clears the visible page BEFORE loading the gameplay palette
         * and1EF02/7003C(5). Its pen0 stays black for the whole palette fade;
         * this is deliberately not a fade of the old visible ship artwork. */
        g.closing=present_profile_visible()==PRESENT_PROFILE_AMIGA&&admitted();
        g.close_window=g.closing?g.window:0;g.close_start=p->t_us;
        if(g.closing){pamiga_canvas_palette(&s->canvas,s->art.palette->rgb);pamiga_canvas_fill(&s->canvas,0,0,320,200,0);}
        g.active=g.ready=g.waiting=g.collecting=0;return;
    }
    if(!g.active)return;
    if(p->id==OBS_P_EvaluateAndShowSpaceship) {
        if(p->phase==OBS_ENTER) {
            g.civ=w16q_arg16(p,0);g.ticks=w16q_arg16(p,1);g.valid=g.civ>=0&&g.civ<8;
            g.collecting=1;g.ready=g.waiting=g.sent=0;g.button=0;
            pamiga_canvas_palette(&s->work,s->docker->rgb);fill(s,0,0,320,200,0);
        } else {OBS_AT_EXIT(OBS_P_EvaluateAndShowSpaceship);g.collecting=g.waiting=0;}
    }
    if(!g.valid)return;
    if(g.collecting&&p->phase==OBS_ENTER) {
        if(p->id==OBS_P_FillRectLogical&&(p->ra==0x10700413u||p->ra==0x1070075cu)) {
            int color=s->art.primary[g.civ];
            if(p->ra==0x10700413u)fill(s,0,0,320,8,color);
            else {fill(s,240,8,80,192,color);fill(s,0,8,1,192,color);fill(s,0,199,241,1,color);}
        }
        if(p->id==OBS_P_DrawTile&&(p->ra==0x1070055eu||p->ra==0x10700716u)) {
            int i,ok=1,type=-1;uint16_t handle=(uint16_t)w16q_arg16(p,0);
            if(w16q_arg32(p,1)!=PA_g_spaceshipPort){g.valid=0;return;}
            for(i=0;i<10;i++)if((uint16_t)core_word(PA_g_spaceshipPartTiles+2u*(unsigned)i,&ok)==handle)type=i;
            if(!ok||type<0){g.valid=0;return;}
            if(p->ra==0x10700716u){if(type!=5){g.valid=0;return;}part(s,type,152,88);}
            else {
                int x=w16q_arg16(p,3)+24,y=w16q_arg16(p,4)-20;
                if(x<24||x>360||y<0||y>264||x%24||y%24){g.valid=0;return;}
                part(s,type,16*(x/24)-16,16*(y/24)+8);
            }
        }
        if(p->id==OBS_P_FrameRectDoubleDevice&&p->ra==0x1070068au) {
            int x=w16q_arg16(p,0)+24,y=w16q_arg16(p,1)-20,w=w16q_arg16(p,2),h=w16q_arg16(p,3);
            if(x<24||y<0||x%24||y%24||(w!=24&&w!=48)||(h!=24&&h!=48)){g.valid=0;return;}
            outline(s,16*(x/24)-16,16*(y/24)+8,16*(w/24)-1,16*(h/24)-1,12);
        }
        if((p->id==OBS_P_DrawScreenText||p->id==OBS_P_DrawCenteredScreenText)&&(p->ra>>16)==0x1070u) {
            int x=w16q_arg16(p,2),y=w16q_arg16(p,3),color=w16q_arg16(p,4);uint8_t t[512];
            if(!string(w16q_arg32(p,0),t)){g.valid=0;return;}
            if(x==160&&y==1&&p->id==OBS_P_DrawCenteredScreenText)text(s,t,160,1,0,1);
            else if(x==242&&y>=16&&y<=128&&!(y&7))text(s,t,x,y,color==4?12:0,0);
            else g.valid=0;
        }
    }
    if(p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT&&p->ra==0x10700dc2u&&w16q_arg32(p,0)==PA_g_spaceshipPort) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        g.button=control(999);if(g.button)launch_label(s);
        if(!g.stars_ready)seed_stars();g.ready=g.valid;g.collecting=0;g.redraw=1;g.last=0;
    }
    if(p->id==OBS_P_PumpSpaceshipWindowMessage&&p->ra==0x10700e48u) {
        if(p->phase==OBS_ENTER)g.waiting=1;
        else {int ok=1,result;OBS_AT_EXIT(OBS_P_PumpSpaceshipWindowMessage);result=core_word(w16q_arg32(p,2),&ok);if(!ok||result)g.waiting=0;}
    }
#else
    (void)s;(void)p;
#endif
}
void pamiga_space_event(const ObsEvent *e)
{
    if(e->type==OBS_WND_DESTROY&&e->hwnd&&e->hwnd==g.under)g.under=0;
    if(e->type==OBS_WND_DESTROY&&e->hwnd&&e->hwnd==g.close_window)g.close_window=0;
    if(g.active&&e->type==OBS_DLG_CREATE&&e->u.create.tmpl==148&&!g.window)g.window=e->hwnd;
    if(e->type==OBS_WND_DESTROY&&e->hwnd&&e->hwnd==g.window){g.window=0;g.ready=g.waiting=0;}
    if(e->type==OBS_WND_DESTROY&&e->hwnd&&e->hwnd==g.button)g.button=0;
}
int pamiga_space_draw(PamigaSpace *s,uint64_t now)
{
#if CIV_OBSERVER
    int ok=1,launched,period,changed=g.redraw,i;unsigned count=0;
    if(g.closing){
        uint8_t rgb[768];
        if(!close_admitted()){g.closing=0;return 0;}
        if(pamiga_fx_rgb4_out(s->art.palette->rgb,pamiga_fx_ticks(now,g.close_start),2,rgb)){
            g.closing=0;return 0;
        }
        pamiga_canvas_palette(&s->canvas,rgb);return 1;
    }
    if(!admitted())return 0;
    launched=(core_word(PA_g_spaceshipFlags,&ok)&(1<<g.civ))!=0;if(!ok)return 0;period=launched?40000:80000;
    if(!g.last)g.last=now;
    while(g.stars_ready&&now>=g.last+(unsigned)period&&count++<32) {
        g.last+=(unsigned)period;
        for(i=0;i<20;i++) {
            unsigned x=g.x[i]+((i&3)==0?2u:(i&3)==1?1u:g.steps&1u);
            if(x>=240){x=1;g.seed=g.seed*1664525u+1013904223u;g.y[i]=(uint8_t)(8u+((g.seed>>16)%192u));}g.x[i]=(uint8_t)x;
        }g.steps++;changed=1;
    }
    if(count>32)g.last=now;
    if(changed) {
        pamiga_canvas_palette(&s->canvas,s->work.rgb);pamiga_canvas_copy(&s->canvas,&s->work,0,0,320,200,0,0);
        for(i=0;i<20&&g.stars_ready;i++) {
            unsigned at=(unsigned)g.y[i]*320u+g.x[i];
            if(s->canvas.pixels[at]==0)pamiga_canvas_fill(&s->canvas,g.x[i],g.y[i],1,1,(uint8_t)((i&3)==0?7:(i&3)==1?3:8));
        }g.redraw=0;
    }return 1;
#else
    (void)s;(void)now;return 0;
#endif
}
int pamiga_space_owned(const HostEvent *e)
{return((e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_KEYUP)&&g.keys[e->vk&255u])||(g.mouse&&(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));}
int pamiga_space_filter(PamigaSpace *s,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    unsigned vk=e->vk&255u;int launch=0,n;(void)s;
    if(e->type==HOST_EV_KEYUP){g.keys[vk]=0;return 0;}
    if(e->type==HOST_EV_LBUTTONUP){g.mouse&=~1;return 0;}if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->frame!=PI_FRAME_AMIGA||pamiga_view()!=PAMIGA_VIEW_SPACE||present_profile_visible()!=PRESENT_PROFILE_AMIGA||
       (!admitted()&&!close_admitted()))return 0;
    if(e->type==HOST_EV_KEYDOWN){if(g.keys[vk])return 0;g.keys[vk]=1;if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;launch=(e->ch&127u)=='l';}
    else if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN){g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;launch=e->type==HOST_EV_LBUTTONDOWN&&e->x>242&&e->y>=190;}
    else return 0;
    if(g.closing)return 0;
    if(!g.waiting||g.sent||g.ticks>0)return 0;
    n=click(launch&&g.button?g.button:g.window,!(launch&&g.button),out,max);if(n)g.sent=1;return n;
#else
    (void)s;(void)e;(void)out;(void)max;return 0;
#endif
}
