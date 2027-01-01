/* Native common menus with separately audited core caller/result mappings.
 * docs/amiga-dialog-source-contract.md. No core mutation or direct posting. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "pamiga_profile.h"
#include "dos/pdos_charmap.h"
#include "pamiga_dialog.h"
#include "pamiga_place.h"
#include "pamiga_core.h"

enum { RESEARCH=1,BUY,SELL,LAUNCH };
static struct {
    int kind,depth,owner_depth,menus,owner_menu,ready,valid,selected,core_selected;
    uint16_t window,controls[21];
    uint8_t keys[256];
    int mouse,drag,pending,action,stage;
    uint32_t generation,polls,sent_poll,research_table;
    uint64_t due,expires;
    int row_map[21];
} g;
int pamiga_dialog_init(PamigaDialog *d,const PamigaAssets *assets)
{
    if(d==NULL)return 0;memset(d,0,sizeof *d);d->assets=assets;
    return pamiga_canvas_init(&d->canvas,320,200)&&pamiga_canvas_init(&d->base,320,200);
}
void pamiga_dialog_free(PamigaDialog *d)
{
    if(d==NULL)return;pamiga_canvas_free(&d->canvas);pamiga_canvas_free(&d->base);memset(d,0,sizeof *d);
}
void pamiga_dialog_reset(void)
{
    uint32_t generation=g.generation+1;memset(&g,0,sizeof g);g.pending=g.drag=-1;g.generation=generation;
}
#if CIV_OBSERVER
static uint32_t pointer(const ObsProbe *p,unsigned word)
{
    return w16q_arg32(p,word);
}
static uint16_t control(unsigned id)
{
    uint16_t h;int n=0;
    for(h=w16q_wnd_first(g.window);h && n++<128;h=w16q_wnd_next(h)) {
        W16qWnd w;if(w16q_wnd(h,&w)&&w.id==id)return h;
    }
    return 0;
}
static int append(uint8_t *dst,uint32_t *used,const uint8_t *src,uint32_t n)
{
    if(src==NULL || n>=PAMIGA_MENU_TEXT-*used)return 0;
    memcpy(dst+*used,src,n);*used+=n;dst[*used]=0;return 1;
}
static int source(PamigaDialog *d,uint8_t *dst,uint32_t *used,unsigned hunk,uint32_t offset)
{
    uint32_t n;const uint8_t *s=pamiga_assets_string(d->assets,hunk,offset,&n);return append(dst,used,s,n);
}
static int field(uint8_t *dst,uint32_t *used,const char *a,const char *b,int numeric)
{
    const char *p;
    if(a==NULL||b==NULL||b<=a||b-a>(numeric?6:80))return 0;
    for(p=a;p<b;p++) {
        const char *s;
        if(numeric && !(*p>='0'&&*p<='9') && !(p==a&&*p=='-'))return 0;
        if(!numeric && ((unsigned char)*p<32u||*p=='_'))return 0;
        s=pdos_fold_byte((uint8_t)*p);if(!append(dst,used,(const uint8_t *)s,(uint32_t)strlen(s)))return 0;
    }
    return 1;
}
static const AmigaImage *science_portrait(PamigaDialog *d)
{
    int ok=1,human=core_word(PA_g_humanPlayer,&ok),government,modern=0;uint32_t n;char name[24];
    const uint8_t *pattern=pamiga_assets_string(d->assets,60,0x222,&n);const AmigaImage *art;
    if(!ok||human<1||human>7||!pattern||n<6||n>=sizeof name)return NULL;
    government=core_word(PA_g_government+2u*(unsigned)human,&ok);
    if(!ok||government<0||government>5)return NULL;
    if(government!=3)modern=(core_word(PA_g_civKnownAdvances+10u*(unsigned)human+2u,&ok)&16)!=0;
    if(!ok)return NULL;memcpy(name,pattern,n);name[n]=0;
    name[4]=(char)('0'+(government==3?3:government/2));name[5]=modern?'m':'a';
    art=pamiga_assets_image(d->assets,name);return art&&art->width>=160&&art->height>=60?art:NULL;
}
static int trade_text(PamigaDialog *d,const char *raw,unsigned options,uint8_t *text,uint32_t *used)
{
    const char *a,*b,*c,*end;
    if(g.kind==LAUNCH) {
        const char *prefix="Confirm spaceship launch. (";size_t n=strlen(prefix);
        if(options!=2||strncmp(raw,prefix,n)!=0)return 0;
        a=raw+n;b=strstr(a,"% chance of success)_No Launch_Launch CONFIRMED!");
        if(!b||strcmp(b,"% chance of success)_No Launch_Launch CONFIRMED!")!=0)return 0;
        return source(d,text,used,94,0x2a6)&&field(text,used,a,b,1)&&source(d,text,used,94,0x2c2);
    }
    if(g.kind==BUY) {
        const char *prefix="Cost to complete ";size_t n=strlen(prefix);
        if(strncmp(raw,prefix,n)!=0)return 0;
        a=raw+n;b=strstr(a,": $");if(!b)return 0;
        c=strstr(b+3,"\rTreasury: $");if(!c)return 0;
        end=strchr(c+12,'\r');if(!end)return 0;
        if(!source(d,text,used,19,0x1f0)||!field(text,used,a,b,0)||!source(d,text,used,19,0x202)||
           !field(text,used,b+3,c,1)||!source(d,text,used,19,0x206)||!field(text,used,c+12,end,1)||
           !source(d,text,used,19,0x214))return 0;
        if(strcmp(end+1,"CIVIL DISORDER\r")==0)return options==0 && source(d,text,used,19,0x216);
        if(options==0)return end[1]==0;
        return options==2 && strcmp(end+1,"_No_Yes")==0 && source(d,text,used,19,0x226);
    }
    {
        const char *prefix="Do you want to sell your ";size_t n=strlen(prefix);
        if(options!=2||strncmp(raw,prefix,n)!=0)return 0;
        a=raw+n;b=strstr(a," for ");if(!b)return 0;
        end=strstr(b+5,"$?_No_Yes");if(!end||end[9]!=0)return 0;
        return source(d,text,used,19,0x230)&&field(text,used,a,b,0)&&source(d,text,used,19,0x24a)&&
               field(text,used,b+5,end,1)&&source(d,text,used,19,0x250);
    }
}
static int parse(PamigaDialog *d,uint32_t address)
{
    uint8_t raw[2048],text[PAMIGA_MENU_TEXT];uint32_t n=0,used=0,i,options=0;
    int ok=1,x=g.kind==RESEARCH||g.kind==LAUNCH?80:g.kind==BUY?100:128,y=g.kind==RESEARCH?64:g.kind==LAUNCH?100:80;
    for(n=0;n<sizeof raw;n++) {
        raw[n]=w16q_rd8((vptr_t)((address&0xffff0000u)|((address+n)&65535u)),&ok);
        if(!ok)return 0;if(raw[n]==0)break;
    }
    if(n==sizeof raw)return 0;
    for(i=0;i<n;i++)if(raw[i]=='_')options++;
    if(options>21)return 0;
    text[0]=0;
    if(g.kind==RESEARCH) {
        int human=core_word(PA_g_humanPlayer,&ok),scientists;
        if(!g.research_table||options==0||options>16||human<1||human>7)return 0;
        scientists=core_word(PA_g_civKnownAdvances+10u*(unsigned)human+2u,&ok)&16;
        if(!source(d,text,&used,16,0x152)||!source(d,text,&used,16,scientists?0x16e:0x17a)||
           !source(d,text,&used,16,0x184))return 0;
        /* The last native header byte is the first option's leading space. */
        for(i=0;i<options;i++) {
            int advance=core_word((g.research_table&0xffff0000u)|((g.research_table+2*i)&65535u),&ok);
            if(advance<0||advance>=71||!source(d,text,&used,113,0x258u+22u*(unsigned)advance))return 0;
            if(!append(text,&used,(const uint8_t *)(i+1<options?"\n ":"\n"),i+1<options?2u:1u))return 0;
        }
    } else if(!trade_text(d,(const char *)raw,options,text,&used))return 0;
    if(!ok || !pamiga_menu_build(&d->menu,pamiga_assets_font(d->assets,1),text,used,(int16_t)x,(int16_t)y) ||
       d->menu.items!=options || x+d->menu.width+3>320 || y+d->menu.height+3>200)return 0;
    for(i=0;i<options;i++)g.row_map[i]=g.kind==BUY?1-(int)i:(int)i;
    d->menu.external_frame=1;d->menu.textured=1;
    if(g.kind==RESEARCH)d->menu.height+=2;
    return 1;
}
static void queue(int item,int action,int delayed)
{
    uint64_t now=pamiga_now_us();g.pending=item;g.action=action;g.stage=0;
    g.due=now+(delayed?400000u:0u);g.expires=now+5000000u;
}
#endif
void pamiga_dialog_probe(PamigaDialog *d,const ObsProbe *p,const PamigaCanvas *background)
{
#if CIV_OBSERVER
    if(p->id==OBS_P_CompleteResearch) {
        if(p->phase==OBS_ENTER)g.research_table=(p->arg_base&0xffff0000u)|((p->arg_base-88u)&65535u);
        else {OBS_AT_EXIT(OBS_P_CompleteResearch);g.research_table=0;}
    }
    if(p->id==OBS_P_ShowTextDialog) {
        if(p->phase==OBS_ENTER) {
            g.depth++;
            if(!g.kind && background!=NULL) {
                g.kind=p->ra==0x117029f1u?RESEARCH:p->ra==0x10305cd4u?BUY:p->ra==0x10306291u?SELL:p->ra==0x10700f99u?LAUNCH:0;
                if(g.kind) {
                    g.owner_depth=g.depth;g.valid=g.ready=0;g.selected=0;g.pending=g.drag=-1;g.generation++;
                    pamiga_canvas_palette(&d->base,background->rgb);
                    pamiga_canvas_copy(&d->base,background,0,0,320,200,0,0);
                }
            }
        } else {
            OBS_AT_EXIT(OBS_P_ShowTextDialog);
            if(g.kind && g.depth==g.owner_depth){g.kind=g.ready=g.valid=0;g.pending=g.drag=-1;g.window=0;g.owner_menu=0;}
            if(g.depth>0)g.depth--;
        }
    }
    if(p->id==OBS_P_MenuZ) {
        if(p->phase==OBS_ENTER) {
            g.menus++;
            if(g.kind && g.depth==g.owner_depth && !g.ready && p->ra==0x12200130u) {
                int ok=1;g.owner_menu=g.menus;g.window=(uint16_t)core_word(pointer(p,0),&ok);
                g.valid=ok && g.window && parse(d,pointer(p,2));g.generation++;
            }
        } else {
            OBS_AT_EXIT(OBS_P_MenuZ);
            if(g.menus==g.owner_menu){g.ready=0;g.pending=g.drag=-1;g.owner_menu=0;}
            if(g.menus>0)g.menus--;
        }
    }
    if(g.valid && g.menus==g.owner_menu && p->id==OBS_P_IsKeyPending && p->phase==OBS_ENTER && p->ra==0x12200aa5u) {
        unsigned i;int ok=1;uint32_t disabled=0;
        g.core_selected=core_word(PA_g_menuSelection,&ok);g.polls++;
        for(i=0;i<d->menu.items;i++) {
            W16qWnd w;g.controls[i]=control(500u+(unsigned)g.row_map[i]);
            if(!g.controls[i]||!w16q_wnd(g.controls[i],&w)){ok=0;break;}
            if(!w.enabled)disabled|=1u<<i;
        }
        if(disabled!=d->menu.disabled){d->menu.disabled=disabled;g.generation++;}
        if(!ok){g.ready=0;g.pending=g.drag=-1;}
        else if(!g.ready){g.ready=1;g.generation++;}
    }
#else
    (void)d;(void)p;(void)background;
#endif
}
void pamiga_dialog_event(const ObsEvent *e)
{
    if(e->type==OBS_WND_DESTROY && e->hwnd && e->hwnd==g.window){g.ready=g.valid=0;g.window=0;g.pending=g.drag=-1;}
}
int pamiga_dialog_draw(PamigaDialog *d)
{
#if CIV_OBSERVER
    W16qWnd w;const AmigaImage *art=pamiga_assets_image(d->assets,"sp299.pix");
    const AmigaImage *portrait_art=NULL;
    int x,y,width,height,ix,iy;
    if(!g.kind||!g.valid||!g.ready||g.depth!=g.owner_depth||g.menus!=g.owner_menu||
       w16q_active()!=g.window||!w16q_wnd(g.window,&w)||!w.shown||!w.enabled)return 0;
    if(g.kind==RESEARCH&&(portrait_art=science_portrait(d))==NULL)return 0;
    pamiga_canvas_palette(&d->canvas,d->base.rgb);pamiga_canvas_copy(&d->canvas,&d->base,0,0,320,200,0,0);
    x=d->menu.x;y=d->menu.y;width=d->menu.width;height=d->menu.height;
    if(g.kind==RESEARCH){
        uint32_t n;const uint8_t *s=pamiga_assets_string(d->assets,39,0x5e,&n);
        int caption=pamiga_text_width(d->menu.font,s,n)+8;
        if(width<caption)width=caption;
        x-=42;y-=8;width+=42;height+=8;if(height<61)height=61;
    }
    if(!pamiga_place_dialog(&d->canvas,&d->base,g.window,x,y,width+3,height+3,PAMIGA_PLACE_WINDOW))return 0;
    for(iy=0;iy<height;iy+=16)for(ix=0;ix<width;ix+=32)
        pamiga_canvas_image(&d->canvas,art,288,120,(int16_t)(width-ix<32?width-ix:32),
                           (int16_t)(height-iy<16?height-iy:16),(int16_t)(x+1+ix),(int16_t)(y+1+iy),PAMIGA_BLIT_OPAQUE);
    pamiga_menu_frame(&d->canvas,(int16_t)x,(int16_t)y,(int16_t)width,(int16_t)height,0);
    if(g.kind==RESEARCH) {
        uint32_t n;const uint8_t *s=pamiga_assets_string(d->assets,39,0x5e,&n);
        int py=d->menu.y-6+(d->menu.height>53?d->menu.height-53:0);
        /* Native76E40 prepares the advisor row in the shared page. Resolve
         * that source row directly; raw sp299 contains no scientist portrait. */
        pamiga_canvas_image(&d->canvas,portrait_art,120,0,40,60,(int16_t)(d->menu.x-40),(int16_t)py,PAMIGA_BLIT_OPAQUE);
        pamiga_canvas_text(&d->canvas,d->menu.font,(int16_t)(d->menu.x+5),(int16_t)(d->menu.y-4),s,n,15,0,0);
        pamiga_canvas_fill(&d->canvas,(int16_t)(d->menu.x+5),(int16_t)(d->menu.y+3),
                           (int16_t)(pamiga_text_width(d->menu.font,s,n)+1),1,11);
        s=pamiga_assets_string(d->assets,39,0x96,&n);
        pamiga_canvas_text(&d->canvas,pamiga_assets_font(d->assets,2),(int16_t)(x+width-74),
                           (int16_t)(d->menu.y+d->menu.height-4),s,n,10,0,0);
    }
    pamiga_menu_draw(&d->canvas,&d->menu,g.selected);d->generation=g.generation;return 1;
#else
    (void)d;return 0;
#endif
}
int pamiga_dialog_owned(const HostEvent *e)
{
    return ((e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_KEYUP) && g.keys[e->vk&255u])||
           (g.mouse && (e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
int pamiga_dialog_filter(PamigaDialog *d,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    int row=pamiga_menu_hit(&d->menu,e->x,e->y);
    (void)out;(void)max;
    if(e->type==HOST_EV_KEYUP){g.keys[e->vk&255u]=0;return 0;}
    if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->type==HOST_EV_LBUTTONUP) {
        g.mouse&=~1;
        if(e->frame==PI_FRAME_AMIGA && e->ch!=PI_CH_CAPTURE_LOST && pamiga_view()==PAMIGA_VIEW_DIALOG &&
           present_profile_visible()==PRESENT_PROFILE_AMIGA && w16q_active()==g.window &&
           g.depth==g.owner_depth && g.menus==g.owner_menu && g.ready && g.drag>=0 && row>=0 && g.pending<0 &&
           !(d->menu.disabled&(1u<<(unsigned)row))) {g.selected=row;g.generation++;queue(row,101,1);}
        g.drag=-1;return 0;
    }
    if(!g.ready||e->frame!=PI_FRAME_AMIGA||g.pending>=0||pamiga_view()!=PAMIGA_VIEW_DIALOG||
       present_profile_visible()!=PRESENT_PROFILE_AMIGA||w16q_active()!=g.window)return 0;
    if(e->type==HOST_EV_LBUTTONDOWN || e->type==HOST_EV_RBUTTONDOWN) {
        int right=e->type==HOST_EV_RBUTTONDOWN;g.mouse|=right?2:1;
        if(!d->menu.items){queue(0,101,0);return 0;}
        if(right){queue(g.kind==RESEARCH?g.selected:g.kind==BUY?1:0,g.kind==RESEARCH?102:101,g.kind==RESEARCH);return 0;}
        g.drag=row;if(row>=0 && !(d->menu.disabled&(1u<<(unsigned)row))){g.selected=row;g.generation++;}return 0;
    }
    if(e->type==HOST_EV_MOUSEMOVE && (g.mouse&1) && row>=0 && !(d->menu.disabled&(1u<<(unsigned)row))){g.selected=row;g.generation++;return 0;}
    if(e->type==HOST_EV_KEYDOWN) {
        unsigned vk=e->vk&255u;int i;if(g.keys[vk])return 0;g.keys[vk]=1;
        if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;
        if(!d->menu.items){queue(0,101,0);return 0;}
        if(vk==27){g.selected=g.kind==BUY?1:0;g.generation++;queue(g.selected,101,0);return 0;}
        if(vk==112 && g.kind==RESEARCH){queue(g.selected,102,1);return 0;}
        if(vk==38 && g.selected>0)g.selected--;
        else if(vk==40 && g.selected+1<d->menu.items)g.selected++;
        else if(vk==13||vk==32){if(!(d->menu.disabled&(1u<<(unsigned)g.selected)))queue(g.selected,101,1);}
        else for(i=0;i<d->menu.lines;i++) {
            const PamigaMenuLine *line=&d->menu.line[i];int ch;
            if(line->item<=g.selected||line->length<2)continue;
            ch=d->menu.text[line->offset+1];if(ch>='a'&&ch<='z')ch-=32;
            if(ch==(int)vk){g.selected=line->item;break;}
        }
        g.generation++;
    }
    return 0;
#else
    (void)d;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_dialog_release(PamigaDialog *d,HostEvent *out,int max)
{
#if CIV_OBSERVER
    uint64_t now=pamiga_now_us();int n;
    if(g.pending<0)return 0;
    if(!g.ready||g.depth!=g.owner_depth||g.menus!=g.owner_menu||pamiga_view()!=PAMIGA_VIEW_DIALOG||present_profile_visible()!=PRESENT_PROFILE_AMIGA||
       w16q_active()!=g.window||now>=g.expires){g.pending=-1;return 0;}
    if(now<g.due)return 0;
    if(!d->menu.items){g.pending=-1;return core_click(control(101),out,max);}
    if(g.stage==0){n=core_click(g.controls[g.pending],out,max);if(n){g.stage=1;g.sent_poll=g.polls;}return n;}
    if(g.polls==g.sent_poll||g.core_selected!=g.row_map[g.pending])return 0;
    g.pending=-1;return core_click(control((unsigned)g.action),out,max);
#else
    (void)d;(void)out;(void)max;return 0;
#endif
}
