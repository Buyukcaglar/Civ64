#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "pamiga_city_draw.h"
#include "vm.h"                                /* CIV_OBSERVER */

#if CIV_OBSERVER                               /* drawn only from observer-fed pamiga_city.c */

static int clamp(int value, int lo, int hi) { return value < lo ? lo : value > hi ? hi : value; }
static void fill(PamigaCanvas *c, int x, int y, int w, int h, int pen)
{
    pamiga_canvas_fill(c, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (uint8_t)pen);
}
static void outline(PamigaCanvas *c, int l, int t, int r, int b, int pen)
{
    fill(c,l,t,r-l+1,1,pen); fill(c,l,b,r-l+1,1,pen);
    fill(c,l,t,1,b-t+1,pen); fill(c,r,t,1,b-t+1,pen);
}
static void image(PamigaCanvas *c, const AmigaImage *a, int sx, int sy, int w, int h, int x, int y, unsigned mask)
{
    pamiga_canvas_image(c,a,(int16_t)sx,(int16_t)sy,(int16_t)w,(int16_t)h,(int16_t)x,(int16_t)y,mask);
}
/* Native44a64: each panel starts at the source texture's own origin. */
static void texture(PamigaCanvas *c, const PamigaMapArt *a, int x, int y, int w, int h)
{
    int ix, iy;
    for (iy=0; iy<h; iy+=16) for (ix=0; ix<w; ix+=16)
        image(c,a->background,208,100,w-ix<16?w-ix:16,h-iy<16?h-iy:16,x+ix,y+iy,PAMIGA_BLIT_OPAQUE);
}
static void panel(PamigaCanvas *c, const PamigaMapArt *a, int l, int t, int r, int b)
{
    texture(c,a,l,t,r-l,b-t); outline(c,l,t,r,b,1);
}
static void text(PamigaCanvas *c, const AmigaFont *font, const uint8_t *s, int x, int y, int pen, int centre, int width)
{
    uint32_t n=(uint32_t)strlen((const char *)s);
    while (n && width>0 && pamiga_text_width(font,s,n)>width) n--;
    if (centre) x-=pamiga_text_width(font,s,n)/2;
    pamiga_canvas_text(c,font,(int16_t)x,(int16_t)y,s,n,(uint8_t)pen,0,0);
}
static void button(PamigaCanvas *c, const AmigaFont *f, int l, int t, int r, int b, const char *label, int pen)
{
    int top=pen<8?pen+8:7, bottom=pen>=8?pen-8:8;
    fill(c,l,t,r-l,b-t,pen);
    fill(c,l,t,r-l+1,1,top); fill(c,l,t,1,b-t+1,top);
    fill(c,l,b,r-l+1,1,bottom); fill(c,r,t,1,b-t+1,bottom);
    text(c,f,(const uint8_t *)label,(l+r)/2+1,(t+b)/2-2,pen^8,1,0);
}
static void icon(PamigaCanvas *c, const PamigaMapArt *a, int id, int x, int y)
{
    int j=id-8;
    if (j>=0 && j<8) image(c,a->sprites,129+8*(j&3),33+8*(j>>2),7,7,x,y,PAMIGA_BLIT_ZERO);
}
static void raw_unit(PamigaCanvas *c, const PamigaMapArt *a, const PmapSrc *map, int owner, int type, int x, int y)
{
    uint8_t record[12]={0};
    record[3]=(uint8_t)type; record[6]=record[10]=0xff;
    pamiga_map_unit_record(a,c,map,owner,record,(int16_t)x,(int16_t)y);
}
static void building(PamigaCanvas *c, const PamigaMapArt *a, int id, int x, int y)
{
    int j=id-1;
    if (id<1 || id>46 || (id>=22 && id<=24)) return;
    if (j>=24) j-=3;
    image(c,a->background,j<40?161+19*(j/5):161+19*(j&1),j<40?50+10*(j%5):100,
          18,10,x,y,PAMIGA_BLIT_OPAQUE);
}
static void people(PamigaCanvas *c, const PamigaMapArt *a, const PamigaCityView *v,
                   int x,int y,int width,int happy,int unhappy,int overflow)
{
    int pitch=v->population>0?clamp(width/v->population,0,7):7;
    int i, group, count[4];
    count[0]=happy; count[1]=v->population-v->specialists-happy-unhappy;
    count[2]=unhappy; count[3]=v->specialists;
    for (group=0; group<4; group++) {
        for (i=0; i<count[group]; i++) {
            int index=group<3?2*group+(i&1):5+(i>=8?1:(v->specialist_types>>(2*i))&3);
            image(c,a->sprites,8*index,128,8,16,x,y,PAMIGA_BLIT_ZERO);
            if (group==2 && i<overflow) pamiga_canvas_recolour(c,(int16_t)x,(int16_t)y,12,14,5,12);
            x+=pitch;
        }
        if (group==1 && count[group]>0) x+=2;
        if (group==2) x+=4;
    }
}
static void world_marker(PamigaCanvas *c,const PamigaCityView *v,int x,int y,int pen)
{
    int u=(x-v->capital_x+120)%80;
    if(x<0||x>=80||y<0||y>=50)return;
    fill(c,101+3*u/2,118+3*y/2,2,2,pen);
}
static void world(PamigaCanvas *c,const PmapSrc *map,const PamigaCityView *v)
{
    static const int dx[4]={0,2,0,1},dy[4]={-1,0,1,2};
    int u,y,i;
    fill(c,101,117,120,75,0);
    for(u=0;u<80;u++)for(y=0;y<50;y++) {
        int x=(u+v->capital_x+40)%80,k=2*(y&1)+(u&1);
        if(map->reveal || (map->vis(map,x*50+y)&(1u<<v->human)))
            fill(c,101+3*(u/2)+dx[k],118+3*(y/2)+dy[k],2,2,mw_terrain(map,x,y)==10?1:2);
    }
    outline(c,100,117,221,192,9);
    for(i=0;i<v->supported_count;i++)world_marker(c,v,v->supported[i].record[1],v->supported[i].record[2],7);
    for(i=0;i<3;i++)world_marker(c,v,v->route_x[i],v->route_y[i],10);
    world_marker(c,v,v->cx,v->cy,15);
}
static void happiness(PamigaCanvas *c,const PamigaMapArt *a,const AmigaFont *f,const PmapSrc *map,const PamigaCityView *v)
{
    int i,y=116;
    for(i=0;i<5;i++) {
        const int16_t *s=v->happiness[i];
        if(i==1 && s[0]==0)continue;
        if(i==2 && !(v->buildings_mask&0x2408u))continue;
        if(i==4 && s[0]-s[1]==v->happiness[3][0]-v->happiness[3][1])continue;
        if(i==2) {
            int j;for(j=0;j<v->happy_building_count;j++)building(c,a,v->happy_buildings[j],208-16*j,y);
        }
        if(i==3) {
            int j;
            for(j=0;j<v->happy_unit_count;j++)raw_unit(c,a,map,v->owner,v->happy_units[j],208-2*j,y-1);
            for(j=0;j<v->happy_military_unhappy;j++)icon(c,a,13,208-2*j,y+4);
        }
        people(c,a,v,100,y,92,s[0],s[1],s[2]);
        if(i==1)icon(c,a,14,208,y+4);
        if(i==4)text(c,f,(const uint8_t *)"WONDERS",190,y+5,15,0,0);
        fill(c,100,y+14,123,1,1);y+=16;
    }
}
static void map_panel(PamigaCanvas *c, const PamigaMapArt *a, const PmapSrc *map, const PamigaCityView *v)
{
    int k,t;
    panel(c,a,127,23,208,104);
    for (k=0; k<21; k++) {
        int x=160+16*v->dx[k], y=56+16*v->dy[k], wx=(v->cx+v->dx[k]+80)%80, wy=v->cy+v->dy[k];
        int occupied, civ=-1, unit;
        if (wy<0 || wy>=50 || (v->owner==v->human && !map->reveal &&
            !(map->vis(map,wx*50+wy)&(1u<<v->owner)))) continue;
        pamiga_map_tile(a,c,map,wx,wy,(int16_t)x,(int16_t)y);
        unit=mw_unit_at(map,wx,wy,&civ); occupied=unit>=0 && civ!=v->owner;
        if (occupied) pamiga_map_unit(a,c,map,civ,unit,(int16_t)x,(int16_t)y);
        else if (v->blocked[v->dx[k]+2][v->dy[k]+2]) outline(c,x,y,x+15,y+15,12);
        if ((v->worked&(1u<<k))!=0) {
            int sum=v->yields[k][0]+v->yields[k][1]+v->yields[k][2], dx=0,dy=0;
            int step=sum<=4?8:sum<=6?5:3;
            pamiga_map_tile(a,c,map,wx,wy,(int16_t)x,(int16_t)y);
            for (t=0;t<3;t++) {
                int n;
                for(n=0;n<v->yields[k][t];n++) {
                    icon(c,a,8+t,x+dx+1,y+dy+1);
                    if(dx>=8) { dx=0;dy+=8; } else dx+=step;
                }
            }
            if(sum==0) icon(c,a,13,x+5,y+5);
        }
    }
}
static void resources(PamigaCanvas *c, const PamigaMapArt *a, const AmigaFont *f, const PamigaCityView *v)
{
    int totals[3]={v->food_yield,v->shield_yield,v->trade_yield},r,i,xx;
    int pitch=clamp(224/(v->luxury+v->science+v->tax+v->corruption+2),1,16);
    panel(c,a,2,23,124,65); fill(c,2,23,122,9,1);
    text(c,f,(const uint8_t *)"City Resources",8,25,15,0,0);
    for(r=0;r<3;r++) {
        int largest=r==0 && totals[0]<v->consumption?v->consumption:totals[r];
        int d=clamp(116/(largest+1),1,8),x=4;
        for(i=0;i<totals[r];i++) {
            if((r==0 && i==v->consumption)||(r==1 && v->support && i==v->support)) x+=4;
            if(r==2 && i==totals[2]-v->corruption) x+=2;
            icon(c,a,8+r,x,33+8*r); x+=d;
        }
    }
    xx=8;
    for(i=0;i<v->luxury;i++,xx+=pitch) icon(c,a,14,xx/2,57);
    if(v->luxury) xx+=8;
    for(i=0;i<v->tax;i++,xx+=pitch) icon(c,a,11,xx/2,57);
    if(v->tax) xx+=8;
    for(i=0;i<v->science;i++,xx+=pitch) icon(c,a,12,xx/2,57);
    if(v->consumption>totals[0]) {
        int d=clamp(116/(v->consumption+1),1,8);
        for(i=totals[0];i<v->consumption;i++) icon(c,a,8,i*d+8,33);
        pamiga_canvas_recolour(c,(int16_t)(d*totals[0]+8),33,(int16_t)((v->consumption-totals[0])*d+4),8,15,0);
    }
    if(v->support>totals[1]) {
        int d=clamp(116/(totals[1]+1),1,8);
        for(i=totals[1];i<v->support;i++) icon(c,a,9,i*d+8,41);
        pamiga_canvas_recolour(c,(int16_t)(d*totals[1]+8),41,(int16_t)((v->support-totals[1])*d),8,15,0);
    }
    if(v->corruption) {
        int d=clamp(116/(totals[2]+1),1,8);
        pamiga_canvas_recolour(c,(int16_t)((totals[2]-v->corruption)*d+6),49,(int16_t)(d*v->corruption+2),8,15,0);
    }
}
static void stores(PamigaCanvas *c, const PamigaMapArt *a, const AmigaFont *f, const PmapSrc *map, const PamigaCityView *v)
{
    int m=v->multiplier, pitch=clamp(80/v->population,1,8), dy=80/m,i;
    int k=clamp((v->cost-1)/10+1,(v->shields-1)/100+1,99), d=80/m;
    int w=m*d+(k-1)*8/k, h=((v->cost-1)/k+1)*8;
    fill(c,2,106,91,m*dy+12,1); text(c,f,(const uint8_t *)"Food Storage",8,108,15,0,0);
    texture(c,a,3,115,v->population*pitch+9,m*dy+2);
    if(v->granary) fill(c,5,155,v->population*pitch+5,1,1);
    for(i=0;i<clamp(v->food,0,(v->population+1)*m);i++)
        icon(c,a,8,4+(i%(v->population+1))*pitch,116+(i/(v->population+1))*dy);
    fill(c,230,99,w+3,h+19,1);
    if(v->owner==v->human) {
        button(c,f,231,106,263,114,v->automatic?"AUTO.":"CHANGE",9);
        button(c,f,294,106,311,114,"BUY",9);
    }
    if(v->production>=0) {
        raw_unit(c,a,map,v->owner,v->production,264,100);
    } else text(c,f,v->production_name,274,100,15,1,86);
    texture(c,a,231,116,w+1,h+1);
    for(i=0;i<v->shields;i++) icon(c,a,9,232+((i%(m*k))*d)/k,117+8*(i/(m*k)));
}
static void units(PamigaCanvas *c, const PamigaMapArt *a, const AmigaFont *f, const PmapSrc *map, const PamigaCityView *v)
{
    int i,j,x=8,y=69;
    for(i=0;i<v->supported_count;i++) {
        const PamigaCityUnit *u=&v->supported[i];
        for(j=0;j<u->food;j++) icon(c,a,8,x+2*j,y+12);
        for(j=0;j<u->shields;j++) icon(c,a,9,x+8+2*j,y+12);
        for(j=0;j<u->unhappy;j++) icon(c,a,13,x+2*j,y+12);
        raw_unit(c,a,map,v->owner,u->record[3],x,y);
        x+=16; if(x>=112) { x=8;y+=16;if(y>85)y-=24; }
    }
    if(v->panel!=0) return;
    for(i=0;i<v->present_count;i++) {
        const PamigaCityUnit *u=&v->present[i];
        x=100+18*(i%6);y=116+16*(i/6);
        pamiga_map_unit_record(a,c,map,v->owner,u->record,(int16_t)x,(int16_t)y);
        text(c,f,u->home,x,y+15,0,0,0);
    }
}
static void improvements(PamigaCanvas *c, const PamigaMapArt *a, const AmigaFont *f, const PamigaCityView *v)
{
    int i,row=2,y=2;
    panel(c,a,211,1,317,97);
    for(i=v->building_start;i<v->building_count && row<16;i++,row++,y+=6) {
        const PamigaCityBuilding *b=&v->buildings[i];
        if(!b->wonder) icon(c,a,11,309,y+1);
        text(c,f,b->name,253,y+2,15,0,b->wonder?63:56);
        building(c,a,b->id,(row&1)?213:233,y-2);
    }
    fill(c,231,0,20,1,0);fill(c,231,1,20,1,1);
    if(i<v->building_count) button(c,f,287,88,315,96,"MORE",9);
    pamiga_canvas_recolour(c,309,2,8,96,14,12);
}
void pamiga_city_draw_improvements(PamigaCanvas *c,const PamigaMapArt *a,const PamigaCityView *v)
{
    improvements(c,a,pamiga_assets_font(a->assets,2),v);
}
void pamiga_city_draw(PamigaCanvas *c, const PamigaMapArt *a, const PmapSrc *map, const PamigaCityView *v)
{
    const AmigaFont *f=pamiga_assets_font(a->assets,2);
    static const int left[4]={95,129,161,194},right[4]={128,160,193,226};
    static const char *const label[4]={"INFO","HAPPY","MAP","VIEW"};
    int i;
    pamiga_canvas_palette(c,a->palette->rgb); fill(c,0,0,320,200,0);
    panel(c,a,2,1,208,21); text(c,f,v->title,104,2,15,1,202);
    map_panel(c,a,map,v);
    panel(c,a,2,67,124,104);panel(c,a,95,106,227,197);
    for(i=0;i<4;i++) button(c,f,left[i],106,right[i],114,label[i],9);
    pamiga_canvas_recolour(c,(int16_t)(96+33*v->panel),107,32,7,9,15);
    if(v->panel==2)world(c,map,v);
    if(v->panel==1)happiness(c,a,f,map,v);
    units(c,a,f,map,v); improvements(c,a,f,v);stores(c,a,f,map,v);resources(c,a,f,v);
    texture(c,a,8,8,200,13);people(c,a,v,8,8,192,v->happy,v->unhappy,v->overflow);
    if(v->panel==0) {
        int step=clamp(100/clamp(v->pollution,1,99),1,8);
        for(i=0;i<3;i++)text(c,f,v->routes[i],98,179+6*i,10,0,0);
        for(i=0;i<v->pollution && i<400;i++)image(c,a->sprites,48,32,16,16,98+i*step,161+(i&1),PAMIGA_BLIT_ZERO);
    }
    if(v->owner==v->human) {
        button(c,f,284,190,316,198,"EXIT",12);button(c,f,231,190,272,198,"RENAME",9);
    }
}

#else
typedef int pamiga_city_draw_unused_t;         /* CIV_OBSERVER 0: no city scene */
#endif /* CIV_OBSERVER */
