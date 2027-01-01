/* Native Civilopedia, read-only core bridge. Windows owns entry actions;
 * native More and terrain's extra page are local presentation actions. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "pamiga_profile.h"
#include "dos/pdos_charmap.h"
#include "pamiga_pedia.h"
#include "pamiga_fx.h"
#include "pamiga_core.h"
static struct {
    int section,entry,page,valid,display,hold,waiting,cat,item,nopic,option,has_a,second,terrain_turn,auto_wait;
    int sec_cat,start,selected,index_dirty,list_ready,pending,stage,mouse;
    uint16_t list_dialog,entry_dialog,page_dialog,list,hold_window;
    uint32_t changes,sent_change;
    uint8_t keys[256];uint64_t expires;
    int entry_fade,fade_action,fade_sent,fade_done;
    uint16_t fade_window;
    uint64_t entry_start,fade_start;
    uint8_t entry_rgb[768],fade_rgb[768],fade_output[768];
} g;
int pamiga_pedia_init(PamigaPedia *p,const PamigaAssets *assets)
{
    if(!p)return 0;memset(p,0,sizeof *p);
    return pamiga_pedia_art_init(&p->art,assets)&&pamiga_canvas_init(&p->canvas,320,200)&&
           pamiga_canvas_init(&p->index,320,200)&&pamiga_canvas_init(&p->prior,320,200);
}
void pamiga_pedia_free(PamigaPedia *p)
{
    if(!p)return;pamiga_canvas_free(&p->canvas);pamiga_canvas_free(&p->index);
    pamiga_canvas_free(&p->prior);memset(p,0,sizeof *p);
}
void pamiga_pedia_reset(void){memset(&g,0,sizeof g);g.pending=g.selected=-1;}
#if CIV_OBSERVER
static uint8_t byte(uint32_t address,int *ok){int valid=1;uint8_t v=w16q_rd8((vptr_t)address,&valid);*ok=*ok&&valid;return v;}
static uint32_t pointer(uint32_t address,int *ok){int valid=1;uint32_t v=w16q_rd32((vptr_t)address,&valid);*ok=*ok&&valid;return v;}
static int string(uint32_t address,uint8_t *out,unsigned capacity)
{
    unsigned i;int ok=1;for(i=0;i<capacity;i++) {
        out[i]=w16q_rd8((vptr_t)((address&0xffff0000u)|((address+i)&65535u)),&ok);
        if(!ok)return 0;if(!out[i])return 1;
    }
    return 0;
}
static uint16_t control(uint16_t window,unsigned id)
{
    uint16_t h;unsigned n=0;
    for(h=w16q_wnd_first(window);h&&n++<128;h=w16q_wnd_next(h)){W16qWnd w;if(w16q_wnd(h,&w)&&w.id==id)return h;}
    return 0;
}
static int own_window(uint16_t window)
{
    W16qWnd w;return window&&w16q_active()==window&&w16q_wnd(window,&w)&&w.shown&&w.enabled;
}
static void index_build(PamigaPedia *p)
{
    pdos_pedia_index_build(&p->art.data,g.sec_cat,g.start,&p->ix);g.index_dirty=1;g.selected=-1;
}
static int page_draw(PamigaPedia *p,int second)
{
    int valid;g.second=second;valid=pamiga_pedia_page_draw(&p->canvas,&p->art,g.cat,g.item,g.nopic,g.option,second,&g.has_a);
    if(valid&&g.entry_fade==1) {
        pamiga_canvas_copy(&p->canvas,&p->prior,0,0,320,200,0,0);pamiga_canvas_palette(&p->canvas,g.entry_rgb);
    }else if(valid&&g.entry_fade==2)g.entry_fade=0;
    return valid;
}
static int snapshot(PamigaPedia *p)
{
    int ok=1,source=-1,human=core_word(PA_g_humanPlayer,&ok);uint8_t raw[32];
    if(human<0||human>7)return 0;p->art.data.human=(int16_t)human;
    if(g.cat==0)source=(int8_t)byte(PA_g_advanceSource+72u*(unsigned)human+(unsigned)g.item,&ok);
    if(source < -2||source>7)return 0;p->art.data.source=(int8_t)source;p->art.data.source_name[0]=0;
    if(source>0) {
        if(!string(PA_g_civPluralNames+32u*(unsigned)source,raw,sizeof raw))return 0;
        if(pdos_fold(raw,strlen((char *)raw),p->art.data.source_name,sizeof p->art.data.source_name)>=sizeof p->art.data.source_name-1)return 0;
    }
    g.option=(core_word(PA_g_gameOptions,&ok)&64)!=0;return ok;
}
static int pick(PamigaPedia *p,int k)
{
    int16_t ids[5],ends[5];int count,ok=1,pos,i,n;uint32_t base;uint8_t original[128];
    for(i=0;i<5;i++){ids[i]=(int16_t)core_word(PA_g_pediaSectionIds+2u*(unsigned)i,&ok);ends[i]=(int16_t)core_word(PA_g_pediaSectionEnds+2u*(unsigned)i,&ok);}
    count=core_word(PA_g_pediaEntryCount,&ok);if(!ok||count<1||count>256||k<0||k>=p->ix.n)return -1;
    pos=pdos_pedia_core_pos(p->ix.icat[k],p->ix.item[k],ids,ends,count);if(pos<0)return -1;
    base=pointer(PA_g_pediaItemsCopy,&ok);
    base=pointer((base&0xffff0000u)|((base+4u*(unsigned)pos)&65535u),&ok);
    if(!ok||!string(base,original,sizeof original))return -1;
    n=w16q_lb_count(g.list);if(n<1||n>256)return -1;
    for(i=0;i<n;i++){char text[128];int size=w16q_lb_item(g.list,i,text,sizeof text);if(size<0||size>=127)return -1;if(strcmp(text,(char *)original)==0)return i;}
    return -1;
}
static int key(HostEvent *out,int max,unsigned vk,unsigned ch)
{
    if(max<2)return 0;memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;out[0].vk=(uint16_t)vk;
    out[0].scan=(uint16_t)(vk==13?28u:vk==38?0x148u:0x150u);out[0].ch=(uint16_t)(ch?0x8000u|ch:0);
    out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;return 2;
}
static int click(uint16_t h,HostEvent *out,int max)
{
    W16qWnd w;W16qRgn vis;W16Rect r;int x,y;
    if(max<3||!h||!w16q_wnd(h,&w)||!w.shown||!w.enabled||w16q_wnd_vis(h,&vis)!=0||!vis.n)return 0;
    r=vis.r[0];x=(r.l+r.r)/2;y=(r.t+r.b)/2;
    if(h==g.list){x=w.cr.l+2;y=w.cr.t+1;}
    if(x<r.l||x>=r.r||y<r.t||y>=r.b)return 0;
    return core_click_at(x,y,out);
}
static void queue(PamigaPedia *p,int k)
{
    int row=pick(p,k);if(row<0){g.list_ready=0;return;}g.pending=row;g.stage=0;g.expires=pamiga_now_us()+5000000u;
}
static void fade(PamigaPedia *p,int action,uint16_t window)
{
    g.fade_action=action;g.fade_window=window;g.fade_start=pamiga_now_us();g.fade_done=g.fade_sent=0;
    memcpy(g.fade_rgb,p->canvas.rgb,768);memcpy(g.fade_output,p->canvas.rgb,768);
}
#endif
void pamiga_pedia_advance(PamigaPedia *p,uint64_t now)
{
#if CIV_OBSERVER
    if(!p)return;
    if(g.entry_fade) {
        int live=g.page?g.valid&&own_window(g.page_dialog):g.entry&&
            (g.entry_dialog?own_window(g.entry_dialog):g.hold_window&&w16q_active()==g.hold_window);
        if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||!live) {
            g.entry_fade=0;if(g.page&&g.valid)(void)page_draw(p,g.second);
            else pamiga_canvas_palette(&p->canvas,p->prior.rgb);
        }else if(g.entry_fade==1) {
            int done=pamiga_fx_rgb4_out(p->prior.rgb,pamiga_fx_ticks(now,g.entry_start),2,g.entry_rgb);
            pamiga_canvas_palette(&p->canvas,g.entry_rgb);
            if(done){g.entry_fade=2;if(g.page&&g.valid)(void)page_draw(p,g.second);}
        }
    }
    if(g.fade_action) {
        int live=g.fade_action==1?g.page&&g.valid&&g.page_dialog==g.fade_window&&(g.waiting||g.fade_sent):
            g.section&&g.list_ready&&g.list_dialog==g.fade_window;
        if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||!live||!own_window(g.fade_window)) {
            g.fade_action=g.fade_sent=g.fade_done=0;pamiga_canvas_palette(&p->canvas,g.fade_rgb);
        }else {
            g.fade_done=pamiga_fx_rgb4_out(g.fade_rgb,pamiga_fx_ticks(now,g.fade_start),2,g.fade_output);
            pamiga_canvas_palette(&p->canvas,g.fade_output);
        }
    }
#else
    (void)p;(void)now;
#endif
}
void pamiga_pedia_probe(PamigaPedia *p,const ObsProbe *probe,const PamigaCanvas *background)
{
#if CIV_OBSERVER
    if(probe->id==OBS_P_ShowCivilopediaSection) {
        if(probe->phase==OBS_ENTER) {
            int section=w16q_arg16(probe,0);g.section=section>=0&&section<=5;g.sec_cat=section-1;g.start=0;g.nopic=0;
            g.list_dialog=g.list=0;g.list_ready=0;g.pending=-1;g.entry_fade=g.fade_action=g.fade_sent=g.fade_done=0;
            if(g.section){pamiga_canvas_palette(&p->index,background?background->rgb:p->art.map.palette->rgb);index_build(p);}
        } else {OBS_AT_EXIT(OBS_P_ShowCivilopediaSection);g.section=g.list_ready=0;g.list_dialog=g.list=0;g.pending=-1;g.fade_action=0;}
    }
    if(probe->id==OBS_P_ShowCivilopediaEntry) {
        if(probe->phase==OBS_ENTER){
            g.entry=1;g.entry_dialog=0;g.nopic=probe->ra==0x11701c69u;g.pending=-1;g.hold=background!=NULL;g.hold_window=w16q_active();
            if(background){pamiga_canvas_palette(&p->canvas,background->rgb);pamiga_canvas_copy(&p->canvas,background,0,0,320,200,0,0);}
            g.entry_fade=background&&pamiga_view()==PAMIGA_VIEW_DIPLOMACY;g.fade_action=0;
            if(g.entry_fade) {
                pamiga_canvas_palette(&p->prior,background->rgb);pamiga_canvas_copy(&p->prior,background,0,0,320,200,0,0);
                memcpy(g.entry_rgb,background->rgb,768);g.entry_start=pamiga_now_us();
            }
        }
        else {OBS_AT_EXIT(OBS_P_ShowCivilopediaEntry);g.entry=g.page=g.waiting=g.display=g.hold=g.nopic=0;g.entry_dialog=0;g.pending=-1;g.entry_fade=g.fade_action=0;}
    }
    if(probe->id==OBS_P_ShowPediaEntry) {
        if(probe->phase==OBS_ENTER) {
            int ok=1;g.page=1;g.display=g.waiting=g.auto_wait=g.terrain_turn=0;g.pending=-1;g.fade_action=0;
            g.page_dialog=(uint16_t)core_word(w16q_arg32(probe,0),&ok);
            g.valid=ok&&(g.section||g.entry)&&pdos_pedia_from_core(w16q_arg16(probe,4),w16q_arg16(probe,5),&g.cat,&g.item);
            if(g.valid){
                if(g.section&&!g.entry)pamiga_canvas_palette(&p->canvas,p->index.rgb);
                else if(!g.hold)pamiga_canvas_palette(&p->canvas,p->art.map.palette->rgb);
                g.valid=snapshot(p)&&page_draw(p,0);g.display=g.valid;g.terrain_turn=g.valid&&g.cat==3&&g.has_a;
            }
        } else {
            OBS_AT_EXIT(OBS_P_ShowPediaEntry);g.page=g.valid=g.display=g.waiting=g.auto_wait=0;g.page_dialog=0;g.entry_fade=g.fade_action=0;
            if(g.section){index_build(p);g.list_ready=0;}
        }
    }
    if(probe->id==OBS_P_RunPediaModalLoop&&g.page&&g.valid) {
        if(probe->phase==OBS_ENTER) {
            if(probe->ra==0x1068125cu){g.display=g.waiting=1;g.auto_wait=!g.has_a&&g.cat!=3;}
            else if(probe->ra==0x10681b6fu){g.valid=page_draw(p,1);g.display=g.waiting=g.valid;}
        } else {OBS_AT_EXIT(OBS_P_RunPediaModalLoop);g.waiting=g.auto_wait=0;}
    }
#else
    (void)p;(void)probe;(void)background;
#endif
}
void pamiga_pedia_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    W16qWnd w;
    if(e->type==OBS_DLG_CREATE&&e->u.create.tmpl==130) {
        if(g.entry)g.entry_dialog=e->hwnd;else if(g.section)g.list_dialog=e->hwnd;
    }
    if(g.section&&e->type==OBS_WND_SHOW&&w16q_wnd(e->hwnd,&w)&&w.parent==g.list_dialog&&w.id==103&&strcmp(w.cls,"LISTBOX")==0) {
        g.list=e->hwnd;g.list_ready=1;g.pending=-1;
    }
    if(e->type==OBS_WND_HIDE&&e->hwnd==g.list){g.list_ready=0;g.pending=-1;}
    if(e->type==OBS_WND_DESTROY) {
        if(e->hwnd==g.list_dialog||e->hwnd==g.list){g.list_ready=0;g.list=0;g.pending=-1;g.fade_action=0;}
        if(e->hwnd==g.page_dialog||e->hwnd==g.entry_dialog){g.valid=g.waiting=0;g.auto_wait=0;g.entry_fade=g.fade_action=0;}
    }
    if(e->type==OBS_LB&&e->hwnd==g.list)g.changes++;
#else
    (void)e;
#endif
}
int pamiga_pedia_ready(PamigaPedia *p)
{
#if CIV_OBSERVER
    if(g.page)return g.valid&&g.display&&own_window(g.page_dialog);
    if(g.entry&&g.hold)return g.entry_dialog?own_window(g.entry_dialog):w16q_active()==g.hold_window;
    if(!g.section||!g.list_ready||!own_window(g.list_dialog))return 0;
    if(g.index_dirty){pamiga_pedia_index_draw(&p->index,&p->art,&p->ix,g.selected);g.index_dirty=0;}
    pamiga_canvas_palette(&p->canvas,g.fade_action==2?g.fade_output:p->index.rgb);
    pamiga_canvas_copy(&p->canvas,&p->index,0,0,320,200,0,0);return 1;
#else
    (void)p;return 0;
#endif
}
int pamiga_pedia_pointer_hidden(void){return g.entry_fade||g.fade_action||(g.page&&g.has_a&&!g.second);}
int pamiga_pedia_owned(const HostEvent *e)
{
    return ((e->type==HOST_EV_KEYUP||e->type==HOST_EV_KEYDOWN)&&g.keys[e->vk&255u])||
        (g.mouse&&(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
int pamiga_pedia_filter(PamigaPedia *p,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    unsigned vk=e->vk&255u;int hit,k=-1;
    if(e->type==HOST_EV_KEYUP){g.keys[vk]=0;return 0;}
    if(e->type==HOST_EV_LBUTTONUP){g.mouse&=~1;return 0;}
    if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->frame!=PI_FRAME_AMIGA||!pamiga_pedia_ready(p)||pamiga_view()!=PAMIGA_VIEW_PEDIA)return 0;
    if(e->type==HOST_EV_KEYDOWN){if(g.keys[vk])return 0;g.keys[vk]=1;if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;}
    else if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN)g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;
    else return 0;
    if(g.entry_fade||g.fade_action)return 0;
    if(g.page) {
        if(g.auto_wait||!g.waiting)return 0;
        if(g.terrain_turn){g.terrain_turn=0;g.valid=page_draw(p,1);return 0;}
        if(g.second||g.cat==3){fade(p,1,g.page_dialog);return 0;}
        g.waiting=0;return key(out,max,13,13);
    }
    if(!g.section||!g.list_ready)return 0;
    if(g.pending>=0)return 0;
    if(e->type==HOST_EV_KEYDOWN) {
        if(vk==38||vk==40||vk==37||vk==39) {
            if(p->ix.n<1)return 0;if(g.selected<0)g.selected=0;
            if(vk==38&&g.selected>0)g.selected--;
            else if(vk==40&&g.selected+1<p->ix.n)g.selected++;
            else if(vk==37&&g.selected>=26)g.selected-=26;
            else if(vk==39&&g.selected+26<p->ix.n)g.selected+=26;
            g.index_dirty=1;return 0;
        }
        if(vk==13||vk==32){if(g.selected<0&&p->ix.n>0){g.selected=0;g.index_dirty=1;}if(g.selected>=0)queue(p,g.selected);return 0;}
        if(vk==77){g.start=pdos_pedia_index_next(&p->ix);index_build(p);return 0;}
        fade(p,2,g.list_dialog);return 0;
    }
    hit=pdos_pedia_index_hit(&p->ix,e->type==HOST_EV_RBUTTONDOWN,e->x,e->y,&k);
    if(hit==PDOS_PEDIA_HIT_EXIT){fade(p,2,g.list_dialog);return 0;}
    if(hit==PDOS_PEDIA_HIT_MORE){g.start=pdos_pedia_index_next(&p->ix);index_build(p);}
    else if(hit==PDOS_PEDIA_HIT_ENTRY)queue(p,k);
    return 0;
#else
    (void)p;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_pedia_release(PamigaPedia *p,HostEvent *out,int max)
{
#if CIV_OBSERVER
    int n,sel;
    if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||pamiga_view()!=PAMIGA_VIEW_PEDIA||!pamiga_pedia_ready(p)){g.pending=-1;return 0;}
    if(g.entry_fade)return 0;
    if(g.fade_action) {
        if(!g.fade_done||g.fade_sent)return 0;
        n=g.fade_action==1?key(out,max,13,13):click(control(g.list_dialog,102),out,max);
        if(n){g.fade_sent=1;if(g.fade_action==1)g.waiting=0;}return n;
    }
    if(g.auto_wait&&g.waiting){g.auto_wait=0;g.waiting=0;return key(out,max,13,13);}
    if(g.pending<0)return 0;
    if(pamiga_now_us()>=g.expires){g.pending=-1;return 0;}
    if(!g.stage&&w16q_focus()!=g.list){n=click(g.list,out,max);if(n){g.stage=2;g.sent_change=g.changes;}return n;}
    if(w16q_focus()!=g.list)return 0;
    if(g.stage==2&&g.changes==g.sent_change)return 0;
    sel=w16q_lb_sel(g.list);
    if(sel==g.pending){g.pending=-1;return click(control(g.list_dialog,101),out,max);}
    n=key(out,max,sel>g.pending?38u:40u,0);if(n){g.stage=2;g.sent_change=g.changes;}return n;
#else
    (void)p;(void)out;(void)max;return 0;
#endif
}
