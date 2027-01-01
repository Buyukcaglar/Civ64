/* Resource extraction utility: exercises the actual portable readers without
 * launching a game, emulator, host window or simulation. Output stays private. */
#include "patari_namespace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "pamiga_assets.h"
#include "patari_registry.h"
#ifdef ATARI_PREPARE
#include "pamiga_profile.h"
#else
void *host_alloc(size_t n){void *p=calloc(1,n?n:1);if(!p)exit(4);return p;}
void host_free(void *p){free(p);}
#endif
const char *patari_assets_warning(const PatariAssets *a);
static int read_resource(void *ctx,const char *name,uint8_t *out,uint32_t capacity)
{
    char path[2048];FILE *f;long size;int result=-1;
    if(snprintf(path,sizeof path,"%s/%s",(const char *)ctx,name)<0||strlen(path)>=sizeof path-1)return -1;
    f=fopen(path,"rb");if(!f)return -1;
    if(!fseek(f,0,SEEK_END)&&(size=ftell(f))>0&&(unsigned long)size<=AMIGA_RESOURCE_MAX) {
        if(!out)result=(int)size;
        else if((unsigned long)size<=capacity&&!fseek(f,0,SEEK_SET)&&fread(out,1,(size_t)size,f)==(size_t)size)result=(int)size;
    }
    fclose(f);return result;
}
int main(int argc,char **argv)
{
#ifdef ATARI_PREPARE
    if(argc!=2)return 2;
    if(!patari_open(read_resource,argv[1])){fprintf(stderr,"%s\n",patari_message());return 1;}
    printf("Atari assets and all renderer caches prepared; no game or observer initialized.\n");
    patari_close();return 0;
#else
    PatariAssets *a;char error[256],path[2048];unsigned i,count=0;
    if(argc!=3){fprintf(stderr,"usage: decode-atari INPUT_DIRECTORY EXISTING_OUTPUT_DIRECTORY\n");return 2;}
    a=patari_assets_open(read_resource,argv[1],error,sizeof error);
    if(!a){fprintf(stderr,"%s\n",error);return 1;}
    for(i=1;i<=9;i++){const AmigaFont *f=patari_assets_font(a,i);printf("font%u height=%u baseline=%u first=%u last=%u\n",i,f->height,f->baseline,f->first,f->last);}
    for(i=0;i<ATARI_IMAGES;i++) {
        const AmigaImage *im=patari_assets_image(a,atari_images[i].name);FILE *f;int n;
        if(!im){printf("UNAVAILABLE %s\n",atari_images[i].name);continue;}
        n=snprintf(path,sizeof path,"%s/%s.idx",argv[2],atari_images[i].name);
        if(n<0||(size_t)n>=sizeof path||(f=fopen(path,"wb"))==NULL){patari_assets_close(a);return 3;}
        if(fwrite(im->pixels,1,(size_t)im->width*im->height,f)!=(size_t)im->width*im->height){fclose(f);patari_assets_close(a);return 3;}
        fclose(f);printf("%s %ux%u\n",atari_images[i].name,im->width,im->height);count++;
    }
    printf("Decoded %u native images and 9 embedded fonts. %s\n",count,patari_assets_warning(a));
    patari_assets_close(a);return 0;
#endif
}
