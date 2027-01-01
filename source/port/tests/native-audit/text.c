/* Complete modal TU with the established controlled query/font fixture.
 * No VM, UI, original resources or writes. Static helpers are exercised in
 * their real renderer, rather than a copied implementation of the algorithm. */
#define main unused_modal_fixture_main
#include "../native/test_native_modal.c"
#undef main
#pragma warning(push)
#pragma warning(disable:4459) /* Fixture's global EDIT stub shares a local name. */
#include MODAL_SOURCE
#pragma warning(pop)
#ifndef TEST_ATARI
uint64_t pamiga_now_us(void){return w16q_now_us();}
#endif
static void note_case(PamigaModal *m)
{
    ModalWindow v;char body[61];int x,y,bad=0;
    setup(m,0,0);memset(&v,0,sizeof v);v.window=1;v.note_kind=1;
    memset(body,'W',60);body[60]=0;pamiga_canvas_fill(&m->canvas,0,0,320,200,6);
    CHECK(draw_native_note(m,&v,body,"Advice"),"note renders");
    for(y=25;y<40;y++)for(x=265;x<320;x++)if(m->canvas.pixels[y*320+x]!=6)bad++;
    CHECK(!bad,"expanded core note text remains inside the208-pixel note box");
}
static void menu_case(PamigaModal *m,int rows)
{
    ModalMenu a;int i,p=0,found=0,expected=0;char wrapped[128][192];
    setup(m,0,0);memset(&a,0,sizeof a);a.window=1;a.valid=1;a.n=1;a.picture=-1;a.selected=-1;
    strcpy(a.title,"Question");a.list_only=1;
    for(i=0;i<rows-2;i++){memcpy(a.item[0]+p,"AA\n",3);p+=3;}
    memset(a.item[0]+p,'W',70);p+=70;a.item[0][p++]='Z';a.item[0][p]=0;
    expected=wrap(&font,a.item[0],wrapped,274);g.nhit=0;g.menu_index=0;
    if(rows==10){CHECK(draw_menu(m,&a),"ten-row complete option renders");
        for(i=0;i<g.nhit;i++)if(g.hit[i].kind==H_OPTION){found=1;CHECK(g.hit[i].h==8*expected,"choice hit/draw extent preserves all wrapped rows");}
        CHECK(found,"complete choice keeps its actual action");
    }else CHECK(!draw_menu(m,&a),"unrepresentable whole label refuses native truncation");
}
int main(void)
{
    PamigaModal m;char lines[128][192];ModalMenu a;int n,i;
    atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,7,64000);
    font.height=8;CHECK(pamiga_modal_init(&m,(const PamigaAssets *)&fixture),"modal initializes");
    n=wrap(&font,"AB",lines,3);CHECK(n==2&&!strcmp(lines[0],"A")&&!strcmp(lines[1],"B"),"single overwide glyph cannot duplicate a NUL row");
    n=wrap(&font,"one two\r\nthree",lines,20);CHECK(n==3&&!strcmp(lines[0],"one")&&!strcmp(lines[1],"two")&&!strcmp(lines[2],"three"),"word wrapping preserves CRLF and text");
    note_case(&m);menu_case(&m,10);menu_case(&m,19);
    setup(&m,0,0);memset(&a,0,sizeof a);a.window=1;a.valid=1;a.picture=-1;
    for(i=0;i<128;i++)memcpy(a.title+2*i,"A\n",2);strcpy(a.title+256,"TAIL");
    CHECK(!draw_menu(&m,&a),"overflowing title refuses partial publication");
    setup(&m,135,0);{ModalWindow *v=window(1);v->note_kind=3;v->body_ready=1;
        for(i=0;i<129;i++)memcpy(v->body+2*i,"A\n",2);v->body[258]=0;
        CHECK(!pamiga_modal_draw(&m),"unrepresentable Help refuses partial publication instead of losing its tail");}
    pamiga_modal_free(&m);host_free(atlas.pixels);
    printf("native_text: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
