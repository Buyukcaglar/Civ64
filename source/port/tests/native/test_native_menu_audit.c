/* Actual MENU128 resources + native fonts/assets + popup/modal APIs, no UI. */
#define TEST_REAL_POPUP 1
#define TEST_REAL_ASSETS 1
#define TEST_OVERLAY_STAGE 1
#define main native_modal_fixture_unused_main
#include "test_native_modal.c"
#undef main
#include "actual-menu128.h"
static const W16Rect audit_bars[]={{20,0,55,18},{60,0,95,18},{100,0,148,18},{155,0,235,18},{240,0,290,18},{295,0,390,18},{395,0,440,18},{445,0,495,18}};
static PamigaAssets *assets;
static int heading;
static int stress_n=22,stress_long;
static int read_file(void *ctx,const char *name,uint8_t *dst,uint32_t cap)
{char path[1024];FILE *f;long n;int result;(void)snprintf(path,sizeof path,"%s/%s",(const char *)ctx,name);f=fopen(path,"rb");if(!f)return -1;if(fseek(f,0,SEEK_END)||((n=ftell(f))<0)||fseek(f,0,SEEK_SET)){fclose(f);return -1;}result=(int)n;if(dst&&(cap<(uint32_t)n||fread(dst,1,(size_t)n,f)!=(size_t)n))result=-1;fclose(f);return result;}
int w16q_menu_bar(uint16_t h,uint16_t *menu,W16Rect *bar,W16Rect *items,int max)
{int i;if(h!=1)return 0;*menu=10;*bar=(W16Rect){0,0,512,18};for(i=0;i<8&&i<max;i++)items[i]=audit_bars[i];return 8;}
int w16q_menu_item(uint16_t h,int i,W16qMenuItem *o)
{int n;const AuditResourceItem *a=audit_resource(h,&n);memset(o,0,sizeof *o);if(h==900||h==901){if(i<0||i>=stress_n)return 0;if(stress_long){memset(o->text,'W',63);o->text[63]=0;}else (void)snprintf(o->text,sizeof o->text,"Stress %02d",i);o->id=(uint16_t)(9000+i);o->flags=(uint16_t)(i%5==4?0x800:i%3==0?8:i%3==1?1:0);o->rect=(W16Rect){(int16_t)(h==900?500:700),(int16_t)(30+14*i),(int16_t)(h==900?680:880),(int16_t)(44+14*i)};o->has_rect=1;return 1;}if(!a||i<0||i>=n)return 0;strcpy(o->raw,a[i].raw);strcpy(o->text,a[i].text);o->id=(uint16_t)a[i].id;o->flags=(uint16_t)a[i].flags;o->has_rect=1;o->rect=h==10?audit_bars[i]:(W16Rect){(int16_t)(h==500?300:20),(int16_t)(30+14*i),(int16_t)(h==500?480:180),(int16_t)(44+14*i)};return 1;}
static void state(int depth){int n;ObsEvent e;popup_open=1;memset(&popup,0,sizeof popup);popup.hwnd=1;popup.depth=(int16_t)depth;popup.lv[0].hmenu=10;popup.lv[0].n=8;popup.lv[0].sel=(int16_t)(heading+1);popup.lv[0].sel_rect=audit_bars[heading];popup.lv[1].hmenu=(uint16_t)(200+heading);(void)audit_resource((unsigned)(200+heading),&n);popup.lv[1].n=(int16_t)n;popup.lv[1].sel=(int16_t)(depth>1?5:0);popup.lv[2].hmenu=500;popup.lv[2].n=8;popup.lv[2].sel=0;memset(&e,0,sizeof e);e.type=OBS_MENU_TRACK;e.hwnd=1;e.u.menu.item=1;pamiga_modal_event(&e);}
static int is_center(const HostEvent *o,const W16qMenuItem *item){return o->x==(item->rect.l+item->rect.r)/2&&o->y==(item->rect.t+item->rect.b)/2;}
static int row_visible(PamigaModal *m,uint16_t h,int index)
{HostEvent e,o[1];W16qMenuItem item;int x,y;(void)w16q_menu_item(h,index,&item);memset(&e,0,sizeof e);e.type=HOST_EV_MOUSEMOVE;e.frame=PI_FRAME_AMIGA;for(y=8;y<200;y+=2)for(x=0;x<320;x+=2){e.x=(int16_t)x;e.y=(int16_t)y;if(pamiga_modal_menu_point(m,&e,o,1)==1&&is_center(o,&item))return 1;}return 0;}
static int black(const PamigaCanvas *c,int x,int y){return c->pixels[(unsigned)y*c->width+(unsigned)x]==0;}
static int child_frame(const PamigaCanvas *c,const PamigaPopup *root,W16Rect *r)
{int x,y,xx,yy,k;for(y=8;y<190;y++)for(x=0;x<300;x++){if(!black(c,x,y))continue;for(xx=x;xx<320&&black(c,xx,y);xx++);if(xx-x<24)continue;xx--;if(root->active&&x==root->menu.x&&y==root->menu.y)continue;for(yy=y+1;yy<200&&black(c,x,yy)&&black(c,xx,yy);yy++){if(yy-y<10)continue;for(k=x;k<=xx&&black(c,k,yy);k++);if(k>xx){*r=(W16Rect){(int16_t)x,(int16_t)y,(int16_t)(xx+1),(int16_t)(yy+1)};return 1;}}}return 0;}
static void covered_parent(PamigaModal *m,const PamigaPopup *root)
{W16Rect r;HostEvent e,o[1];W16qMenuItem item;int found=child_frame(pamiga_modal_canvas(m),root,&r),x,y,i,leaks=0;CHECK(found,"actual child frame remains completely inside native page");if(!found)return;if(pamiga_canvas_peek((PamigaCanvas *)pamiga_modal_canvas(m))->w==320)printf("CHILD heading=%d frame=%d,%d..%d,%d\n",heading,r.l,r.t,r.r,r.b);memset(&e,0,sizeof e);e.type=HOST_EV_MOUSEMOVE;e.frame=PI_FRAME_AMIGA;for(y=r.t;y<r.b;y++)for(x=r.l;x<r.r;x++){e.x=(int16_t)x;e.y=(int16_t)y;if(pamiga_modal_menu_point(m,&e,o,1)!=1)continue;for(i=0;i<popup.lv[1].n;i++)if(w16q_menu_item(popup.lv[1].hmenu,i,&item)&&is_center(o,&item)){leaks++;break;}}if(leaks)printf("COVER heading=%d child=%d,%d..%d,%d parent-hit-pixels=%d\n",heading,r.l,r.t,r.r,r.b,leaks);CHECK(!leaks,"every covered child-frame pixel blocks underlying parent commands");}
static void audit_root(int width,int height,int core)
{PamigaModal m;PamigaCanvas parent;PamigaPopup native;const PresentFrame *frame;int n,i,kind=-1,root_result;const AuditResourceItem *items;heading=core;items=audit_resource((unsigned)(200+core),&n);memset(&native,0,sizeof native);CHECK(pamiga_modal_init(&m,assets)&&pamiga_canvas_init(&parent,(unsigned)width,(unsigned)height),"real-asset menu owners initialize");pamiga_canvas_palette(&parent,atlas.rgb);pamiga_canvas_fill(&parent,0,0,(int16_t)width,(int16_t)height,6);setup(&m,0,0);m.popup_parent=&parent;state(1);root_result=pamiga_popup_read(&native,assets,1);for(i=0;i<5;i++)if(!strcmp(audit_menu_10[core].text,pamiga_bar_name(i)))kind=i;CHECK(root_result==(kind<0?-1:1),"all eight core headings have explicit native-or-generic admission");CHECK(pamiga_modal_draw(&m),"actual root owner draws complete source menu");frame=pamiga_canvas_peek((PamigaCanvas *)pamiga_modal_canvas(&m));CHECK(frame&&frame->w==width&&frame->h==height,"fixed scene preserves full expanded parent extent");
 if(width==320&&root_result==1)printf("ROOT heading=%s x=%d y=%d width=%d height=%d rows=%u items=%u font=%u\n",audit_menu_10[core].text,native.menu.x,native.menu.y,native.menu.width,native.menu.height,native.menu.lines,native.menu.items,pamiga_assets_font(assets,1)->height);
 for(i=0;i<n;i++){if(core==3&&(items[i].flags&0x800u))continue;CHECK(row_visible(&m,(uint16_t)(200+core),i),"every source root command/separator retains a current mapped row");}
 if(core==3){CHECK(native.menu.lines==6&&native.menu.items==6,"six native Advisor rows omit only the core separator");for(i=0;i<6;i++){W16qMenuItem it;(void)w16q_menu_item(203,native.positions[i],&it);CHECK(it.id==401+i,"native Advisor line maps by semantic401..406 command");}}
 if(root_result==1){W16qMenuItem it;int16_t x,y;(void)w16q_menu_item((uint16_t)(200+core),0,&it);(void)pamiga_popup_point(&native,native.menu.x,native.menu.y,&x,&y);CHECK(x==19&&y==29,"native popup frame maps to neutral source frame corner instead of outside");}
 for(i=0;i<5;i++){int raw=i==0?0:i+1,w=pamiga_bar_width(assets,i);HostEvent e,o[1];W16qMenuItem it;CHECK(w>0&&pamiga_bar_origin(i)+w<=320&&pamiga_bar_hit(assets,pamiga_bar_origin(i)+w-1)==i,"actual native final bar glyph fits and resolves its own heading");memset(&e,0,sizeof e);e.type=HOST_EV_MOUSEMOVE;e.frame=PI_FRAME_AMIGA;e.x=(int16_t)(pamiga_bar_origin(i)+w-1);e.y=2;(void)w16q_menu_item(10,raw,&it);CHECK(pamiga_modal_menu_point(&m,&e,o,1)==1&&is_center(o,&it),"actual final bar glyph routes to corresponding eight-title core rectangle");}
 if(core==0){HostEvent e,o[1];W16qMenuItem first;state(2);CHECK(pamiga_modal_draw(&m),"actual File Options child draws");for(i=0;i<8;i++)CHECK(row_visible(&m,500,i),"all eight actual Options commands have visible mapped rows");covered_parent(&m,&native);memset(&e,0,sizeof e);e.type=HOST_EV_MOUSEMOVE;e.frame=PI_FRAME_AMIGA;e.x=(int16_t)(native.menu.x+native.menu.width+5);e.y=(int16_t)(native.menu.y+4+5*native.menu.row_height+native.menu.row_height/2);(void)w16q_menu_item(500,0,&first);CHECK(pamiga_modal_menu_point(&m,&e,o,1)==1&&is_center(o,&first),"horizontal entry from actual Options parent row reaches first child row");}
 pamiga_canvas_free(&parent);pamiga_modal_free(&m);}
static void stress(int width,int height){PamigaModal m;PamigaCanvas parent;int i;heading=0;CHECK(pamiga_modal_init(&m,assets)&&pamiga_canvas_init(&parent,(unsigned)width,(unsigned)height),"bounded synthetic depth/capacity owners initialize");setup(&m,0,0);m.popup_parent=&parent;state(3);popup.lv[2].hmenu=900;popup.lv[2].n=22;popup.lv[2].sel=21;popup.lv[3].hmenu=901;popup.lv[3].n=22;popup.lv[3].sel=0;stress_n=22;stress_long=0;CHECK(pamiga_modal_draw(&m),"three complete22-row levels admit when full content fits");for(i=0;i<22;i++)CHECK(row_visible(&m,901,i),"deepest level retains every row including last and separators");state(2);popup.lv[2].hmenu=900;popup.lv[2].n=23;stress_n=23;CHECK(!pamiga_modal_draw(&m),"oversized23-row child retains core fallback instead of truncation");popup.lv[2].n=32;stress_n=32;CHECK(!pamiga_modal_draw(&m),"oversized32-row child retains core fallback instead of truncation");popup.lv[2].n=1;stress_n=1;stress_long=1;CHECK(!pamiga_modal_draw(&m),"real-font overflowing child label retains core fallback instead of clipping");stress_long=0;pamiga_canvas_free(&parent);pamiga_modal_free(&m);}
int main(int argc,char **argv){char error[256];int i,k;static const int size[][2]={{320,200},{600,400},{1280,764},{1360,808}};
 /* argv[1]: the edition's data folder; default the local reference copy */
#ifdef TEST_ATARI
 const char *path=argc>1?argv[1]:"C:/civ64-work/_references/atarist/data";
#else
 const char *path=argc>1?argv[1]:"C:/civ64-work/_references/amiga/data";
#endif
 assets=pamiga_assets_open(read_file,(void *)path,error,sizeof error);if(!assets){printf("RESOURCE FAILURE %s\n",error);return 3;}
#ifdef TEST_ATARI
 patari_assets_activate(assets);
#endif
 atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,7,64000);{const AmigaImage *im=pamiga_assets_image(assets,"back0a.pix");if(im)memcpy(atlas.rgb,im->rgb,sizeof atlas.rgb);}for(k=0;k<4;k++){for(i=0;i<8;i++)audit_root(size[k][0],size[k][1],i);stress(size[k][0],size[k][1]);}
 printf("native_menu_audit %s: %d checks, %d failures\n",
#ifdef TEST_ATARI
 "Atari",
#else
 "Amiga",
#endif
 checks,failures);pamiga_assets_close(assets);host_free(atlas.pixels);return failures?1:0;}
