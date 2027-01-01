/* HUNK79 World reports; HUNK51 Fame/TopFive/rating; HUNK99 score.
 * docs/amiga-world-source-contract.md. Semantic results come from actual
 * core draws, while native geometry, palettes, fonts and brushes stay private.
 * No game calculation is called, no emulated state/input/RNG is mutated. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "profile.h"
#include "dos/pdos_charmap.h"
#include "dos/pdos_scn_end.h"
#include "pamiga_world.h"
#include "pamiga_fx.h"
#include "pamiga_core.h"

enum {WONDERS=1,TOP5,SCORE,WORLD,DEMO,HISTORY,POWER,FAME,RATING};
typedef struct WorldView {
    int kind,valid,ready,collecting,waiting,armed,sent,city,owner,rows,icons;
    int people_depth,palace_depth,palace_x,palace_y,score_x,score_y,score_spacing,rank_y;
    uint16_t probe,window,hold;
    uint8_t name[512];
    int fade;
    uint64_t fade_start;
    uint8_t fade_rgb[768];
} WorldView;
static struct {WorldView v[2];int active,top,overflow,mouse;uint8_t keys[256];} g;
int pamiga_world_init(PamigaWorld *w,const PamigaAssets *assets)
{
    int i;if(!w)return 0;memset(w,0,sizeof *w);if(!pamiga_map_art_init(&w->art,assets))return 0;
    for(i=0;i<2;i++)if(!pamiga_canvas_init(&w->work[i],320,200)||!pamiga_canvas_init(&w->frame[i],320,200))return 0;return 1;
}
void pamiga_world_free(PamigaWorld *w)
{
    int i;if(!w)return;for(i=0;i<2;i++){pamiga_canvas_free(&w->work[i]);pamiga_canvas_free(&w->frame[i]);}memset(w,0,sizeof *w);
}
void pamiga_world_reset(void){memset(&g,0,sizeof g);}
#if CIV_OBSERVER
static uint8_t byte(uint32_t a,int *ok){int valid=1;uint8_t v=w16q_rd8((vptr_t)a,&valid);*ok=*ok&&valid;return v;}
static uint32_t read_memory(uint32_t a,void *dst,uint32_t n){return w16q_read((vptr_t)a,dst,n);}
static int string(uint32_t a,uint8_t dst[512])
{
    uint8_t raw[128];unsigned i;int ok=1;
    for(i=0;i<sizeof raw;i++){raw[i]=w16q_rd8((vptr_t)((a&0xffff0000u)|((a+i)&65535u)),&ok);if(!ok)return 0;if(!raw[i])break;}
    if(i==sizeof raw)return 0;pdos_fold(raw,i,dst,512);return 1;
}
static int native_pen(PamigaWorld *w,int c){return c>=16&&c<24?w->art.primary[c-16]:c&31;}
static const uint8_t *literal(PamigaWorld *w,unsigned h,unsigned off)
{uint32_t n;return pamiga_assets_string(w->art.assets,h,off,&n);}
static void fill(PamigaWorld *w,int x,int y,int width,int height,int c)
{pamiga_canvas_fill(&w->work[g.top],(int16_t)x,(int16_t)y,(int16_t)width,(int16_t)height,(uint8_t)c);}
static void line(PamigaWorld *w,int x,int y,int xx,int yy,int c)
{
    int dx=xx>x?xx-x:x-xx,sx=x<xx?1:-1,dy=yy>y?y-yy:yy-y,sy=y<yy?1:-1,err=dx+dy,e;
    if(x<-1024||xx<-1024||x>2048||xx>2048||y<-1024||yy<-1024||y>2048||yy>2048){g.v[g.top].valid=0;return;}
    for(;;){fill(w,x,y,1,1,c);if(x==xx&&y==yy)break;e=2*err;if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}}
}
static void outline(PamigaWorld *w,int x,int y,int width,int height,int c)
{line(w,x,y,x+width,y,c);line(w,x,y+height,x+width,y+height,c);line(w,x,y,x,y+height,c);line(w,x+width,y,x+width,y+height,c);}
static void text(PamigaWorld *w,const uint8_t *s,int x,int y,int c,int centered,int shadow,int font,int width)
{
    const AmigaFont *f=pamiga_assets_font(w->art.assets,(unsigned)font);uint8_t tmp[512];size_t n;
    if(!s||!f){g.v[g.top].valid=0;return;}n=strlen((const char *)s);if(n>=sizeof tmp){g.v[g.top].valid=0;return;}
    if(width>0){memcpy(tmp,s,n+1);while(n&&pamiga_text_width(f,tmp,(uint32_t)n)>width){if(n>=3&&tmp[n-3]!=' ')tmp[n-2]='.';tmp[--n]=0;}s=tmp;}
    if(centered)x-=pamiga_text_width(f,s,(uint32_t)n)/2;
    if(shadow)pamiga_canvas_text(&w->work[g.top],f,(int16_t)x,(int16_t)(y+1),s,(uint32_t)n,0,0,0);
    pamiga_canvas_text(&w->work[g.top],f,(int16_t)x,(int16_t)y,s,(uint32_t)n,(uint8_t)c,0,0);
}
static void publish(PamigaWorld *w)
{
    WorldView *v=&g.v[g.top];pamiga_canvas_palette(&w->frame[g.top],w->work[g.top].rgb);
    pamiga_canvas_copy(&w->frame[g.top],&w->work[g.top],0,0,320,200,0,0);v->ready=v->valid;v->sent=0;
}
static int kind(unsigned id)
{
    if(id==OBS_P_ShowWondersOfTheWorld)return WONDERS;if(id==OBS_P_ShowTopFiveCities)return TOP5;
    if(id==OBS_P_ShowCivilizationScore)return SCORE;if(id==OBS_P_ShowWorldMap)return WORLD;
    if(id==OBS_P_ShowDemographicsReport)return DEMO;if(id==OBS_P_ShowHistorianReport)return HISTORY;
    if(id==OBS_P_ShowPowerGraph)return POWER;if(id==OBS_P_ShowHallOfFame)return FAME;
    if(id==OBS_P_ShowCivilizationRatingRanking)return RATING;return 0;
}
static void clear(PamigaWorld *w)
{
    WorldView *v=&g.v[g.top];int c=v->kind==FAME||v->kind==RATING?15:v->kind==POWER?8:v->kind==DEMO?1:
        v->kind==WORLD?0:3;
    pamiga_canvas_palette(&w->work[g.top],w->art.palette->rgb);fill(w,0,0,320,200,c);
    v->collecting=1;v->rows=v->icons=0;v->score_x=999;v->score_y=26;v->rank_y=-1;
}
static void header(PamigaWorld *w)
{
    WorldView *v=&g.v[g.top];clear(w);
    if(v->kind==SCORE)text(w,literal(w,100,0x110),160,2,15,1,0,1,0);
}
static int map(PamigaWorld *w)
{
    int16_t xo,yo;int x,y;PdosWorldSquare q;
    if(!pdos_world_read(&w->world,read_memory,NULL))return 0;
    for(x=0;x<8;x++)w->world.colour[x]=w->art.primary[x];
    pdos_world_layout(&w->world,&xo,&yo);
    for(y=0;y<50;y++)for(x=0;x<80;x++) {
        pdos_world_square(&w->world,xo,yo,x,y,&q);if(!q.drawn)continue;
        if(q.tx>=0)pamiga_canvas_image(&w->work[g.top],w->art.background,q.tx,q.ty,4,4,q.sx,q.sy,PAMIGA_BLIT_OPAQUE);
        if(q.mark==1)fill(w,q.sx,q.sy,4,4,q.colour);
        if(q.mark==2){fill(w,q.sx+1,q.sy+1,3,3,0);fill(w,q.sx,q.sy,3,3,q.colour);}
    }
    return 1;
}
static void bicon(PamigaWorld *w,int id,int x,int y)
{
    int j=id-1;if(id<1||id>45||(id>=22&&id<=24)){g.v[g.top].valid=0;return;}if(j>=24)j-=3;
    pamiga_canvas_image(&w->work[g.top],w->art.background,(int16_t)(j<40?161+19*(j/5):161+19*(j&1)),
        (int16_t)(j<40?50+10*(j%5):100),18,10,(int16_t)x,(int16_t)y,PAMIGA_BLIT_OPAQUE);
}
static int city_owner(int city)
{
    int ok=1,owner;if(city<0||city>=128)return -1;
    owner=w16q_rd8((vptr_t)(PA_g_cities+28u*(unsigned)city+11),&ok);return ok?owner:-1;
}
static void people(PamigaWorld *w,int city,int y,int special)
{
    int ok=1,size,happy,unhappy,overflow,pitch,group,i,x=48,count[4];uint16_t types;
    uint32_t a=PA_g_cities+28u*(unsigned)city;
    if(city<0||city>=128||core_word(PA_g_currentCity,&ok)!=city){g.v[g.top].valid=0;return;}
    size=byte(a+7,&ok);types=(uint16_t)core_word(a+20,&ok);
    happy=core_word(PA_g_cityHappyCount,&ok);unhappy=core_word(PA_g_cityUnhappyCount,&ok);overflow=core_word(PA_g_unhappyOverflow,&ok);
    if(!ok||size<1||special<0||happy<0||unhappy<0||special+happy+unhappy>size){g.v[g.top].valid=0;return;}
    pitch=250<size*7?250/size:7;count[0]=happy;count[1]=size-happy-unhappy-special;count[2]=unhappy;count[3]=special;
    for(group=0;group<4;group++) {
        if(group==3)x+=4;
        for(i=0;i<count[group];i++,x+=pitch) {
            int frame=group<3?2*group+(i&1):5+(i<8?(types>>(2*i))&3:1);
            pamiga_canvas_image(&w->work[g.top],w->art.sprites,(int16_t)(8*frame),128,8,16,(int16_t)x,(int16_t)y,PAMIGA_BLIT_ZERO);
            if(group==2&&i<overflow)pamiga_canvas_recolour(&w->work[g.top],(int16_t)x,(int16_t)y,12,14,5,12);
        }
        if(group==1&&count[group])x+=2;
    }
}
static int fame(PamigaWorld *w,int slot)
{
    uint8_t records[468],leader[512],civ[512];int i,y=40;
    if(w16q_read((vptr_t)PA_g_hallOfFame,records,sizeof records)!=sizeof records)return 0;
    text(w,literal(w,52,0x4a),160,16,0,1,0,1,0);text(w,literal(w,52,0x58),160,24,0,1,0,1,0);
    line(w,80,32,240,32,14);
    for(i=0;i<6;i++) {
        const uint8_t *b=records+78*i;int score=(int16_t)(uint16_t)(b[0]+256u*b[1]);
        int difficulty=(int16_t)(uint16_t)(b[2]+256u*b[3]),year=(int16_t)(uint16_t)(b[6]+256u*b[7]);
        int population=(int16_t)(uint16_t)(b[12]+256u*b[13]);char row[512],tail[48],pop[48];const uint8_t *title;unsigned len;
        if(i==5&&slot!=5)break;if(i==4&&slot==5)continue;
        if(score<=0){text(w,literal(w,52,0x66),8,y,0,0,0,1,0);y+=26;continue;}
        if(difficulty<0||difficulty>4)return 0;
        for(len=0;len<16&&b[14+len];len++){}pdos_fold(b+14,len,leader,sizeof leader);
        for(len=0;len<16&&b[46+len];len++){}pdos_fold(b+46,len,civ,sizeof civ);
        title=literal(w,52,(unsigned[]){0,6,12,20,26}[difficulty]);if(!title)return 0;
        (void)snprintf(row,sizeof row,"%d. %s, %s of the %s",i+1,(char *)leader,(const char *)title,(char *)civ);
        (void)snprintf(tail,sizeof tail," to %d %s",year<0?-year:year,year<0?"BC.":"AD.");
        if(strlen(row)+strlen(tail)<sizeof row&&pamiga_text_width(pamiga_assets_font(w->art.assets,1),(uint8_t *)row,(uint32_t)strlen(row))+
           pamiga_text_width(pamiga_assets_font(w->art.assets,1),(uint8_t *)tail,(uint32_t)strlen(tail))+8<320)strcat(row,tail);
        text(w,(uint8_t *)row,8,y,0,0,0,1,0);
        if(population>=100)(void)snprintf(pop,sizeof pop,"%d,%02d0,000",population/100,population%100);
        else (void)snprintf(pop,sizeof pop,"%d0,000",population);
        (void)snprintf(row,sizeof row,"Population: %s, Score: %d%s",pop,score,(const char *)literal(w,52,(unsigned[]){0xa8,0xb4,0xc0,0xca,0xd2}[difficulty]));
        text(w,(uint8_t *)row,20,y+8,7,0,0,1,0);
        (void)snprintf(row,sizeof row,"    --- CIVILIZATION RATING: %d%% ---",(int16_t)((difficulty+1)*score)/50);
        text(w,(uint8_t *)row,20,y+16,12,0,0,1,0);
        if(i==slot)pamiga_canvas_recolour(&w->work[g.top],4,(int16_t)(y-2),296,26,15,14);
        y+=26;
    }
    return 1;
}
static void portrait_row(PamigaWorld *w)
{
    int ok=1,h=core_word(PA_g_humanPlayer,&ok),gov,modern=0,x,y;char name[24];const AmigaImage *im;
    if(!ok||h<1||h>7){g.v[g.top].valid=0;return;}gov=core_word(PA_g_government+2u*(unsigned)h,&ok);
    if(!ok||gov<0||gov>5){g.v[g.top].valid=0;return;}
    if(gov!=3)modern=(core_word(PA_g_civKnownAdvances+10u*(unsigned)h+2u,&ok)&16)!=0;
    (void)snprintf(name,sizeof name,"govt%d%c.pic",gov==3?3:gov/2,modern?'m':'a');im=pamiga_assets_image(w->art.assets,name);
    if(!ok||!im){g.v[g.top].valid=0;return;}
    pamiga_canvas_image(&w->work[g.top],im,40,0,40,60,10,10,PAMIGA_BLIT_OPAQUE);
    pamiga_canvas_image(&w->work[g.top],im,80,0,40,60,270,10,PAMIGA_BLIT_OPAQUE);
    /* Native65000 sets1C914=1;5D490 tiles C568C(288,120,32,16).
       The heading's bevel is5AD06(80,4,159,26,11,8). */
    for(y=0;y<27;y+=16)for(x=0;x<160;x+=32)
        pamiga_canvas_image(&w->work[g.top],w->art.background,288,120,32,(int16_t)(27-y<16?27-y:16),
            (int16_t)(80+x),(int16_t)(4+y),PAMIGA_BLIT_OPAQUE);
    line(w,80,4,239,4,11);line(w,80,4,80,30,11);
    line(w,80,30,239,30,8);line(w,239,4,239,30,8);
}
static void border(PamigaWorld *w)
{
    int x,y;PamigaCanvas *c=&w->work[g.top];const AmigaImage *a=w->art.background;
    /*2FB92's first of two native ornament families. Choosing the fixed
       family preserves core RNG; the original chooses one with RandomBelow2. */
    pamiga_canvas_image(c,a,192,120,8,8,0,0,0);pamiga_canvas_image(c,a,200,120,8,8,312,0,0);
    pamiga_canvas_image(c,a,208,120,8,8,0,192,0);pamiga_canvas_image(c,a,216,120,8,8,312,192,0);
    for(y=8;y<192;y+=8){pamiga_canvas_image(c,a,216,128,8,8,0,(int16_t)y,0);pamiga_canvas_image(c,a,200,128,8,8,312,(int16_t)y,0);}
    for(x=8;x<312;x+=8){pamiga_canvas_image(c,a,192,128,8,8,(int16_t)x,0,0);pamiga_canvas_image(c,a,208,128,8,8,(int16_t)x,192,0);}
}
static void text_probe(PamigaWorld *w,const ObsProbe *p)
{
    WorldView *v=&g.v[g.top];uint8_t s[512];int x,y,c,centre,shadow,font=1;uint32_t ra=p->ra;
    if(!string(w16q_arg32(p,0),s)){v->valid=0;return;}
    x=w16q_arg16(p,2);y=w16q_arg16(p,3);c=native_pen(w,w16q_arg16(p,4));
    centre=p->id==OBS_P_DrawCenteredScreenText||p->id==OBS_P_DrawCenteredShadowedScreenText;
    shadow=p->id==OBS_P_DrawShadowedScreenText||p->id==OBS_P_DrawCenteredShadowedScreenText;
    if(ra==0x10180234u)return;
    if(ra==0x101802d7u||ra==0x10180364u){y=ra==0x101802d7u?10:18;shadow=0;}
    if(v->kind==WONDERS&&(ra==0x11880c16u||ra==0x11880d94u)){x=100;centre=0;}
    if(v->kind==WONDERS&&ra==0x11880d6fu){text(w,v->name,x,y,c,0,0,1,270);return;}
    if(v->kind==TOP5) {
        if(ra==0x10800afcu){x=80;centre=0;}
        if(ra==0x10800be2u){v->rows++;v->icons=0;v->rank_y=y-3;memcpy(v->name,s,sizeof v->name);return;}
    }
    if(v->kind==SCORE) {
        if(ra==0x104016c9u)y-=2;
        if(ra==0x1040161bu){x-=4;y-=2;c=11;}
        if(ra==0x104017e4u||ra==0x10401990u||ra==0x10401a8eu)y-=4;
    }
    if(v->kind==DEMO&&ra==0x1188245au){x=318-pamiga_text_width(pamiga_assets_font(w->art.assets,1),s,(uint32_t)strlen((char *)s));}
    if(v->kind==POWER) {
        if(ra==0x118808c7u)font=2;
        if(ra==0x118809c8u){x=100;centre=0;}
    }
    if(v->kind==RATING) {
        font=7;
        if(ra==0x10800956u){y+=14;v->rank_y=y;}
        else y-=4;
    }
    text(w,s,x,y,c,centre,shadow,font,0);
}
static void graph(PamigaWorld *w)
{
    PdosGraphState data;uint16_t mx;int c,j;
    if(!pdos_graph_read(&data,read_memory,NULL)){g.v[g.top].valid=0;return;}
    mx=pdos_graph_max(&data);
    for(c=1;c<8;c++)if(pdos_graph_shown(&data,c)) {
        int px=4,py=192;
        for(j=0;j<data.samples&&j<150;j++) {
            int x=4+2*j,y=192-(uint16_t)(180u*data.power[8*j+c])/mx;
            line(w,px,py,x,y,w->art.primary[c]);px=x;py=y;
        }
    }
}
static int own_window(uint16_t h)
{W16qWnd v;return h&&w16q_active()==h&&w16q_wnd(h,&v)&&v.shown&&v.enabled;}
static int handle(uint16_t h,uint32_t table,int count)
{
    int i,ok=1;for(i=0;i<count;i++)if((uint16_t)core_word(table+2u*(unsigned)i,&ok)==h)return ok?i:-1;return -1;
}
static int key(HostEvent *out,int max)
{
    if(max<2)return 0;memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;out[0].vk=27;out[0].scan=1;out[0].ch=0x801b;
    out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;return 2;
}
#endif

void pamiga_world_probe(PamigaWorld *w,const ObsProbe *p,const PamigaCanvas *background)
{
#if CIV_OBSERVER
    WorldView *v;int k=kind(p->id);
    /* Score is also a computation-only helper during ordinary simulation. */
    if(k==SCORE&&w16q_arg16(p,1)==0)return;
    if(k==RATING){int ok=1;int16_t pct;if(pdos_rating_rank(w16q_arg16(p,0),w16q_arg16(p,1),
        (int16_t)core_word(PA_g_difficultyLevel,&ok),&pct)<0||!ok)return;}
    if(k) {
        if(p->phase==OBS_ENTER) {
            if(g.active){if(g.top==1){g.overflow++;return;}g.top++;}else g.active=1;
            v=&g.v[g.top];memset(v,0,sizeof *v);v->kind=k;v->probe=p->id;v->valid=1;v->city=-1;v->hold=w16q_active();
            if(background&&pamiga_canvas_capture(&w->frame[g.top],background,PAMIGA_ANCHOR_CENTER))v->ready=1;
            clear(w);
            if(k==WORLD)v->valid=map(w);
            if(k==FAME)v->valid=fame(w,w16q_arg16(p,0));
            if(k==RATING){border(w);portrait_row(w);}
            publish(w);
        } else {
            OBS_AT_EXIT(OBS_P_ShowWondersOfTheWorld);OBS_AT_EXIT(OBS_P_ShowTopFiveCities);OBS_AT_EXIT(OBS_P_ShowCivilizationScore);
            OBS_AT_EXIT(OBS_P_ShowWorldMap);OBS_AT_EXIT(OBS_P_ShowDemographicsReport);OBS_AT_EXIT(OBS_P_ShowHistorianReport);
            OBS_AT_EXIT(OBS_P_ShowPowerGraph);OBS_AT_EXIT(OBS_P_ShowHallOfFame);OBS_AT_EXIT(OBS_P_ShowCivilizationRatingRanking);
            if(g.overflow){g.overflow--;return;}
            if(g.active&&g.v[g.top].probe==p->id){memset(&g.v[g.top],0,sizeof g.v[g.top]);if(g.top)g.top--;else g.active=0;}
        }
        return;
    }
    if(!g.active||g.overflow)return;v=&g.v[g.top];if(!v->valid)return;
    if(p->id==OBS_P_DrawReportHeader&&p->phase==OBS_ENTER&&v->kind==SCORE)header(w);
    if(p->id==OBS_P_TruncateStringToLogicalWidth&&p->phase==OBS_ENTER&&p->ra==0x11880d57u&&v->kind==WONDERS)
        if(!string(w16q_arg32(p,0),v->name))v->valid=0;
    if(p->id==OBS_P_ProcessCity&&p->phase==OBS_EXIT&&p->ra==0x10800bedu) {
        int owner;OBS_AT_EXIT(OBS_P_ProcessCity);v->city=w16q_arg16(p,0);owner=city_owner(v->city);
        if(owner<0||owner>7){v->valid=0;return;}v->owner=owner;
        text(w,v->name,160,v->rank_y+3,w->art.primary[owner],1,0,1,0);
    }
    if(p->id==OBS_P_DrawMiniPalace&&v->kind==HISTORY) {
        if(p->phase==OBS_ENTER){v->palace_depth++;v->palace_x=w16q_arg16(p,2);v->palace_y=(10*w16q_arg16(p,3)+15)/16-9;
            line(w,123,v->palace_y+13,196,v->palace_y+13,2);}
        else {OBS_AT_EXIT(OBS_P_DrawMiniPalace);if(v->palace_depth)v->palace_depth--;}
    }
    if(p->phase==OBS_ENTER&&p->id==OBS_P_DrawTile&&v->palace_depth) {
        int index=handle((uint16_t)w16q_arg16(p,0),PA_g_miniPalaceShapes,60),x=w16q_arg16(p,3)-v->palace_x;
        if(index<0||x<0||x%14||x/14>8){v->valid=0;return;}
        pamiga_canvas_image(&w->work[g.top],w->art.sprites,(int16_t)(160+7*(index%20)),(int16_t)(16*(index/20)),7,15,
            (int16_t)(128+7*(x/14)),(int16_t)(v->palace_y-1),PAMIGA_BLIT_ZERO);
    }
    if(p->phase==OBS_ENTER&&v->collecting&&v->kind!=WORLD&&v->kind!=FAME) {
        if((p->id==OBS_P_DrawScreenText||p->id==OBS_P_DrawCenteredScreenText||p->id==OBS_P_DrawShadowedScreenText||p->id==OBS_P_DrawCenteredShadowedScreenText)&&
           ((p->ra>>16)==0x1040||(p->ra>>16)==0x1080||(p->ra>>16)==0x1188||(p->ra>>16)==0x1018))text_probe(w,p);
        if(p->id==OBS_P_FillRectLogical&&(p->ra>>16)==0x1188&&v->kind==WONDERS){clear(w);}
        if(p->id==OBS_P_FillRectLogical&&v->kind==SCORE&&(p->ra==0x10401ae9u||p->ra==0x10401b34u))
            fill(w,w16q_arg16(p,2),w16q_arg16(p,3),w16q_arg16(p,4),w16q_arg16(p,5),native_pen(w,w16q_arg16(p,6)));
        if(p->id==OBS_P_DrawScreenLine&&(p->ra>>16)==0x1188) {
            int x=w16q_arg16(p,0),y=w16q_arg16(p,1),xx=w16q_arg16(p,2),yy=w16q_arg16(p,3),c=native_pen(w,w16q_arg16(p,4));
            if(v->kind==POWER&&p->ra==0x11880844u){yy=192;c=0;}line(w,x,y,xx,yy,c);
        }
        if(p->id==OBS_P_FrameRectLogical&&(p->ra==0x11880d2du||p->ra==0x10800c99u||p->ra==0x118811d3u||p->ra==0x11880801u)) {
            int x=w16q_arg16(p,0),y=w16q_arg16(p,1),width=w16q_arg16(p,2),height=w16q_arg16(p,3),c=native_pen(w,w16q_arg16(p,4));
            if(p->ra==0x11880d2du){y+=2;height=15;}
            if(p->ra==0x10800c99u){y++;height=25;}
            if(p->ra==0x118811d3u){y+=2;height=15;}
            outline(w,x,y,width,height,c);
        }
        if(p->id==OBS_P_DrawImprovementIconLogical) {
            int id=w16q_arg16(p,0),x=w16q_arg16(p,1),y=w16q_arg16(p,2);
            if(v->kind==WONDERS)y+=2;
            if(v->kind==TOP5) {
                int ok=1,size=w16q_rd8((vptr_t)(PA_g_cities+28u*(unsigned)v->city+7),&ok),dx=size*8;
                if(!ok||v->city<0){v->valid=0;return;}if(dx<0)dx=0;if(dx>160)dx=160;x=56+dx+19*v->icons++;
                if(x>=293)return;
            }
            if(v->kind==SCORE){int ok=1,spacing=core_word(PA_g_scoreRowSpacing,&ok);y-=spacing<=8?5:spacing<=10?4:2;if(!ok)v->valid=0;}
            bicon(w,id,x,y);
        }
        if(p->id==OBS_P_DrawCityPeopleRow&&v->kind==TOP5&&p->ra==0x10800c5fu)
            people(w,w16q_arg16(p,0),v->rank_y+10,w16q_arg16(p,3));
        if(p->addr==0x10401b51u&&v->kind==SCORE) {
            int ok=1,shape=w16q_arg16(p,0),spacing=core_word(PA_g_scoreRowSpacing,&ok);
            if(!ok||shape<0||shape>8){v->valid=0;return;}
            v->score_x+=8;if(v->score_x>292){v->score_y=(int16_t)(uint16_t)(v->score_y+spacing);v->score_x=(((uint16_t)v->score_y>>1)&4)+16;}
            if(v->score_y<=160)pamiga_canvas_image(&w->work[g.top],w->art.sprites,(int16_t)(shape*8),128,8,16,
                (int16_t)v->score_x,(int16_t)v->score_y,PAMIGA_BLIT_ZERO);
        }
    }
    if(p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT&&
       (p->ra==0x101803beu||p->ra==0x11880bcdu||p->ra==0x1080055au)) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);publish(w);
    }
    if(p->id==OBS_P_WaitForKeyOrClick&&
       (p->ra==0x101803c6u||p->ra==0x11880bd5u||p->ra==0x10800562u||p->ra==0x10800968u)) {
        if(p->phase==OBS_ENTER) {
            if(v->kind==POWER)graph(w);
            if(v->kind==RATING&&v->rank_y>=0)pamiga_canvas_recolour(&w->work[g.top],80,(int16_t)(v->rank_y-1),160,8,15,14);
            publish(w);v->waiting=1;v->armed=v->sent=0;
        } else {OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);v->waiting=v->armed=0;}
    }
    if(p->id==OBS_P_FlushInputEvents&&p->phase==OBS_EXIT&&p->ra==0x10380c3du&&v->waiting){OBS_AT_EXIT(OBS_P_FlushInputEvents);v->armed=1;}
#else
    (void)w;(void)p;(void)background;
#endif
}
void pamiga_world_event(const ObsEvent *e)
{
    WorldView *v;if(!g.active||g.overflow)return;v=&g.v[g.top];
    if(e->type==OBS_DLG_CREATE&&e->u.create.tmpl==148&&!v->window)v->window=e->hwnd;
    if(e->type==OBS_WND_DESTROY&&e->hwnd&&e->hwnd==v->window){v->ready=v->armed=v->waiting=v->fade=0;v->window=v->hold=0;}
}
void pamiga_world_advance(PamigaWorld *w,uint64_t now)
{
#if CIV_OBSERVER
    WorldView *v;uint8_t rgb[768];
    if(!w||!g.active||g.overflow)return;v=&g.v[g.top];if(!v->fade)return;
    if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||!v->valid||!v->ready||
       (!v->waiting&&v->fade!=3)||!own_window(v->window)) {
        v->fade=v->sent=0;pamiga_canvas_palette(&w->frame[g.top],v->fade_rgb);return;
    }
    if(pamiga_fx_rgb4_out(v->fade_rgb,pamiga_fx_ticks(now,v->fade_start),2,rgb)&&v->fade==1)v->fade=2;
    pamiga_canvas_palette(&w->frame[g.top],rgb);
#else
    (void)w;(void)now;
#endif
}
PamigaCanvas *pamiga_world_canvas(PamigaWorld *w)
{
#if CIV_OBSERVER
    WorldView *v;if(!g.active||g.overflow)return NULL;v=&g.v[g.top];
    if(!v->valid||!v->ready)return NULL;
    if(!v->window)return v->hold&&w16q_active()==v->hold?&w->frame[g.top]:NULL;
    return own_window(v->window)?&w->frame[g.top]:NULL;
#else
    (void)w;return NULL;
#endif
}
int pamiga_world_pointer_hidden(void)
{return g.active&&!(g.v[g.top].kind==SCORE&&g.v[g.top].fade);}
int pamiga_world_owned(const HostEvent *e)
{return((e->type==HOST_EV_KEYUP||e->type==HOST_EV_KEYDOWN)&&g.keys[e->vk&255u])||(g.mouse&&(e->type==HOST_EV_MOUSEMOVE||e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP));}
int pamiga_world_filter(PamigaWorld *w,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    WorldView *v;unsigned vk=e->vk&255u;int n;
    if(e->type==HOST_EV_KEYUP){g.keys[vk]=0;return 0;}
    if(e->type==HOST_EV_LBUTTONUP){g.mouse&=~1;return 0;}if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->frame!=PI_FRAME_AMIGA||present_profile_visible()!=PRESENT_PROFILE_AMIGA||!pamiga_world_canvas(w))return 0;v=&g.v[g.top];
    if(e->type==HOST_EV_KEYDOWN){if(g.keys[vk])return 0;g.keys[vk]=1;if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;}
    else if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN)g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;
    else return 0;
    if(!v->waiting||!v->armed||v->sent)return 0;
    if(v->kind==SCORE) {
        v->fade=1;v->fade_start=pamiga_now_us();memcpy(v->fade_rgb,w->frame[g.top].rgb,768);
        v->sent=1;return 0;
    }
    n=key(out,max);if(n)v->sent=1;return n;
#else
    (void)w;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_world_release(PamigaWorld *w,HostEvent *out,int max)
{
#if CIV_OBSERVER
    WorldView *v;int n;if(!g.active||g.overflow)return 0;v=&g.v[g.top];
    if(v->kind!=SCORE||v->fade!=2)return 0;
    if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||!v->waiting||!pamiga_world_canvas(w)) {
        v->fade=v->sent=0;pamiga_canvas_palette(&w->frame[g.top],v->fade_rgb);return 0;
    }
    n=key(out,max);if(n)v->fade=3;return n;
#else
    (void)w;(void)out;(void)max;return 0;
#endif
}
