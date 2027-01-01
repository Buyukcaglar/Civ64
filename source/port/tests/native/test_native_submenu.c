/* Actual modal + native popup owner: nesting must preserve the root pixels/hits. */
#define TEST_REAL_POPUP 1
#define TEST_OVERLAY_STAGE 1
#define main native_modal_fixture_unused_main
#include "test_native_modal.c"
#undef main

static const char *const core_titles[]={"File","Edit","Orders","Advisors","World","Civilopedia","City","Help"};
static const char *const file_titles[]={"Save Game","","Tax Rate","Luxuries","Find City","Options","","Revolution","","Retire","Quit"};
static const unsigned file_flags[]={1,0x800,0,0,0,0x10,0x800,0,0x800,8,0};
static const char *const option_titles[]={"Auto Save","Enemy Moves","","Advanced","","Done"};
static const unsigned option_flags[]={8,2,0x800,0x10,0x800,0};
static const char *const advanced_titles[]={"Animation","","Music"};
static const unsigned advanced_flags[]={8,0x800,1};
static const W16Rect bar_rects[]={{20,0,55,18},{60,0,95,18},{100,0,148,18},{155,0,235,18},{240,0,290,18},{295,0,390,18},{395,0,440,18},{445,0,495,18}};
const uint8_t *pamiga_assets_string(const PamigaAssets *a,unsigned bank,uint32_t off,uint32_t *n)
{static const unsigned offsets[]={0x158,0x15e,0x166,0x170,0x178};static const char *const labels[]={"Game","Orders","Advisors","World","Civilopedia"};const char *s="City Name...";unsigned i;(void)a;if(bank==4)for(i=0;i<5;i++)if(off==offsets[i])s=labels[i];*n=(uint32_t)strlen(s);return (const uint8_t *)s;}
int w16q_menu_bar(uint16_t h,uint16_t *menu,W16Rect *bar,W16Rect *items,int max)
{int i;if(h!=1)return 0;*menu=10;*bar=(W16Rect){0,0,512,18};for(i=0;i<8&&i<max;i++)items[i]=bar_rects[i];return 8;}
int w16q_menu_item(uint16_t menu,int i,W16qMenuItem *item)
{const char *s;unsigned flags=0;int count;memset(item,0,sizeof *item);
 if(menu==10){if(i<0||i>=8)return 0;s=core_titles[i];item->rect=bar_rects[i];}
 else {count=menu==200?11:menu==201?6:menu==301?3:0;if(i<0||i>=count)return 0;s=menu==200?file_titles[i]:menu==201?option_titles[i]:advanced_titles[i];flags=menu==200?file_flags[i]:menu==201?option_flags[i]:advanced_flags[i];item->rect=(W16Rect){(int16_t)(20+(menu==301?2:menu%100)*150),(int16_t)(100+18*i),(int16_t)(160+(menu==301?2:menu%100)*150),(int16_t)(118+18*i)};}
 strcpy(item->text,s);item->flags=(uint16_t)flags;item->has_rect=1;item->id=(uint16_t)(menu+i);return 1;}
static void tracking_depth(int depth)
{popup_open=1;memset(&popup,0,sizeof popup);popup.hwnd=1;popup.depth=(int16_t)depth;popup.lv[0].hmenu=10;popup.lv[0].n=8;popup.lv[0].sel=1;popup.lv[0].sel_rect=bar_rects[0];popup.lv[1].hmenu=200;popup.lv[1].n=11;popup.lv[1].sel=5;popup.lv[2].hmenu=201;popup.lv[2].n=6;popup.lv[2].sel=3;popup.lv[3].hmenu=301;popup.lv[3].n=3;popup.lv[3].sel=0;}
static int same_root_strip(const PamigaCanvas *a,const PamigaCanvas *b,const PamigaMenu *root)
{int x,y;for(y=root->y;y<=root->y+root->height+2;y++)for(x=root->x;x<64&&x<=root->x+root->width+2;x++)if(a->pixels[(unsigned)y*a->width+(unsigned)x]!=b->pixels[(unsigned)y*b->width+(unsigned)x])return 0;return 1;}
static void mapped(PamigaModal *m,int x,int y,const W16qMenuItem *item,const char *why)
{HostEvent e,out[4];int n;memset(&e,0,sizeof e);e.type=HOST_EV_MOUSEMOVE;e.frame=PI_FRAME_AMIGA;e.x=(int16_t)x;e.y=(int16_t)y;n=pamiga_modal_filter(m,&e,out,4);CHECK(n==1&&out[0].frame==0&&out[0].x==(item->rect.l+item->rect.r)/2&&out[0].y==(item->rect.t+item->rect.b)/2,why);}
static int native_submenu_locate(PamigaModal *m,uint16_t menu,int index,int *px,int *py)
{W16qMenuItem item;HostEvent e,out[1];int x,y;(void)w16q_menu_item(menu,index,&item);memset(&e,0,sizeof e);e.type=HOST_EV_MOUSEMOVE;e.frame=PI_FRAME_AMIGA;for(y=8;y<200;y++)for(x=0;x<320;x++){e.x=(int16_t)x;e.y=(int16_t)y;if(pamiga_modal_menu_point(m,&e,out,1)==1&&out[0].x==(item.rect.l+item.rect.r)/2&&out[0].y==(item.rect.t+item.rect.b)/2){*px=x;*py=y;return 1;}}return 0;}
static void run_case(int width,int height)
{PamigaModal modal;PamigaPopup root;PamigaCanvas parent,native;W16qMenuItem item;int depth,line;
 memset(&root,0,sizeof root);CHECK(pamiga_modal_init(&modal,(PamigaAssets *)&fixture),"actual modal initializes");CHECK(pamiga_canvas_init(&parent,(unsigned)width,(unsigned)height)&&pamiga_canvas_init(&native,320,200),"expanded parent and native root pages initialize");pamiga_canvas_fill(&parent,0,0,(int16_t)width,(int16_t)height,6);pamiga_canvas_palette(&parent,atlas.rgb);
 setup(&modal,0,0);modal.popup_parent=&parent;modal.map_popup_owned=1;tracking_depth(1);CHECK(pamiga_popup_read(&root,(PamigaAssets *)&fixture,1)==1,"actual root builder admits File with separators");CHECK(root.menu.lines==11&&root.menu.items==8&&root.positions[4]==5,"native root retains separator lines and semantic item positions");CHECK(root.menu.line[1].item<0&&root.menu.line[6].item<0&&root.menu.line[8].item<0,"all three File separators have native blank rows");
 CHECK((root.menu.disabled&1u)&&root.menu.text[root.menu.line[9].offset]=='^',"root builder preserves disabled and checked source flags");
 CHECK(pamiga_canvas_capture(&native,&parent,PAMIGA_ANCHOR_ROOT),"native root captures same clean full parent");pamiga_popup_draw(&root,&native,&atlas);
 CHECK(!pamiga_modal_draw(&modal)&&!pamiga_modal_popup_ready(),"map owner retains first-level native root");
 for(depth=2;depth<=3;depth++){
  tracking_depth(depth);CHECK(pamiga_popup_read(&root,(PamigaAssets *)&fixture,1)==-1,"public map popup API retains depth-one admission");CHECK(pamiga_modal_draw(&modal)&&pamiga_modal_popup_ready(),"common owner claims nested popup");CHECK(same_root_strip(&native,pamiga_modal_canvas(&modal),&root.menu),"opening deeper submenu preserves unoccluded native root pixels including checks and disabled rows");
  for(line=0;line<root.menu.lines;line++){(void)w16q_menu_item(200,line,&item);mapped(&modal,root.menu.x+8,root.menu.y+5+line*root.menu.row_height,&item,(item.flags&0x800)?"root separator maps to its original core rectangle instead of an adjacent command":"root row keeps native geometry while submenu is open");}
  for(line=0;line<6;line++){int x=-1,y=-1;(void)w16q_menu_item(201,line,&item);(void)native_submenu_locate(&modal,201,line,&x,&y);mapped(&modal,x,y,&item,(item.flags&0x800)?"nested child separator retains its source row and rectangle":"nested child row preserves original spacing after separators");}
  if(depth==3)for(line=0;line<3;line++){int x=-1,y=-1;(void)w16q_menu_item(301,line,&item);(void)native_submenu_locate(&modal,301,line,&x,&y);mapped(&modal,x,y,&item,"third popup level preserves complete source rows");}
 }
 tracking_depth(1);CHECK(pamiga_popup_read(&root,(PamigaAssets *)&fixture,1)==1,"native root returns after nested close");CHECK(!pamiga_modal_draw(&modal),"modal hands back to map root after nested close");
 pamiga_canvas_free(&native);pamiga_canvas_free(&parent);pamiga_modal_free(&modal);
}
#ifndef TEST_HANDOFF
int main(void){atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,7,64000);font.height=8;run_case(320,200);run_case(600,400);printf("native_submenu %s: %d checks, %d failures\n",
#ifdef TEST_ATARI
 "Atari",
#else
 "Amiga",
#endif
 checks,failures);host_free(atlas.pixels);return failures?1:0;}
#endif
