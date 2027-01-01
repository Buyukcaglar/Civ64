/* Native84064/846BA. See docs/amiga-pedia-source-contract.md.
 * Pure composition: no emulated queries or DOS presentation state. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pamiga_pedia_draw.h"
static uint32_t be32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static void swap_words(uint8_t *p,unsigned records,unsigned stride,unsigned first)
{
    unsigned i,j;for(i=0;i<records;i++)for(j=first;j+1<stride;j+=2){uint8_t v=p[i*stride+j];p[i*stride+j]=p[i*stride+j+1];p[i*stride+j+1]=v;}
}
int pamiga_pedia_art_init(PamigaPediaArt *a,const PamigaAssets *assets)
{
    static const uint16_t offsets[72]={0x18a,0x18c,0x1aa,0x1c8,0x1ce,0x1d4,0x1d8,0x1e4,0x1fc,0x212,0x220,0x22a,
        0x23c,0x250,0x25c,0x268,0x276,0x284,0x28e,0x29c,0x2aa,0x2ac,0x2ae,0x2b8,0x2be,0x2c8,0x2d0,0x2d2,
        0x2da,0x2dc,0x2e2,0x2f0,0x2f8,0x302,0x318,0x326,0x334,0x336,0x340,0x348,0x352,0x362,0x36c,0x382,
        0x38a,0x396,0x3a8,0x3bc,0x3cc,0x3d4,0x3d6,0x3da,0x3dc,0x3ee,0x3f6,0x404,0x408,0x40c,0x40e,0x41c,
        0x424,0x42c,0x42e,0x430,0x434,0x442,0x44a,0x474,0x4a0,0x4b0,0x4b4,0x4c6};
    const uint8_t *tables,*text;uint32_t size,tsize,n,i;
    if(!a)return 0;memset(a,0,sizeof *a);a->assets=assets;
    if(!pamiga_map_art_init(&a->map,assets))return 0;
    tables=pamiga_assets_hunk(assets,113,&size);text=pamiga_assets_hunk(assets,69,&tsize);
    if(!tables||size<0x1260||!text||tsize<0x4c8)return 0;
    a->data.adv=tables+0x258;a->data.adv_len=72*22;
    a->data.terr=tables;a->data.terr_len=24*19;
    memcpy(a->improvements,tables+0x936,sizeof a->improvements);swap_words(a->improvements,45,30,24);
    memcpy(a->units,tables+0xea8,sizeof a->units);swap_words(a->units,28,34,16);
    memcpy(a->rules,tables+0x1c8,sizeof a->rules);swap_words(a->rules,12,12,0);
    a->data.impr=a->improvements;a->data.impr_len=sizeof a->improvements;
    a->data.unit=a->units;a->data.unit_len=sizeof a->units;
    a->data.rules=a->rules;a->data.rules_len=sizeof a->rules;
    for(i=0;i<72;i++){a->data.text[i]=pamiga_assets_string(assets,69,offsets[i],&n);if(!a->data.text[i])return 0;}
    for(i=0;i<21;i++) {
        uint32_t at=be32(text+0xc8+4*i);
        /* The runtime HUNK view is unrelocated: this table targets HUNK69. */
        if(at>=tsize)return 0;a->data.concept[i]=pamiga_assets_string(assets,69,at,&n);if(!a->data.concept[i])return 0;
    }
    return 1;
}
static void txt(PamigaCanvas *c,const AmigaFont *f,const uint8_t *s,int x,int y,int pen,int centred,int max)
{
    uint8_t clipped[256];uint32_t n=(uint32_t)strlen((const char *)s);
    if(max>0&&pamiga_text_width(f,s,n)>max) {
        if(n>=sizeof clipped)n=sizeof clipped-1;memcpy(clipped,s,n);clipped[n]=0;
        while(n&&pamiga_text_width(f,clipped,n)>max){if(n>=2&&(n<3||clipped[n-3]!=' '))clipped[n-2]='.';clipped[--n]=0;}s=clipped;
    }
    if(centred)x-=pamiga_text_width(f,s,n)/2;
    pamiga_canvas_text(c,f,(int16_t)x,(int16_t)y,s,n,(uint8_t)pen,0,0);
}
void pamiga_pedia_index_draw(PamigaCanvas *c,const PamigaPediaArt *a,const PdosPediaIdx *ix,int selected)
{
    const AmigaFont *f=pamiga_assets_font(a->assets,1);int i;
    pamiga_canvas_fill(c,0,0,320,200,14);pamiga_canvas_fill(c,60,2,200,9,15);
    txt(c,f,a->data.text[1],161,4,0,1,0);txt(c,f,a->data.text[2],160,3,10,1,0);
    txt(c,f,a->data.text[3],286,4,12,0,0);if(ix->cat==-1)txt(c,f,a->data.text[4],8,4,12,0,0);
    pamiga_canvas_fill(c,2,14,316,184,15);
    for(i=0;i<ix->n;i++)txt(c,f,ix->name[i],ix->x[i],ix->y[i],0,0,ix->width);
    if(selected>=0&&selected<ix->n) {
        int x=ix->x[selected]-2,y=ix->y[selected]-1;
        pamiga_canvas_recolour(c,(int16_t)x,(int16_t)y,(int16_t)(ix->width-2),8,15,10);
    }
}
static void border(PamigaCanvas *c,const PamigaPediaArt *a)
{
    const AmigaImage *im=a->map.background;int i;
    /* Native2FB92 uses a shared RNG draw for the two ornamental variants.
     * Use original variant0 locally to preserve core random history. */
    static const int sx[4]={192,200,208,216},dx[4]={0,312,0,312},dy[4]={0,0,192,192};
    for(i=0;i<4;i++)pamiga_canvas_image(c,im,(int16_t)sx[i],120,8,8,(int16_t)dx[i],(int16_t)dy[i],0);
    for(i=8;i<192;i+=8){pamiga_canvas_image(c,im,216,128,8,8,0,(int16_t)i,0);pamiga_canvas_image(c,im,200,128,8,8,312,(int16_t)i,0);}
    for(i=8;i<312;i+=8){pamiga_canvas_image(c,im,192,128,8,8,(int16_t)i,0,0);pamiga_canvas_image(c,im,208,128,8,8,(int16_t)i,192,0);}
}
static int image(PamigaCanvas *c,const PamigaPediaArt *a,const char *name,int sx,int sy,int w,int h,int dx,int dy,int transparent)
{
    const AmigaImage *im=pamiga_assets_image(a->assets,name);
    if(!im||sx<0||sy<0||w<1||h<1||sx+w>im->width||sy+h>im->height)return 0;
    pamiga_canvas_image(c,im,(int16_t)sx,(int16_t)sy,(int16_t)w,(int16_t)h,(int16_t)dx,(int16_t)dy,
                       transparent?PAMIGA_BLIT_ZERO:PAMIGA_BLIT_OPAQUE);return 1;
}
static int picture(PamigaCanvas *c,const PamigaPediaArt *a,int cat,int item)
{
    uint32_t n;const uint8_t *h=pamiga_assets_hunk(a->assets,69,&n);int cell=-1,i,sx,sy,w,height,cx,cy;char name[32];
    const AmigaImage *palette;
    if(cat==1) {
        if(item<=1||item>=22)return 1;i=item-2;palette=pamiga_assets_image(a->assets,"hill.pal");
        if(!palette)return 0;pamiga_canvas_palette(c,palette->rgb);
        return image(c,a,"citypix2.pic",50*(i/4)+1,50*(i&3)+1,49,49,37,17,1);
    }
    if(cat!=0&&cat!=2&&cat!=3)return 1;
    if(!h||n<0x18a)return 0;
    for(i=0;i<(cat==0?72:cat==2?28:12);i++)if((int8_t)h[(cat==0?0x11c:cat==2?0x160:0x17d)+i]==item){cell=i;break;}
    if(cell<0)return 0;
    if(cat==0){(void)snprintf(name,sizeof name,"iconpg%d.pic",1+cell/9);sx=(cell%9%3)*111+1;sy=(cell%9/3)*69+1;w=110;height=68;cx=62;cy=42;palette=pamiga_assets_image(a->assets,"iconpg1.pal");}
    else if(cat==2){(void)snprintf(name,sizeof name,"iconpg%c.pic",'a'+cell/6);sx=(cell%6%2)*160+1;sy=(cell%6/2)*61;w=158;height=61;cx=88;cy=42;palette=pamiga_assets_image(a->assets,"iconpga.pal");}
    else {(void)snprintf(name,sizeof name,"iconpgt%d.pic",1+cell/6);sx=(cell%6%3)*107+1;sy=(cell%6/3)*87+5;w=106;height=77;cx=76;cy=46;palette=a->map.palette;}
    /* Native85AA0 clips at319/199 and against twice the destination centre. */
    if(sx+w>319)w=319-sx;if(sy+height>199)height=199-sy;
    if(cx<w/2){sx+=w/2-cx;w=2*cx;}
    if(!palette)return 0;pamiga_canvas_palette(c,palette->rgb);
    return image(c,a,name,sx,sy,w,height,cx-w/2,cy-height/2,0);
}
static int body(const PamigaPediaArt *a,int cat,const uint8_t *key,uint8_t out[4096])
{
    char file[24];const uint8_t *raw;uint32_t size,pos=512,used=0;int found=0,started=0;
    (void)snprintf(file,sizeof file,"blurb%d.txt",cat);out[0]=0;
    raw=pamiga_assets_text(a->assets,file,&size);if(!raw||size<512)return -1;
    while(pos<size) {
        const uint8_t *line=raw+pos;uint32_t n=0;
        while(pos<size&&raw[pos]!='\n'){pos++;n++;}if(pos<size)pos++;
        if(n&&line[n-1]=='\r')n--;
        if(!found) {
            if(n==strlen((const char *)key)&&n<128){uint8_t temp[128];memcpy(temp,line,n);temp[n]=0;if(pdos_pedia_stricmp(temp,key)==0)found=1;}
            continue;
        }
        if(n&&line[0]=='*'){if(started)break;continue;}started=1;
        if(n+1>=4096-used)return -1;memcpy(out+used,line,n);used+=n;out[used++]=' ';
    }
    out[used]=0;
    return found;
}
static int wrap(PamigaCanvas *c,const AmigaFont *font,const uint8_t *s,int columns,int x,int y,int pen)
{
    uint32_t i=0,start=0,last=0,n=(uint32_t)strlen((const char *)s);int width=0;
    while(i<n&&y<=192) {
        if(s[i]==' '||s[i]=='\n'||s[i]=='^')last=i;
        width+=pamiga_text_width(font,s+i,1);
        if(s[i]=='\n'||s[i]=='^'||width>columns*8) {
            uint32_t end=last>=start?last:i;
            pamiga_canvas_text(c,font,(int16_t)x,(int16_t)y,s+start,end-start,(uint8_t)pen,0,0);
            y+=font->height;start=end+1;if(s[i]=='^')start++;i=start;last=start;width=0;continue;
        }
        i++;
    }
    if(start<n&&y<=192){pamiga_canvas_text(c,font,(int16_t)x,(int16_t)y,s+start,n-start,(uint8_t)pen,0,0);y+=font->height;}
    return y;
}
static void unit(PamigaCanvas *c,const PamigaPediaArt *a,int owner,int type,int x,int y)
{
    PmapSrc map;uint8_t record[12]={0};memset(&map,0,sizeof map);map.human=a->data.human;
    record[3]=(uint8_t)type;record[6]=record[10]=255;
    pamiga_map_unit_record(&a->map,c,&map,owner,record,(int16_t)x,(int16_t)y);
}
int pamiga_pedia_page_draw(PamigaCanvas *c,const PamigaPediaArt *a,int cat,int item,int nopic,int option,int second,int *has_a)
{
    uint8_t name[32],key[36],text[4096];PdosPediaLine lines[PDOS_PEDIA_LINES];int i,y=76,cx,n,bg=cat==1?31:15,found;
    const AmigaFont *font=pamiga_assets_font(a->assets,7);
    if(!pdos_pedia_name(&a->data,cat,item,name,sizeof name))return 0;
    for(i=0;name[i];i++)if(name[i]>='a'&&name[i]<='z')name[i]-=32;
    key[0]='*';memcpy(key+1,name,strlen((char *)name)+1);
    found=option?body(a,cat,key,text):0;if(found<0)return 0;*has_a=found;
    pamiga_canvas_fill(c,0,0,320,200,(uint8_t)bg);border(c,a);
    if(!nopic&&!picture(c,a,cat,item))return 0;
    cx=nopic||cat==4||(cat==1&&item>24)?160:cat==2?224:204;
    txt(c,font,a->data.text[pdos_pedia_label(cat,item)],cx,36,cat==0?12:cat==1?27:cat==2?13:7,1,0);
    txt(c,pamiga_assets_font(a->assets,6),name,cx,20,0,1,0);
    if(cat==2&&!nopic)unit(c,a,1,item,216,48);
    if(found&&!second){(void)wrap(c,font,text,37,12,76,cat==0?8:cat==1?26:cat==2?9:1);return 1;}
    if(cat!=0) {
        size_t k=strlen((char *)key);key[k]='2';key[k+1]=0;
        found=body(a,cat,key,text);if(found<0)return 0;
        y=wrap(c,font,text,36,12,76,cat==1?26:cat==2?9:1)+8;
    }
    n=pdos_pedia_details(&a->data,cat,item,(int16_t)y,(int16_t)cx,(uint8_t)bg,lines,PDOS_PEDIA_LINES);
    for(i=0;i<n;i++) {
        PdosPediaLine *l=&lines[i];int pen=l->colour;
        if(cat==0){if(pen==1)pen=8;else if(pen==12)pen=7;}
        else if(cat==1)pen=pen==9?6:17;
        else if(cat==2)pen=0;
        if(l->kind==PDOS_PL_SHAPE)unit(c,a,a->data.human,(l->arg-64)%32,l->x,l->y);
        else if(l->kind==PDOS_PL_BICON){int16_t sx,sy;if(pdos_pedia_bicon_rect(l->arg,&sx,&sy)&&!image(c,a,"sp299.pix",sx,sy,18,10,l->x,l->y,0))return 0;}
        else txt(c,font,l->text,l->x,l->y,pen,l->kind==PDOS_PL_CENTRED,0);
    }
    return 1;
}
