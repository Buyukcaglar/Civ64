#include <stddef.h>
#include <string.h>
#include "host.h"
#include "atari_resource.h"
static uint32_t be32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static unsigned be16(const uint8_t *p){return 256u*p[0]+p[1];}
int atari_image_decode(const uint8_t *data,uint32_t size,const uint8_t rgb[768],AmigaImage *out)
{
    uint32_t pos=12,end=0,n,row;unsigned w,h;int result=AMIGA_RESOURCE_FORMAT;
    if(!out)return AMIGA_RESOURCE_RANGE;memset(out,0,sizeof *out);
    if(!data||!rgb||size<40||memcmp(data,"FORM",4)||memcmp(data+8,"ILBMBMHD",8))return result;
    w=be16(data+20);h=be16(data+22);
    if(w<8||w>320||h<1||h>400||data[28]!=5||data[30]!=1)return AMIGA_RESOURCE_UNSUPPORTED;
    if(h>200)h=200;
    while(pos<=size&&size-pos>=8) {
        const uint8_t *tag=data+pos;n=be32(tag+4);pos+=8;
        /* Native ignores FORM extent and unused bottom rows. Bound every
         * actually consumed byte by both the file and declared BODY instead. */
        if(!memcmp(tag,"BODY",4)){end=n>size-pos?size:pos+n;break;}
        if(n>size-pos||((n&1u)&&n==size-pos))return AMIGA_RESOURCE_TRUNCATED;
        pos+=n+(n&1u);
    }
    if(!end)return AMIGA_RESOURCE_TRUNCATED;
    out->width=(uint16_t)w;out->height=(uint16_t)h;out->colours=16;
    out->pixels=(uint8_t *)host_alloc(w*h);memcpy(out->rgb,rgb,768);
    for(row=0;row<h*5u-1u;row++) {
        uint8_t bytes[168];unsigned used=0,plane=row%5u,y=row/5u,x;
        while(used<w/8u) {
            unsigned code,count,take;
            if(pos>=end)goto truncated;code=data[pos++];count=code>=128u?257u-code:code+1u;take=code>=128u?1u:count;
            if(count>sizeof bytes-used||take>end-pos)goto truncated;
            if(code>=128u)memset(bytes+used,data[pos],count);else memcpy(bytes+used,data+pos,count);
            used+=count;pos+=take;
        }
        if(plane<4u)for(x=0;x<(w/8u)*8u;x++)out->pixels[y*w+x]|=(uint8_t)(((bytes[x/8u]>>(7u-x%8u))&1u)<<plane);
    }
    return AMIGA_RESOURCE_OK;
truncated:
    amiga_image_free(out);return AMIGA_RESOURCE_TRUNCATED;
}
int atari_font_extent(const uint8_t *p,uint32_t size,uint32_t offset,uint32_t *length)
{
    uint32_t pos,n;
    if(length)*length=0;
    if(!p||!length||offset>size||size-offset<32||be32(p+offset)!=1011u||be32(p+offset+24)!=1001u)return 0;
    n=be32(p+offset+28);if(n>(size-offset-32u)/4u)return 0;pos=offset+32u+4u*n;
    while(pos<=size&&size-pos>=4u) {
        uint32_t tag=be32(p+pos);pos+=4;
        if(tag==1010u){*length=pos-offset;return 1;}
        if(tag==1008u) {
            for(;;) {
                if(size-pos<4u)return 0;n=be32(p+pos);pos+=4;if(!n)break;
                if(size-pos<4u||n>(size-pos-4u)/4u)return 0;pos+=4u*n+4u;
            }
            continue;
        }
        if(tag!=1004u)return 0;
        for(;;) {
            if(size-pos<4u)return 0;n=be32(p+pos);pos+=4;if(!n)break;
            if(size-pos<4u||be32(p+pos)!=0u)return 0;pos+=4;
            if(n>(size-pos)/4u)return 0;pos+=4u*n;
        }
    }
    return 0;
}
