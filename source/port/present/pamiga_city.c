/* Read-only bridge for native Amiga city presentation. Core1030:0000 owns
 * all city state and decisions. Native geometry: docs/amiga-city-source-contract.md. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "dos/pdos_charmap.h"
#include "pamiga_city.h"
#include "pamiga_profile.h"
#include "pamiga_core.h"
static PamigaCity *g_instance;

static struct {
    int active, index, nested, opening, ready, capture, page;
    uint16_t window;
    uint32_t generation;
    int16_t yields[21][3];
    uint8_t yield_mask[21], keys[256];
    int mouse;
    int list_count,list_scroll,list_valid,list_slots[45];
    int16_t happiness[5][3];
    unsigned happy_mask;
    int sub,cursor;
    int sale_slot,sale_wait;
    uint16_t sale_window;
    uint32_t list_generation,sale_generation;
    uint64_t cursor_start,phase,sale_expires;
#ifdef CIV_ATARI_ST
    uint64_t change_start;
#endif
} g;

int pamiga_city_init(PamigaCity *c, const PamigaAssets *assets)
{
    if(c==NULL) return 0;
    memset(c,0,sizeof *c);
    g_instance=c;
    return pamiga_map_art_init(&c->art,assets) && pamiga_canvas_init(&c->canvas,320,200) &&
           pamiga_canvas_init(&c->base,320,200);
}
void pamiga_city_free(PamigaCity *c)
{
    if(c==NULL) return;
    if(g_instance==c)g_instance=NULL;
    pamiga_canvas_free(&c->canvas);pamiga_canvas_free(&c->base);memset(c,0,sizeof *c);
}
void pamiga_city_reset(void)
{
    uint32_t generation=g.generation+1;
    memset(&g,0,sizeof g);g.index=g.capture=g.sale_slot=-1;g.generation=generation;
}
#if CIV_OBSERVER
static int le16(const uint8_t *p) { unsigned v=p[0]+256u*p[1];return v<32768u?(int)v:(int)v-65536; }
static uint32_t le32(const uint8_t *p) { return p[0]+((uint32_t)p[1]<<8)+((uint32_t)p[2]<<16)+((uint32_t)p[3]<<24); }
static int read(uint32_t p, void *b, uint32_t n) { return w16q_read((vptr_t)p,b,n)==n; }
static int word(uint32_t p, int *ok)
{
    uint8_t b[2];if(!read(p,b,2)){*ok=0;return 0;}return le16(b);
}
static int arg(const ObsProbe *p, unsigned n)
{
    int ok=1;return word((p->arg_base&0xffff0000u)|((p->arg_base+2u*n)&65535u),&ok);
}
static uint32_t arglong(const ObsProbe *p, unsigned n)
{
    return (uint16_t)arg(p,n)|((uint32_t)(uint16_t)arg(p,n+1)<<16);
}
static int city_point(int px,int py,HostEvent *out,int max)
{
    int32_t ox=0,oy=0,sx,sy;W16qRgn visible;int i;
    if(max<3||px<0||py<0||w16q_wnd_client_vis(g.window,&ox,&oy,&visible)!=0)return 0;
    sx=ox+(8*px+4)/5;sy=oy+(8*py+4)/5;
    if(sx<-32768||sx>32767||sy<-32768||sy>32767)return 0;
    for(i=0;i<visible.n;i++)if(sx>=visible.r[i].l&&sx<visible.r[i].r&&sy>=visible.r[i].t&&sy<visible.r[i].b)break;
    if(i==visible.n)return 0;
    memset(out,0,3u*sizeof *out);out[0].type=HOST_EV_MOUSEMOVE;out[0].x=(int16_t)sx;out[0].y=(int16_t)sy;
    out[1]=out[0];out[1].type=HOST_EV_LBUTTONDOWN;out[1].buttons=1;
    out[2]=out[0];out[2].type=HOST_EV_LBUTTONUP;return 3;
}
static int scroll_click(unsigned id,HostEvent *out,int max)
{
    uint16_t h;int n=0;
    if(max<3)return 0;
    for(h=w16q_wnd_first(g.window);h&&n++<128;h=w16q_wnd_next(h)) {
        W16qWnd w;W16qRgn visible;W16Rect r;
        if(!w16q_wnd(h,&w)||w.id!=id||!w.shown||!w.enabled||w16q_wnd_vis(h,&visible)!=0||!visible.n)continue;
        r=visible.r[0];if(r.l>=r.r||r.t>=r.b)return 0;
        memset(out,0,3u*sizeof *out);out[0].type=HOST_EV_MOUSEMOVE;
        out[0].x=(int16_t)((r.l+r.r)/2);out[0].y=(int16_t)((r.t+r.b)/2);
        out[1]=out[0];out[1].type=HOST_EV_LBUTTONDOWN;out[1].buttons=1;
        out[2]=out[0];out[2].type=HOST_EV_LBUTTONUP;return 3;
    }
    return 0;
}
static int wrap(int x) { return (x%80+80)%80; }
static void fold(const char *src,uint8_t *dst,size_t cap,int upper)
{
    size_t n=pdos_fold((const uint8_t *)src,strlen(src),dst,cap),i;
    if(upper) for(i=0;i<n;i++) if(dst[i]>='a' && dst[i]<='z') dst[i]-=32;
}
static void label(const PamigaAssets *assets,int id,uint8_t *dst,size_t cap,int upper)
{
    uint32_t n,i;const uint8_t *s=pamiga_assets_string(assets,113,0x918u+30u*(unsigned)id,&n);
    if(s==NULL){dst[0]=0;return;} if(n>=cap)n=(uint32_t)cap-1;
    memcpy(dst,s,n);dst[n]=0;
    if(upper)for(i=0;i<n;i++)if(dst[i]>='a'&&dst[i]<='z')dst[i]-=32;
}
static int wonder(const PmapSrc *map,int owner,int id,int *ok)
{
    int civ,city,advance=word(PA_g_wonderObsoleteAdvance+2u*(unsigned)id,ok);
    city=word(PA_g_wonderCities+2u*(unsigned)id,ok);
    if(city<0 || city>=128) return 0;
    if(map->city(map,city)[11]!=owner) return 0;
    for(civ=1;civ<8;civ++) {
        if(advance==-1) return 0;
        if(advance>=0 && advance<71 &&
           ((unsigned)word(PA_g_civKnownAdvances+10u*(unsigned)civ+2u*(unsigned)(advance/16),ok)&(1u<<(advance%16)))) return 0;
    }
    return 1;
}
static int snapshot(PamigaCity *c,const PmapSrc *map)
{
    PamigaCityView *v=&c->view;
    uint8_t record[28],scratch[54],raw[33];
    int ok=1,i,k,gov,rules,settlers,women,deb8=0,support=0;
    uint32_t buildings;
    if(map->human<0 || map->human>7)return 0;
    if(!read(PA_g_cities+28u*(unsigned)g.index,record,sizeof record) ||
       !read(PA_g_unhappyOverflow,scratch,sizeof scratch)) return 0;
    if(le16(scratch+4)!=g.index || record[6]==255 || record[7]==0 || record[7]>127 || record[11]>7) return 0;
    memset(v,0,sizeof *v);v->city=g.index;v->owner=record[11];v->human=map->human;
    v->cx=record[4];v->cy=record[5];v->population=record[7];
    if(v->cx>=80 || v->cy>=50) return 0;
    buildings=le32(record);v->worked=le32(record+16);v->specialists=(int)(v->worked>>26);
    if(v->specialists>v->population) return 0;
    v->specialist_types=(uint16_t)le16(record+20);
    v->food=le16(record+12);v->shields=le16(record+14);v->production=(int8_t)record[9];
    v->happy=le16(scratch+48);v->unhappy=le16(scratch+50);v->overflow=le16(scratch);
    v->food_yield=le16(scratch+40);v->shield_yield=le16(scratch+42);v->trade_yield=le16(scratch+44);
    v->luxury=le16(scratch+46);v->tax=le16(scratch+36);v->science=le16(scratch+52);
    v->support=le16(scratch+32);v->corruption=le16(scratch+34);settlers=le16(scratch+30);
    gov=word(PA_g_government+2u*(unsigned)v->owner,&ok);rules=word(PA_g_gameRuleFlags,&ok);
    v->consumption=2*v->population+(gov>1?2:1)*settlers;
    v->panel=word(PA_g_cityInfoPanelMode,&ok);v->granary=(buildings&4)!=0;v->automatic=(record[6]&16)!=0;
    if(v->panel<0 || v->panel>2 || (v->panel==1 && g.happy_mask!=31)) return 0;
    memcpy(v->happiness,g.happiness,sizeof v->happiness);v->buildings_mask=buildings;
    if(v->panel==1)for(i=0;i<5;i++) {
        if(v->happiness[i][0]<0 || v->happiness[i][1]<0 || v->happiness[i][2]<0 ||
           v->happiness[i][0]+v->happiness[i][1]+v->specialists>v->population)return 0;
    }
    v->sold=(record[6]&128)!=0;
    if(v->happy<0 || v->unhappy<0 || v->happy+v->unhappy+v->specialists>v->population ||
       v->food_yield<0 || v->shield_yield<0 || v->trade_yield<0 || v->consumption<0 ||
       v->luxury<0 || v->tax<0 || v->science<0 || v->corruption<0 || v->support<0 ||
       v->food_yield>999 || v->shield_yield>999 || v->trade_yield>999 || v->consumption>999 ||
       v->luxury>999 || v->tax>999 || v->science>999 || v->corruption>999 || v->support>999 ||
       v->shields<0 || v->shields>2000 || gov<0 || gov>5) return 0;
    raw[32]=0;if(!read(PA_g_cityNames+32u*record[22],raw,32)) return 0;
    {
        uint8_t name[80];int pop=v->population*(v->population+1)/2;
        fold((const char *)raw,name,sizeof name,1);
        if(pop>=100) (void)snprintf((char *)v->title,sizeof v->title,"%s (Pop:%d,%02d0,000)",(char *)name,pop/100,pop%100);
        else (void)snprintf((char *)v->title,sizeof v->title,"%s (Pop:%d0,000)",(char *)name,pop);
    }
    v->multiplier=10;
    if(v->owner!=v->human) {
        int diff=word(PA_g_difficultyLevel,&ok),year=word(PA_g_gameYear,&ok),rank=word(PA_g_civRank+2u*(unsigned)v->human,&ok);
        v->multiplier=16-2*diff;if(year>=0 && rank==7 && diff>1)v->multiplier-=2;
        if(v->multiplier<1)v->multiplier=1;
    }
    if(v->production>=0 && v->production<28) v->cost=le16(map->unit_types+22*v->production+12);
    else if(v->production<0 && v->production>=-45) {
        v->cost=word(PA_g_improvementTypes+6u*(unsigned)-v->production,&ok);
        label(c->art.assets,-v->production,v->production_name,sizeof v->production_name,0);
    } else return 0;
    if(v->cost<0 || v->cost>999 || v->multiplier>80) return 0;
    for(k=0;k<21;k++) {
        v->dx[k]=(int16_t)word(PA_g_cityRadiusDX+2u*(unsigned)k,&ok);
        v->dy[k]=(int16_t)word(PA_g_cityRadiusDY+2u*(unsigned)k,&ok);
        if(v->dx[k]<-2||v->dx[k]>2||v->dy[k]<-2||v->dy[k]>2) return 0;
        {
            int x=wrap(v->cx+v->dx[k]),y=v->cy+v->dy[k];
            v->visible[k]=(uint8_t)(y>=0 && y<50 && (map->reveal || (map->vis(map,x*50+y)&(1u<<v->human))));
        }
        if((v->worked&(1u<<k)) && g.yield_mask[k]!=7) return 0;
        memcpy(v->yields[k],g.yields[k],sizeof v->yields[k]);
    }
    for(i=0;i<128;i++) {
        uint8_t other[28];uint32_t worked;
        memcpy(other,map->city(map,i),28);if(i==g.index||other[6]==255)continue;
        worked=le32(other+16);
        for(k=0;k<21;k++) if(k==20 || (worked&(1u<<k))) {
            int dx=wrap(other[4]+v->dx[k]-v->cx+40)-40,dy=other[5]+v->dy[k]-v->cy;
            if(dx>=-2&&dx<=2&&dy>=-2&&dy<=2) v->blocked[dx+2][dy+2]=1;
        }
    }
    v->blocked[2][2]=0;
    v->capital_x=word(PA_g_capitalX+2u*(unsigned)v->human,&ok);
    for(i=0;i<3;i++)v->route_x[i]=v->route_y[i]=-1;
    for(i=1;i<22;i++) if(word(PA_g_wonderCities+2u*(unsigned)i,&ok)==g.index) {
        PamigaCityBuilding *b=&v->buildings[v->building_count++];
        b->id=(uint8_t)(i+24);b->wonder=1;label(c->art.assets,b->id,b->name,sizeof b->name,1);
    }
    for(i=0;i<24;i++) if(buildings&(1u<<i)) {
        PamigaCityBuilding *b=&v->buildings[v->building_count++];
        b->id=(uint8_t)(i+1);label(c->art.assets,b->id,b->name,sizeof b->name,1);
    }
    v->building_start=g.page<v->building_count?g.page:0;
    for(i=0;i<2;i++) if(record[26+i]!=255)deb8++;
    if(deb8>v->population)support=deb8-v->population;
    women=wonder(map,v->owner,16,&ok);
    if(buildings&0x2000u)v->happy_buildings[v->happy_building_count++]=14;
    if((buildings&0x400u) && ((unsigned)word(PA_g_civKnownAdvances+10u*(unsigned)v->owner+2u,&ok)&(1u<<13)))
        v->happy_buildings[v->happy_building_count++]=11;
    if(buildings&8u)v->happy_buildings[v->happy_building_count++]=4;
    if(gov<4) {
        int civ=-1,first=mw_unit_at(map,v->cx,v->cy,&civ),unit=first,visits=0;
        while(civ==v->owner && unit>=0 && unit<128 && ++visits<32) {
            uint8_t u[12];memcpy(u,map->unit(map,civ,unit),12);
            if(u[3]<28 && le16(map->unit_types+22*u[3]+8)!=0 && v->happy_unit_count<3)
                v->happy_units[v->happy_unit_count++]=u[3];
            unit=(int8_t)u[10];if(unit==first)break;
        }
    } else v->happy_military_unhappy=((women?0:1)+(gov==5))*le16(scratch+2);
    if(v->happy_military_unhappy<0 || v->happy_military_unhappy>256)return 0;
    for(i=0;i<128;i++) {
        uint8_t u[12];int type;
        memcpy(u,map->unit(map,v->owner,i),12);type=u[3];if(type>=28)continue;
        if(u[11]==g.index) {
            PamigaCityUnit *dst=&v->supported[v->supported_count++];memcpy(dst->record,u,12);
            if(type<26) {
                deb8++;if(deb8>v->population || (gov>1 && (rules&2)))support++;
                dst->shields=(uint8_t)(support!=0);
                if(type==0)dst->food=(uint8_t)(gov>=2?2:1);
                else if(gov>=4 && le16(map->unit_types+22*type+8)!=0 &&
                        (le16(map->unit_types+22*type+2)==1 || u[1]!=v->cx || u[2]!=v->cy))
                    dst->unhappy=(uint8_t)((women?0:1)+(gov==5));
            }
        }
        if(u[1]==v->cx && u[2]==v->cy && v->present_count<18) {
            PamigaCityUnit *dst=&v->present[v->present_count++];memcpy(dst->record,u,12);
            if(u[11]<128) {
                uint8_t home[28];memcpy(home,map->city(map,u[11]),28);
                fold(map->name(map,home[22]),dst->home,sizeof dst->home,0);
                if(strlen((char *)dst->home)>=3){dst->home[3]='.';dst->home[4]=0;}
            } else memcpy(dst->home,"NONE",5);
        }
    }
    for(i=0;i<3;i++) if(record[23+i]<128) {
        uint8_t dest[28],name[80];int trade;
        memcpy(dest,map->city(map,record[23+i]),28);fold(map->name(map,dest[22]),name,sizeof name,0);
        trade=((int8_t)record[10]+(int8_t)dest[10]+4)/(dest[11]==v->owner?16:8);
        v->route_x[i]=dest[4];v->route_y[i]=dest[5];
        (void)snprintf((char *)v->routes[i],sizeof v->routes[i],"%s:+%d} ",(char *)name,trade);
    }
    if(le16(scratch+22)!=0) v->pollution=v->shield_yield/le16(scratch+22)-20+(le16(scratch+14)*v->population)/4;
    if(v->production<0 && v->production>=-21 && (buildings&(1u<<(-v->production-1))))v->must_change=1;
    if(v->production>=-24 && v->production<-21 &&
       ((word(PA_g_spaceshipFlags,&ok)>>v->owner)&1))v->must_change=1;
    if(v->production<-24 && word(PA_g_wonderCities+2u*(unsigned)(-v->production-24),&ok)!=-1)v->must_change=1;
    if(v->production>=0 && word(PA_g_civUnitCount+2u*(unsigned)v->owner,&ok)>=127)v->must_change=1;
    return ok;
}
#endif
void pamiga_city_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    if(g.active && g.opening && e->type==OBS_DLG_CREATE && e->u.create.tmpl==148)g.window=e->hwnd;
    if(e->type==OBS_WND_DESTROY && e->hwnd && e->hwnd==g.window) {g.window=0;g.ready=0;g.sale_slot=-1;}
#else
    (void)e;
#endif
}
void pamiga_city_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if(p->id==OBS_P_ProcessCity) {
        if(p->phase==OBS_ENTER) {
            if(g.active) {g.nested++;g.ready=0;}
            else if(arg(p,1)==1) {
                int index=arg(p,0),mouse=g.mouse;uint8_t held[256];memcpy(held,g.keys,sizeof held);
                pamiga_city_reset();memcpy(g.keys,held,sizeof held);g.mouse=mouse;
                if(index>=0 && index<128){g.active=g.opening=1;g.index=index;}
            }
        } else if(g.active) {
            OBS_AT_EXIT(OBS_P_ProcessCity);
            if(g.nested)g.nested--;else {g.active=0;g.ready=0;g.window=0;g.sale_slot=-1;}
        }
    }
    if(!g.active)return;
    if(p->id==OBS_P_NormalizeCityHappiness && p->phase==OBS_EXIT && arg(p,0)==g.index) {
        static const uint32_t sites[5]={0x1030381au,0x1030386eu,0x10303ad6u,0x10303da3u,0x10303ec0u};
        int i,ok=1;OBS_AT_EXIT(OBS_P_NormalizeCityHappiness);
        for(i=0;i<5;i++)if(p->ra==sites[i]) {
            if(i==0)g.happy_mask=0;
            g.happiness[i][0]=(int16_t)word(PA_g_cityHappyCount,&ok);
            g.happiness[i][1]=(int16_t)word(PA_g_cityUnhappyCount,&ok);
            g.happiness[i][2]=(int16_t)word(PA_g_unhappyOverflow,&ok);
            if(ok)g.happy_mask|=1u<<i;
        }
    } else if(p->id==OBS_P_DrawCityImprovementList && p->phase==OBS_EXIT && arg(p,0)==g.index) {
        int i,ok=1;uint32_t slots=arglong(p,5);OBS_AT_EXIT(OBS_P_DrawCityImprovementList);
        g.list_scroll=word(arglong(p,1),&ok);g.list_count=word(arglong(p,3),&ok);
        g.list_valid=0;
        if(g.list_count>=0 && g.list_count<=45 && g.list_scroll>=0 && g.list_scroll<=g.list_count) {
            for(i=0;i<g.list_count;i++)g.list_slots[i]=word((slots&0xffff0000u)|((slots+2u*(unsigned)i)&65535u),&ok);
            g.list_valid=ok;
        }
        g.list_generation++;
    }
    if(p->id==OBS_P_AddWorkedSquareYields) {
        if(p->phase==OBS_ENTER) {
            int k=arg(p,1);g.capture=-1;
            if(arg(p,0)==g.index && arg(p,2)==1 && k>=0 && k<21){g.capture=k;g.yield_mask[k]=0;}
        } else {OBS_AT_EXIT(OBS_P_AddWorkedSquareYields);g.capture=-1;}
    } else if(p->id==OBS_P_GetSquareYield && p->phase==OBS_EXIT && g.capture>=0) {
        int t=arg(p,2),value=(int16_t)w16q_ret_ax();
        OBS_AT_EXIT(OBS_P_GetSquareYield);
        if(t>=0 && t<3 && value>=0 && value<=99){g.yields[g.capture][t]=(int16_t)value;g.yield_mask[g.capture]|=(uint8_t)(1u<<t);}
    } else if(p->id==OBS_P_GR_DialogOpen && p->phase==OBS_EXIT && p->ra==0x103000f8u)g.opening=0;
    else if(p->id==OBS_P_CopyPortToWindow && p->phase==OBS_EXIT && arglong(p,0)==PA_g_cityScreenPort) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        /* Other copies repaint retained core pixels after scratch totals have
         * been restored. Only this complete draw owns a fresh city snapshot. */
        if(p->ra==0x1030571au && g.nested==0 && g_instance!=NULL) {
            const PmapSrc *map=pmap_src_live();
            g.ready=snapshot(g_instance,map);
#ifdef CIV_ATARI_ST
            g.change_start=p->t_us;
#endif
            if(g.ready)pamiga_city_draw(&g_instance->base,&g_instance->art,map,&g_instance->view);
            g.generation++;
        }
    }
#else
    (void)p;
#endif
}
int pamiga_city_draw_current(PamigaCity *c,uint64_t now)
{
#if CIV_OBSERVER
    W16qWnd w;uint64_t phase,sub_phase,change_phase;
    if(!g.active||!g.ready||!g.window||w16q_active()!=g.window||
       !w16q_wnd(g.window,&w)||!w.shown||!w.enabled) return 0;
#ifdef CIV_ATARI_ST
    /* CityEcon26690/266c0 and selectors26ed2/2712a/272f6 alter the
     * first half-cycle, then wait10PALticks. Anchor to this city draw. */
    sub_phase=((((now>=g.cursor_start?now-g.cursor_start:0u)/200000u)&1u)^1u);
    change_phase=(((now>=g.change_start?now-g.change_start:0u)/200000u)&1u)^1u;
#else
    sub_phase=((now-g.cursor_start)/200000u)&1u;
    change_phase=(now/220000u)&1u;
#endif
    phase=(g.sub?sub_phase:0u)|(c->view.must_change?(change_phase<<1):0u);
    if(g.phase!=phase){g.phase=phase;g.generation++;}
    if(c->generation!=g.generation) {
        pamiga_canvas_palette(&c->canvas,c->base.rgb);
        pamiga_canvas_copy(&c->canvas,&c->base,0,0,320,200,0,0);
        if(c->view.must_change && change_phase)pamiga_canvas_recolour(&c->canvas,231,106,32,8,9,14);
        if(g.sub && sub_phase) {
            int x=0,y=0,width=0,height=0;
            if(g.sub=='a') {x=100+18*(g.cursor%6);y=116+16*(g.cursor/6);width=height=16;}
            if(g.sub=='s') {x=252;y=3+6*(g.cursor-c->view.building_start);width=56;height=7;}
            if(g.sub=='p') {x=128+16*(g.cursor%5);y=24+16*(g.cursor/5);width=height=16;}
            if(g.sub=='a')pamiga_canvas_image(&c->canvas,c->art.background,208,100,16,16,(int16_t)x,(int16_t)y,PAMIGA_BLIT_OPAQUE);
            else if(g.sub=='s')pamiga_canvas_recolour(&c->canvas,(int16_t)x,(int16_t)y,(int16_t)width,(int16_t)height,1,9);
            else {
                pamiga_canvas_fill(&c->canvas,(int16_t)x,(int16_t)y,16,1,15);
                pamiga_canvas_fill(&c->canvas,(int16_t)x,(int16_t)(y+15),16,1,15);
                pamiga_canvas_fill(&c->canvas,(int16_t)x,(int16_t)y,1,16,15);
                pamiga_canvas_fill(&c->canvas,(int16_t)(x+15),(int16_t)y,1,16,15);
            }
        }
        c->generation=g.generation;
    }
    return 1;
#else
    (void)c;(void)now;return 0;
#endif
}
int pamiga_city_owned(const HostEvent *e)
{
    return ((e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_KEYUP) && g.keys[e->vk&255u]) ||
           (g.mouse && (e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
int pamiga_city_pointer_hidden(void) { return g.sub!=0; }
int pamiga_city_filter(PamigaCity *c,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    PamigaCityView *v=&c->view;
    int ch=0,x=e->x,y=e->y,px=-1,py=-1,pressed=0;
    if(max<1)return 0;
    if(e->type==HOST_EV_KEYUP && g.keys[e->vk&255u]){g.keys[e->vk&255u]=0;return 0;}
    if(e->type==HOST_EV_LBUTTONUP){g.mouse&=~1;return 0;}
    if(e->type==HOST_EV_RBUTTONUP){g.mouse&=~2;return 0;}
    if(e->type==HOST_EV_QUIT){out[0]=*e;out[0].frame=0;return 1;}
    if(e->frame!=PI_FRAME_AMIGA || !g.active || !g.ready || w16q_active()!=g.window)return 0;
    if(g.sale_slot>=0){
        if(e->type==HOST_EV_KEYDOWN)g.keys[e->vk&255u]=1;
        else if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN)g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;
        return 0;
    }
    if(e->type==HOST_EV_KEYDOWN) {
        unsigned vk=e->vk&255u;if(g.keys[vk])return 0;g.keys[vk]=1;
        if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;
        ch=(e->ch&0x8000u)?e->ch&255u:vk==27?27:vk==13?13:0;
        if(g.sub) {
            int step=g.sub=='a'?6:g.sub=='p'?5:1,limit=g.sub=='a'?v->present_count:g.sub=='p'?25:v->building_count;
            int first=0;
            if(g.sub=='s') {
                first=v->building_start;
                if(limit>first+14)limit=first+14;
                while(first<limit && v->buildings[first].wonder)first++;
                if(first==limit){g.sub=0;g.generation++;return 0;}
            }
            if(ch==27){g.sub=0;g.generation++;return 0;}
            if(g.sub=='p' && ch!=13 && ch!=' ') {
                int dx=g.cursor%5-2,dy=g.cursor/5-2,k;
                if(vk==37||vk==36||vk==35)dx--;
                if(vk==39||vk==33||vk==34)dx++;
                if(vk==38||vk==36||vk==33)dy--;
                if(vk==40||vk==35||vk==34)dy++;
                for(k=0;k<21;k++)if(v->dx[k]==dx&&v->dy[k]==dy&&v->visible[k])break;
                if(k<21){g.cursor=(dy+2)*5+dx+2;g.generation++;}
                return 0;
            }
            if(vk==37)g.cursor--;else if(vk==39)g.cursor++;
            else if(vk==38)g.cursor-=step;else if(vk==40)g.cursor+=step;
            else if(ch!=13 && ch!=' ')return 0;
            if(g.cursor<first)g.cursor=first;if(g.cursor>=limit)g.cursor=limit>0?limit-1:0;
            g.generation++;
            if(ch!=13 && ch!=' ')return 0;
            if(g.sub=='a'){x=100+18*(g.cursor%6);y=116+16*(g.cursor/6);}
            if(g.sub=='p'){x=128+16*(g.cursor%5);y=24+16*(g.cursor/5);}
            if(g.sub=='s'){x=309;y=3+6*(g.cursor-v->building_start);}
            pressed=1;ch=0;
        }
    } else if(e->type==HOST_EV_LBUTTONDOWN || e->type==HOST_EV_RBUTTONDOWN) {
        int right=e->type==HOST_EV_RBUTTONDOWN;g.mouse|=right?2:1;
        if(g.sub)return 0;
        if(right)ch=x>=230&&x<270&&y>=106&&y<=116?'A':27;
        else pressed=1;
    } else return 0;
    if(v->owner!=v->human)ch=27;
    else if(pressed) {
        if(y>=106 && y<=116) {
            if(x>=296)ch='b';else if(x>=230 && x<270)ch='c';
            else if(x>=96 && x<224)ch="ihmv"[(x-96)/32];
        }
        if(!ch && x>=231&&x<270&&y>190)ch='r';
        if(!ch && x>=288&&y>88&&y<96)ch='M';
        if(!ch && x>=300 && y<94) {
            int row=(y-2)/6+v->building_start,i;
            if(v->sold || row<0 || row>=v->building_count || v->buildings[row].wonder)return 0;
            for(i=0;g.list_valid && i<g.list_count;i++)if(g.list_slots[i]==v->buildings[row].id-1)break;
            if(!g.list_valid || i>=g.list_count)return 0;
            if(i<g.list_scroll || i>=g.list_scroll+12){
                g.sale_slot=v->buildings[row].id-1;g.sale_window=g.window;g.sale_wait=0;
                g.sale_expires=pamiga_now_us()+5000000u;return 0;
            }
            px=260;py=(15*(i-g.list_scroll)+7)/2;
        } else if(!ch && x<200&&y<20) {
            int pitch=v->population>0?192/v->population:7,ordinal;
            if(pitch>7)pitch=7;
            ordinal=pitch>0?(x-16)/pitch-(v->population-v->specialists):-1;
            if(v->population<5){px=10;py=10;}
            else ch=ordinal>=0&&ordinal<v->specialists&&ordinal<9?'1'+ordinal:'#';
        } else if(!ch && v->panel==0 && x>=100 && x<208 && y>=116 && y<164) {
            int n=((y-116)/16)*6+(x-100)/18;
            if(n<v->present_count){px=168+45*(n%6)/2;py=116+20*(n/6);}
        } else if(!ch && x>=128&&x<208&&y>=24&&y<104) {
            int dx=x/16-10,dy=(y-24)/16-2,i;
            for(i=0;i<20;i++)if(v->dx[i]==dx && v->dy[i]==dy)break;
            if(i<20 && v->visible[i]){px=140+15*(dx+2);py=34+15*(dy+2);}else ch='#';
        } else if(!ch && px<0)ch=27;
    }
    if(ch=='a'||ch=='s'||ch=='p') {
        if((ch=='a' && (v->panel!=0||!v->present_count))||(ch=='s' && v->sold))return 0;
        g.sub=ch;g.cursor=ch=='p'?12:ch=='s'?v->building_start:0;
        if(ch=='a') {
            int i;for(i=0;i<v->present_count;i++)if(v->present[i].record[0]&0xcf)break;
            if(i<v->present_count)g.cursor=i;
        }
        if(ch=='s')while(g.cursor<v->building_count && v->buildings[g.cursor].wonder)g.cursor++;
        if(ch=='s' && (g.cursor>=v->building_count || g.cursor>=v->building_start+14)){g.sub=0;return 0;}
        g.cursor_start=pamiga_now_us();g.generation++;return 0;
    }
    if(ch=='M') {
        g.page=v->building_start+14;if(g.page>=v->building_count)g.page=0;
        v->building_start=g.page;pamiga_city_draw_improvements(&c->base,&c->art,v);
        g.generation++;return 0;
    }
    if(ch=='A')ch='a';
    if(ch && ch!='a' && ch!='b' && ch!='c' && ch!='i' && ch!='h' && ch!='m' && ch!='v' && ch!='r' && ch!='#' &&
       !(ch>='1'&&ch<='9') && ch!=13 && ch!=27 && ch!='e' && ch!='q')ch=27;
    if(ch) {
        memset(out,0,sizeof *out);out[0].type=HOST_EV_CHAR;out[0].ch=(uint16_t)(0x8000u|(unsigned)ch);return 1;
    }
    if(px>=0 && py>=0 && max>=3) {
        int n=city_point(px,py,out,max);if(n&&g.sub=='s'){g.sub=0;g.generation++;}return n;
    }
    return 0;
#else
    (void)c;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_city_release(HostEvent *out,int max)
{
#if CIV_OBSERVER
    W16qWnd w;int i,n;
    if(g.sale_slot<0)return 0;
    if(!g.active||!g.ready||g.nested||!g.list_valid||g.sale_window!=g.window||
       present_profile_visible()!=PRESENT_PROFILE_AMIGA||pamiga_view()!=PAMIGA_VIEW_CITY||
       w16q_active()!=g.window||!w16q_wnd(g.window,&w)||!w.shown||!w.enabled||pamiga_now_us()>=g.sale_expires){
        g.sale_slot=-1;return 0;
    }
    if(g.sale_wait&&g.list_generation==g.sale_generation)return 0;
    for(i=0;i<g.list_count;i++)if(g.list_slots[i]==g.sale_slot)break;
    if(i==g.list_count){g.sale_slot=-1;return 0;}
    if(i<g.list_scroll||i>=g.list_scroll+12){
        n=scroll_click(i<g.list_scroll?151u:152u,out,max);
        if(n){g.sale_wait=1;g.sale_generation=g.list_generation;}return n;
    }
    n=city_point(260,(15*(i-g.list_scroll)+7)/2,out,max);
    if(n){g.sale_slot=-1;if(g.sub=='s'){g.sub=0;g.generation++;}}return n;
#else
    (void)out;(void)max;return 0;
#endif
}
