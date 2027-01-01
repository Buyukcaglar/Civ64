/* Native8f000/8f3e0 save/load menus; common source contract in
 * docs/amiga-modal-source-contract.md. The core still owns actual file I/O. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "observe.h"
#include "input.h"
#include "w16_obs.h"
#include "dos/pdos_scn_slots.h"
#include "dos/pdos_charmap.h"
#include "pamiga_slots.h"
static struct {
    const PamigaAssets *assets;
    PamigaCanvas canvas;
    PamigaMenu menu;
    HostDataFile files[PDOS_SLOTS_FILES],slot[PDOS_SLOTS_N];
    uint8_t *file,*scratch;
    char free_name[13],last_name[13],replay_stem[9],replay_name[13];
    int pending,live,shown,save,selected,last,drag,mouse,n;
    int replay,confirm,cursor;
    uint8_t keys[256];
} s;
static uint32_t be32(const uint8_t *p)
{return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
int pamiga_slots_init(const PamigaAssets *assets)
{
    memset(&s,0,sizeof s);s.assets=assets;s.last=s.drag=-1;
    s.file=(uint8_t *)host_alloc(PDOS_SLOTS_FILE_CAP);
    s.scratch=(uint8_t *)host_alloc(PDOS_SLOTS_IMAGE);
    return pamiga_canvas_init(&s.canvas,320,200);
}
void pamiga_slots_free(void)
{
    pamiga_canvas_free(&s.canvas);host_free(s.file);host_free(s.scratch);memset(&s,0,sizeof s);
}
void pamiga_slots_reset(void)
{
    s.pending=s.live=s.shown=s.mouse=s.replay=s.confirm=0;s.selected=0;s.last=s.drag=-1;
    memset(s.keys,0,sizeof s.keys);s.last_name[0]=0;
}
void pamiga_slots_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    int kind=p->id==OBS_P_LoadGameFromFileDialog&&p->ra==0x11e00807u?PAMIGA_SLOTS_LOAD:
             p->id==OBS_P_ShowSaveFileDialog&&(p->ra==0x1198017du||p->ra==0x118000acu)?PAMIGA_SLOTS_SAVE:0;
    if(!kind)return;
    if(p->phase==OBS_ENTER){s.pending=kind;s.shown=s.live=s.mouse=0;s.drag=-1;
        s.replay=p->id==OBS_P_ShowSaveFileDialog&&p->ra==0x118000acu;s.confirm=0;
        if(s.replay) {
            char name[128];unsigned i,n=w16q_strn(w16q_argptr(p,4),name,sizeof name),used=0;
            memset(s.replay_stem,0,sizeof s.replay_stem);
            for(i=0;i<n&&name[i]!='.'&&used<8;i++) {
                unsigned ch=(unsigned char)name[i];if(ch>='a'&&ch<='z')ch-=32;
                if((ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-')s.replay_stem[used++]=(char)ch;
            }
            s.cursor=(int)used;
        }
    }
    else {s.pending=s.shown=s.live=s.mouse=0;s.drag=-1;}
#else
    (void)p;
#endif
}
int pamiga_slots_pending(void){return s.pending;}
static int append(uint8_t *dst,uint32_t *used,const uint8_t *src,uint32_t n)
{
    if(!src||n>=PAMIGA_MENU_TEXT-*used)return 0;memcpy(dst+*used,src,n);*used+=n;dst[*used]=0;return 1;
}
static int source(uint8_t *dst,uint32_t *used,unsigned hunk,uint32_t off)
{
    uint32_t n;const uint8_t *p=pamiga_assets_string(s.assets,hunk,off,&n);return append(dst,used,p,n);
}
static void draw(void)
{
    const AmigaImage *im=pamiga_assets_image(s.assets,"sp299.pix");int i;
    pamiga_canvas_fill(&s.canvas,0,0,320,200,15);
    if(s.save&&im) {
        /* Native2fb92's first ornamental variant, without a presentation RNG draw. */
        static const int sx[4]={192,200,208,216},dx[4]={0,312,0,312},dy[4]={0,0,192,192};
        for(i=0;i<4;i++)pamiga_canvas_image(&s.canvas,im,(int16_t)sx[i],120,8,8,(int16_t)dx[i],(int16_t)dy[i],0);
        for(i=8;i<192;i+=8){pamiga_canvas_image(&s.canvas,im,216,128,8,8,0,(int16_t)i,0);pamiga_canvas_image(&s.canvas,im,200,128,8,8,312,(int16_t)i,0);}
        for(i=8;i<312;i+=8){pamiga_canvas_image(&s.canvas,im,192,128,8,8,(int16_t)i,0,0);pamiga_canvas_image(&s.canvas,im,208,128,8,8,(int16_t)i,192,0);}
    }
    if(s.replay) {
        const AmigaFont *f=pamiga_assets_font(s.assets,1);char title[160],filename[32];
        if(s.confirm) {
            (void)snprintf(title,sizeof title,"Replace %s?\n No\n Yes\n",s.replay_name);
            if(pamiga_menu_build(&s.menu,f,(const uint8_t *)title,(uint32_t)strlen(title),48,64))pamiga_menu_draw(&s.canvas,&s.menu,s.selected);
        } else {
            static const uint8_t menu[]=" Save\n Cancel\n";
            (void)snprintf(title,sizeof title,"Name your replay file:");
            pamiga_canvas_text(&s.canvas,f,48,38,(const uint8_t *)title,(uint32_t)strlen(title),0,15,0);
            pamiga_menu_frame(&s.canvas,48,58,220,16,1);
            (void)snprintf(filename,sizeof filename,"%s.REP",s.replay_stem);
            pamiga_canvas_text(&s.canvas,f,54,63,(const uint8_t *)filename,(uint32_t)strlen(filename),0,7,0);
            pamiga_canvas_fill(&s.canvas,(int16_t)(54+pamiga_text_width(f,(const uint8_t *)s.replay_stem,(uint32_t)s.cursor)),62,1,10,0);
            if(pamiga_menu_build(&s.menu,f,menu,sizeof menu-1,48,88)){s.menu.disabled=s.replay_stem[0]?0u:1u;pamiga_menu_draw(&s.canvas,&s.menu,s.selected);}
        }
        return;
    }
    pamiga_menu_draw(&s.canvas,&s.menu,s.selected);
}
int pamiga_slots_open(void)
{
    uint8_t text[PAMIGA_MENU_TEXT];uint32_t used=0,n,i;
    const AmigaImage *pal;const uint8_t *ranks;uint32_t rankn;
    if(!s.pending||!s.assets||!s.file||!s.scratch)return 0;
    if(s.replay) {
        pal=pamiga_assets_image(s.assets,"sp256.pal");if(pal)pamiga_canvas_palette(&s.canvas,pal->rgb);
        s.save=1;s.selected=s.confirm=s.mouse=0;s.drag=-1;s.live=s.shown=1;draw();return 1;
    }
    s.save=s.pending==PAMIGA_SLOTS_SAVE;s.n=host_data_list("SAV",s.files,PDOS_SLOTS_FILES);
    if(s.n<0)s.n=0;if(s.n>PDOS_SLOTS_FILES)s.n=PDOS_SLOTS_FILES;
    /* Preserve the user's existing ten-newest .SAV policy and free-name rule. */
    if(!pdos_slots_free_name(s.files,s.n,s.free_name))s.free_name[0]=0;
    memset(s.slot,0,sizeof s.slot);s.n=pdos_slots_order(s.files,s.n,s.slot);
    if(!source(text,&used,77,s.save?0x46u:0x0cu))return 0;
    ranks=pamiga_assets_hunk(s.assets,52,&rankn);
    for(i=0;i<PDOS_SLOTS_N;i++) {
        PdosSlotHeader h={0};char line[160];int valid=s.slot[i].name[0]&&
            host_data_read(s.slot[i].name,s.file,PDOS_SLOTS_FILE_CAP,&n)==HOST_DATA_OK&&
            pdos_slots_header(s.file,n,s.scratch,&h);
        if(valid) {
            const uint8_t *rank=NULL;uint32_t len=0,off;
            if(ranks&&rankn>=0x22u+5u*4u) {
                off=be32(ranks+0x22u+4u*(unsigned)h.difficulty);
                rank=pamiga_assets_string(s.assets,52,off,&len);
            }
            if(!rank){rank=(const uint8_t *)"";len=0;}
            (void)snprintf(line,sizeof line," %.*s %s, %s/%d %s\n",(int)len,rank,
                           h.leader,h.civ,h.year<0?-(int)h.year:(int)h.year,h.year<0?"BC":"AD");
        } else if(s.slot[i].name[0]) (void)snprintf(line,sizeof line," %s\n",s.slot[i].name);
        else {if(!source(text,&used,77,0x3c))return 0;continue;}
        {
            uint8_t folded[200];size_t len=strlen(line),k=pdos_fold((const uint8_t *)line,len?len-1:0,folded,sizeof folded);
            if(!append(text,&used,folded,(uint32_t)k)||!append(text,&used,(const uint8_t *)"\n",1))return 0;
        }
    }
    if(!pamiga_menu_build(&s.menu,pamiga_assets_font(s.assets,1),text,used,48,(int16_t)(s.save?33:65))||s.menu.items!=10)return 0;
    /* A native font is still used if a foreign file name needs a wider row. */
    if(s.menu.width>264&&!pamiga_menu_build(&s.menu,pamiga_assets_font(s.assets,2),text,used,48,(int16_t)(s.save?33:65)))return 0;
    if(s.menu.width>310) {
        int widest=0;unsigned j;for(j=0;j<s.menu.lines;j++) {
            PamigaMenuLine *line=&s.menu.line[j];int width;
            while(line->length&&pamiga_text_width(s.menu.font,s.menu.text+line->offset,line->length)>302) {
                line->length--;if(line->length>2){s.menu.text[line->offset+line->length-1]='.';s.menu.text[line->offset+line->length-2]='.';}
            }
            width=pamiga_text_width(s.menu.font,s.menu.text+line->offset,line->length);if(width>widest)widest=width;
        }s.menu.width=(int16_t)(widest+8);
    }
    if(s.menu.x+s.menu.width>318)s.menu.x=(int16_t)(318-s.menu.width);
    if(s.menu.x<0)s.menu.x=0;
    pal=pamiga_assets_image(s.assets,"sp256.pal");if(pal)pamiga_canvas_palette(&s.canvas,pal->rgb);
    s.selected=0;
    if(s.save&&s.last_name[0])for(i=0;i<PDOS_SLOTS_N;i++)if(strcmp(s.slot[i].name,s.last_name)==0){s.selected=(int)i;break;}
    s.mouse=0;s.drag=-1;
    s.shown=s.live=1;draw();return 1;
}
static int choose(char name[13])
{
    if(s.selected<0||s.selected>=10)return -1;
    if(s.slot[s.selected].name[0])memcpy(name,s.slot[s.selected].name,13);
    else if(s.save&&s.free_name[0])memcpy(name,s.free_name,13);
    else {s.last=-1;s.last_name[0]=0;s.live=0;return -1;}
    s.last=s.selected;memcpy(s.last_name,name,13);s.live=0;return 1;
}
static int replay_choose(int row,char name[13])
{
    if(s.confirm) {
        if(row==0){s.confirm=0;s.selected=0;s.drag=-1;draw();return 0;}
        if(row==1){memcpy(name,s.replay_name,13);s.live=0;return 1;}
        return 0;
    }
    if(row==1){s.live=0;return -1;}
    if(row==0&&s.replay_stem[0]) {
        uint32_t size=0;int exists;
        (void)snprintf(s.replay_name,sizeof s.replay_name,"%s.REP",s.replay_stem);
        exists=host_data_read(s.replay_name,NULL,0,&size)!=HOST_DATA_MISSING;
        if(exists){s.confirm=1;s.selected=0;s.drag=-1;draw();return 0;}
        memcpy(name,s.replay_name,13);s.live=0;return 1;
    }
    return 0;
}
static int replay_input(const HostEvent *e,char name[13])
{
    unsigned vk=e->vk&255u,ch=e->type==HOST_EV_CHAR?(e->ch&255u):((e->ch&0x8000u)?e->ch&255u:0u);
    int row=e->frame==PI_FRAME_AMIGA?pamiga_menu_hit(&s.menu,e->x,e->y):-1,len=(int)strlen(s.replay_stem);
    if(e->type==HOST_EV_KEYUP){s.keys[vk]=0;return 0;}
    if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN) {
        s.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;s.drag=row;if(row>=0)s.selected=row;draw();return 0;
    }
    if(e->type==HOST_EV_MOUSEMOVE&&s.mouse&&row>=0){s.selected=row;draw();return 0;}
    if(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP) {
        int bit=e->type==HOST_EV_LBUTTONUP?1:2,held=s.mouse&bit;s.mouse&=~bit;
        if(e->ch==PI_CH_CAPTURE_LOST){s.mouse=0;s.drag=-1;return 0;}
        if(!held||s.mouse||(e->buttons&(uint16_t)(3^bit)))return 0;
        if(row>=0&&s.drag>=0){s.drag=-1;return replay_choose(row,name);}
        s.drag=-1;return 0;
    }
    if(e->type!=HOST_EV_KEYDOWN&&e->type!=HOST_EV_CHAR)return 0;
    if(e->type==HOST_EV_KEYDOWN){if(s.keys[vk])return 0;s.keys[vk]=1;}
    else vk=ch;
    if(vk==27){if(s.confirm){s.confirm=0;s.selected=0;draw();return 0;}s.live=0;return -1;}
    if(vk==13)return replay_choose(s.selected,name);
    if(vk==38){if(s.selected>0)s.selected--;draw();return 0;}
    if(vk==40||vk==9){s.selected=s.selected?0:1;draw();return 0;}
    if(s.confirm) {
        if(vk=='N')s.selected=0;else if(vk=='Y')s.selected=1;draw();return 0;
    }
    if(vk==37){if(s.cursor>0)s.cursor--;}
    else if(vk==39){if(s.cursor<len)s.cursor++;}
    else if(vk==36)s.cursor=0;
    else if(vk==35)s.cursor=len;
    else if(vk==8&&s.cursor>0){memmove(s.replay_stem+s.cursor-1,s.replay_stem+s.cursor,(size_t)(len-s.cursor+1));s.cursor--;}
    else if(vk==46&&s.cursor<len)memmove(s.replay_stem+s.cursor,s.replay_stem+s.cursor+1,(size_t)(len-s.cursor));
    else {
        if(!ch&&((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9')))ch=vk;
        if(ch>='a'&&ch<='z')ch-=32;
        if(len<8&&((ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-')) {
            memmove(s.replay_stem+s.cursor+1,s.replay_stem+s.cursor,(size_t)(len-s.cursor+1));s.replay_stem[s.cursor++]=(char)ch;s.selected=0;
        }
    }
    draw();return 0;
}
int pamiga_slots_input(const HostEvent *e,char name[13])
{
    int row=-1,vk=e->vk&255u;
    if(!s.live)return -1;
    if(s.replay)return replay_input(e,name);
    if(e->type==HOST_EV_KEYUP){s.keys[vk]=0;return 0;}
    if(e->frame==PI_FRAME_AMIGA)row=pamiga_menu_hit(&s.menu,e->x,e->y);
    if(e->type==HOST_EV_LBUTTONDOWN||e->type==HOST_EV_RBUTTONDOWN) {
        s.mouse|=e->type==HOST_EV_LBUTTONDOWN?1:2;s.drag=row;
        if(row>=0){s.selected=row;draw();}return 0;
    }
    if(e->type==HOST_EV_MOUSEMOVE&&s.mouse&&row>=0){s.selected=row;draw();return 0;}
    if(e->type==HOST_EV_LBUTTONUP||e->type==HOST_EV_RBUTTONUP) {
        int bit=e->type==HOST_EV_LBUTTONUP?1:2,held=s.mouse&bit;s.mouse&=~bit;
        if(e->ch==PI_CH_CAPTURE_LOST){s.mouse=0;s.drag=-1;return 0;}
        if(!held||s.mouse||(e->buttons&(uint16_t)(3^bit)))return 0;
        if(e->frame!=PI_FRAME_AMIGA||row<0||s.drag<0){s.live=0;return -1;}
        s.selected=row;s.drag=-1;draw();return choose(name);
    }
    if(e->type==HOST_EV_KEYDOWN||e->type==HOST_EV_CHAR) {
        int i;if(e->type==HOST_EV_KEYDOWN){if(s.keys[vk])return 0;s.keys[vk]=1;}
        else vk=e->ch&255u;
        if(vk==27){s.live=0;if(!s.save){s.last=-1;s.last_name[0]=0;}return -1;}
        if(vk==38&&s.selected>0)s.selected--;
        else if(vk==40&&s.selected<9)s.selected++;
        else if(vk==13||vk==32) {
            draw();return choose(name);
        } else for(i=0;i<s.menu.lines;i++) {
            PamigaMenuLine *line=&s.menu.line[i];unsigned ch;
            if(line->item<=s.selected||line->length<2)continue;
            ch=s.menu.text[line->offset+1];if(ch>='a'&&ch<='z')ch-=32;
            if(ch==(unsigned)vk){s.selected=line->item;break;}
        }
        draw();
    }
    return 0;
}
void pamiga_slots_close(void){s.live=s.mouse=0;s.drag=-1;}
int pamiga_slots_key_filter(const HostEvent *e)
{
    unsigned vk;if(!e||(e->type!=HOST_EV_KEYDOWN&&e->type!=HOST_EV_KEYUP))return 0;
    vk=e->vk&255u;if(!s.keys[vk])return 0;
    if(e->type==HOST_EV_KEYUP)s.keys[vk]=0;
    return 1;
}
int pamiga_slots_live(void){return s.live;}
PamigaCanvas *pamiga_slots_canvas(void){return s.shown?&s.canvas:NULL;}
