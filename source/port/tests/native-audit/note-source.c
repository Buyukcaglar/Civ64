/* Actual native note stores/fonts and complete modal TU; controlled core
 * queries only. Resource text is read-only; no game/UI/original execution. */
#define TEST_REAL_ASSETS 1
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
static int read_file(void *ctx,const char *name,uint8_t *dst,uint32_t cap)
{
    char path[1024];FILE *file;long length;int result;
    (void)snprintf(path,sizeof path,"%s/%s",(const char *)ctx,name);
    file=fopen(path,"rb");if(!file)return -1;
    if(fseek(file,0,SEEK_END)||(length=ftell(file))<0||fseek(file,0,SEEK_SET)){fclose(file);return -1;}
    result=(int)length;
    if(dst&&(cap<(uint32_t)length||fread(dst,1,(size_t)length,file)!=(size_t)length))result=-1;
    fclose(file);return result;
}
static void paragraph(const char *src,char dst[8192])
{
    unsigned used=0;int space=0;
    for(;*src;src++) {
        if(note_space((unsigned char)*src)){space=used!=0;continue;}
        if(space){dst[used++]=' ';space=0;}dst[used++]=*src;
    }
    dst[used]=0;
}
static void case_note(PamigaModal *m,const char *key,int kind,const char *core)
{
    ModalWindow v;const AmigaFont *f=pamiga_assets_font(m->assets,2);
    char native[8192],arranged[8192],flat[8192],roundtrip[8192],lines[128][192];
    int count,rows,i,x,y,pages=0,capacity,height,first,shown;
    setup(m,0,0);memset(&v,0,sizeof v);v.window=1;v.note_kind=kind;
    (void)snprintf(v.note_key,sizeof v.note_key,"%s",key);
    v.note_rows=native_note_rows(m,kind==2?"error.txt":"help.txt",key);
    CHECK(native_block(m,kind==2?"error.txt":"help.txt",key,native),"actual native note block resolves");
    paragraph(native,flat);if(core)(void)snprintf(flat,sizeof flat,"%s",core);
    CHECK(native_note_breaks(m,&v,flat,arranged),"equivalent core words regain actual native hard breaks");
    paragraph(arranged,roundtrip);CHECK(!strcmp(flat,roundtrip),"source layout does not change any core word");
    rows=wrap(f,arranged,lines,192);CHECK(rows>0&&rows<128,"complete note fits bounded line store");
    for(i=0;i<rows;i++)CHECK(pamiga_text_width(f,(const uint8_t *)lines[i],(uint32_t)strlen(lines[i]))<=192,"every actual-font note row fits inset width");
    if(!strcmp(key,"FIRSTMOVE")) {
        CHECK(v.note_rows==5&&rows==5,"FIRSTMOVE keeps all five original caret-broken records");
        printf("FIRSTMOVE font_height=%u rows=%d widths=",f->height,rows);
        for(i=0;i<rows;i++)printf("%s%d",i?",":"",pamiga_text_width(f,(const uint8_t *)lines[i],(uint32_t)strlen(lines[i])));
        printf("\n");
    }
    capacity=v.note_rows;if(capacity<1)capacity=1;if(capacity>26)capacity=26;
    height=6*capacity+10;if(rows>capacity)height+=14;
    if(height>180){capacity=26;height=180;}
    count=0;
    do {
        int changed=0;
        g.nhit=0;pamiga_canvas_fill(&m->canvas,0,0,320,200,6);
        CHECK(draw_native_note(m,&v,flat,"--- Civilization Note ---"),"actual-font note page renders");
        first=v.page*capacity;shown=rows-first;if(shown>capacity)shown=capacity;
        CHECK(shown>0&&25+(shown-1)*6+f->height<=16+height-(rows>capacity?14:0),"final body row fits above border and pager");
        for(y=0;y<200;y++)for(x=0;x<320;x++)if((x<56||x>264||y<16||y>16+height)&&m->canvas.pixels[y*320+x]!=6)changed++;
        CHECK(!changed,"native note leaves every pixel outside its frame unchanged");
        count+=shown;v.page++;pages++;
    }while(v.page*capacity<rows&&pages<128);
    CHECK(count==rows,"first through last pages account for every wrapped row");
}
static void corpus(PamigaModal *m,const char *file,int kind)
{
    uint32_t size,pos=512;const uint8_t *data=pamiga_assets_text(m->assets,file,&size);unsigned blocks=0;
    CHECK(data&&size>=512,"actual native note resource present");
    if(!data)return;
    while(pos<size) {
        uint32_t start=pos,n;char key[128];
        while(pos<size&&data[pos]!='\n')pos++;n=pos-start;if(pos<size)pos++;
        if(n&&data[start+n-1]=='\r')n--;
        if(n>1&&data[start]=='*'&&n<sizeof key){memcpy(key,data+start+1,n-1);key[n-1]=0;
            if(native_note_rows(m,file,key)>0){case_note(m,key,kind,NULL);blocks++;}}
    }
    printf("CORPUS %s blocks=%u\n",file,blocks);
}
static void fallback_case(PamigaModal *m)
{
    ModalWindow v;const AmigaFont *f=pamiga_assets_font(m->assets,2);
    char arranged[8192],lines[128][192],original[8192],recovered[8192];
    static const char body[]="This would be a good place to build a road. Your units will be able to move faster and more trade will be generated in the city of WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW. Press R to build it. The substituted city name and the current core instructions must remain complete across every compatibility page.";
    int rows,i,j,used=0,n=0,capacity,height,page,count=0;
    setup(m,0,0);memset(&v,0,sizeof v);v.window=1;v.note_kind=1;strcpy(v.note_key,"ROAD");
    v.note_rows=native_note_rows(m,"help.txt","ROAD");
    CHECK(!native_note_breaks(m,&v,body,arranged),"expanded core city name and shortcut retain original core wording");
    rows=wrap(f,body,lines,192);CHECK(rows>v.note_rows&&rows<128,"long substituted paragraph uses compatibility pages");
    for(i=0;body[i];i++)if(!note_space((unsigned char)body[i]))original[n++]=body[i];original[n]=0;
    for(i=0;i<rows;i++) {
        CHECK(pamiga_text_width(f,(const uint8_t *)lines[i],(uint32_t)strlen(lines[i]))<=192,"substituted paragraph stays inside measured inset");
        for(j=0;lines[i][j];j++)if(!note_space((unsigned char)lines[i][j]))recovered[used++]=lines[i][j];
    }
    recovered[used]=0;CHECK(!strcmp(original,recovered),"wrapping preserves every nonwhitespace core byte in order");
    capacity=v.note_rows;height=6*capacity+24;
    for(page=0;page*capacity<rows;page++) {
        int x,y,changed=0,next=0,previous=0,shown=rows-page*capacity;
        if(shown>capacity)shown=capacity;
        v.page=page;g.nhit=0;pamiga_canvas_fill(&m->canvas,0,0,320,200,6);
        CHECK(draw_native_note(m,&v,body,"--- Civilization Note ---"),"every substituted core paragraph page renders");
        for(i=0;i<g.nhit;i++){if(g.hit[i].kind==H_NEXT)next++;if(g.hit[i].kind==H_PREV)previous++;}
        CHECK(next==(page*capacity+shown<rows)&&previous==(page>0),"first and final page controls reflect complete remaining text");
        for(y=0;y<200;y++)for(x=0;x<320;x++)if((x<56||x>264||y<16||y>16+height)&&m->canvas.pixels[y*320+x]!=6)changed++;
        CHECK(!changed,"expanded substituted text leaves outside pixels intact");count+=shown;
    }
    CHECK(count==rows,"all substituted paragraph rows reach a readable page");
}
int main(int argc,char **argv)
{
    PamigaAssets *assets;PamigaModal m;ModalWindow v;char error[256],arranged[8192];
    static const char firstmove[]="Your first task is to find a suitable site and found your capital city. The best city sites are near rivers, grasslands, coastal areas, or areas near special resources.";
    if(argc!=2){printf("usage: note-source RESOURCE_DIRECTORY\n");return 2;}
    assets=pamiga_assets_open(read_file,argv[1],error,sizeof error);
    if(!assets){printf("RESOURCE FAILURE %s\n",error);return 3;}
#ifdef TEST_ATARI
    patari_assets_activate(assets);
#endif
    atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,6,64000);
    CHECK(pamiga_assets_font(assets,2)->height==6,"actual font2 matches original six-pixel note cadence");
    CHECK(pamiga_modal_init(&m,assets),"actual-font modal initializes");
    case_note(&m,"FIRSTMOVE",1,firstmove);corpus(&m,"help.txt",1);corpus(&m,"error.txt",2);fallback_case(&m);
    memset(&v,0,sizeof v);v.note_kind=1;strcpy(v.note_key,"FIRSTMOVE");
    CHECK(!native_note_breaks(&m,&v,"Press F9 to continue.",arranged),"different core shortcut wording cannot be replaced by native text");
    CHECK(!native_note_breaks(&m,&v,"Yourfirst task is to find a suitable site and found your capital city. The best city sites are near rivers, grasslands, coastal areas, or areas near special resources.",arranged),"word boundaries must match as well as letters");
    strcpy(v.note_key,"IRRIGATE");
    CHECK(!native_note_breaks(&m,&v,"This will help the city of Alexandria grow.",arranged),"changed substituted core wording retains bounded fallback");
    pamiga_modal_free(&m);pamiga_assets_close(assets);host_free(atlas.pixels);
    printf("native_note_source: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
