/* Native A0000/A083A palace. docs/amiga-palace-source-contract.md.
 * Shared pure selection/shape arithmetic only; all art/tables/canvases are
 * private Amiga resources. No core writes, posting or simulation RNG. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "profile.h"
#include "dos/pdos_scn_palace.h"
#include "pamiga_palace.h"
#include "pamiga_fx.h"
#include "pamiga_core.h"

enum { BUSY=0,KING,SECTION,STYLE,WAIT };
static struct {
    int active,run,depth,valid,phase,armed,sent,opening,selected,waiting;
    int king,king_ready,text_depth,king_depth,menus,king_menu;
    uint16_t window,king_window,hold_window;
    uint8_t keys[256];
    int mouse;
    PdosPalaceState state;
    int reveal_pending,revealing,fading,finish_pending;
    uint16_t finish_window;
    uint64_t fade_start;
    uint8_t fade_rgb[768];
    PamigaDissolve dissolve;
} g;

int pamiga_palace_init(PamigaPalace *p,const PamigaAssets *assets)
{
    if(!p)return 0;memset(p,0,sizeof *p);p->assets=assets;
    return pamiga_canvas_init(&p->canvas,320,200)&&pamiga_canvas_init(&p->base,320,200)&&
           pamiga_canvas_init(&p->prior,320,200);
}
void pamiga_palace_free(PamigaPalace *p)
{
    if(!p)return;pamiga_canvas_free(&p->canvas);pamiga_canvas_free(&p->base);
    pamiga_canvas_free(&p->prior);memset(p,0,sizeof *p);
}
void pamiga_palace_reset(void){memset(&g,0,sizeof g);g.selected=-1;}

#if CIV_OBSERVER
static int compose_state(PamigaPalace *p,const PdosPalaceState *state,int alt_sky);
#endif
int pamiga_palace_render(PamigaPalace *p,const PdosPalaceState *state,int alt_sky)
{
#if CIV_OBSERVER
    int i,left=3,right=5;
    if(!p||!state||state->level[0]!=-1||state->level[8]!=-1)return 0;
    for(i=1;i<8;i++)if(state->level[i]<-1||state->level[i]>4||
        (state->level[i]>=0&&(state->variant[i]<0||state->variant[i]>2)))return 0;
    for(i=3;i<=5;i++)if(state->level[i]<0)return 0;
    for(i=9;i<12;i++)if(state->level[i]<0||state->level[i]>3)return 0;
    while(left>1&&state->level[left-1]>=0)left--;
    while(right<7&&state->level[right+1]>=0)right++;
    for(i=1;i<left;i++)if(state->level[i]!=-1)return 0;
    for(i=right+1;i<8;i++)if(state->level[i]!=-1)return 0;
    return compose_state(p,state,alt_sky);
#else
    (void)p;(void)state;(void)alt_sky;return 0;
#endif
}

#if CIV_OBSERVER
static int snapshot(void)
{
    int i,ok=1,left=3,right=5;
    for(i=0;i<12;i++) {
        g.state.level[i]=(int16_t)core_word(PA_g_palaceSectionLevel+2u*(unsigned)i,&ok);
        g.state.variant[i]=(int16_t)core_word(PA_g_palaceSectionVariant+2u*(unsigned)i,&ok);
    }
    if(!ok||g.state.level[0]!=-1||g.state.level[8]!=-1)return 0;
    for(i=1;i<8;i++) {
        if(g.state.level[i]<-1||g.state.level[i]>4)return 0;
        if(g.state.level[i]>=0&&(g.state.variant[i]<0||g.state.variant[i]>2))return 0;
    }
    for(i=3;i<=5;i++)if(g.state.level[i]<0)return 0;
    for(i=9;i<12;i++)if(g.state.level[i]<0||g.state.level[i]>3)return 0;
    while(left>1&&g.state.level[left-1]>=0)left--;
    while(right<7&&g.state.level[right+1]>=0)right++;
    for(i=1;i<left;i++)if(g.state.level[i]!=-1)return 0;
    for(i=right+1;i<8;i++)if(g.state.level[i]!=-1)return 0;
    return 1;
}
static int cut(PamigaPalace *p,PamigaCanvas *c,const char *name,int sx,int sy,int w,int h,int x,int y,unsigned mode)
{
    const AmigaImage *im=pamiga_assets_image(p->assets,name);
    if(!im||sx<0||sy<0||w<1||h<1||sx+w>im->width||sy+h>im->height)return 0;
    pamiga_canvas_image(c,im,(int16_t)sx,(int16_t)sy,(int16_t)w,(int16_t)h,(int16_t)x,(int16_t)y,mode);return 1;
}
static int whole(PamigaPalace *p,PamigaCanvas *c,const char *name,int x,int y,unsigned mode)
{
    const AmigaImage *im=pamiga_assets_image(p->assets,name);
    return im&&cut(p,c,name,0,0,im->width,im->height,x,y,mode);
}
static int width(const uint8_t *table,int t){return 256*table[2*t]+table[2*t+1];}
static int yofs(const uint8_t *table,int lv,int style,int type)
{
    int i=pdos_palace_yofs_index(lv,style,type);uint8_t b;
    if(i<0)return 0;b=table[10+i];return b<128u?b:(int)b-256;
}
static int piece(PamigaPalace *p,const PdosPalaceState *state,PamigaCanvas *c,const uint8_t *table,int8_t types[8][2],int lv,int s,int x,int y,int half)
{
    int t=types[s][half],style=state->variant[s];int16_t r[4];char name[24];
    if(t<0)return 1;
    if(!pdos_palace_cut(t,style,style==1,r))return 0;
    (void)snprintf(name,sizeof name,"castle%d.pic",state->level[s]);
    return cut(p,c,name,r[0],r[1],r[2],r[3],x,y+lv+yofs(table,lv,style,t),PAMIGA_BLIT_ZERO);
}
static int compose_state(PamigaPalace *p,const PdosPalaceState *state,int alt_sky)
{
    uint32_t n;const uint8_t *table=pamiga_assets_hunk(p->assets,91,&n);
    const AmigaImage *bg=pamiga_assets_image(p->assets,"cback.pic");
    int8_t types[8][2];int s,x=16,y=36,left=0,right=7,lv,style,w0,w1,w3,w4;char name[24];
    if(!table||n<85||!bg||bg->width!=320||bg->height!=200)return 0;
    pamiga_canvas_palette(&p->base,bg->rgb);
    if(!whole(p,&p->base,"cback.pic",0,0,PAMIGA_BLIT_OPAQUE))return 0;
    if(state->level[10]>0) {
        (void)snprintf(name,sizeof name,"cbacks%d.pic",state->level[10]);
        if(!whole(p,&p->base,name,0,135,PAMIGA_BLIT_ZERO))return 0;
    }
    for(s=1;s<8;s++){types[s][0]=types[s][1]=-1;if(state->level[s]>=0)pdos_palace_types(state,s,1,types[s]);}
    w0=width(table,0);w1=width(table,1);w3=width(table,3);w4=width(table,4);
    if(w0!=48||w1!=24||width(table,2)!=24||w3!=25||w4!=25)return 0;
    if(state->level[2]==-1)x=-8;if(state->variant[4]==1)x++;
    while(right>0&&state->level[right]==-1)right--;
    for(s=1;s<8;s++) {
        lv=state->level[s];style=state->variant[s];if(lv==-1){x+=48;continue;}
        switch(pdos_palace_shape(state,s)) {
        case 0:
            if(s==3&&!piece(p,state,&p->base,table,types,lv,s,x+w3,y,1))return 0;
            if((style!=1||s==3)&&!piece(p,state,&p->base,table,types,lv,s,x,y,0))return 0;
            x+=w3;if(s==3)x+=w1;left=s;break;
        case 1:
            if(left+1==s&&state->variant[left]==style&&!piece(p,state,&p->base,table,types,lv,left,x+w1-17,y-2,0))return 0;
            if(right-1==s&&state->variant[right]==style&&!piece(p,state,&p->base,table,types,lv,right,x+w1-17,y-2,1))return 0;
            if(!piece(p,state,&p->base,table,types,lv,s,x,y,0))return 0;x+=w1;
            if(!piece(p,state,&p->base,table,types,lv,s,x,y,1))return 0;x+=w1;break;
        case 2:
            if(style==1)x--;if(!piece(p,state,&p->base,table,types,lv,s,x-2,y,0))return 0;
            x+=w0;if(style==1)x--;break;
        default:
            if(s==5){if(!piece(p,state,&p->base,table,types,lv,s,x,y,0))return 0;x+=w1;}
            if(!piece(p,state,&p->base,table,types,lv,s,x-(style==1?3:2),
                      y+(style==1&&state->level[s-1]>lv?state->level[s-1]-lv+1:0),1))return 0;
            x+=w4;break;
        }
    }
    if(left&&state->variant[left]==1&&left!=3&&!piece(p,state,&p->base,table,types,state->level[left],left,
       48*left-36,y+state->level[left+1]-state->level[left],0))return 0;
    for(s=0;s<2;s++) {
        lv=state->level[s?11:9];if(!lv)continue;
        (void)snprintf(name,sizeof name,"cbrush%d.pic",2*lv-2+s);
        if(!whole(p,&p->base,name,s?184:0,lv>1?94:105,PAMIGA_BLIT_ZERO))return 0;
#ifdef CIV_ATARI_ST
        if(!s&&lv==3) {
            /* iff_decomp copies floor(318/8) bytes for CBRUSH4. Native
             * LoadBrush53d28 inherits its last6pixels from the common
             * planar buffer, last loaded by CBACK then optional CBACKS.
             * Recover that known history before the right ornament draws. */
            const AmigaImage *brush=pamiga_assets_image(p->assets,name),*sky=NULL;
            int row;
            if(!brush||brush->width!=318||brush->height>bg->height)return 0;
            if(state->level[10]>0) {
                (void)snprintf(name,sizeof name,"cbacks%d.pic",state->level[10]);
                sky=pamiga_assets_image(p->assets,name);
                if(!sky||sky->width!=320)return 0;
            }
            for(row=0;row<brush->height&&94+row<200;row++) {
                const AmigaImage *prior=sky&&row<sky->height?sky:bg;
                pamiga_canvas_image(&p->base,prior,312,(int16_t)row,6,1,312,(int16_t)(94+row),PAMIGA_BLIT_ZERO);
            }
        }
#endif
    }
    if(alt_sky){const AmigaImage *sad=pamiga_assets_image(p->assets,"sad.pix");if(!sad)return 0;pamiga_canvas_palette(&p->base,sad->rgb);}
    pamiga_canvas_palette(&p->canvas,p->base.rgb);pamiga_canvas_copy(&p->canvas,&p->base,0,0,320,200,0,0);return 1;
}
static int compose(PamigaPalace *p){return snapshot()&&compose_state(p,&g.state,0);}
static void restore(PamigaPalace *p)
{
    pamiga_canvas_palette(&p->canvas,p->base.rgb);pamiga_canvas_copy(&p->canvas,&p->base,0,0,320,200,0,0);
}
static void label(PamigaPalace *p,const uint8_t *text,uint32_t n,int x,int y,int pen)
{
    const AmigaFont *font=pamiga_assets_font(p->assets,1);
    pamiga_canvas_text(&p->canvas,font,(int16_t)x,(int16_t)(y+1),text,n,0,0,0);
    pamiga_canvas_text(&p->canvas,font,(int16_t)x,(int16_t)y,text,n,(uint8_t)pen,0,0);
}
static int prompt(PamigaPalace *p)
{
    uint32_t n;const uint8_t *text=pamiga_assets_string(p->assets,91,0x68,&n);int k;uint8_t ch;
    restore(p);
    if(!text||!pamiga_menu_build(&p->prompt,pamiga_assets_font(p->assets,1),text,n,40,16)||
       p->prompt.items||40+p->prompt.width+3>320)return 0;
    pamiga_menu_draw(&p->canvas,&p->prompt,-1);
    for(k=1;k<8;k++)if(pdos_palace_digit_shown(&g.state,k)){ch=(uint8_t)('0'+k);label(p,&ch,1,48*k-36,144,14);}
    for(k=0;k<3;k++)if(pdos_palace_letter_shown(&g.state,k)){ch=(uint8_t)('A'+k);label(p,&ch,1,120*k+40,160,14);}
    return 1;
}
static int preview_piece(PamigaPalace *p,const uint8_t *table,const int8_t types[2],int half,int style,int lv,int yt,int x)
{
    int16_t r[4];char name[24];if(types[half]<0)return 1;
    if(!pdos_palace_cut(types[half],style,style==1,r))return 0;
    (void)snprintf(name,sizeof name,"castle%d.pic",lv);
    return cut(p,&p->canvas,name,r[0],r[1],r[2],r[3],x,1+yofs(table,lv,style,yt),PAMIGA_BLIT_ZERO);
}
static int preview(PamigaPalace *p)
{
    uint32_t n,size;const uint8_t *table=pamiga_assets_hunk(p->assets,91,&size);
    const uint8_t *head=pamiga_assets_string(p->assets,91,0x8c,&n);
    int8_t types[2]={-1,-1};int s=g.selected,lv,k,x,shape;uint8_t ch;
    if(s<1||s>7||!table||size<85||!head)return 0;
    lv=g.state.level[s]+1;if(lv<1)lv=1;if(lv>4)lv=4;
    pdos_palace_types(&g.state,s,0,types);shape=pdos_palace_shape(&g.state,s);restore(p);
    pamiga_canvas_fill(&p->canvas,16,2,288,102,9);
    pamiga_canvas_text(&p->canvas,pamiga_assets_font(p->assets,1),
        (int16_t)(160-pamiga_text_width(pamiga_assets_font(p->assets,1),head,n)/2),3,head,n,15,0,0);
    for(k=1;k<=3;k++) {
        x=100*k-80;pamiga_canvas_fill(&p->canvas,(int16_t)x,10,80,92,1);x+=16;
        switch(shape) {
        case 0:
            if(s!=1&&!preview_piece(p,table,types,1,k-1,lv,1,x+width(table,3)))return 0;
            if(!preview_piece(p,table,types,0,k-1,lv,3,x))return 0;break;
        case 1:
            if(!preview_piece(p,table,types,0,k-1,lv,1,x)||!preview_piece(p,table,types,1,k-1,lv,2,x+width(table,1)))return 0;break;
        case 2:if(!preview_piece(p,table,types,0,k-1,lv,0,x))return 0;break;
        default:
            if(s!=7){if(!preview_piece(p,table,types,0,k-1,lv,1,x))return 0;x+=width(table,1);}
            if(!preview_piece(p,table,types,1,k-1,lv,4,x-(k==2?3:2)))return 0;break;
        }
        ch=(uint8_t)('0'+k);label(p,&ch,1,100*k-44,12,15);
    }
    return 1;
}
static int king_text(PamigaPalace *p)
{
    const uint8_t *text;uint32_t n,i,used=0;unsigned line;int found=0,col=0;
    uint8_t body[PAMIGA_MENU_TEXT];
    for(line=0;pamiga_assets_line(p->assets,"king.txt",line,&text,&n);line++) {
        if(!found){if(n==7&&memcmp(text,"*PALACE",7)==0)found=1;continue;}
        if(n&&text[0]=='*')break;
        if(n+1>=sizeof body-used)return 0;memcpy(body+used,text,n);used+=n;body[used++]=' ';
    }
    if(!found||!used)return 0;
    for(i=0;i<used;i++) {
        if(body[i]=='^'){body[i]=' ';if(i+1>=used)return 0;body[i+1]='\n';col=-1;}
        if(body[i]=='\n')col=-1;col++;
        if(col>80&&body[i]==' '&&i+1<used&&body[i+1]!=' '){body[i]='\n';col=0;}
    }
    if(col>0){if(used+1>=sizeof body)return 0;body[used++]='\n';}
    return pamiga_menu_build(&p->king,pamiga_assets_font(p->assets,1),body,used,20,16)&&
           !p->king.items&&20+p->king.width+3<=320&&16+p->king.height+3<=200;
}
static int own_window(uint16_t h)
{
    W16qWnd w;return h&&w16q_active()==h&&w16q_wnd(h,&w)&&w.shown&&w.enabled;
}
static uint16_t control(uint16_t parent,unsigned id)
{
    uint16_t h;int n=0;W16qWnd w;
    for(h=w16q_wnd_first(parent);h&&n++<128;h=w16q_wnd_next(h))if(w16q_wnd(h,&w)&&w.id==id)return h;
    return 0;
}
static int key(unsigned ch,HostEvent *out,int max)
{
    unsigned vk=ch>='a'&&ch<='z'?ch-32:ch;
    if(max<2)return 0;memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;out[0].vk=(uint16_t)vk;
    out[0].ch=(uint16_t)(0x8000u|ch);out[0].scan=(uint16_t)(ch==27?1:ch>='1'&&ch<='7'?ch-'1'+2:ch=='a'?30:ch=='b'?48:ch=='c'?46:0);
    out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;return 2;
}
#endif

void pamiga_palace_advance(PamigaPalace *p,uint64_t now)
{
#if CIV_OBSERVER
    uint8_t rgb[768];
    if(!p||!g.active||!g.valid)return;
    if(g.revealing&&pamiga_dissolve_advance(&g.dissolve,&p->canvas,&p->base,now))g.revealing=0;
    if(g.fading||g.finish_pending) {
        /* The initiating acknowledgement stays private until the native fade
         * finishes. A different modal/profile cannot inherit that action. */
        if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||!g.waiting||g.phase!=WAIT||
           g.window!=g.finish_window||!own_window(g.finish_window)) {
            g.fading=g.finish_pending=0;g.sent=0;restore(p);return;
        }
        if(g.fading) {
            if(pamiga_fx_rgb4_out(g.fade_rgb,pamiga_fx_ticks(now,g.fade_start),2,rgb)) {
                g.fading=0;g.finish_pending=1;
            }
            pamiga_canvas_palette(&p->canvas,rgb);
        }
    }
#else
    (void)p;(void)now;
#endif
}

void pamiga_palace_probe(PamigaPalace *p,const ObsProbe *probe)
{
#if CIV_OBSERVER
    if(probe->id==OBS_P_RunPalaceImprovement) {
        if(probe->phase==OBS_ENTER) {
            g.depth++;
            if(g.depth==1){g.active=g.run=1;g.phase=BUSY;g.window=g.king_window=0;g.hold_window=w16q_active();
                g.armed=g.sent=g.waiting=g.king=g.king_ready=0;g.selected=-1;
                g.reveal_pending=g.revealing=g.fading=g.finish_pending=0;g.valid=compose(p)&&king_text(p);}
        } else {OBS_AT_EXIT(OBS_P_RunPalaceImprovement);if(g.depth==1){g.active=g.run=g.armed=g.waiting=0;
            g.reveal_pending=g.revealing=g.fading=g.finish_pending=0;}if(g.depth>0)g.depth--;}
    }
    if(probe->id==OBS_P_ShowTextDialog) {
        if(probe->phase==OBS_ENTER){g.text_depth++;if(g.run&&g.valid&&probe->ra==0x1158004au){g.king=1;g.king_depth=g.text_depth;g.king_ready=0;g.phase=KING;}}
        else {OBS_AT_EXIT(OBS_P_ShowTextDialog);if(g.king&&g.text_depth==g.king_depth){g.king=g.king_ready=0;g.king_window=0;g.phase=BUSY;g.sent=0;restore(p);}if(g.text_depth>0)g.text_depth--;}
    }
    if(probe->id==OBS_P_MenuZ) {
        if(probe->phase==OBS_ENTER) {
            g.menus++;
            if(g.king&&g.text_depth==g.king_depth&&probe->ra==0x12200130u){int ok=1;g.king_menu=g.menus;g.king_window=(uint16_t)core_word(w16q_arg32(probe,0),&ok);if(!ok||!g.king_window)g.valid=0;}
        } else {OBS_AT_EXIT(OBS_P_MenuZ);if(g.menus==g.king_menu){g.king_ready=0;g.king_menu=0;}if(g.menus>0)g.menus--;}
    }
    if(g.king&&g.valid&&g.menus==g.king_menu&&probe->id==OBS_P_IsKeyPending&&probe->phase==OBS_ENTER&&probe->ra==0x12200aa5u) {
        if(!g.king_ready){restore(p);pamiga_menu_draw(&p->canvas,&p->king,-1);g.king_ready=1;g.sent=0;}
    }
    if(probe->id==OBS_P_OpenPalaceView) {
        if(probe->phase==OBS_ENTER) {
            int improvement=g.run&&g.depth==1&&(probe->ra==0x11580054u||probe->ra==0x115808a5u);
            int plain=!g.run&&probe->ra==0x1218022au&&w16q_arg16(probe,0)==0;
            if(improvement||plain){g.opening=1;g.active=1;g.phase=BUSY;g.armed=g.sent=g.waiting=0;g.window=0;
                int ok=1,options=core_word(PA_g_gameOptions,&ok),committed=improvement&&probe->ra==0x115808a5u;
                g.reveal_pending=g.revealing=g.fading=g.finish_pending=0;
                /* The native committed reveal starts with the pristine old
                 * palace, after its style panel has already been restored. */
                if(committed){pamiga_canvas_palette(&p->prior,p->base.rgb);pamiga_canvas_copy(&p->prior,&p->base,0,0,320,200,0,0);}
                g.hold_window=w16q_active();g.valid=ok&&compose(p);
                if(g.valid&&committed&&(options&8)) {
                    pamiga_canvas_palette(&p->canvas,p->base.rgb);pamiga_canvas_copy(&p->canvas,&p->prior,0,0,320,200,0,0);
                    g.reveal_pending=1;
                }}
        } else {OBS_AT_EXIT(OBS_P_OpenPalaceView);if(g.opening){g.opening=0;if(!g.window)g.valid=0;}}
    }
    if(!g.active||!g.valid||g.king)return;
    if(probe->id==OBS_P_CopyPortToWindow&&probe->phase==OBS_EXIT&&probe->ra==0x11581227u&&g.reveal_pending) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);g.reveal_pending=0;g.revealing=1;pamiga_dissolve_begin(&g.dissolve,pamiga_now_us());
    }
    if(probe->id==OBS_P_WaitForKeyOrClick) {
        int phase=probe->ra==0x11580266u?SECTION:probe->ra==0x11580838u?STYLE:
                  probe->ra==0x115808b4u||probe->ra==0x12180230u?WAIT:-1;
        if(phase<0)return;
        if(probe->phase==OBS_ENTER) {
            g.phase=phase;g.armed=g.sent=0;g.waiting=1;
            if(phase==SECTION)g.valid=prompt(p);else if(phase==STYLE)g.valid=preview(p);
            else if(!g.reveal_pending&&!g.revealing)restore(p);
        } else {
            OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);
            if(phase==SECTION){int ok=1,ax=w16q_ret_ax(),clicked=core_word(PA_g_mouseClickButton,&ok);
                int x=core_word(PA_g_clickX,&ok),y=core_word(PA_g_clickY,&ok);
                g.selected=ok?pdos_palace_choose_section(&g.state,ax,clicked,x,y):-1;}
            g.phase=BUSY;g.armed=g.waiting=0;g.fading=g.finish_pending=0;if(phase==STYLE)restore(p);
        }
    }
    if(g.waiting&&probe->id==OBS_P_FlushInputEvents&&probe->phase==OBS_EXIT&&probe->ra==0x10380c3du){OBS_AT_EXIT(OBS_P_FlushInputEvents);g.armed=1;}
#else
    (void)p;(void)probe;
#endif
}
void pamiga_palace_event(const ObsEvent *e)
{
    if(g.opening&&e->type==OBS_DLG_CREATE&&e->u.create.tmpl==148)g.window=e->hwnd;
    if(e->type==OBS_WND_DESTROY&&e->hwnd==g.window){g.window=0;g.armed=g.waiting=0;
        g.reveal_pending=g.revealing=g.fading=g.finish_pending=0;if(!g.run)g.active=0;}
    if(e->type==OBS_WND_DESTROY&&e->hwnd==g.king_window){g.king_ready=0;g.king_window=0;}
}
int pamiga_palace_ready(void)
{
#if CIV_OBSERVER
    if(!g.active||!g.valid||g.depth>1)return 0;
    if(g.king)return g.king_ready&&g.text_depth==g.king_depth&&g.menus==g.king_menu&&own_window(g.king_window);
    if(g.window)return own_window(g.window);
    return g.phase==BUSY&&g.hold_window&&w16q_active()==g.hold_window;
#else
    return 0;
#endif
}
int pamiga_palace_pointer_hidden(void){return g.phase==BUSY||(g.run&&g.phase==WAIT);}
int pamiga_palace_owned(const HostEvent *e)
{
    return ((e->type==HOST_EV_KEYUP||e->type==HOST_EV_KEYDOWN)&&g.keys[e->vk&255u])||
        (g.mouse&&(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
int pamiga_palace_filter(PamigaPalace *p,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    unsigned vk=e->vk&255u,ch=0;int picked=-1,n=0,clicked=0;
    if(e->type==HOST_EV_KEYUP){g.keys[vk]=0;return 0;}
    if(e->type==HOST_EV_LBUTTONUP){g.mouse&=~1;return 0;}
    if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->frame!=PI_FRAME_AMIGA||present_profile_visible()!=PRESENT_PROFILE_AMIGA||!pamiga_palace_ready())return 0;
    if(e->type==HOST_EV_KEYDOWN) {
        if(g.keys[vk])return 0;g.keys[vk]=1;if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;
        ch=(e->ch&0x8000u)?e->ch&255u:vk;
    } else if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN) {
        g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;clicked=1;
        if(e->x<0||e->x>=320||e->y<0||e->y>=200)return 0;
    } else return 0;
    if(g.sent)return 0;
    if(g.king&&g.king_ready){n=core_click(control(g.king_window,101),out,max);if(n)g.sent=1;return n;}
    if(!g.armed||!g.waiting||g.reveal_pending||g.revealing)return 0;
    if(g.phase==SECTION) {
        if(clicked){picked=e->y<154?(e->x+12)/48+1:e->x/107+9;if(picked<1||picked>11||picked==8)return 0;
            ch=(unsigned)(picked<9?'0'+picked:'a'+picked-9);}
        else {if(ch>='A'&&ch<='C')ch+=32;if(!((ch>='1'&&ch<='7')||(ch>='a'&&ch<='c')))return 0;}
        picked=pdos_palace_choose_section(&g.state,(int)ch,0,0,0);if(picked<1||picked==8||picked>11)return 0;
    } else if(g.phase==STYLE) {
        if(clicked){picked=e->x/107;ch=(unsigned)('1'+picked);}
        else picked=pdos_palace_choose_style((int)ch,0,0);
        if(picked<0||picked>2)return 0;
    } else if(g.phase==WAIT) {
        memcpy(g.fade_rgb,p->canvas.rgb,sizeof g.fade_rgb);g.fade_start=pamiga_now_us();
        g.finish_window=g.window;g.fading=1;g.finish_pending=0;g.sent=1;return 0;
    }else return 0;
    n=key(ch,out,max);if(n)g.sent=1;return n;
#else
    (void)p;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_palace_release(PamigaPalace *p,HostEvent *out,int max)
{
#if CIV_OBSERVER
    int n;
    if(!g.finish_pending)return 0;
    if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||!g.active||!g.valid||!g.waiting||g.phase!=WAIT||
       g.window!=g.finish_window||!own_window(g.finish_window)) {
        g.finish_pending=g.fading=0;g.sent=0;restore(p);return 0;
    }
    n=key(27,out,max);if(n)g.finish_pending=0;return n;
#else
    (void)p;(void)out;(void)max;return 0;
#endif
}
