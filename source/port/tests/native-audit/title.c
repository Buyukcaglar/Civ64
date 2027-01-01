/* Actual asset decoder/store, intro, canvas, font/menu and dissolve code.
 * Compare against source-backed native rectangles; no UI or game execution. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TEST_ATARI
#include "patari_namespace.h"
#endif
#include "pamiga_intro.h"
#include "pamiga_ui.h"
static int checks,failures;
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
void *host_alloc(size_t n){void *p=calloc(1,n?n:1);if(!p)exit(3);return p;}
void host_free(void *p){free(p);}
static int read_resource(void *ctx,const char *name,uint8_t *out,uint32_t capacity)
{
    char path[2048];FILE *f;long size;int n,result=-1;
    n=snprintf(path,sizeof path,"%s/%s",(const char *)ctx,name);
    if(n<0||(size_t)n>=sizeof path)return -1;f=fopen(path,"rb");if(!f)return -1;
    if(!fseek(f,0,SEEK_END)&&(size=ftell(f))>0&&(unsigned long)size<=AMIGA_RESOURCE_MAX) {
        if(!out)result=(int)size;
        else if((unsigned long)size<=capacity&&!fseek(f,0,SEEK_SET)&&fread(out,1,(size_t)size,f)==(size_t)size)result=(int)size;
    }
    fclose(f);return result;
}
static void expected(uint8_t pixels[64000],const AmigaImage *logo,int columns)
{
    int x,y;
#ifdef TEST_ATARI
    /* _Title3b9c4..3b9d8 pushes height80,width320,sourceY54,sourceX0. */
    const int source_y=54;
#else
    const int source_y=64;
#endif
    for(y=0;y<80;y++)for(x=0;x<columns;x++) {
        uint8_t pen=logo->pixels[(source_y+y)*320+x];if(pen)pixels[(64+y)*320+x]=pen;
    }
}
int main(int argc,char **argv)
{
    PamigaAssets *assets;PamigaIntro intro;PamigaMenu menu;char error[256];
    uint8_t *want,*base;const uint8_t *text;uint32_t n;int i;
    static const unsigned strips[]={1,2,8,32,80};
    if(argc!=2)return 2;assets=pamiga_assets_open(read_resource,argv[1],error,sizeof error);
    CHECK(assets!=NULL,"complete actual native asset store opens");if(!assets){puts(error);return 1;}
#ifdef TEST_ATARI
    patari_assets_activate(assets);
#endif
    CHECK(pamiga_intro_init(&intro,assets),"actual intro initializes");if(!intro.assets)return 1;
    want=host_alloc(64000);base=host_alloc(64000);expected(want,intro.logo,320);
    pamiga_intro_finish(&intro);
    CHECK(!memcmp(intro.canvas.pixels,want,64000),"skipped intro uses complete native source rectangle at destination64");
    pamiga_intro_finish(&intro);CHECK(!memcmp(intro.canvas.pixels,want,64000),"finished title remains stable");
    text=pamiga_assets_string(assets,113,0x27c2,&n);
    CHECK(pamiga_menu_build(&menu,pamiga_assets_font(assets,1),text,n,100,140)&&menu.items==5,"native five-row title menu geometry stays unchanged");
    pamiga_menu_draw(&intro.canvas,&menu,0);
    CHECK(!memcmp(intro.canvas.pixels+64*320,want+64*320,76*320),"title and subtitle remain complete above actual title menu");
    pamiga_intro_reset(&intro);pamiga_intro_advance(&intro,PAMIGA_INTRO_REVEAL-1);
    memcpy(base,intro.canvas.pixels,64000);
    for(i=0;i<(int)(sizeof strips/sizeof strips[0]);i++) {
        memcpy(want,base,64000);expected(want,intro.logo,(int)strips[i]*4);
        pamiga_intro_advance(&intro,PAMIGA_INTRO_REVEAL+strips[i]-1);
        CHECK(!memcmp(intro.canvas.pixels,want,64000),"animated reveal uses correct native source in every visible strip");
    }
    memset(want,0,64000);expected(want,intro.logo,320);
    pamiga_intro_advance(&intro,UINT64_MAX);
    CHECK(intro.finished&&!memcmp(intro.canvas.pixels,want,64000),"dissolve and final title use same complete rectangle");
    pamiga_intro_reset(&intro);pamiga_intro_advance(&intro,UINT64_MAX);
    CHECK(intro.finished&&!memcmp(intro.canvas.pixels,want,64000),"hidden-profile or long-stall jump reconstructs complete title");
    host_free(want);host_free(base);pamiga_intro_free(&intro);
#ifdef TEST_ATARI
    patari_assets_activate(NULL);
#endif
    pamiga_assets_close(assets);
    printf("native_title: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
