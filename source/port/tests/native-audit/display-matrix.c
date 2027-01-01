/* Real layout/scaler/CRT functions; controlled profile/host extents only.
 * This does not initialize a game, UI, VM, or authentic original executable. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "present.h"
#include "scale.h"
#include "crt.h"
void matrix_config(int,int,int,int,int,int,int,int,int,int,int,int,int);
void matrix_layout(PresentLayout *);
void matrix_cache(void);
int matrix_due(void);
void matrix_crt(int,int,int *,int *);
void *host_alloc(size_t n){return calloc(1,n?n:1);}
void host_free(void *p){free(p);}
static int checks,failures,cases;
static int profile,one,policy,filter,aspect,size,scene;
#define CHECK(c,s) do{checks++;if(!(c)){failures++;if(failures<30)printf("FAIL p%d one%d policy%d filter%d aspect%d size%d scene%d: %s\n",profile,one,policy,filter,aspect,size,scene,s);}}while(0)
static int same(const PresentLayout *a,const PresentLayout *b)
{return a->sw==b->sw&&a->sh==b->sh&&a->ox==b->ox&&a->oy==b->oy;}
static void bounds(const PresentLayout *l)
{
    int x,y,i,kx,ky;PresentRect rect,host;
    static const int points[5][2]={{0,0},{56,16},{64,25},{264,56},{319,199}};
    CHECK(l->sw>=1&&l->sh>=1&&l->sw<=l->cw&&l->sh<=l->ch,"complete image fits client");
    CHECK(l->ox>=0&&l->oy>=0&&abs((l->cw-l->sw)-2*l->ox)<=1&&abs((l->ch-l->sh)-2*l->oy)<=1,"image centred to a host pixel");
    CHECK(present_map_point(l,l->ox,l->oy,&x,&y)&&x==0&&y==0,"top left input pixel");
    CHECK(present_map_point(l,l->ox+l->sw-1,l->oy+l->sh-1,&x,&y),"last visible pixel accepts input");
    CHECK(!present_map_point(l,l->ox-1,l->oy,&x,&y)&&x==0,"left letterbox refuses input");
    CHECK(!present_map_point(l,l->ox+l->sw,l->oy,&x,&y)&&x==l->w-1,"right letterbox refuses input");
    CHECK(!present_map_point(l,l->ox,l->oy-1,&x,&y)&&y==0,"top letterbox refuses input");
    CHECK(!present_map_point(l,l->ox,l->oy+l->sh,&x,&y)&&y==l->h-1,"bottom letterbox refuses input");
    present_cursor_factors_of(l,&kx,&ky);CHECK(kx>=1&&kx<=16&&ky>=1&&ky<=16,"cursor factors bounded");
    for(i=0;i<5;i++) {
        int px=points[i][0],py=points[i][1];
        rect.l=px;rect.t=py;rect.r=px+1;rect.b=py+1;
        present_host_rect(l,&rect,&host);
        CHECK(host.l>=l->ox&&host.t>=l->oy&&host.r<=l->ox+l->sw&&host.b<=l->oy+l->sh,"note/edge damage clipped to displayed image");
        if(l->sw>=l->w&&l->sh>=l->h) {
            int hx=l->ox+(int)(((int64_t)px*l->sw+l->w-1)/l->w);
            int hy=l->oy+(int)(((int64_t)py*l->sh+l->h-1)/l->h);
            CHECK(present_map_point(l,hx,hy,&x,&y)&&x==px&&y==py,"note/corner input inverse matches drawn pixel");
        }
    }
}
static void raster(const PresentLayout *l,int lines,int period)
{
    PresentScaler scaler={0};PresentCrt crt={0};
    size_t n=(size_t)l->cw*l->ch,i;uint32_t *source=host_alloc((size_t)l->w*l->h*sizeof *source);
    uint32_t *clean=host_alloc((n+2)*sizeof *clean),*output=host_alloc((n+2)*sizeof *output);
    PresentRect all={0,0,l->cw,l->ch};int x,y;
    for(i=0;i<(size_t)l->w*l->h;i++)source[i]=0x00a06020u;
    clean[0]=clean[n+1]=output[0]=output[n+1]=0x13579bdfu;
    present_scaler_set(&scaler,l);present_scale(&scaler,source,clean+1,NULL,NULL);
    present_crt_set_period(&crt,l,l->w,lines,period);present_crt_apply(&crt,clean+1,output+1,&all);
    CHECK(clean[0]==0x13579bdfu&&clean[n+1]==0x13579bdfu&&output[0]==0x13579bdfu&&output[n+1]==0x13579bdfu,"scaler and CRT buffer guards");
    x=l->ox+l->sw/2;y=l->oy+l->sh/2;
    CHECK(clean[1+(size_t)y*l->cw+x]==0x00a06020u,"uniform image survives nearest/sharp scaling");
    CHECK((output[1+(size_t)y*l->cw+x]&0x00ffffffu)!=0,"CRT preserves visible centre");
    if(l->ox>0)CHECK(clean[1]==0&&output[1]==0,"CRT keeps letterbox black");
    present_scaler_free(&scaler);present_crt_free(&crt);host_free(source);host_free(clean);host_free(output);
}
int main(void)
{
    static const int sizes[][2]={{319,199},{320,200},{640,480},{800,600},{1360,808},{1361,808},{1360,809},{1920,1080},{2560,1530},{2720,1616},{2721,1617},{3840,2160},{600,1000},{5000,300},{300,2000},{2560,1552},{1024,768}};
    PresentLayout before,after,other;int w,h,play,retained,lines,period;
    for(profile=0;profile<PRESENT_PROFILES;profile++)for(one=0;one<2;one++)
    for(policy=0;policy<2;policy++)for(filter=0;filter<2;filter++)for(aspect=0;aspect<4;aspect++)
    for(size=0;size<(int)(sizeof sizes/sizeof sizes[0]);size++)for(scene=0;scene<4;scene++) {
        int cw=sizes[size][0],ch=sizes[size][1],native=profile>=PRESENT_PROFILE_AMIGA;
        play=scene!=0;retained=scene<2;w=320;h=200;
        matrix_config(profile,play,retained,one,policy,filter,aspect,cw,ch,w,h,0,0);
        if(scene==3) {
            if(native){(void)present_amiga_game_size(&w,&h);}
            else {w=640;h=480;}
            matrix_config(profile,play,0,one,policy,filter,aspect,cw,ch,w,h,0,0);
        }
        matrix_layout(&after);bounds(&after);cases++;
        matrix_crt(3840,2160,&lines,&period);
        CHECK(lines>0&&period>0,"CRT reference dimensions valid at every option combination");
        matrix_config(profile,play,retained,one,policy,filter,aspect,cw,ch,w,h,0,1);
        matrix_layout(&other);CHECK(same(&after,&other),"same canvas geometry unaffected by windowless ownership");
        if(native&&retained) {
            matrix_config(profile,0,1,one,policy,filter,aspect,cw,ch,w,h,0,0);matrix_layout(&before);
            CHECK(same(&after,&before),"retained startup remains stable through core play entry");
        }
        if(play&&one&&!(native&&retained))CHECK(after.an==after.ad,"1:1 gameplay uses square pixels despite aspect options");
        if(native&&scene==3&&one) {
            CHECK(w>=320&&w<=1360&&h>=200&&h<=808,"expanded native viewport stays within one original world");
            if(cw>=320&&ch>=200)CHECK((cw-after.sw<after.kx||w==1360)&&
                (ch-after.sh<after.ky||h==808),"only world-limited axes need borders beyond whole-step remainder");
        }
        if(native&&scene==3&&!one) {
            /* 2026-10-29: the page follows the window like DOS at the policy's own scale */
            CHECK(w>=320&&w<=1360&&h>=200&&h<=808,"followed native page stays within one original world");
            if(cw>=320&&ch>=200&&after.kx)CHECK((cw-after.sw<after.kx||w==1360)&&
                (ch-after.sh<after.ky||h==808),"followed native page fills the client but for one whole step");
            else if(cw>=320&&ch>=200)CHECK((cw-after.sw<=cw/w+1||w==1360)&&(ch-after.sh<=ch/h+1||h==808),
                "followed native page fills the client but for one logical pixel by fit");
        }
        if(size==2&&scene==2)raster(&after,lines,period);
    }
    for(profile=PRESENT_PROFILE_AMIGA;profile<=PRESENT_PROFILE_ATARI_ST;profile++) {
        matrix_config(profile,1,1,1,PRESENT_INTEGER,PRESENT_NEAREST,0,2560,1530,320,200,0,0);matrix_cache();
        matrix_config(profile,1,0,1,PRESENT_INTEGER,PRESENT_NEAREST,0,2560,1530,320,200,0,0);
        CHECK(matrix_due(),"same-size startup-to-gameplay successor invalidates layout");
        matrix_layout(&after);CHECK(after.sw==640&&after.sh==400,"reported client uses two-times native world threshold");
    }
    printf("display_matrix: %d configurations, %d assertions, %d failures\n",cases,checks,failures);
    printf("profiles=4 density=2 scaling=2 filters=2 aspect_masks=4 clients=17 scenes=4; CRT raster subset=128; windowless same-canvas geometry only\n");
    return failures?1:0;
}
