/* Real common modal TU; controlled queries reproduce GRopen0's hidden135. */
#define TEST_OVERLAY_STAGE 1
#define main unused_modal_fixture_main
#include "../native/test_native_modal.c"
#undef main
#pragma warning(push)
#pragma warning(disable:4459)
#include MODAL_SOURCE
#pragma warning(pop)
#ifndef TEST_ATARI
uint64_t pamiga_now_us(void){return w16q_now_us();}
#endif
void native_overlay_bridge_set(PamigaCanvas *canvas,int view){(void)canvas;(void)view;}
int pamiga_input_local(int view,const HostEvent *event,HostEvent *local){(void)view;*local=*event;return 1;}
static void call_note_as(PamigaModal *m,unsigned phase,uint32_t ra,const char *prefix)
{
    ObsProbe p;memset(&p,0,sizeof p);p.id=OBS_P_ShowTextNoteDialog;p.phase=(uint8_t)phase;p.ra=ra;
    query_on=1;strcpy((char *)query_memory+100,prefix);strcpy((char *)query_memory+200,"FIRSTMOVE");strcpy((char *)query_memory+300,"** Civilization Note **");
    query_args[0]=100;query_args[1]=0x9000;query_args[2]=200;query_args[3]=0x9000;query_args[4]=300;query_args[5]=0x9000;
    pamiga_modal_probe(m,&p,&m->base);
}
static void call_note(PamigaModal *m,unsigned phase){call_note_as(m,phase,0x10e007e1u,"HLP");}
static void hidden(PamigaModal *m,unsigned hwnd,uint32_t caller,const char *body)
{
    ObsProbe p;memset(&p,0,sizeof p);p.id=OBS_P_GR_DialogOpen;p.phase=OBS_ENTER;p.ra=caller;query_args[0]=135;
    pamiga_modal_probe(m,&p,&m->base);
    wnd[hwnd]=wnd[1];wnd[hwnd].hwnd=(uint16_t)hwnd;wnd[hwnd].shown=0;strcpy(wnd[hwnd].cls,"#32770");
    {ObsEvent e;memset(&e,0,sizeof e);e.type=OBS_DLG_CREATE;e.hwnd=(uint16_t)hwnd;e.u.create.tmpl=135;pamiga_modal_event(&e);}
    p.phase=OBS_EXIT;pamiga_modal_probe(m,&p,&m->base);
    strcpy((char *)query_memory+512,body);query_args[0]=512;query_args[1]=0x9000;
    p.id=OBS_P_TextBoxSetup;p.phase=OBS_ENTER;p.ra=0x10e0049cu;pamiga_modal_probe(m,&p,&m->base);
}
#ifdef NOTE_TEMPLATE_HEADER
#include NOTE_TEMPLATE_HEADER
#else
/* DIALOG135 metadata, independently checked by prepare-note-template.py. */
static void note_controls(unsigned parent)
{
    unsigned i;for(i=0;i<3;i++) {
        W16qWnd *w=&wnd[5+i];*w=wnd[1];w->hwnd=(uint16_t)(5+i);w->parent=(uint16_t)parent;
        w->id=(uint16_t)(101+i);w->style=i?0x50000000u:0x50010001u;
        strcpy(w->cls,i?"RandomUser":"BUTTON");strcpy(w->text,i?"":"OK");
    }
}
#endif
int main(void)
{
    PamigaModal m;HostEvent in,out[4];ObsProbe p;ObsEvent e;int n;
    atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,7,64000);font.height=8;
    CHECK(pamiga_modal_init(&m,(const PamigaAssets *)&fixture),"modal initializes");
    setup(&m,0,0);call_note(&m,OBS_ENTER);hidden(&m,4,0x10e003c7u,"FIRST ADVICE\n");
    CHECK(active_window==1&&!wnd[4].shown,"actual active parent survives hidden note preparation");
    CHECK(window(4)&&window(4)->body_ready==1&&!strcmp(window(4)->body,"FIRST ADVICE\n"),"actual hidden note receives its own fresh body");
    wnd[4].shown=1;active_window=4;note_controls(4);
    CHECK(pamiga_modal_draw(&m),"real135 OK and two RandomUser paint targets admit native content");
    CHECK(window(4)->note_kind==1&&!strcmp(window(4)->title,"--- Civilization Note ---"),"real HLP advice caller uses native framed caption rather than Help page");
    CHECK(m.canvas.pixels[0]==6&&m.canvas.pixels[16*320+56]==10,"Advice preserves saved background and source border");
    wnd[6].id=104;CHECK(!pamiga_modal_draw(&m),"unknown custom control id refuses native admission");wnd[6].id=102;
    wnd[6].style|=0x00010000u;CHECK(!pamiga_modal_draw(&m),"interactive custom control refuses native admission");wnd[6].style=0x50000000u;
    strcpy(wnd[7].text,"Foreign");CHECK(!pamiga_modal_draw(&m),"custom text is never silently discarded");wnd[7].text[0]=0;
    CHECK(pamiga_modal_draw(&m),"restored real135 remains operable after refused foreign controls");
    memset(&in,0,sizeof in);in.type=HOST_EV_KEYDOWN;in.frame=PI_FRAME_AMIGA;in.vk=13;
    (void)pamiga_modal_filter(&m,&in,out,4);n=pamiga_modal_release(&m,out,4);
    CHECK(n==3&&out[1].type==HOST_EV_LBUTTONDOWN&&out[2].type==HOST_EV_LBUTTONUP,"Enter reaches actual note OK control");
    {static const unsigned keys[]={65,27,33,34,112};unsigned i;
     for(i=0;i<sizeof keys/sizeof keys[0];i++){
        setup(&m,0,0);call_note(&m,OBS_ENTER);hidden(&m,4,0x10e003c7u,"ADVICE\n");wnd[4].shown=1;active_window=4;note_controls(4);
        CHECK(pamiga_modal_draw(&m)&&pamiga_modal_note_ready(),"native note admits fresh-input scope");
        memset(&in,0,sizeof in);in.type=HOST_EV_KEYDOWN;in.frame=PI_FRAME_AMIGA;in.vk=(uint16_t)keys[i];
        (void)pamiga_modal_filter(&m,&in,out,4);CHECK(pamiga_modal_release(&m,out,4)==3,"any fresh key acknowledges an unpaged native note");
        (void)pamiga_modal_filter(&m,&in,out,4);CHECK(pamiga_modal_release(&m,out,4)==0,"held key cannot acknowledge twice");
     }}
    {unsigned button;for(button=0;button<2;button++){
        setup(&m,0,0);call_note(&m,OBS_ENTER);hidden(&m,4,0x10e003c7u,"ADVICE\n");wnd[4].shown=1;active_window=4;note_controls(4);
        CHECK(pamiga_modal_draw(&m),"native note ready for outside mouse press");
        memset(&in,0,sizeof in);in.type=button?HOST_EV_RBUTTONDOWN:HOST_EV_LBUTTONDOWN;in.frame=PI_FRAME_AMIGA;in.x=-40;in.y=250;
        (void)pamiga_modal_filter(&m,&in,out,4);CHECK(pamiga_modal_release(&m,out,4)==3,"either mouse button outside the small note acknowledges");
        in.type=button?HOST_EV_RBUTTONUP:HOST_EV_LBUTTONUP;
        CHECK(pamiga_modal_owned(&in),"physical mouse release remains owned after immediate acknowledgement");
    }}
    {unsigned gesture;for(gesture=0;gesture<3;gesture++){
        int page;
        setup(&m,0,0);call_note(&m,OBS_ENTER);hidden(&m,4,0x10e003c7u,"FIRST\nSECOND\nLAST\n");
        wnd[4].shown=1;active_window=4;note_controls(4);window(4)->note_rows=1;
        for(page=0;page<3;page++) {
            CHECK(pamiga_modal_draw(&m)&&window(4)->page==page,"each compatibility note page remains available");
            memset(&in,0,sizeof in);in.frame=PI_FRAME_AMIGA;in.x=-40;in.y=250;in.vk=13;
            in.type=gesture==0?HOST_EV_KEYDOWN:gesture==1?HOST_EV_LBUTTONDOWN:HOST_EV_RBUTTONDOWN;
            (void)pamiga_modal_filter(&m,&in,out,4);
            CHECK(pamiga_modal_release(&m,out,4)==(page==2?3:0),"ordinary acknowledgment advances unread pages before actual core OK");
            (void)pamiga_modal_filter(&m,&in,out,4);
            CHECK(pamiga_modal_release(&m,out,4)==0&&window(4)->page==(page==2?2:page+1),"held acknowledgment cannot skip another page");
            in.type=gesture==0?HOST_EV_KEYUP:gesture==1?HOST_EV_LBUTTONUP:HOST_EV_RBUTTONUP;
            (void)pamiga_modal_filter(&m,&in,out,4);
        }
    }}
    {unsigned kind;for(kind=1;kind<=3;kind++) {
        int i;char body[512];body[0]=0;
        for(i=0;i<(kind==3?35:3);i++)strcat(body,"LINE\n");
        setup(&m,0,0);call_note(&m,OBS_ENTER);hidden(&m,4,0x10e003c7u,body);
        wnd[4].shown=1;active_window=4;note_controls(4);window(4)->note_kind=(int)kind;window(4)->note_rows=1;
        CHECK(pamiga_modal_draw(&m),"advice, error and Help compatibility page admits burst fixture");
        memset(&in,0,sizeof in);in.frame=PI_FRAME_AMIGA;in.type=HOST_EV_KEYDOWN;in.vk=13;
        (void)pamiga_modal_filter(&m,&in,out,4);
        CHECK(window(4)->page==1&&!pamiga_modal_release(&m,out,4),"first fresh gesture selects exactly the next unread page");
        in.vk=32;(void)pamiga_modal_filter(&m,&in,out,4);
        in.vk=34;(void)pamiga_modal_filter(&m,&in,out,4);
        in.type=HOST_EV_LBUTTONDOWN;in.x=-40;in.y=250;(void)pamiga_modal_filter(&m,&in,out,4);
        in.type=HOST_EV_RBUTTONDOWN;(void)pamiga_modal_filter(&m,&in,out,4);
        CHECK(window(4)->page==1&&!pamiga_modal_release(&m,out,4),"mixed queued fresh keys and mouse presses cannot skip an undrawn page");
        in.type=HOST_EV_KEYUP;in.vk=13;(void)pamiga_modal_filter(&m,&in,out,4);
        in.vk=32;(void)pamiga_modal_filter(&m,&in,out,4);in.vk=34;(void)pamiga_modal_filter(&m,&in,out,4);
        in.type=HOST_EV_LBUTTONUP;(void)pamiga_modal_filter(&m,&in,out,4);
        in.type=HOST_EV_RBUTTONUP;(void)pamiga_modal_filter(&m,&in,out,4);
        CHECK(pamiga_modal_draw(&m)&&window(4)->page==1,"selected page becomes available only after its actual draw");
        in.type=HOST_EV_KEYDOWN;in.vk=34;(void)pamiga_modal_filter(&m,&in,out,4);
        in.vk=33;(void)pamiga_modal_filter(&m,&in,out,4);
        CHECK(window(4)->page==2&&!pamiga_modal_release(&m,out,4),"opposite pager keys cannot act on stale painted page controls");
    }}
    {static const uint32_t callers[]={0x10e007e1u,0x10e00048u,0x10e00842u,0x99990001u,0x10e007e1u};
     static const char *const prefixes[]={"HLP","HLP","ERR","HLP","ADV"};
     static const int kinds[]={1,3,2,0,0};unsigned i;
     for(i=0;i<sizeof callers/sizeof callers[0];i++){
        setup(&m,0,0);call_note_as(&m,OBS_ENTER,callers[i],prefixes[i]);hidden(&m,4,0x10e003c7u,"CURRENT\n");
        wnd[4].shown=1;active_window=4;note_controls(4);CHECK(pamiga_modal_draw(&m),"represented caller family draws");
        CHECK(window(4)->note_kind==kinds[i],"real semantic caller distinguishes Help, advice and error; unknowns stay generic");
        if(kinds[i]==3)CHECK(!strcmp(window(4)->title,"FIRSTMOVE")&&m.canvas.pixels[0]==2,"Help retains uppercase topic and full page");
        if(kinds[i]==2)CHECK(m.canvas.pixels[16*320+56]==12&&m.canvas.pixels[17*320+57]==4,"Error retains native red border and fill pens");
     }}
    setup(&m,0,0);call_note(&m,OBS_ENTER);hidden(&m,4,0x10e003c7u,"OUTER\n");
    call_note(&m,OBS_ENTER);hidden(&m,6,0x10e003c7u,"INNER\n");
    CHECK(!strcmp(window(4)->body,"OUTER\n")&&!strcmp(window(6)->body,"INNER\n"),"nested scopes retain distinct hidden bodies");
    call_note(&m,OBS_EXIT);strcpy((char *)query_memory+512,"OUTER AGAIN\n");query_args[0]=512;query_args[1]=0x9000;
    memset(&p,0,sizeof p);p.id=OBS_P_TextBoxSetup;p.phase=OBS_ENTER;p.ra=0x10e0049cu;pamiga_modal_probe(&m,&p,&m.base);
    CHECK(!strcmp(window(4)->body,"OUTER AGAIN\n"),"nested return restores exact outer note owner");
    memset(&e,0,sizeof e);e.type=OBS_WND_CREATE;e.hwnd=4;pamiga_modal_event(&e);
    strcpy((char *)query_memory+512,"FOREIGN\n");pamiga_modal_probe(&m,&p,&m.base);
    CHECK(!strcmp(window(4)->body,"OUTER AGAIN\n"),"HWND reuse invalidates earlier source binding");
    setup(&m,0,0);call_note(&m,OBS_ENTER);hidden(&m,4,0x99990001u,"FOREIGN\n");
    CHECK(window(4)&&!window(4)->body_ready,"unknown constructor cannot bind exact note body");
    pamiga_modal_free(&m);host_free(atlas.pixels);
    printf("native_hidden_note: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
