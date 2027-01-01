/* Native Amiga court and speech presentation. All decisions and random draws
 * remain in the Win16 core. See docs/amiga-diplomacy-source-contract.md.
 * Face identities remain core supplied, with private native PAL copy/hold
 * delays. The original Amiga attendant-animation gate is off. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "dos/pdos_charmap.h"
#include "pamiga_profile.h"
#include "pamiga_diplomacy.h"
#include "pamiga_place.h"
#include "pamiga_fx.h"
#include "pamiga_core.h"

enum { QUESTION=1,SPEECH };
static struct {
    int requests,request_civ,loading,active,valid,hold;
    int civ,portrait,font,upper,lower,greeting;
    int text_depth,speech_depth,menus,kind,owner_depth,owner_menu;
    int menu_valid,ready,selected,core_selected,core_items,decline;
    int mouse,drag,pending,stage,submitted;
    uint8_t keys[256],threat;
    uint16_t leader_window,window,hold_window,controls[21];
    int row_map[21];
    uint32_t generation,polls,sent_poll,speech_ra;
    uint64_t due,expires;
    uint64_t face_start,face_pending_us;
    int face_pending,face_stage,next_upper,next_lower,cue_upper,cue_lower;
    int exit_mode,exit_completed,court_admitted;
    uint16_t exit_window,exit_court;
    uint64_t exit_at;
    uint8_t exit_rgb[768];
    char tag[24],loaded[2048];
    uint8_t substitutions[5][128];
    int loaded_valid;
} g;

int pamiga_diplomacy_init(PamigaDiplomacy *d,const PamigaAssets *assets)
{
    if(!d||!assets)return 0;
    memset(d,0,sizeof *d);d->assets=assets;
    if(!pamiga_assets_image(assets,"king00.pal")||!pamiga_assets_image(assets,"sp299.pix")||!pamiga_assets_font(assets,1)||
       !pamiga_assets_font(assets,3)||!pamiga_assets_font(assets,8)||!pamiga_assets_font(assets,9))return 0;
    if(!pamiga_canvas_init(&d->canvas,320,200)||!pamiga_canvas_init(&d->base,320,200)||
       !pamiga_canvas_init(&d->hold,320,200)||!pamiga_canvas_init(&d->fade,320,200)){pamiga_diplomacy_free(d);return 0;}
    return 1;
}
void pamiga_diplomacy_free(PamigaDiplomacy *d)
{
    if(!d)return;
    pamiga_canvas_free(&d->canvas);pamiga_canvas_free(&d->base);pamiga_canvas_free(&d->hold);pamiga_canvas_free(&d->fade);
    memset(d,0,sizeof *d);
}
void pamiga_diplomacy_reset(void)
{
    memset(&g,0,sizeof g);g.pending=g.drag=g.greeting=-1;g.generation=1;
}
#if CIV_OBSERVER
static int raw_string(uint32_t address,char *dst,unsigned cap)
{
    unsigned i;int ok=1;if(!cap)return 0;
    for(i=0;i<cap;i++) {
        dst[i]=(char)w16q_rd8((vptr_t)((address&0xffff0000u)|((address+i)&65535u)),&ok);
        if(!ok)return 0;if(!dst[i])return 1;
    }
    dst[cap-1]=0;return 0;
}
static int name(uint32_t address,uint8_t dst[128])
{
    char raw[32];if(!raw_string(address,raw,sizeof raw))return 0;
    pdos_fold((const uint8_t *)raw,strlen(raw),dst,128);return 1;
}
static int append(uint8_t *dst,uint32_t *used,const uint8_t *src,uint32_t n)
{
    if(!src||*used>=PAMIGA_MENU_TEXT||n>=PAMIGA_MENU_TEXT-*used)return 0;
    memcpy(dst+*used,src,n);*used+=n;dst[*used]=0;return 1;
}
static int literal(PamigaDiplomacy *d,uint8_t *dst,uint32_t *used,unsigned offset)
{
    uint32_t n;const uint8_t *s=pamiga_assets_string(d->assets,63,offset,&n);return append(dst,used,s,n);
}
static void copy(PamigaCanvas *dst,const PamigaCanvas *src)
{
    pamiga_canvas_palette(dst,src->rgb);pamiga_canvas_copy(dst,src,0,0,320,200,0,0);
}
static void cancel_input(void)
{
    g.pending=g.drag=-1;g.stage=0;
    if(g.exit_mode==1){g.exit_mode=0;g.exit_completed=0;}
}
static void menu_end(void)
{
    g.kind=g.ready=g.menu_valid=g.owner_menu=g.submitted=0;g.window=0;cancel_input();g.generation++;
}
static int own_window(uint16_t hwnd)
{
    W16qWnd w;return hwnd&&w16q_active()==hwnd&&w16q_wnd(hwnd,&w)&&w.shown&&w.enabled;
}
static int menu_current(void)
{
    return g.kind&&g.menu_valid&&g.ready&&!g.submitted&&g.owner_menu==g.menus&&
        (g.kind!=SPEECH||(g.active&&g.valid&&g.window==g.leader_window))&&
        ((g.kind==QUESTION&&g.owner_depth==g.text_depth)||(g.kind==SPEECH&&g.owner_depth==g.speech_depth))&&
        own_window(g.window);
}
static uint16_t control(unsigned id)
{
    uint16_t h;int n=0;
    for(h=w16q_wnd_first(g.window);h&&n++<128;h=w16q_wnd_next(h)) {
        W16qWnd w;if(w16q_wnd(h,&w)&&w.id==id)return h;
    }
    return 0;
}
static int beword(const uint8_t *b,unsigned at)
{
    unsigned n=256u*b[at]+b[at+1];return n<32768u?(int)n:(int)n-65536;
}
static int scene(PamigaDiplomacy *d,int civ)
{
    const uint8_t *table;uint32_t length;int ok=1,tribe,gov,rank,modern,style,i;
    const AmigaImage *court,*back,*king,*pal;char filename[20];
    table=pamiga_assets_hunk(d->assets,63,&length);if(!table||length<0x444||civ<1||civ>7)return 0;
    tribe=core_word(PA_g_playerCivId+2u*(unsigned)civ,&ok);gov=core_word(PA_g_government+2u*(unsigned)civ,&ok);
    rank=core_word(PA_g_civRank+2u*(unsigned)civ,&ok);
    modern=(core_word(PA_g_civKnownAdvances+10u*(unsigned)civ+2u,&ok)&16)!=0;
    if(!ok||tribe<0||tribe>15||gov<0||gov>5||rank<0||rank>7)return 0;
    g.civ=civ;g.portrait=table[4+tribe];g.font=table[0x14+tribe]+8;if(g.font==10)g.font=3;
    if(g.portrait>13||!pamiga_assets_font(d->assets,(unsigned)g.font))return 0;
    style=gov==3?3:gov/2;
    (void)snprintf(filename,sizeof filename,"ngovt%d%c.pix",style,gov!=3&&modern?'m':'a');
    court=pamiga_assets_image(d->assets,filename);
    (void)snprintf(filename,sizeof filename,"back%d%c.pix",style,gov!=3&&modern?'m':'a');
    back=pamiga_assets_image(d->assets,filename);
    (void)snprintf(filename,sizeof filename,"king%02d.pix",g.portrait);king=pamiga_assets_image(d->assets,filename);
    pal=pamiga_assets_image(d->assets,"king00.pal");
    if(!court||!back||!king||!pal||court->width!=320||court->height!=200||back->width!=320||
       back->height!=200||king->width!=320||king->height!=200)return 0;
    pamiga_canvas_palette(&d->base,pal->rgb);
    pamiga_canvas_image(&d->base,back,0,0,320,200,0,0,PAMIGA_BLIT_OPAQUE);
    for(i=0;i<(rank+1)/2;i++)pamiga_canvas_image(&d->base,court,(int16_t)(1+80*((civ+i)&3)),101,
        78,99,(int16_t)beword(table,0x38cu+2u*(unsigned)i),34,PAMIGA_BLIT_ZERO);
    pamiga_canvas_image(&d->base,king,181,67,139,133,90,0,PAMIGA_BLIT_ZERO);
    g.upper=g.lower=g.next_upper=g.next_lower=-1;g.face_pending=g.face_stage=0;g.generation++;return 1;
}
static void face(PamigaDiplomacy *d,int upper,int lower)
{
    const uint8_t *t;uint32_t n;const AmigaImage *king;char filename[20];int x,y,i,frame,cell;
    if(upper < -1||upper>13||lower < -1||lower>13){g.valid=0;return;}
    t=pamiga_assets_hunk(d->assets,63,&n);if(!t||n<0x444){g.valid=0;return;}
    (void)snprintf(filename,sizeof filename,"king%02d.pix",g.portrait);king=pamiga_assets_image(d->assets,filename);
    if(!king){g.valid=0;return;}
    x=beword(t,0x3d4u+4u*(unsigned)g.portrait)-90-beword(t,0x3d6u+4u*(unsigned)g.portrait);
    y=beword(t,0x40cu+4u*(unsigned)g.portrait)-64-beword(t,0x40eu+4u*(unsigned)g.portrait);
    for(i=0;i<2;i++) {
        frame=i?lower:upper;if(frame<0)continue;cell=frame+(frame>=8?2:0)+(frame>=11?2:0);
        pamiga_canvas_image(&d->base,king,(int16_t)(1+60*(cell%5)),(int16_t)(1+50*(cell/5)+(i?20:0)),
            59,(int16_t)(i?29:20),(int16_t)x,(int16_t)(y+(i?18:-2)),PAMIGA_BLIT_ZERO);
    }
    g.upper=upper;g.lower=lower;g.generation++;
}
static void face_clock(PamigaDiplomacy *d,uint64_t now)
{
    uint64_t ticks,next;int pass;
    for(pass=0;pass<2;pass++) {
    if(!g.face_stage&&g.face_pending) {
        g.cue_upper=g.next_upper;g.cue_lower=g.next_lower;
        g.next_upper=g.next_lower=-1;g.face_pending=0;g.face_stage=1;
        if(g.face_start<g.face_pending_us)g.face_start=g.face_pending_us;
    }
    if(!g.face_stage)return;
    ticks=now>=g.face_start?(now-g.face_start)/20000u:0;
    /*7C8C2 waits once before each actual upper/lower copy.7C304 then
     * waits10 blanks. Faster core poses coalesce independently per half,
     * preserving its latest actual choices without extra game random draws. */
    if(g.face_stage==1&&ticks>=(unsigned)(g.cue_upper>=0?1:0)) {
        if(g.cue_upper>=0)face(d,g.cue_upper,-1);g.face_stage=2;
    }
    if(g.face_stage==2&&ticks>=(unsigned)((g.cue_upper>=0)+(g.cue_lower>=0))) {
        if(g.cue_lower>=0)face(d,-1,g.cue_lower);g.face_stage=3;
    }
    next=(uint64_t)(10+(g.cue_upper>=0)+(g.cue_lower>=0))*20000u;
    if(g.face_stage!=3||now<g.face_start||now-g.face_start<next)return;
    g.face_start+=next;g.face_stage=0;
    }
}
/* The source loader appends a space after physical lines. 63000(80) then
 * turns a caret and its following byte into space,LF. Preserve this detail. */
static int source_block(PamigaDiplomacy *d,const char *tag,uint8_t *text,uint32_t *used)
{
    static const char *tokens[]={"$US","$THEM","$BUCKS","$RPLC1","$RPLC2"};
    const uint8_t *line;uint32_t n,i;unsigned line_number=0;int found=0,j,column=0;
    *used=0;text[0]=0;
    while(pamiga_assets_line(d->assets,"king.txt",line_number++,&line,&n)) {
        if(!found){if(n==strlen(tag)+1u&&line[0]=='*'&&!memcmp(line+1,tag,n-1))found=1;continue;}
        if(!n||line[0]=='*')break;
        for(i=0;i<n;i++) {
            for(j=0;j<5;j++){size_t len=strlen(tokens[j]);if(len<=n-i&&!memcmp(line+i,tokens[j],len))break;}
            if(j<5){if(!append(text,used,g.substitutions[j],(uint32_t)strlen((char *)g.substitutions[j])))return 0;i+=(uint32_t)strlen(tokens[j])-1u;}
            else if(!append(text,used,line+i,1))return 0;
        }
        if(!append(text,used,(const uint8_t *)" ",1))return 0;
    }
    if(!found||!*used)return 0;
    for(i=0;i<*used;i++) {
        if(text[i]=='^'){text[i]=' ';if(i+1>=*used)return 0;text[i+1]='\n';column=-1;}
        if(text[i]=='\n')column=-1;
        column++;
        if(column>80&&text[i]==' '&&text[i+1]!=' '){text[i]='\n';column=0;}
    }
    if(column>0&&!append(text,used,(const uint8_t *)"\n",1))return 0;
    return 1;
}
static int greeting(PamigaDiplomacy *d,uint8_t *text,uint32_t *used)
{
    uint8_t leader[128],plural[128],title[128];int human,gov,grudge,nuclear,ok=1;
    human=core_word(PA_g_humanPlayer,&ok);gov=core_word(PA_g_government+2u*(unsigned)g.civ,&ok);
    if(!ok||human<1||human>7||gov<0||gov>5||g.greeting<0||g.greeting>3)return 0;
    grudge=core_word(PA_g_diplomacyStatus+16u*(unsigned)g.civ+2u*(unsigned)human,&ok)&8;
    nuclear=core_word(PA_g_activeNuclearUnits+56u*(unsigned)g.civ,&ok);
    if(!ok||!name(PA_g_leaderNames+32u*(unsigned)g.civ,leader)||!name(PA_g_civPluralNames+32u*(unsigned)g.civ,plural)||
       !name(PA_g_leaderTitles+32u*(unsigned)gov,title))return 0;
    *used=0;text[0]=0;
    if(!literal(d,text,used,grudge?0x26c:0x2a4))return 0;
    if(g.greeting==1) {
        if(!append(text,used,leader,(uint32_t)strlen((char *)leader))||!literal(d,text,used,0x2cc)||
           !append(text,used,title,(uint32_t)strlen((char *)title))||!literal(d,text,used,0x2da))return 0;
    } else {
        if(!literal(d,text,used,g.greeting==0?0x2b4:g.greeting==2?0x2dc:0x2f2))return 0;
        if(g.greeting!=3&&(!append(text,used,title,(uint32_t)strlen((char *)title))||!literal(d,text,used,0x2c6)))return 0;
        if(!append(text,used,leader,(uint32_t)strlen((char *)leader))||!literal(d,text,used,0x2ca))return 0;
    }
    return literal(d,text,used,0x314)&&append(text,used,plural,(uint32_t)strlen((char *)plural))&&
        literal(d,text,used,0x31c)&&(!nuclear||literal(d,text,used,0x322));
}
static int question(PamigaDiplomacy *d,unsigned options,uint8_t *text,uint32_t *used)
{
    uint8_t plural[128];
    if((options!=2&&options!=3)||g.request_civ<1||g.request_civ>7||
       !name(PA_g_civPluralNames+32u*(unsigned)g.request_civ,plural))return 0;
    *used=0;text[0]=0;
    return literal(d,text,used,0x202)&&append(text,used,plural,(uint32_t)strlen((char *)plural))&&
        literal(d,text,used,0x218)&&literal(d,text,used,0x234)&&(options!=3||literal(d,text,used,0x256));
}
/* Core-only generated responses have no external native block. Retain their
 * wording and actions, with bounded word wrapping in the native font. This
 * adaptation is separate from the exact native file/literal paths above. */
static int generated(const char *raw,const AmigaFont *font,uint8_t *text,uint32_t *used)
{
    uint8_t folded[2048];uint32_t i,start=0,last_space=0;int width=0;
    *used=0;text[0]=0;
    for(i=0;raw[i];i++) {
        const char *s;
        if(raw[i]=='_'){if(*used&&text[*used-1]!='\n'&&!append(text,used,(const uint8_t *)"\n",1))return 0;
            if(!append(text,used,(const uint8_t *)" ",1))return 0;continue;}
        if(raw[i]=='\r'||raw[i]=='\n'){if(*used&&text[*used-1]!='\n'&&!append(text,used,(const uint8_t *)"\n",1))return 0;continue;}
        s=pdos_fold_byte((uint8_t)raw[i]);if(!append(text,used,(const uint8_t *)s,(uint32_t)strlen(s)))return 0;
    }
    if(!*used)return 0;
    if(text[*used-1]!='\n'&&!append(text,used,(const uint8_t *)"\n",1))return 0;
    memcpy(folded,text,*used+1u);
    for(i=0;i<*used;i++) {
        if(folded[i]=='\n'){start=i+1;last_space=start;width=0;continue;}
        if(folded[i]==' '&&i>start)last_space=i;
        width+=pamiga_text_width(font,folded+i,1);
        if(width>270) {
            /* Options must remain one row so their semantic mapping is stable. */
            if(folded[start]==' '||last_space<=start)return 0;
            text[last_space]='\n';i=last_space;start=i+1;last_space=start;width=0;
        }
    }
    return 1;
}
static int speech_allowed(uint32_t ra)
{
    switch(ra) {
    case 0x11602324u:case 0x116025f3u:case 0x11600af3u:case 0x11600caeu:case 0x11600dd9u:
    case 0x11600eb7u:case 0x11600f89u:case 0x1160105du:case 0x11601122u:case 0x11601203u:
    case 0x11601277u:case 0x11601351u:case 0x116014a9u:case 0x116015c9u:case 0x11601730u:
    case 0x116018e1u:case 0x11601a28u:case 0x11601afcu:case 0x11601bdau:case 0x11601d2fu:
    case 0x11601d77u:case 0x11601e32u:case 0x11601f09u:case 0x116804b7u:case 0x11680624u:
    case 0x11702e29u:return 1;
    default:return 0;
    }
}
static int final_speech(void)
{
    /* These callers close the audience after either actual menu result.
       Main HoldDiplomaticAudience's conditional paths are not inferred here. */
    return g.kind==SPEECH&&(g.speech_ra==0x116804b7u||g.speech_ra==0x11680624u||g.speech_ra==0x11702e29u);
}
static void exit_begin(PamigaDiplomacy *d,uint64_t now,int mode,uint16_t window)
{
    g.exit_mode=mode;g.exit_at=now;g.exit_window=window;
    g.exit_court=mode==2?g.leader_window:0;
    memcpy(g.exit_rgb,d->fade.rgb,sizeof g.exit_rgb);
}
static int exit_advance(PamigaDiplomacy *d,uint64_t now)
{
    uint8_t rgb[768];int done=pamiga_fx_rgb4_out(g.exit_rgb,pamiga_fx_ticks(now,g.exit_at),2,rgb);
    pamiga_canvas_palette(&d->fade,rgb);return done;
}
static int parse(PamigaDiplomacy *d,uint32_t address)
{
    char raw[2048];uint8_t text[2048];uint32_t used=0,i;unsigned options=0,expected;int native=0;
    const AmigaFont *font=pamiga_assets_font(d->assets,g.kind==QUESTION?1u:(unsigned)g.font);
    AmigaFont measure;
    if(!font||!raw_string(address,raw,sizeof raw))return 0;
    for(i=0;raw[i];i++)if(raw[i]=='_')options++;
    if(options>21)return 0;g.core_items=(int)options;g.decline=0;
    for(i=0;i<21;i++)g.row_map[i]=(int)i;
    if(g.kind==QUESTION){if(!question(d,options,text,&used))return 0;native=1;g.decline=1;}
    else if(g.speech_ra==0x11602324u){if(options||!greeting(d,text,&used))return 0;native=1;}
    else if(g.speech_ra==0x11601a28u) {
        unsigned mask=g.threat;g.threat=0;
        if(options!=1u+((mask&1u)!=0)+((mask&2u)!=0)||!source_block(d,"THREAT",text,&used))return 0;
        g.row_map[0]=0;g.row_map[1]=(mask&1u)?1:-1;g.row_map[2]=(mask&2u)?1+((mask&1u)!=0):-1;native=1;
    } else if(g.loaded_valid&&!strcmp(raw,g.loaded))native=source_block(d,g.tag,text,&used);
    if(!native) {
        unsigned lines=0;
        if(!generated(raw,font,text,&used))return 0;
        for(i=0;i<used;i++)if(text[i]=='\n')lines++;
        /* Native file text retains its original clipping, but do not hide
         * unrepresented core-generated information behind the six-row limit. */
        if(lines>6)return 0;
    }
    /* A copied descriptor is only used for measurement. Keep the actual font
     * for glyph drawing, while the audience forces an eight-pixel row pitch. */
    measure=*font;if(g.kind==SPEECH)measure.height=8;
    if(!pamiga_menu_build(&d->menu,&measure,text,used,(int16_t)(g.kind==QUESTION?100:36),(int16_t)(g.kind==QUESTION?80:139)))return 0;
    d->menu.font=font;
    expected=g.kind==SPEECH&&g.speech_ra==0x11601a28u?3u:options;
    if(d->menu.items!=expected||d->menu.x+d->menu.width+3>320)return 0;
    if(g.kind==QUESTION&&d->menu.y+d->menu.height+3>200)return 0;
    d->menu.disabled=0;
    for(i=0;i<d->menu.items;i++)if(g.row_map[i]<0)d->menu.disabled|=1u<<i;
    g.selected=0;return 1;
}
static void queue(int item,int delayed)
{
    uint64_t now=pamiga_now_us();g.pending=item;g.stage=0;g.due=now+(delayed?400000u:0u);g.expires=now+5000000u;
}
static int redraw(PamigaDiplomacy *d)
{
    unsigned i;PamigaMenu *m=&d->menu;
    copy(&d->canvas,g.kind==QUESTION?&d->hold:&d->base);
    if(!g.kind||!g.menu_valid)return 1;
    if(g.kind==QUESTION) {
        const AmigaImage *art=pamiga_assets_image(d->assets,"sp299.pix");int x,y;
        if(!pamiga_place_dialog(&d->canvas,&d->hold,g.window,m->x,m->y,m->width+3,m->height+3,PAMIGA_PLACE_WINDOW))return 0;
        for(y=0;y<m->height;y+=16)for(x=0;x<m->width;x+=32)
            pamiga_canvas_image(&d->canvas,art,288,120,(int16_t)(m->width-x<32?m->width-x:32),
                (int16_t)(m->height-y<16?m->height-y:16),(int16_t)(m->x+1+x),(int16_t)(m->y+1+y),PAMIGA_BLIT_OPAQUE);
        m->textured=1;pamiga_menu_draw(&d->canvas,m,g.selected);return 1;
    }
    /*5a05c's y139 special case always uses7/18, not a sampled backdrop pen. */
    for(i=0;i<m->lines;i++) {
        const PamigaMenuLine *line=&m->line[i];int y=m->y+5+(int)i*8;
        uint8_t pen=(uint8_t)(line->item<0?15u:(m->disabled&(1u<<(unsigned)line->item))?3u:0u);
        pamiga_canvas_text(&d->canvas,m->font,(int16_t)(m->x+5),(int16_t)y,m->text+line->offset,line->length,pen,7,0);
        if(line->item>=0&&line->item==g.selected) {
            pamiga_canvas_recolour(&d->canvas,(int16_t)(m->x+3),(int16_t)(y-1),(int16_t)(m->width-3),8,7,11);
            pamiga_canvas_recolour(&d->canvas,(int16_t)(m->x+3),(int16_t)(y-1),(int16_t)(m->width-3),8,18,9);
        }
    }
    return 1;
}
#endif

void pamiga_diplomacy_probe(PamigaDiplomacy *d,const ObsProbe *p,const PamigaCanvas *background)
{
#if CIV_OBSERVER
    if(p->id==OBS_P_RequestLeaderAudience) {
        if(p->phase==OBS_ENTER) {
            if(!g.requests&&!g.active){g.exit_mode=0;g.request_civ=w16q_arg16(p,0);g.greeting=-1;g.hold=background!=NULL;
                g.hold_window=w16q_active();if(background)copy(&d->hold,background);}
            g.requests++;
        } else {OBS_AT_EXIT(OBS_P_RequestLeaderAudience);if(g.requests>0)g.requests--;if(!g.requests&&!g.active)g.hold=0;}
    }
    if(p->id==OBS_P_LoadLeaderScreen) {
        if(p->phase==OBS_ENTER){g.exit_mode=g.exit_completed=g.court_admitted=0;g.loading=1;g.active=0;g.valid=scene(d,w16q_arg16(p,0));g.loaded_valid=0;g.threat=0;cancel_input();}
        else {int ok=1;uint32_t port;OBS_AT_EXIT(OBS_P_LoadLeaderScreen);g.loading=0;
            port=w16q_rd32((vptr_t)PA_g_leaderDialog,&ok);g.leader_window=(uint16_t)core_word(port,&ok);
            g.active=g.valid&&ok&&g.leader_window&&core_word(PA_g_leaderScreenActive,&ok)!=0&&ok;g.generation++;}
    }
    if((p->id==OBS_P_EndLeaderAudience||p->id==OBS_P_CloseLeaderScreen)&&p->phase==OBS_ENTER) {
        if(g.exit_mode==3)g.exit_mode=0;
        if(p->id==OBS_P_EndLeaderAudience&&!g.exit_completed&&g.active&&g.valid&&g.court_admitted&&
           own_window(g.leader_window)&&g.hold_window)
            exit_begin(d,p->t_us,2,g.hold_window);
        g.active=g.loading=g.valid=g.hold=0;g.leader_window=0;g.loaded_valid=0;g.threat=0;menu_end();
    }
    if(p->id==OBS_P_DrawLeaderAnimationFrame&&p->phase==OBS_ENTER&&g.active&&g.valid) {
        int ok=1,disabled=core_word(PA_g_leaderAnimDisabled,&ok);
        if(!ok)g.valid=0;else if(!disabled) {
            int upper=w16q_arg16(p,0),lower=w16q_arg16(p,1);
            if(upper < -1||upper>13||lower < -1||lower>13)g.valid=0;
            else {if(upper>=0)g.next_upper=upper;if(lower>=0)g.next_lower=lower;
                if(!g.face_pending)g.face_pending_us=p->t_us;g.face_pending=1;}
        }
    }
    if(p->id==OBS_P_RandomBelow&&p->phase==OBS_EXIT&&p->ra==0x11602389u) {
        OBS_AT_EXIT(OBS_P_RandomBelow);g.greeting=(int)w16q_ret_ax();
    }
    if(p->id==OBS_P_LoadKingText) {
        if(p->phase==OBS_ENTER){g.loaded_valid=0;if(!raw_string(w16q_arg32(p,0),g.tag,sizeof g.tag))g.tag[0]=0;}
        else {
            int i,ok=1;OBS_AT_EXIT(OBS_P_LoadKingText);
            if(g.tag[0]&&raw_string(PA_g_messageText,g.loaded,sizeof g.loaded)) {
                for(i=0;i<5;i++)if(!name(PA_g_textSubstParams+32u*(unsigned)i,g.substitutions[i]))ok=0;
                g.loaded_valid=ok;
            }
            if(!strcmp(g.tag,"THREAT1"))g.threat|=1;
            if(!strcmp(g.tag,"THREAT2"))g.threat|=2;
        }
    }
    if(p->id==OBS_P_ShowTextDialog) {
        if(p->phase==OBS_ENTER) {
            g.text_depth++;
            if(!g.kind&&g.requests&&p->ra==0x116021efu) {
                /* Profile supplies the freshly composed map at this exact
                 * caller, including recentering and return from a dossier. */
                if(background){copy(&d->hold,background);g.hold=1;}
                if(g.hold){menu_end();g.kind=QUESTION;g.owner_depth=g.text_depth;}
            }
            else cancel_input();
        } else {OBS_AT_EXIT(OBS_P_ShowTextDialog);if(g.kind==QUESTION&&g.text_depth==g.owner_depth)menu_end();if(g.text_depth>0)g.text_depth--;}
    }
    if(p->id==OBS_P_ShowLeaderMessage) {
        if(p->phase==OBS_ENTER) {
            g.speech_depth++;
            if(!g.kind&&g.active&&g.valid&&speech_allowed(p->ra)){menu_end();g.kind=SPEECH;g.speech_ra=p->ra;g.owner_depth=g.speech_depth;}
            else cancel_input();
        } else {OBS_AT_EXIT(OBS_P_ShowLeaderMessage);if(g.kind==SPEECH&&g.speech_depth==g.owner_depth)menu_end();if(g.speech_depth>0)g.speech_depth--;}
    }
    if(p->id==OBS_P_MenuZ) {
        if(p->phase==OBS_ENTER) {
            g.menus++;cancel_input();
            if(g.kind&&!g.owner_menu&&((g.kind==QUESTION&&p->ra==0x12200130u&&g.text_depth==g.owner_depth)||
                (g.kind==SPEECH&&p->ra==0x1160337du&&g.speech_depth==g.owner_depth))) {
                int ok=1;g.owner_menu=g.menus;g.window=(uint16_t)core_word(w16q_arg32(p,0),&ok);
                g.menu_valid=ok&&g.window&&parse(d,w16q_arg32(p,2));g.generation++;
            }
        } else {
            OBS_AT_EXIT(OBS_P_MenuZ);
            if(g.owner_menu==g.menus){g.menu_valid=g.ready=0;g.owner_menu=0;cancel_input();g.generation++;}
            if(g.menus>0)g.menus--;
        }
    }
    if(p->id==OBS_P_IsKeyPending&&p->phase==OBS_ENTER&&p->ra==0x12200aa5u&&g.menu_valid&&g.owner_menu==g.menus) {
        int ok=1;unsigned i;uint32_t disabled=0;
        g.core_selected=core_word(PA_g_menuSelection,&ok);g.polls++;
        for(i=0;i<d->menu.items;i++) {
            W16qWnd w;if(g.row_map[i]<0){disabled|=1u<<i;continue;}
            g.controls[i]=control(500u+(unsigned)g.row_map[i]);
            if(!g.controls[i]||!w16q_wnd(g.controls[i],&w)){ok=0;break;}if(!w.enabled)disabled|=1u<<i;
        }
        if(!control(101))ok=0;
        if(disabled!=d->menu.disabled){d->menu.disabled=disabled;g.generation++;}
        if(!ok){g.ready=0;cancel_input();}else if(!g.ready){g.ready=1;g.generation++;}
    }
#else
    (void)d;(void)p;(void)background;
#endif
}
void pamiga_diplomacy_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    if(g.exit_mode==2&&((e->type==OBS_WND_ACTIVATE&&e->hwnd&&
       e->hwnd!=g.exit_window&&e->hwnd!=g.exit_court)||
       (e->type==OBS_WND_HIDE&&e->hwnd==g.exit_window)))g.exit_mode=0;
    if(e->type==OBS_DLG_CREATE&&e->u.create.tmpl==142&&g.requests)g.leader_window=e->hwnd;
    if(e->type==OBS_WND_DESTROY&&e->hwnd) {
        if(e->hwnd==g.exit_window){g.exit_mode=0;g.exit_window=0;}
        if(e->hwnd==g.exit_court)g.exit_court=0;
        if(e->hwnd==g.leader_window){g.active=g.loading=g.valid=0;g.leader_window=0;}
        if(e->hwnd==g.window){g.menu_valid=g.ready=0;g.window=0;cancel_input();}
    }
    if(g.kind&&((e->type==OBS_WND_HIDE&&e->hwnd==g.window)||
       (e->type==OBS_WND_ACTIVATE&&e->hwnd!=g.window)))cancel_input();
#else
    (void)e;
#endif
}
PamigaCanvas *pamiga_diplomacy_canvas(PamigaDiplomacy *d)
{
#if CIV_OBSERVER
    int show=0;
    if(!d)return NULL;
    if(g.exit_mode){
        /* A retained exit may wait for its own court to finish closing, but
           must not resume after a foreign modal or a profile switch. */
        uint16_t active=w16q_active();
        if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||
           (g.exit_mode==2&&active&&active!=g.exit_window&&active!=g.exit_court)){
            g.exit_mode=0;g.exit_completed=0;cancel_input();
        }
    }
    if(g.exit_mode){
        int done=exit_advance(d,pamiga_now_us());
        if(g.exit_mode==1){
            if(menu_current()&&own_window(g.exit_window))return &d->fade;
            cancel_input();
        }else if(g.exit_mode==3){
            /* Keep the completed black page through real101 delivery and
               MenuZ unwind, until the proven EndLeaderAudience entry. */
            if(own_window(g.exit_window))return &d->fade;
            g.exit_mode=0;
        }else{
            if(done)g.exit_mode=0;
            else if(own_window(g.exit_window))return &d->fade;
        }
    }
    if(g.kind)show=g.menu_valid&&g.owner_menu==g.menus&&own_window(g.window)&&
        (g.kind!=SPEECH||(g.active&&g.valid&&g.window==g.leader_window))&&
        ((g.kind==QUESTION&&g.owner_depth==g.text_depth)||(g.kind==SPEECH&&g.owner_depth==g.speech_depth));
    else if(g.active&&g.valid&&!g.menus&&!g.text_depth&&!g.speech_depth)show=own_window(g.leader_window);
    if(show){if(g.active&&g.valid)face_clock(d,pamiga_now_us());
        if(d->generation!=g.generation||g.kind==QUESTION){if(!redraw(d))return NULL;d->generation=g.generation;}
        if(g.active&&g.valid&&g.kind!=QUESTION){copy(&d->fade,&d->canvas);g.court_admitted=1;}
        return &d->canvas;}
    cancel_input();
    if(g.loading&&g.hold&&!g.menus&&!g.text_depth&&!g.speech_depth&&
       (w16q_active()==g.hold_window||own_window(g.leader_window)))return &d->hold;
    return NULL;
#else
    (void)d;return NULL;
#endif
}
int pamiga_diplomacy_owned(const HostEvent *e)
{
    return((e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_KEYUP)&&g.keys[e->vk&255u])||
        (g.mouse&&(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
int pamiga_diplomacy_filter(PamigaDiplomacy *d,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    int row=pamiga_menu_hit(&d->menu,e->x,e->y);unsigned vk=e->vk&255u;int i;
    (void)out;(void)max;
    if(e->type==HOST_EV_KEYUP){g.keys[vk]=0;return 0;}
    if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->type==HOST_EV_LBUTTONUP) {
        int held=g.mouse&1;g.mouse&=~1;
        if(held&&g.drag>=0&&e->ch!=PI_CH_CAPTURE_LOST&&e->frame==PI_FRAME_AMIGA&&pamiga_view()==PAMIGA_VIEW_DIPLOMACY&&
           present_profile_visible()==PRESENT_PROFILE_AMIGA&&menu_current()&&g.pending<0&&row>=0&&!(d->menu.disabled&(1u<<(unsigned)row))) {
            g.selected=row;g.generation++;queue(row,1);
        }
        g.drag=-1;return 0;
    }
    if(e->frame!=PI_FRAME_AMIGA||pamiga_view()!=PAMIGA_VIEW_DIPLOMACY||present_profile_visible()!=PRESENT_PROFILE_AMIGA)return 0;
    if(e->type==HOST_EV_KEYDOWN){if(g.keys[vk])return 0;g.keys[vk]=1;}
    if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN)g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;
    if(!menu_current()||g.pending>=0)return 0;
    if(e->type==HOST_EV_KEYDOWN) {
        if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;
        if(!d->menu.items){queue(0,0);return 0;}
        if(vk==27){g.selected=g.decline;g.generation++;queue(g.decline,0);return 0;}
        if(vk==38&&g.selected>0)g.selected--;
        else if(vk==40&&g.selected+1<d->menu.items)g.selected++;
        else if(vk==13||vk==32){if(!(d->menu.disabled&(1u<<(unsigned)g.selected)))queue(g.selected,1);}
        else for(i=0;i<d->menu.lines;i++) {
            const PamigaMenuLine *line=&d->menu.line[i];int ch;
            if(line->item<=g.selected||line->length<2)continue;ch=d->menu.text[line->offset+1];
            if(ch>='a'&&ch<='z')ch-=32;if(ch==(int)vk){g.selected=line->item;break;}
        }
        g.generation++;
    } else if(e->type==HOST_EV_LBUTTONDOWN) {
        if(!d->menu.items){queue(0,0);return 0;}
        g.drag=row;if(row>=0&&!(d->menu.disabled&(1u<<(unsigned)row))){g.selected=row;g.generation++;}
    } else if(e->type==HOST_EV_RBUTTONDOWN) {
        g.selected=d->menu.items?g.decline:0;g.generation++;queue(g.selected,0);
    } else if(e->type==HOST_EV_MOUSEMOVE&&(g.mouse&1)&&row>=0&&!(d->menu.disabled&(1u<<(unsigned)row))) {
        g.selected=row;g.generation++;
    }
    return 0;
#else
    (void)d;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_diplomacy_release(PamigaDiplomacy *d,HostEvent *out,int max)
{
#if CIV_OBSERVER
    uint64_t now=pamiga_now_us();int n;
    if(g.pending<0)return 0;
    if(pamiga_view()!=PAMIGA_VIEW_DIPLOMACY||present_profile_visible()!=PRESENT_PROFILE_AMIGA||!menu_current()||now>=g.expires){cancel_input();return 0;}
    if(now<g.due)return 0;
    if(d->menu.items&&(g.pending>=d->menu.items||g.row_map[g.pending]<0||(d->menu.disabled&(1u<<(unsigned)g.pending)))){cancel_input();return 0;}
    if(d->menu.items&&!g.stage){n=core_click(g.controls[g.pending],out,max);if(n){g.stage=1;g.sent_poll=g.polls;}return n;}
    if(d->menu.items&&(g.polls==g.sent_poll||g.core_selected!=g.row_map[g.pending]))return 0;
    if(final_speech()){
        if(!g.exit_mode){
            face_clock(d,now);redraw(d);d->generation=g.generation;copy(&d->fade,&d->canvas);
            exit_begin(d,now,1,g.window);
        }
        if(!exit_advance(d,now))return 0;
    }
    n=core_click(control(101),out,max);if(n){
        int faded=g.exit_mode==1;cancel_input();g.exit_completed=faded;
        if(faded)g.exit_mode=3;g.submitted=1;
    }return n;
#else
    (void)d;(void)out;(void)max;return 0;
#endif
}
