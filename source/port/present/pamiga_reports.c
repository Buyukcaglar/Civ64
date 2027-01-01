/* Six native advisors and Intelligence dossiers. The core computes every
 * statistic and owns report paging/actions. Collect semantic draw results
 * into native surfaces; publish only at the full report-port copy. */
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
#include "pamiga_reports.h"
#include "pamiga_fx.h"
#include "pamiga_core.h"
enum {SCIENCE=1,MILITARY,TRADE,ATTITUDE,STATUS,INTELLIGENCE,DOSSIER,LOSSES};
typedef struct Report {
    int kind,civ,valid,ready,collecting,waiting,armed,sent,closing;
    int px,py,row,rows,unit,last_list,last_id,city,stagger,science_left,science_step,bulbs;
    int luxury,tax,science,population,specialists,happy,unhappy,overflow;
    uint16_t types,window,hold_window,owner_probe;
    uint32_t buildings;
    uint8_t record[28],info,city_name[128];
    int dossier_seen,fade;
    uint64_t fade_start;
    uint8_t fade_rgb[768];
} Report;
static struct {Report r[2];int top,active,overflow,mouse;uint8_t keys[256];} g;
int pamiga_reports_init(PamigaReports *r,const PamigaAssets *assets)
{
    int i;if(!r)return 0;memset(r,0,sizeof *r);if(!pamiga_map_art_init(&r->art,assets))return 0;
    for(i=0;i<2;i++)if(!pamiga_canvas_init(&r->work[i],320,200)||!pamiga_canvas_init(&r->frame[i],320,200))return 0;return 1;
}
void pamiga_reports_free(PamigaReports *r)
{
    int i;if(!r)return;for(i=0;i<2;i++){pamiga_canvas_free(&r->work[i]);pamiga_canvas_free(&r->frame[i]);}memset(r,0,sizeof *r);
}
void pamiga_reports_reset(void){memset(&g,0,sizeof g);}
#if CIV_OBSERVER
static int string(uint32_t address,uint8_t out[512])
{
    uint8_t raw[128];unsigned i;int ok=1;
    for(i=0;i<sizeof raw;i++){raw[i]=w16q_rd8((vptr_t)((address&0xffff0000u)|((address+i)&65535u)),&ok);if(!ok)return 0;if(!raw[i])break;}
    if(i==sizeof raw)return 0;pdos_fold(raw,i,out,512);return 1;
}
static const uint8_t *literal(PamigaReports *r,unsigned offset)
{
    uint32_t n;return pamiga_assets_string(r->art.assets,84,offset,&n);
}
static const uint8_t *label(PamigaReports *r,int list,int id)
{
    uint32_t n;if(list==0x82&&id>=0&&id<72)return pamiga_assets_string(r->art.assets,113,0x258u+22u*(unsigned)id,&n);
    if(list==0x83&&id>=1&&id<=45)return pamiga_assets_string(r->art.assets,113,0x918u+30u*(unsigned)id,&n);
    if(list==0x84&&id>=0&&id<28)return pamiga_assets_string(r->art.assets,113,0xea8u+34u*(unsigned)id,&n);
    return NULL;
}
static int pen(PamigaReports *r,int color){return color>=16&&color<24?r->art.primary[color-16]:color&31;}
static void fill(PamigaReports *r,int x,int y,int w,int h,int color)
{
    pamiga_canvas_fill(&r->work[g.top],(int16_t)x,(int16_t)y,(int16_t)w,(int16_t)h,(uint8_t)color);
}
static void text(PamigaReports *r,const uint8_t *s,int x,int y,int color,int centered,int shadow,int width)
{
    Report *v=&g.r[g.top];const AmigaFont *f=pamiga_assets_font(r->art.assets,1);uint32_t n;
    uint8_t shortened[512];
    if(!s){v->valid=0;return;}n=(uint32_t)strlen((char *)s);
    if(width>0&&pamiga_text_width(f,s,n)>width) {
        if(n>=sizeof shortened)n=sizeof shortened-1;memcpy(shortened,s,n);shortened[n]=0;
        while(n&&pamiga_text_width(f,shortened,n)>width){if(n>=2&&(n<3||shortened[n-3]!=' '))shortened[n-2]='.';shortened[--n]=0;}s=shortened;
    }
    if(centered)x-=pamiga_text_width(f,s,n)/2;
    if(shadow)pamiga_canvas_text(&r->work[g.top],f,(int16_t)(x+(shadow==2)),(int16_t)(y+(shadow==1)),s,n,0,0,0);
    pamiga_canvas_text(&r->work[g.top],f,(int16_t)x,(int16_t)y,s,n,(uint8_t)color,0,0);
    v->px=x+pamiga_text_width(f,s,n);v->py=y;
}
static void outline(PamigaReports *r,int x,int y,int w,int h,int color)
{
    fill(r,x,y,w+1,1,color);fill(r,x,y+h,w+1,1,color);fill(r,x,y,1,h+1,color);fill(r,x+w,y,1,h+1,color);
}
static void portrait(PamigaReports *r,int index)
{
    Report *v=&g.r[g.top];uint32_t n;int ok=1,human=core_word(PA_g_humanPlayer,&ok),government,modern=0;
    const uint8_t *pattern=pamiga_assets_string(r->art.assets,60,0x222,&n);const AmigaImage *art;char name[24];
    /* Native76E40 replaces C568C(160,140,160,60) with the government's
       advisor row. The report's C568C source is this prepared bank, not
       those coordinates in the immutable raw sp299 picture. */
    if(!ok||human<1||human>7||index<0||index>3||!pattern||n>=sizeof name||n<6){v->valid=0;return;}
    government=core_word(PA_g_government+2u*(unsigned)human,&ok);
    if(!ok||government<0||government>5){v->valid=0;return;}
    if(government!=3)modern=(core_word(PA_g_civKnownAdvances+10u*(unsigned)human+2u,&ok)&16)!=0;
    if(!ok){v->valid=0;return;}
    memcpy(name,pattern,n);name[n]=0;name[4]=(char)('0'+(government==3?3:government/2));name[5]=modern?'m':'a';
    art=pamiga_assets_image(r->art.assets,name);
    if(!art||art->width<160||art->height<60){v->valid=0;return;}
    pamiga_canvas_image(&r->work[g.top],art,(int16_t)(40*index),0,40,60,278,2,PAMIGA_BLIT_OPAQUE);
}
static void unit(PamigaReports *r,int owner,int type,int x,int y)
{
    PmapSrc map;uint8_t rec[12]={0};memset(&map,0,sizeof map);map.human=(int16_t)owner;
    rec[3]=(uint8_t)type;rec[6]=rec[10]=255;pamiga_map_unit_record(&r->art,&r->work[g.top],&map,owner,rec,(int16_t)x,(int16_t)y);
}
static void header(PamigaReports *r)
{
    Report *v=&g.r[g.top];static const unsigned titles[]={0,0x2a,0x48,0x88,0x276,0x2c8,0x11c,0x180,0x78};
    static const int backgrounds[]={0,1,1,2,9,8,1,1,4};
    v->collecting=1;v->armed=v->waiting=v->sent=0;v->rows=v->stagger=0;v->info=0;
    pamiga_canvas_palette(&r->work[g.top],r->art.palette->rgb);fill(r,0,0,320,200,backgrounds[v->kind]);
    text(r,literal(r,titles[v->kind]),160,2,15,1,0,0);
}
static int city_snapshot(Report *v,int city)
{
    int ok=1;uint8_t *b=v->record,name[32];unsigned n;
    if(city<0||city>=128||w16q_read((vptr_t)(PA_g_cities+28u*(unsigned)city),b,28)!=28)return 0;
    v->city=city;v->population=b[7];v->types=(uint16_t)(b[20]+256u*b[21]);
    v->buildings=b[0]+((uint32_t)b[1]<<8)+((uint32_t)b[2]<<16)+((uint32_t)b[3]<<24);
    if(b[6]==255||b[11]>7||v->population<1||v->population>127)return 0;
    if(w16q_read((vptr_t)(PA_g_cityNames+32u*b[22]),name,sizeof name)!=sizeof name)return 0;
    for(n=0;n<sizeof name&&name[n];n++){}if(n==sizeof name)return 0;
    pdos_fold(name,n,v->city_name,sizeof v->city_name);
    if(core_word(PA_g_currentCity,&ok)!=city)return 0;
    v->specialists=core_word(PA_g_citySpecialistCount,&ok);v->happy=core_word(PA_g_cityHappyCount,&ok);v->unhappy=core_word(PA_g_cityUnhappyCount,&ok);v->overflow=core_word(PA_g_unhappyOverflow,&ok);
    v->luxury=core_word(PA_g_cityLuxury,&ok);v->tax=core_word(PA_g_cityTax,&ok);v->science=core_word(PA_g_cityScience,&ok);
    return ok&&(v->kind!=ATTITUDE||(v->specialists>=0&&v->specialists<=v->population&&v->happy>=0&&v->unhappy>=0&&v->happy+v->unhappy<=v->population-v->specialists));
}
static void people(PamigaReports *r)
{
    Report *v=&g.r[g.top];int count[4],group,i,x=80+(v->stagger&7),y=v->row-3,pitch=124/v->population;
    if(pitch>7)pitch=7;count[0]=v->happy;count[1]=v->population-v->specialists-v->happy-v->unhappy;count[2]=v->unhappy;count[3]=v->specialists;
    for(group=0;group<4;group++) {
        for(i=0;i<count[group];i++,x+=pitch) {
            int frame=group<3?2*group+(i&1):5+(i>=8?1:(v->types>>(2*i))&3);
            pamiga_canvas_image(&r->work[g.top],r->art.sprites,(int16_t)(8*frame),128,8,16,(int16_t)x,(int16_t)y,PAMIGA_BLIT_ZERO);
            if(group==2&&i<v->overflow)pamiga_canvas_recolour(&r->work[g.top],(int16_t)x,(int16_t)y,12,14,5,12);
        }
        if(group==1&&count[group])x+=2;
        if(group==2)x+=4;
    }
    v->stagger+=4;fill(r,212,v->row-1,90,10,11);
}
static void bicon(PamigaReports *r,int id,int x,int y)
{
    int j=id-1;if(id<1||id>45||(id>=22&&id<=24))return;if(j>=24)j-=3;
    pamiga_canvas_image(&r->work[g.top],r->art.background,(int16_t)(j<40?161+19*(j/5):161+19*(j&1)),
                       (int16_t)(j<40?50+10*(j%5):100),18,10,(int16_t)x,(int16_t)y,0);
}
static void label_box(PamigaReports *r,const ObsProbe *p)
{
    Report *v=&g.r[g.top];int l=w16q_arg16(p,0),t=w16q_arg16(p,1),right=w16q_arg16(p,2),b=w16q_arg16(p,3),color=pen(r,w16q_arg16(p,6));uint8_t s[512];
    int row=(t-44)/24,top=color<8?color+8:7,bottom=color<8?8:color-8;
    if(l!=281||right!=318||row<0||row>6||t!=44+24*row||!string(w16q_arg32(p,4),s)){v->valid=0;return;}
    v->info|=(uint8_t)(1u<<row);fill(r,l,t,right-l,b-t,color);
    fill(r,l,t,right-l+1,1,top);fill(r,l,t,1,b-t+1,top);fill(r,l,b,right-l+1,1,bottom);fill(r,right,t,1,b-t+1,bottom);
    text(r,s,(l+right)/2+1,(t+b)/2-2,color^8,1,0,0);
}
static int kind(unsigned id)
{
    if(id==OBS_P_ShowScienceReport)return SCIENCE;if(id==OBS_P_ShowMilitaryReport)return MILITARY;
    if(id==OBS_P_ShowTradeReport)return TRADE;if(id==OBS_P_ShowAttitudeAdvisor)return ATTITUDE;
    if(id==OBS_P_ShowCityStatus)return STATUS;if(id==OBS_P_ShowIntelligenceAdvisor)return INTELLIGENCE;
    if(id==OBS_P_ShowCivDossier||id==OBS_P_ShowNestedCivDossier)return DOSSIER;return 0;
}
static int copy_ra(uint32_t ra)
{
    return ra==0x101803beu||ra==0x101809a2u||ra==0x10180cfau||ra==0x10181e0au||ra==0x10182122u||ra==0x1018163eu;
}
static int wait_ra(uint32_t ra)
{
    return ra==0x101803c6u||ra==0x101809aau||ra==0x10180d02u||ra==0x10181e12u||ra==0x1018212au;
}
static void text_probe(PamigaReports *r,const ObsProbe *p)
{
    Report *v=&g.r[g.top];uint8_t buf[512],assembled[512];const uint8_t *s=buf;int x,y,color,centered=0,shadow=0,width=0;
    uint32_t ra=p->ra;
    if(!string(w16q_arg32(p,0),buf)){v->valid=0;return;}
    if(p->id==OBS_P_DrawTextAtPen){x=v->px;y=v->py;color=pen(r,w16q_arg16(p,2));}
    else {x=w16q_arg16(p,2);y=w16q_arg16(p,3);color=pen(r,w16q_arg16(p,4));centered=p->id==OBS_P_DrawCenteredShadowedScreenText||p->id==OBS_P_DrawCenteredScreenText;shadow=p->id==OBS_P_DrawShadowedScreenText?1:0;}
    if(ra==0x10180234u)return;
    if(ra==0x101802d7u||ra==0x10180364u){text(r,s,160,ra==0x101802d7u?10:18,15,1,0,0);return;}
    if(v->kind==SCIENCE) {
        if(ra==0x101805cdu) {
            const uint8_t *nm=label(r,v->last_list,v->last_id);const uint8_t *prefix=literal(r,0x3a);
            if(!nm||!prefix){v->valid=0;return;}(void)snprintf((char *)assembled,sizeof assembled,"%s%s",(char *)prefix,(char *)nm);s=assembled;
            text(r,s,161,26,0,1,0,0);text(r,s,160,26,15,1,0,0);return;
        }
        if(ra==0x10180645u){s=label(r,v->last_list,v->last_id);x=8+100*(v->rows%3);y=42+7*(v->rows/3);v->rows++;}
    }
    if(v->kind==MILITARY||v->kind==LOSSES) {
        if(ra==0x1018074du||ra==0x10180a95u){s=label(r,0x84,v->unit);x=36;y=v->row;}
        else if(ra==0x10180835u){x=112;color=11;}
        else if(ra==0x101808b5u){x=168;color=15;}
        else if(ra==0x10180935u){x=232;color=11;}
        else if(ra==0x10180b0au){x=104;color=12;}
    }
    if(v->kind==TRADE) {
        if(ra==0x10180d60u){s=v->city_name;x=16;width=62;}
        if(ra==0x10180da8u){s=literal(r,0xb0);color=10;}
        if(ra==0x10180e93u){(void)snprintf((char *)assembled,sizeof assembled," %d\\/%d$/%d~",v->luxury,v->tax,v->science);s=assembled;color=10;}
        if(ra==0x10180f60u||ra==0x1018104fu)color=10;
        if(ra==0x1018118fu) {
            const uint8_t *nm=label(r,v->last_list,v->last_id);char *first=strchr((char *)buf,' '),*last=strrchr((char *)buf,',');
            if(!nm||!first||!last||last<=first){v->valid=0;return;}*first=0;
            (void)snprintf((char *)assembled,sizeof assembled,"%s %s%s",buf,nm,last);s=assembled;
        }
    }
    if(v->kind==ATTITUDE&&ra==0x10181e6cu){x=16;v->row=y;}
    if(v->kind==ATTITUDE&&ra==0x1018200eu){
        unsigned i,j=0;for(i=0;buf[i];i++)if(buf[i]!=' '||!i||buf[i-1]!=' ')assembled[j++]=buf[i];assembled[j]=0;s=assembled;x=16;
    }
    if(v->kind==STATUS&&(ra==0x101822f1u||ra==0x101823eeu)){s=label(r,v->last_list,v->last_id);x=172;width=ra==0x101823eeu?96:0;}
    if(v->kind==STATUS&&ra==0x101824a8u&&(int8_t)v->record[9]>=64){x=172;color=15;}
    if(v->kind==DOSSIER&&ra==0x10181d41u)s=label(r,v->last_list,v->last_id);
    text(r,s,x,y,color,centered,shadow,width);
}
#endif
void pamiga_reports_probe(PamigaReports *r,const ObsProbe *p,const PamigaCanvas *background)
{
#if CIV_OBSERVER
    Report *v;int k=kind(p->id);
    if(k) {
        if(p->phase==OBS_ENTER) {
            if(g.active){if(g.top==1){g.overflow++;return;}g.top++;}else g.active=1;
            v=&g.r[g.top];memset(v,0,sizeof *v);v->kind=k;v->owner_probe=p->id;v->civ=k==INTELLIGENCE?0:w16q_arg16(p,0);
            if(k==INTELLIGENCE){int ok=1;v->civ=core_word(PA_g_humanPlayer,&ok);if(!ok)v->civ=-1;}
            v->valid=v->civ>=0&&v->civ<8;v->hold_window=w16q_active();
            if(background){pamiga_canvas_palette(&r->frame[g.top],background->rgb);pamiga_canvas_copy(&r->frame[g.top],background,0,0,320,200,0,0);v->ready=1;}
        } else {
            OBS_AT_EXIT(OBS_P_ShowScienceReport);OBS_AT_EXIT(OBS_P_ShowMilitaryReport);OBS_AT_EXIT(OBS_P_ShowTradeReport);
            OBS_AT_EXIT(OBS_P_ShowAttitudeAdvisor);OBS_AT_EXIT(OBS_P_ShowCityStatus);OBS_AT_EXIT(OBS_P_ShowIntelligenceAdvisor);
            OBS_AT_EXIT(OBS_P_ShowCivDossier);OBS_AT_EXIT(OBS_P_ShowNestedCivDossier);
            if(g.overflow){g.overflow--;return;}
            if(g.active&&g.r[g.top].owner_probe==p->id){
                if(p->id==OBS_P_ShowNestedCivDossier&&p->ra==0x1018170cu&&g.top&&g.r[g.top-1].kind==INTELLIGENCE)
                    g.r[g.top-1].dossier_seen=1;
                memset(&g.r[g.top],0,sizeof g.r[g.top]);if(g.top)g.top--;else g.active=0;}
        }
        return;
    }
    if(!g.active||g.overflow)return;v=&g.r[g.top];
    if(!v->valid)return;
    if(p->id==OBS_P_DrawCasualtyReport&&p->phase==OBS_ENTER){v->kind=LOSSES;}
    if(p->id==OBS_P_DrawReportHeader&&p->phase==OBS_ENTER){header(r);return;}
    if(p->id==OBS_P_GetIndCString&&p->phase==OBS_ENTER&&(p->ra>>16)==0x1018){v->last_list=w16q_arg16(p,0);v->last_id=w16q_arg16(p,1);}
    if(p->id==OBS_P_ClampInt&&p->phase==OBS_EXIT&&p->ra==0x101804a9u){OBS_AT_EXIT(OBS_P_ClampInt);v->science_step=(int16_t)w16q_ret_ax();}
    if(p->id==OBS_P_ProcessCity&&p->phase==OBS_EXIT&&(p->ra==0x10180d25u||p->ra==0x10181e35u||p->ra==0x1018214du)) {
        OBS_AT_EXIT(OBS_P_ProcessCity);if(!city_snapshot(v,w16q_arg16(p,0)))v->valid=0;
    }
    if(v->collecting&&p->phase==OBS_ENTER&&(p->ra>>16)==0x1018) {
        if(p->id==OBS_P_DrawScreenText||p->id==OBS_P_DrawShadowedScreenText||p->id==OBS_P_DrawCenteredShadowedScreenText||p->id==OBS_P_DrawCenteredScreenText||p->id==OBS_P_DrawTextAtPen)text_probe(r,p);
        if(p->id==OBS_P_DrawScreenLine) {
            int x=w16q_arg16(p,0),y=w16q_arg16(p,1),right=w16q_arg16(p,2),color=pen(r,w16q_arg16(p,4));
            if(p->ra==0x10180708u||p->ra==0x10180a4du){x=36;right=319;v->row=y+(v->kind==MILITARY?2:1);v->rows++;color=v->kind==MILITARY?9:8;}
            fill(r,x,y,right-x+1,1,color);
        }
        if(p->id==OBS_P_FillRectLogical&&p->ra==0x1018051au) {
            int width=w16q_arg16(p,4);v->science_left=w16q_arg16(p,2);v->bulbs=0;
            if(v->science_step<1||v->science_step>64||width<8||width>304){v->valid=0;return;}
            fill(r,v->science_left,25,width,16,9);
        }
        if(p->id==OBS_P_DrawMapSprite) {
            int id=w16q_arg16(p,0),x=w16q_arg16(p,1),y=w16q_arg16(p,2);
            if(p->ra==0x10180548u){pamiga_canvas_image(&r->work[g.top],r->art.sprites,129,41,7,7,(int16_t)(v->science_left+v->science_step*v->bulbs++/8),33,PAMIGA_BLIT_ZERO);}
            else if(p->ra==0x10180732u||p->ra==0x10180a78u){int owner=(id-64)/32;v->unit=(id-64)%32;
                if(id<64||owner>7||v->unit>27){v->valid=0;return;}unit(r,owner,v->unit,2+16*((v->rows-1)&1),v->row-4);}
            else {(void)x;(void)y;}
        }
        if(p->id==OBS_P_DrawAdvisorPortrait) {
            if(p->ra==0x101804f7u)portrait(r,3);
            if(p->ra==0x10180962u)portrait(r,0);
            if(p->ra==0x10180c52u)portrait(r,1);
        }
        if(p->id==OBS_P_DrawCityPeopleRow&&p->ra==0x10181ea0u){if(v->population<1){v->valid=0;return;}people(r);}
        if(p->id==OBS_P_DrawImprovementIconLogical&&p->ra==0x10181f10u){int id=w16q_arg16(p,0),i=0,j;for(j=0;j<id-1;j++)if((v->buildings&(1u<<j))&&(0x2618u&(1u<<j)))i++;bicon(r,id,212+18*i,v->row-1);}
        if(p->id==OBS_P_DrawBeveledLabelBox&&p->ra==0x101815feu)label_box(r,p);
    }
    if(p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT&&copy_ra(p->ra)&&w16q_arg32(p,0)==PA_g_reportPort) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        if(v->kind==LOSSES){int ok=1,human=core_word(PA_g_humanPlayer,&ok);if(!ok||human<0||human>7){v->valid=0;return;}outline(r,100,25,18,28+7*v->rows-25,r->art.primary[human]);}
        pamiga_canvas_palette(&r->frame[g.top],r->work[g.top].rgb);pamiga_canvas_copy(&r->frame[g.top],&r->work[g.top],0,0,320,200,0,0);
        v->ready=v->valid;v->collecting=0;v->sent=0;
        if(v->kind==INTELLIGENCE&&p->ra==0x1018163eu)v->armed=1;
    }
    if(p->id==OBS_P_WaitForKeyOrClick&&wait_ra(p->ra)) {
        if(p->phase==OBS_ENTER){v->waiting=1;v->armed=0;v->sent=0;}
        else {OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);v->waiting=v->armed=0;}
    }
    if(p->id==OBS_P_FlushInputEvents&&p->phase==OBS_EXIT&&p->ra==0x10380c3du&&v->waiting){OBS_AT_EXIT(OBS_P_FlushInputEvents);v->armed=1;}
#else
    (void)r;(void)p;(void)background;
#endif
}
void pamiga_reports_event(const ObsEvent *e)
{
    Report *v;if(!g.active||g.overflow)return;v=&g.r[g.top];
    if(e->type==OBS_DLG_CREATE&&e->u.create.tmpl==148&&!v->window)v->window=e->hwnd;
    if(e->type==OBS_WND_DESTROY&&e->hwnd==v->window){v->ready=v->armed=v->fade=0;v->window=0;v->hold_window=0;}
}
PamigaCanvas *pamiga_reports_canvas(PamigaReports *r)
{
#if CIV_OBSERVER
    Report *v;W16qWnd w;if(!g.active||g.overflow)return NULL;v=&g.r[g.top];
    if(!v->valid||!v->ready)return NULL;
    if(!v->window)return w16q_active()==v->hold_window?&r->frame[g.top]:NULL;
    return w16q_active()==v->window&&w16q_wnd(v->window,&w)&&w.shown&&w.enabled?&r->frame[g.top]:NULL;
#else
    (void)r;return NULL;
#endif
}
int pamiga_reports_owned(const HostEvent *e)
{
    return((e->type==HOST_EV_KEYUP||e->type==HOST_EV_KEYDOWN)&&g.keys[e->vk&255u])||(g.mouse&&(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
void pamiga_reports_advance(PamigaReports *r,uint64_t now)
{
#if CIV_OBSERVER
    Report *v;uint8_t rgb[768];if(!r||!g.active||g.overflow)return;v=&g.r[g.top];if(!v->fade)return;
    if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||(!v->waiting&&v->fade!=3)||!pamiga_reports_canvas(r)) {
        v->fade=v->sent=v->closing=0;pamiga_canvas_palette(&r->frame[g.top],v->fade_rgb);return;
    }
    if(pamiga_fx_rgb4_out(v->fade_rgb,pamiga_fx_ticks(now,v->fade_start),2,rgb)&&v->fade==1)v->fade=2;
    pamiga_canvas_palette(&r->frame[g.top],rgb);
#else
    (void)r;(void)now;
#endif
}
#if CIV_OBSERVER
static int key(HostEvent *out,int max,unsigned ch)
{
    if(max<2)return 0;memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;out[0].vk=(uint16_t)ch;out[0].ch=(uint16_t)(0x8000u|ch);
    out[0].scan=(uint16_t)(ch==27?1:ch=='1'?2:ch-'1'+2);out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;return 2;
}
static int neutral(Report *v,HostEvent *out,int max)
{
    W16qWnd w;W16qRgn visible;int i,x,y;
    if(max<3||!w16q_wnd(v->window,&w)||w16q_wnd_vis(v->window,&visible)!=0)return 0;x=w.cr.l+32;y=w.cr.t+32;
    for(i=0;i<visible.n;i++)if(x>=visible.r[i].l&&x<visible.r[i].r&&y>=visible.r[i].t&&y<visible.r[i].b)break;
    if(i==visible.n)return 0;memset(out,0,3u*sizeof *out);out[0].type=HOST_EV_MOUSEMOVE;out[0].x=(int16_t)x;out[0].y=(int16_t)y;
    out[1]=out[0];out[1].type=HOST_EV_LBUTTONDOWN;out[1].buttons=1;out[2]=out[0];out[2].type=HOST_EV_LBUTTONUP;return 3;
}
#endif
int pamiga_reports_filter(PamigaReports *r,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    Report *v=&g.r[g.top];unsigned vk=e->vk&255u;int row=-1,n;
    if(e->type==HOST_EV_KEYUP){g.keys[vk]=0;return 0;}
    if(e->type==HOST_EV_LBUTTONUP){g.mouse&=~1;return 0;}if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->frame!=PI_FRAME_AMIGA||pamiga_view()!=PAMIGA_VIEW_REPORT||!pamiga_reports_canvas(r))return 0;
    if(e->type==HOST_EV_KEYDOWN){if(g.keys[vk])return 0;g.keys[vk]=1;if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;}
    else if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN)g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;else return 0;
    if(!v->armed||v->sent||v->fade)return 0;
    if(v->kind==INTELLIGENCE&&!v->waiting) {
        if(e->type==HOST_EV_KEYDOWN&&vk>='1'&&vk<='7')row=(int)vk-'1';
        else if(e->type==HOST_EV_LBUTTONDOWN&&e->x>281)row=(e->y-28)/24;
        if(row>=0&&row<7&&(v->info&(1u<<row))){n=key(out,max,'1'+(unsigned)row);}
        else {n=neutral(v,out,max);if(n)v->closing=1;}
    } else if(v->kind==INTELLIGENCE&&v->waiting&&v->dossier_seen) {
        /* A cancelled exit fade leaves this exact final core wait open.
         * Only a fresh acknowledgement may rearm its native fade; returning
         * to the profile by itself must not reissue the cancelled action. */
        v->closing=1;return 0;
    } else n=key(out,max,27);
    if(n){v->sent=1;v->armed=0;}return n;
#else
    (void)r;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_reports_release(PamigaReports *r,HostEvent *out,int max)
{
#if CIV_OBSERVER
    Report *v=&g.r[g.top];int n;
    /* The core adds a second wait after leaving Intelligence. Native closes
     * after the first action; consume only this exact already-requested close. */
    if(present_profile_visible()==PRESENT_PROFILE_AMIGA&&pamiga_view()==PAMIGA_VIEW_REPORT&&pamiga_reports_canvas(r)&&
       v->kind==INTELLIGENCE&&v->closing&&v->waiting&&v->armed&&!v->sent) {
#ifndef CIV_ATARI_ST
        if(v->dossier_seen) {
            if(!v->fade){v->fade=1;v->fade_start=pamiga_now_us();memcpy(v->fade_rgb,r->frame[g.top].rgb,768);return 0;}
            if(v->fade!=2)return 0;
        }
#endif
        n=key(out,max,27);if(n){v->sent=1;v->armed=0;v->closing=0;if(v->fade)v->fade=3;}return n;
    }
    return 0;
#else
    (void)r;(void)out;(void)max;return 0;
#endif
}
