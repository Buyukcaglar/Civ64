/* Actual translated note/fonts/resources and USER/GDI, with controlled window,
 * palette, text tokens and input timing. No game loop, desktop UI or save. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "civ_core.h"
#include "civ_api.h"
#include "civ_frames.h"
#include "civ_layout.h"
#include "rt_api.h"
#include "rt_int.h"
#include "ne.h"
#include "dos.h"
#include "clock.h"
#include "queue.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"
#include "present.h"
#include "observe.h"
#include "host_headless.h"
static uint16_t note,background;
static int polls,drawn,before_colors,after_colors,failed,completed;
static uint8_t *before_pixels;
static W16Rect body_rect;
static jmp_buf ended;
static int colors(void){unsigned char seen[256]={0};int x,y,n=0;const uint8_t *s=w16_screen();
 for(y=body_rect.t;y<body_rect.b;y++)for(x=body_rect.l;x<body_rect.r;x++)
 if(x>=0&&x<W16_SCREEN_W&&y>=0&&y<W16_SCREEN_H)seen[s[y*W16_SCREEN_W+x]]=1;
 for(x=0;x<256;x++)n+=seen[x]!=0;return n;}
static int changed(void){int x,y,n=0;const uint8_t *s=w16_screen();
 for(y=body_rect.t;y<body_rect.b;y++)for(x=body_rect.l;x<body_rect.r;x++)
 if(x>=0&&x<W16_SCREEN_W&&y>=0&&y<W16_SCREEN_H&&s[y*W16_SCREEN_W+x]!=before_pixels[y*W16_SCREEN_W+x])n++;
 return n;}
static void event(void *ctx,const ObsEvent *e){(void)ctx;if(e->type==OBS_DLG_CREATE&&e->u.create.tmpl==135)note=e->hwnd;}
static void probe(void *ctx,const ObsProbe *p){(void)ctx;if(p->id==OBS_P_TextBoxSetup&&p->phase==OBS_ENTER){char s[512];unsigned i;vptr_t a=w16q_arg32(p,0);int ok;for(i=0;i<511;i++){s[i]=(char)w16q_rd8(a+i,&ok);if(!s[i])break;}s[i]=0;printf("BODY INPUT [%s]\n",s);}if(p->id==OBS_P_TextBoxDrawAndClose&&p->phase==OBS_EXIT&&p->ra==0x10e00655u){
 uint16_t h;W16qWnd w;for(h=w16q_wnd_first(note);h;h=w16q_wnd_next(h))if(w16q_wnd(h,&w)&&w.id==102)body_rect=w.wr;
 drawn=1;before_colors=colors();memcpy(before_pixels,w16_screen(),(size_t)W16_SCREEN_W*W16_SCREEN_H);printf("actual body draw: rect %d,%d..%d,%d colors %d\n",body_rect.l,body_rect.t,body_rect.r,body_rect.b,before_colors);}}
static void input(uint32_t tick){(void)tick;if(!drawn)return;polls++;
 if(polls==20||polls==40||polls==60){int n;
  (void)w16_MoveWindow(background,(int16_t)(polls==40?-3:3),0,(int16_t)(polls==40?590:620),(int16_t)(polls==40?390:420),1);
  n=changed();printf("background reflow %d: colors %d changed pixels %d\n",polls,colors(),n);if(n)failed++;
 }
 if(polls==200){int n=changed();after_colors=colors();printf("after actual message/paint dispatch: colors %d changed pixels %d\n",after_colors,n);if(n||before_colors<2||after_colors<2)failed++;(void)w16_queue_post(note,0x111u,101,0);}
 if(polls>2000){fprintf(stderr,"poll watchdog\n");longjmp(ended,4);}}
static void put(vptr_t p,const char *s){do{mem_wr8(p++,(uint8_t)*s);}while(*s++);}
static int16_t entry(uint32_t ra,uint16_t inst,uint16_t prev,vptr_t cmd,int16_t show)
{
 static const struct {const char *prefix,*key;uint32_t caller;} cases[]={
  {"HLP","FIRSTMOVE",0x10e007e1u},{"HLP","BUILDCITY",0x10e007e1u},{"HLP","MINING",0x10e007e1u},
  {"HLP","IRRIGATE",0x10e007e1u},{"HLP","ROAD",0x10e007e1u},{"HLP","HELP1",0x10e00048u},
  {"ERR","TRIREME",0x10e00842u},{"ERR","ZOC",0x10e00842u}};
 uint16_t bp=fr_enter(&FR_WinMain,ra),handle,sel;vptr_t prefix,key,title;int bg;unsigned c;
 (void)cmd;(void)show;mem_wr16(VA_g_hInstance,inst);
 stk_push16(prev);stk_push16(inst);(void)InitApplication(0x1008006du,inst,prev);stk_drop(4);
 {int off;stk_push32(DSTR(0xa4));printf("fonts %d\n",API_AddFontResource(0x10080120u,DSTR(0xa4)));CreateCivFonts(0x10080136u);
  for(off=0xb1;off<=0xe5;off+=13){vptr_t file=DSTR((uint16_t)off);stk_push32(file);printf("resource open %d\n",OpenResFile(0x1008013fu,file));stk_drop(4);}}
 DetectDisplayCaps(0x10080177u);InitGodPalette(0x1008018bu);InitGraphicsAndNameTables(0x10080190u);
 sel=vm_block_alloc(512,0x40,&handle);prefix=VM_PTR(sel,0);key=VM_PTR(sel,64);title=VM_PTR(sel,128);
 put(VM_PTR(sel,256),"#32770");put(VM_PTR(sel,300),"Background");background=w16_CreateWindow(VM_PTR(sel,256),VM_PTR(sel,300),0x90000000u,0,0,600,400,0,0,inst,0);
 put(title,"** Civilization Note **");bg=255;mem_wr16(VA_g_noPaletteDevice,1);
 before_pixels=host_alloc((size_t)W16_SCREEN_W*W16_SCREEN_H);
 w16_host_input_sync_fn=input;w16_host_start(W16_TIMING_SCRIPT);
 for(c=0;c<sizeof cases/sizeof cases[0];c++) {
 polls=drawn=before_colors=after_colors=0;put(prefix,cases[c].prefix);put(key,cases[c].key);
 printf("real ShowTextNoteDialog %s/%s\n",cases[c].prefix,cases[c].key);
 stk_push16(0);stk_push16(0);stk_push16((uint16_t)bg);stk_push16(14);stk_push16(216);stk_push32(title);stk_push32(key);stk_push32(prefix);
 ShowTextNoteDialog(cases[c].caller,prefix,key,title,216,14,(int16_t)bg,0,0);stk_drop(22);
 if(!drawn)failed++;completed++;printf("actual note returned; polls %d\n",polls);
 }host_free(before_pixels);before_pixels=NULL;cpu.ax=0;fr_leave(&FR_WinMain,bp);return 0;
}
int main(int argc,char **argv)
{
 NeFile ne;uint8_t *data;uint32_t size;int stop;ObsListener listener={event,probe,NULL};
 if(argc!=3)return 2;if(hh_read_file(argv[1],&data,&size))return 2;
 vm_init();if(ne_parse(&ne,data,size)||ne_load(&ne))return 2;
 hh_set_datadir(argv[2]);dos_init();w16_clock_reset(0);w16_queue_reset();w16_reset();present_reset();
 if(obs_init()||obs_listen(&listener))return 2;rt_winmain=entry;hh_exit_jmp=hh_fault_jmp=&ended;
 stop=setjmp(ended);if(!stop)rt_WinStartupEntry(0);
 printf("exit capture %d faults %d completed %d failed %d\n",stop,hh_fault_count,completed,failed);
 if(hh_fault_count)printf("FAULT %08x %08x %s\n",hh_fault_address,hh_fault_site,hh_fault_what);
 return hh_fault_count||completed!=8||failed?1:0;
}
