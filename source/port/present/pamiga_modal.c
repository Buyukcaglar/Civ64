/* Native common menu/dialog coverage, including the Civ64-only messages which
 * have no individual Amiga scene. Source and explicit adaptations are recorded
 * in docs/amiga-modal-source-contract.md. No emulated writes/direct posting. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "present.h"
#include "dos/pdos_charmap.h"
#include "pamiga_profile.h"
#include "pamiga_modal.h"
#include "pamiga_fx.h"
#include "pamiga_place.h"
#include "pamiga_core.h"

enum { M_NONE=0,M_MENU,M_FORM,M_CUSTOM,M_DISCOVERY,M_STACK,M_POPUP,M_QUIZ };
enum { H_OPTION=1,H_CONTROL,H_EDIT,H_LIST,H_PREV,H_NEXT,H_CUSTOM,H_STACK,H_ACK,H_POPUP,H_BAR,H_HELP };
typedef struct ModalMenu {
    int valid,ready,n,selected,page,core_selected,picture,list_only,required_target,origin_valid,origin_x,origin_y,status_place;
    uint16_t window;
    uint32_t disabled,polls;
    char title[2048],item[24][256];
} ModalMenu;
typedef struct ModalWindow {
    uint16_t window,tmpl;
    char title[256],body[8192],note_key[128];
    int page,selected,custom_row,body_ready,button_page,parent_ready,note_kind,note_rows,note_page_drawn,edit_ready;
} ModalWindow;
typedef struct ModalHit {
    int kind,index,x,y,w,h,disabled;
    uint16_t control;
    W16Rect core;
} ModalHit;
typedef struct ModalNote {
    char title[256],name[128],prefix[64];
    int kind;
} ModalNote;
static struct {
    PamigaModal *owner;
    ModalMenu menu[PAMIGA_MODAL_DEPTH];
    ModalMenu quiz_last;
    ModalWindow window[32];
    int depth,form_count,mode,ready,menu_index,nhit,selected,drag,mouse,drag_mode,drag_depth;
    int open_depth;
    int text_depth,text_x[PAMIGA_MODAL_DEPTH],text_y[PAMIGA_MODAL_DEPTH];
    uint32_t text_ra[PAMIGA_MODAL_DEPTH];
    int note_depth,note_open[PAMIGA_MODAL_DEPTH];
    ModalNote note[PAMIGA_MODAL_DEPTH];
    uint16_t note_window[PAMIGA_MODAL_DEPTH];
    int leader_depth,target_depth;
    int city_name_depth,name_captured,name_valid,name_blink;
    int edit_begin,edit_end;
    int16_t edit_x[256];
    uint16_t drag_window;
    uint16_t active,edit,list;
    int list_count,list_selected,list_top,list_page_size,unit_civ,unit_first,unit_selected;
    int custom_depth,discovery_depth,discovery_player,quiz_depth,quiz_first,quiz_wait,quiz_verdict,discovery_wait,quiz_target,discovery_target,modern;
    uint32_t params,serial,draw_serial;
    int pending,action,stage,wait_value,wait_serial;
    uint16_t pending_window;
    uint16_t pending_edit;
    uint64_t due,expires;
    uint8_t keys[256],pass_keys[256];
    uint16_t pass_window[256],pass_edit[256];
    uint8_t pass_mode[256];
    uint32_t popup_serial,popup_snapshot_serial,pass_serial[256];
    int pass_mouse;
    int16_t pass_x[2],pass_y[2];
    uint16_t pass_menu_window[2];
    uint32_t pass_menu_serial[2];
#if CIV_OBSERVER
    ModalHit hit[W16Q_MENU_LEVELS*24+8];
    W16qMenu popup;
    W16qEdit edit_state,name_edit;
    W16Rect name_window;
    int32_t name_screen_w,name_screen_h;
#else
    ModalHit hit[64];
#endif
    char quiz_intro[8192],quiz_hint[128];
    int discovery_fade;
    uint16_t discovery_window;
    uint64_t discovery_start;
    int quiz_fade;
    uint64_t quiz_fade_start;
    uint8_t quiz_fade_rgb[768];
} g;

int pamiga_modal_init(PamigaModal *m,const PamigaAssets *assets)
{
    unsigned i;if(!m||!assets)return 0;memset(m,0,sizeof *m);m->assets=assets;g.owner=m;
    if(!pamiga_map_art_init(&m->map,assets)||!pamiga_canvas_init(&m->canvas,320,200)||
       !pamiga_canvas_init(&m->base,320,200)||!pamiga_canvas_init(&m->transition,320,200)||
       !pamiga_canvas_init(&m->popup_base,320,200))return 0;
    /* A source/error dialog may precede the first native background. Keep its
     * common frame legible instead of inheriting an all-zero initial palette. */
    pamiga_canvas_palette(&m->base,m->map.palette->rgb);
    for(i=0;i<PAMIGA_MODAL_DEPTH;i++)if(!pamiga_canvas_init(&m->stack[i],320,200))return 0;
    return 1;
}
void pamiga_modal_free(PamigaModal *m)
{
    unsigned i;if(!m)return;pamiga_canvas_free(&m->canvas);pamiga_canvas_free(&m->base);pamiga_canvas_free(&m->transition);
    pamiga_canvas_free(&m->popup_base);
    pamiga_canvas_free(&m->name_base);pamiga_canvas_free(&m->name_overlay);
    for(i=0;i<PAMIGA_MODAL_DEPTH;i++)pamiga_canvas_free(&m->opening[i]);
    for(i=0;i<32;i++)pamiga_canvas_free(&m->window_base[i]);
    for(i=0;i<PAMIGA_MODAL_DEPTH;i++)pamiga_canvas_free(&m->stack[i]);memset(m,0,sizeof *m);
    if(g.owner==m)g.owner=NULL;
}
void pamiga_modal_reset(void)
{
    PamigaModal *m=g.owner;memset(&g,0,sizeof g);g.owner=m;g.drag=g.pending=-1;
    g.quiz_target=g.discovery_target=g.unit_selected=-1;
    if(m){unsigned i;m->name_display=0;m->scene_window=0;m->popup_parent=NULL;m->map_popup_owned=0;
        for(i=0;i<PAMIGA_MODAL_DEPTH;i++)pamiga_canvas_free(&m->opening[i]);
        for(i=0;i<32;i++)pamiga_canvas_free(&m->window_base[i]);}
    if(m&&m->map.palette){pamiga_canvas_palette(&m->base,m->map.palette->rgb);pamiga_canvas_fill(&m->base,0,0,320,200,0);}
}
PamigaCanvas *pamiga_modal_canvas(PamigaModal *m)
{return g.ready&&m==g.owner?&m->canvas:NULL;}
#if CIV_OBSERVER
static uint32_t near_add(uint32_t p,unsigned n){return (p&0xffff0000u)|((p+n)&65535u);}
static int raw(uint32_t p,char *s,unsigned cap)
{
    unsigned i;int ok=1;if(!cap)return 0;
    for(i=0;i<cap;i++){s[i]=(char)w16q_rd8((vptr_t)near_add(p,i),&ok);if(!ok){s[0]=0;return 0;}if(!s[i])return 1;}
    s[0]=0;return 0;
}
static void fold(char *dst,unsigned cap,const char *src)
{
    unsigned used=0,i;if(!cap)return;
    for(i=0;src[i];i++) {
        const char *p;size_t n;
        if(src[i]=='\r'||src[i]=='\n') {
            if(used+1>=cap)break;dst[used++]='\n';if(src[i]=='\r'&&src[i+1]=='\n')i++;continue;
        }
        p=pdos_fold_byte((uint8_t)src[i]);n=strlen(p);if(n>=cap-used)break;
        memcpy(dst+used,p,n);used+=(unsigned)n;
    }dst[used]=0;
}
static void copy(PamigaCanvas *dst,const PamigaCanvas *src)
{
    (void)pamiga_canvas_capture(dst,src,PAMIGA_ANCHOR_CENTER);
}
static ModalWindow *window(uint16_t h)
{
    int i;for(i=0;i<32;i++)if(g.window[i].window==h)return &g.window[i];return NULL;
}
static const PamigaCanvas *window_background(PamigaModal *m,const ModalWindow *v)
{return v&&v->parent_ready?&m->window_base[v-g.window]:&m->base;}
/* Source-page anchors are clamped by the complete frame, preserving the
 * caller's odd/even y convention. The adaptive-map helper subsequently moves
 * this local page as a unit, so pixels and hit coordinates cannot diverge. */
static void source_place(int *x,int *y,int width,int height)
{
    int parity=*y&1;
    if(*x>320-width)*x=320-width;if(*x<0)*x=0;
    if(*y>200-height)*y=200-height;
    if((*y&1)!=parity)(*y)--;if(*y<0)*y=0;
}
static int menu_place(PamigaModal *m,const ModalMenu *a,int x,int y,int width,int height)
{
    return pamiga_place_dialog(&m->canvas,&m->stack[g.menu_index],a->window,x,y,width,height,
                              a->status_place?PAMIGA_PLACE_STATUS:PAMIGA_PLACE_WINDOW);
}
static int store_parent(PamigaCanvas *dst,const PamigaCanvas *src)
{
    if(!dst->pixels&&!pamiga_canvas_init(dst,320,200))return 0;
    return pamiga_canvas_capture(dst,src,PAMIGA_ANCHOR_CENTER);
}
static uint16_t control(uint16_t parent,unsigned id)
{
    uint16_t h;int n=0;for(h=w16q_wnd_first(parent);h&&n++<128;h=w16q_wnd_next(h)) {
        W16qWnd w;if(w16q_wnd(h,&w)&&w.id==id)return h;
    }return 0;
}
static int active(uint16_t h)
{W16qWnd w;return h&&w16q_active()==h&&w16q_wnd(h,&w)&&w.shown&&w.enabled;}
static int class_is(const char *a,const char *b)
{
    unsigned x,y;do{x=(unsigned char)*a++;y=(unsigned char)*b++;if(x>='a'&&x<='z')x-=32;if(y>='a'&&y<='z')y-=32;if(x!=y)return 0;}while(x);return 1;
}
static uint16_t cancel_control(uint16_t h)
{
    ModalWindow *v=window(h);uint16_t ctl=control(h,v&&v->tmpl==133?103u:102u);W16qWnd w;
    return ctl&&w16q_wnd(ctl,&w)&&class_is(w.cls,"BUTTON")?ctl:0;
}
static uint16_t help_control(uint16_t h)
{
    unsigned id;for(id=102;id<=103;id++) {
        uint16_t ctl=control(h,id);W16qWnd w;const char *p;
        if(!ctl||!w16q_wnd(ctl,&w)||!w.shown||!w.enabled||!class_is(w.cls,"BUTTON"))continue;
        p=w.text;if(*p=='&')p++;if(class_is(p,"Help"))return ctl;
    }return 0;
}
static void text(PamigaModal *m,const AmigaFont *f,const char *s,int x,int y,int pen)
{pamiga_canvas_text(&m->canvas,f,(int16_t)x,(int16_t)y,(const uint8_t *)s,(uint32_t)strlen(s),(uint8_t)pen,7,0);}
static void native_frame(PamigaModal *m,int x,int y,int w,int h)
{
    const AmigaImage *im=pamiga_assets_image(m->assets,"sp299.pix");int ix,iy;
    for(iy=0;iy<h;iy+=16)for(ix=0;ix<w;ix+=32)
        pamiga_canvas_image(&m->canvas,im,288,120,(int16_t)(w-ix<32?w-ix:32),
                           (int16_t)(h-iy<16?h-iy:16),(int16_t)(x+1+ix),(int16_t)(y+1+iy),0);
    pamiga_menu_frame(&m->canvas,(int16_t)x,(int16_t)y,(int16_t)w,(int16_t)h,0);
}
static ModalHit *hit(int kind,int index,uint16_t ctl,int x,int y,int w,int h,int disabled)
{
    ModalHit *r;if(g.nhit>=(int)(sizeof g.hit/sizeof g.hit[0]))return NULL;r=&g.hit[g.nhit++];memset(r,0,sizeof *r);
    r->kind=kind;r->index=index;r->control=ctl;r->x=x;r->y=y;r->w=w;r->h=h;r->disabled=disabled;return r;
}
static int point(int x,int y)
{
    int i;for(i=g.nhit-1;i>=0;i--){ModalHit *h=&g.hit[i];if(x>=h->x&&x<h->x+h->w&&y>=h->y&&y<h->y+h->h)return i;}return -1;
}
static void button(PamigaModal *m,const char *s,int kind,int index,uint16_t ctl,int x,int y,int w,int disabled)
{
    const AmigaFont *f=pamiga_assets_font(m->assets,1);int tw=pamiga_text_width(f,(const uint8_t *)s,(uint32_t)strlen(s));
    pamiga_menu_frame(&m->canvas,(int16_t)x,(int16_t)y,(int16_t)w,11,1);
    text(m,f,s,x+(w-tw)/2+1,y+2,disabled?3:11);hit(kind,index,ctl,x,y,w+3,14,disabled);
}
/* Whole word wrapping at native CharSpace widths. CR/LF are real line breaks;
 * all bytes are kept in a bounded page store, never a silent screen truncation. */
static int wrap(const AmigaFont *f,const char *s,char lines[128][192],int width)
{
    int rows=0,col=0;unsigned p=0,last_space=0;char line[192];
    memset(lines,0,128u*192u);line[0]=0;
    while(s[p]&&rows<128) {
        unsigned ch=(unsigned char)s[p++];
        if(ch=='\r'||ch=='\n') {
            if(ch=='\r'&&s[p]=='\n')p++;
            memcpy(lines[rows++],line,(size_t)col);col=0;last_space=0;line[0]=0;continue;
        }
        if(ch<32)ch=' ';
        if(col==0&&ch==' ')continue;
        if(col>=190){memcpy(lines[rows++],line,(size_t)col);col=0;last_space=0;line[0]=0;if(rows>=128)break;}
        line[col++]=(char)ch;line[col]=0;if(ch==' ')last_space=(unsigned)col;
        if(pamiga_text_width(f,(const uint8_t *)line,(uint32_t)col)>width) {
            int split=last_space?((int)last_space-1):col-1,remainder;
            if(split<1)split=1;
            remainder=col-split;
            memcpy(lines[rows++],line,(size_t)split);
            if(rows>=128)break;
            memmove(line,line+split,(size_t)remainder);col=remainder;
            while(col>0&&line[0]==' '){memmove(line,line+1,(size_t)--col);}
            line[col]=0;last_space=0;
        }
    }
    if(col&&rows<128)memcpy(lines[rows++],line,(size_t)col);
    return rows;
}
static int parse_menu(ModalMenu *a,uint32_t p)
{
    char s[2048];char *start,*end;int n=0;
    if(!raw(p,s,sizeof s))return 0;start=s;end=strchr(start,'_');
    if(end)*end=0;fold(a->title,sizeof a->title,start);
    while(end&&n<24) {
        start=end+1;end=strchr(start,'_');if(end)*end=0;
        fold(a->item[n],sizeof a->item[n],start);n++;
    }
    if(end)return 0;a->n=n;a->selected=0;a->page=0;return 1;
}
static void queue(int item,int action,int delay)
{
    g.pending=item;g.action=action;g.pending_window=g.active;g.stage=0;g.wait_value=-999;
    g.wait_serial=(int)g.draw_serial;g.due=pamiga_now_us()+(delay?400000u:0u);g.expires=pamiga_now_us()+8000000u;
}
static int key(HostEvent *out,int max,unsigned vk,unsigned ch)
{
    if(max<2)return 0;memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_KEYDOWN;
    out[0].vk=(uint16_t)vk;out[0].ch=(uint16_t)(0x8000u|ch);
    out[1]=out[0];out[1].type=HOST_EV_KEYUP;out[1].ch=0;return 2;
}
static int click_point(uint16_t h,int x,int y,HostEvent *out,int max)
{
    W16qRgn vis;W16qWnd w;int32_t cx,cy;int i;
    if(max<3||!w16q_wnd(h,&w)||!w.shown||!w.enabled||w16q_wnd_client_vis(h,&cx,&cy,&vis)!=0)return 0;
    x+=(int)cx;y+=(int)cy;
    for(i=0;i<vis.n;i++)if(x>=vis.r[i].l&&x<vis.r[i].r&&y>=vis.r[i].t&&y<vis.r[i].b)break;
    if(i==vis.n)return 0;memset(out,0,3u*sizeof *out);
    out[0].type=HOST_EV_MOUSEMOVE;out[0].x=(int16_t)x;out[0].y=(int16_t)y;
    out[1]=out[0];out[1].type=HOST_EV_LBUTTONDOWN;out[1].buttons=1;
    out[2]=out[0];out[2].type=HOST_EV_LBUTTONUP;return 3;
}
static const AmigaImage *advisor(PamigaModal *m,int *index,int picture)
{
    char name[24];int ok=1,human=core_word(PA_g_humanPlayer,&ok),government,modern=0;uint32_t n;
    const uint8_t *pattern=pamiga_assets_string(m->assets,60,0x222,&n);
    if(!ok||human<1||human>7||picture<3||picture>6||!pattern||n<6||n>=sizeof name)return NULL;
    government=core_word(PA_g_government+2u*(unsigned)human,&ok);if(!ok||government<0||government>5)return NULL;
    if(government!=3)modern=(core_word(PA_g_civKnownAdvances+10u*(unsigned)human+2u,&ok)&16)!=0;if(!ok)return NULL;
    memcpy(name,pattern,n);name[n]=0;name[4]=(char)('0'+(government==3?3:government/2));name[5]=modern?'m':'a';
    *index=picture-3;return pamiga_assets_image(m->assets,name);
}
static int compact_menu(PamigaModal *m,ModalMenu *a,const AmigaFont *f)
{
    PamigaMenu menu;uint8_t bytes[PAMIGA_MENU_TEXT];uint32_t used=0,n;
    const uint8_t *source=NULL;const char *title=a->title;int i,x,y,quit=0;
    uint16_t help=help_control(a->window);
    while(*title==' ')title++;
    if(a->n==2&&class_is(title,"Are you sure you want to quit?")&&
       class_is(a->item[0],"Keep playing")&&class_is(a->item[1],"Yes, Quit")) {
        /* Both original callers push x100,y80. Their LF text, including the
           two heading rows, owns the original width/height. No copied art. */
        source=pamiga_assets_string(m->assets,10,0x27c,&n);quit=1;
        if(!source)return 0;
    } else {
        if(a->picture>=0||a->list_only)return 0;
        n=(uint32_t)strlen(a->title);
        if(n>=sizeof bytes-1)return 0;
        if(n){memcpy(bytes,a->title,n);used=n;if(bytes[used-1]!='\n')bytes[used++]='\n';}
        for(i=0;i<a->n;i++) {
            n=(uint32_t)strlen(a->item[i]);
            if(used+n+2>=sizeof bytes)return 0;
            bytes[used++]=' ';memcpy(bytes+used,a->item[i],n);used+=n;bytes[used++]='\n';
        }
        source=bytes;n=used;
    }
    if(!pamiga_menu_build(&menu,f,source,n,0,0)||menu.items!=a->n||
       menu.width>304||menu.height>180)return 0;
    if(help)menu.height+=2; /* original +8, rather than ordinary +6 */
    x=quit?100:(320-menu.width-3)/2;
    y=quit?80:((198-menu.height)/2)&~1;
    if(a->origin_valid&&!quit) {
        x=a->origin_x;y=a->origin_y;
        source_place(&x,&y,menu.width+3,menu.height+3);
    }
    if(x<0||y<0||x+menu.width+3>320||y+menu.height+3>200)return 0;
    menu.x=(int16_t)x;menu.y=(int16_t)y;menu.disabled=a->disabled;menu.textured=1;
    copy(&m->canvas,&m->stack[g.menu_index]);
    if(!menu_place(m,a,x,y,menu.width+3,menu.height+3))return 0;
    menu.external_frame=1;if(!(y&1))native_frame(m,x,y,menu.width,menu.height);
    pamiga_menu_draw(&m->canvas,&menu,a->selected);
    for(i=0;i<menu.lines;i++)if(menu.line[i].item>=0) {
        int item=menu.line[i].item;
        if(!hit(H_OPTION,item,0,x,y+4+i*menu.row_height,menu.width+1,menu.row_height,
                (a->disabled&(1u<<(unsigned)item))!=0))return 0;
    }
    if(!a->n)hit(H_ACK,0,control(a->window,101),x,y,menu.width+3,menu.height+3,0);
    if(help) {
        const AmigaFont *hf=pamiga_assets_font(m->assets,2);
        const uint8_t *label=pamiga_assets_string(m->assets,39,0x96,&n);
        if(hf&&label) {
            pamiga_canvas_text(&m->canvas,hf,(int16_t)(x+menu.width-74),
                              (int16_t)(y+menu.height-4),label,n,10,7,0);
            hit(H_HELP,0,help,x+menu.width-74,y+menu.height-4,74,hf->height,0);
        }
    }
    a->page=0;return 1;
}
static int draw_menu(PamigaModal *m,ModalMenu *a)
{
    const AmigaFont *f=pamiga_assets_font(m->assets,1);char lines[128][192],option[24][16][192];
    int count[24],page_start[25],pages=0,used=0,rows,headers,i,j,start,end,y,x=12,w=294,h,portrait_index=0,budget,max_width=0;
    const AmigaImage *portrait=NULL;uint32_t n;ModalWindow *v=window(a->window);int body_page=v?v->page:0,body_pages;
    uint16_t help=help_control(a->window);
    if(compact_menu(m,a,f))return 1;
    if(a->picture>=3&&a->picture<=6)portrait=advisor(m,&portrait_index,a->picture);
    else if(a->picture>=0&&a->picture<3)portrait=pamiga_assets_image(m->assets,"sp299.pix");
    if(portrait){x=52;w=254;}
    rows=wrap(f,a->title,lines,w-12);if(rows>=128)return 0;
    headers=rows>5?1:rows;if(headers<1)headers=1;
    body_pages=rows>5?(rows+17)/18:0;
    copy(&m->canvas,&m->stack[g.menu_index]);
    if(body_page<body_pages) {
        int px=8,py=8;
        if(a->origin_valid){px=a->origin_x;py=a->origin_y;source_place(&px,&py,305,185);}
        if(!menu_place(m,a,px,py,305,185))return 0;
        if(!(py&1))native_frame(m,px,py,302,182);
        for(i=0;i<18&&body_page*18+i<rows;i++)text(m,f,lines[body_page*18+i],px+5,py+5+i*8,15);
        if(body_page)button(m,"Back",H_PREV,0,0,px+4,py+166,44,0);
        if(body_page+1<body_pages)button(m,"More",H_NEXT,0,0,px+252,py+166,44,0);
        else if(a->n)button(m,"Choices",H_NEXT,0,0,px+240,py+166,56,0);
        else button(m,"OK",H_ACK,0,control(a->window,101),px+256,py+166,40,0);
        if(help)button(m,"Help",H_HELP,0,help,px+128,py+166,44,0);
        return 1;
    }
    budget=18-headers;if(budget<8)budget=8;page_start[0]=0;pages=1;
    for(i=0;i<a->n;i++) {
        char wrapped[128][192];count[i]=wrap(f,a->item[i],wrapped,w-20);
        /* Preserve the complete choice label. Oversized unsupported choices
           yield to the complete core form instead of silently losing rows. */
        if(count[i]>16||count[i]>budget)return 0;if(count[i]<1)count[i]=1;
        memcpy(option[i],wrapped,(size_t)count[i]*192u);
        if(used+count[i]>budget){page_start[pages++]=i;used=0;}used+=count[i];
    }
    page_start[pages]=a->n;a->page=0;
    for(i=1;i<pages;i++)if(a->selected>=page_start[i])a->page=i;
    start=page_start[a->page];end=page_start[a->page+1];used=0;for(i=start;i<end;i++)used+=count[i];
    for(i=0;i<headers;i++){int width=pamiga_text_width(f,(const uint8_t *)lines[i],(uint32_t)strlen(lines[i]));if(width>max_width)max_width=width;}
    for(i=start;i<end;i++)for(j=0;j<count[i];j++){
        int width=pamiga_text_width(f,(const uint8_t *)option[i][j],(uint32_t)strlen(option[i][j]))+
                  pamiga_text_width(f,(const uint8_t *)" ",1);
        if(width>max_width)max_width=width;
    }
    w=max_width+8;
    /* Paging is a Civ64 extension; reserve its real controls only when used. */
    if((pages>1||body_pages)&&w<154)w=154;
    if(help&&w<78)w=78;
    h=(headers+used)*8+6+(pages>1||body_pages?14:help?2:0);
    if(portrait) {
        const uint8_t *cap;uint32_t capn;
        uint32_t off=0;const uint8_t *captions=pamiga_assets_hunk(m->assets,39,&capn);
        if(captions&&capn>=0x74u+4u*(unsigned)a->picture) {
            const uint8_t *p=captions+0x70u+4u*(unsigned)a->picture;
            off=((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
            cap=pamiga_assets_string(m->assets,39,off,&capn);
            if(cap){int width=pamiga_text_width(f,cap,capn)+8;
                if(a->picture<3)width+=pamiga_text_width(f,(const uint8_t *)" report:",8);
                if(width>w)w=width;}
        }
    }
    if(w>304-(portrait?42:0)||h>182)return 0;
    x=(320-w-3+(portrait?42:0))/2;
    y=portrait?((((198-(h+8<61?61:h+8))/2)+8)&~1):((198-h)/2)&~1;
    if(a->origin_valid) {
        int bx=a->origin_x-(portrait?42:0),by=a->origin_y-(portrait?8:0);
        source_place(&bx,&by,w+3+(portrait?42:0),(portrait?(h+8<61?61:h+8):h)+3);
        x=bx+(portrait?42:0);y=by+(portrait?8:0);
    }
    if(!menu_place(m,a,x-(portrait?42:0),y-(portrait?8:0),w+3+(portrait?42:0),
                   (portrait?(h+8<61?61:h+8):h)+3))return 0;
    if(portrait) {
        native_frame(m,x-42,y-8,w+42,h+8<61?61:h+8);
        if(a->picture<3)pamiga_canvas_image(&m->canvas,portrait,(int16_t)(160+42*a->picture),142,41,58,(int16_t)(x-40),(int16_t)(y-5),PAMIGA_BLIT_ZERO);
        else pamiga_canvas_image(&m->canvas,portrait,(int16_t)(40*portrait_index),0,40,60,(int16_t)(x-40),(int16_t)(y-6+(h>53?h-53:0)),0);
        {const uint8_t *captions=pamiga_assets_hunk(m->assets,39,&n);
         if(captions&&n>0x70u+4u*(unsigned)a->picture+4u){const uint8_t *s,*p=captions+0x70u+4u*(unsigned)a->picture;
            uint32_t off=((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
            s=pamiga_assets_string(m->assets,39,off,&n);if(s){char caption[128];
                (void)snprintf(caption,sizeof caption,"%s%s",s,a->picture<3?" report:":"");text(m,f,caption,x+5,y-4,15);
                pamiga_canvas_fill(&m->canvas,(int16_t)(x+5),(int16_t)(y+3),(int16_t)pamiga_text_width(f,(const uint8_t *)caption,(uint32_t)strlen(caption)),1,11);}}
        }
    } else if(!(y&1))native_frame(m,x,y,w,h);
    if(body_pages)text(m,f,"Choose an option:",x+5,y+5,15);
    else for(i=0;i<headers;i++)text(m,f,lines[i],x+5,y+5+i*8,15);
    used=headers;
    for(i=start;i<end;i++) {
        int yy=y+5+used*8;
        if(i==a->selected){pamiga_canvas_recolour(&m->canvas,(int16_t)(x+3),(int16_t)(yy-1),(int16_t)(w-3),(int16_t)(count[i]*8),7,11);
            pamiga_canvas_recolour(&m->canvas,(int16_t)(x+3),(int16_t)(yy-1),(int16_t)(w-3),(int16_t)(count[i]*8),21,9);}
        for(j=0;j<count[i];j++)text(m,f,option[i][j],x+5+pamiga_text_width(f,(const uint8_t *)" ",1),yy+j*8,(a->disabled&(1u<<(unsigned)i))?3:0);
        hit(H_OPTION,i,0,x+3,yy-1,w-3,count[i]*8,(a->disabled&(1u<<(unsigned)i))!=0);used+=count[i];
    }
    if(!a->n)hit(H_ACK,0,control(a->window,101),x,y,w,h,0);
    if(a->page)button(m,"Back",H_PREV,page_start[a->page-1]+2,0,x+4,y+h-12,44,0);
    else if(body_pages)button(m,"Back",H_PREV,0,0,x+4,y+h-12,44,0);
    if(a->page+1<pages)button(m,"More",H_NEXT,page_start[a->page+1]+2,0,x+w-48,y+h-12,44,0);
    if(help)button(m,"Help",H_HELP,0,help,x+w/2-22,y+h-12,44,0);
    return 1;
}
static int advance_picture(PamigaModal *m,int advance,int cx,int cy)
{
    uint32_t n;const uint8_t *table=pamiga_assets_hunk(m->assets,69,&n);int cell,sx,sy,w=110,h=68;char name[24];const AmigaImage *im;
    if(!table||n<0x164||advance<0||advance>=72)return 0;
    for(cell=0;cell<72;cell++)if((int8_t)table[0x11c+cell]==advance)break;
    if(cell==72)return 0;(void)snprintf(name,sizeof name,"iconpg%d.pic",1+cell/9);im=pamiga_assets_image(m->assets,name);
    if(!im)return 0;sx=1+(cell%3)*111;sy=1+((cell%9)/3)*69;
    /* Native85aa0 clips against319/199 before centring the surviving brush. */
    if(sx+w>319)w=319-sx;if(sy+h>199)h=199-sy;
    if(cx<w/2){sx+=w/2-cx;w=2*cx;}if(cy<h/2){sy+=h/2-cy;h=2*cy;}
    pamiga_canvas_image(&m->canvas,im,(int16_t)sx,(int16_t)sy,(int16_t)w,(int16_t)h,
                        (int16_t)(cx-w/2),(int16_t)(cy-h/2),0);return 1;
}
static int draw_discovery(PamigaModal *m,ModalWindow *v)
{
#ifndef CIV_ATARI_ST
    const AmigaImage *im=pamiga_assets_image(m->assets,g.modern?"discovr2.pix":"discovr1.pix");
    const AmigaImage *pal=pamiga_assets_image(m->assets,g.modern?"discovr2.pal":"discovr1.pal");
    const AmigaImage *ip=pamiga_assets_image(m->assets,"iconpg1.pal");
#endif
    const AmigaFont *f=pamiga_assets_font(m->assets,g.modern?1:6);char lines[128][192],announcement[512],adjective[64]={0};
    int rows,i,y=g.modern?25:1,ok=1,scientists;uint32_t n;uint8_t rgb[768];const uint8_t *suffix,*join,*advance;
#ifndef CIV_ATARI_ST
    if(!im||!pal||!ip||g.discovery_player<0||g.discovery_player>7)return 0;
    /* Native33ca6..33cba copies the discovery RGB4 table from entry3 over the
       icon table, retaining the icon's first three entries, then loads it. */
    memcpy(rgb,pal->rgb,sizeof rgb);memcpy(rgb,ip->rgb,3u*3u);pamiga_canvas_palette(&m->canvas,rgb);
    pamiga_canvas_image(&m->canvas,im,0,0,320,200,0,0,0);
#else
    /* Atari AddCivilized1f7b6 uses NewsPaper5a25c: NDisk stays1, so
     * discovr pictures are not present or used in this edition. Keep the
     * actual core announcement and wait, with native newspaper composition. */
    const AmigaImage *paper=pamiga_assets_image(m->assets,"sp257.pix");
    if(!paper||g.discovery_player<0||g.discovery_player>7)return 0;
    f=pamiga_assets_font(m->assets,4);y=40;
    copy(&m->canvas,&m->base);memcpy(rgb,paper->rgb,sizeof rgb);
    pamiga_canvas_palette(&m->canvas,rgb);
    pamiga_canvas_fill(&m->canvas,0,0,320,100,15);
    pamiga_canvas_fill(&m->canvas,1,1,318,1,0);
    pamiga_canvas_fill(&m->canvas,0,35,320,1,0);pamiga_canvas_fill(&m->canvas,0,97,320,1,0);
    pamiga_canvas_fill(&m->canvas,1,1,1,35,0);pamiga_canvas_fill(&m->canvas,318,1,1,35,0);
    /* Native chooses torn-edge jitter with its shared RNG. Presentation uses
     * the first ornament position without advancing the core's RNG. */
    for(i=0;i<16;i++)pamiga_canvas_image(&m->canvas,paper,176,128,20,9,(int16_t)(20*i),100,PAMIGA_BLIT_ZERO);
#endif
    scientists=core_word(PA_g_civKnownAdvances+10u*(unsigned)g.discovery_player+2u,&ok)&16;
    suffix=pamiga_assets_string(m->assets,16,scientists?0xaau:0xb6u,&n);
    join=pamiga_assets_string(m->assets,16,0xc0,&n);
    advance=g.discovery_target>=0&&g.discovery_target<72?
        pamiga_assets_string(m->assets,113,0x258u+22u*(unsigned)g.discovery_target,&n):NULL;
    if(ok&&suffix&&join&&advance&&g.discovery_player>=0&&g.discovery_player<8&&
       raw(PA_g_civAdjectives+32u*(unsigned)g.discovery_player,adjective,sizeof adjective))
        (void)snprintf(announcement,sizeof announcement,"%s%s%s%s!",adjective,suffix,join,advance);
    else {if(!v->body_ready&&raw(PA_g_messageText,v->body,sizeof v->body))v->body_ready=1;
          fold(announcement,sizeof announcement,v->body);}
#ifdef CIV_ATARI_ST
    {
        const AmigaFont *masthead=pamiga_assets_font(m->assets,5);
        const uint8_t *news=pamiga_assets_string(m->assets,103,0x2e,&n);
        char title[256];
        /* The native paper chooses a city/publication with shared RNG.
         * Retain the real announcing civilization instead, with its native
         * News suffix; this presentation adaptation consumes no game draws. */
        if(adjective[0]&&news)(void)snprintf(title,sizeof title,"%s%s",adjective,news);
        else fold(title,sizeof title,v->title);
        text(m,masthead,title,160-pamiga_text_width(masthead,(const uint8_t *)title,(uint32_t)strlen(title))/2,11,0);
    }
    rows=wrap(f,announcement,lines,288);
    for(i=0;i<rows&&i<3;i++)text(m,f,lines[i],160-pamiga_text_width(f,(const uint8_t *)lines[i],(uint32_t)strlen(lines[i]))/2,y+i*f->height,0);
    g.discovery_fade=0;
#else
    rows=wrap(f,announcement,lines,212);
    for(i=0;i<rows&&i<(g.modern?5:4);i++)text(m,f,lines[i],101,y+5+i*(f->height==9?8:f->height),15);
    advance_picture(m,g.discovery_target,174,g.modern?87:96);
#endif
    if(g.discovery_wait)hit(H_ACK,0,0,0,0,320,200,0);
    if(g.discovery_fade&&v->window==g.discovery_window) {
        uint64_t ticks=pamiga_fx_ticks(pamiga_now_us(),g.discovery_start);
        unsigned out_ticks=2u*pamiga_fx_rgb4_steps(m->transition.rgb);
        uint8_t faded[768];
        if(ticks<out_ticks) {
            copy(&m->canvas,&m->transition);
            (void)pamiga_fx_rgb4_out(m->transition.rgb,ticks,2,faded);
        }else if(pamiga_fx_rgb4_in(rgb,ticks-out_ticks,1,faded))g.discovery_fade=0;
        pamiga_canvas_palette(&m->canvas,faded);
    }
    return 1;
}
static int draw_custom(PamigaModal *m,ModalWindow *v)
{
    static const uint16_t off[4]={0x282a,0x2852,0x2884,0x28aa};
    const AmigaImage *im=pamiga_assets_image(m->assets,"custom.pix");int q,i,ok=1;
    if(!im)return 0;pamiga_canvas_palette(&m->canvas,im->rgb);pamiga_canvas_image(&m->canvas,im,0,0,320,200,0,0,0);
    for(q=0;q<=v->custom_row&&q<4;q++) {
        PamigaMenu menu;uint32_t n;const uint8_t *s=pamiga_assets_string(m->assets,113,off[q],&n);
        int value=core_word(near_add(g.params,2u*(unsigned)q),&ok);
        if(!ok||value<0||value>2||!s||!pamiga_menu_build(&menu,pamiga_assets_font(m->assets,1),s,n,200,(int16_t)(1+50*q)))return 0;
        pamiga_menu_draw(&m->canvas,&menu,q==v->custom_row?g.selected:value);
        if(q==v->custom_row)for(i=0;i<3;i++)hit(H_CUSTOM,i,control(v->window,803u+4u*(unsigned)q+(unsigned)i),
            200,13+50*q+8*i,118,8,0);
    }
    return 1;
}
static int draw_stack(PamigaModal *m,ModalWindow *v)
{
    const PmapSrc *s=pmap_src_live();const AmigaFont *f=pamiga_assets_font(m->assets,1);int u=g.unit_first,n=0,first,i,yy,count,page_size,y,height;
    uint8_t records[48][12];int ids[48];const uint8_t *names;uint32_t size;
    if(!s||g.unit_civ<0||g.unit_civ>7||u<0||u>=128)return 0;
    while(n<48) {
        const uint8_t *r=s->unit(s,g.unit_civ,u);if(!r)return 0;memcpy(records[n],r,12);ids[n++]=u;
        u=(int8_t)r[10];if(u<0||u==g.unit_first)break;if(u>=128)return 0;
    }
    /* Only rows exposed by the core's current dialog can be chosen. */
    {W16qWnd w;if(w16q_wnd(v->window,&w)){int cap=(w.cr.b-w.cr.t-10)/33;if(n>cap)n=cap;}}
    if(!n)return 0;page_size=n>12?10:12;first=v->page*page_size;
    if(first>=n)first=v->page=0;count=n-first;if(count>page_size)count=page_size;
    y=96-8*count;height=16*count+5;
    copy(&m->canvas,window_background(m,v));
    if(!pamiga_place_dialog(&m->canvas,window_background(m,v),v->window,100,y,123,
                           n>12?196-y:height+3,PAMIGA_PLACE_WINDOW))return 0;
    pamiga_canvas_fill(&m->canvas,101,(int16_t)(y+1),120,(int16_t)height,3);
    pamiga_menu_frame(&m->canvas,100,(int16_t)y,120,(int16_t)height,0);
    names=pamiga_assets_hunk(m->assets,113,&size);
    for(i=first,yy=y+5;i<n&&i<first+page_size;i++,yy+=16) {
        int type=records[i][3];char label[80],home[128];uint32_t len=0,label_len,home_len;const uint8_t *name=NULL;
        if(type>=0&&type<28&&names&&size>=0xea8u+34u*(unsigned)(type+1))name=pamiga_assets_string(m->assets,113,0xea8u+34u*(unsigned)type,&len);
        if(!name)name=(const uint8_t *)"Unit";
        (void)snprintf(label,sizeof label,"%s%s",name,records[i][0]&0x20u?" (V)":"");
        if(records[i][11]<128){const uint8_t *city=s->city(s,records[i][11]);if(city)fold(home,sizeof home,s->name(s,city[22]));else home[0]=0;}
        else (void)snprintf(home,sizeof home,"NONE");
        /* Original city names fit the source91px label span. Civ64 keeps31
           bytes in its model; only this compact row's visible prefix is fit. */
        label_len=(uint32_t)strlen(label);while(label_len&&pamiga_text_width(f,(const uint8_t *)label,label_len)>91)label_len--;
        home_len=(uint32_t)strlen(home);while(home_len&&pamiga_text_width(f,(const uint8_t *)home,home_len)>91)home_len--;
        if(ids[i]==g.unit_selected)pamiga_canvas_fill(&m->canvas,101,(int16_t)yy,119,16,11);
        pamiga_map_unit_record(&m->map,&m->canvas,s,g.unit_civ,records[i],106,(int16_t)yy);
        pamiga_canvas_text(&m->canvas,f,128,(int16_t)yy,(const uint8_t *)label,label_len,15,3,0);
        pamiga_canvas_text(&m->canvas,f,128,(int16_t)(yy+8),(const uint8_t *)home,home_len,14,3,0);
        hit(H_STACK,i,0,101,yy,119,16,0);
    }
    if(first)button(m,"Back",H_PREV,0,0,100,182,44,0);
    if(first+page_size<n)button(m,"More",H_NEXT,0,0,164,182,44,0);
    return 1;
}
static int native_block(PamigaModal *m,const char *file,const char *key,char body[8192])
{
    uint32_t n,pos=512,used=0;const uint8_t *src=pamiga_assets_text(m->assets,file,&n);int found=0;
    body[0]=0;if(!src||n<512||!key[0])return 0;
    while(pos<n) {
        uint32_t start=pos,len;while(pos<n&&src[pos]!='\n')pos++;len=pos-start;if(pos<n)pos++;
        if(len&&src[start+len-1]=='\r')len--;
        if(len&&src[start]=='*') {
            unsigned i=0;if(found)break;
            while(i+1<len&&key[i]){unsigned a=src[start+i+1],b=(unsigned char)key[i];if(a>='a'&&a<='z')a-=32;if(b>='a'&&b<='z')b-=32;if(a!=b)break;i++;}
            found=i+1==len&&!key[i];continue;
        }
        if(found) {
            uint32_t i;if(used+len+2>=8192)break;
            for(i=0;i<len;i++)body[used++]=src[start+i]=='^'?'\n': (char)src[start+i];body[used++]=' ';
        }
    }
    body[used]=0;return used!=0;
}
static int native_help(PamigaModal *m,const char *key,char body[8192])
{return native_block(m,"help.txt",key,body);}
static int capture_name_map(PamigaModal *m,const PamigaCanvas *src)
{
    if(!src||!src->pixels||!pamiga_canvas_snapshot(&m->name_base,src))return 0;
    return 1;
}
/* Native positions map to raw core byte boundaries, including folded CP1252.
 * Both drawing and mouse selection consume this one measured set of edges. */
static void draw_edit(PamigaCanvas *c,const AmigaFont *f,int x,int y,int width,int block)
{
    W16qEdit *e=&g.edit_state;char visible[768];uint16_t offset[256];
    int begin=0,end,caret=e->caret,anchor=e->anchor,len=e->len,j;unsigned used=0;
    if(len>255)len=255;if(caret>len)caret=len;if(anchor>len)anchor=len;
    for(j=0;j<len;j++) {
        const char *s=pdos_fold_byte((uint8_t)e->text[j]);size_t bytes=strlen(s);
        offset[j]=(uint16_t)used;memcpy(visible+used,s,bytes);used+=(unsigned)bytes;
    }
    offset[len]=(uint16_t)used;visible[used]=0;
    while(begin<caret&&pamiga_text_width(f,(const uint8_t *)visible+offset[begin],offset[caret]-offset[begin])>width-4)begin++;
    end=begin;while(end<len&&pamiga_text_width(f,(const uint8_t *)visible+offset[begin],offset[end+1]-offset[begin])<=width)end++;
    g.edit_begin=begin;g.edit_end=end;
    for(j=begin;j<=end;j++)g.edit_x[j]=(int16_t)(x+pamiga_text_width(f,(const uint8_t *)visible+offset[begin],offset[j]-offset[begin]));
    for(j=begin;j<end;j++) {
        int a=anchor<caret?anchor:caret,b=anchor>caret?anchor:caret;
        if(j>=a&&j<b)pamiga_canvas_fill(c,g.edit_x[j],(int16_t)(y-1),(int16_t)(g.edit_x[j+1]-g.edit_x[j]),10,11);
    }
    if(e->focus&&caret>=begin&&caret<=end&&(!block||(pamiga_now_us()/80000u)%2u==0u)) {
        int cw=block?(caret<end?g.edit_x[caret+1]-g.edit_x[caret]:pamiga_text_width(f,(const uint8_t *)" ",1)):1;
        if(cw<1)cw=1;if(g.edit_x[caret]+cw>x+width)cw=x+width-g.edit_x[caret];
        pamiga_canvas_fill(c,g.edit_x[caret],(int16_t)(y-1),(int16_t)cw,10,(uint8_t)(block?11:0));
    }
    pamiga_canvas_text(c,f,(int16_t)x,(int16_t)y,(const uint8_t *)visible+offset[begin],offset[end]-offset[begin],0,15,0);
}
static int draw_city_name(PamigaModal *m,ModalWindow *v)
{
    const AmigaFont *f=pamiga_assets_font(m->assets,1);const uint8_t *prompt;uint32_t n;
    PamigaCanvas *c=&m->canvas;uint16_t h;int visits=0,blink;W16qWnd owner;int32_t sw=0,sh=0;
    if(!g.name_captured||!f)return 0;
    for(h=w16q_wnd_first(v->window);h&&visits++<128;h=w16q_wnd_next(h)) {
        W16qWnd w;if(w16q_wnd(h,&w)&&w.shown&&class_is(w.cls,"EDIT")&&w16q_edit(h,&g.edit_state)){g.edit=h;break;}
    }
    if(!g.edit)return 0;
    if(!w16q_wnd(v->window,&owner))return 0;(void)w16q_screen(&sw,&sh);
    blink=g.edit_state.focus&&(pamiga_now_us()/80000u)%2u==0u;
    if(g.name_valid&&g.name_blink==blink&&!memcmp(&g.name_edit,&g.edit_state,sizeof g.name_edit)&&
       !memcmp(&g.name_window,&owner.wr,sizeof g.name_window)&&g.name_screen_w==sw&&g.name_screen_h==sh) {
        hit(H_EDIT,g.edit_begin,g.edit,89,97,103,10,0);m->name_display=1;return 1;
    }
    prompt=pamiga_assets_string(m->assets,107,0,&n);if(!prompt)return 0;
    copy(c,&m->name_base);
    if(!pamiga_place_dialog(c,&m->name_base,v->window,80,80,161,33,PAMIGA_PLACE_WINDOW))return 0;
    /* Atari _NameCity5c1f0 and the Amiga counterpart: a160x32 box,
     * a12-character-sized field, and actual core31-byte name semantics. */
    pamiga_canvas_fill(c,80,80,161,33,11);
    pamiga_canvas_fill(c,81,81,159,31,15);
    pamiga_canvas_text(c,f,88,82,prompt,n,0,15,0);
    pamiga_canvas_fill(c,88,96,105,12,0);
    pamiga_canvas_fill(c,89,97,103,10,15);
    draw_edit(c,f,90,98,100,1);
    hit(H_EDIT,g.edit_begin,g.edit,89,97,103,10,0);
    g.name_edit=g.edit_state;g.name_blink=blink;g.name_valid=1;g.name_window=owner.wr;
    g.name_screen_w=sw;g.name_screen_h=sh;m->name_display=1;return 1;
}
static int draw_quiz(PamigaModal *m,ModalWindow *v,ModalMenu *choices)
{
    const AmigaFont *f=pamiga_assets_font(m->assets,1);const AmigaImage *pal=pamiga_assets_image(m->assets,"iconpg1.pal");
    char lines[128][192],body[8192];const uint8_t *literal;uint32_t n;int rows,bottom,i,first=0,last=0,page=0;
    PamigaMenu menu;uint8_t options[PAMIGA_MENU_TEXT];uint32_t used=0;
    if(!pal)return 0;pamiga_canvas_palette(&m->canvas,pal->rgb);pamiga_canvas_fill(&m->canvas,0,0,320,200,15);
    literal=pamiga_assets_string(m->assets,89,0x60,&n);
    if(literal)pamiga_canvas_text(&m->canvas,f,(int16_t)(160-pamiga_text_width(f,literal,n)/2),8,literal,n,0,15,0);
    rows=wrap(f,g.quiz_intro,lines,384);bottom=24+rows*f->height;
    for(i=0;i<rows&&i<5;i++)text(m,f,lines[i],99,24+i*f->height,7);
    literal=pamiga_assets_string(m->assets,89,0x80,&n);if(literal)pamiga_canvas_text(&m->canvas,f,24,(int16_t)(bottom+8),literal,n,0,15,0);
    literal=pamiga_assets_string(m->assets,89,0xb2,&n);if(literal)pamiga_canvas_text(&m->canvas,f,24,(int16_t)(bottom+16),literal,n,0,15,0);
    if(g.quiz_target>=0)advance_picture(m,g.quiz_target,58,bottom+72);
    text(m,f,g.quiz_hint,62-pamiga_text_width(f,(const uint8_t *)g.quiz_hint,(uint32_t)strlen(g.quiz_hint))/2,184,0);
    if(choices&&choices->valid&&choices->n) {
        int y=(bottom+40)|1;
        first=0;last=choices->n;
rebuild_quiz_options:
        used=0;
        for(i=first;i<last;i++) {
            size_t len=strlen(choices->item[i]);if(len+2>=sizeof options-used)return 0;
            options[used++]=' ';memcpy(options+used,choices->item[i],len);used+=(uint32_t)len;options[used++]='\n';
        }
        if(!pamiga_menu_build(&menu,f,options,used,100,(int16_t)y))return 0;
        if(menu.width>217) {
            f=pamiga_assets_font(m->assets,2);
            if(!pamiga_menu_build(&menu,f,options,used,100,(int16_t)y)||menu.width>217)return 0;
        }
        if(menu.items!=(unsigned)(last-first)) {
            if(page)return 0;page=1;first=(choices->selected/6)*6;last=first+6;if(last>choices->n)last=choices->n;goto rebuild_quiz_options;
        }
        menu.disabled=(choices->disabled>>(unsigned)first);pamiga_menu_draw(&m->canvas,&menu,choices->selected-first);
        if(!g.quiz_verdict)for(i=0;i<menu.lines;i++)if(menu.line[i].item>=0) {
            int item=first+menu.line[i].item;
            hit(H_OPTION,item,0,menu.x,menu.y+4+i*menu.row_height,menu.width,menu.row_height,
                (choices->disabled&(1u<<(unsigned)item))!=0);
        }
        if(page&&!g.quiz_verdict) {
            if(first)button(m,"Back",H_PREV,first-6+2,0,103,179,44,0);
            if(last<choices->n)button(m,"More",H_NEXT,last+2,0,260,179,44,0);
        }
    }
    if(g.quiz_verdict) {
        native_block(m,"king.txt",g.quiz_verdict==1?"CORRECT":"INCORRECT",body);
        pamiga_canvas_fill(&m->canvas,24,24,280,48,15);rows=wrap(pamiga_assets_font(m->assets,1),body,lines,384);
        for(i=0;i<rows&&i<5;i++)text(m,pamiga_assets_font(m->assets,1),lines[i],99,24+i*pamiga_assets_font(m->assets,1)->height,g.quiz_verdict==1?9:7);
        if(g.quiz_wait)hit(H_ACK,0,0,0,0,320,200,0);
    }
    if(g.quiz_fade) {
        uint8_t faded[768];int done=pamiga_fx_rgb4_out(g.quiz_fade_rgb,
            pamiga_fx_ticks(pamiga_now_us(),g.quiz_fade_start),2,faded);
        pamiga_canvas_palette(&m->canvas,faded);if(done&&g.quiz_fade==1)g.quiz_fade=2;
    }
    (void)v;return 1;
}
/* Common Win-only counterparts use native font metrics, but retain their real
 * core controls. All positions below feed both painting and public input hits. */
typedef struct CompactForm {
    int x,y,w,h,body_y,body_rows,body_page,pager_y,edit_y,action_y,action_nav;
    int action_x[6],action_row[6];
} CompactForm;
static int compact_width(const AmigaFont *f,const char *s)
{return pamiga_text_width(f,(const uint8_t *)s,(uint32_t)strlen(s));}
static int compact_layout(CompactForm *a,int width,int rows,int pitch,int title,int edit,
                          const int *bw,int buttons,int action_pages)
{
    int i,x=0,row=0,action_rows=buttons?1:0,fixed,available,shown,paged;
    if(width<8||width>304||pitch<1||pitch>16||buttons<0||buttons>6)return 0;
    memset(a,0,sizeof *a);a->w=width;
    for(i=0;i<buttons;i++) {
        if(bw[i]<8||bw[i]+3>width-8)return 0;
        if(x&&x+bw[i]+3>width-8){x=0;row++;action_rows++;}
        a->action_x[i]=x;a->action_row[i]=row;x+=bw[i]+8;
    }
    fixed=6+(title?pitch+4:0)+(edit?16:0)+(buttons?4+14*action_rows:0)+(action_pages?14:0);
    available=(190-fixed)/pitch;if(available<1&&rows)return 0;
    paged=rows>available;
    if(paged){available=(190-fixed-14)/pitch;if(available<1)return 0;}
    shown=rows<available?rows:available;
    a->body_rows=available;a->body_page=paged;
    a->h=fixed+shown*pitch+(paged?14:0);
    a->x=(320-a->w-3)/2;a->y=(200-a->h-3)/2;
    a->body_y=a->y+3+(title?pitch+4:0);
    a->pager_y=a->body_y+shown*pitch;
    a->edit_y=a->pager_y+(paged?14:0);
    a->action_y=a->edit_y+(edit?16:0)+(buttons?4:0);
    a->action_nav=a->action_y+14*action_rows;
    return a->h<=190;
}
static void compact_at(CompactForm *a,int x,int y)
{
    int dy;source_place(&x,&y,a->w+3,a->h+3);dy=y-a->y;
    a->x=x;a->y=y;a->body_y+=dy;a->pager_y+=dy;a->edit_y+=dy;
    a->action_y+=dy;a->action_nav+=dy;
}
static int source_pixel(int device)
{
    /* DOS's logical page0 conversion L(d)=floor((10*d+9)/16), including
       negative positions outside its desktop-centred512x320 reference. */
    int n=10*device+9;return n>=0?n/16:-((-n+15)/16);
}
/* ReadString's native block record count precedes substitution/wrapping. Do
 * not substitute a Win-only note's wrapped line count for source evidence. */
static int native_note_rows(PamigaModal *m,const char *file,const char *key)
{
    uint32_t length,pos=512;const uint8_t *src=pamiga_assets_text(m->assets,file,&length);int found=0,rows=0;
    if(!src||length<512||!key[0])return 0;
    while(pos<length) {
        uint32_t start=pos,n;while(pos<length&&src[pos]!='\n')pos++;n=pos-start;if(pos<length)pos++;
        if(n&&src[start+n-1]=='\r')n--;
        if(n&&src[start]=='*') {
            unsigned i=0;if(found)return rows;
            while(i+1<n&&key[i]){unsigned a=src[start+i+1],b=(unsigned char)key[i];if(a>='a'&&a<='z')a-=32;if(b>='a'&&b<='z')b-=32;if(a!=b)break;i++;}
            found=i+1==n&&!key[i];
        } else if(found&&n)rows++;
    }
    return found?rows:0;
}
static int note_space(unsigned ch)
{return ch==' '||ch=='\t'||ch=='\r'||ch=='\n';}
static unsigned note_letter(unsigned ch)
{return ch>='a'&&ch<='z'?ch-'a'+'A':ch;}
/* Use the native caret breaks only when the text still says exactly what the
 * substituted core note says. In particular, native shortcut instructions or
 * unresolved replacement tokens must never replace the actual core wording. */
static int native_note_breaks(PamigaModal *m,const ModalWindow *v,const char *body,char arranged[8192])
{
    char source[8192];unsigned s=0,b=0,used=0;
    if(!v->note_key[0]||!native_block(m,v->note_kind==2?"error.txt":"help.txt",v->note_key,source))return 0;
    while(source[s]||body[b]) {
        int source_gap=0,body_gap=0,line=0;
        while(note_space((unsigned char)source[s])){source_gap=1;if(source[s]=='\n')line=1;s++;}
        while(note_space((unsigned char)body[b])){body_gap=1;b++;}
        if(!source[s]||!body[b]){if(source[s]||body[b])return 0;break;}
        if(used&&source_gap!=body_gap)return 0;
        if(note_letter((unsigned char)source[s])!=note_letter((unsigned char)body[b]))return 0;
        if(used&&body_gap){if(used+1>=8192)return 0;arranged[used++]=line?'\n':' ';}
        if(used+1>=8192)return 0;arranged[used++]=body[b++];s++;
    }
    arranged[used]=0;return used!=0;
}
static int draw_native_note(PamigaModal *m,ModalWindow *v,const char *body,const char *caption)
{
    const AmigaFont *f=pamiga_assets_font(m->assets,2);char lines[128][192],arranged[8192];int rows,capacity,height,first,i,source_rows;
    /* Original BlockPrint receives32*8 pixels, but native note resources carry
     * their own caret breaks. Flattened/substituted core paragraphs do not.
     * Preserve equivalent native breaks and bound every line to the frame's
     *192-pixel inset span so white glyphs cannot disappear on its backdrop. */
    if(!f)return 0;
    if(native_note_breaks(m,v,body,arranged))body=arranged;
    rows=wrap(f,body,lines,192);if(rows>=128)return 0;
    /* Original Advice/Error boxes count source records, not substituted rows.
       Longer Civ64 text is an explicit paged compatibility adaptation. */
    source_rows=v->note_rows?v->note_rows:rows;
    capacity=source_rows;if(capacity<1)capacity=1;if(capacity>26)capacity=26;
    height=6*capacity+10;
    if(rows>capacity)height+=14;
    if(height>180){capacity=(180-24)/6;height=6*capacity+24;}
    if(v->page*capacity>=rows)v->page=0;first=v->page*capacity;
    if(!pamiga_place_dialog(&m->canvas,window_background(m,v),v->window,56,16,209,height+1,
                           PAMIGA_PLACE_WINDOW))return 0;
    pamiga_canvas_fill(&m->canvas,56,16,209,(int16_t)(height+1),(uint8_t)(v->note_kind==2?4:2));
    pamiga_canvas_fill(&m->canvas,56,16,209,1,(uint8_t)(v->note_kind==2?12:10));pamiga_canvas_fill(&m->canvas,56,(int16_t)(16+height),209,1,(uint8_t)(v->note_kind==2?12:10));
    pamiga_canvas_fill(&m->canvas,56,16,1,(int16_t)(height+1),(uint8_t)(v->note_kind==2?12:10));pamiga_canvas_fill(&m->canvas,264,16,1,(int16_t)(height+1),(uint8_t)(v->note_kind==2?12:10));
    text(m,f,caption,160-compact_width(f,caption)/2,19,0);
    for(i=first;i<rows&&i<first+capacity;i++)text(m,f,lines[i],64,25+(i-first)*6,15);
    hit(H_ACK,0,control(v->window,101),0,0,320,200,0);
    if(rows>capacity) {
        if(v->page)button(m,"Back",H_PREV,0,0,60,16+height-14,44,0);
        if(first+capacity<rows)button(m,"More",H_NEXT,0,0,112,16+height-14,44,0);
    }
    v->note_page_drawn=v->page;
    return 1;
}
static int draw_form(PamigaModal *m,ModalWindow *v)
{
    const AmigaFont *f=pamiga_assets_font(m->assets,1);uint16_t h;W16qWnd top;
    char body[8192],lines[128][192],caption[768];int n=0,i,rows,first,buttons=0;
    int width=8,pitch,start,end,bw[6],action_pages;CompactForm a;
    uint16_t btn[24];char label[24][128];int disabled[24];
    if(!f||!w16q_wnd(v->window,&top))return 0;
    copy(&m->canvas,window_background(m,v));g.edit=g.list=0;body[0]=0;
    for(h=w16q_wnd_first(v->window);h&&n++<128;h=w16q_wnd_next(h)) {
        W16qWnd w;W16qEdit e;W16qBtn b;if(!w16q_wnd(h,&w)||!w.shown)continue;
        if(class_is(w.cls,"EDIT")&&w16q_edit(h,&e)){if(g.edit||g.list)return 0;g.edit=h;g.edit_state=e;continue;}
        if(class_is(w.cls,"LISTBOX")&&w16q_lb_count(h)>=0){if(g.list||g.edit)return 0;g.list=h;continue;}
        if(class_is(w.cls,"BUTTON")&&w16q_btn(h,&b)&&((b.style&15u)<=6u)) {
            /* Check/radio/group controls need their own stateful renderer. */
            if((b.style&15u)>1u||buttons>=24||strlen(w.text)>=sizeof label[0]/3u)return 0;
            btn[buttons]=h;fold(label[buttons],sizeof label[buttons],w.text);disabled[buttons]=!w.enabled;buttons++;continue;
        }
        /* Actual CIVDIALOG135 uses these two empty RandomUser children as
           manual title/body paint targets. TextBoxSetup owns their content;
           they are not unrepresented interactive controls. */
        if(v->tmpl==135&&(w.id==102||w.id==103)&&class_is(w.cls,"RandomUser")&&
           w.style==0x50000000u&&!w.text[0])continue;
        if(!class_is(w.cls,"STATIC")||((w.style&31u)>2u&&(w.style&31u)!=12u))return 0;
        if(w.text[0]&&strcmp(w.text,top.text)!=0) {
            char folded[1024];size_t used=strlen(body),len;fold(folded,sizeof folded,w.text);len=strlen(folded);
            if(used+len+2>=sizeof body)return 0;memcpy(body+used,folded,len);body[used+len]='\n';body[used+len+1]=0;
        }
    }
    if(h)return 0;
    /* RunListBoxDialog shows its LISTBOX only after filling every row and
       applying the real selection. A caption/buttons-only frame is not ready. */
    if(v->tmpl==131&&!g.list)return 0;
    if(v->tmpl==135) {
        /* GR_DialogOpen precedes loading this note. Only the actual native
           HLP block or TextBoxSetup may admit its body, never old global text. */
        if(!v->body_ready)return 0;memcpy(body,v->body,sizeof body);
    } else if(v->body[0]&&!g.list&&!g.edit)memcpy(body,v->body,sizeof body);
    if(v->note_kind==3) {
        /* Native6c000: plain pen2 page, body at32,32 with256-pixel wrap;
           the topic is centred at160,192. Paging preserves longer core notes. */
        char topic[160];int tw;
        rows=wrap(f,body,lines,256);if(rows>=128)return 0;
        if(window_background(m,v)->map_frame) {
            /* In play DOS exposes the core Help dialog. Centre the complete
             * native Help page on that same window without discarding its map
             * parent; Customize keeps the source full-screen replacement. */
            if(!pamiga_place_dialog(&m->canvas,window_background(m,v),v->window,0,0,320,200,
                                   PAMIGA_PLACE_WINDOW))return 0;
            pamiga_canvas_fill(&m->canvas,0,0,320,199,2);
            pamiga_canvas_fill(&m->canvas,0,199,320,1,2);
        } else pamiga_canvas_fill(&m->canvas,0,0,320,200,2);
        if(v->page*16>=rows)v->page=0;first=v->page*16;
        for(i=first;i<rows&&i<first+16;i++)text(m,f,lines[i],32,32+(i-first)*f->height,15);
        fold(topic,sizeof topic,v->title[0]?v->title:top.text);tw=pamiga_text_width(f,(const uint8_t *)topic,(uint32_t)strlen(topic));
        text(m,f,topic,160-tw/2,192,0);
        hit(H_ACK,0,control(v->window,101),0,0,320,200,0);
        if(v->page)button(m,"Back",H_PREV,0,0,12,176,44,0);
        if(first+16<rows)button(m,"More",H_NEXT,0,0,260,176,44,0);
        v->note_page_drawn=v->page;
        return 1;
    }
    if(v->tmpl==135&&v->note_kind&&!g.edit&&!g.list&&buttons<=1) {
        fold(caption,sizeof caption,v->title[0]?v->title:top.text);
        return draw_native_note(m,v,body,caption);
    }
    if(v->tmpl==137&&g.edit&&!g.list&&buttons<=2) {
        const uint8_t *prompt;uint32_t length;
        prompt=pamiga_assets_string(m->assets,107,0,&length);if(!prompt)return 0;
        if(!pamiga_place_dialog(&m->canvas,window_background(m,v),v->window,80,80,161,33,
                               PAMIGA_PLACE_WINDOW))return 0;
        pamiga_canvas_fill(&m->canvas,80,80,161,33,11);pamiga_canvas_fill(&m->canvas,81,81,159,31,15);
        pamiga_canvas_text(&m->canvas,f,88,82,prompt,length,0,15,0);
        pamiga_canvas_fill(&m->canvas,88,96,105,12,0);pamiga_canvas_fill(&m->canvas,89,97,103,10,15);
        draw_edit(&m->canvas,f,90,98,100,1);hit(H_EDIT,g.edit_begin,g.edit,89,97,103,10,0);return 1;
    }
    /* Preserve every action, ordered by control id rather than template z order. */
    for(i=0;i<buttons;i++)for(n=i+1;n<buttons;n++) {
        W16qWnd wa,wb;if(w16q_wnd(btn[i],&wa)&&w16q_wnd(btn[n],&wb)&&wa.id>wb.id) {
            uint16_t tmp=btn[i];char tmpstr[128];int tmpd=disabled[i];btn[i]=btn[n];btn[n]=tmp;
            memcpy(tmpstr,label[i],sizeof tmpstr);memcpy(label[i],label[n],sizeof tmpstr);memcpy(label[n],tmpstr,sizeof tmpstr);
            disabled[i]=disabled[n];disabled[n]=tmpd;
        }
    }
    fold(caption,sizeof caption,v->title[0]?v->title:top.text);width=compact_width(f,caption)+8;
    pitch=f->height==9?8:f->height;rows=wrap(f,body,lines,296);if(rows>=128)return 0;
    for(i=0;i<rows;i++){int w=compact_width(f,lines[i])+8;if(w>width)width=w;}
    if(g.edit&&width<120)width=120;
    if(g.list) {
        g.list_count=w16q_lb_count(g.list);g.list_selected=w16q_lb_sel(g.list);g.list_top=w16q_lb_top(g.list);
        if(width<224)width=224;
        for(i=0;i<g.list_count;i++) {
            char item[256],folded[768];int w;
            if(w16q_lb_item(g.list,i,item,sizeof item)<0)return 0;fold(folded,sizeof folded,item);w=compact_width(f,folded)+8;
            if(w>width)width=w;
        }
        rows=g.list_count;
    }
    for(i=0;i<buttons;i++){int w=compact_width(f,label[i])+19;if(w>width)width=w;}
    if(width>304)return 0;if(width<112&&rows>12)width=112;
    start=v->button_page*6;if(start>=buttons){v->button_page=0;start=0;}end=start+6;if(end>buttons)end=buttons;
    action_pages=buttons>6;if(action_pages&&width<164)width=164;
    for(i=start;i<end;i++)bw[i-start]=compact_width(f,label[i])+8;
    if(!g.list){rows=wrap(f,body,lines,width-8);if(rows>=128)return 0;}
    if(!compact_layout(&a,width,rows,pitch,caption[0]!=0,g.edit!=0,bw,end-start,action_pages))return 0;
    if(a.body_page&&width<112){width=112;if(!g.list)rows=wrap(f,body,lines,width-8);
        if(!compact_layout(&a,width,rows,pitch,caption[0]!=0,g.edit!=0,bw,end-start,action_pages))return 0;}
    /* DOS's bounded Find City list uses(64,8) on an N scene. Gameplay
       overrides that anchor with the actual dialog centre in the shared helper. */
    if(v->tmpl==131)compact_at(&a,64,8);
    if(!pamiga_place_dialog(&m->canvas,window_background(m,v),v->window,a.x,a.y,a.w+3,a.h+3,
                           PAMIGA_PLACE_WINDOW))return 0;
    native_frame(m,a.x,a.y,a.w,a.h);
    if(caption[0])text(m,f,caption,a.x+4,a.y+3,15);
    if(g.list) {
        g.list_page_size=a.body_rows;
        if(v->selected<0||v->selected>=g.list_count)v->selected=g.list_selected>=0?g.list_selected:0;
        v->page=v->selected/g.list_page_size;
    }
    if(v->page*a.body_rows>=rows)v->page=0;first=v->page*a.body_rows;
    for(i=first;i<rows&&i<first+a.body_rows;i++) {
        int yy=a.body_y+(i-first)*pitch;
        if(g.list) {
            char item[256],folded[768];if(w16q_lb_item(g.list,i,item,sizeof item)<0)return 0;fold(folded,sizeof folded,item);
            if(i==v->selected)pamiga_canvas_fill(&m->canvas,(int16_t)(a.x+3),(int16_t)(yy-1),(int16_t)(a.w-4),(int16_t)pitch,11);
            text(m,f,folded,a.x+4,yy,0);hit(H_LIST,i,g.list,a.x+3,yy-1,a.w-4,pitch,0);
        } else text(m,f,lines[i],a.x+4,yy,15);
    }
    if(a.body_page) {
        if(v->page)button(m,"Back",H_PREV,g.list?1:0,0,a.x+4,a.pager_y,44,0);
        if(first+a.body_rows<rows)button(m,"More",H_NEXT,g.list?1:0,0,a.x+56,a.pager_y,44,0);
    }
    if(g.edit) {
        pamiga_menu_frame(&m->canvas,(int16_t)(a.x+4),(int16_t)a.edit_y,(int16_t)(a.w-11),11,1);
        draw_edit(&m->canvas,f,a.x+6,a.edit_y+2,a.w-16,0);
        hit(H_EDIT,g.edit_begin,g.edit,a.x+5,a.edit_y+1,a.w-10,12,0);
    }
    for(i=start;i<end;i++) {
        W16qWnd w;
        if(!w16q_wnd(btn[i],&w))continue;
        button(m,label[i],H_CONTROL,w.id,btn[i],a.x+4+a.action_x[i-start],a.action_y+14*a.action_row[i-start],bw[i-start],disabled[i]);
    }
    if(start)button(m,"Actions <",H_PREV,-1,0,a.x+4,a.action_nav,70,0);
    if(end<buttons)button(m,"Actions >",H_NEXT,-1,0,a.x+a.w-78,a.action_nav,70,0);
    if(!buttons&&!g.list&&!g.edit)hit(H_ACK,0,0,a.x,a.y,a.w+3,a.h+3,0);
    return 1;
}
static int draw_msgbox(PamigaModal *m,const W16qMsgBox *box,ModalWindow *v)
{
    const AmigaFont *f=pamiga_assets_font(m->assets,1);char body[4096],lines[128][192],caption[768],label[3][32];
    int i,rows,used=0,width=8,bw[3],pitch,first;W16qWnd top;CompactForm a;
    if(!f||box->nbtn<1||box->nbtn>3||box->nlines<0||box->nlines>W16Q_MB_LINES)return 0;
    body[0]=0;for(i=0;i<box->nlines&&i<W16Q_MB_LINES;i++) {
        char folded[480];int n;fold(folded,sizeof folded,box->line[i]);n=(int)strlen(folded);
        if(used+n+2>=(int)sizeof body)return 0;memcpy(body+used,folded,(size_t)n);used+=n;body[used++]='\n';body[used]=0;
    }
    caption[0]=0;if(w16q_wnd(box->hwnd,&top))fold(caption,sizeof caption,top.text);
    width=compact_width(f,caption)+8;rows=wrap(f,body,lines,296);if(rows>=128)return 0;
    for(i=0;i<rows;i++){int w=compact_width(f,lines[i])+8;if(w>width)width=w;}
    for(i=0;i<box->nbtn;i++){fold(label[i],sizeof label[i],box->btn[i].label);bw[i]=compact_width(f,label[i])+8;if(bw[i]+11>width)width=bw[i]+11;}
    if(width>304)return 0;if(width<112&&rows>12)width=112;
    pitch=f->height==9?8:f->height;rows=wrap(f,body,lines,width-8);
    if(!compact_layout(&a,width,rows,pitch,caption[0]!=0,0,bw,box->nbtn,0))return 0;
    if(a.body_page&&width<112){width=112;rows=wrap(f,body,lines,width-8);
        if(!compact_layout(&a,width,rows,pitch,caption[0]!=0,0,bw,box->nbtn,0))return 0;}
    if(!window_background(m,v)->map_frame) {
        W16qWnd desktop;
        if(w16q_wnd(box->hwnd,&top)&&w16q_wnd(w16q_desktop(),&desktop)) {
            int x=source_pixel(top.wr.l-(desktop.cr.l+(desktop.cr.r-desktop.cr.l-512)/2));
            int y=source_pixel(top.wr.t-(desktop.cr.t+(desktop.cr.b-desktop.cr.t-320)/2))&~1;
            compact_at(&a,x,y);
        }
    }
    copy(&m->canvas,window_background(m,v));
    if(!pamiga_place_dialog(&m->canvas,window_background(m,v),box->hwnd,a.x,a.y,a.w+3,a.h+3,
                           PAMIGA_PLACE_WINDOW))return 0;
    native_frame(m,a.x,a.y,a.w,a.h);
    if(caption[0])text(m,f,caption,a.x+4,a.y+3,11);
    if(v->page*a.body_rows>=rows)v->page=0;first=v->page*a.body_rows;
    for(i=first;i<rows&&i<first+a.body_rows;i++)text(m,f,lines[i],a.x+4,a.body_y+(i-first)*pitch,15);
    if(a.body_page) {
        if(v->page)button(m,"Back",H_PREV,0,0,a.x+4,a.pager_y,44,0);
        if(first+a.body_rows<rows)button(m,"More",H_NEXT,0,0,a.x+56,a.pager_y,44,0);
    }
    for(i=0;i<box->nbtn;i++) {
        W16qWnd w;int disabled=w16q_wnd(box->btn[i].hwnd,&w)&&!w.enabled;
        button(m,label[i],H_CONTROL,box->btn[i].id,box->btn[i].hwnd,a.x+4+a.action_x[i],a.action_y+14*a.action_row[i],bw[i],disabled);
    }
    return 1;
}
static int popup_claim(const W16qMenu *state)
{
    W16qMenuItem title;int i;
    if(state->depth<1||state->depth>=W16Q_MENU_LEVELS)return 0;
    if(g.owner&&g.owner->map_popup_owned&&state->depth==1&&!state->lv[1].sys&&pamiga_bar_selected(state,&title))
        for(i=0;i<5;i++)if(strcmp(title.text,pamiga_bar_name(i))==0)return 0;
    return 1;
}
static void popup_label(char *label,unsigned cap,const W16qMenuItem *item)
{
    char folded[4*W16Q_MENU_TEXT];
    fold(folded,sizeof folded,item->text);
    (void)snprintf(label,cap,"%c%s%s",(item->flags&8u)?'^':' ',folded,(item->flags&0x10u)?" >":"");
}
static int draw_popup(PamigaModal *m,const W16qMenu *state)
{
    const AmigaFont *f=pamiga_assets_font(m->assets,1);int level,first=1;
    struct {int x,y,w,h,selected_y;int16_t nx,ny;} box[W16Q_MENU_LEVELS];
    PamigaPopup root;char label[4*W16Q_MENU_TEXT+4];
    memset(box,0,sizeof box);memset(&root,0,sizeof root);
    if(pamiga_popup_root(&root,m->assets,state)>0) {
        int i;first=2;box[1].x=root.menu.x;box[1].y=root.menu.y;
        box[1].w=root.menu.width;box[1].h=root.menu.height;
        box[1].selected_y=root.menu.y+4;
        for(i=0;i<root.menu.lines;i++)if(root.menu.line[i].item==root.selection&&root.selection>=0)
            box[1].selected_y=root.menu.y+4+i*root.menu.row_height;
    }
    /* Admit every row and glyph before publishing any native menu. Unsupported
       dimensions retain the complete core menu rather than hiding commands. */
    for(level=1;level<=state->depth;level++) {
        int i,n=state->lv[level].n,width=0;
        if(!pamiga_popup_neutral(state,level,&box[level].nx,&box[level].ny))return 0;
        if(level<first)continue;
        if(n<=0||n>22)return 0;
        for(i=0;i<n;i++) {
            W16qMenuItem item;int w;
            if(!w16q_menu_item(state->lv[level].hmenu,i,&item)||!item.has_rect)return 0;
            if(item.flags&0x800u)continue;
            popup_label(label,sizeof label,&item);
            w=pamiga_text_width(f,(const uint8_t *)label,(uint32_t)strlen(label))+10;
            if(w>width)width=w;
        }
        if(width<70)width=70;if(width>317)return 0;
        box[level].w=width;box[level].h=n*8+8;
        box[level].x=level==1?12:box[level-1].x+box[level-1].w+2;
        if(box[level].x+width+3>320)
            box[level].x=level==1?317-width:box[level-1].x-width-2;
        if(box[level].x<0)box[level].x=0;
        box[level].y=level==1?8:box[level-1].selected_y-4;
        if(box[level].y+box[level].h+3>200)box[level].y=(197-box[level].h)&~1;
        if(box[level].y<8)box[level].y=8;
        box[level].selected_y=box[level].y+4+(state->lv[level].sel>=0?state->lv[level].sel:0)*8;
    }
    if(!pamiga_canvas_capture(&m->canvas,&m->popup_base,PAMIGA_ANCHOR_ROOT))return 0;
    for(level=1;level<=state->depth;level++) {
        int i,x=box[level].x,y=box[level].y,width=box[level].w;
        int n=level<first?root.menu.lines:state->lv[level].n;
        ModalHit *h=hit(H_POPUP,level,0,x,y,width+3,box[level].h+3,0);
        if(!h)return 0;
        /* The frame itself is neutral, never a hole to a covered parent row. */
        h->core=(W16Rect){box[level].nx,box[level].ny,(int16_t)(box[level].nx+1),(int16_t)(box[level].ny+1)};
        if(level<first)pamiga_popup_draw(&root,&m->canvas,m->map.background);
        else native_frame(m,x,y,width,box[level].h);
        for(i=0;i<n;i++) {
            int row_height=level<first?root.menu.row_height:8;
            int index=level<first&&root.menu.line[i].item>=0?root.positions[root.menu.line[i].item]:i;
            W16qMenuItem item;
            if(!w16q_menu_item(state->lv[level].hmenu,index,&item)||!item.has_rect)return 0;
            if(level>=first&&!(item.flags&0x800u)) {
                popup_label(label,sizeof label,&item);
                if(state->lv[level].sel==i)pamiga_canvas_fill(&m->canvas,(int16_t)(x+3),(int16_t)(y+4+i*8),(int16_t)(width-3),8,11);
                text(m,f,label,x+5,y+5+i*8,(item.flags&3u)?3:0);
            }
            h=hit(H_POPUP,level,0,level<first?x:x+3,y+4+i*row_height,
                  level<first?width+1:width-3,row_height,(item.flags&3u)!=0);
            if(!h)return 0;h->core=item.rect;
        }
    }
    /* Visible root bar remains navigable while nested menus track the mouse. */
    {int i;for(i=0;i<state->lv[0].n&&i<8;i++){W16qMenuItem item;ModalHit *h;
        if(w16q_menu_item(state->lv[0].hmenu,i,&item)&&item.has_rect){
            int j;for(j=0;j<5;j++)if(strcmp(item.text,pamiga_bar_name(j))==0) {
                int x=pamiga_bar_origin(j),w=pamiga_bar_width(m->assets,j);
                h=hit(H_BAR,j,0,x-3,0,w+7,8,0);if(h)h->core=item.rect;break;
            }
        }}}
    return 1;
}
#endif
void pamiga_modal_probe(PamigaModal *m,const ObsProbe *p,const PamigaCanvas *background)
{
#if CIV_OBSERVER
    if(p->id==OBS_P_ShowTextDialog) {
        if(p->phase==OBS_ENTER){int level=g.text_depth++;if(level<PAMIGA_MODAL_DEPTH){
            g.text_x[level]=(int16_t)w16q_arg16(p,2);g.text_y[level]=(int16_t)w16q_arg16(p,3);
            g.text_ra[level]=p->ra;
        }}else if(g.text_depth>0)g.text_depth--;
    }
    if(p->id==OBS_P_GR_DialogOpen) {
        if(p->phase==OBS_ENTER){int level=g.open_depth++;if(level<PAMIGA_MODAL_DEPTH){
            store_parent(&m->opening[level],background);
            /* Capture only at entry. The current opening already owns the
               full parent; the fallback shares it without a second snapshot. */
            copy(&m->base,&m->opening[level]);
        }
        if(p->ra==0x10e003c7u&&g.note_depth>0&&g.note_depth<=PAMIGA_MODAL_DEPTH)
            g.note_open[g.note_depth-1]=g.open_depth;
        }
        else if(g.open_depth>0) {
            int i;for(i=0;i<g.note_depth&&i<PAMIGA_MODAL_DEPTH;i++)
                if(g.note_open[i]==g.open_depth)g.note_open[i]=0;
            g.open_depth--;
        }
    }
    /* Ordinary map/timer/input probes must do no background work. Their rate
       follows the emulated core, not display frames; recapturing an expanded
       map here can starve the host message pump. Owners below capture on entry. */
    if(p->id==OBS_P_PromptCityName) {
        if(p->phase==OBS_ENTER) {
            if(!g.city_name_depth){g.name_valid=0;g.name_captured=capture_name_map(m,background);}
            g.city_name_depth++;
        } else {
            if(g.city_name_depth>0)g.city_name_depth--;
            if(!g.city_name_depth){g.name_captured=0;m->name_display=0;g.ready=0;}
        }
    }
    if(p->id==OBS_P_ShowLeaderMessage){
        if(p->phase==OBS_ENTER){g.leader_depth++;if(p->ra==0x11601c9bu)g.target_depth=g.leader_depth;}
        else {OBS_AT_EXIT(OBS_P_ShowLeaderMessage);if(g.target_depth==g.leader_depth)g.target_depth=0;if(g.leader_depth>0)g.leader_depth--;}
    }
    if(p->id==OBS_P_MenuZ) {
        if(p->phase==OBS_ENTER) {
            int index=g.depth++;if(index<PAMIGA_MODAL_DEPTH) {
                ModalMenu *a=&g.menu[index];int ok=1;memset(a,0,sizeof *a);
                a->origin_valid=1;a->origin_x=w16q_arg16(p,4u);a->origin_y=w16q_arg16(p,5u);
                if(p->ra==0x12200130u&&g.text_depth>0&&g.text_depth<=PAMIGA_MODAL_DEPTH) {
                    int level=g.text_depth-1;
                    if(g.text_x[level]!=0||g.text_y[level]!=0){a->origin_x=g.text_x[level];a->origin_y=g.text_y[level];}
                    a->status_place=g.text_ra[level]==0x11702874u;
                }
                a->window=(uint16_t)core_word(w16q_arg32(p,0),&ok);a->picture=core_word(PA_g_messagePicture,&ok);
                a->list_only=core_word(PA_g_messageUnderscoreAsList,&ok)!=0;
                a->required_target=p->ra==0x1160337du&&g.target_depth&&g.target_depth==g.leader_depth;
                a->valid=ok&&a->window&&parse_menu(a,w16q_arg32(p,2));
                if(a->valid&&p->ra==0x12200130u&&g.text_depth>0&&g.text_depth<=PAMIGA_MODAL_DEPTH&&
                   g.text_ra[g.text_depth-1]==0x116807e8u&&strcmp(a->title,"Select type of Government...")==0)
                    memcpy(a->title,"Select type of\nGovernment...",sizeof "Select type of\nGovernment...");
                {ModalWindow *v=window(a->window);int prior,entry_parent=v&&v->parent_ready&&(v->tmpl==136||v->tmpl==145);
                 for(prior=0;prior<index;prior++)if(g.menu[prior].window==a->window)entry_parent=0;
                 copy(&m->stack[index],entry_parent?window_background(m,v):
                      background&&(background!=&m->canvas||index>0)?background:&m->base);}
                if(a->valid&&a->list_only) {
                    int i;size_t used=strlen(a->title);for(i=0;i<a->n;i++) {
                        size_t n=strlen(a->item[i]);if(n+2>=sizeof a->title-used){a->valid=0;break;}
                        a->title[used++]='\n';memcpy(a->title+used,a->item[i],n+1);used+=n;
                    }a->n=0;
                }
                {ModalWindow *v=window(a->window);if(v)v->page=0;}
            }
        } else {if(g.depth>0)g.depth--;
            if(g.depth<PAMIGA_MODAL_DEPTH) {
                ModalWindow *v=window(g.menu[g.depth].window);if(g.quiz_depth&&v&&v->tmpl==149)g.quiz_last=g.menu[g.depth];
                memset(&g.menu[g.depth],0,sizeof g.menu[0]);
            }g.ready=0;g.pending=g.drag=-1;}
    }
    if(p->id==OBS_P_IsKeyPending&&p->phase==OBS_ENTER&&p->ra==0x12200aa5u&&g.depth>0&&g.depth<=PAMIGA_MODAL_DEPTH) {
        ModalMenu *a=&g.menu[g.depth-1];int ok=1,i,was_ready=a->ready;uint32_t mask=0;
        a->core_selected=core_word(PA_g_menuSelection,&ok);
        for(i=0;i<a->n;i++){W16qWnd w;uint16_t ctl=control(a->window,500u+(unsigned)i);
            if(!ctl||!w16q_wnd(ctl,&w)){ok=0;break;}if(!w.enabled)mask|=1u<<(unsigned)i;}
        a->disabled=mask;a->polls++;a->ready=ok;
        if(!was_ready||a->selected<0||a->selected>=a->n)a->selected=a->core_selected>=0?a->core_selected:0;
    }
    if(p->id==OBS_P_CustomizeWorldDialog) {
        if(p->phase==OBS_ENTER){g.custom_depth++;g.params=w16q_arg32(p,0);g.selected=1;copy(&m->base,background);}
        else {if(g.custom_depth)g.custom_depth--;g.ready=0;g.pending=-1;}
    }
    if(p->id==OBS_P_CompleteResearch) {
        if(p->phase==OBS_ENTER){if(!g.discovery_depth)copy(&m->base,background);
            g.discovery_depth++;g.discovery_player=w16q_arg16(p,0);g.discovery_wait=0;g.discovery_fade=0;}
        else {if(g.discovery_depth)g.discovery_depth--;g.discovery_wait=g.discovery_fade=0;}
    }
    if(p->id==OBS_P_AskCivilizationQuizQuestion) {
        if(p->phase==OBS_ENTER){g.quiz_depth++;g.quiz_target=-1;g.quiz_first=w16q_arg16(p,0)!=0;
            g.quiz_wait=g.quiz_verdict=g.quiz_fade=0;g.quiz_hint[0]=0;memset(&g.quiz_last,0,sizeof g.quiz_last);
            native_block(m,"king.txt",g.quiz_first?"QUIZ":"QUIZ2",g.quiz_intro);copy(&m->base,background);}
        else {if(g.quiz_depth)g.quiz_depth--;g.quiz_target=-1;g.ready=g.quiz_fade=0;}
    }
    if(g.quiz_depth&&p->phase==OBS_ENTER&&p->id==OBS_P_DrawCenteredScreenText&&(p->ra>>16)==0x1178) {
        char str[128];if(raw(w16q_arg32(p,0),str,sizeof str)&&strncmp(str,"Pages ",6)==0)fold(g.quiz_hint,sizeof g.quiz_hint,str);
    }
    if(g.quiz_depth&&p->phase==OBS_ENTER&&p->id==OBS_P_LoadKingText) {
        char tag[32];if(raw(w16q_arg32(p,0),tag,sizeof tag)) {
            if(strcmp(tag,"CORRECT")==0)g.quiz_verdict=1;else if(strcmp(tag,"INCORRECT")==0)g.quiz_verdict=2;
        }
    }
    if(p->id==OBS_P_GR_PicRead&&p->phase==OBS_ENTER&&g.quiz_depth) {
        int picture=w16q_arg16(p,0);if(picture>=1100&&picture<1172)g.quiz_target=picture-1100;
    }
    if(p->id==OBS_P_WaitForKeyOrClick) {
        if(p->phase==OBS_ENTER&&g.discovery_depth&&p->ra==0x11702664u)g.discovery_wait=1;
        else if(p->phase==OBS_EXIT&&g.discovery_wait)g.discovery_wait=0;
        if(g.quiz_depth&&(p->ra>>16)==0x1178)g.quiz_wait=p->phase==OBS_ENTER;
    }
    if(p->id==OBS_P_ShowUnitStackDialog&&p->phase==OBS_ENTER) {
        g.unit_civ=w16q_arg16(p,0);g.unit_first=w16q_arg16(p,1);g.unit_selected=-1;copy(&m->base,background);
    }
    if(p->id==OBS_P_DrawUnitStackList) {
        if(p->phase==OBS_EXIT)g.unit_selected=(int16_t)w16q_ret_ax();
    }
    if(p->id==OBS_P_ShowTextNoteDialog) {
        if(p->phase==OBS_ENTER) {
            int level=g.note_depth++;if(level<PAMIGA_MODAL_DEPTH) {
                ModalNote *note=&g.note[level];memset(note,0,sizeof *note);
                g.note_open[level]=0;g.note_window[level]=0;
                raw(w16q_arg32(p,0),note->prefix,sizeof note->prefix);raw(w16q_arg32(p,2),note->name,sizeof note->name);
                raw(w16q_arg32(p,4),note->title,sizeof note->title);
                /* HLP is shared by actual Help and instant advice in Win16.
                   Family belongs to the semantic caller, never that prefix. */
                if(p->ra==0x10e007e1u&&class_is(note->prefix,"HLP"))note->kind=1;
                else if(p->ra==0x10e00842u&&class_is(note->prefix,"ERR"))note->kind=2;
                else if(p->ra==0x10e00048u&&class_is(note->prefix,"HLP"))note->kind=3;
            }
            copy(&m->base,background);
        } else if(g.note_depth>0) {
            int level=--g.note_depth;if(level<PAMIGA_MODAL_DEPTH){g.note_open[level]=0;g.note_window[level]=0;}
        }
    }
    if(p->id==OBS_P_TextBoxSetup&&p->phase==OBS_ENTER) {
        uint16_t owner=w16q_active();ModalWindow *v;
        /* ShowTextNoteDialog GRopen0 creates135 hidden. SetPort targets it,
           while the active window is still the map (or another note). Bind
           the body to its exact source scope and constructor-created HWND. */
        if(p->ra==0x10e0049cu) {
            W16qWnd w;
            owner=g.note_depth>0&&g.note_depth<=PAMIGA_MODAL_DEPTH?g.note_window[g.note_depth-1]:0;
            if(!owner||!w16q_wnd(owner,&w))return;
            v=window(owner);if(!v||v->tmpl!=135)return;
        } else v=window(owner);
        if(v&&v->body_ready!=2&&v->tmpl!=136&&v->tmpl!=145) {
            if(raw(w16q_arg32(p,0),v->body,sizeof v->body))v->body_ready=1;
        }
    }
#else
    (void)m;(void)p;(void)background;
#endif
}
void pamiga_modal_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    if(e->type==OBS_WND_CREATE) {
        int i;for(i=0;i<PAMIGA_MODAL_DEPTH;i++)if(g.note_window[i]==e->hwnd)g.note_window[i]=0;
    }
    if(e->type==OBS_MENU_TRACK)g.popup_serial++;
    if(e->type==OBS_DLG_CREATE) {
        int i;for(i=0;i<32;i++)if(!g.window[i].window) {
            ModalWindow *v=&g.window[i];memset(v,0,sizeof *v);v->window=e->hwnd;v->tmpl=e->u.create.tmpl;v->selected=-1;
            if(g.owner&&g.open_depth>0&&g.open_depth<=PAMIGA_MODAL_DEPTH)
                v->parent_ready=store_parent(&g.owner->window_base[i],&g.owner->opening[g.open_depth-1]);
            if(v->tmpl==135&&g.note_depth>0&&g.note_depth<=PAMIGA_MODAL_DEPTH) {
                ModalNote *note=&g.note[g.note_depth-1];memcpy(v->title,note->title,sizeof v->title);
                if(g.open_depth>0&&g.note_open[g.note_depth-1]==g.open_depth)g.note_window[g.note_depth-1]=e->hwnd;
                v->note_kind=note->kind;
                if(v->note_kind==1||v->note_kind==2) {
                    memcpy(v->title,"--- Civilization Note ---",sizeof "--- Civilization Note ---");
                    memcpy(v->note_key,note->name,sizeof v->note_key);
                    if(g.owner)v->note_rows=native_note_rows(g.owner,v->note_kind==2?"error.txt":"help.txt",note->name);
                } else if(v->note_kind==3) {
                    unsigned j;for(j=0;note->name[j]&&j+1<sizeof v->title;j++) {
                        unsigned ch=(unsigned char)note->name[j];v->title[j]=(char)(ch>='a'&&ch<='z'?ch-32:ch);
                    }v->title[j]=0;
                    if(g.owner&&native_help(g.owner,note->name,v->body))v->body_ready=2;
                }
            }
            if((v->tmpl==146||v->tmpl==147)&&g.discovery_depth) {
                int ok=1;g.discovery_target=core_word(PA_g_researchTarget,&ok);g.modern=v->tmpl==147;
                if(ok&&g.owner){copy(&g.owner->transition,&g.owner->base);g.discovery_window=e->hwnd;
                    g.discovery_start=pamiga_now_us();g.discovery_fade=1;}
                if(!ok)g.discovery_target=-1;
            }
            break;
        }
    }
    if(e->type==OBS_WND_DESTROY) {
        int i;for(i=0;i<256;i++)if(g.pass_window[i]==e->hwnd||g.pass_edit[i]==e->hwnd){g.pass_window[i]=g.pass_edit[i]=0;g.pass_mode[i]=0;}
        for(i=0;i<PAMIGA_MODAL_DEPTH;i++)if(g.note_window[i]==e->hwnd)g.note_window[i]=0;
        if(e->hwnd==g.discovery_window){g.discovery_fade=0;g.discovery_window=0;}
        ModalWindow *v=window(e->hwnd);if(v){if(g.owner)pamiga_canvas_free(&g.owner->window_base[v-g.window]);memset(v,0,sizeof *v);}
        if(e->hwnd==g.active){g.ready=0;g.pending=g.drag=-1;g.active=0;}
    }
    if(e->type==OBS_DRAW&&e->hwnd==g.active)g.draw_serial++;
    if(e->type==OBS_EDIT&&e->u.edit.what==OBS_EDIT_SEL) {
        W16qWnd edit;if(w16q_wnd(e->hwnd,&edit)&&edit.id==103&&class_is(edit.cls,"EDIT")) {
            ModalWindow *v=window(edit.parent);if(v&&v->tmpl==137)v->edit_ready=1;
        }
    }
#else
    (void)e;
#endif
}
#if CIV_OBSERVER
static int draw_content(PamigaModal *m,uint16_t h)
{
    ModalWindow *v;W16qMsgBox box;W16qWnd top;int i;
    if(h==m->scene_window)return 0;
    if(g.depth>0&&g.depth<=PAMIGA_MODAL_DEPTH) {
        ModalMenu *a=&g.menu[g.depth-1];
        if(a->valid&&a->ready&&a->window==h){g.mode=M_MENU;g.menu_index=g.depth-1;g.selected=a->selected;
            v=window(h);g.ready=g.quiz_depth&&v&&v->tmpl==149?draw_quiz(m,v,a):draw_menu(m,a);return g.ready;}
    }
    if(w16q_wnd(h,&top)&&class_is(top.cls,"#MsgBox")&&w16q_msgbox(h,&box)) {
        v=window(h);if(!v)for(i=0;i<32;i++)if(!g.window[i].window){v=&g.window[i];memset(v,0,sizeof *v);v->window=h;
            v->parent_ready=store_parent(&m->window_base[i],m->popup_parent?m->popup_parent:&m->base);break;}
        if(!v)return 0;g.mode=M_FORM;g.ready=draw_msgbox(m,&box,v);return g.ready;
    }
    v=window(h);if(!v)return 0;
    if(v->tmpl==143&&g.custom_depth){g.mode=M_CUSTOM;g.ready=draw_custom(m,v);return g.ready;}
    if((v->tmpl==146||v->tmpl==147)&&g.discovery_depth){g.mode=M_DISCOVERY;g.ready=draw_discovery(m,v);return g.ready;}
    if(v->tmpl==141&&g.unit_first>=0){g.mode=M_STACK;g.ready=draw_stack(m,v);return g.ready;}
    if(v->tmpl==149&&g.quiz_depth){g.mode=M_QUIZ;g.ready=draw_quiz(m,v,g.quiz_last.valid?&g.quiz_last:NULL);return g.ready;}
    /* These are custom native scenes, not generic controls/forms. Before
       their actual owner is ready, its exact opening may hold the parent;
       unsupported/failed owners must expose their complete core canvas. */
    if(v->tmpl==129||v->tmpl==130||v->tmpl==140||v->tmpl==141||v->tmpl==142||
       v->tmpl==143||v->tmpl==146||v->tmpl==147||v->tmpl==148||v->tmpl==149||
       v->tmpl==136||v->tmpl==145)return 0;
    if(v->tmpl==137&&!v->edit_ready)return 0;
    if(v->tmpl==137&&g.city_name_depth){g.mode=M_FORM;g.ready=draw_city_name(m,v);return g.ready;}
    /* Known program dialogs and any future resource-template dialog retain
       their core text/actions in the native common frame. Specialized owners
       have final priority and replace this generic representation. */
    g.mode=M_FORM;g.ready=draw_form(m,v);
    (void)i;return g.ready;
}
#endif
int pamiga_modal_draw(PamigaModal *m)
{
#if CIV_OBSERVER
    uint16_t h=w16q_active();W16qMenu state;
    int fresh_popup=g.mode!=M_POPUP||g.active!=h||g.popup_snapshot_serial!=g.popup_serial;
    g.ready=0;g.nhit=0;g.mode=M_NONE;g.edit=g.list=0;g.serial++;
    if(m){if(!m->name_display)g.name_valid=0;m->name_display=0;}
    if(!m||!m->assets||!active(h))return 0;
    if(g.quiz_fade&&g.quiz_fade<3&&present_profile_visible()!=PRESENT_PROFILE_AMIGA){g.quiz_fade=0;g.pending=-1;}
    if(g.active!=h){g.pending=g.drag=-1;if(g.quiz_fade<3)g.quiz_fade=0;g.active=h;}
    if(w16q_menu_state(&state)&&popup_claim(&state)) {
        if(fresh_popup) {
            const PamigaCanvas *parent=m->popup_parent;
            /* A generic parent has no specialized profile owner. Rebuild its
               current contents before opening, even if the last visible frame
               was another popup on this same HWND. Never snapshot that popup. */
            if(!parent){if(!draw_content(m,h))return 0;parent=pamiga_modal_canvas(m);}
            if(!pamiga_canvas_capture(&m->popup_base,parent,PAMIGA_ANCHOR_ROOT))return 0;
            g.nhit=0;g.edit=g.list=0;m->name_display=0;
        }
        g.popup_snapshot_serial=g.popup_serial;
        g.mode=M_POPUP;g.popup=state;g.ready=draw_popup(m,&state);return g.ready;
    }
    return draw_content(m,h);
#else
    (void)m;return 0;
#endif
}
int pamiga_modal_pointer_hidden(void){return g.mode==M_DISCOVERY;}
int pamiga_modal_popup_ready(void){return g.ready&&g.mode==M_POPUP;}
int pamiga_modal_note_ready(void){
#if CIV_OBSERVER
    ModalWindow *v=window(g.active);return g.ready&&g.mode==M_FORM&&v&&v->note_kind;
#else
    return 0;
#endif
}
int pamiga_modal_owned(const HostEvent *e)
{
    return (e->type==HOST_EV_KEYDOWN&&(g.keys[e->vk&255u]||g.pass_keys[e->vk&255u]))||
           (e->type==HOST_EV_KEYUP&&(g.keys[e->vk&255u]||g.pass_keys[e->vk&255u]))||
        (g.mouse&&(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP||e->type==HOST_EV_MOUSEMOVE));
}
int pamiga_modal_menu_context(const HostEvent *e,uint16_t *window,uint32_t *serial)
{
#if CIV_OBSERVER
    W16qMenu state;int b,bit;
    if(!e||!window||!serial)return 0;
    if(e->type==HOST_EV_LBUTTONUP)b=0;
    else if(e->type==HOST_EV_RBUTTONUP)b=1;
    else if(e->type==HOST_EV_MOUSEMOVE)b=(g.mouse&1)?0:(g.mouse&2)?1:-1;
    else return 0;
    bit=b<0?0:1<<b;
    if(bit&&(g.mouse&bit)) {
        if(!(g.pass_mouse&bit)||!g.pass_menu_serial[b])return 0;
        if(!w16q_menu_state(&state)||state.hwnd!=g.pass_menu_window[b]||
           g.pass_menu_serial[b]!=g.popup_serial||!active(state.hwnd))return 0;
        *window=g.pass_menu_window[b];*serial=g.pass_menu_serial[b];return *window!=0;
    }
    if(!g.ready||g.mode!=M_POPUP||!active(g.active)||!w16q_menu_state(&state)||state.hwnd!=g.active)return 0;
    *window=g.active;*serial=g.popup_serial;return *window!=0&&*serial!=0;
#else
    (void)e;(void)window;(void)serial;return 0;
#endif
}
int pamiga_modal_menu_point(PamigaModal *m,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    W16qMenu state;int ix,i;
    if(!m||!e||!out||max<1||e->frame!=PI_FRAME_AMIGA||e->ch==PI_CH_CAPTURE_LOST||
       !g.ready||g.mode!=M_POPUP||pamiga_view()!=PAMIGA_VIEW_MODAL||
       present_profile_visible()!=PRESENT_PROFILE_AMIGA||!active(g.active)||
       g.popup_snapshot_serial!=g.popup_serial||!w16q_menu_state(&state)||state.hwnd!=g.active)return 0;
    ix=point(e->x,e->y);
    if(e->y>=0&&e->y<8) {
        int bar=pamiga_bar_hit(m->assets,e->x);ix=-1;
        for(i=0;i<g.nhit;i++)if(g.hit[i].kind==H_BAR&&g.hit[i].index==bar){ix=i;break;}
    }
    out[0]=*e;out[0].frame=0;out[0].x=out[0].y=-1;
    if(ix>=0){out[0].x=(int16_t)((g.hit[ix].core.l+g.hit[ix].core.r)/2);
        out[0].y=(int16_t)((g.hit[ix].core.t+g.hit[ix].core.b)/2);}
    return 1;
#else
    (void)m;(void)e;(void)out;(void)max;return 0;
#endif
}
void pamiga_modal_menu_finish(const HostEvent *e)
{
    int b,bit;if(!e)return;
    if(e->type==HOST_EV_LBUTTONUP)b=0;else if(e->type==HOST_EV_RBUTTONUP)b=1;else return;
    bit=1<<b;g.pass_mouse&=~bit;g.mouse&=~bit;g.pass_menu_window[b]=0;g.pass_menu_serial[b]=0;
}
#if CIV_OBSERVER
static void acknowledge_note(ModalWindow *v)
{
    int i;uint16_t ctl;
    if(v->page!=v->note_page_drawn)return;
    /* Compatibility pages must be readable through the ordinary native
     * acknowledgment gesture. Only its last page submits the core's OK. */
    for(i=0;i<g.nhit;i++)if(g.hit[i].kind==H_NEXT&&g.hit[i].index==0){v->page++;return;}
    ctl=control(g.active,101);if(ctl){queue(0,ctl,0);g.stage=-1;}
}
static void activate_hit(PamigaModal *m,int index)
{
    ModalHit *h;ModalWindow *v=window(g.active);if(index<0||index>=g.nhit)return;h=&g.hit[index];if(h->disabled)return;
    if(h->kind==H_PREV||h->kind==H_NEXT) {
        int d=h->kind==H_NEXT?1:-1;
        if(v&&v->note_kind&&v->page!=v->note_page_drawn)return;
        if(h->index==-1&&v){if(v->button_page+d>=0)v->button_page+=d;}
        else if(g.mode==M_MENU&&h->index>=2){ModalMenu *a=&g.menu[g.menu_index];int sel=h->index-2;if(sel>=0&&sel<a->n)a->selected=sel;}
        else if(v) {if(g.list&&h->index){int sel=(v->page+d)*g.list_page_size;if(sel>=0&&sel<g.list_count)v->selected=sel;}
                    else if(v->page+d>=0)v->page+=d;}
        return;
    }
    if(h->kind==H_OPTION){g.menu[g.menu_index].selected=h->index;queue(h->index,101,1);}
    else if(h->kind==H_HELP){W16qWnd w;if(w16q_wnd(h->control,&w))queue(g.menu[g.menu_index].selected,w.id,1);}
    else if(h->kind==H_LIST){if(v)v->selected=h->index;queue(h->index,101,1);}
    else if(h->kind==H_CUSTOM){g.selected=h->index;queue(h->index,803+(v?v->custom_row*4:0)+h->index,1);}
    else if(h->kind==H_STACK){queue(h->index,-2,0);}
    else if(h->kind==H_CONTROL){queue(0,h->control,0);g.stage=-1;}
    else if(h->kind==H_ACK){
        if(g.mode==M_FORM&&v&&v->note_kind)acknowledge_note(v);
        else queue(0,g.mode==M_MENU?101:-3,0);
    }
    (void)m;
}
#endif
int pamiga_modal_filter(PamigaModal *m,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    unsigned vk=e->vk&255u;int ix=e->frame==PI_FRAME_AMIGA?point(e->x,e->y):-1;
    if(g.action==-6&&(e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_CHAR||
       e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN||
       (e->type==HOST_EV_KEYUP&&vk==16)))g.pending=-1;
    if(e->type==HOST_EV_KEYUP) {
        if(g.pass_keys[vk]){g.pass_keys[vk]=g.pass_mode[vk]=0;g.pass_window[vk]=g.pass_edit[vk]=0;if(max){out[0]=*e;out[0].frame=0;return 1;}}
        g.keys[vk]=0;return 0;
    }
    if(e->type==HOST_EV_KEYDOWN&&g.pass_keys[vk]){
        /* Raw edit/menu keys can repeat only while that exact input context
         * still owns them. Their eventual raw release remains paired. */
        if(g.ready&&g.active==g.pass_window[vk]&&g.mode==g.pass_mode[vk]&&
           (g.mode==M_POPUP?g.pass_serial[vk]==g.popup_serial:g.edit==g.pass_edit[vk])&&pamiga_view()==PAMIGA_VIEW_MODAL&&
           present_profile_visible()==PRESENT_PROFILE_AMIGA&&active(g.active)&&max){out[0]=*e;out[0].frame=0;return 1;}
        return 0;
    }
    /* A key consumed by an earlier native page cannot become a raw edit or
     * tracked-popup press after that page closes. Keep its release owned. */
    if(e->type==HOST_EV_KEYDOWN&&g.keys[vk])return 0;
    if(e->type==HOST_EV_MOUSEMOVE&&g.pass_mouse) {
        uint16_t press_window;uint32_t press_serial;
        if(!pamiga_modal_menu_context(e,&press_window,&press_serial))return 0;
    }
    if((e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP)&&g.pass_mouse) {
        int right=e->type==HOST_EV_RBUTTONUP,bit=right?2:1;
        if(g.pass_mouse&bit){
            uint16_t press_window=g.pass_menu_window[right];uint32_t press_serial=g.pass_menu_serial[right];
            pamiga_modal_menu_finish(e);
            if(max){out[0]=*e;out[0].frame=0;out[0].x=out[0].y=-1;
                if(g.mode==M_POPUP&&g.ready&&pamiga_view()==PAMIGA_VIEW_MODAL&&
                   present_profile_visible()==PRESENT_PROFILE_AMIGA&&active(g.active)&&
                   e->frame==PI_FRAME_AMIGA&&press_window==g.active&&press_serial==g.popup_serial&&
                   ix>=0&&e->ch!=PI_CH_CAPTURE_LOST) {
                    out[0].x=(int16_t)((g.hit[ix].core.l+g.hit[ix].core.r)/2);
                    out[0].y=(int16_t)((g.hit[ix].core.t+g.hit[ix].core.b)/2);
                }return 1;}
            return 0;}
    }
    if(g.mode==M_POPUP&&g.ready&&pamiga_view()==PAMIGA_VIEW_MODAL&&
       present_profile_visible()==PRESENT_PROFILE_AMIGA&&active(g.active)) {
        if(e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_CHAR) {
            if(e->type==HOST_EV_KEYDOWN){g.pass_keys[vk]=1;g.pass_window[vk]=g.active;g.pass_edit[vk]=0;g.pass_mode[vk]=(uint8_t)g.mode;g.pass_serial[vk]=g.popup_serial;}
            if(max){out[0]=*e;out[0].frame=0;return 1;}return 0;
        }
        if(e->frame==PI_FRAME_AMIGA&&e->y>=0&&e->y<8) {
            int bar=pamiga_bar_hit(m->assets,e->x),i;ix=-1;
            for(i=0;i<g.nhit;i++)if(g.hit[i].kind==H_BAR&&g.hit[i].index==bar){ix=i;break;}
        }
        if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN)g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;
        if(e->type==HOST_EV_LBUTTONUP)g.mouse&=~1;if(e->type==HOST_EV_RBUTTONUP)g.mouse&=~2;
        if(max&&e->ch!=PI_CH_CAPTURE_LOST){out[0]=*e;out[0].frame=0;out[0].x=out[0].y=-1;
            if(ix>=0){out[0].x=(int16_t)((g.hit[ix].core.l+g.hit[ix].core.r)/2);out[0].y=(int16_t)((g.hit[ix].core.t+g.hit[ix].core.b)/2);}
            if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN) {
                int right=e->type==HOST_EV_RBUTTONDOWN;g.pass_mouse|=right?2:1;g.pass_x[right]=out[0].x;g.pass_y[right]=out[0].y;
                g.pass_menu_window[right]=g.active;g.pass_menu_serial[right]=g.popup_serial;
            } else if(e->type==HOST_EV_MOUSEMOVE) {
                if(g.pass_mouse&1){g.pass_x[0]=out[0].x;g.pass_y[0]=out[0].y;}
                if(g.pass_mouse&2){g.pass_x[1]=out[0].x;g.pass_y[1]=out[0].y;}
            }
            return 1;}
        return 0;
    }
    if(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP) {
        int bit=e->type==HOST_EV_LBUTTONUP?1:2,held=g.mouse&bit;g.mouse&=~bit;
        if(e->ch==PI_CH_CAPTURE_LOST){g.mouse=0;g.drag=-1;return 0;}
        if(held&&g.drag>=0&&ix==g.drag&&g.ready&&pamiga_view()==PAMIGA_VIEW_MODAL&&
           !g.mouse&&!(e->buttons&(uint16_t)(3^bit))&&
           g.active==g.drag_window&&g.mode==g.drag_mode&&g.depth==g.drag_depth&&
           present_profile_visible()==PRESENT_PROFILE_AMIGA&&active(g.active)&&e->ch!=PI_CH_CAPTURE_LOST&&g.pending<0)activate_hit(m,ix);
        g.drag=-1;return 0;
    }
    if(!g.ready||pamiga_view()!=PAMIGA_VIEW_MODAL||present_profile_visible()!=PRESENT_PROFILE_AMIGA||!active(g.active))return 0;
    if(g.mode==M_MENU&&!g.menu[g.menu_index].ready)return 0;
    if(g.mode==M_DISCOVERY&&g.discovery_fade) {
        if(e->type==HOST_EV_KEYDOWN)g.keys[vk]=1;
        if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN)g.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;
        g.drag=-1;return 0;
    }
    if(e->type==HOST_EV_MOUSEMOVE) {
        if((g.mouse&1)&&ix>=0&&!g.hit[ix].disabled&&g.mode==M_MENU&&g.hit[ix].kind==H_OPTION)g.menu[g.menu_index].selected=g.hit[ix].index;
        return 0;
    }
    if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN) {
        int right=e->type==HOST_EV_RBUTTONDOWN,bit=right?2:1;
        if(g.mouse&bit)return 0;g.mouse|=bit;g.drag=ix;
        g.drag_window=g.active;g.drag_mode=g.mode;g.drag_depth=g.depth;
        {ModalWindow *v=window(g.active);
         if(g.mode==M_FORM&&v&&v->note_kind&&(ix<0||g.hit[ix].kind==H_ACK)&&g.pending<0) {
            /* Native WaitForIt accepts either fresh mouse button anywhere;
               retain ownership of the later physical release. */
            acknowledge_note(v);g.drag=-1;return 0;
         }}
        if(right&&g.pending<0) {
            g.drag=-1;
            if(g.mode==M_MENU){if(!g.menu[g.menu_index].required_target)queue(g.menu[g.menu_index].selected,102,0);}
            else if(g.mode==M_CUSTOM){ModalWindow *v=window(g.active);queue(0,806+(v?v->custom_row*4:0),0);}
        } else if(ix>=0&&g.hit[ix].kind==H_EDIT) {
            int j,index=g.edit_begin;int16_t x,y;
            /* Keep raw byte positions through folding and horizontal scroll;
               let the core's own font metrics place its click/caret. */
            for(j=g.edit_begin;j<g.edit_end;j++) {
                if(e->x<(g.edit_x[j]+g.edit_x[j+1])/2)break;
                index=j+1;
            }
            if(max>=3&&w16q_edit_point(g.edit,(uint16_t)index,&x,&y)) {
                g.drag=-1;return click_point(g.edit,x,y,out,max);
            }
            if(max>=3&&w16q_edit_point(g.edit,0,&x,&y)) {
                int sent=click_point(g.edit,x,y,out,max);
                if(sent){queue(index,-6,0);g.pending_edit=g.edit;g.stage=-2;g.drag=-1;}
                return sent;
            }
        }
        return 0;
    }
    if(g.edit&&(e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_CHAR)) {
        if(e->type==HOST_EV_KEYDOWN&&vk==27&&g.city_name_depth) {
            uint16_t cancel=control(g.active,102);
            g.keys[vk]=1;if(cancel){queue(0,cancel,0);g.stage=-1;}return 0;
        }
        if(e->type==HOST_EV_KEYDOWN){g.pass_keys[vk]=1;g.pass_window[vk]=g.active;g.pass_edit[vk]=g.edit;g.pass_mode[vk]=(uint8_t)g.mode;}
        if(max){out[0]=*e;out[0].frame=0;return 1;}return 0;
    }
    if(e->type==HOST_EV_KEYDOWN) {
        ModalWindow *v=window(g.active);int i;
        if(g.keys[vk])return 0;g.keys[vk]=1;if(g.pending>=0)return 0;
        if(vk==16||vk==17||vk==18||vk==20||vk==144)return 0;
        if(g.mode==M_FORM&&v&&v->note_kind) {
            if(vk==33||vk==34) {
                int paged=0;for(i=0;i<g.nhit;i++)if(g.hit[i].kind==H_PREV||g.hit[i].kind==H_NEXT){paged=1;break;}
                if(paged){int kind=vk==33?H_PREV:H_NEXT;for(i=0;i<g.nhit;i++)if(g.hit[i].kind==kind){activate_hit(m,i);break;}return 0;}
            }
            acknowledge_note(v);return 0;
        }
        if(g.mode==M_MENU) {
            ModalMenu *a=&g.menu[g.menu_index];int next=a->selected;
            if(vk==38){while(next>0){next--;if(!(a->disabled&(1u<<(unsigned)next)))break;}}
            else if(vk==40){while(next+1<a->n){next++;if(!(a->disabled&(1u<<(unsigned)next)))break;}}
            else if(vk==33||vk==34){int kind=vk==33?H_PREV:H_NEXT;for(i=0;i<g.nhit;i++)if(g.hit[i].kind==kind){activate_hit(m,i);break;}return 0;}
            else if(vk==27){if(!a->required_target)queue(a->selected,102,0);return 0;}
            else if(vk==112){uint16_t ctl=help_control(g.active);W16qWnd w;if(ctl&&w16q_wnd(ctl,&w))queue(a->selected,w.id,1);return 0;}
            else if(vk==13||vk==32){
                int options=0;for(i=0;i<g.nhit;i++)if(g.hit[i].kind==H_OPTION)options++;
                if(!options){for(i=g.nhit-1;i>=0;i--)if(g.hit[i].kind==H_NEXT||g.hit[i].kind==H_ACK){activate_hit(m,i);return 0;}}
                if(!a->n||!(a->disabled&(1u<<(unsigned)a->selected)))queue(a->selected,101,a->n!=0);return 0;}
            else for(i=a->selected+1;i<a->n;i++){unsigned ch=(unsigned char)a->item[i][0];if(ch>='a'&&ch<='z')ch-=32;if(ch==vk){next=i;break;}}
            if(next>=0&&next<a->n&&!(a->disabled&(1u<<(unsigned)next)))a->selected=next;
        } else if(g.mode==M_CUSTOM) {
            if(vk==38&&g.selected>0)g.selected--;else if(vk==40&&g.selected<2)g.selected++;
            else if(vk==13||vk==32)queue(g.selected,803+(v?v->custom_row*4:0)+g.selected,1);
            else if(vk==112)queue(0,806+(v?v->custom_row*4:0),0);
            else if(vk==27){queue(0,cancel_control(g.active),0);g.stage=-1;}
        } else if(g.list&&v) {
            int next=v->selected;if(vk==38&&next>0)next--;else if(vk==40&&next+1<g.list_count)next++;
            else if(vk==33)next=next>=g.list_page_size?next-g.list_page_size:0;
            else if(vk==34)next=next+g.list_page_size<g.list_count?next+g.list_page_size:g.list_count-1;
            else if(vk==36)next=0;else if(vk==35)next=g.list_count-1;
            else if(vk==13||vk==32)queue(v->selected,101,1);
            else if(vk==27){queue(0,cancel_control(g.active),0);g.stage=-1;}
            v->selected=next;
        } else if(g.mode==M_DISCOVERY) {if(g.discovery_wait)queue(0,-3,0);}
        else if(g.mode==M_QUIZ) {if(g.quiz_wait)queue(0,-3,0);}
        else if(g.mode==M_STACK&&v&&(vk==38||vk==40)) {
            if(v->selected<0)v->selected=0;else if(vk==38&&v->selected>0)v->selected--;else if(vk==40)v->selected++;
            for(i=0;i<g.nhit;i++)if(g.hit[i].kind==H_STACK&&g.hit[i].index==v->selected){queue(v->selected,-2,0);break;}
        }
        else if(vk==33||vk==34) {
            int kind=vk==33?H_PREV:H_NEXT;
            for(i=0;i<g.nhit;i++)if(g.hit[i].kind==kind){activate_hit(m,i);break;}
        }
        else if(vk==27){uint16_t ctl=cancel_control(g.active);if(ctl){queue(0,ctl,0);g.stage=-1;}else queue(0,v&&v->body_ready==2?-3:-4,0);}
        else if(vk==13||vk==32||(v&&v->body_ready==2)) {
            uint16_t ctl=control(g.active,101);if(ctl){queue(0,ctl,0);g.stage=-1;}else queue(0,-3,0);
        } else for(i=0;i<g.nhit;i++)if(g.hit[i].kind==H_CONTROL) {
            W16qWnd w;unsigned ch;if(!w16q_wnd(g.hit[i].control,&w))continue;
            {const char *p=strchr(w.text,'&');ch=(unsigned char)(p&&p[1]?p[1]:w.text[0]);}
            if(ch>='a'&&ch<='z')ch-=32;if(ch==vk){activate_hit(m,i);break;}
        }
    }
    return 0;
#else
    (void)m;(void)e;(void)out;(void)max;return 0;
#endif
}
int pamiga_modal_release(PamigaModal *m,HostEvent *out,int max)
{
#if CIV_OBSERVER
    uint64_t now=pamiga_now_us();int n=0;
    if(g.pending<0)return 0;
    if(!g.ready||pamiga_view()!=PAMIGA_VIEW_MODAL||present_profile_visible()!=PRESENT_PROFILE_AMIGA||
       g.active!=g.pending_window||!active(g.active)||now>=g.expires){g.pending=-1;if(g.quiz_fade<3)g.quiz_fade=0;return 0;}
    if(now<g.due)return 0;
    if(g.action==-6) {
        W16qEdit e;
        if(g.edit!=g.pending_edit||!w16q_edit(g.edit,&e)||g.pending>e.len){g.pending=-1;return 0;}
        if(!e.focus)return 0;
        /* Input release can run before the posted focus/click is dispatched.
           Observe its byte-zero result before evaluating target completion. */
        if(g.stage==-2){if(e.caret!=0)return 0;g.stage=0;}
        if(e.caret==g.pending){g.pending=-1;return 0;}
        if(g.stage&&e.caret==g.wait_value)return 0;
        n=key(out,max,e.caret<g.pending?39u:37u,0);
        if(n){g.stage=1;g.wait_value=e.caret;g.due=now+1000u;}return n;
    }
    if(g.stage==-1){uint16_t ctl=(uint16_t)g.action;g.pending=-1;return core_click(ctl,out,max);}
    if(g.action==-3) {
        /* Native9E000 returns through1EF02 after the final verdict. The
         * first failed attempt has no verdict wait and retries without fade. */
        if(g.mode==M_QUIZ&&g.quiz_wait&&g.quiz_verdict) {
            if(!g.quiz_fade){g.quiz_fade=1;g.quiz_fade_start=now;memcpy(g.quiz_fade_rgb,m->canvas.rgb,768);return 0;}
            if(g.quiz_fade!=2)return 0;
            {int sent=key(out,max,13,13);if(sent){g.pending=-1;g.quiz_fade=3;}return sent;}
        }
        g.pending=-1;return key(out,max,13,13);
    }
    if(g.action==-4){g.pending=-1;return key(out,max,27,27);}
    if(g.action==-2) {
        int row=g.pending;g.pending=-1;return click_point(g.active,8,5+33*row+16,out,max);
    }
    if(g.mode==M_CUSTOM) {
        ModalWindow *v=window(g.active);int ok=1,value;
        if(!v){g.pending=-1;return 0;}
        if(g.action%4==2){g.pending=-1;return core_click(control(g.active,(unsigned)g.action),out,max);}
        if(!g.stage){n=core_click(control(g.active,(unsigned)g.action),out,max);if(n){g.stage=1;g.wait_serial=(int)g.draw_serial;}return n;}
        value=core_word(near_add(g.params,2u*(unsigned)v->custom_row),&ok);if(!ok||value!=g.pending)return 0;
        if(g.draw_serial==(uint32_t)g.wait_serial)return 0;
        g.pending=-1;if(v->custom_row<3){v->custom_row++;g.selected=1;return 0;}
        return core_click(control(g.active,101),out,max);
    }
    if(g.mode==M_MENU) {
        ModalMenu *a=&g.menu[g.menu_index];
        if(!a->ready)return 0;
        if(!a->n){uint16_t ctl=control(g.active,(unsigned)g.action);g.pending=-1;
            return g.action==102&&!ctl?key(out,max,27,27):core_click(ctl,out,max);}
        if(a->core_selected==g.pending) {
            uint16_t ctl=control(g.active,(unsigned)g.action);g.pending=-1;
            return g.action==102&&!ctl?key(out,max,27,27):core_click(ctl,out,max);
        }
        if(g.stage&&a->polls==(uint32_t)g.wait_serial)return 0;
        if(g.stage&&a->core_selected==g.wait_value)return 0;
        if(g.pending<=20)n=core_click(control(g.active,500u+(unsigned)g.pending),out,max);
        else n=key(out,max,'2','2');
        if(n){g.stage=1;g.wait_serial=(int)a->polls;g.wait_value=a->core_selected;}return n;
    }
    if(g.list) {
        int selected=w16q_lb_sel(g.list);
        if(w16q_focus()!=g.list) {
            if(g.stage==-2)return 0;
            n=click_point(g.list,4,4,out,max);if(n){g.stage=-2;g.wait_value=-999;}return n;
        }
        if(g.stage==-2)g.stage=0;
        if(selected==g.pending){g.pending=-1;return core_click(control(g.active,(unsigned)g.action),out,max);}
        if(g.stage&&selected==g.wait_value)return 0;
        if(!g.stage){n=key(out,max,36,0);g.stage=1;}
        else n=key(out,max,selected<g.pending?40u:38u,0);
        if(n)g.wait_value=selected;return n;
    }
    g.pending=-1;(void)m;
#else
    (void)m;(void)out;(void)max;
#endif
    return 0;
}
