#include "patari_namespace.h"
#include <stddef.h>
#include <string.h>
#include "pamiga_cursor.h"
void patari_pointer_reset(PatariPointer *p)
{memset(p,0,sizeof *p);p->selector=-1;p->hidden=-1;p->changed=1;}
int patari_pointer_update(PatariPointer *p,const PatariAssets *assets,const uint8_t rgb[768],int selector,int hidden)
{
    const uint8_t *sprite=patari_assets_pointer(assets);unsigned x,y;
    (void)selector;if(!p||!sprite||!rgb)return 0;
    if(p->hidden!=hidden){p->hidden=hidden;p->changed=1;}
    for(y=0;y<16;y++)for(x=0;x<16;x++) {
        const uint8_t *row=sprite+10u*y;unsigned plane,colour=0,mask=256u*row[0]+row[1];uint32_t pixel=0;
        for(plane=0;plane<4;plane++){unsigned bits=256u*row[2+2*plane]+row[3+2*plane];colour|=((bits>>(15-x))&1u)<<plane;}
        if(!(mask&(1u<<(15-x)))){const uint8_t *c=rgb+3*colour;pixel=0xff000000u|((uint32_t)c[0]<<16)|((uint32_t)c[1]<<8)|c[2];}
        if(p->argb[16*y+x]!=pixel){p->argb[16*y+x]=pixel;p->changed=1;}
    }
    return 1;
}
int patari_pointer_take(PatariPointer *p,PresentCursor *out,int *changed)
{out->argb=p->hidden?NULL:p->argb;out->w=out->h=16;out->hx=out->hy=0;*changed=p->changed;p->changed=0;return 1;}
