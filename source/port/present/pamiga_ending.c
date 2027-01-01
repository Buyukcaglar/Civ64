/* Native ending/news/replay presentation. Game decisions, replay territory,
 * chronology, random draws and wait completion remain owned by the core. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "pamiga_profile.h"
#include "dos/pdos_charmap.h"
#include "pamiga_ending.h"
#include "pamiga_ui.h"
#include "pamiga_fx.h"
#include "pamiga_place.h"
#include "pamiga_core.h"

enum {NONE,NEWS,ARRIVAL,DESTROYED,REPLAY,CONQUEST,ABOUT};
static struct {
    int kind,valid,ready,opening,armed,sent,waiting,mode,arriving,human,phase;
    int step,caption,story_count,portrait,head_count,head_slot,face,heads[14],line,pen;
    int random_count,menus,replay_owner,conquest_owner,brush_pending;
    int arrival_started,arrival_scene_ready,arrival_done,arrival_ack,arrival_mark;
    int arch_started,arch_done,arch_exited,arch_pending,arch_ack;
    int leader_count,leader_capture,leader_shown,leader_stage,leader_final,leader_done,leader_ack;
    struct {int portrait,slot,ready;uint64_t caption_at;uint8_t caption[2][512];} leader[14];
    uint8_t final_text[2][512];
    uint64_t leader_at;
    PamigaDissolve dissolve;
    uint64_t arrival_at,arrival_scene_at;
    uint64_t arch_at,arch_deadline;
    uint16_t window,hold_window,brush,dc;
    uint32_t generation,drawn,wait_ra;
    uint8_t keys[256],jitter[16];int mouse;
    uint8_t text[512],headline[512],caption_text[2][512],story[24][256];
} g;

int pamiga_ending_init(PamigaEnding *e,const PamigaAssets *assets)
{
    static const char *names[]={"planet1.pix","planet2.pix","spacest.pix","arch.pix","slam1.pix","slam1.pal","slam2.bbm"};
    unsigned i;if(!e||!assets)return 0;memset(e,0,sizeof *e);
    if(!pamiga_map_art_init(&e->art,assets))return 0;
    for(i=0;i<sizeof names/sizeof names[0];i++)if(!pamiga_assets_image(assets,names[i])) {
#ifdef CIV_ATARI_ST
        /* Permit explicitly selected older partial folders. The supplied
         * review folder has the complete ZIP-recovered SLAM1; an absent one
         * still makes only its affected composition refuse to publish. */
        if(i==4||i==5)continue;
#endif
        return 0;
    }
    for(i=1;i<=6;i++)if(!pamiga_assets_font(assets,i))return 0;
    if(!pamiga_canvas_init(&e->base,320,200)||!pamiga_canvas_init(&e->work,320,200)||
       !pamiga_canvas_init(&e->canvas,320,200)||!pamiga_canvas_init(&e->arrival_scene,320,200)||
       !pamiga_palace_init(&e->palace,assets)){
        pamiga_ending_free(e);return 0;
    }return 1;
}
void pamiga_ending_free(PamigaEnding *e)
{
    if(!e)return;pamiga_canvas_free(&e->base);pamiga_canvas_free(&e->work);
    pamiga_canvas_free(&e->canvas);pamiga_canvas_free(&e->arrival_scene);pamiga_palace_free(&e->palace);memset(e,0,sizeof *e);
}
void pamiga_ending_reset(void){memset(&g,0,sizeof g);g.caption=-1;g.portrait=-1;}
#if CIV_OBSERVER
static uint32_t fp(uint32_t p,unsigned n){return(p&0xffff0000u)|((p+n)&65535u);}
static uint8_t read_byte(uint32_t p,int *ok){int valid=0;uint8_t v=w16q_rd8(p,&valid);*ok&=valid;return v;}
static uint32_t read_dword(uint32_t p,int *ok){int valid=0;uint32_t v=w16q_rd32(p,&valid);*ok&=valid;return v;}
static int str(uint32_t p,uint8_t *out,unsigned cap)
{
    uint8_t raw[512];unsigned i;int ok=1;if(!cap)return 0;
    for(i=0;i<sizeof raw;i++){raw[i]=w16q_rd8(fp(p,i),&ok);if(!ok)return 0;if(!raw[i])break;}
    if(i==sizeof raw)return 0;pdos_fold(raw,i,out,cap);return 1;
}
static void copy(PamigaCanvas *dst,const PamigaCanvas *src)
{pamiga_canvas_palette(dst,src->rgb);pamiga_canvas_copy(dst,src,0,0,320,200,0,0);}
static int image(PamigaEnding *e,PamigaCanvas *c,const char *name,int sx,int sy,int w,int h,int x,int y,int transparent)
{
    const AmigaImage *im=pamiga_assets_image(e->art.assets,name);
    if(!im||sx<0||sy<0||w<1||h<1||sx+w>im->width||sy+h>im->height){g.valid=0;return 0;}
    pamiga_canvas_image(c,im,(int16_t)sx,(int16_t)sy,(int16_t)w,(int16_t)h,(int16_t)x,(int16_t)y,
        transparent?PAMIGA_BLIT_ZERO:PAMIGA_BLIT_OPAQUE);return 1;
}
static void fill(PamigaCanvas *c,int x,int y,int w,int h,int pen)
{pamiga_canvas_fill(c,(int16_t)x,(int16_t)y,(int16_t)w,(int16_t)h,(uint8_t)pen);}
static void text(PamigaEnding *e,PamigaCanvas *c,const uint8_t *s,int font,int x,int y,int pen,int center,int shadow)
{
    const AmigaFont *f=pamiga_assets_font(e->art.assets,(unsigned)font);uint32_t n=(uint32_t)strlen((const char *)s);
    if(center)x-=pamiga_text_width(f,s,n)/2;
    if(shadow>=0)pamiga_canvas_text(c,f,(int16_t)x,(int16_t)(y+1),s,n,(uint8_t)shadow,0,0);
    pamiga_canvas_text(c,f,(int16_t)x,(int16_t)y,s,n,(uint8_t)pen,0,0);
}
static void wrapped(PamigaEnding *e,PamigaCanvas *c,const uint8_t *s,int font,int x,int y,int width,int pen,int max_lines)
{
    const AmigaFont *f=pamiga_assets_font(e->art.assets,(unsigned)font);
    uint8_t line[512];unsigned pos=0,n=(unsigned)strlen((const char *)s);int row=0;
    while(pos<n&&row<max_lines){unsigned start=pos,end=pos,last=pos,len;
        while(end<n&&s[end]!='\n'&&pamiga_text_width(f,s+start,end-start+1u)<=width){if(s[end]==' ')last=end;end++;}
        if(end<n&&s[end]!='\n'&&last>start)end=last;
        if(end==start)end++;len=end-start;if(len>=sizeof line){g.valid=0;return;}
        memcpy(line,s+start,len);line[len]=0;text(e,c,line,font,x+width/2,y+row*f->height,pen,1,-1);
        pos=end;while(pos<n&&(s[pos]==' '||s[pos]=='\n'||s[pos]=='\r'))pos++;row++;
    }
}
static void publish(PamigaEnding *e)
{if(g.valid){copy(&e->canvas,&e->work);g.ready=1;g.generation++;}}
static void begin(PamigaEnding *e,int kind,const PamigaCanvas *background)
{
    int mouse=g.mouse;uint8_t keys[256];memcpy(keys,g.keys,sizeof keys);memset(&g,0,sizeof g);
    memcpy(g.keys,keys,sizeof keys);g.mouse=mouse;g.kind=kind;g.valid=1;g.caption=g.portrait=-1;
    g.hold_window=w16q_active();
    if(background)copy(&e->base,background);else{fill(&e->base,0,0,320,200,0);pamiga_canvas_palette(&e->base,e->art.palette->rgb);}
    copy(&e->work,&e->base);
}
static int story(PamigaEnding *e,const char *tag)
{
    static const char *tokens[]={"$US","$THEM","$BUCKS","$RPLC1","$RPLC2"};
    uint8_t subst[5][128];const uint8_t *s;uint32_t n;unsigned record,i,j,k,used=0;int found=0;
    memset(g.story,0,sizeof g.story);g.story_count=0;
    for(i=0;i<5;i++)if(!str(PA_g_textSubstParams+32u*i,subst[i],sizeof subst[i]))return 0;
    for(record=0;record<1024;record++){
        if(!pamiga_assets_line(e->art.assets,"king.txt",record,&s,&n))break;
        if(!found){if(n==strlen(tag)+1u&&s[0]=='*'&&!memcmp(s+1,tag,n-1u))found=1;continue;}
        if(!n||s[0]=='*')break;
        for(i=0;i<n;i++){
            if(s[i]=='^'){if(g.story_count>=23)return 0;g.story[g.story_count++][used]=0;used=0;continue;}
            for(j=0;j<5;j++)if(strlen(tokens[j])<=n-i&&!memcmp(s+i,tokens[j],strlen(tokens[j])))break;
            if(j<5){for(k=0;subst[j][k];k++){if(used>=255)return 0;g.story[g.story_count][used++]=subst[j][k];}i+=(unsigned)strlen(tokens[j])-1u;}
            else{if(used>=255)return 0;g.story[g.story_count][used++]=s[i];}
        }
        if(used){if(used>=255)return 0;g.story[g.story_count][used++]=' ';}
    }
    if(used&&g.story_count<24)g.story[g.story_count++][used]=0;
    return found&&g.story_count>0;
}
static void newspaper(PamigaEnding *e)
{
    int i;copy(&e->work,&e->base);
    if(g.mode==-2)fill(&e->work,0,0,320,200,15);
    fill(&e->work,0,0,320,100,15);fill(&e->work,1,1,318,1,0);
    fill(&e->work,0,35,320,1,0);fill(&e->work,0,97,320,1,0);
    fill(&e->work,1,1,1,35,0);fill(&e->work,318,1,1,35,0);
    if(g.mode!=-2)for(i=0;i<16;i++)image(e,&e->work,"sp257.pix",176,128,20,9,20*i,100-g.jitter[i],1);
    wrapped(e,&e->work,g.headline,4,16,40,288,0,3);
}
static int palette(PamigaEnding *e,PamigaCanvas *c,const char *name)
{
    const AmigaImage *im=pamiga_assets_image(e->art.assets,name);if(!im)return 0;pamiga_canvas_palette(c,im->rgb);return 1;
}
/* The Amiga executable has no counterpart of the Windows About movie. Keep
 * its actual credit text/back-buffer swaps, using the native common artwork.
 * work is the displayed page; base is the movie's prepared back page. */
static void about_page(PamigaEnding *e,PamigaCanvas *c)
{
    int x,y;
    pamiga_canvas_palette(c,e->art.palette->rgb);
    fill(c,0,0,320,200,0);
    for(y=0;y<200;y+=16)for(x=0;x<320;x+=32)
        image(e,c,"sp299.pix",288,120,32,y+16>200?200-y:16,x,y,0);
    pamiga_menu_frame(c,6,28,305,136,1);
    text(e,c,(const uint8_t *)"SID MEIER'S CIVILIZATION",4,160,7,15,1,0);
    text(e,c,(const uint8_t *)"64bit version by Onur BUYUKCAGLAR",2,160,178,0,1,-1);
    text(e,c,(const uint8_t *)"with Anthropic Claude AI assistance",2,160,188,0,1,-1);
}
static void about_text(PamigaEnding *e,const ObsProbe *p)
{
    uint8_t line[512];uint32_t rect=w16q_arg32(p,2);int ok=1;
    int top=core_word(fp(rect,2),&ok),flags=w16q_arg16(p,4),font=1;
    PamigaCanvas *dst=(flags&0x200)?&e->work:(flags&0x800)?&e->base:&e->work;
    if(!ok||top<0||top>115||!str(w16q_arg32(p,0),line,sizeof line)){g.valid=0;return;}
    if(pamiga_text_width(pamiga_assets_font(e->art.assets,1),line,(uint32_t)strlen((char *)line))>284)font=2;
    /* Original rows occupy y0..115; retain their relative order and spacing
       inside the common native panel instead of scaling Windows glyphs. */
    wrapped(e,dst,line,font,18,34+top,284,0,2);
    if(dst==&e->work)publish(e);
}
static void arrival(PamigaEnding *e)
{
    int pos,frame,line;
    if(g.phase==0){
        pos=g.step;if(pos>319)pos=319;frame=(pos+1)%23;
        copy(&e->work,&e->base);
        image(e,&e->work,"planet2.pix",1+50*(frame%6),1+50*(frame/6),49,49,135,51,1);
        copy(&e->canvas,&e->work);fill(&e->work,0,0,320,200,0);
        if(pos){pamiga_canvas_copy(&e->work,&e->canvas,0,0,(int16_t)pos,20,(int16_t)(320-pos),12);
            pamiga_canvas_copy(&e->work,&e->canvas,0,44,(int16_t)pos,132,(int16_t)(320-pos),56);}
        if(pos)pamiga_canvas_copy(&e->work,&e->canvas,0,20,(int16_t)pos,24,(int16_t)(320-pos),32);
        line=pos/22;
        if(line<g.story_count){text(e,&e->work,g.story[line],6,160,39,31,1,26);}
    }else{
        copy(&e->work,&e->arrival_scene);line=g.caption;
        if(line>=0&&line<g.story_count)text(e,&e->work,g.story[line],6,160,4,31,1,28);
        fill(&e->work,280,32,1,1,g.arrival_mark?31:0);
    }
    publish(e);
}
static void arrival_advance(PamigaEnding *e,uint64_t now)
{
    uint64_t ticks,tail;int pos,line,mark;unsigned fade=0;
    uint8_t rgb[768];
    if(!g.arrival_started||!g.story_count)return;
    ticks=pamiga_fx_ticks(now,g.arrival_at);
    if(ticks<2560u){
        pos=(int)(ticks/8u);
        if(g.phase!=0||pos!=g.step){g.phase=0;g.step=pos;arrival(e);}return;
    }
    /* 6604A: full-colour human arrival calls7003C(5). That routine
       subtracts one RGB4 level, waits floor(5/2) VBlanks, then loads32pens. */
    if(g.arriving==g.human)fade=pamiga_fx_rgb4_steps(e->base.rgb)*2u;
    tail=ticks-2560u;
    if(tail<(unsigned)fade){
        g.phase=0;g.step=319;arrival(e);
        (void)pamiga_fx_rgb4_out(e->base.rgb,tail,2,rgb);
        pamiga_canvas_palette(&e->canvas,rgb);return;
    }
    if(!g.arrival_scene_ready)return;
    /* A delayed core resource capture cannot consume unseen native captions. */
    {uint64_t epoch=g.arrival_at+(2560u+fade)*20000u;
        if(g.arrival_scene_at>epoch)epoch=g.arrival_scene_at;
        tail=pamiga_fx_ticks(now,epoch);}
    line=tail/160u>=24u?24:15+(int)(tail/160u);
    g.arrival_done=line>=g.story_count;
    if(g.arrival_done){line=g.story_count-1;mark=0;}else mark=(tail%160u)<80u;
    if(g.phase!=1||g.caption!=line||g.arrival_mark!=mark){
        g.phase=1;g.caption=line;g.arrival_mark=mark;arrival(e);
    }
}
static int leader_id(PamigaEnding *e,int civ)
{
    const uint8_t *t;uint32_t n;int ok=1,tribe;
    if(civ<1||civ>7)return -1;tribe=core_word(PA_g_playerCivId+2u*(unsigned)civ,&ok);
    t=pamiga_assets_hunk(e->art.assets,63,&n);if(!ok||tribe<0||tribe>15||!t||n<20)return -1;
    return t[4+tribe]<14?t[4+tribe]:-1;
}
static int beword(const uint8_t *t,unsigned p){unsigned v=256u*t[p]+t[p+1];return v<32768u?(int)v:(int)v-65536;}
static void conquest(PamigaEnding *e)
{
    int i,p,x,y;const uint8_t *t;uint32_t n;char name[24];
    fill(&e->work,0,0,320,200,0);image(e,&e->work,"slam1.pix",0,0,320,200,0,0,0);
    image(e,&e->work,"slam2.bbm",0,0,197,69,0,133,1);palette(e,&e->work,"slam1.pal");
    for(i=0;i<14;i++)if((p=g.heads[i])>=0&&(i!=g.head_slot||g.phase>=2))
        image(e,&e->work,"slam1.pix",1+28*(p%7),133+34*(p/7),27,33,8+46*(i%7),49-42*(i/7),0);
    if(g.portrait>=0&&g.phase<2){
        p=g.portrait;snprintf(name,sizeof name,"king%02d.pix",p);
        image(e,&e->work,name,181,67,139,133,90,0,1);
        t=pamiga_assets_hunk(e->art.assets,63,&n);
        if(!t||n<0x444){g.valid=0;return;}
        x=beword(t,0x3d4u+4u*(unsigned)p)-90-beword(t,0x3d6u+4u*(unsigned)p);
        y=beword(t,0x40cu+4u*(unsigned)p)-64-beword(t,0x40eu+4u*(unsigned)p)-2;
        image(e,&e->work,name,1,g.face?151:51,59,49,x,y,1);
    }
    text(e,&e->work,g.caption_text[0],6,160,151,1,1,7);
    text(e,&e->work,g.caption_text[1],6,160,167,1,1,7);publish(e);
}
static void leader_page(PamigaEnding *e,int face,int gallery)
{
    int i,k=g.leader_shown;
    for(i=0;i<14;i++)g.heads[i]=-1;
    for(i=0;i<=k&&i<g.leader_count;i++)g.heads[g.leader[i].slot]=g.leader[i].portrait;
    g.portrait=g.leader[k].portrait;g.head_slot=g.leader[k].slot;g.phase=gallery?2:0;g.face=face;
    if(face||gallery)memcpy(g.caption_text,g.leader[k].caption,sizeof g.caption_text);
    else memset(g.caption_text,0,sizeof g.caption_text);
    conquest(e);
}
static void leader_advance(PamigaEnding *e,uint64_t now)
{
    uint8_t rgb[768];uint64_t ticks;unsigned duration;
    if(g.leader_done)return;
    for(;;){
        if(g.leader_stage==0){
            if(g.leader_shown>=g.leader_count){
                if(g.leader_final){
                    g.portrait=-1;g.phase=2;memcpy(g.caption_text,g.final_text,sizeof g.caption_text);
                    conquest(e);g.leader_done=1;
                }return;
            }
            if(!g.leader[g.leader_shown].ready)return;
            copy(&e->base,&e->canvas);leader_page(e,0,0);copy(&e->arrival_scene,&e->canvas);
            copy(&e->canvas,&e->base);g.leader_at=now;g.leader_stage=1;
        }
        ticks=pamiga_fx_ticks(now,g.leader_at);
        if(g.leader_stage==1){
            duration=pamiga_fx_rgb4_steps(e->base.rgb)*2u;
            if(ticks<duration){
                (void)pamiga_fx_rgb4_out(e->base.rgb,ticks,2,rgb);pamiga_canvas_palette(&e->canvas,rgb);return;
            }
            copy(&e->canvas,&e->arrival_scene);g.leader_at+=(uint64_t)duration*20000u;g.leader_stage=2;continue;
        }
        if(g.leader_stage==2){
            duration=pamiga_fx_rgb4_steps(e->arrival_scene.rgb)*4u;
            (void)pamiga_fx_rgb4_in(e->arrival_scene.rgb,ticks,4,rgb);pamiga_canvas_palette(&e->canvas,rgb);
            if(ticks<duration)return;
            g.leader_at+=(uint64_t)duration*20000u;g.leader_stage=3;continue;
        }
        if(g.leader_stage==3){
            if(ticks<240u||g.leader[g.leader_shown].ready<2)return;
            leader_page(e,1,0);g.leader_at+=4800000u;
            if(g.leader[g.leader_shown].caption_at>g.leader_at)g.leader_at=g.leader[g.leader_shown].caption_at;
            g.leader_stage=4;continue;
        }
        if(g.leader_stage==4){
            if(ticks<60u)return;
            copy(&e->base,&e->canvas);leader_page(e,1,1);copy(&e->arrival_scene,&e->canvas);
            copy(&e->canvas,&e->base);g.leader_at+=1200000u;
            pamiga_dissolve_begin(&g.dissolve,g.leader_at);g.leader_stage=5;continue;
        }
        if(!pamiga_dissolve_advance(&g.dissolve,&e->canvas,&e->arrival_scene,now))return;
        /* 8996E follows the dissolve with a full copy, including pixel zero. */
        copy(&e->canvas,&e->arrival_scene);g.leader_shown++;g.leader_stage=0;
    }
}
static int capture_palace(PamigaEnding *e)
{
    PdosPalaceState state;int i,ok=1,one;
    memset(&state,0,sizeof state);
    for(i=0;i<12;i++){
        one=1;state.level[i]=(int16_t)core_word(PA_g_palaceSectionLevel+2u*(unsigned)i,&one);ok&=one;
        one=1;state.variant[i]=(int16_t)core_word(PA_g_palaceSectionVariant+2u*(unsigned)i,&one);ok&=one;
    }
    if(!ok||!pamiga_palace_render(&e->palace,&state,1))return 0;
    copy(&e->arrival_scene,&e->palace.canvas);return 1;
}
static void finish(void)
{g.kind=NONE;g.ready=g.valid=g.armed=g.waiting=0;g.window=g.hold_window=0;}
static void bind_copy(const ObsProbe *p)
{
    int ok=1;uint32_t window=w16q_arg32(p,2);uint16_t hwnd=w16q_rd16(window,&ok);
    if(ok&&hwnd){g.window=hwnd;g.opening=0;}else g.valid=0;
}
static void arch(PamigaEnding *e)
{
    copy(&e->work,&e->base);
    if(g.caption>=0&&g.caption<g.story_count){
        text(e,&e->work,g.story[g.caption],6,160,7,15,1,-1);
#ifdef CIV_ATARI_ST
        /* _Archeologists 3cd56..3cda2 uses different native shadow pens. */
        text(e,&e->work,g.story[g.caption],6,160,9,5,1,-1);
        text(e,&e->work,g.story[g.caption],6,160,8,6,1,-1);
#else
        text(e,&e->work,g.story[g.caption],6,160,9,11,1,-1);
        text(e,&e->work,g.story[g.caption],6,160,8,14,1,-1);
#endif
    }publish(e);
}
/* 66454 checks pending keyboard input BEFORE each uninterruptible WaitTOF200.
 * A retained key therefore skips subsequent fragment waits, never the active
 * wait or the unconditional final WaitTOF300. Mouse input is not that test. */
static void arch_advance(PamigaEnding *e,uint64_t now)
{
    uint64_t ticks;int changed=0;
    if(!g.arch_started||!g.story_count||g.arch_done)return;
    ticks=pamiga_fx_ticks(now,g.arch_at);
    while(ticks>=g.arch_deadline){
        size_t n;
        if(g.caption>=g.story_count-1){g.arch_done=1;break;}
        g.caption++;changed=1;n=strlen((const char *)g.story[g.caption]);
        if(g.caption==g.story_count-1){
            /* The last fragment still has its ordinary wait, then300 ticks. */
            if(!g.arch_pending&&(!n||g.story[g.caption][n-1]!='!'))g.arch_deadline+=200u;
#ifdef CIV_ATARI_ST
            /* 3ce0e and3ce22 each wait300 VBlanks around the sound call. */
            g.arch_deadline+=600u;
#else
            g.arch_deadline+=300u;
#endif
            break;
        }
        if(!g.arch_pending&&(!n||g.story[g.caption][n-1]!='!'))g.arch_deadline+=200u;
    }
    if(changed)arch(e);
    if(g.arch_done&&g.arch_exited)finish();
}
static void cabinet(PamigaEnding *e,int index)
{
    int ok=1,human=core_word(PA_g_humanPlayer,&ok),gov,modern=0;char name[24];
    if(!ok||human<1||human>7||index<0||index>3){g.valid=0;return;}
    gov=core_word(PA_g_government+2u*(unsigned)human,&ok);if(!ok||gov<0||gov>5){g.valid=0;return;}
    if(gov!=3)modern=(core_word(PA_g_civKnownAdvances+10u*(unsigned)human+2u,&ok)&16)!=0;
    if(!ok){g.valid=0;return;}
    snprintf(name,sizeof name,"govt%d%c.pix",gov==3?3:gov/2,modern?'m':'a');
    image(e,&e->work,name,40*index,0,40,60,20+80*index,118,0);
}
static void news_text(PamigaEnding *e,const ObsProbe *p)
{
    uint32_t n;const uint8_t *literal;const AmigaFont *f;
    if(!str(w16q_arg32(p,0),g.text,sizeof g.text)){g.valid=0;return;}
    switch(p->ra){
    case 0x1138049bu:
        f=pamiga_assets_font(e->art.assets,5);
        if(pamiga_text_width(f,g.text,(uint32_t)strlen((char *)g.text))<200){
            literal=pamiga_assets_string(e->art.assets,103,0x34,&n);if(literal)text(e,&e->work,literal,5,8,11,0,0,-1);
            literal=pamiga_assets_string(e->art.assets,103,0x38,&n);if(literal)text(e,&e->work,literal,5,268,11,0,0,-1);
        }
        text(e,&e->work,g.text,5,160,11,0,1,-1);break;
    case 0x113804e3u:text(e,&e->work,g.text,3,6,3,0,0,-1);break;
    case 0x113804f8u:text(e,&e->work,g.text,3,272,3,0,0,-1);break;
    case 0x1138053au:text(e,&e->work,g.text,1,272,28,0,0,-1);break;
    case 0x11380565u:text(e,&e->work,g.text,1,8,28,0,0,-1);break;
    case 0x113805c7u:text(e,&e->work,g.text,2,160,3,0,1,-1);break;
    case 0x1138020fu:fill(&e->work,0,100,320,100,15);text(e,&e->work,g.text,6,160,102,0,1,-1);break;
    case 0x113802a8u:
        if(g.line<0||g.line>3){g.valid=0;return;}
        literal=pamiga_assets_string(e->art.assets,39,0x28u+18u*(unsigned)g.line,&n);
        if(!literal||n<1||n>=sizeof g.text){g.valid=0;return;}
        memcpy(g.text,literal,n);g.text[n-1]=0; /* native76F06 drops the terminal colon */
        text(e,&e->work,g.text,2,40+80*g.line,(g.line&1)?186:180,0,1,-1);break;
    default:break;
    }
}
static void news_prompt(PamigaEnding *e)
{
    PamigaMenu menu;const uint8_t *s;uint32_t n;
    s=pamiga_assets_string(e->art.assets,103,0x72,&n);
    if(!s||!pamiga_menu_build(&menu,pamiga_assets_font(e->art.assets,1),s,n,80,128)){g.valid=0;return;}
    pamiga_menu_draw(&e->work,&menu,-1);
}
static void brush(PamigaEnding *e,const ObsProbe *p)
{
    unsigned value=(unsigned)w16q_arg16(p,0)&255u,i;int ok=1,dist;uint32_t graf;
    g.brush_pending=0;g.pen=-1;
    if(p->ra==0x11800470u){
        if(value==read_byte(0x12d845bfu,&ok))g.pen=1;
        else if(value==read_byte(0x12d845c6u,&ok))g.pen=8;
    }else if(p->ra==0x118012e0u)g.pen=8;
    else if(p->ra==0x1180127au){
        dist=core_word(PA_g_replayNearestCityDist,&ok);
        if(dist==0){
            if(value==read_byte(0x12d845c5u,&ok))g.pen=7;
            else if(value==read_byte(0x12d845cdu,&ok))g.pen=15;
        }else for(i=0;i<8;i++)if(value==read_byte(PA_g_civLightColor+i,&ok)){g.pen=e->art.primary[i];break;}
    }else return;
    graf=read_dword(PA_g_graf,&ok);g.dc=(uint16_t)core_word(fp(graf,2),&ok);
    if(!ok||g.pen<0||!g.dc){g.valid=0;return;}g.brush_pending=1;
}
static int waitsite(uint32_t ra)
{return ra==0x11380615u||ra==0x11d80821u||ra==0x11800167u||ra==0x11800cb2u||ra==0x118017b5u||ra==0x101000a6u;}
#endif

void pamiga_ending_probe(PamigaEnding *e,const ObsProbe *p,const PamigaCanvas *background)
{
#if CIV_OBSERVER
    int i,ok=1;uint32_t ra=p->ra;
    if(p->id==OBS_P_ShowAboutBox){
        if(p->phase==OBS_ENTER){begin(e,ABOUT,background);g.opening=1;about_page(e,&e->work);copy(&e->base,&e->work);publish(e);}
        else{OBS_AT_EXIT(OBS_P_ShowAboutBox);if(g.kind==ABOUT)finish();}return;
    }
    if(p->id==OBS_P_ShowNewspaper||p->id==OBS_P_ShowSpaceshipArrival||p->id==OBS_P_ShowCivilizationDestroyed||p->id==OBS_P_ShowConquerorEnding){
        if(p->phase==OBS_ENTER){
            int k=p->id==OBS_P_ShowNewspaper?NEWS:p->id==OBS_P_ShowSpaceshipArrival?ARRIVAL:p->id==OBS_P_ShowCivilizationDestroyed?DESTROYED:CONQUEST;
            begin(e,k,background);g.opening=1;
            if(k==NEWS){
                g.mode=w16q_arg16(p,0);g.valid=str(PA_g_messageText,g.headline,sizeof g.headline);
                /* Ordinary news is a strip over the map's root; cabinet news
                   replaces the scene. Retain its native acknowledgement at80,128. */
                if(g.mode!=-2&&background&&!pamiga_place_dialog(&e->base,background,0,0,0,320,200,PAMIGA_PLACE_MAP_ROOT))g.valid=0;
                newspaper(e);
            }
            if(k==ARRIVAL){
                g.arrival_mark=-1;g.step=-1;
                g.arriving=w16q_arg16(p,0);g.human=core_word(PA_g_humanPlayer,&ok);
                if(!ok||g.arriving<1||g.arriving>7||g.human<1||g.human>7)g.valid=0;
                image(e,&e->base,"planet1.pix",0,0,320,200,0,0,0);palette(e,&e->base,"planet1.pix");
                pamiga_canvas_copy(&e->base,&e->base,0,24,320,176,0,0);
                pamiga_canvas_copy(&e->base,&e->base,0,32,320,24,0,176);
            }
            if(k==DESTROYED){image(e,&e->base,"arch.pix",0,0,320,200,0,0,0);palette(e,&e->base,"arch.pix");}
            if(k==CONQUEST){for(i=0;i<14;i++)g.heads[i]=-1;g.head_slot=-1;g.leader_capture=-1;g.conquest_owner=1;conquest(e);}
        }else{
            OBS_AT_EXIT(OBS_P_ShowNewspaper);OBS_AT_EXIT(OBS_P_ShowSpaceshipArrival);
            OBS_AT_EXIT(OBS_P_ShowCivilizationDestroyed);OBS_AT_EXIT(OBS_P_ShowConquerorEnding);
            if(p->id==OBS_P_ShowCivilizationDestroyed&&g.kind==DESTROYED&&g.valid&&g.arch_started&&!g.arch_done){
                g.arch_exited=1;g.window=g.hold_window;g.armed=g.waiting=0;
            }else finish();
        }return;
    }
    if(p->id==OBS_P_RunReplayMenu){
        if(p->phase==OBS_ENTER){begin(e,REPLAY,background);g.replay_owner=1;g.opening=1;}
        else{OBS_AT_EXIT(OBS_P_RunReplayMenu);if(g.kind==REPLAY)finish();}return;
    }
    if(p->id==OBS_P_PlayReplay&&p->phase==OBS_ENTER&&g.kind!=CONQUEST){
        if(g.kind!=REPLAY)begin(e,REPLAY,background);
        g.mode=core_word(PA_g_replayMode,&ok);if(!ok||g.mode<1||g.mode>3){g.valid=0;return;}
        fill(&e->work,0,0,320,200,15);pamiga_canvas_palette(&e->work,e->art.palette->rgb);g.armed=g.sent=0;
    }
    if(!g.kind||!g.valid)return;
    if(g.kind==ABOUT){
        if(p->id==OBS_P_AboutMovieCallback&&p->phase==OBS_ENTER){
            g.step=(int32_t)w16q_arg32(p,2);if(!g.sent&&!g.waiting)g.armed=1;
        }
        if(p->id==OBS_P_GR_PicRead&&p->phase==OBS_ENTER&&ra==0x10b00f45u)about_page(e,&e->base);
        if(p->id==OBS_P_DrawTextInRect&&p->phase==OBS_ENTER&&ra==0x10b01280u)about_text(e,p);
        if(p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT&&ra==0x10b010dcu){
            OBS_AT_EXIT(OBS_P_CopyPortToWindow);bind_copy(p);
            copy(&e->canvas,&e->work);copy(&e->work,&e->base);copy(&e->base,&e->canvas);publish(e);
        }
    }
    if(p->id==OBS_P_ShowConqueredCivLeader&&g.kind==CONQUEST){
        if(p->phase==OBS_ENTER){
            static const int slots[]={0,6,1,5,2,4,3};
            int portrait=leader_id(e,w16q_arg16(p,0)),k=g.leader_count;
            if(portrait<0||k>=14){g.valid=0;return;}
            g.leader[k].portrait=portrait;g.leader[k].slot=slots[k%7]+7*(k/7);
            g.leader_capture=k;g.leader_count++;
        }else{OBS_AT_EXIT(OBS_P_ShowConqueredCivLeader);g.leader_capture=-1;}return;
    }
    if(g.kind==NEWS){
        if(p->id==OBS_P_RandomBelow&&p->phase==OBS_EXIT&&ra==0x113801cdu){
            OBS_AT_EXIT(OBS_P_RandomBelow);if(g.random_count<16)g.jitter[g.random_count]=(uint8_t)(w16q_ret_ax()&1u);
            if(++g.random_count==32)newspaper(e);
        }
        if(p->phase==OBS_ENTER&&(ra>>16)==0x1138){
            if(p->id==OBS_P_DrawCenteredScreenText||p->id==OBS_P_DrawScreenText||p->id==OBS_P_DrawTextInRect)news_text(e,p);
            if(p->id==OBS_P_DrawAdvisorPortrait&&ra==0x11380250u){g.line=w16q_arg16(p,2);cabinet(e,g.line);}
        }
    }
    if(g.kind==ARRIVAL){
        if(p->id==OBS_P_GetIndCString&&p->phase==OBS_ENTER&&ra==0x11d803e5u&&g.story_count==0){
            if(!story(e,g.arriving==g.human?"SPACE":"SPACE2"))g.valid=0;
            else{g.arrival_started=1;g.arrival_at=p->t_us;arrival_advance(e,p->t_us);}
        }
        if(p->id==OBS_P_OpenPalaceView&&p->phase==OBS_EXIT&&ra==0x11d806bbu){
            OBS_AT_EXIT(OBS_P_OpenPalaceView);if(!capture_palace(e)){g.valid=0;return;}
            g.arrival_scene_ready=1;g.arrival_scene_at=p->t_us;g.window=w16q_active();g.hold_window=0;
        }
    }
    if(g.kind==DESTROYED&&p->id==OBS_P_GetIndCString&&p->phase==OBS_ENTER&&ra==0x11d80a96u){
        if(!g.arch_started){
            if(!story(e,"ARCH")){g.valid=0;return;}
            g.arch_started=1;g.arch_at=p->t_us;g.caption=-1;arch_advance(e,p->t_us);
        }
        g.armed=g.sent=0;
    }
    if(g.kind==REPLAY&&p->phase==OBS_ENTER){
        if(p->id==OBS_P_CreateBrushForColorIndex)brush(e,p);
        if(p->id==OBS_P_DrawScreenText&&ra==0x11800f3eu){
            if(!str(w16q_arg32(p,0),g.text,sizeof g.text)){g.valid=0;return;}
            for(i=(int)strlen((char *)g.text);i>0&&pamiga_text_width(pamiga_assets_font(e->art.assets,1),g.text,(uint32_t)i)>312;i--){
                if(i>=3&&g.text[i-3]!=' ')g.text[i-2]='.';g.text[i-1]=0;
            }
            fill(&e->work,0,0,320,8,15);text(e,&e->work,g.text,1,4,1,0,0,-1);
        }
    }
    if(g.kind==CONQUEST&&p->id==OBS_P_DrawCenteredShadowedScreenText&&p->phase==OBS_ENTER){
        if((ra==0x11801e31u||ra==0x11801e86u)&&g.leader_capture>=0){
            if(!str(w16q_arg32(p,0),g.leader[g.leader_capture].caption[ra==0x11801e86u],512))g.valid=0;
        }
        if(ra==0x118016d9u||ra==0x11801722u)
            if(!str(w16q_arg32(p,0),g.final_text[ra==0x11801722u],512))g.valid=0;
    }
    if(p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT){
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        if(g.kind==NEWS&&ra==0x11380608u){bind_copy(p);if(g.mode!=-2)news_prompt(e);publish(e);}
        if(g.kind==ARRIVAL){
            if(ra==0x11d802f4u)bind_copy(p);
            if(ra==0x11d8067du){bind_copy(p);image(e,&e->arrival_scene,"spacest.pix",0,0,320,200,0,0,0);palette(e,&e->arrival_scene,"spacest.pix");g.arrival_scene_ready=1;g.arrival_scene_at=p->t_us;}
            if(ra==0x11d807d8u)bind_copy(p);
        }
        if(g.kind==DESTROYED&&(ra==0x11d80946u||ra==0x11d80b53u)){bind_copy(p);if(!g.arch_started)arch(e);}
        if(g.kind==REPLAY&&(ra==0x11800514u||ra==0x11800f71u||ra==0x11801361u)){bind_copy(p);publish(e);}
        if(g.kind==CONQUEST){
            if(ra==0x11801cb8u||ra==0x11801ebbu||ra==0x11801f22u||ra==0x11801fa5u||ra==0x1180202bu||ra==0x11801764u){
                bind_copy(p);
                if(ra==0x11801cb8u&&g.leader_capture>=0)g.leader[g.leader_capture].ready=1;
                if(ra==0x11801ebbu&&g.leader_capture>=0){g.leader[g.leader_capture].ready=2;g.leader[g.leader_capture].caption_at=p->t_us;}
                if(ra==0x11801764u)g.leader_final=1;
                leader_advance(e,p->t_us);
            }
        }
    }
    if(p->id==OBS_P_WaitForKeyOrClick&&waitsite(ra)){
        if(p->phase==OBS_ENTER){g.waiting=1;g.wait_ra=ra;g.armed=g.sent=0;}
        else{OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);g.waiting=g.armed=0;g.wait_ra=0;}
    }
    if(p->id==OBS_P_FlushInputEvents&&p->phase==OBS_EXIT){
        OBS_AT_EXIT(OBS_P_FlushInputEvents);
        if((ra==0x10380c3du&&g.waiting)||(g.kind!=ARRIVAL&&ra==0x11d806f7u)||ra==0x11d80be4u||ra==0x1180051eu){g.armed=1;g.sent=0;}
    }
    if(p->id==OBS_P_IsKeyPending&&p->phase==OBS_ENTER&&
       ((g.kind==DESTROYED&&ra==0x11d80c13u)||(g.kind==REPLAY&&ra==0x11800dedu)))
        if(!g.sent)g.armed=1;
#else
    (void)e;(void)p;(void)background;
#endif
}
void pamiga_ending_event(PamigaEnding *e,const ObsEvent *event)
{
#if CIV_OBSERVER
    if(!g.kind)return;
    if(event->type==OBS_DLG_CREATE&&event->u.create.tmpl==(g.kind==ABOUT?129:148)&&g.opening){g.window=event->hwnd;g.opening=0;}
    if(event->type==OBS_WND_DESTROY&&event->hwnd==g.window){
        g.window=0;g.armed=0;
        if(g.kind!=DESTROYED)g.hold_window=0;
        if(g.kind!=ARRIVAL&&g.kind!=DESTROYED)g.ready=0;
    }
    if(event->type==OBS_WND_DESTROY&&event->hwnd==g.hold_window){
        g.hold_window=0;if(g.kind==DESTROYED&&g.arch_exited)finish();
    }
    if(g.kind==REPLAY&&g.valid&&g.brush_pending&&event->type==OBS_DRAW&&event->u.draw){
        const ObsDraw *d=event->u.draw;int x,y;
        if(d->op!=OBS_OP_FILLRECT||d->hdc!=g.dc)return;
        g.brush_pending=0;
        if(d->rect.r-d->rect.l!=6||d->rect.b-d->rect.t!=6||(d->rect.l-16)%6||(d->rect.t-16)%6){g.valid=0;return;}
        x=(d->rect.l-16)/6;y=(d->rect.t-16)/6;
        if(x<0||x>=80||y<1||y>48){g.valid=0;return;}fill(&e->work,4*x,4*y+4,4,4,g.pen);
    }
#else
    (void)e;(void)event;
#endif
}
PamigaCanvas *pamiga_ending_canvas(PamigaEnding *e,uint64_t now)
{
#if CIV_OBSERVER
    W16qWnd w;
    if(g.kind==ARRIVAL&&g.valid)arrival_advance(e,now);
    if(g.kind==DESTROYED&&g.valid)arch_advance(e,now);
    if(g.kind==CONQUEST&&g.valid)leader_advance(e,now);
    if(!g.kind||!g.valid||!g.ready||!g.window)return NULL;
    return w16q_active()==g.window&&w16q_wnd(g.window,&w)&&w.shown&&w.enabled?&e->canvas:NULL;
#else
    (void)e;(void)now;return NULL;
#endif
}
int pamiga_ending_owned(const HostEvent *event)
{return((event->type==HOST_EV_KEYDOWN||event->type==HOST_EV_KEYUP)&&g.keys[event->vk&255u])||(g.mouse&&(event->type==HOST_EV_LBUTTONUP||event->type==HOST_EV_RBUTTONUP||event->type==HOST_EV_MOUSEMOVE));}
int pamiga_ending_pointer_hidden(void){return g.kind!=NONE;}
int pamiga_ending_foreground(void){return(g.kind==ARRIVAL||g.kind==DESTROYED||g.kind==CONQUEST)&&g.valid&&g.ready;}
int pamiga_ending_filter(PamigaEnding *e,const HostEvent *event,HostEvent *out,int max)
{
#if CIV_OBSERVER
    unsigned vk=event->vk&255u;
    if(event->type==HOST_EV_KEYUP){g.keys[vk]=0;return 0;}
    if(event->type==HOST_EV_LBUTTONUP){g.mouse&=~1;return 0;}if(event->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(event->frame!=PI_FRAME_AMIGA||pamiga_view()!=PAMIGA_VIEW_ENDING||!pamiga_ending_canvas(e,pamiga_now_us()))return 0;
    if(event->type==HOST_EV_KEYDOWN){if(g.keys[vk])return 0;g.keys[vk]=1;if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;}
    else if(event->type==HOST_EV_LBUTTONDOWN||event->type==HOST_EV_RBUTTONDOWN)g.mouse|=event->type==HOST_EV_LBUTTONDOWN?1:2;else return 0;
    if(g.kind==ARRIVAL){if(g.arrival_done)g.arrival_ack=1;return 0;}
    if(g.kind==DESTROYED){
        if(event->type==HOST_EV_KEYDOWN){g.arch_pending=1;g.arch_ack=1;}
        return 0;
    }
    if(g.kind==CONQUEST){if(g.leader_done)g.leader_ack=1;return 0;}
    if(!g.armed||g.sent||max<2)return 0;
    memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;out[0].vk=27;out[0].scan=1;out[0].ch=0x801b;
    out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;g.sent=1;g.armed=0;return 2;
#else
    (void)e;(void)event;(void)out;(void)max;return 0;
#endif
}
int pamiga_ending_release(PamigaEnding *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    if(present_profile_visible()!=PRESENT_PROFILE_AMIGA){g.arrival_ack=g.arch_ack=g.leader_ack=0;return 0;}
    if(g.kind==ARRIVAL&&g.arrival_ack&&g.arrival_done&&g.waiting&&g.wait_ra==0x11d80821u&&g.armed&&!g.sent&&max>=2&&
       pamiga_view()==PAMIGA_VIEW_ENDING&&pamiga_ending_canvas(e,pamiga_now_us())){
        memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;out[0].vk=27;out[0].scan=1;out[0].ch=0x801b;
        out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;g.sent=1;g.armed=0;g.arrival_ack=0;return 2;
    }
    if(g.kind==DESTROYED&&g.arch_ack&&g.arch_done&&!g.arch_exited&&g.armed&&!g.sent&&max>=2&&
       pamiga_view()==PAMIGA_VIEW_ENDING&&pamiga_ending_canvas(e,pamiga_now_us())){
        memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;out[0].vk=27;out[0].scan=1;out[0].ch=0x801b;
        out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;g.sent=1;g.armed=0;g.arch_ack=0;return 2;
    }
    if(g.kind==CONQUEST&&g.leader_ack&&g.leader_done&&g.waiting&&g.wait_ra==0x118017b5u&&g.armed&&!g.sent&&max>=2&&
       pamiga_view()==PAMIGA_VIEW_ENDING&&pamiga_ending_canvas(e,pamiga_now_us())){
        memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;out[0].vk=27;out[0].scan=1;out[0].ch=0x801b;
        out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;g.sent=1;g.armed=0;g.leader_ack=0;return 2;
    }
#else
    (void)e;(void)out;(void)max;
#endif
    return 0;
}
