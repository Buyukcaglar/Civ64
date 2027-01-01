/* Native city View, founding, capture, disorder and celebration.
 * Core11B0 generates the layout once. Its semantic draw arguments are
 * observed and translated to native Amiga cuts; no RNG calls or VM writes. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "input.h"
#include "present.h"
#include "dos/pdos_charmap.h"
#include "pamiga_aerial.h"
#include "pamiga_ui.h"
#include "pamiga_profile.h"
#include "pamiga_core.h"
static PamigaAerial *g_owner;
static struct {
    int depth,active,valid,ready,armed,waiting,sent,city,owner,roads,modern,people;
    uint16_t window;
    uint32_t buildings;
    uint8_t keys[256];
    int mouse,captions,citizens,foreground,mode,fx,step,era;
    int collecting,omit_piece,construction,revealed,clock_started,done,skip_kind,view_fade,found_hold;
    int found_outer,pending_ack,painting_effect,pending_hold;
    uint16_t pending_window,hold_under;
    uint64_t now_us,start_us,view_start_us,found_start_us,found_end_us,ack_us;
    uint8_t found_rgb[768],view_rgb[768];
} g;
int pamiga_aerial_init(PamigaAerial *a,const PamigaAssets *assets)
{
    if(!a)return 0;memset(a,0,sizeof *a);a->assets=assets;g_owner=a;
    if(!pamiga_canvas_init(&a->canvas,320,200)||!pamiga_canvas_init(&a->work,320,200)||!pamiga_canvas_init(&a->base,320,200)||
       !pamiga_canvas_init(&a->omitted,320,200)||!pamiga_canvas_init(&a->hold,320,200)){pamiga_aerial_free(a);return 0;}return 1;
}
void pamiga_aerial_free(PamigaAerial *a)
{
    if(!a)return;pamiga_canvas_free(&a->canvas);pamiga_canvas_free(&a->work);pamiga_canvas_free(&a->base);
    pamiga_canvas_free(&a->omitted);pamiga_canvas_free(&a->hold);memset(a,0,sizeof *a);if(g_owner==a)g_owner=NULL;
}
void pamiga_aerial_reset(void){memset(&g,0,sizeof g);}
#if CIV_OBSERVER
static int knows(int owner,int advance,int *ok)
{
    return (core_word(PA_g_civKnownAdvances+10u*(unsigned)owner+2u*(unsigned)(advance/16),ok)&(1u<<(advance%16)))!=0;
}
static void cut(PamigaAerial *a,const char *name,int sx,int sy,int w,int h,int x,int y,unsigned mode)
{
    const AmigaImage *im=pamiga_assets_image(a->assets,name);
    if(!im||sx<0||sy<0||w<1||h<1||sx+w>im->width||sy+h>im->height){g.valid=0;return;}
    pamiga_canvas_image(g.painting_effect?&a->canvas:&a->work,im,(int16_t)sx,(int16_t)sy,(int16_t)w,(int16_t)h,(int16_t)x,(int16_t)y,mode);
    if(g.collecting&&!g.omit_piece)pamiga_canvas_image(&a->omitted,im,(int16_t)sx,(int16_t)sy,(int16_t)w,(int16_t)h,(int16_t)x,(int16_t)y,mode);
}
static void caption(PamigaAerial *a,const AmigaFont *font,int x,int y,const uint8_t *s,uint32_t n,int pen)
{
    pamiga_canvas_text(&a->work,font,(int16_t)x,(int16_t)y,s,n,(uint8_t)pen,0,0);
    if(g.collecting)pamiga_canvas_text(&a->omitted,font,(int16_t)x,(int16_t)y,s,n,(uint8_t)pen,0,0);
}
static int wonder_rect(PamigaAerial *a,int id,int r[4])
{
    uint32_t n;const uint8_t *p=pamiga_assets_hunk(a->assets,97,&n);int i;
    if(!p||id<1||id>21||n<8u*(unsigned)(id+1))return 0;
    p+=8*id;for(i=0;i<4;i++)r[i]=256*p[2*i]+p[2*i+1];
    r[2]=r[2]-r[0]+1;r[3]=r[3]-r[1]+1;return r[2]>0&&r[3]>0;
}
static void building(PamigaAerial *a,int id,int x,int y)
{
    if(id<0||id>22){g.valid=0;return;}
    cut(a,g.modern?"citypix3.pic":"citypix2.pic",50*(id/4)+1,50*(id%4)+1,49,49,x,y,PAMIGA_BLIT_ZERO);
}
static int begin(PamigaAerial *a)
{
    uint8_t city[28];int ok=1,human,i,r[4];const AmigaImage *hill=pamiga_assets_image(a->assets,"hill.pic");
    if(g.city<0||g.city>=128||!hill||w16q_read((vptr_t)(PA_g_cities+28u*(unsigned)g.city),city,28)!=28)return 0;
    g.owner=city[11];human=core_word(PA_g_humanPlayer,&ok);if(g.owner>7||human<0||human>7||city[6]==255)return 0;
    g.buildings=city[0]+((uint32_t)city[1]<<8)+((uint32_t)city[2]<<16)+((uint32_t)city[3]<<24);
    g.roads=knows(g.owner,58,&ok);g.modern=knows(g.owner,37,&ok);g.people=knows(human,35,&ok);
    if(!ok)return 0;
    pamiga_canvas_palette(&a->work,hill->rgb);pamiga_canvas_palette(&a->omitted,hill->rgb);
    g.omit_piece=0;cut(a,"hill.pic",0,0,320,200,0,0,PAMIGA_BLIT_OPAQUE);
    for(i=1;i<=21;i++)if((0x808au&(1u<<i))&&core_word(PA_g_wonderCities+2u*(unsigned)i,&ok)==g.city) {
        if(!wonder_rect(a,i,r))return 0;
        g.omit_piece=g.construction&&g.mode==i+24;
        cut(a,"wonders2.pic",r[0],r[1],r[2],r[3],r[0]+(r[0]<10?-1:2)+(i==3?80:0),i<=7?0:r[1]-6,PAMIGA_BLIT_ZERO);
    }
    if(g.buildings&0x40000u) {
        int x=core_word(0x12d8394cu,&ok)==g.city?45:0;
        g.omit_piece=g.construction&&g.mode==19;
        for(;x<310;x+=45)building(a,17,x,2);
    }
    g.omit_piece=0;
    return ok&&g.valid;
}
static void foreground(PamigaAerial *a)
{
    int x;
    g.omit_piece=g.construction&&g.mode==8;
    if(g.buildings&0x80u){for(x=0;x<320;x+=43){if(x==172)x=191;building(a,22,x,108);}building(a,6,142,108);}
    g.omit_piece=g.construction&&g.mode==13;
    if(g.buildings&0x1000u){for(x=0;x<310;x+=46)building(a,21,x,115);building(a,11,0,115);}
    g.omit_piece=0;
    g.foreground=1;
}
static int clamp(int n,int lo,int hi){return n<lo?lo:n>hi?hi:n;}
static void citizens(PamigaAerial *a)
{
    int ok=1,size,special,happy,unhappy,workers,count[4],group,i,x=24,pitch;uint16_t types;
    uint32_t city=PA_g_cities+28u*(unsigned)g.city;
    if(core_word(PA_g_currentCity,&ok)!=g.city){g.valid=0;return;}
    {int good=0;size=w16q_rd8((vptr_t)(city+7),&good);if(!good)ok=0;}types=(uint16_t)core_word(city+20,&ok);
    special=core_word(PA_g_citySpecialistCount,&ok);happy=core_word(PA_g_cityHappyCount,&ok);unhappy=core_word(PA_g_cityUnhappyCount,&ok);
    if(!ok||size<1||size>127||special<0||special>size){g.valid=0;return;}
    /* Nativea91f0 and core11B0:1455..1517 share this display-only clamp. */
    happy=clamp(happy,0,size);unhappy=clamp(unhappy,0,size);workers=clamp(size-special,0,99);
    while(happy+unhappy>workers){happy=clamp(happy-1,0,size);unhappy=clamp(unhappy-1,0,size);}
    count[0]=happy;count[1]=size-special-happy-unhappy;count[2]=unhappy;count[3]=special;
    pitch=size*12>256?256/size:12;
    for(group=0;group<4;group++) {
        if(group==3)x+=12;
        for(i=0;i<count[group];i++,x+=pitch) {
            int frame=group<3?2*group+(i&1):5+(i<8?(types>>(2*i))&3:1);
            cut(a,"pop.pic",1+35*frame,g.people?1:52,34,50,x,140,PAMIGA_BLIT_ZERO);
        }
        if(group<2&&count[group])x+=8;
    }
    g.citizens=1;
}
static void keep(PamigaAerial *a)
{pamiga_canvas_palette(&a->base,a->work.rgb);pamiga_canvas_copy(&a->base,&a->work,0,0,320,200,0,0);}
static void restore(PamigaAerial *a)
{pamiga_canvas_palette(&a->canvas,a->base.rgb);pamiga_canvas_copy(&a->canvas,&a->base,0,0,320,200,0,0);}
static int beword(const uint8_t *p,unsigned n)
{unsigned v=256u*p[n]+p[n+1];return v<32768u?(int)v:(int)v-65536;}
static void paint_effect(PamigaAerial *a)
{
    const uint8_t *table;uint32_t bytes;const char *name;int k,frame,pos,x,y,sx,sy,w,h,native_step;
    restore(a);
    if(g.step<0)return;
    if(g.fx==4){
        pos=80+g.step;if(pos>119)pos=119;
        for(k=0;k<4;k++)cut(a,"settlers.pix",1,1+16*((pos+k)&3),47,15,pos+13*k,120+((10*k)&15),PAMIGA_BLIT_ZERO);
        return;
    }
    if(g.fx==1){
        native_step=g.step;pos=3*native_step;frame=native_step%10;
        name=g.era==0?"invader3.pix":g.era==1?"invader2.pix":"invaders.pix";
        sx=79*(frame%4)+(g.era==0?1:0);sy=(g.era==0?66:61)*(frame/4)+(g.era==0?1:2);
        h=g.era==0?65:60;
        for(k=336;k>=0;k-=48){x=pos-k;if(x>-48&&x<320)cut(a,name,sx,sy,78,h,x,132,PAMIGA_BLIT_ZERO);}
        return;
    }
    table=pamiga_assets_hunk(a->assets,97,&bytes);if(!table||bytes<0x162){g.valid=0;return;}
    native_step=g.step;pos=g.fx==2?-48+3*native_step:420-3*native_step;
    name=g.fx==2?(g.era?"riot.pix":"riot2.pix"):(g.era?"love2.pix":"love1.pix");
    w=g.fx==2&&!g.era?74:78;h=g.fx==2&&g.era?63:65;
    for(k=0;k<4;k++){
        x=beword(table,0x152u+2u*(unsigned)k);x=pos+(g.fx==3?3*x/2:x);
        y=132+beword(table,0x15au+2u*(unsigned)k);frame=(native_step+3*k)%10;
        if(x>-48&&x<320)cut(a,name,1+(w+1)*(frame%4),1+(h+1)*(frame/4),w,h,x,y,PAMIGA_BLIT_ZERO);
    }
}
static void city_effect(PamigaAerial *a)
{g.painting_effect=1;paint_effect(a);g.painting_effect=0;}
static void copy_canvas(PamigaCanvas *dst,const PamigaCanvas *src)
{pamiga_canvas_palette(dst,src->rgb);pamiga_canvas_copy(dst,src,0,0,320,200,0,0);}
static void found_hold(PamigaAerial *a,uint64_t now,int skipped)
{
    uint64_t ticks,start;if(g.found_hold||!g.clock_started)return;
    ticks=pamiga_fx_ticks(now,g.start_us);g.step=ticks/10u>=39u?39:(int)(ticks/10u);
    city_effect(a);copy_canvas(&a->hold,&a->canvas);memcpy(g.found_rgb,a->base.rgb,768);
    start=g.start_us+8000000u;
    if(skipped){uint64_t next=(ticks/10u+1u)*200000u;start=g.start_us+next;if(start>g.start_us+8000000u)start=g.start_us+8000000u;}
    g.found_start_us=start;
#ifdef CIV_ATARI_ST
    /* The sole ST _VBfade2 call (5c18a) waits5VBlanks per decrement of
     * an uninitialised local RGB4 array. Use its bounded maximum15 steps;
     * its unknowable stack residue cannot be inferred from the fixed RGB3
     * hardware palette. This75tick hold is an explicit timing adaptation. */
    g.found_end_us=start+20000u*75u;
#else
    g.found_end_us=start+20000u*5u*pamiga_fx_rgb4_steps(g.found_rgb);
#endif
    g.found_hold=1;
}
static void message(PamigaAerial *a,const uint8_t *text,uint32_t n)
{
    PamigaMenu menu;uint8_t body[512];int attempt,built=0;
    /* DOS O19:0DFB places this city-view message at80,8. Keep the native
       display font when it fits; a compact native font preserves longer core
       messages within the narrower right-hand area instead of dropping rows. */
    for(attempt=0;attempt<2&&!built;attempt++) {
        uint32_t pos=0,used=0,lines=0;const AmigaFont *font=pamiga_assets_font(a->assets,attempt?1u:6u);
        if(!font)continue;
        while(pos<n){uint32_t start=pos,end=pos,space=pos,len;
            while(end<n&&text[end]!='\n'&&pamiga_text_width(font,text+start,end-start+1u)<=229){if(text[end]==' ')space=end;end++;}
            if(end<n&&text[end]!='\n'&&space>start)end=space;if(end==start)end++;
            len=end-start;if(used+len+1>=sizeof body)break;
            memcpy(body+used,text+start,len);used+=len;body[used++]='\n';lines++;pos=end;
            while(pos<n&&(text[pos]==' '||text[pos]=='\n'||text[pos]=='\r'))pos++;
        }
        built=pos==n&&pamiga_menu_build(&menu,font,body,used,80,8)&&menu.lines==lines&&
              menu.x+menu.width+3<=320&&menu.y+menu.height+3<=200;
    }
    if(!built){g.valid=0;return;}pamiga_menu_draw(&a->work,&menu,-1);
    if(g.collecting)pamiga_menu_draw(&a->omitted,&menu,-1);
}
static int effect_probe(PamigaAerial *a,const ObsProbe *p)
{
    int k=0,ok=1,human,owner;
    if(p->id==OBS_P_PlayCityCaptureAnimation)k=1;
    if(p->id==OBS_P_PlayCivilDisorderAnimation)k=2;
    if(p->id==OBS_P_PlayCelebrationAnimation)k=3;
    if(p->id==OBS_P_ShowCityFoundedAnimation)k=4;
    if(!k)return 0;
    if(p->phase==OBS_EXIT){
        OBS_AT_EXIT(OBS_P_PlayCityCaptureAnimation);OBS_AT_EXIT(OBS_P_PlayCivilDisorderAnimation);
        OBS_AT_EXIT(OBS_P_PlayCelebrationAnimation);OBS_AT_EXIT(OBS_P_ShowCityFoundedAnimation);
        if(k==4)g.found_outer=0;
        if(g.fx==k){g.active=g.ready=g.armed=0;g.fx=0;}return 1;
    }
    if(k==4){
        const AmigaImage *hill=pamiga_assets_image(a->assets,"hill.pic");
        g.city=w16q_arg16(p,0);g.active=1;g.valid=g.city>=0&&g.city<128;g.ready=g.armed=g.waiting=g.sent=0;
        g.window=0;g.depth=0;g.fx=4;g.step=0;g.mode=-3;g.found_outer=1;g.hold_under=w16q_active();
        g.collecting=g.construction=g.view_fade=g.clock_started=g.done=g.skip_kind=g.pending_ack=0;
        g.found_hold=0;
        if(!hill){g.valid=0;return 1;}pamiga_canvas_palette(&a->work,hill->rgb);
        cut(a,"hill.pic",0,0,320,200,0,0,PAMIGA_BLIT_OPAQUE);return 1;
    }
    if(!g.active||!g.valid||!g.ready||g.mode!=-2||g.depth){g.valid=0;return 1;}
    g.fx=k;g.step=-1;g.armed=g.sent=0;g.clock_started=0;g.done=g.skip_kind=g.pending_ack=0;
    human=core_word(PA_g_humanPlayer,&ok);owner=k==1?w16q_arg16(p,0):human;
    if(!ok||owner<0||owner>7){g.valid=0;return 1;}
    g.era=k==1?(knows(owner,34,&ok)?(knows(owner,58,&ok)?2:1):0):knows(owner,k==2?13:35,&ok);
    if(!ok)g.valid=0;return 1;
}
#endif
void pamiga_aerial_probe(PamigaAerial *a,const ObsProbe *p)
{
#if CIV_OBSERVER
    if(effect_probe(a,p))return;
    if(p->id==OBS_P_ShowCityView) {
        if(p->phase==OBS_ENTER) {
            g.depth++;
            if(g.depth==1){
                if(g.fx==4&&g.clock_started)found_hold(a,p->t_us,g.skip_kind!=0);
                g.mode=w16q_arg16(p,1);g.active=g.mode>=-3&&g.mode<=45;g.city=w16q_arg16(p,0);g.fx=0;
                g.construction=g.mode>=0;g.collecting=g.construction;
                g.omit_piece=g.revealed=g.clock_started=g.done=g.view_fade=g.pending_ack=g.pending_hold=0;
                g.valid=g.active;g.ready=g.armed=g.waiting=g.sent=g.captions=g.citizens=g.foreground=0;g.window=0;
            }
        } else {OBS_AT_EXIT(OBS_P_ShowCityView);if(g.depth==1&&g.mode!=-2)g.active=g.ready=g.armed=0;if(g.depth>0)g.depth--;}
    }
    if(!g.active||g.depth>1||!g.valid)return;
    if(g.fx){
        if(g.fx==4&&p->id==OBS_P_DrawCenteredShadowedScreenText&&p->phase==OBS_ENTER&&p->ra==0x11b81698u){
            uint8_t raw[256],fold[512];unsigned n;int ok=1,x;uint32_t ptr=w16q_arg32(p,0);const AmigaFont *font=pamiga_assets_font(a->assets,6);
            for(n=0;n<sizeof raw;n++){raw[n]=w16q_rd8((ptr&0xffff0000u)|((ptr+n)&65535u),&ok);if(!ok||!raw[n])break;}
            if(!ok||n==sizeof raw){g.valid=0;return;}n=(unsigned)pdos_fold(raw,n,fold,sizeof fold);x=160-pamiga_text_width(font,fold,n)/2;
            pamiga_canvas_text(&a->work,font,(int16_t)x,4,fold,n,0,0,0);
        }
        if(p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT){
            uint32_t ra=p->ra;OBS_AT_EXIT(OBS_P_CopyPortToWindow);
            if(g.fx==4&&ra==0x11b816dcu){keep(a);restore(a);g.ready=g.valid;}
            if((g.fx==1&&ra==0x11b01ef4u)||(g.fx==2&&ra==0x11b022c4u)||(g.fx==3&&ra==0x11b0261au)||(g.fx==4&&ra==0x11b8181du)){
                if(!g.clock_started){g.clock_started=1;g.start_us=p->t_us;}
                g.ready=g.valid;
            }
        }
        if(p->id==OBS_P_IsKeyPending&&p->phase==OBS_ENTER&&
           (p->ra==0x11b01effu||p->ra==0x11b022cfu||p->ra==0x11b02625u||p->ra==0x11b81842u))if(!g.sent)g.armed=1;
        if(g.fx==4&&p->id==OBS_P_FlushInputEvents&&p->phase==OBS_EXIT&&p->ra==0x11b8175au){
            OBS_AT_EXIT(OBS_P_FlushInputEvents);g.armed=1;g.clock_started=1;g.start_us=p->t_us;
        }
        return;
    }
    if(p->id==OBS_P_GR_DialogOpen&&p->phase==OBS_EXIT&&p->ra==0x11b00a3bu) {
        OBS_AT_EXIT(OBS_P_GR_DialogOpen);g.valid=g.window!=0&&begin(a);return;
    }
    if(p->phase==OBS_ENTER&&(p->id==OBS_P_DrawCityViewRoadTile||p->id==OBS_P_DrawCityViewHouse||p->id==OBS_P_DrawCityViewBuilding)) {
        int gx=w16q_arg16(p,0),gy=w16q_arg16(p,1),id=w16q_arg16(p,2),x;
        if(gx<0||gx>18||gy<0||gy>11){g.valid=0;return;}x=16*gx+8*(gy&1);g.omit_piece=0;
        if(p->id==OBS_P_DrawCityViewRoadTile) {
            if(id<0||id>15){g.valid=0;return;}
            cut(a,"citypix1.pic",24*(id&7),(g.roads?81:65)+8*(id/8),24,8,x-5,8*gy+50,PAMIGA_BLIT_ZERO);
        } else if(p->id==OBS_P_DrawCityViewHouse) {
            int style=w16q_arg16(p,3);
            if(id<0||id>3||style<0||style>4){g.valid=0;return;}
            cut(a,"citypix1.pic",64*style+1+32*(id&1),1+32*(id/2),31,31,x,8*gy+26,PAMIGA_BLIT_ZERO);
        } else if(id<48){g.omit_piece=g.construction&&(id==g.mode-2||id==g.mode+24);building(a,id,x<9?0:x-9,8*gy+16);}
        else {
            int r[4];if(!wonder_rect(a,id-48,r)){g.valid=0;return;}
            g.omit_piece=g.construction&&(id==g.mode-2||id==g.mode+24);
            cut(a,"wonders.pic",r[0],r[1],r[2],r[3],x<9?0:x-9,8*gy+66-r[3],PAMIGA_BLIT_ZERO);
        }
        g.omit_piece=0;
    }
    if(p->id==OBS_P_DrawCityViewCitizens&&p->phase==OBS_ENTER&&p->ra==0x11b01016u) {
        foreground(a);if(g.mode==-1)citizens(a);
    }
    if(p->id==OBS_P_DrawCenteredShadowedScreenText&&p->phase==OBS_ENTER&&(p->ra==0x11b01068u||p->ra==0x11b010acu)) {
        uint8_t text[384];char raw[128];const AmigaFont *font=pamiga_assets_font(a->assets,6);uint32_t n,address=w16q_arg32(p,0);
        int y=p->ra==0x11b01068u?2:15,x,ok=1;
        if(!g.foreground)foreground(a);
        for(n=0;n<sizeof raw;n++) {
            raw[n]=(char)w16q_rd8((vptr_t)((address&0xffff0000u)|((address+n)&65535u)),&ok);
            if(!ok){g.valid=0;return;}if(!raw[n])break;
        }
        if(n==sizeof raw){g.valid=0;return;}
        n=(uint32_t)pdos_fold((const uint8_t *)raw,strlen(raw),text,sizeof text);x=160-pamiga_text_width(font,text,n)/2;
        if(p->ra==0x11b010acu&&!g.captions){message(a,text,n);g.captions=2;return;}
        caption(a,font,x+1,y+1,text,n,0);caption(a,font,x,y,text,n,4);
        g.captions|=y==2?1:2;
    }
    if(p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT&&p->ra==0x11b010feu) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);g.ready=g.valid&&g.captions&&(g.mode!=-1||g.citizens);keep(a);g.collecting=0;
        if(g.construction){
            copy_canvas(&a->canvas,&a->omitted);g.start_us=p->t_us;g.clock_started=1;
            pamiga_dissolve_begin(&a->reveal,g.start_us+1200000u);
        }else if(g.mode==-3){
            const AmigaImage *pal=pamiga_assets_image(a->assets,"hill.pal");
            if(!pal){g.valid=0;return;}memcpy(g.view_rgb,pal->rgb,768);
            g.view_fade=1;g.view_start_us=g.found_hold&&g.found_end_us>p->t_us?g.found_end_us:p->t_us;
            if(!g.found_hold)restore(a);
        }else if(!g.found_hold)restore(a);
    }
    if(p->id==OBS_P_WaitForKeyOrClick&&p->phase==OBS_ENTER&&p->ra==0x11b01135u)g.waiting=1;
    if(p->id==OBS_P_FlushInputEvents&&p->phase==OBS_EXIT&&p->ra==0x10380c3du&&g.waiting) {
        OBS_AT_EXIT(OBS_P_FlushInputEvents);g.armed=1;
    }
#else
    (void)a;(void)p;
#endif
}
void pamiga_aerial_event(const ObsEvent *e)
{
    if(e->type==OBS_WND_DESTROY&&e->hwnd==g.hold_under)g.hold_under=0;
    if(g.active&&g.depth<=1&&e->type==OBS_DLG_CREATE&&e->u.create.tmpl==148&&!g.window)g.window=e->hwnd;
    if(e->type==OBS_WND_DESTROY&&e->hwnd==g.window){
#if CIV_OBSERVER
        if(g.fx==4&&g_owner&&g.clock_started&&(g.sent||pamiga_fx_ticks(e->t_us,g.start_us)>=400u))
            found_hold(g_owner,e->t_us,g.skip_kind!=0);
#endif
        g.window=0;g.ready=g.armed=g.pending_ack=0;
    }
}
#if CIV_OBSERVER
static int hold_visible(void)
{
    W16qWnd w;uint16_t active=w16q_active();
    return g.found_hold&&g.now_us<g.found_end_us&&active&&
           (active==g.window||active==g.hold_under)&&w16q_wnd(active,&w)&&w.shown&&w.enabled;
}
#endif
int pamiga_aerial_draw(PamigaAerial *a,uint64_t now)
{
#if CIV_OBSERVER
    uint64_t ticks;uint8_t rgb[768];g.now_us=now;
    if(g.fx&&g.clock_started&&g.valid&&g.ready){
        uint64_t at=now;
        if(g.pending_ack&&g.ack_us<at)at=g.ack_us;
        ticks=pamiga_fx_ticks(at,g.start_us);
        if(g.fx==4){
            g.step=ticks/10u>=39u?39:(int)(ticks/10u);
            g.done=ticks>=400u;
            if(g.done&&!g.found_hold)found_hold(a,at,0);
        }else{
            int count=g.fx==1?220:156;
            g.step=ticks<2u?-1:(ticks/2u>=(uint64_t)count?count-1:(int)(ticks/2u)-1);
            g.done=ticks>=2u*(unsigned)count;
        }
        city_effect(a);
    }
    if(g.found_hold){
        if(now>=g.found_end_us)g.found_hold=0;
        else if(hold_visible()){
            copy_canvas(&a->canvas,&a->hold);
            (void)pamiga_fx_rgb4_out(g.found_rgb,pamiga_fx_ticks(now,g.found_start_us),5,rgb);
            pamiga_canvas_palette(&a->canvas,rgb);return 1;
        }
    }
    if(!pamiga_aerial_ready())return 0;
    if(!g.fx&&g.view_fade){
        restore(a);
        if(pamiga_fx_rgb4_in(g.view_rgb,pamiga_fx_ticks(now,g.view_start_us),7,rgb))g.view_fade=0;
        pamiga_canvas_palette(&a->canvas,rgb);
    }else if(!g.fx&&g.construction&&!g.revealed&&g.clock_started){
        ticks=pamiga_fx_ticks(now,g.start_us);
        if(ticks<60u)copy_canvas(&a->canvas,&a->omitted);
        else if(g.pending_ack&&g.pending_hold)g.revealed=1;
        else if(pamiga_dissolve_advance(&a->reveal,&a->canvas,&a->base,now))g.revealed=1;
    }
    return 1;
#else
    (void)a;(void)now;return 0;
#endif
}
int pamiga_aerial_ready(void)
{
#if CIV_OBSERVER
    W16qWnd w;if(hold_visible())return 1;
    return g.active&&g.valid&&g.ready&&g.depth<=1&&g.window&&w16q_active()==g.window&&w16q_wnd(g.window,&w)&&w.shown&&w.enabled;
#else
    return 0;
#endif
}
int pamiga_aerial_owned(const HostEvent *e)
{
    return ((e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_KEYUP)&&g.keys[e->vk&255u])||
           (g.mouse&&(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
int pamiga_aerial_pointer_hidden(void){return g.fx!=0||g.found_hold||(g.found_outer&&g.mode==-3);}
#if CIV_OBSERVER
static int founded_click(HostEvent *out,int max)
{
    W16qWnd w;W16qRgn vis;int i,x,y;
    if(max<3||!w16q_wnd(g.window,&w)||w16q_wnd_vis(g.window,&vis)!=0)return 0;
    x=w.cr.l+32;y=w.cr.t+32;
    for(i=0;i<vis.n;i++)if(x>=vis.r[i].l&&x<vis.r[i].r&&y>=vis.r[i].t&&y<vis.r[i].b)break;
    if(i==vis.n)return 0;
    memset(out,0,3u*sizeof *out);out[0].type=HOST_EV_MOUSEMOVE;out[0].x=(int16_t)x;out[0].y=(int16_t)y;
    out[1]=out[0];out[1].type=HOST_EV_LBUTTONDOWN;out[1].buttons=1;
    out[2]=out[0];out[2].type=HOST_EV_LBUTTONUP;return 3;
}
static int escape_pair(HostEvent *out,int max)
{
    if(max<2)return 0;memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;
    out[0].vk=27;out[0].scan=1;out[0].ch=0x801b;
    out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;return 2;
}
static int action_ready(void)
{
    W16qWnd w;
    return g.active&&g.valid&&g.ready&&g.armed&&!g.sent&&g.window&&
           w16q_active()==g.window&&w16q_wnd(g.window,&w)&&w.shown&&w.enabled&&
           present_profile_visible()==PRESENT_PROFILE_AMIGA&&pamiga_view()==PAMIGA_VIEW_AERIAL;
}
#endif
int pamiga_aerial_filter(const HostEvent *e,HostEvent *out,int max)
{
    if(e->type==HOST_EV_KEYUP){g.keys[e->vk&255u]=0;return 0;}
    if(e->type==HOST_EV_LBUTTONUP){g.mouse&=~1;return 0;}
    if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(!pamiga_aerial_ready()||e->frame!=PI_FRAME_AMIGA)return 0;
    if(e->type==HOST_EV_KEYDOWN) {
        unsigned vk=e->vk&255u;if(g.keys[vk])return 0;g.keys[vk]=1;
        if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;
    } else if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN)g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;
    else return 0;
#if CIV_OBSERVER
    /* Every acknowledgement remains a queued real core event. While a native
     * wait/reveal owns the page, remember its kind and original window only. */
    if(!g.active||!g.window||g.sent||g.pending_ack||(g.fx&&!g.clock_started)||
       present_profile_visible()!=PRESENT_PROFILE_AMIGA||pamiga_view()!=PAMIGA_VIEW_AERIAL)return 0;
    g.pending_ack=e->type==HOST_EV_KEYDOWN?1:2;g.pending_window=g.window;g.ack_us=g.now_us;
    g.pending_hold=g.construction&&pamiga_fx_ticks(g.now_us,g.start_us)<60u&&g.pending_ack==1;
    if(g.fx&&g.clock_started){
        uint64_t cadence=g.fx==4?10u:2u,ticks=pamiga_fx_ticks(g.now_us,g.start_us);
        g.ack_us=g.start_us+(ticks/cadence+1u)*cadence*20000u;
        if(g.fx==4){g.skip_kind=g.pending_ack;found_hold(g_owner,g.now_us,1);}
    }
    return pamiga_aerial_release(out,max);
#else
    (void)out;(void)max;return 0;
#endif
}
int pamiga_aerial_release(HostEvent *out,int max)
{
#if CIV_OBSERVER
    int n;
    if(g.pending_ack&&(present_profile_visible()!=PRESENT_PROFILE_AMIGA||pamiga_view()!=PAMIGA_VIEW_AERIAL||
       g.pending_window!=g.window||w16q_active()!=g.window)){
        /* A scene/profile change cancels the queued action, not ownership of
         * the physical key/button release. Undo only its unsubmitted visuals. */
        if(g.fx==4&&!g.sent){g.found_hold=0;g.skip_kind=0;}
        if(g.construction&&g.pending_hold)g.revealed=0;
        g.pending_ack=g.pending_hold=0;
    }
    if(!action_ready())return 0;
    if(g.pending_ack){
        if(g.pending_window!=g.window){g.pending_ack=0;return 0;}
        if(g.now_us<g.ack_us||g.view_fade||(g.construction&&!g.revealed))return 0;
        /* Founding checks keyboard again after destroying its first window.
         * Preserve the user's actual key/mouse distinction through that check. */
        n=g.fx==4&&g.pending_ack==2?founded_click(out,max):escape_pair(out,max);
        if(n){g.sent=1;g.pending_ack=0;}return n;
    }
    if(g.fx&&g.done){
        /* Neutral mouse completion ends only the obsolete Windows duration;
         * unlike a key it cannot suppress the subsequent founded city View. */
        n=founded_click(out,max);if(n)g.sent=1;return n;
    }
#else
    (void)out;(void)max;
#endif
    return 0;
}
