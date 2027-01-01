#include "patari_namespace.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "host.h"
#include "pamiga_assets.h"
#include "atari_resource.h"
#include "patari_registry.h"
/* This adapter contains addresses/structures only. All content is read from
 * Atari game.prg and its images/texts. No Amiga files are needed at runtime. */
struct PatariAssets {
    AmigaBuffer program;
    AmigaImage image[ATARI_IMAGES];
    AmigaFont font[9];
    AmigaBuffer text[11];
    uint8_t rgb[768];
    uint8_t bank[114][10512];
    char warning[256];
};
static const uint8_t *g_live_rgb;
const uint8_t *patari_fixed_palette(void){return g_live_rgb;}
void patari_assets_activate(const PatariAssets *a){g_live_rgb=a?a->rgb:NULL;}
static const char *const text_names[]={"blurb0.txt","blurb1.txt","blurb2.txt","blurb3.txt","blurb4.txt","credits.txt","error.txt","help.txt","king.txt","produce.txt","story.txt"};
static uint32_t be32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static void put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}
static int equal(const char *a,const char *b)
{while(*a&&*b){unsigned x=(unsigned char)*a++,y=(unsigned char)*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 0;}return *a==*b;}
static int load(PatariRead read,void *ctx,const char *name,AmigaBuffer *out)
{
    int size=read(ctx,name,NULL,0);memset(out,0,sizeof *out);
    if(size<=0||(unsigned)size>AMIGA_RESOURCE_MAX)return 0;
    out->data=(uint8_t *)host_alloc((size_t)size);out->size=(uint32_t)size;
    if(read(ctx,name,out->data,(uint32_t)size)!=size){amiga_buffer_free(out);return 0;}return 1;
}
void patari_assets_close(PatariAssets *a)
{
    unsigned i;if(!a)return;
    for(i=0;i<ATARI_IMAGES;i++)amiga_image_free(&a->image[i]);
    for(i=0;i<9;i++)amiga_font_free(&a->font[i]);
    for(i=0;i<11;i++)amiga_buffer_free(&a->text[i]);
    amiga_buffer_free(&a->program);host_free(a);
}
PatariAssets *patari_assets_open(PatariRead read,void *ctx,char *error,uint32_t capacity)
{
    PatariAssets *a;unsigned i,j;const char *name="game.prg",*why="missing or unreadable Atari resource";uint8_t *prg;
    if(error&&capacity)error[0]=0;
    if(!read)return NULL;
    a=(PatariAssets *)host_alloc(sizeof *a);
    if(!load(read,ctx,name,&a->program))goto fail;
    if(a->program.size<28u+0x66e24u||a->program.data[0]!=0x60||a->program.data[1]!=0x1a||
       be32(a->program.data+2)!=0x6001cu||be32(a->program.data+6)!=0x6e08u) {
        why="unsupported Atari program edition";goto fail;
    }
    prg=a->program.data+28;
    for(i=0;i<16;i++) {
        unsigned v=256u*prg[0x6695cu+2u*i]+prg[0x6695du+2u*i];
        for(j=0;j<3;j++)a->rgb[3u*i+j]=(uint8_t)(((((v>>(9u-4u*j))&7u)*255u)+3u)/7u);
    }
    for(i=0;i<9;i++) {
        uint32_t offset=be32(prg+0x5648eu+4u*i),n;
        if(!atari_font_extent(prg,0x66e24u,offset,&n)||amiga_font_decode(prg+offset,n,&a->font[i])!=AMIGA_RESOURCE_OK){why="invalid embedded Atari font";goto fail;}
    }
    for(i=0;i<sizeof atari_spans/sizeof atari_spans[0];i++) {
        const AtariSpan *s=&atari_spans[i];
        if(s->bank>=114||s->offset>10512||s->size>10512-s->offset||s->source>0x66e24u||s->size>0x66e24u-s->source){why="invalid table address";goto fail;}
        memcpy(a->bank[s->bank]+s->offset,prg+s->source,s->size);
    }
    for(i=0;i<sizeof atari_pointers/sizeof atari_pointers[0];i++) {
        const AtariPointers *s=&atari_pointers[i];
        for(j=0;j<s->count;j++) {
            uint32_t v=be32(prg+s->source+4u*j);
            if(v<s->base||v-s->base>=10512u){why="invalid Atari text pointer";goto fail;}
            put32(a->bank[s->bank]+s->offset+4u*j,v-s->base);
        }
    }
    for(i=0;i<ATARI_IMAGES;i++) {
        AmigaBuffer raw;int status;name=atari_images[i].name;
        if(!load(read,ctx,name,&raw))goto fail;
        status=atari_image_decode(raw.data,raw.size,a->rgb,&a->image[i]);amiga_buffer_free(&raw);
        if(status!=AMIGA_RESOURCE_OK) {
            if(equal(name,"slam1.lbm")){(void)snprintf(a->warning,sizeof a->warning,"slam1.lbm is truncated: Atari conquest cabinet artwork is unavailable.");continue;}
            why="invalid or truncated visible Atari image";goto fail;
        }
        if(a->image[i].width!=atari_images[i].width||a->image[i].height!=atari_images[i].height){why="unexpected Atari image dimensions";goto fail;}
    }
    for(i=0;i<11;i++){name=text_names[i];if(!load(read,ctx,name,&a->text[i]))goto fail;}
    return a;
fail:
    if(error&&capacity)(void)snprintf(error,capacity,"%s: %s",name,why);
    patari_assets_close(a);return NULL;
}
const char *patari_assets_warning(const PatariAssets *a){return a?a->warning:"Atari files unavailable";}
const uint8_t *patari_assets_pointer(const PatariAssets *a){return a?a->program.data+28+0x4e778u:NULL;}
const AmigaImage *patari_assets_image(const PatariAssets *a,const char *name)
{
    char target[64];size_t n;unsigned i;
    if(!a||!name||(n=strlen(name))<4||n>=sizeof target)return NULL;
    memcpy(target,name,n+1);memcpy(target+n-4,".lbm",5);
    if(!strncmp(target,"ngovt",5))memmove(target,target+1,n--);
    if(equal(target,"sp256.lbm"))memcpy(target,"sp257.lbm",10);
    for(i=0;i<ATARI_IMAGES;i++) {
        if(equal(target,atari_images[i].name)||equal(name,atari_images[i].name))return a->image[i].pixels?&a->image[i]:NULL;
        memcpy(target+n-4,".bbm",5);
        if(equal(target,atari_images[i].name))return a->image[i].pixels?&a->image[i]:NULL;
        memcpy(target+n-4,".lbm",5);
    }
    return NULL;
}
const AmigaFont *patari_assets_font(const PatariAssets *a,unsigned number){return a&&number>=1&&number<=9?&a->font[number-1]:NULL;}
const uint8_t *patari_assets_text(const PatariAssets *a,const char *name,uint32_t *length)
{unsigned i;if(length)*length=0;if(!a||!name)return NULL;for(i=0;i<11;i++)if(equal(name,text_names[i])){if(length)*length=a->text[i].size;return a->text[i].data;}return NULL;}
int patari_assets_line(const PatariAssets *a,const char *name,unsigned line,const uint8_t **text,uint32_t *length)
{
    uint32_t n,pos=0,end;const uint8_t *p=patari_assets_text(a,name,&n);
    if(text)*text=NULL;if(length)*length=0;if(!p)return 0;
    while(line&&pos<n)if(p[pos++]=='\n')line--;
    if(line||pos>=n||p[pos]==0x1a)return 0;end=pos;
    while(end<n&&p[end]!='\n'&&p[end]!=0x1a)end++;if(end>pos&&p[end-1]=='\r')end--;
    if(text)*text=p+pos;if(length)*length=end-pos;return 1;
}
const uint8_t *patari_assets_hunk(const PatariAssets *a,unsigned bank,uint32_t *length)
{if(length)*length=a&&bank<114?10512u:0u;return a&&bank<114?a->bank[bank]:NULL;}
const uint8_t *patari_assets_string(const PatariAssets *a,unsigned bank,uint32_t offset,uint32_t *length)
{
    unsigned i;const uint8_t *s=NULL,*end;uint32_t limit=0;
    if(length)*length=0;if(!a||bank>=114||offset>=10512)return NULL;
    for(i=0;i<sizeof atari_strings/sizeof atari_strings[0];i++) {
        const AtariSpan *m=&atari_strings[i];
        if(m->bank==bank&&offset>=m->offset&&offset-m->offset<m->size){uint32_t at=m->source+offset-m->offset;if(at<0x66e24u){s=a->program.data+28+at;limit=0x66e24u-at;}break;}
    }
    if(!s)for(i=0;i<sizeof atari_spans/sizeof atari_spans[0];i++) {
        const AtariSpan *m=&atari_spans[i];
        if(m->bank==bank&&offset>=m->offset&&offset-m->offset<m->size){s=a->bank[bank]+offset;limit=m->size-(offset-m->offset);break;}
    }
    if(!s)return NULL;if(limit>4096)limit=4096;end=(const uint8_t *)memchr(s,0,limit);
    if(!end)return NULL;if(length)*length=(uint32_t)(end-s);return s;
}
