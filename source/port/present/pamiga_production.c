/* Native32474 production menu. Candidate IDs, turns and ADM values come
 * from the running core; only layout, labels, pagination and input differ.
 * See docs/amiga-dialog-source-contract.md. No emulated memory writes. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "dos/pdos_charmap.h"
#include "pamiga_profile.h"
#include "pamiga_production.h"
#include "pamiga_place.h"
#include "pamiga_core.h"
static struct {
    int depth,ready,background,city,civ,count,units,page,selected,mouse,drag,pending,action,stage;
    uint32_t table,generation,changes,sent_change,heading_prefix;
    uint16_t window,list;
    uint8_t keys[256];
    uint64_t due,expires;
} g;
int pamiga_production_init(PamigaProduction *p,const PamigaAssets *assets)
{
    if(!p)return 0;memset(p,0,sizeof *p);p->assets=assets;
    return pamiga_canvas_init(&p->canvas,320,200)&&pamiga_canvas_init(&p->base,320,200);
}
void pamiga_production_free(PamigaProduction *p)
{
    if(!p)return;pamiga_canvas_free(&p->canvas);pamiga_canvas_free(&p->base);memset(p,0,sizeof *p);
}
void pamiga_production_reset(void)
{
    uint32_t generation=g.generation+1;memset(&g,0,sizeof g);g.generation=generation;g.pending=g.drag=-1;
}
#if CIV_OBSERVER
static uint16_t control(unsigned id)
{
    uint16_t h;int n=0;
    for(h=w16q_wnd_first(g.window);h&&n++<128;h=w16q_wnd_next(h)) {
        W16qWnd w;if(w16q_wnd(h,&w)&&w.id==id)return h;
    }
    return 0;
}
static int add(uint8_t *dst,uint32_t cap,uint32_t *used,const uint8_t *s,uint32_t n)
{
    if(!s||n>=cap-*used)return 0;memcpy(dst+*used,s,n);*used+=n;dst[*used]=0;return 1;
}
static int literal(PamigaProduction *p,uint8_t *dst,uint32_t cap,uint32_t *used,uint32_t offset)
{
    uint32_t n;const uint8_t *s=pamiga_assets_string(p->assets,16,offset,&n);return add(dst,cap,used,s,n);
}
static int short_heading(PamigaProduction *p,uint8_t text[PAMIGA_MENU_TEXT],uint32_t *used)
{
    const AmigaFont *f=pamiga_assets_font(p->assets,2);uint8_t short_text[132];
    uint32_t old=(uint32_t)strlen((char *)p->heading),prefix=g.heading_prefix,keep,n;
    if(old<prefix+2u||old>*used||old>=sizeof short_text)return 0;
    if(pamiga_text_width(f,p->heading,old-1u)<=229)return 1;
    keep=old-prefix-2u;
    do{
        if(keep)keep--;n=prefix+keep;
        memcpy(short_text,p->heading,n);memcpy(short_text+n,"...?\n",6);n+=5;
        if(pamiga_text_width(f,short_text,n-1u)<=229)break;
    }while(keep);
    if(n>old||pamiga_text_width(f,short_text,n-1u)>229)return 0;
    memmove(text+n,text+old,*used-old+1u);memcpy(text,short_text,n);*used=*used-old+n;return 1;
}
static int build(PamigaProduction *p)
{
    uint8_t text[PAMIGA_MENU_TEXT];uint32_t used=0;int a=0,b=g.count,i,rows=0,font;
    if(g.page==1)b=g.units;
    else if(g.page>=2){a=g.units+28*(g.page-2);b=a+28;if(b>g.count)b=g.count;}
    if(!add(text,sizeof text,&used,p->heading,(uint32_t)strlen((char *)p->heading)))return 0;
    for(i=a;i<b;i++) {
        if(rows>=31||!add(text,sizeof text,&used,(const uint8_t *)" ",1)||
           !add(text,sizeof text,&used,p->label[i],(uint32_t)strlen((char *)p->label[i]))||
           !add(text,sizeof text,&used,(const uint8_t *)"\n",1))return 0;
        p->row[rows++]=(int16_t)i;
    }
    if(g.page) {
        if(rows>=32||!add(text,sizeof text,&used,(const uint8_t *)" ",1)||
           !literal(p,text,sizeof text,&used,g.page==2?0x40u:0x36u))return 0;
        p->row[rows++]=-1;
    }
    font=(g.count+1>20||g.page)?2:1;
    if(!pamiga_menu_build(&p->menu,pamiga_assets_font(p->assets,(unsigned)font),text,used,80,8)||p->menu.items!=rows)return 0;
    if(80+p->menu.width+3>320&&font==1&&
       !pamiga_menu_build(&p->menu,pamiga_assets_font(p->assets,2),text,used,80,8))return 0;
    if(80+p->menu.width+3>320){
        if(!short_heading(p,text,&used)||!pamiga_menu_build(&p->menu,pamiga_assets_font(p->assets,2),text,used,80,8))return 0;
    }
    if(p->menu.items!=rows||80+p->menu.width+3>320)return 0;
    p->menu.height+=2;p->menu.textured=p->menu.external_frame=1;
    g.selected=0;g.generation++;return 1;
}
static int snapshot(PamigaProduction *p)
{
    int i,ok=1,negative=0;uint32_t used=0;uint8_t name[33],folded[96];
    unsigned index;
    if(g.city<0||g.city>=128||g.civ<0||g.civ>7||!g.table||!g.list)return 0;
    g.count=w16q_lb_count(g.list);if(g.count<=0||g.count>72)return 0;
    index=w16q_rd8((vptr_t)(PA_g_cities+28u*(unsigned)g.city+22u),&ok);
    if(!ok||w16q_read((vptr_t)(PA_g_cityNames+32u*index),name,32)!=32)return 0;
    name[32]=0;pdos_fold(name,strlen((char *)name),folded,sizeof folded);
    if(!literal(p,p->heading,sizeof p->heading,&used,0))return 0;g.heading_prefix=used;
    if(!add(p->heading,sizeof p->heading,&used,folded,(uint32_t)strlen((char *)folded))||
       !add(p->heading,sizeof p->heading,&used,(const uint8_t *)"?\n",2))return 0;
    g.units=0;
    for(i=0;i<g.count;i++) {
        char raw[256];const char *suffix;const uint8_t *label;uint32_t n;int code,raw_length;
        code=core_word((g.table&0xffff0000u)|((g.table+2u*(unsigned)(i+1))&65535u),&ok);
        raw_length=w16q_lb_item(g.list,i,raw,sizeof raw);
        if(!ok||code < -45||code>27||raw_length<0||raw_length>=(int)sizeof raw-1)return 0;
        if(code>=0){if(negative)return 0;g.units++;}else negative=1;
        label=pamiga_assets_string(p->assets,113,code>=0?0xea8u+34u*(unsigned)code:0x918u+30u*(unsigned)-code,&n);
        suffix=strstr(raw," (");if(!suffix||strlen(suffix)>=sizeof folded-1)return 0;
        used=0;
        if(raw[0]=='*'&&!add(p->label[i],sizeof p->label[i],&used,(const uint8_t *)"*",1))return 0;
        if(!add(p->label[i],sizeof p->label[i],&used,label,n))return 0;
        /* Core1170:07C7/0B3C/0C4D has already computed these values. Preserve
         * its entire numeric suffix; do not duplicate production rules. */
        for(n=0;suffix[n];n++)if((unsigned char)suffix[n]<32u||(unsigned char)suffix[n]>126u)return 0;
        pdos_fold((const uint8_t *)suffix,strlen(suffix),folded,sizeof folded);
        if(!add(p->label[i],sizeof p->label[i],&used,folded,(uint32_t)strlen((char *)folded)))return 0;
        p->code[i]=(int16_t)code;
    }
    g.page=g.count+1>30?1:0;
    return build(p);
}
static int active(void)
{
    W16qWnd w;
    return g.ready&&g.depth==1&&w16q_active()==g.window&&w16q_wnd(g.window,&w)&&w.shown&&w.enabled;
}
static int click(uint16_t h,HostEvent *out,int max)
{
    W16qWnd w;W16qRgn vis;W16Rect r;int x,y;
    if(max<3||!h||!w16q_wnd(h,&w)||!w.shown||!w.enabled||w16q_wnd_vis(h,&vis)!=0||!vis.n)return 0;
    r=vis.r[0];if(r.l>=r.r||r.t>=r.b)return 0;
    x=(r.l+r.r)/2;y=(r.t+r.b)/2;
    if(h==g.list) {
        /* Focus a real item, never the empty lower half of a short list.
         * user_listbox.c emits OBS_LB_SELECT even if this row was selected. */
        x=w.cr.l+2;y=w.cr.t+1;
        if(x<r.l||x>=r.r||y<r.t||y>=r.b)return 0;
    }
    return core_click_at(x,y,out);
}
static int key(unsigned vk,HostEvent *out,int max)
{
    if(max<2)return 0;memset(out,0,2u*sizeof *out);
    out[0].type=HOST_EV_KEYDOWN;out[0].vk=(uint16_t)vk;out[0].scan=(uint16_t)(vk==38?0x148u:0x150u);
    out[1]=out[0];out[1].type=HOST_EV_KEYUP;return 2;
}
static void queue(PamigaProduction *p,int action,int delayed)
{
    uint64_t now=pamiga_now_us();g.pending=p->row[g.selected];g.action=action;g.stage=0;
    if(g.pending<0&&action!=102){
        int next=g.page==1?2:g.units+28*(g.page-1)<g.count?g.page+1:1;
        g.action=2000+next;
    }
    g.due=now+(delayed?400000u:0u);g.expires=now+5000000u;
    /* -1 is idle; local More and cancellation need no core row. */
    if(g.pending<0)g.pending=0;
}
#endif
void pamiga_production_probe(PamigaProduction *p,const ObsProbe *probe,const PamigaCanvas *background)
{
#if CIV_OBSERVER
    if(probe->id==OBS_P_ChooseCityProduction) {
        if(probe->phase==OBS_ENTER) {
            g.depth++;
            if(g.depth==1) {
                g.civ=w16q_arg16(probe,0);g.city=w16q_arg16(probe,1);
                g.table=(probe->arg_base&0xffff0000u)|((probe->arg_base-236u)&65535u);
                g.ready=0;g.pending=g.drag=-1;g.window=g.list=0;g.background=background!=NULL;g.generation++;
                if(background){pamiga_canvas_palette(&p->base,background->rgb);pamiga_canvas_copy(&p->base,background,0,0,320,200,0,0);}
            }
        } else {
            OBS_AT_EXIT(OBS_P_ChooseCityProduction);
            if(g.depth==1){g.ready=g.background=0;g.table=0;g.pending=g.drag=-1;g.window=g.list=0;}
            if(g.depth>0)g.depth--;
        }
    }
    if(probe->id==OBS_P_RunModalDialogLoop && probe->ra==0x11701c27u && g.depth==1) {
        if(probe->phase==OBS_ENTER) {
            int ok=1;g.window=(uint16_t)core_word(w16q_arg32(probe,0),&ok);g.list=control(104);
            g.pending=g.drag=-1;g.ready=ok&&g.background&&snapshot(p);g.generation++;
        } else {OBS_AT_EXIT(OBS_P_RunModalDialogLoop);g.ready=0;g.pending=g.drag=-1;}
    }
#else
    (void)p;(void)probe;(void)background;
#endif
}
void pamiga_production_event(const ObsEvent *e)
{
    if(e->type==OBS_WND_DESTROY&&(e->hwnd==g.window||e->hwnd==g.list)){g.ready=0;g.pending=g.drag=-1;g.window=g.list=0;}
    if(e->type==OBS_LB&&e->hwnd==g.list)g.changes++;
}
int pamiga_production_draw(PamigaProduction *p)
{
#if CIV_OBSERVER
    const AmigaImage *art;int x,y,w,h;uint32_t n;const uint8_t *s;
    if(!active())return 0;
    pamiga_canvas_palette(&p->canvas,p->base.rgb);pamiga_canvas_copy(&p->canvas,&p->base,0,0,320,200,0,0);
    art=pamiga_assets_image(p->assets,"sp299.pix");w=p->menu.width;h=p->menu.height;
    if(!pamiga_place_dialog(&p->canvas,&p->base,g.window,p->menu.x,p->menu.y,w+3,h+3,PAMIGA_PLACE_WINDOW))return 0;
    for(y=0;y<h;y+=16)for(x=0;x<w;x+=32)
        pamiga_canvas_image(&p->canvas,art,288,120,(int16_t)(w-x<32?w-x:32),(int16_t)(h-y<16?h-y:16),
                           (int16_t)(p->menu.x+1+x),(int16_t)(p->menu.y+1+y),PAMIGA_BLIT_OPAQUE);
    pamiga_menu_frame(&p->canvas,p->menu.x,p->menu.y,p->menu.width,p->menu.height,0);
    s=pamiga_assets_string(p->assets,39,0x96,&n);
    pamiga_canvas_text(&p->canvas,pamiga_assets_font(p->assets,2),(int16_t)(p->menu.x+w-74),
                       (int16_t)(p->menu.y+h-4),s,n,10,0,0);
    pamiga_menu_draw(&p->canvas,&p->menu,g.selected);p->generation=g.generation;return 1;
#else
    (void)p;return 0;
#endif
}
int pamiga_production_owned(const HostEvent *e)
{
    return ((e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_KEYUP)&&g.keys[e->vk&255u])||
           (g.mouse&&(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
int pamiga_production_filter(PamigaProduction *p,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    int row=pamiga_menu_hit(&p->menu,e->x,e->y);(void)out;(void)max;
    if(e->type==HOST_EV_KEYUP){g.keys[e->vk&255u]=0;return 0;}
    if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->type==HOST_EV_LBUTTONUP) {
        g.mouse&=~1;
        if(active()&&pamiga_view()==PAMIGA_VIEW_PRODUCTION&&present_profile_visible()==PRESENT_PROFILE_AMIGA&&
           e->frame==PI_FRAME_AMIGA&&e->ch!=PI_CH_CAPTURE_LOST&&g.drag>=0&&row>=0&&g.pending<0) {
            g.selected=row;g.generation++;queue(p,101,1);
        }
        g.drag=-1;return 0;
    }
    if(!active()||e->frame!=PI_FRAME_AMIGA||pamiga_view()!=PAMIGA_VIEW_PRODUCTION||g.pending>=0)return 0;
    if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN) {
        if(e->type==HOST_EV_RBUTTONDOWN){g.mouse|=2;queue(p,103,1);return 0;}
        g.mouse|=1;g.drag=row;if(row>=0){g.selected=row;g.generation++;}return 0;
    }
    if(e->type==HOST_EV_MOUSEMOVE&&(g.mouse&1)&&row>=0){g.selected=row;g.generation++;return 0;}
    if(e->type==HOST_EV_KEYDOWN) {
        unsigned vk=e->vk&255u;int i;if(g.keys[vk])return 0;g.keys[vk]=1;
        if(vk==27)queue(p,102,0);
        else if(vk==112)queue(p,103,1);
        else if(vk==13||vk==32)queue(p,101,1);
        else if(vk==38&&g.selected>0)g.selected--;
        else if(vk==40&&g.selected+1<p->menu.items)g.selected++;
        else for(i=0;i<p->menu.lines;i++) {
            const PamigaMenuLine *l=&p->menu.line[i];int ch;
            if(l->item<=g.selected||l->length<2)continue;
            ch=p->menu.text[l->offset+1];if(ch>='a'&&ch<='z')ch-=32;
            if(ch==(int)vk){g.selected=l->item;break;}
        }
        g.generation++;
    }
    return 0;
#else
    (void)p;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_production_release(PamigaProduction *p,HostEvent *out,int max)
{
#if CIV_OBSERVER
    uint64_t now=pamiga_now_us();int n,sel;
    if(g.pending<0)return 0;
    if(!active()||pamiga_view()!=PAMIGA_VIEW_PRODUCTION||present_profile_visible()!=PRESENT_PROFILE_AMIGA||now>=g.expires){g.pending=-1;return 0;}
    if(now<g.due)return 0;
    if(g.action>=2000){g.page=g.action-2000;g.ready=build(p);g.pending=-1;return 0;}
    if(g.action==102){g.pending=-1;return click(control(102),out,max);}
    if(g.stage==0) {
        if(w16q_focus()!=g.list) {
            n=click(g.list,out,max);if(n){g.stage=2;g.sent_change=g.changes;}return n;
        }
        g.stage=1;
    }
    if(w16q_focus()!=g.list)return 0;
    if(g.stage==2&&g.changes==g.sent_change)return 0;
    sel=w16q_lb_sel(g.list);
    if(sel==g.pending){g.pending=-1;return click(control((unsigned)g.action),out,max);}
    n=key(sel>g.pending?38u:40u,out,max);if(n){g.stage=2;g.sent_change=g.changes;}return n;
#else
    (void)p;(void)out;(void)max;return 0;
#endif
}
