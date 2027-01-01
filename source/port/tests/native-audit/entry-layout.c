/* Actual layout functions, controlled scene/frame-origin queries; no host UI. */
#include <stdio.h>
#include <stdlib.h>
#include "present.h"
#include "scale.h"
void entry_config(int,int,int,int,int,int,int,int);
void entry_layout(PresentLayout *);
void entry_cache(void);
int entry_due(void);
void *host_alloc(size_t n){return calloc(1,n?n:1);}
void host_free(void *p){free(p);}
static int checks,failures;
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
static int same(const PresentLayout *a,const PresentLayout *b)
{return a->sw==b->sw&&a->sh==b->sh&&a->ox==b->ox&&a->oy==b->oy;}
int main(void)
{
    const int sizes[][2]={{2560,1530},{1920,1080},{640,480},{319,199}};
    int p,a,k,size;PresentLayout before,after,expect;
    for(p=PRESENT_PROFILE_AMIGA;p<=PRESENT_PROFILE_ATARI_ST;p++)
    for(a=0;a<=1;a++)for(k=0;k<=1;k++)for(size=0;size<4;size++) {
        int cw=sizes[size][0],ch=sizes[size][1];
        entry_config(p,0,1,1,k,a,cw,ch);entry_layout(&before);
        entry_config(p,1,1,1,k,a,cw,ch);entry_layout(&after);
        CHECK(same(&before,&after),"retained startup frame keeps scale and position when core enters play");
        present_layout_compute(&expect,cw,ch,320,200,k,PRESENT_NEAREST,a);
        CHECK(same(&after,&expect),"retained frame follows selected startup aspect and scaling policy");
    }
    for(p=PRESENT_PROFILE_AMIGA;p<=PRESENT_PROFILE_ATARI_ST;p++) {
        entry_config(p,1,1,1,PRESENT_INTEGER,0,2560,1530);entry_cache();
        entry_config(p,1,0,1,PRESENT_INTEGER,0,2560,1530);
        CHECK(entry_due(),"handoff to same-sized native scene invalidates cached layout");
        entry_layout(&after);CHECK(after.sw==640&&after.sh==400,"actual native gameplay retains its two-times whole-step policy");
    }
    for(p=PRESENT_PROFILE_WINDOWS;p<=PRESENT_PROFILE_DOS;p++) {
        entry_config(p,1,1,1,PRESENT_INTEGER,1,2560,1530);entry_layout(&after);
        CHECK(after.sw==320&&after.sh==200,"Windows and DOS core gameplay density remains unchanged");
    }
    printf("native_entry_layout: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
