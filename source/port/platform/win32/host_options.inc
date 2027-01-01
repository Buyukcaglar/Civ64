/* Settings v1.4: real native controls, existing host commands, restart-only
 * file choices. Unsupported renderers/audio have separate disabled identities. */
#define OPT_TAB 500
#define OPT_VIEW 501
#define OPT_PROFILE 520
#define OPT_PATH 540
#define OPT_BROWSE 550
#define OPT_WINDOWED 560
#define OPT_SIMULATED 561
#define OPT_NATIVE 562
#define OPT_WINDOWLESS 563
#define OPT_INTEGER 564
#define OPT_FIT 565
#define OPT_ONE 566
#define OPT_FILTER 567     /* FILTER-65: the filters' drop-down list (567 and 568 were the radios Nearest and Sharp) */
#define OPT_CRT 569
#define OPT_INTRO 570
#define OPT_GAME 571
#define OPT_WHEEL 572
#define OPT_APPLE 573
#define OPT_NATIVE_MENU 574
#define OPT_POPUP 575      /* MODERN-47: "Draw popup content at" 1x, 2x, 3x (575..577) */
#define OPT_TOOL 578       /* MODERN-56: "Draw World Map and Status Windows at" 1x, 2x, 3x (578..580) */
#define OPT_AUDIO 600
#define OPT_MUSIC_PATH 620
#define OPT_MUSIC_BROWSE 621
#define OPT_FILES 622
#define OPT_FOOTER 632
#define OPT_RETRY 633     /* OPT-STATE-003: Retry save, beside Done while a save failed */
#define OPT_SECTION 640
#define OPT_DESCRIPTION 643
#define OPT_FILE_HELP 650
#define OPT_FOLDER_LABEL 660
#define OPT_RESTART 670
#define OPT_SHORTCUT 671
#define OPT_PANEL_TITLE 680
#define OPT_SCALE_HELP 684
#define OPT_FILTER_HELP 685
#define OPT_NATIVE_STATUS 686
#define OPT_POPUP_TITLE 687   /* MODERN-47: the radios' subtitle */
#define OPT_TOOL_TITLE 688    /* MODERN-56: the tool windows' radios' subtitle */
#define OPT_CUSTOM_TITLE 690
#define OPT_CUSTOM_HELP 691
#define OPT_CUSTOM_FALLBACK 692
#define OPT_CUSTOM_RESTART 693
#define OPT_CUSTOM_LIST 694
#define OPT_CUSTOM_NAMES 695
/* CUSTOM-03: the Custom card's list of graphics mods, a panel below the cards */
#define OPT_MODS_TITLE 700
#define OPT_MODS_HELP 701
#define OPT_MODS_LIST 702
#define OPT_MODS_ADD 703
#define OPT_MODS_REMOVE 704
#define OPT_MODS_USE 705
#define OPT_MODS_NOTE 706
#define OPT_MODS_KIT 707   /* MODERN-57: "Create mod kit..." (civ64's HW_CUSTOM_KIT) */
#define OPT_MODS_ROW 36   /* a list row's logical height */
#define OPT_MODS_ROWS 4   /* rows the list shows (it scrolls beyond) */
#define OPT_SOUND_COLUMN 216   /* one name and its state in the fixed-pitch font, with the gap */
#define OPT_MAX_CONTROLS 120
#include "host_options_icons.inc"

static void (*g_options_browse)(int source, void *owner);
static const wchar_t *(*g_options_path)(int source);
static int (*g_options_state)(int source);
static const wchar_t *(*g_options_loaded)(int source);
void hw_set_options_sources(void (*browse)(int, void *),
                            const wchar_t *(*path)(int), int (*state)(int))
{
    g_options_browse=browse; g_options_path=path; g_options_state=state;
}
void hw_set_options_loaded(const wchar_t *(*loaded)(int)) { g_options_loaded=loaded; }
/* GAMEDATA-61 fix (the user's reports of 2026-11-14: "asks over and over", "Can not exit with cancel"): the cards are
 * BS_RADIOBUTTONs, and an unchecked radio button sends BN_CLICKED when it gets the focus.  A card without its files
 * kept the focus while its file dialog or a message ran; when that window closed, the focus came back to the card and
 * its click opened the file dialog again, endlessly (Cancel, a refused file, even a success).  A pick (a card's, a
 * Locate button's, Custom's) therefore moves the focus to Done first, and no command runs while one is open: Cancel
 * ends it at once, a refused file shows its one message. */
static int g_opt_picking;
static int opt_pick(HWND focus,void (*fn)(int,void *),int source,void *owner)
{
    if(g_opt_picking||fn==NULL)return 0;
    g_opt_picking=1;
    if(focus!=NULL)(void)SetFocus(focus);
    fn(source,owner);
    g_opt_picking=0;
    return 1;
}
/* the test's seam (tests/win32/test_host_win32.c): a pick whose dialog gives the focus back to the card while it runs
 * (the click arriving again) runs once; 1 when it did */
static int g_opt_pick_test_calls;
static void opt_pick_test_browse(int source,void *owner)
{
    g_opt_pick_test_calls++;
    (void)opt_pick(NULL,opt_pick_test_browse,source,owner);   /* the focus's click, as the closing dialog causes it */
}
int hw_options_pick_test(void)
{
    int first,second;
    g_opt_pick_test_calls=0;
    first=opt_pick(NULL,opt_pick_test_browse,2,NULL);
    second=opt_pick(NULL,opt_pick_test_browse,2,NULL);        /* the next real click: a pick again */
    return first==1&&second==1&&g_opt_pick_test_calls==2&&!g_opt_picking;
}
enum { OK_TEXT, OK_BUTTON, OK_RADIO, OK_CHECK, OK_CARD, OK_AUDIO, OK_PATH, OK_TABS, OK_DISCLOSE, OK_SHORTCUT, OK_LIST, OK_COMBO };
enum { OF_BODY, OF_SECTION, OF_HEADING, OF_NAME, OF_SMALL, OF_MONO,
       OF_TAB, OF_TAB_ACTIVE, OF_LABEL, OF_COUNT };
typedef struct OptionsUi OptionsUi;
typedef struct OptionsControl {
    OptionsUi *ui;
    HWND hwnd;
    int id,page,kind,font,surface,group,hot,changing;
    RECT logical;
    wchar_t status[128];
} OptionsControl;
struct OptionsUi {
    HWND dlg,view,tips;
    OptionsControl controls[OPT_MAX_CONTROLS];
    int count,page,expanded,sounds_expanded,sound_columns,failed,dpi,scroll,content_height,view_height,layout_busy;
    int high_contrast,save_shown;
    int mods_cursor;                  /* CUSTOM-03: the list's highlighted entry, -1 none */
    HFONT fonts[OF_COUNT];
    HBRUSH background,field;
    COLORREF bg,panel,raised,edge,fg,muted,accent,selected,accent_text;
    RECT panels[4];
    int panel_count;
    OptionsIconCache icons;
    wchar_t tooltip[32768];
};
/* MODERN-03c: the eighth card, Modern (PRESENT_PROFILE_MODERN: the Windows profile with the pack), after SNES; its
   source 8 is this dialog's own (opt_modern_state), never the host's sources.  CUSTOM-03: the ninth and last, Custom
   (the list's selected mod, through civ64's hooks g_custom; no profile of its own: -2), source 9.
   MODERN-48 (the user's request of 2026-11-12): Modern merged into Custom: eight cards, the Modern card gone; the
   Custom card (the eighth, OPT_CARD_CUSTOM 7) shows GameData's Modern pack as the built-in entry of its list
   (HW_MOD_BUILTIN, host_win32.h), so Modern with that entry in use is exactly the old Modern card */
#define OPT_CARDS 8
#define OPT_CARD_CUSTOM 7
#define OPT_SOURCE_MODERN 8
#define OPT_SOURCE_CUSTOM 9
static const wchar_t *const opt_graphics_names[]={L"Windows",L"DOS VGA",L"DOS EGA",L"Amiga",L"Atari ST",L"PC-98",L"SNES",L"Custom"};
static const int opt_graphics_profiles[]={0,1,1,2,3,1,4,-2};
static const int opt_graphics_dos[]={-1,0,1,-1,-1,2,-1,-1};   /* OPT-GFX-EGA-07: a DOS card's driver (1 EGA, OPT-GFX-PC98-03 2 PC-98), -1: none */
static int opt_dos_card(int driver){return driver==2?5:driver==1?2:1;}   /* the card of a DOS driver */
#define OPT_DOS_KEY 100   /* MODERN-52: opt_card_status's key of the DOS profile with driver d, OPT_DOS_KEY+d */
static const int opt_graphics_sources[]={0,1,1,2,4,5,6,OPT_SOURCE_CUSTOM};
static const int opt_graphics_logos[]={0,1,1,2,3,4,5,-2};   /* -2: the picture symbol (Custom) */
/* MODERN-03c: the Modern card's state: READY with a pack loaded and the provenance on since the start; CONFIGURED
   when a pack was found but refused (present_modern_reason names why).  CUSTOM-03: civ64's modern_state when set (a
   Custom pack may be the one loaded) */
static int opt_modern_state(void)
{
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
    return HW_SOURCE_NOT_BUILT;
#else
    const char *why=present_modern_reason();
    if(g_custom.modern_state!=NULL)return g_custom.modern_state();
    if(present_modern_ready())return HW_SOURCE_READY;
    return why!=NULL&&why[0]!='\0'&&strcmp(why,"no pack")!=0?HW_SOURCE_CONFIGURED:0;
#endif
}
static int opt_source_state(int source){return source==OPT_SOURCE_MODERN?opt_modern_state():g_options_state!=NULL?g_options_state(source):0;}
static const wchar_t *opt_card_status(int profile,int state,int pending,int visible);
/* MODERN-03c (tests): the Modern card as opt_refresh shows it: its status, *ready whether it can be chosen.
   MODERN-48: the Custom card with the built-in Modern entry in use (opt_custom_card), its "Available" the entry's name */
const wchar_t *hw_options_modern_card(int *ready)
{
    int state=opt_modern_state(),visible=present_profile_visible(),profile=present_profile_to_come();
    if(visible==PRESENT_PROFILE_WINDOWS&&present_modern_active())visible=PRESENT_PROFILE_MODERN;
    if(ready!=NULL)*ready=(state&HW_SOURCE_READY)&&!(state&HW_SOURCE_NOT_BUILT);
    return opt_card_status(PRESENT_PROFILE_MODERN,state,profile!=visible?profile:-1,visible);
}
/* MODERN-48: entry i is the built-in Modern entry */
static int opt_mod_builtin(int i){return i>=0&&g_custom.kind!=NULL&&(g_custom.kind(i)&HW_MOD_BUILTIN)!=0;}
/* CUSTOM-03: the Custom card's status and whether it can be chosen (*ready) and is marked (*chosen): no mods, none
   chosen, the selected entry refused; else a restart's words for a mod the run cannot show, the switch waiting for
   Settings to close, or the selected entry's name.  MODERN-48: with the built-in Modern entry in use, the old Modern
   card: ready with GameData's pack, marked while the Modern style is to come (civ64 keeps Custom's own bit off then),
   its status the Modern style's, "Modern" (the entry's name) in place of "Available" */
static const wchar_t *opt_custom_card(int *ready,int *chosen)
{
    static wchar_t name[128];
    int count=g_custom.count!=NULL?g_custom.count():0,sel=g_custom.selected!=NULL?g_custom.selected():-1;
    int st=g_custom.state!=NULL?g_custom.state():0,pending=present_profile_pending(),visible=present_profile_visible();
    *ready=0;*chosen=(st&HW_CUSTOM_CHOSEN)!=0;
    if(count<=0){*chosen=0;return L"No mods added";}
    if(sel<0||sel>=count){*chosen=0;return L"No mod chosen";}
    if(opt_mod_builtin(sel)){const wchar_t *s=hw_options_modern_card(ready),*n=g_custom.name!=NULL?g_custom.name(sel):NULL;
        *chosen=present_profile_to_come()==PRESENT_PROFILE_MODERN&&!(st&HW_CUSTOM_CHOSEN);
        if(wcscmp(s,L"Available")!=0)return s;
        (void)wcsncpy_s(name,128,n!=NULL&&n[0]?n:L"Modern",_TRUNCATE);return name;}
    if(st&HW_CUSTOM_REFUSED)return L"Mod cannot be used";
    *ready=1;
    if(st&HW_CUSTOM_RESTART)return *chosen?L"After a restart":L"Restart to use";
    if(*chosen&&pending>=0&&pending!=visible)return L"After Settings";
    {const wchar_t *n=g_custom.name!=NULL?g_custom.name(sel):NULL;(void)wcsncpy_s(name,128,n!=NULL&&n[0]?n:L"Available",_TRUNCATE);}
    return name;
}
const wchar_t *hw_options_custom_card(int *ready,int *chosen)
{
    int r=0,c=0;const wchar_t *s=opt_custom_card(&r,&c);
    if(ready!=NULL)*ready=r;
    if(chosen!=NULL)*chosen=c;
    return s;
}
/* CUSTOM-03: MOD-04's seventh row, "Graphics mod", is the Custom card's list now (plan D7: its mod the list's first
   entry, migrated by CUSTOM-01) */
#define OPT_FOLDERS 6
static const int opt_folder_sources[]={0,1,2,4,5,6};
static const wchar_t *const opt_folder_names[]={L"Windows",L"DOS",L"Amiga",L"Atari ST",L"PC-98",L"SNES"};
static const wchar_t opt_file_help[]=L"Click a graphics card that shows \x201C" L"Choose files\x201D to pick that version's game files. "
    L"civ64 copies the files it needs into the GameData folder beside civ64.exe as one archive per version (Civ-Windows.zip, "
    L"Civ-DOS.zip, Civ-Amiga.zip, Civ-AtariST.zip, Civ-PC98.zip, Civ-SNES.zip) and uses them from there; your files are not changed. "
    L"Windows: civ.exe or a ZIP. DOS: CIV.EXE or a ZIP. Amiga: the game file or a ZIP. Atari ST: GAME.PRG or a ZIP. "
    L"PC-98: YSOUND.CVL or a ZIP of its files (YSOUND.CVL alone: its sounds only). SNES: the cartridge image (.sfc, .smc) or a ZIP.";   /* GAMEDATA-61 */
static const wchar_t opt_mods_help[]=L"The Custom card shows the mod marked Selected: a Modern pack at once, a CivWin or "
    L"CivDOS mod after a restart. Add a Modern pack (its ZIP, or its manifest.json; Modern graphics are a pack you download) "
    L"or a CivWin or CivDOS tileset mod (its ZIP, or any file in its folder); it is copied into GameData as one archive. "
    L"Create mod kit writes a page for making your "
    L"own Modern pack: every picture it can replace, and a check of your pack.";   /* MODERN-48, MODERN-57, MODERN-59 */
static const wchar_t *const opt_audio_names[]={L"Windows",L"DOS IBM Sounds",L"DOS Tandy sounds",L"DOS AdLib/Sound Blaster",L"DOS Roland MT-32 MIDI board",L"Amiga",L"Atari ST",L"SNES",L"NEC PC-98",L"Custom"};
static const int opt_audio_logos[]={0,1,1,1,1,2,3,5,4,-1};
static const int opt_audio_sources[]={PAUDIO_WINDOWS,PAUDIO_DOS_IBM,PAUDIO_DOS_TANDY,PAUDIO_DOS_ADLIB,PAUDIO_DOS_MT32,PAUDIO_AMIGA,PAUDIO_ATARI_ST,PAUDIO_SNES,PAUDIO_PC98,PAUDIO_CUSTOM};   /* OPT-AUDIO-CORE-01: the rows' sources */
static void opt_layout(OptionsUi *ui);
static void opt_refresh(OptionsUi *ui);
static void opt_sound_list(OptionsUi *ui);
static void opt_page(OptionsUi *ui,int page);
static void opt_command(OptionsUi *ui,int id);
static int opt_px(const OptionsUi *ui,int n) { return MulDiv(n,ui->dpi,96); }
static OptionsControl *opt_find(OptionsUi *ui,int id)
{
    int i; for(i=0;i<ui->count;i++)if(ui->controls[i].id==id)return &ui->controls[i]; return NULL;
}
static HWND opt_hwnd(OptionsUi *ui,int id)
{
    OptionsControl *c=opt_find(ui,id);return c!=NULL?c->hwnd:NULL;
}
static void opt_fill(HDC dc,const RECT *r,COLORREF color)
{
    HBRUSH b=CreateSolidBrush(color);if(b!=NULL){(void)FillRect(dc,r,b);(void)DeleteObject(b);}
}
static void opt_round(HDC dc,const RECT *r,COLORREF fill,COLORREF edge,int radius,int stroke)
{
    HPEN pen=CreatePen(PS_SOLID,stroke,edge);HBRUSH b=CreateSolidBrush(fill);
    HGDIOBJ op=SelectObject(dc,pen),ob=SelectObject(dc,b);
    (void)RoundRect(dc,r->left,r->top,r->right,r->bottom,radius*2,radius*2);
    (void)SelectObject(dc,ob);(void)SelectObject(dc,op);
    if(b!=NULL)(void)DeleteObject(b);if(pen!=NULL)(void)DeleteObject(pen);
}
static void opt_text(HDC dc,OptionsUi *ui,const wchar_t *s,RECT r,int font,COLORREF color,UINT flags)
{
    HGDIOBJ old=SelectObject(dc,ui->fonts[font]);(void)SetTextColor(dc,color);(void)SetBkMode(dc,TRANSPARENT);
    if((flags&DT_VCENTER)&&(flags&DT_WORDBREAK)){
        RECT measured=r;int available=r.bottom-r.top;
        (void)DrawTextW(dc,s,-1,&measured,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        if(measured.bottom-measured.top<available)r.top+=(available-(measured.bottom-measured.top))/2;
        flags&=~(UINT)DT_VCENTER;
    }
    (void)DrawTextW(dc,s,-1,&r,flags|DT_NOPREFIX);(void)SelectObject(dc,old);
}
static void opt_line(HDC dc,int x1,int y1,int x2,int y2,COLORREF color,int width)
{
    HPEN p=CreatePen(PS_SOLID,width,color);HGDIOBJ old=SelectObject(dc,p);
    (void)MoveToEx(dc,x1,y1,NULL);(void)LineTo(dc,x2,y2);(void)SelectObject(dc,old);if(p!=NULL)(void)DeleteObject(p);
}
static void opt_indicator(HDC dc,OptionsUi *ui,int x,int y,int checked,int square,int enabled)
{
    int size=opt_px(ui,24);RECT r={x-opt_px(ui,2),y-opt_px(ui,2),x-opt_px(ui,2)+size,y-opt_px(ui,2)+size};
    int kind=square?(checked?OPT_ICON_CHECKBOX_ON:OPT_ICON_CHECKBOX_OFF):(checked?OPT_ICON_RADIO_ON:OPT_ICON_RADIO_OFF);
    (void)opt_icon_draw(dc,&ui->icons,kind,&r,enabled&&checked?ui->accent:ui->muted);
}
static void opt_folder(HDC dc,OptionsUi *ui,RECT r,int music)
{
    int x=(r.left+r.right)/2,y=(r.top+r.bottom)/2,d=opt_px(ui,music?20:12);
    r=(RECT){x-d,y-d,x+d,y+d};
    (void)opt_icon_draw(dc,&ui->icons,music?OPT_ICON_MUSIC_FOLDER:OPT_ICON_FOLDER,&r,music?ui->fg:ui->muted);
}
/* kind: a platform (0 Windows .. 5 SNES), -1 the Custom music folder. The logo keeps
   its proportions centred in area, its black parts in the text colour; an
   unavailable choice draws it grey and faded. */
static void opt_logo_draw(HDC dc,OptionsUi *ui,int kind,RECT area,int enabled)
{
    if(kind==-2){   /* CUSTOM-03: the Custom card, the picture symbol in a square centred in area */
        int x=(area.left+area.right)/2,y=(area.top+area.bottom)/2,d=opt_px(ui,24);RECT r={x-d,y-d,x+d,y+d};
        (void)opt_icon_paint(dc,&ui->icons,OPT_ICON_IMAGE,&r,enabled?ui->fg:ui->muted,!enabled);return;}
    if(kind<0){opt_folder(dc,ui,area,1);return;}
    (void)opt_icon_paint(dc,&ui->icons,OPT_ICON_PLATFORM_WINDOWS+kind,&area,enabled?ui->fg:ui->muted,!enabled);
}
static void opt_badge(HDC dc,OptionsUi *ui,RECT r)
{
    COLORREF fill=ui->high_contrast?ui->selected:ui->edge;
    opt_round(dc,&r,fill,fill,opt_px(ui,5),opt_px(ui,1));
    opt_text(dc,ui,L"Selected",r,OF_SMALL,ui->fg,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
}
/* Shared smooth interface symbols (host_options_icons.inc). */
static void opt_symbol(HDC dc,OptionsUi *ui,int kind,int x,int y)
{
    static const int kinds[]={OPT_ICON_MONITOR,OPT_ICON_SPEAKER,OPT_ICON_KEYBOARD,
        OPT_ICON_INFO,OPT_ICON_CHECK_CIRCLE,OPT_ICON_IMAGE,OPT_ICON_INFO_FILLED};
    int size=opt_px(ui,kind==4?28:kind==2?26:kind==3||kind==6?24:22);
    RECT r={x,y,x+size,y+size};COLORREF color=kind==3||kind==4||kind==6?ui->accent:ui->muted;
    if(kind<0||kind>=7)return;
    (void)opt_icon_draw(dc,&ui->icons,kinds[kind],&r,color);
}
/* MODERN-60: the tabs show Display, Graphics, Audio; the pages keep their numbers (0 Graphics, 1 Display, 2 Audio).
 * Tab position <-> page is the same swap both ways. */
static int opt_tab_page(int index){return index==0?1:index==1?0:index;}
static int opt_tab_step(int page,int step){return opt_tab_page((opt_tab_page(page)+step)%3);}
static RECT opt_tab_rect(OptionsUi *ui,const RECT *bounds,int index)
{
    int inset=opt_px(ui,3),width=bounds->right-bounds->left-2*inset;
    RECT r={bounds->left+inset+width*index/3,bounds->top+inset,
            bounds->left+inset+width*(index+1)/3,bounds->bottom-inset};
    return r;
}
static int opt_tab_at(OptionsUi *ui,const RECT *bounds,int x,int y)
{
    int i;POINT point={x,y};for(i=0;i<3;i++){RECT r=opt_tab_rect(ui,bounds,i);if(PtInRect(&r,point))return i;}return -1;
}
static void opt_tabs(OptionsControl *c,HDC dc,RECT bounds,int focus)
{
    OptionsUi *ui=c->ui;int i;opt_round(dc,&bounds,ui->panel,ui->edge,opt_px(ui,8),opt_px(ui,1));
    for(i=0;i<3;i++) {
        RECT r=opt_tab_rect(ui,&bounds,i),label,icon;SIZE size;HGDIOBJ old;
        int page=opt_tab_page(i);
        const wchar_t *name=page==0?L"Graphics":page==1?L"Display":L"Audio";
        int active=page==ui->page,font=active?OF_TAB_ACTIVE:OF_TAB,icon_size=opt_px(ui,22),gap=opt_px(ui,12),left;
        if(active){
            RECT bar=r;HRGN clip;int saved=SaveDC(dc),radius=opt_px(ui,7);
            clip=CreateRoundRectRgn(r.left,r.top,r.right+1,r.bottom+1,2*radius,2*radius);
            if(saved!=0&&clip!=NULL)(void)ExtSelectClipRgn(dc,clip,RGN_AND);
            opt_fill(dc,&r,ui->selected);bar.top=bar.bottom-opt_px(ui,4);opt_fill(dc,&bar,ui->accent);
            if(saved!=0)(void)RestoreDC(dc,saved);if(clip!=NULL)(void)DeleteObject(clip);
        } else if(c->hot==i)opt_round(dc,&r,ui->raised,ui->raised,opt_px(ui,7),opt_px(ui,1));
        old=SelectObject(dc,ui->fonts[font]);memset(&size,0,sizeof size);
        (void)GetTextExtentPoint32W(dc,name,lstrlenW(name),&size);(void)SelectObject(dc,old);
        left=r.left+(r.right-r.left-icon_size-gap-size.cx)/2;
        icon=(RECT){left,r.top+(r.bottom-r.top-icon_size)/2,left+icon_size,r.top+(r.bottom-r.top+icon_size)/2};
        (void)opt_icon_draw(dc,&ui->icons,page==0?OPT_ICON_IMAGE:page==1?OPT_ICON_MONITOR:OPT_ICON_SPEAKER,&icon,active?ui->fg:ui->muted);
        label=(RECT){icon.right+gap,r.top,r.right,r.bottom};
        opt_text(dc,ui,name,label,font,active?ui->fg:ui->muted,DT_LEFT|DT_SINGLELINE|DT_VCENTER);
        if(active&&focus){HPEN pen=CreatePen(PS_SOLID,opt_px(ui,2),ui->accent);HGDIOBJ op=SelectObject(dc,pen),ob=SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
            (void)InflateRect(&r,-opt_px(ui,3),-opt_px(ui,3));(void)RoundRect(dc,r.left,r.top,r.right,r.bottom,opt_px(ui,10),opt_px(ui,10));
            (void)SelectObject(dc,ob);(void)SelectObject(dc,op);if(pen!=NULL)(void)DeleteObject(pen);}
    }
}
static void opt_draw_control(OptionsControl *c,HDC dc,RECT r)
{
    OptionsUi *ui=c->ui;RECT text=r,icon;wchar_t label[1024];int enabled=IsWindowEnabled(c->hwnd),checked;
    int focus=GetFocus()==c->hwnd&&!(SendMessageW(c->hwnd,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS);
    int pressed=((UINT)SendMessageW(c->hwnd,BM_GETSTATE,0,0)&BST_PUSHED)!=0;
    COLORREF base=c->surface?ui->panel:ui->bg;int pad=opt_px(ui,12),edge=opt_px(ui,1);
    checked=(int)SendMessageW(c->hwnd,BM_GETCHECK,0,0)==BST_CHECKED;
    (void)GetWindowTextW(c->hwnd,label,1024);opt_fill(dc,&r,base);
    if(c->kind==OK_CARD) {
        int n=c->id-OPT_PROFILE;RECT status,badge;
        (void)InflateRect(&r,-edge,-edge);
        opt_round(dc,&r,checked?ui->selected:ui->panel,checked?ui->accent:c->hot?ui->muted:ui->edge,opt_px(ui,12),edge);
        int inset=(r.right-r.left)/5;
        icon=(RECT){r.left+inset-opt_px(ui,10),r.top+opt_px(ui,16),r.left+inset+opt_px(ui,86),r.top+opt_px(ui,72)};
        opt_logo_draw(dc,ui,opt_graphics_logos[n],icon,enabled);
        opt_indicator(dc,ui,r.right-opt_px(ui,32),r.top+opt_px(ui,12),checked,0,enabled);
        text=(RECT){r.left+inset,r.top+opt_px(ui,84),r.right-pad,r.top+opt_px(ui,110)};
        opt_text(dc,ui,opt_graphics_names[n],text,OF_NAME,ui->fg,DT_SINGLELINE|DT_VCENTER);
        status=(RECT){text.left,r.top+opt_px(ui,110),r.right-pad,r.bottom-opt_px(ui,7)};
        badge=(RECT){r.right-opt_px(ui,82),r.bottom-opt_px(ui,30),r.right-opt_px(ui,10),r.bottom-opt_px(ui,7)};
        if(checked)status.right=badge.left-opt_px(ui,6);   /* a longer status ends before the badge */
        opt_text(dc,ui,c->status,status,OF_SMALL,ui->muted,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        if(checked)opt_badge(dc,ui,badge);
    } else if(c->kind==OK_AUDIO) {
        int n=c->id-OPT_AUDIO;RECT status;int narrow=r.right<opt_px(ui,630);
        if(checked){(void)InflateRect(&r,-edge,-edge);opt_round(dc,&r,ui->selected,ui->accent,opt_px(ui,8),edge);}
        else {opt_fill(dc,&r,c->hot&&enabled?ui->raised:ui->panel);opt_line(dc,r.left,r.bottom-edge,r.right,r.bottom-edge,ui->edge,edge);}
        opt_indicator(dc,ui,r.left+opt_px(ui,16),r.top+(r.bottom-r.top-opt_px(ui,20))/2,checked,0,enabled);
        icon=(RECT){r.left+opt_px(ui,58),r.top+opt_px(ui,8),r.left+opt_px(ui,106),r.bottom-opt_px(ui,8)};
        opt_logo_draw(dc,ui,opt_audio_logos[n],icon,enabled);
        text.left=r.left+opt_px(ui,126);text.right=r.right-opt_px(ui,narrow?12:174);
        text.top=r.top+opt_px(ui,narrow?6:12);text.bottom=r.bottom-opt_px(ui,narrow?24:6);
        opt_text(dc,ui,opt_audio_names[n],text,checked?OF_LABEL:OF_BODY,enabled?ui->fg:ui->muted,DT_WORDBREAK|DT_VCENTER);
        status=(RECT){narrow?text.left:r.right-opt_px(ui,168),narrow?r.bottom-opt_px(ui,25):r.top+opt_px(ui,10),r.right-pad,r.bottom-opt_px(ui,8)};
        if(checked){if(narrow)status.right=status.left+opt_px(ui,76);else status.left=status.right-opt_px(ui,76);opt_badge(dc,ui,status);}
        else opt_text(dc,ui,c->status,status,OF_SMALL,ui->muted,(narrow?DT_LEFT:DT_RIGHT)|DT_SINGLELINE|DT_VCENTER);
    } else if(c->kind==OK_RADIO||c->kind==OK_CHECK) {
        int selected=checked&&enabled&&c->kind==OK_RADIO&&c->group!=3&&c->group!=5&&c->group!=7&&c->group!=8;
        if(selected){(void)InflateRect(&r,-edge,-edge);opt_round(dc,&r,ui->selected,ui->accent,opt_px(ui,8),edge);}
        opt_indicator(dc,ui,r.left+opt_px(ui,12),r.top+(r.bottom-r.top-opt_px(ui,20))/2,checked,c->kind==OK_CHECK,enabled);
        text.left+=opt_px(ui,46);text.right-=opt_px(ui,8);text.top+=opt_px(ui,3);text.bottom-=opt_px(ui,3);
        opt_text(dc,ui,label,text,selected?OF_LABEL:OF_BODY,enabled?ui->fg:ui->muted,DT_WORDBREAK|DT_VCENTER);
    } else if(c->kind==OK_BUTTON||c->kind==OK_DISCLOSE) {
        int primary=c->id==IDOK;
        if(c->kind==OK_BUTTON){(void)InflateRect(&r,-edge,-edge);opt_round(dc,&r,primary?ui->accent:pressed?ui->selected:ui->raised,primary?ui->accent:c->hot?ui->muted:ui->edge,opt_px(ui,8),edge);}
        text.left+=pad;text.right-=pad;
        opt_text(dc,ui,label,text,c->kind==OK_DISCLOSE?OF_NAME:primary?OF_NAME:OF_BODY,primary?ui->accent_text:ui->fg,DT_VCENTER|DT_SINGLELINE|(c->kind==OK_DISCLOSE?DT_LEFT:DT_CENTER));
        if(c->kind==OK_DISCLOSE){RECT glyph={r.right-opt_px(ui,32),r.top+opt_px(ui,12),r.right-opt_px(ui,12),r.top+opt_px(ui,32)};int open=c->id==OPT_CUSTOM_LIST?ui->sounds_expanded:ui->expanded;(void)opt_icon_draw(dc,&ui->icons,open?OPT_ICON_CHEVRON_UP:OPT_ICON_CHEVRON_DOWN,&glyph,ui->fg);}
    } else if(c->kind==OK_PATH) {
        int placeholder=lstrcmpW(label,L"Not configured")==0||lstrcmpW(label,L"No files selected")==0;
        if(c->id==OPT_MUSIC_PATH){RECT field=r;(void)InflateRect(&field,-edge,-edge);opt_round(dc,&field,ui->panel,ui->muted,opt_px(ui,5),edge);}
        icon=(RECT){r.left+opt_px(ui,7),r.top+opt_px(ui,12),r.left+opt_px(ui,27),r.top+opt_px(ui,28)};opt_folder(dc,ui,icon,0);
        text.left+=opt_px(ui,42);text.right-=opt_px(ui,6);
        opt_text(dc,ui,label,text,placeholder?OF_BODY:OF_MONO,ui->muted,DT_PATH_ELLIPSIS|DT_SINGLELINE|DT_VCENTER);
    } else if(c->kind==OK_TABS) {
        opt_tabs(c,dc,r,focus);
    } else if(c->kind==OK_SHORTCUT) {
        int narrow=r.right<opt_px(ui,630),x=opt_px(ui,r.right<opt_px(ui,630)?36:274),i;
        int keytop=opt_px(ui,narrow?32:3);const wchar_t *keys[]={L"Ctrl",L"Shift",L"Backspace"};
        text.left=opt_px(ui,36);text.right=opt_px(ui,266);if(narrow)text.bottom=opt_px(ui,26);
        opt_symbol(dc,ui,2,0,opt_px(ui,narrow?3:10));
        opt_text(dc,ui,L"Switch styles during play",text,OF_BODY,ui->fg,DT_SINGLELINE|DT_VCENTER);
        for(i=0;i<3;i++){int width=opt_px(ui,i==2?94:54);RECT key={x,keytop,x+width,keytop+opt_px(ui,34)};
            opt_round(dc,&key,ui->raised,ui->edge,opt_px(ui,5),edge);opt_text(dc,ui,keys[i],key,OF_SMALL,ui->fg,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            x+=width;if(i<2){RECT plus={x,keytop,x+opt_px(ui,24),keytop+opt_px(ui,34)};opt_text(dc,ui,L"+",plus,OF_BODY,ui->muted,DT_CENTER|DT_VCENTER|DT_SINGLELINE);x+=opt_px(ui,24);}
        }
    } else {
        if(c->id==OPT_FOOTER){opt_symbol(dc,ui,4,0,(r.bottom-opt_px(ui,28))/2);text.left+=opt_px(ui,42);}
        if(c->id==OPT_RESTART||c->id==OPT_SCALE_HELP){opt_symbol(dc,ui,c->id==OPT_SCALE_HELP?6:3,0,0);text.left+=opt_px(ui,36);}
        opt_text(dc,ui,label,text,c->font,c->font==OF_SMALL||c->id==OPT_FOOTER||(c->id>=OPT_DESCRIPTION&&c->id<OPT_DESCRIPTION+3)||((c->id==OPT_POPUP_TITLE||c->id==OPT_TOOL_TITLE)&&!enabled)?ui->muted:ui->fg,DT_WORDBREAK|(c->id==OPT_FOOTER?DT_VCENTER:0));
    }
    if(focus&&c->kind!=OK_TEXT&&c->kind!=OK_SHORTCUT&&c->kind!=OK_TABS){RECT f=r;(void)InflateRect(&f,-opt_px(ui,4),-opt_px(ui,4));
        {HPEN p=CreatePen(PS_SOLID,opt_px(ui,2),ui->accent);HGDIOBJ op=SelectObject(dc,p),ob=SelectObject(dc,GetStockObject(HOLLOW_BRUSH));(void)RoundRect(dc,f.left,f.top,f.right,f.bottom,opt_px(ui,10),opt_px(ui,10));(void)SelectObject(dc,ob);(void)SelectObject(dc,op);if(p!=NULL)(void)DeleteObject(p);}}
}
static void opt_paint(OptionsControl *c,HDC target)
{
    RECT r;HDC dc;HBITMAP bm;HGDIOBJ old;
    (void)GetClientRect(c->hwnd,&r);if(r.right<=0||r.bottom<=0)return;
    dc=CreateCompatibleDC(target);bm=dc!=NULL?CreateCompatibleBitmap(target,r.right,r.bottom):NULL;
    if(bm==NULL){if(dc!=NULL)(void)DeleteDC(dc);opt_draw_control(c,target,r);return;}
    old=SelectObject(dc,bm);opt_draw_control(c,dc,r);(void)BitBlt(target,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
    (void)SelectObject(dc,old);(void)DeleteObject(bm);(void)DeleteDC(dc);
}
static void opt_reveal(OptionsControl *c)
{
    OptionsUi *ui=c->ui;int top=c->logical.top,bottom=c->logical.bottom;
    if(c->page<0)return;
    if(top<ui->scroll)ui->scroll=top;else if(bottom>ui->scroll+ui->view_height)ui->scroll=bottom-ui->view_height;
    opt_layout(ui);
}
static void opt_tip(OptionsControl *c,int track)
{
    TOOLINFOW ti;RECT r;OptionsUi *ui=c->ui;
    if(c->kind!=OK_PATH||ui->tips==NULL)return;
    memset(&ti,0,sizeof ti);ti.cbSize=sizeof ti;ti.hwnd=ui->dlg;ti.uId=(UINT_PTR)c->id;
    if(track){(void)GetWindowRect(c->hwnd,&r);(void)SendMessageW(ui->tips,TTM_TRACKPOSITION,0,MAKELPARAM(r.left,r.bottom));}
    (void)SendMessageW(ui->tips,TTM_TRACKACTIVATE,(WPARAM)track,(LPARAM)&ti);
}
/* FILTER-65: the filters' drop-down list, drawn by this dialog (its field, its arrow and its rows) in the dialog's
   colours.  A row whose filter cannot change the picture shown now is greyed and cannot be chosen: Smooth with crisp
   edges unless the picture is at an uneven scale, Smooth and Scale2x / Scale3x while the art's pixels are the
   screen's (present_filter_effect) */
static const wchar_t *const g_opt_filter_names[4]={L"Sharp pixels",L"Smooth",L"Smooth, crisp edges",L"Scale2x / Scale3x"};
static int opt_filter_ok(int row)
{
    const PresentLayout *L;
    if(row==0)return 1;
    if(row==2){L=present_view_layout();return L!=NULL&&L->w>0&&L->h>0&&(L->sw%L->w!=0||L->sh%L->h!=0);}
    return present_filter_effect();
}
static void opt_filter_face(OptionsUi *ui,HWND hwnd,HDC dc)
{
    RECT r,t;int row=(int)SendMessageW(hwnd,CB_GETCURSEL,0,0),focus=GetFocus()==hwnd,en=IsWindowEnabled(hwnd),cx,cy,a=opt_px(ui,5);
    COLORREF ink;
    (void)GetClientRect(hwnd,&r);opt_fill(dc,&r,ui->panel);
    opt_round(dc,&r,ui->raised,focus?ui->accent:ui->edge,opt_px(ui,6),opt_px(ui,focus?2:1));
    ink=en&&row>=0&&row<4&&opt_filter_ok(row)?ui->fg:ui->muted;
    t=(RECT){r.left+opt_px(ui,12),r.top,r.right-opt_px(ui,36),r.bottom};
    if(row>=0&&row<4)opt_text(dc,ui,g_opt_filter_names[row],t,OF_BODY,ink,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    cx=r.right-opt_px(ui,20);cy=(r.top+r.bottom)/2;
    opt_line(dc,cx-a,cy-a/2,cx,cy+a/2+1,en?ui->fg:ui->muted,opt_px(ui,2));opt_line(dc,cx,cy+a/2+1,cx+a+1,cy-a/2-1,en?ui->fg:ui->muted,opt_px(ui,2));
}
static void opt_filter_item(OptionsUi *ui,const DRAWITEMSTRUCT *d)
{
    RECT r=d->rcItem,t,n;int i=(int)d->itemID,ok,hot=(d->itemState&ODS_SELECTED)!=0,policy=0,filter=0,aspect=0,cur;
    if(d->itemState&ODS_COMBOBOXEDIT)return;   /* the field: opt_filter_face */
    opt_fill(d->hDC,&r,ui->panel);
    if(i<0||i>=4)return;
    present_get_options(&policy,&filter,&aspect);cur=filter==PRESENT_SMOOTH?1:filter==PRESENT_SHARP?2:filter==PRESENT_SCALENX?3:0;
    ok=opt_filter_ok(i);
    if(hot&&ok){RECT h=r;(void)InflateRect(&h,-opt_px(ui,3),-opt_px(ui,2));opt_round(d->hDC,&h,ui->selected,ui->selected,opt_px(ui,4),1);}
    if(i==cur){RECT m={r.left+opt_px(ui,4),r.top+opt_px(ui,8),r.left+opt_px(ui,7),r.bottom-opt_px(ui,8)};opt_fill(d->hDC,&m,ui->accent);}
    n=(RECT){r.right-opt_px(ui,150),r.top,r.right-opt_px(ui,12),r.bottom};
    t=(RECT){r.left+opt_px(ui,14),r.top,ok?r.right-opt_px(ui,8):n.left-opt_px(ui,6),r.bottom};
    opt_text(d->hDC,ui,g_opt_filter_names[i],t,OF_BODY,ok?ui->fg:ui->muted,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    if(!ok)opt_text(d->hDC,ui,L"no effect now",n,OF_SMALL,ui->muted,DT_SINGLELINE|DT_VCENTER|DT_RIGHT);
}
static LRESULT CALLBACK opt_control_proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l,UINT_PTR sub,DWORD_PTR data)
{
    OptionsControl *c=(OptionsControl *)data;OptionsUi *ui=c->ui;LRESULT result;
    if(msg==WM_NCDESTROY){(void)RemoveWindowSubclass(hwnd,opt_control_proc,sub);return DefSubclassProc(hwnd,msg,w,l);}
    if(c->kind==OK_LIST){   /* CUSTOM-03: the list of mods paints its own rows (WM_DRAWITEM); Enter uses, Delete removes */
        if(msg==WM_GETDLGCODE){result=DefSubclassProc(hwnd,msg,w,l);if(l!=0&&((MSG *)l)->message==WM_KEYDOWN&&((MSG *)l)->wParam==VK_RETURN)result|=DLGC_WANTMESSAGE;return result;}
        if(msg==WM_KEYDOWN&&(w==VK_RETURN||w==VK_DELETE)){opt_command(ui,w==VK_RETURN?OPT_MODS_USE:OPT_MODS_REMOVE);return 0;}
        if(msg==WM_CHAR&&(w==L'\r'||w==L'\n'))return 0;
        if(msg==WM_KEYDOWN&&w==VK_TAB&&(GetKeyState(VK_CONTROL)&0x8000)){int next=opt_tab_step(ui->page,(GetKeyState(VK_SHIFT)&0x8000)?2:1);opt_page(ui,next);(void)SetFocus(opt_hwnd(ui,OPT_TAB));return 0;}
        if(msg==WM_SETFOCUS)opt_reveal(c);
        if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS)(void)InvalidateRect(hwnd,NULL,FALSE);
        return DefSubclassProc(hwnd,msg,w,l);
    }
    if(c->kind==OK_COMBO){   /* FILTER-65: the drop-down list's field is painted here; the wheel scrolls the page unless the list is open */
        if(msg==WM_ERASEBKGND)return 1;
        if(msg==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);if(dc!=NULL)opt_filter_face(ui,hwnd,dc);(void)EndPaint(hwnd,&ps);return 0;}
        if(msg==WM_PRINTCLIENT){opt_filter_face(ui,hwnd,(HDC)w);return 0;}
        if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||msg==WM_ENABLE||msg==CB_SETCURSEL||msg==CB_SHOWDROPDOWN||msg==WM_MOUSELEAVE){
            if(msg==WM_SETFOCUS)opt_reveal(c);
            result=DefSubclassProc(hwnd,msg,w,l);(void)InvalidateRect(hwnd,NULL,FALSE);return result;}
        if(msg==WM_KEYDOWN&&w==VK_TAB&&(GetKeyState(VK_CONTROL)&0x8000)){int next=opt_tab_step(ui->page,(GetKeyState(VK_SHIFT)&0x8000)?2:1);opt_page(ui,next);(void)SetFocus(opt_hwnd(ui,OPT_TAB));return 0;}
        if(msg==WM_MOUSEWHEEL&&!SendMessageW(hwnd,CB_GETDROPPEDSTATE,0,0))return SendMessageW(ui->view,msg,w,l);
        if(msg==WM_SETFOCUS)opt_reveal(c);
        return DefSubclassProc(hwnd,msg,w,l);
    }
    if(c->kind==OK_PATH&&GetFocus()==hwnd&&(msg==WM_PAINT||msg==WM_PRINTCLIENT)){
        RECT r;HDC dc;HPEN p;HGDIOBJ op,ob;result=DefSubclassProc(hwnd,msg,w,l);
        dc=msg==WM_PRINTCLIENT?(HDC)w:GetDC(hwnd);(void)GetClientRect(hwnd,&r);
        if(dc!=NULL){(void)InflateRect(&r,-opt_px(ui,1),-opt_px(ui,1));p=CreatePen(PS_SOLID,opt_px(ui,2),ui->accent);op=SelectObject(dc,p);ob=SelectObject(dc,GetStockObject(HOLLOW_BRUSH));(void)Rectangle(dc,r.left,r.top,r.right,r.bottom);(void)SelectObject(dc,ob);(void)SelectObject(dc,op);if(p!=NULL)(void)DeleteObject(p);if(msg!=WM_PRINTCLIENT)(void)ReleaseDC(hwnd,dc);}return result;
    }
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT||msg==WM_PRINTCLIENT){PAINTSTRUCT ps;HDC dc=(HDC)w;if(msg==WM_PAINT)dc=BeginPaint(hwnd,&ps);if(dc!=NULL)opt_paint(c,dc);if(msg==WM_PAINT)(void)EndPaint(hwnd,&ps);return 0;}
    if(c->kind==OK_TABS){
        RECT bounds;(void)GetClientRect(hwnd,&bounds);
        if(msg==TCM_GETITEMRECT&&l!=0&&w<3){*(RECT *)l=opt_tab_rect(ui,&bounds,(int)w);return TRUE;}
        if(msg==TCM_HITTEST&&l!=0){TCHITTESTINFO *hit=(TCHITTESTINFO *)l;int index=opt_tab_at(ui,&bounds,hit->pt.x,hit->pt.y);hit->flags=index<0?TCHT_NOWHERE:TCHT_ONITEM;return index;}
        if(msg==WM_LBUTTONDOWN){int index=opt_tab_at(ui,&bounds,(short)LOWORD(l),(short)HIWORD(l));
            if(index>=0){(void)SendMessageW(ui->dlg,WM_CHANGEUISTATE,MAKEWPARAM(UIS_SET,UISF_HIDEFOCUS),0);(void)SetFocus(hwnd);opt_page(ui,opt_tab_page(index));}return 0;}
        if(msg==WM_LBUTTONUP)return 0;
        if(msg==WM_KEYDOWN&&(w==VK_LEFT||w==VK_RIGHT||w==VK_HOME||w==VK_END)){
            int next=w==VK_HOME?opt_tab_page(0):w==VK_END?opt_tab_page(2):opt_tab_step(ui->page,w==VK_LEFT?2:1);
            (void)SendMessageW(ui->dlg,WM_CHANGEUISTATE,MAKEWPARAM(UIS_CLEAR,UISF_HIDEFOCUS),0);opt_page(ui,next);return 0;}
    }
    if(msg==WM_MOUSEMOVE||msg==WM_MOUSELEAVE){
        int hot=msg==WM_MOUSEMOVE;if(hot){TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,hwnd,0};(void)TrackMouseEvent(&t);}
        if(c->kind==OK_TABS){RECT bounds;(void)GetClientRect(hwnd,&bounds);hot=hot?opt_tab_at(ui,&bounds,(short)LOWORD(l),(short)HIWORD(l)):-1;}
        if(hot!=c->hot){c->hot=hot;(void)InvalidateRect(hwnd,NULL,FALSE);}
    }
    if(msg==WM_KEYDOWN&&w==VK_TAB&&(GetKeyState(VK_CONTROL)&0x8000)){int next=opt_tab_step(ui->page,(GetKeyState(VK_SHIFT)&0x8000)?2:1);opt_page(ui,next);(void)SetFocus(opt_hwnd(ui,OPT_TAB));return 0;}
    if(msg==WM_GETDLGCODE){result=DefSubclassProc(hwnd,msg,w,l);if(c->group||c->kind==OK_TABS)result|=DLGC_WANTARROWS;if(l!=0&&((MSG *)l)->message==WM_KEYDOWN&&((MSG *)l)->wParam==VK_TAB&&(GetKeyState(VK_CONTROL)&0x8000))result|=DLGC_WANTMESSAGE;return result;}
    if(msg==WM_KEYDOWN&&c->group&&(w==VK_LEFT||w==VK_UP||w==VK_RIGHT||w==VK_DOWN)) {
        int index=(int)(c-ui->controls),i,step=(w==VK_LEFT||w==VK_UP)?-1:1;
        for(i=1;i<=ui->count;i++){int n=(index+step*i+ui->count)%ui->count;OptionsControl *next=&ui->controls[n];
            if(next->group==c->group&&IsWindowEnabled(next->hwnd)&&IsWindowVisible(next->hwnd)){(void)SetFocus(next->hwnd);opt_command(ui,next->id);break;}}
        return 0;
    }
    if(msg==WM_SETFOCUS){opt_reveal(c);opt_tip(c,1);}else if(msg==WM_KILLFOCUS)opt_tip(c,0);
    if(!c->changing&&(msg==BM_SETCHECK||msg==BM_SETSTATE||msg==WM_ENABLE||msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_SETTEXT||msg==TCM_SETCURSEL||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||msg==WM_KEYDOWN||msg==WM_KEYUP)) {
        int visible=IsWindowVisible(hwnd);c->changing=1;if(visible)(void)DefSubclassProc(hwnd,WM_SETREDRAW,FALSE,0);
        result=DefSubclassProc(hwnd,msg,w,l);if(visible)(void)DefSubclassProc(hwnd,WM_SETREDRAW,TRUE,0);c->changing=0;(void)InvalidateRect(hwnd,NULL,FALSE);return result;
    }
    return DefSubclassProc(hwnd,msg,w,l);
}
static int CALLBACK opt_font_found(const LOGFONTW *font,const TEXTMETRICW *metrics,DWORD type,LPARAM result)
{
    (void)font;(void)metrics;(void)type;*(int *)result=1;return 0;
}
static int opt_has_font(HDC dc,const wchar_t *family)
{
    LOGFONTW lf;int found=0;memset(&lf,0,sizeof lf);lf.lfCharSet=DEFAULT_CHARSET;
    (void)wcscpy_s(lf.lfFaceName,LF_FACESIZE,family);
    (void)EnumFontFamiliesExW(dc,&lf,opt_font_found,(LPARAM)&found,0);return found;
}
static void opt_fonts(OptionsUi *ui)
{
    static const int size[]={16,24,20,18,15,14,16,16,16};int i;
    HDC dc=GetDC(ui->dlg);
    const wchar_t *body=dc!=NULL&&opt_has_font(dc,L"Segoe UI Variable Text")?L"Segoe UI Variable Text":L"Segoe UI";
    const wchar_t *display=dc!=NULL&&opt_has_font(dc,L"Segoe UI Variable Display")?L"Segoe UI Variable Display":body;
    if(dc!=NULL)(void)ReleaseDC(ui->dlg,dc);
    for(i=0;i<OF_COUNT;i++){
        int semibold=i==OF_SECTION||i==OF_HEADING||i==OF_NAME||i==OF_TAB_ACTIVE||i==OF_LABEL;
        const wchar_t *family=i==OF_MONO?L"Consolas":i==OF_SECTION||i==OF_HEADING?display:body;
        HFONT f=CreateFontW(-opt_px(ui,size[i]),0,0,0,semibold?FW_SEMIBOLD:FW_NORMAL,
            FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
            CLEARTYPE_NATURAL_QUALITY,DEFAULT_PITCH,family);
        if(f==NULL){ui->failed=1;continue;}
        if(ui->fonts[i]!=NULL)(void)DeleteObject(ui->fonts[i]);ui->fonts[i]=f;
    }
    for(i=0;i<ui->count;i++)(void)SendMessageW(ui->controls[i].hwnd,WM_SETFONT,(WPARAM)ui->fonts[ui->controls[i].font],FALSE);
}
static void opt_theme(OptionsUi *ui)
{
    HIGHCONTRASTW hc={sizeof hc,0,NULL};HBRUSH b,f;(void)SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof hc,&hc,0);ui->high_contrast=(hc.dwFlags&HCF_HIGHCONTRASTON)!=0;
    /* the system's dark shades (the user's direction of 2026-11-02: no navy): Windows 11's neutral dark greys, the
       About box's background and field (THEME_DARK_BG, THEME_DARK_FIELD); the accent Windows' default on dark */
    ui->bg=THEME_DARK_BG;ui->panel=THEME_DARK_FIELD;ui->raised=RGB(55,55,55);ui->edge=RGB(72,72,72);ui->fg=THEME_DARK_TEXT;ui->muted=RGB(197,197,197);ui->accent=RGB(76,194,255);ui->selected=RGB(61,61,61);ui->accent_text=RGB(0,0,0);
    if(ui->high_contrast){ui->bg=ui->panel=ui->raised=GetSysColor(COLOR_WINDOW);ui->fg=ui->muted=GetSysColor(COLOR_WINDOWTEXT);ui->edge=ui->accent=GetSysColor(COLOR_HIGHLIGHT);ui->selected=GetSysColor(COLOR_WINDOW);ui->accent_text=GetSysColor(COLOR_HIGHLIGHTTEXT);}
    b=CreateSolidBrush(ui->bg);f=CreateSolidBrush(ui->panel);if(b==NULL||f==NULL){if(b!=NULL)(void)DeleteObject(b);if(f!=NULL)(void)DeleteObject(f);ui->failed=1;return;}
    if(ui->background!=NULL)(void)DeleteObject(ui->background);if(ui->field!=NULL)(void)DeleteObject(ui->field);ui->background=b;ui->field=f;
    theme_window(ui->dlg,!ui->high_contrast);
    if(ui->view!=NULL){if(g_ux_window!=NULL)(void)g_ux_window(ui->view,!ui->high_contrast);(void)SetWindowTheme(ui->view,ui->high_contrast?NULL:L"DarkMode_Explorer",NULL);}
    (void)RedrawWindow(ui->dlg,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);
}
static OptionsControl *opt_add(OptionsUi *ui,int page,int id,const wchar_t *label,int kind,int font,int surface,int group)
{
    OptionsControl *c;DWORD style=WS_CHILD;const wchar_t *cls=L"STATIC";HWND parent=page<0?ui->dlg:ui->view;
    if(ui->count>=OPT_MAX_CONTROLS){ui->failed=1;return NULL;}c=&ui->controls[ui->count++];c->ui=ui;c->id=id;c->page=page;c->kind=kind;c->font=font;c->surface=surface;c->group=group;
    if(kind==OK_TABS){cls=WC_TABCONTROLW;style|=WS_TABSTOP|WS_GROUP|TCS_FIXEDWIDTH|TCS_FOCUSONBUTTONDOWN;c->hot=-1;}
    else if(kind==OK_PATH){cls=L"EDIT";style|=WS_TABSTOP|WS_GROUP|ES_READONLY|ES_AUTOHSCROLL;}
    else if(kind==OK_LIST){cls=L"LISTBOX";style|=WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT;}   /* CUSTOM-03 */
    else if(kind==OK_COMBO){cls=L"COMBOBOX";style|=WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST|CBS_HASSTRINGS|CBS_OWNERDRAWFIXED;}   /* FILTER-65 */
    else if(kind!=OK_TEXT&&kind!=OK_SHORTCUT){cls=L"BUTTON";style|=WS_TABSTOP;style|=(kind==OK_RADIO||kind==OK_CARD||kind==OK_AUDIO)?BS_RADIOBUTTON:kind==OK_CHECK?BS_CHECKBOX:id==IDOK?BS_DEFPUSHBUTTON:BS_PUSHBUTTON;}
    else style|=SS_NOPREFIX;
    /* Native accessibility/dialog navigation boundaries match our arrow groups. */
    if(group==0||ui->count<2||ui->controls[ui->count-2].group!=group)style|=WS_GROUP;
    c->hwnd=CreateWindowExW(0,cls,label,style,0,0,1,1,parent,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    if(c->hwnd==NULL||!SetWindowSubclass(c->hwnd,opt_control_proc,1,(DWORD_PTR)c)){ui->failed=1;return c;}
    (void)SendMessageW(c->hwnd,WM_SETFONT,(WPARAM)ui->fonts[font],FALSE);
    if(kind==OK_LIST&&!ui->high_contrast)(void)SetWindowTheme(c->hwnd,L"DarkMode_Explorer",NULL);   /* its scroll bar */
    if(kind==OK_COMBO&&!ui->high_contrast){if(g_ux_window!=NULL)(void)g_ux_window(c->hwnd,1);(void)SetWindowTheme(c->hwnd,L"DarkMode_CFD",NULL);}   /* FILTER-65: the dark field and list */
    if(kind==OK_PATH&&ui->tips!=NULL){TOOLINFOW ti;memset(&ti,0,sizeof ti);ti.cbSize=sizeof ti;ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;ti.hwnd=ui->dlg;ti.uId=(UINT_PTR)c->hwnd;ti.lpszText=LPSTR_TEXTCALLBACKW;(void)SendMessageW(ui->tips,TTM_ADDTOOLW,0,(LPARAM)&ti);ti.uFlags=TTF_TRACK|TTF_ABSOLUTE;ti.uId=(UINT_PTR)c->id;(void)SendMessageW(ui->tips,TTM_ADDTOOLW,0,(LPARAM)&ti);}
    return c;
}
/* the logical height of s wrapped to the logical width w in font (the file locations' help: two lines or three) */
static int opt_measure(OptionsUi *ui,const wchar_t *s,int font,int w)
{
    HDC dc=GetDC(ui->dlg);RECT r={0,0,opt_px(ui,w),0};int unit=opt_px(ui,100),h=0;
    if(dc!=NULL){HGDIOBJ old=SelectObject(dc,ui->fonts[font]);(void)DrawTextW(dc,s,-1,&r,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);(void)SelectObject(dc,old);(void)ReleaseDC(ui->dlg,dc);h=r.bottom-r.top;}
    return unit>0?(h*100+unit-1)/unit:h;
}
static void opt_place(OptionsUi *ui,int id,int x,int y,int w,int h,int visible)
{
    OptionsControl *c=opt_find(ui,id);if(c==NULL)return;c->logical=(RECT){x,y,x+w,y+h};
    (void)SetWindowPos(c->hwnd,NULL,opt_px(ui,x),opt_px(ui,y-(c->page>=0?ui->scroll:0)),opt_px(ui,w),opt_px(ui,h),SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW);
    (void)ShowWindow(c->hwnd,visible&&(c->page<0||c->page==ui->page)?SW_SHOW:SW_HIDE);
}
static void opt_panel(OptionsUi *ui,int x,int y,int w,int h)
{
    if(ui->panel_count<4)ui->panels[ui->panel_count++]=(RECT){x,y,x+w,y+h};
}
static void opt_layout(OptionsUi *ui)
{
    RECT client,view;int width,height,cw,margin=32,inner,gap=16,i,y,cols,cardw,narrow;SCROLLINFO si;
    if(ui->layout_busy||ui->view==NULL)return;ui->layout_busy=1;(void)GetClientRect(ui->dlg,&client);width=MulDiv(client.right,96,ui->dpi);height=MulDiv(client.bottom,96,ui->dpi);
    opt_place(ui,OPT_TAB,32,24,width-64,44,1);
    (void)SendMessageW(opt_hwnd(ui,OPT_TAB),TCM_SETITEMSIZE,0,MAKELPARAM(opt_px(ui,(width-70)/3),opt_px(ui,38)));
    opt_place(ui,OPT_FOOTER,32,height-72,width-(ui->save_shown?424:252),64,1);opt_place(ui,OPT_RETRY,width-364,height-62,160,44,ui->save_shown);opt_place(ui,IDOK,width-192,height-62,160,44,1);
    (void)SetWindowPos(ui->view,NULL,0,opt_px(ui,90),client.right,opt_px(ui,height-170),SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW);
    (void)GetClientRect(ui->view,&view);cw=MulDiv(view.right,96,ui->dpi);ui->view_height=MulDiv(view.bottom,96,ui->dpi);inner=cw-2*margin;narrow=inner<720;
    for(i=0;i<ui->count;i++)if(ui->controls[i].page>=0&&ui->controls[i].page!=ui->page)(void)ShowWindow(ui->controls[i].hwnd,SW_HIDE);
    ui->panel_count=0;
    opt_place(ui,OPT_SECTION+ui->page,margin,4,inner,30,1);opt_place(ui,OPT_DESCRIPTION+ui->page,margin,36,inner,28,1);
    if(ui->page==0) {
        cols=inner<840?2:4;cardw=(inner-(cols-1)*gap)/cols;
        for(i=0;i<OPT_CARDS;i++)opt_place(ui,OPT_PROFILE+i,margin+(i%cols)*(cardw+gap),76+(i/cols)*152,cardw,136,1);
        int helph=opt_measure(ui,opt_file_help,OF_SMALL,inner-32)+4,extra;   /* the help's lines, never clipped */
        int modsh=opt_measure(ui,opt_mods_help,OF_SMALL,inner-32)+4,listh=OPT_MODS_ROWS*OPT_MODS_ROW+4,ly,by,ph,fy,bw=narrow?136:168;
        if(helph<36)helph=36;
        extra=helph-36;
        /* CUSTOM-03: the Custom card's list below the cards: its heading, help, the list, Add/Remove/Use, a note */
        y=76+((OPT_CARDS+cols-1)/cols)*152;
        ly=y+48+modsh;by=ly+listh+12;ph=by+44+8+44+8-y;
        fy=y+ph+16;
        opt_panel(ui,margin,fy,inner,ui->expanded?88+helph:52);   /* MODERN-52: the help and the restart note */   /* the file locations first: panels[0] (its rules) */
        opt_panel(ui,margin,y,inner,ph);
        opt_place(ui,OPT_MODS_TITLE,margin+16,y+12,inner-32,28,1);
        opt_place(ui,OPT_MODS_HELP,margin+16,y+44,inner-32,modsh,1);
        opt_place(ui,OPT_MODS_LIST,margin+18,ly+2,inner-36,listh-4,1);
        (void)SendMessageW(opt_hwnd(ui,OPT_MODS_LIST),LB_SETITEMHEIGHT,0,(LPARAM)opt_px(ui,OPT_MODS_ROW));
        opt_place(ui,OPT_MODS_ADD,margin+16,by,bw,44,1);
        opt_place(ui,OPT_MODS_REMOVE,margin+16+bw+8,by,narrow?112:128,44,1);
        opt_place(ui,OPT_MODS_USE,margin+16+bw+8+(narrow?112:128)+8,by,bw,44,1);
        opt_place(ui,OPT_MODS_NOTE,margin+16,by+52,inner-32-bw-8,44,1);
        opt_place(ui,OPT_MODS_KIT,margin+inner-16-bw,by+52,bw,44,1);   /* MODERN-57 */
        y=fy;
        opt_place(ui,OPT_FILES,margin+8,y+4,inner-16,44,1);
        opt_place(ui,OPT_FILE_HELP,margin+16,y+48,inner-32,helph,ui->expanded);
        for(i=0;i<OPT_FOLDERS;i++) {int yy=y+88+extra+i*42,labelw=narrow?80:136,buttonw=144;
            /* MODERN-52 (the user, 2026-11-13): the rows are gone; a click on a card without its files picks them */
            opt_place(ui,OPT_FOLDER_LABEL+i,margin+16,yy+9,labelw,26,0);
            opt_place(ui,OPT_PATH+i,margin+16+labelw,yy,inner-labelw-buttonw-48,40,0);   /* 2026-11-12: the files are copied into GameData; the path is not shown (the user) */
            opt_place(ui,OPT_BROWSE+i,margin+inner-buttonw-16,yy,buttonw,40,0);
        }
        opt_place(ui,OPT_RESTART,margin+16,y+52+helph,inner-32,28,ui->expanded);
        y+=ui->expanded?104+helph:68;opt_place(ui,OPT_SHORTCUT,margin,y,inner,inner<630?74:40,1);ui->content_height=y+(inner<630?90:56);
    } else if(ui->page==1) {
        int pw=narrow?inner:(inner-gap)/2,x1=margin,x2=narrow?margin:margin+pw+gap;
        int playy=76,scaley=narrow?508:76,filtery=narrow?944:512,extrasy=narrow?1204:512;   /* MODERN-47: the scaling panel's popup row; MODERN-56: its tool windows' row */
        opt_panel(ui,x1,playy,pw,420);opt_panel(ui,x2,scaley,pw,420);opt_panel(ui,x1,filtery,pw,244);opt_panel(ui,x2,extrasy,pw,244);
        opt_place(ui,OPT_PANEL_TITLE,x1+16,playy+16,pw-32,28,1);
        opt_place(ui,OPT_WINDOWED,x1+12,playy+52,pw-24,42,1);
        opt_place(ui,OPT_SIMULATED,x1+48,playy+96,pw-60,40,1);
        opt_place(ui,OPT_APPLE,x1+48,playy+136,pw-60,40,1);
        opt_place(ui,OPT_NATIVE,x1+48,playy+176,pw-232,40,1);
        opt_place(ui,OPT_NATIVE_STATUS,x1+pw-164,playy+184,144,24,1);
        opt_place(ui,OPT_WINDOWLESS,x1+12,playy+246,pw-24,42,1);
        opt_place(ui,OPT_NATIVE_MENU,x1+48,playy+290,pw-60,40,1);
        opt_place(ui,OPT_PANEL_TITLE+1,x2+16,scaley+16,pw-32,28,1);
        opt_place(ui,OPT_INTEGER,x2+12,scaley+52,pw-24,44,1);
        opt_place(ui,OPT_FIT,x2+12,scaley+104,pw-24,44,1);
        opt_place(ui,OPT_ONE,x2+12,scaley+156,pw-24,44,1);
        opt_place(ui,OPT_POPUP_TITLE,x2+60,scaley+202,pw-72,26,1);   /* MODERN-47: indented under 1:1, as the subtypes */
        for(i=0;i<3;i++)opt_place(ui,OPT_POPUP+i,x2+48+i*((pw-60)/3<110?(pw-60)/3:110),scaley+230,(pw-60)/3<106?(pw-60)/3:106,40,1);
        opt_place(ui,OPT_TOOL_TITLE,x2+60,scaley+278,pw-72,26,1);   /* MODERN-56: under the popups' row */
        for(i=0;i<3;i++)opt_place(ui,OPT_TOOL+i,x2+48+i*((pw-60)/3<110?(pw-60)/3:110),scaley+306,(pw-60)/3<106?(pw-60)/3:106,40,1);
        opt_place(ui,OPT_SCALE_HELP,x2+20,scaley+354,pw-40,56,1);
        opt_place(ui,OPT_PANEL_TITLE+2,x1+16,filtery+16,pw-32,28,1);
        opt_place(ui,OPT_FILTER,x1+16,filtery+54,pw-32,260,1);   /* FILTER-65: the height is the open list's */
        (void)SendMessageW(opt_hwnd(ui,OPT_FILTER),CB_SETITEMHEIGHT,(WPARAM)-1,opt_px(ui,30));(void)SendMessageW(opt_hwnd(ui,OPT_FILTER),CB_SETITEMHEIGHT,0,opt_px(ui,30));
        opt_place(ui,OPT_FILTER_HELP,x1+20,filtery+100,pw-40,82,1);
        opt_place(ui,OPT_CRT,x1+12,filtery+188,pw-24,42,1);
        opt_place(ui,OPT_PANEL_TITLE+3,x2+16,extrasy+16,pw-32,28,1);
        opt_place(ui,OPT_INTRO,x2+12,extrasy+52,pw-24,56,1);
        opt_place(ui,OPT_GAME,x2+12,extrasy+112,pw-24,56,1);
        opt_place(ui,OPT_WHEEL,x2+12,extrasy+176,pw-24,56,1);
        ui->content_height=extrasy+260;
    } else {
        int row=inner<630?76:48;
        for(i=0;i<10;i++)opt_place(ui,OPT_AUDIO+i,margin,76+i*row,inner,row,1);
        int columns=(inner-32)/OPT_SOUND_COLUMN,listh;
        if(columns<1)columns=1;if(columns>4)columns=4;
        if(columns!=ui->sound_columns){ui->sound_columns=columns;opt_sound_list(ui);}
        listh=ui->sounds_expanded?((24+columns-1)/columns)*20+16:0;
        y=76+10*row+16;opt_panel(ui,margin,y,inner,236+listh);
        opt_place(ui,OPT_CUSTOM_TITLE,margin+16,y+12,inner-32,28,1);
        opt_place(ui,OPT_CUSTOM_HELP,margin+16,y+44,inner-32,36,1);
        opt_place(ui,OPT_MUSIC_PATH,margin+16,y+84,inner-184,44,1);
        opt_place(ui,OPT_MUSIC_BROWSE,margin+inner-152,y+84,136,44,1);
        opt_place(ui,OPT_CUSTOM_FALLBACK,margin+16,y+136,inner-32,22,1);
        opt_place(ui,OPT_CUSTOM_RESTART,margin+16,y+158,inner-32,24,1);
        opt_place(ui,OPT_CUSTOM_LIST,margin+8,y+186,inner-16,44,1);
        opt_place(ui,OPT_CUSTOM_NAMES,margin+16,y+232,inner-32,listh>0?listh-12:0,ui->sounds_expanded);
        ui->content_height=y+252+listh;
    }
    if(ui->scroll>ui->content_height-ui->view_height){int corrected=ui->content_height-ui->view_height;if(corrected<0)corrected=0;if(ui->scroll!=corrected){ui->scroll=corrected;ui->layout_busy=0;opt_layout(ui);return;}}
    memset(&si,0,sizeof si);si.cbSize=sizeof si;si.fMask=SIF_RANGE|SIF_PAGE|SIF_POS|SIF_DISABLENOSCROLL;si.nMin=0;si.nMax=ui->content_height-1;si.nPage=(UINT)ui->view_height;si.nPos=ui->scroll;(void)SetScrollInfo(ui->view,SB_VERT,&si,TRUE);
    ui->layout_busy=0;(void)RedrawWindow(ui->dlg,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
static void opt_mark(OptionsUi *ui,int id,int value,int enabled)
{
    HWND h=opt_hwnd(ui,id);(void)SendMessageW(h,BM_SETCHECK,value?BST_CHECKED:BST_UNCHECKED,0);(void)EnableWindow(h,enabled);
}
static void opt_value(OptionsUi *ui,int id,const wchar_t *value)
{
    (void)SetWindowTextW(opt_hwnd(ui,id),value);
}
static void opt_status(OptionsUi *ui,int id,const wchar_t *name,const wchar_t *status,int checked)
{
    OptionsControl *c=opt_find(ui,id);wchar_t caption[256];if(c==NULL)return;
    (void)wcscpy_s(c->status,128,status);(void)swprintf_s(caption,256,L"%s%s%s%s",name,status[0]?L", ":L"",status,checked?L", Selected":L"");(void)SetWindowTextW(c->hwnd,caption);
}
/* OPT-STATE-001/002 (docs/options-state-record.md): a style card's status, the first reason that applies: no
   renderer yet, not in this build, files not usable now (restart pending, located but not loaded, none), shown
   now while another style waits for Settings to close, new files waiting for a restart, missing artwork. */
static const wchar_t *opt_card_status(int profile,int state,int pending,int visible)   /* MODERN-48: the card's profile */
{
    if(profile<0)return L"Not available yet";
    if(state&HW_SOURCE_NOT_BUILT)return L"Not in this build";
    if(profile==PRESENT_PROFILE_MODERN&&!(state&HW_SOURCE_READY))   /* MODERN-03c: where the pack goes */
        return (state&HW_SOURCE_CONFIGURED)?L"Pack refused (see the log)":L"Put pack in GameData\\Civ-Modern";
    if(!(state&HW_SOURCE_READY))return (state&HW_SOURCE_RESTART)?L"Restart to load files":L"Choose files\x2026";   /* MODERN-52: the card picks them */
    if(pending>=0&&pending!=visible&&profile==visible)return L"Shown now";
    if(pending>=0&&pending!=visible&&profile==pending)return L"After Settings";
    if(state&HW_SOURCE_RESTART)return L"Restart for new files";
    if(state&HW_SOURCE_INCOMPLETE)return L"Some artwork missing";
    return L"Available";
}
/* OPT-AUDIO-CUSTOM-02/03: the 24 file names of a Custom pack in columns, each with what became of it in the pack
   in use (names only while none is in use), in the dialog's fixed-pitch font. */
static void opt_sound_list(OptionsUi *ui)
{
    static const wchar_t *const reasons[]={L"not in pack",L"replaced",L"not a WAV",L"too large",L"unreadable",L"twice in ZIP"};
    wchar_t text[2048];size_t used=0;int i,columns=ui->sound_columns>0?ui->sound_columns:1,loaded=hw_alt_sounds_available();
    text[0]=0;
    for(i=0;i<24;i++){int reason=hw_alt_sound_reason(i);
        int n=loaded?swprintf_s(text+used,2048-used,L"%-13S%-13s",hw_alt_sound_name(i),reasons[reason>=0&&reason<6?reason:0]):
                     swprintf_s(text+used,2048-used,L"%-13S",hw_alt_sound_name(i));
        if(n<0)break;used+=(size_t)n;
        if(i%columns==columns-1&&i<23){if(used+2<2048){text[used++]=L'\r';text[used++]=L'\n';text[used]=0;}}
        else if(i<23&&used+2<2048){text[used++]=L' ';text[used++]=L' ';text[used]=0;}
    }
    opt_value(ui,OPT_CUSTOM_NAMES,text);
}
/* CUSTOM-03: what an entry is (its HW_MOD_* bits), as the list's rows and the note name it */
static const wchar_t *opt_mod_kind(int kind)
{
    if(kind&HW_MOD_BUILTIN)return L"Built-in Modern";   /* MODERN-48 */
    if(kind&HW_MOD_MODERN)return L"Modern pack";
    if((kind&HW_MOD_CIVWIN)&&(kind&HW_MOD_CIVDOS))return L"CivWin and CivDOS mod";
    if(kind&HW_MOD_CIVWIN)return L"CivWin mod";
    if(kind&HW_MOD_CIVDOS)return L"CivDOS mod";
    return L"Not checked yet";
}
/* CUSTOM-03: the list's rows (rebuilt only when the names changed), its highlighted entry, the buttons and the note
   about the highlighted entry (what it is, when Custom shows it, or why it cannot be used) */
static void opt_mods_list(OptionsUi *ui,int cs)
{
    HWND list=opt_hwnd(ui,OPT_MODS_LIST);int count=g_custom.count!=NULL?g_custom.count():0,sel=g_custom.selected!=NULL?g_custom.selected():-1,i,same;
    wchar_t note[512],text[300];
    if(list==NULL)return;
    same=(int)SendMessageW(list,LB_GETCOUNT,0,0)==count;
    for(i=0;same&&i<count;i++){const wchar_t *n=g_custom.name!=NULL?g_custom.name(i):NULL;LRESULT k=SendMessageW(list,LB_GETTEXTLEN,(WPARAM)i,0);
        if(k<0||k>=300||n==NULL){same=0;break;}(void)SendMessageW(list,LB_GETTEXT,(WPARAM)i,(LPARAM)text);same=wcscmp(text,n)==0;}
    if(!same){(void)SendMessageW(list,WM_SETREDRAW,FALSE,0);(void)SendMessageW(list,LB_RESETCONTENT,0,0);
        for(i=0;i<count;i++){const wchar_t *n=g_custom.name!=NULL?g_custom.name(i):NULL;(void)SendMessageW(list,LB_ADDSTRING,0,(LPARAM)(n!=NULL?n:L""));}
        (void)SendMessageW(list,WM_SETREDRAW,TRUE,0);}
    if(ui->mods_cursor>=count)ui->mods_cursor=count-1;
    if(ui->mods_cursor<0&&count>0)ui->mods_cursor=sel>=0&&sel<count?sel:0;
    (void)SendMessageW(list,LB_SETCURSEL,(WPARAM)ui->mods_cursor,0);   /* -1: none */
    (void)InvalidateRect(list,NULL,FALSE);
    (void)EnableWindow(list,count>0);
    (void)EnableWindow(opt_hwnd(ui,OPT_MODS_ADD),g_custom.action!=NULL);
    (void)EnableWindow(opt_hwnd(ui,OPT_MODS_KIT),g_custom.action!=NULL);   /* MODERN-57 */
    (void)EnableWindow(opt_hwnd(ui,OPT_MODS_REMOVE),g_custom.action!=NULL&&ui->mods_cursor>=0&&!opt_mod_builtin(ui->mods_cursor));   /* MODERN-48: never the built-in entry */
    (void)EnableWindow(opt_hwnd(ui,OPT_MODS_USE),g_custom.action!=NULL&&ui->mods_cursor>=0&&ui->mods_cursor!=sel);
    if(count<=0)(void)wcscpy_s(note,512,L"No mods added. Add one to choose it for the Custom card.");
    else if(ui->mods_cursor<0)(void)wcscpy_s(note,512,L"");
    else if(opt_mod_builtin(ui->mods_cursor)){   /* MODERN-48: the built-in Modern entry */
        const wchar_t *n=g_custom.name!=NULL?g_custom.name(ui->mods_cursor):NULL;int now=(g_custom.kind(ui->mods_cursor)&HW_MOD_NOW)!=0,used=ui->mods_cursor==sel;
        (void)swprintf_s(note,512,L"%s%s: the built-in Modern graphics; %s. Built in, so it cannot be removed.",n!=NULL&&n[0]?n:L"Modern",used?L" (Selected)":L"",
                         !now?L"its pack is not loaded (GameData\\Civ-Modern)":used?L"the Custom card shows it at once":L"once used, the Custom card shows it at once");}
    else {const wchar_t *n=g_custom.name!=NULL?g_custom.name(ui->mods_cursor):NULL;int kind=g_custom.kind!=NULL?g_custom.kind(ui->mods_cursor):0;
        int used=ui->mods_cursor==sel;
        const wchar_t *what=used&&(cs&HW_CUSTOM_LIVE)?L"the Custom card shows it in this run":
                            used&&(cs&HW_CUSTOM_RESTART)?L"the Custom card shows it after a restart":
                            kind&HW_MOD_NOW?L"once used, the Custom card shows it at once":
                            kind&(HW_MOD_MODERN|HW_MOD_CIVWIN|HW_MOD_CIVDOS)?L"the Custom card shows it after a restart":
                            L"it is checked when the Custom card first uses it";
        if(used&&(cs&HW_CUSTOM_REFUSED)){const wchar_t *why=g_custom.reason!=NULL?g_custom.reason():NULL;
            (void)swprintf_s(note,512,L"%s cannot be used: %s",n!=NULL?n:L"The mod",why!=NULL&&why[0]?why:L"it could not be opened.");}
        else (void)swprintf_s(note,512,L"%s%s: %s%s%s.",n!=NULL?n:L"",used?L" (Selected)":L"",kind?opt_mod_kind(kind):L"",kind?L"; ":L"",what);}
    opt_value(ui,OPT_MODS_NOTE,note);
}
/* CUSTOM-03: one row of the list (WM_DRAWITEM): the radio mark of the selected entry, its name, what it is and the
   Selected badge; the highlighted row raised, the focused one outlined */
static void opt_mods_draw(OptionsUi *ui,const DRAWITEMSTRUCT *d)
{
    RECT r=d->rcItem,text,kindr;HDC dc=d->hDC;int i=(int)d->itemID,sel=g_custom.selected!=NULL?g_custom.selected():-1;
    int enabled=IsWindowEnabled(d->hwndItem),hot=(d->itemState&ODS_SELECTED)!=0,used=i>=0&&i==sel;
    const wchar_t *n=i>=0&&g_custom.name!=NULL?g_custom.name(i):NULL;int kind=i>=0&&g_custom.kind!=NULL?g_custom.kind(i):0;
    opt_fill(dc,&r,hot?ui->raised:ui->panel);
    if(i<0)return;
    opt_line(dc,r.left,r.bottom-1,r.right,r.bottom-1,ui->edge,1);
    opt_indicator(dc,ui,r.left+opt_px(ui,10),r.top+(r.bottom-r.top-opt_px(ui,20))/2,used,0,enabled);
    kindr=(RECT){r.right-opt_px(ui,used?262:180),r.top,r.right-opt_px(ui,used?92:12),r.bottom};
    text=(RECT){r.left+opt_px(ui,44),r.top,kindr.left-opt_px(ui,8),r.bottom};
    opt_text(dc,ui,n!=NULL?n:L"",text,used?OF_LABEL:OF_BODY,enabled?ui->fg:ui->muted,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    opt_text(dc,ui,opt_mod_kind(kind),kindr,OF_SMALL,ui->muted,DT_SINGLELINE|DT_VCENTER|DT_RIGHT|DT_END_ELLIPSIS);
    if(used){RECT badge={r.right-opt_px(ui,84),r.top+opt_px(ui,6),r.right-opt_px(ui,10),r.bottom-opt_px(ui,6)};opt_badge(dc,ui,badge);}
    if((d->itemState&ODS_FOCUS)&&!(SendMessageW(d->hwndItem,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){RECT f=r;HPEN p;HGDIOBJ op,ob;(void)InflateRect(&f,-opt_px(ui,2),-opt_px(ui,2));
        p=CreatePen(PS_SOLID,opt_px(ui,2),ui->accent);op=SelectObject(dc,p);ob=SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
        (void)RoundRect(dc,f.left,f.top,f.right,f.bottom,opt_px(ui,8),opt_px(ui,8));(void)SelectObject(dc,ob);(void)SelectObject(dc,op);if(p!=NULL)(void)DeleteObject(p);}
}
/* OPT-STATE-005: what the shown frame uses now (present_view_layout, the renderer's own decision), beside the
   kept choice; 1:1 kept but not yet applying names the setting the intro and setup screens use. */
static void opt_scale_note(wchar_t *s,size_t n,int policy)
{
    const PresentLayout *L=present_view_layout();
    int one=present_one_to_one(),active=present_one_to_one_active(),used;
    if(L==NULL){(void)wcscpy_s(s,n,L"1:1 applies during gameplay. Intro and setup retain the last integer or fit setting.");return;}
    if(active)used=swprintf_s(s,n,L"Shown now at 1:1, one screen pixel for each game pixel.");
    else if(L->policy==PRESENT_INTEGER&&L->kx==L->ky)used=swprintf_s(s,n,L"Shown now in whole steps of %d.",(int)L->kx);
    else if(L->policy==PRESENT_INTEGER)used=swprintf_s(s,n,L"Shown now in whole steps, %d across and %d down (4:3).",(int)L->kx,(int)L->ky);
    else if(policy==PRESENT_FIT)used=swprintf_s(s,n,L"Shown now fitted to the window.");
    else if(L->an!=L->ad&&L->cw>=L->w&&L->ch>=L->h)used=swprintf_s(s,n,L"Shown now fitted: no whole step keeps the 4:3 shape here.");
    else used=swprintf_s(s,n,L"Shown now fitted: no whole step fits this window.");
    if(used<0)used=0;
    if(one&&!active)(void)swprintf_s(s+used,n-(size_t)used,L" 1:1 begins in gameplay; until then %s applies.",policy==PRESENT_FIT?L"Fit to window":L"Integer scaling");
}
static void opt_refresh(OptionsUi *ui)
{
    int i,policy,filter,aspect,pending=present_profile_pending(),visible=present_profile_visible(),profile,display_waits,shown_style,cs;
    PDisplayAxes di,de;
    wchar_t waiting[160]=L"",note[256],footer[256];const PresentLayout *L;
    /* MODERN-03c: the styles, Modern beside the profiles: the one to come, the one shown, the pending one */
    profile=present_profile_to_come();
    if(visible==PRESENT_PROFILE_WINDOWS&&present_modern_active())visible=PRESENT_PROFILE_MODERN;
    pending=profile!=visible?profile:-1;
    present_get_options(&policy,&filter,&aspect);display_waits=hw_display(&di,&de);
    shown_style=display_waits?di.style:de.style;   /* the choice while it waits; a style not in this build is not shown as chosen */
    cs=g_custom.state!=NULL?g_custom.state():0;
    {int ready,chosen;const wchar_t *status=opt_custom_card(&ready,&chosen);   /* CUSTOM-03 */
     opt_mark(ui,OPT_PROFILE+OPT_CARD_CUSTOM,chosen,ready);opt_status(ui,OPT_PROFILE+OPT_CARD_CUSTOM,opt_graphics_names[OPT_CARD_CUSTOM],status,chosen);
     if(!chosen)cs&=~HW_CUSTOM_CHOSEN;}
    for(i=0;i<OPT_CARD_CUSTOM;i++){int source=opt_graphics_sources[i],state=opt_source_state(source);
        int supported=opt_graphics_profiles[i]>=0,ready=supported&&(state&HW_SOURCE_READY)&&!(state&HW_SOURCE_NOT_BUILT),selected=supported&&profile==opt_graphics_profiles[i];
        const wchar_t *status=opt_card_status(opt_graphics_profiles[i],state,pending,visible);
        /* OPT-GFX-EGA-07, MODERN-52: each DOS card a style of its own (its driver an instance of the DOS profile, switched
           live): its card stands for the DOS profile with that driver, shown now or to come */
        if(opt_graphics_dos[i]>=0){int d=opt_graphics_dos[i],key=OPT_DOS_KEY+d,
            come=profile==PRESENT_PROFILE_DOS?OPT_DOS_KEY+present_dos_driver_to_come():profile,
            shown=visible==PRESENT_PROFILE_DOS?OPT_DOS_KEY+present_dos_driver_shown():visible;
            selected=supported&&come==key;
            if(ready&&!present_dos_driver_ready(d)){ready=0;status=L"Files not usable";}   /* refused at the start */
            else status=opt_card_status(key,state,come!=shown?come:-1,shown);}
        /* CUSTOM-03: Custom chosen: the card of the style shown with it is not marked (Modern with a Custom pack, the
           profile a CivWin or CivDOS mod of the run is in, or the style shown until a restart brings Custom); a mod of
           the run stays in its profile until a restart, so that card's own graphics need one */
        {int modcard=(i==0&&(cs&HW_CUSTOM_MOD_WIN))||(opt_graphics_dos[i]>=0&&opt_graphics_dos[i]==present_dos_driver_shown()&&(cs&HW_CUSTOM_MOD_DOS));
         if((cs&HW_CUSTOM_CHOSEN)&&selected){selected=0;if(ready)status=(cs&HW_CUSTOM_RESTART)?L"Shown now":modcard?L"Restart to use":L"Available";}
         else if(modcard&&ready&&selected&&!(cs&HW_CUSTOM_CHOSEN))status=L"After a restart";}
        /* MODERN-52: a card without its files stays clickable: the click picks them (opt_command) */
        {int pick=supported&&!(state&HW_SOURCE_READY)&&!(state&HW_SOURCE_NOT_BUILT)&&!(state&HW_SOURCE_RESTART)&&g_options_browse!=NULL;
         opt_mark(ui,OPT_PROFILE+i,selected,ready||pick);}
        opt_status(ui,OPT_PROFILE+i,opt_graphics_names[i],status,selected);
    }
    for(i=0;i<OPT_FOLDERS;i++)if(g_options_state!=NULL&&(g_options_state(opt_folder_sources[i])&HW_SOURCE_RESTART))
        (void)swprintf_s(waiting+wcslen(waiting),160-wcslen(waiting),L"%s%s",waiting[0]?L", ":L"",opt_folder_names[i]);
    if(waiting[0]){wchar_t s[256];(void)swprintf_s(s,256,L"Restart civ64 to use the new files for: %s.",waiting);opt_value(ui,OPT_RESTART,s);}
    else opt_value(ui,OPT_RESTART,L"New files take effect after restarting.");
    for(i=0;i<OPT_FOLDERS;i++){const wchar_t *path=g_options_path!=NULL?g_options_path(opt_folder_sources[i]):NULL;
        opt_value(ui,OPT_PATH+i,path!=NULL&&path[0]?path:L"Not configured");opt_value(ui,OPT_BROWSE+i,path!=NULL&&path[0]?L"Change files\x2026":L"Locate files\x2026");   /* every locator picks a file */(void)EnableWindow(opt_hwnd(ui,OPT_BROWSE+i),g_options_browse!=NULL);
    }
    opt_mods_list(ui,cs);   /* CUSTOM-03 */
    /* OPT-DISPLAY-MODEL-03: the play style as chosen while it waits for the mouse; Win3.1 is the sole implemented
       subtype, in effect for a remembered unavailable one, which neither absent subtype aliases. The native game
       menu (OPT-DISPLAY-NATIVE-MENU) does not need native windows: it shows with the Windows graphics, in either
       play style. */
    opt_mark(ui,OPT_WINDOWED,shown_style==PDISPLAY_WINDOWED,1);opt_mark(ui,OPT_WINDOWLESS,shown_style==PDISPLAY_WINDOWLESS,1);
    opt_mark(ui,OPT_SIMULATED,shown_style==PDISPLAY_WINDOWED&&de.subtype==PDISPLAY_WIN31,shown_style==PDISPLAY_WINDOWED);
    opt_mark(ui,OPT_APPLE,shown_style==PDISPLAY_WINDOWED&&de.subtype==PDISPLAY_SYSTEM75,shown_style==PDISPLAY_WINDOWED);   /* OPT-DISPLAY-SYS75 */
    {int row=hw_native_windows_row();   /* OPT-DISPLAY-NATIVE-WINDOWS-06 */
     opt_mark(ui,OPT_NATIVE,shown_style==PDISPLAY_WINDOWED&&(display_waits?di.subtype:de.subtype)==PDISPLAY_NATIVE,shown_style==PDISPLAY_WINDOWED&&row!=HW_GW_ROW_NOT_BUILT);
     opt_value(ui,OPT_NATIVE_STATUS,row==HW_GW_ROW_NOT_BUILT?L"Not in this build":row==HW_GW_ROW_FELL_BACK?L"Could not open":row==HW_GW_ROW_ELSEWHERE?L"Map screen only":L"");}   /* NW-09; NW-10: every graphics style */
    opt_mark(ui,OPT_NATIVE_MENU,display_waits?di.menu:de.menu,1);   /* OPT-DISPLAY-NATIVE-MENU */
    opt_mark(ui,OPT_INTEGER,!present_one_to_one()&&policy!=PRESENT_FIT,1);opt_mark(ui,OPT_FIT,!present_one_to_one()&&policy==PRESENT_FIT,1);opt_mark(ui,OPT_ONE,present_one_to_one(),1);
    for(i=0;i<3;i++)opt_mark(ui,OPT_POPUP+i,present_popup_scale()==i+1,present_one_to_one());   /* MODERN-47: with 1:1 chosen */
    (void)EnableWindow(opt_hwnd(ui,OPT_POPUP_TITLE),present_one_to_one());
    for(i=0;i<3;i++)opt_mark(ui,OPT_TOOL+i,present_tool_scale()==i+1,present_one_to_one());   /* MODERN-56: with 1:1 chosen */
    (void)EnableWindow(opt_hwnd(ui,OPT_TOOL_TITLE),present_one_to_one());
    /* OPT-STATE-005: the filter is kept for every fitted picture: Fit chosen (also for the intro and setup under
       1:1), or the shown frame fitted now (no whole step fits) */
    L=present_view_layout();
    {int fitted=policy==PRESENT_FIT||(L!=NULL&&L->policy==PRESENT_FIT&&!present_one_to_one_active());
     /* FILTER-65: the list (Sharp pixels, Smooth, Smooth with crisp edges, Scale2x / Scale3x) and the choice's note */
     int row=filter==PRESENT_SMOOTH?1:filter==PRESENT_SHARP?2:filter==PRESENT_SCALENX?3:0;HWND list=opt_hwnd(ui,OPT_FILTER);
     if((int)SendMessageW(list,CB_GETCURSEL,0,0)!=row)(void)SendMessageW(list,CB_SETCURSEL,(WPARAM)row,0);
     (void)InvalidateRect(list,NULL,FALSE);
     opt_value(ui,OPT_FILTER_HELP,row!=0&&!opt_filter_ok(row)?(row==2?L"No effect with the current scaling: every pixel step is whole, so it looks like Sharp pixels.":L"No effect with the current scaling: one pixel of the art is one pixel of the screen."):row==1?L"Neighbouring pixels are blended (bilinear), like the smooth output of DOSBox.":
         row==2?(fitted?L"Only the uneven pixel steps of a picture fitted to the window are blended.":L"Only the uneven pixel steps of a fitted picture are blended. With the current scaling it looks like Sharp pixels."):
         row==3?L"Stair-steps are rounded without adding colours (Scale2x, Scale3x and their repeats).":L"Every pixel is a clean block, as the original looked.");}
    opt_scale_note(note,256,policy);opt_value(ui,OPT_SCALE_HELP,note);
    opt_mark(ui,OPT_CRT,present_crt(),1);opt_mark(ui,OPT_INTRO,(aspect&PRESENT_ASPECT_4_3)!=0,1);opt_mark(ui,OPT_GAME,(aspect&PRESENT_ASPECT_PLAY)!=0,1);opt_mark(ui,OPT_WHEEL,g_wheel_zoom,1);
    for(i=0;i<10;i++){int source=opt_audio_sources[i],state=hw_audio_ready(source),ready=(state&PAUDIO_READY)==PAUDIO_READY,selected=hw_audio_source()==source;
        int files=g_options_state!=NULL?g_options_state(3):0;
        const wchar_t *s=source==PAUDIO_WINDOWS?L"":source==PAUDIO_CUSTOM?(ready?((files&HW_SOURCE_RESTART)?L"Restart for new files":L""):(files&HW_SOURCE_RESTART)?L"Restart to load files":(files&HW_SOURCE_CONFIGURED)?L"No audio loaded":L"No files selected"):
                         ready?L"":(state&PAUDIO_BUILT)?L"Files not loaded":L"Not available yet";
        opt_mark(ui,OPT_AUDIO+i,selected,ready);opt_status(ui,OPT_AUDIO+i,opt_audio_names[i],s,selected);
    }
    {const wchar_t *path=g_options_path!=NULL?g_options_path(3):NULL;opt_value(ui,OPT_MUSIC_PATH,path!=NULL&&path[0]?path:L"No files selected");}
    /* OPT-AUDIO-CUSTOM-02/03: the pack in use, counted; the list shows each name */
    {int loaded=0,refused=0,files=g_options_state!=NULL?g_options_state(3):0;wchar_t s[160];
     for(i=0;i<24;i++){int reason=hw_alt_sound_reason(i);loaded+=reason==HW_ALT_LOADED;refused+=reason!=HW_ALT_LOADED&&reason!=HW_ALT_MISSING;}
     if(loaded>0&&refused>0)(void)swprintf_s(s,160,L"%d of 24 sounds replaced, %d files not usable; the others use Windows audio.",loaded,refused);
     else if(loaded>0)(void)swprintf_s(s,160,L"%d of 24 sounds replaced; the others use Windows audio.",loaded);
     else (void)wcscpy_s(s,160,L"Missing sounds use Windows audio.");
     opt_value(ui,OPT_CUSTOM_FALLBACK,s);
     opt_value(ui,OPT_CUSTOM_RESTART,(files&HW_SOURCE_RESTART)?L"Restart civ64 to use the newly chosen sound files.":L"New files take effect after restarting.");
     opt_sound_list(ui);}
    /* OPT-STATE-006: when each page's changes show */
    if(ui->page==0&&pending>=0&&pending!=visible){static const int names[]={0,1,3,4,6,OPT_CARD_CUSTOM};   /* MODERN-48: Modern is Custom's; "Modern" with the built-in entry */
        int sel=g_custom.selected!=NULL?g_custom.selected():-1;
        (void)swprintf_s(footer,256,L"%s graphics show when you close Settings. New files apply after a restart.",
                         pending==PRESENT_PROFILE_MODERN&&opt_mod_builtin(sel)?L"Modern":opt_graphics_names[pending==PRESENT_PROFILE_DOS?opt_dos_card(present_dos_driver_to_come()):names[pending<6?pending:0]]);}
    else if(ui->page==0&&(cs&HW_CUSTOM_CHOSEN)&&(cs&HW_CUSTOM_RESTART))   /* CUSTOM-03 */
        (void)wcscpy_s(footer,256,L"Custom graphics show after you restart civ64. New files apply after a restart.");
    else if(ui->page==0&&!(cs&HW_CUSTOM_CHOSEN)&&(((cs&HW_CUSTOM_MOD_WIN)&&profile==PRESENT_PROFILE_WINDOWS)||((cs&HW_CUSTOM_MOD_DOS)&&profile==PRESENT_PROFILE_DOS)))
        (void)swprintf_s(footer,256,L"The mod stays in the %s graphics until you restart civ64. New files apply after a restart.",
                         profile==PRESENT_PROFILE_DOS?L"DOS":L"Windows");
    else if(ui->page==0&&visible==PRESENT_PROFILE_DOS&&present_dos_driver_to_come()!=present_dos_driver_shown())   /* MODERN-52 */
        (void)swprintf_s(footer,256,L"%s graphics show when you close Settings. New files apply after a restart.",opt_graphics_names[opt_dos_card(present_dos_driver_to_come())]);
    else if(ui->page==0)(void)wcscpy_s(footer,256,L"A style you choose shows when you close Settings. New files apply after a restart.");
    else if(ui->page==1&&display_waits)(void)wcscpy_s(footer,256,di.style==PDISPLAY_WINDOWLESS?L"Windowless play starts when the game lets go of the mouse (a menu, a drag or a wait for a key).":
                                                                L"Windowed play returns when the game lets go of the mouse (a menu, a drag or a wait for a key).");
    else if(ui->page==1&&di.style!=de.style)(void)wcscpy_s(footer,256,L"Windowless play is not in this build, so play is windowed.");
    else if(ui->page==1&&di.subtype==PDISPLAY_NATIVE&&hw_native_windows_row()==HW_GW_ROW_FELL_BACK)   /* OPT-DISPLAY-NATIVE-WINDOWS-06 */
        (void)wcscpy_s(footer,256,L"OS native windows could not be opened, so Simulated Windows 3.1 is used. Choose OS native to try again.");
    else if(ui->page==1&&di.subtype!=de.subtype)(void)wcscpy_s(footer,256,di.subtype==PDISPLAY_SYSTEM75?L"Simulated Apple System 7 is not available yet, so Simulated Windows 3.1 is used.":
                                                                L"OS native windows are not in this build, so Simulated Windows 3.1 is used.");
    else if(ui->page==1&&de.subtype==PDISPLAY_NATIVE&&shown_style==PDISPLAY_WINDOWED&&hw_native_windows_row()==HW_GW_ROW_ELSEWHERE)   /* NW-09 */
        (void)wcscpy_s(footer,256,L"OS native windows show on the game's map screen, in every graphics style (Amiga and Atari ST: their World Map and Status panels). The other screens keep their full-window look.");
    else if(ui->page==1&&de.menu&&present_profile_visible()!=PRESENT_PROFILE_WINDOWS)(void)wcscpy_s(footer,256,L"The OS native menu shows with the Windows graphics. The other styles show their own menus.");
    else if(ui->page==1&&hw_display_unknown())(void)wcscpy_s(footer,256,L"A display setting in civ64.cfg is not understood. It is kept, and the choices shown are used.");
    else if(ui->page==1)(void)wcscpy_s(footer,256,L"Display changes apply at once. Windowless play and 1:1 finish switching when you close Settings.");
    else (void)wcscpy_s(footer,256,L"Audio changes apply from the next sound. New sound files apply after a restart.");
    /* OPT-STATE-003: a failed save outranks the page's note, with Retry save beside Done until a save succeeds */
    {int saved=hw_settings_saved(),had=GetFocus()==opt_hwnd(ui,OPT_RETRY);
     if(saved==HW_SETTINGS_UNSAVED)(void)wcscpy_s(footer,256,L"Used this session; could not save your settings.");
     else if(saved==HW_SETTINGS_NO_FILE)(void)wcscpy_s(footer,256,L"Used this session only: there is no settings folder for your account.");
     if((saved==HW_SETTINGS_UNSAVED)!=ui->save_shown){ui->save_shown=saved==HW_SETTINGS_UNSAVED;opt_layout(ui);if(had&&!ui->save_shown)(void)SetFocus(opt_hwnd(ui,IDOK));}}
    opt_value(ui,OPT_FOOTER,footer);
    (void)EnableWindow(opt_hwnd(ui,OPT_MUSIC_BROWSE),g_options_browse!=NULL);
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
    (void)EnableWindow(opt_hwnd(ui,OPT_WINDOWLESS),FALSE);(void)EnableWindow(opt_hwnd(ui,OPT_GAME),FALSE);(void)EnableWindow(opt_hwnd(ui,OPT_WHEEL),FALSE);
#endif
    /* Roving tab stop; explicit arrow routing keeps parent/child groups apart. */
    for(i=1;i<=8;i++){int j,chosen=-1;for(j=0;j<ui->count;j++)if(ui->controls[j].group==i&&IsWindowEnabled(ui->controls[j].hwnd)){if(chosen<0)chosen=j;if(SendMessageW(ui->controls[j].hwnd,BM_GETCHECK,0,0)==BST_CHECKED){chosen=j;break;}}
        for(j=0;j<ui->count;j++)if(ui->controls[j].group==i){LONG_PTR style=GetWindowLongPtrW(ui->controls[j].hwnd,GWL_STYLE);if(j==chosen)style|=WS_TABSTOP;else style&=~(LONG_PTR)WS_TABSTOP;(void)SetWindowLongPtrW(ui->controls[j].hwnd,GWL_STYLE,style);}}
}
static void opt_page(OptionsUi *ui,int page)
{
    if(page<0||page>2)return;ui->page=page;ui->scroll=0;(void)SendMessageW(opt_hwnd(ui,OPT_TAB),TCM_SETCURSEL,(WPARAM)opt_tab_page(page),0);opt_refresh(ui);opt_layout(ui);
}
static void opt_command(OptionsUi *ui,int id)
{
    unsigned command=0;HWND h=opt_hwnd(ui,id);if(h!=NULL&&!IsWindowEnabled(h))return;
    if(g_opt_picking)return;                   /* GAMEDATA-61 fix: a click caused by a pick's closing window (opt_pick) */
    if(id==OPT_FILES){ui->expanded=!ui->expanded;opt_layout(ui);return;}
    if(id==OPT_CUSTOM_LIST){ui->sounds_expanded=!ui->sounds_expanded;opt_layout(ui);return;}
    if(id==OPT_RETRY){if(g_settings_hook!=NULL)g_settings_hook();opt_refresh(ui);return;}   /* OPT-STATE-003: the run's values again */
    /* CUSTOM-03: the Custom card and its list (civ64's hooks); another card first leaves Custom */
    /* MODERN-48: with the built-in Modern entry in use, the old Modern card's own path: LEAVE, then the Modern command */
    if(id==OPT_PROFILE+OPT_CARD_CUSTOM&&opt_mod_builtin(g_custom.selected!=NULL?g_custom.selected():-1)){
        if(g_custom.action!=NULL)(void)g_custom.action(HW_CUSTOM_LEAVE,OPT_CARD_CUSTOM,ui->dlg);
        (void)civ_command(SC_CIV_MODERN);opt_refresh(ui);return;}
    if(id==OPT_PROFILE+OPT_CARD_CUSTOM){if(g_custom.action!=NULL){g_opt_picking=1;(void)SetFocus(opt_hwnd(ui,IDOK));(void)g_custom.action(HW_CUSTOM_CHOOSE,-1,ui->dlg);g_opt_picking=0;}opt_refresh(ui);return;}   /* opt_pick's rule */
    if(id==OPT_MODS_KIT){if(g_custom.action!=NULL)(void)g_custom.action(HW_CUSTOM_KIT,-1,ui->dlg);opt_refresh(ui);return;}   /* MODERN-57 */
    if(id==OPT_MODS_ADD||id==OPT_MODS_REMOVE||id==OPT_MODS_USE){
        if(g_custom.action!=NULL){
            if(id==OPT_MODS_ADD){int at;g_opt_picking=1;at=g_custom.action(HW_CUSTOM_ADD,-1,ui->dlg);g_opt_picking=0;if(at>=0)ui->mods_cursor=at;}   /* opt_pick's rule */
            else if(ui->mods_cursor>=0)(void)g_custom.action(id==OPT_MODS_USE?HW_CUSTOM_USE:HW_CUSTOM_REMOVE,ui->mods_cursor,ui->dlg);
        }
        opt_refresh(ui);
        if(id==OPT_MODS_REMOVE&&!IsWindowEnabled(opt_hwnd(ui,OPT_MODS_REMOVE)))(void)SetFocus(opt_hwnd(ui,OPT_MODS_ADD));   /* the list emptied */
        return;
    }
    if(id>=OPT_PROFILE&&id<OPT_PROFILE+OPT_CARD_CUSTOM){int source=opt_graphics_sources[id-OPT_PROFILE],state=opt_source_state(source);
        if(!(state&HW_SOURCE_READY)){   /* MODERN-52: a card without its files: pick them, as its old row's button did */
            if(!(state&(HW_SOURCE_NOT_BUILT|HW_SOURCE_RESTART)))(void)opt_pick(opt_hwnd(ui,IDOK),g_options_browse,source,ui->dlg);
            opt_refresh(ui);return;}}
    if(id>=OPT_PROFILE&&id<OPT_PROFILE+OPT_CARD_CUSTOM){static const unsigned commands[]={SC_CIV_PROF_WIN,SC_CIV_PROF_DOS,SC_CIV_PROF_DOS_EGA,SC_CIV_PROF_AMIGA,SC_CIV_PROF_ATARI,SC_CIV_PROF_DOS_P98,SC_CIV_PROF_SNES};
        if(g_custom.action!=NULL)(void)g_custom.action(HW_CUSTOM_LEAVE,id-OPT_PROFILE,ui->dlg);
        command=commands[id-OPT_PROFILE];}
    else if((id>=OPT_BROWSE&&id<OPT_BROWSE+OPT_FOLDERS)||id==OPT_MUSIC_BROWSE){(void)opt_pick(NULL,g_options_browse,id==OPT_MUSIC_BROWSE?3:opt_folder_sources[id-OPT_BROWSE],ui->dlg);}
    else switch(id){
    case OPT_WINDOWED:case OPT_WINDOWLESS:{PDisplayAxes di,de;int shown=hw_display(&di,&de)?di.style:de.style;   /* as opt_refresh shows it */
        if(shown!=(id==OPT_WINDOWLESS?PDISPLAY_WINDOWLESS:PDISPLAY_WINDOWED))command=SC_CIV_WINDOWLESS;break;}
    case OPT_NATIVE_MENU:{PDisplayAxes want,de;int shown=hw_display(&want,&de)?want.menu:de.menu;want.menu=!shown;(void)display_choose(&want);break;}   /* OPT-DISPLAY-NATIVE-MENU */
    case OPT_SIMULATED:{PDisplayAxes want;(void)hw_display(&want,NULL);want.style=PDISPLAY_WINDOWED;want.subtype=PDISPLAY_WIN31;(void)display_choose(&want);break;}   /* OPT-DISPLAY-MODEL-03: Windowed with Windows 3.1, both chosen */
    case OPT_NATIVE:(void)hw_native_windows_choose();break;   /* OPT-DISPLAY-NATIVE-WINDOWS-06: Windowed with OS native windows (a retry after a fallback) */
    case OPT_APPLE:{PDisplayAxes want;(void)hw_display(&want,NULL);want.style=PDISPLAY_WINDOWED;want.subtype=PDISPLAY_SYSTEM75;(void)display_choose(&want);break;}   /* OPT-DISPLAY-SYS75: Windowed with System 7 */
    case OPT_INTEGER:case OPT_FIT:if(present_one_to_one())(void)civ_command(SC_CIV_ONE);command=id==OPT_INTEGER?SC_CIV_INTEGER:SC_CIV_FIT;break;
    case OPT_ONE:if(!present_one_to_one())command=SC_CIV_ONE;break;
    case OPT_POPUP:case OPT_POPUP+1:case OPT_POPUP+2:if(present_popup_scale()!=id-OPT_POPUP+1)command=id==OPT_POPUP?SC_CIV_POPUP1:id==OPT_POPUP+1?SC_CIV_POPUP2:SC_CIV_POPUP3;break;   /* MODERN-47 */
    case OPT_TOOL:case OPT_TOOL+1:case OPT_TOOL+2:if(present_tool_scale()!=id-OPT_TOOL+1)command=id==OPT_TOOL?SC_CIV_TOOL1:id==OPT_TOOL+1?SC_CIV_TOOL2:SC_CIV_TOOL3;break;   /* MODERN-56 */
    case OPT_FILTER:{static const unsigned filters[]={SC_CIV_NEAREST,SC_CIV_SMOOTH,SC_CIV_SHARP,SC_CIV_SCALENX};int row=(int)SendMessageW(opt_hwnd(ui,OPT_FILTER),CB_GETCURSEL,0,0);if(row>=0&&row<4&&opt_filter_ok(row))command=filters[row];else opt_refresh(ui);break;}   /* FILTER-65 */
    case OPT_CRT:command=SC_CIV_CRT;break;case OPT_INTRO:command=SC_CIV_ASPECT;break;case OPT_GAME:command=SC_CIV_ASPECT_PLAY;break;case OPT_WHEEL:command=SC_CIV_WHEEL;break;
    default:if(id>=OPT_AUDIO&&id<OPT_AUDIO+10&&hw_audio_source()!=opt_audio_sources[id-OPT_AUDIO])audio_choose(opt_audio_sources[id-OPT_AUDIO]);break;}   /* OPT-AUDIO-CORE-02 */
    if(command!=0)(void)civ_command(command);opt_refresh(ui);
}
static void opt_scroll(OptionsUi *ui,int action,int track)
{
    int max=ui->content_height-ui->view_height;if(max<0)max=0;
    switch(action){case SB_LINEUP:ui->scroll-=32;break;case SB_LINEDOWN:ui->scroll+=32;break;case SB_PAGEUP:ui->scroll-=ui->view_height-32;break;case SB_PAGEDOWN:ui->scroll+=ui->view_height-32;break;case SB_THUMBTRACK:case SB_THUMBPOSITION:ui->scroll=track;break;case SB_TOP:ui->scroll=0;break;case SB_BOTTOM:ui->scroll=max;break;default:return;}
    if(ui->scroll<0)ui->scroll=0;if(ui->scroll>max)ui->scroll=max;opt_layout(ui);
}
static LRESULT CALLBACK opt_view_proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l,UINT_PTR sub,DWORD_PTR data)
{
    OptionsUi *ui=(OptionsUi *)data;
    if(msg==WM_NCDESTROY){(void)RemoveWindowSubclass(hwnd,opt_view_proc,sub);return DefSubclassProc(hwnd,msg,w,l);}
    if(msg==WM_COMMAND||msg==WM_NOTIFY||msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORBTN||
       msg==WM_CTLCOLORLISTBOX||msg==WM_DRAWITEM||msg==WM_MEASUREITEM)return SendMessageW(ui->dlg,msg,w,l);   /* CUSTOM-03: the list */
    if(msg==WM_VSCROLL){SCROLLINFO si;memset(&si,0,sizeof si);si.cbSize=sizeof si;si.fMask=SIF_TRACKPOS;(void)GetScrollInfo(hwnd,SB_VERT,&si);opt_scroll(ui,LOWORD(w),si.nTrackPos);return 0;}
    if(msg==WM_MOUSEWHEEL){opt_scroll(ui,(short)HIWORD(w)>0?SB_LINEUP:SB_LINEDOWN,0);return 0;}
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){PAINTSTRUCT ps;RECT r;int i;HDC dc=BeginPaint(hwnd,&ps);(void)GetClientRect(hwnd,&r);opt_fill(dc,&r,ui->bg);
        for(i=0;i<ui->panel_count;i++){RECT p=ui->panels[i];p.left=opt_px(ui,p.left);p.right=opt_px(ui,p.right);p.top=opt_px(ui,p.top-ui->scroll);p.bottom=opt_px(ui,p.bottom-ui->scroll);opt_round(dc,&p,ui->panel,ui->edge,opt_px(ui,12),opt_px(ui,1));}
        /* Keep row rules in the two-DIP gap below the 40-DIP child controls;
           paths and buttons otherwise cover the parent's separator painting. */
        if(ui->page==0){OptionsControl *list=opt_find(ui,OPT_MODS_LIST);   /* CUSTOM-03: the list's frame */
            if(list!=NULL){RECT f=list->logical;f.left=opt_px(ui,f.left-2);f.right=opt_px(ui,f.right+2);f.top=opt_px(ui,f.top-2-ui->scroll);f.bottom=opt_px(ui,f.bottom+2-ui->scroll);
                opt_round(dc,&f,ui->panel,ui->edge,opt_px(ui,6),opt_px(ui,1));}}
        /* MODERN-52: the file locations' rows are gone, and with them their rules (they fell below the panel) */
        if(ui->page==1){RECT p=ui->panels[2];int y=opt_px(ui,p.top+182-ui->scroll);opt_line(dc,opt_px(ui,p.left+20),y,opt_px(ui,p.right-20),y,ui->edge,opt_px(ui,1));}
        (void)EndPaint(hwnd,&ps);return 0;}
    return DefSubclassProc(hwnd,msg,w,l);
}
static void opt_create(OptionsUi *ui)
{
    int i;TCITEMW item;static const wchar_t *const headings[]={L"Graphics style",L"Display settings",L"Music & sound effects"};static const wchar_t *const descriptions[]={L"Choose how Civilization looks.",L"Choose how Civilization fits your screen.",L"Choose how Civilization sounds."};
    ui->expanded=1;ui->dpi=(int)GetDpiForWindow(ui->dlg);opt_fonts(ui);opt_theme(ui);
    (void)opt_add(ui,-1,OPT_TAB,L"Settings pages",OK_TABS,OF_TAB,0,0);
    memset(&item,0,sizeof item);item.mask=TCIF_TEXT;item.pszText=L"Display";(void)SendMessageW(opt_hwnd(ui,OPT_TAB),TCM_INSERTITEMW,0,(LPARAM)&item);item.pszText=L"Graphics";(void)SendMessageW(opt_hwnd(ui,OPT_TAB),TCM_INSERTITEMW,1,(LPARAM)&item);item.pszText=L"Audio";(void)SendMessageW(opt_hwnd(ui,OPT_TAB),TCM_INSERTITEMW,2,(LPARAM)&item);
    ui->view=CreateWindowExW(WS_EX_CONTROLPARENT,L"STATIC",L"Settings content",WS_CHILD|WS_VISIBLE|WS_VSCROLL|WS_CLIPCHILDREN,0,0,1,1,ui->dlg,(HMENU)(INT_PTR)OPT_VIEW,GetModuleHandleW(NULL),NULL);
    if(ui->view==NULL||!SetWindowSubclass(ui->view,opt_view_proc,1,(DWORD_PTR)ui)){ui->failed=1;return;}
    ui->tips=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,ui->dlg,NULL,GetModuleHandleW(NULL),NULL);
    if(ui->tips!=NULL)(void)SendMessageW(ui->tips,TTM_SETMAXTIPWIDTH,0,opt_px(ui,720));
    for(i=0;i<3;i++){(void)opt_add(ui,i,OPT_SECTION+i,headings[i],OK_TEXT,OF_SECTION,0,0);(void)opt_add(ui,i,OPT_DESCRIPTION+i,descriptions[i],OK_TEXT,OF_BODY,0,0);}
    for(i=0;i<OPT_CARDS;i++)(void)opt_add(ui,0,OPT_PROFILE+i,opt_graphics_names[i],OK_CARD,OF_NAME,0,1);
    ui->mods_cursor=-1;   /* CUSTOM-03: the list of mods, its buttons and note */
    (void)opt_add(ui,0,OPT_MODS_TITLE,L"Custom graphics mods",OK_TEXT,OF_HEADING,1,0);(void)opt_add(ui,0,OPT_MODS_HELP,opt_mods_help,OK_TEXT,OF_SMALL,1,0);
    (void)opt_add(ui,0,OPT_MODS_LIST,L"Custom graphics mods",OK_LIST,OF_BODY,1,0);
    (void)opt_add(ui,0,OPT_MODS_ADD,L"Add mod\x2026",OK_BUTTON,OF_BODY,1,0);(void)opt_add(ui,0,OPT_MODS_REMOVE,L"Remove",OK_BUTTON,OF_BODY,1,0);(void)opt_add(ui,0,OPT_MODS_USE,L"Use this mod",OK_BUTTON,OF_BODY,1,0);
    (void)opt_add(ui,0,OPT_MODS_NOTE,L"",OK_TEXT,OF_SMALL,1,0);
    (void)opt_add(ui,0,OPT_MODS_KIT,L"Create mod kit\x2026",OK_BUTTON,OF_BODY,1,0);   /* MODERN-57 */
    (void)opt_add(ui,0,OPT_FILES,L"Graphics game files",OK_DISCLOSE,OF_NAME,1,0);
    (void)opt_add(ui,0,OPT_FILE_HELP,opt_file_help,OK_TEXT,OF_SMALL,1,0);
    for(i=0;i<OPT_FOLDERS;i++){(void)opt_add(ui,0,OPT_FOLDER_LABEL+i,opt_folder_names[i],OK_TEXT,OF_LABEL,1,0);(void)opt_add(ui,0,OPT_PATH+i,L"",OK_PATH,OF_MONO,1,0);(void)opt_add(ui,0,OPT_BROWSE+i,L"Choose folder\x2026",OK_BUTTON,OF_BODY,1,0);}
    (void)opt_add(ui,0,OPT_RESTART,L"New files take effect after restarting.",OK_TEXT,OF_SMALL,1,0);(void)opt_add(ui,0,OPT_SHORTCUT,L"Switch styles during play: Ctrl + Shift + Backspace",OK_SHORTCUT,OF_BODY,0,0);
    (void)opt_add(ui,1,OPT_PANEL_TITLE,L"Play style",OK_TEXT,OF_HEADING,1,0);
    (void)opt_add(ui,1,OPT_WINDOWED,L"Windowed",OK_RADIO,OF_BODY,1,2);(void)opt_add(ui,1,OPT_WINDOWLESS,L"Windowless play",OK_RADIO,OF_BODY,1,2);
    (void)opt_add(ui,1,OPT_SIMULATED,L"Simulated Windows 3.1",OK_RADIO,OF_BODY,1,3);(void)opt_add(ui,1,OPT_APPLE,L"Simulated Apple System 7",OK_RADIO,OF_BODY,1,3);(void)opt_add(ui,1,OPT_NATIVE,L"OS native",OK_RADIO,OF_BODY,1,3);
    (void)opt_add(ui,1,OPT_NATIVE_STATUS,L"Not available yet",OK_TEXT,OF_SMALL,1,0);(void)opt_add(ui,1,OPT_NATIVE_MENU,L"OS native menu",OK_CHECK,OF_BODY,1,0);
    (void)opt_add(ui,1,OPT_PANEL_TITLE+1,L"Scaling",OK_TEXT,OF_HEADING,1,0);
    (void)opt_add(ui,1,OPT_INTEGER,L"Integer scaling",OK_RADIO,OF_BODY,1,4);(void)opt_add(ui,1,OPT_FIT,L"Fit to window",OK_RADIO,OF_BODY,1,4);(void)opt_add(ui,1,OPT_ONE,L"Original pixel density (1:1)",OK_RADIO,OF_BODY,1,4);
    (void)opt_add(ui,1,OPT_POPUP_TITLE,L"Draw popup content at:",OK_TEXT,OF_LABEL,1,0);   /* MODERN-47 */
    (void)opt_add(ui,1,OPT_POPUP,L"1x",OK_RADIO,OF_BODY,1,7);(void)opt_add(ui,1,OPT_POPUP+1,L"2x",OK_RADIO,OF_BODY,1,7);(void)opt_add(ui,1,OPT_POPUP+2,L"3x",OK_RADIO,OF_BODY,1,7);
    (void)opt_add(ui,1,OPT_TOOL_TITLE,L"Draw World Map and Status Windows at:",OK_TEXT,OF_LABEL,1,0);   /* MODERN-56 */
    (void)opt_add(ui,1,OPT_TOOL,L"1x",OK_RADIO,OF_BODY,1,8);(void)opt_add(ui,1,OPT_TOOL+1,L"2x",OK_RADIO,OF_BODY,1,8);(void)opt_add(ui,1,OPT_TOOL+2,L"3x",OK_RADIO,OF_BODY,1,8);
    (void)opt_add(ui,1,OPT_SCALE_HELP,L"1:1 applies during gameplay. Intro and setup retain the last integer or fit setting.",OK_TEXT,OF_SMALL,1,0);
    (void)opt_add(ui,1,OPT_PANEL_TITLE+2,L"Filter",OK_TEXT,OF_HEADING,1,0);(void)opt_add(ui,1,OPT_FILTER,L"Filter",OK_COMBO,OF_BODY,1,0);
    for(i=0;i<4;i++)(void)SendMessageW(opt_hwnd(ui,OPT_FILTER),CB_ADDSTRING,0,(LPARAM)g_opt_filter_names[i]);   /* FILTER-65 */
    (void)opt_add(ui,1,OPT_FILTER_HELP,L"",OK_TEXT,OF_SMALL,1,0);(void)opt_add(ui,1,OPT_CRT,L"CRT Scanlines",OK_CHECK,OF_BODY,1,0);
    (void)opt_add(ui,1,OPT_PANEL_TITLE+3,L"Extras",OK_TEXT,OF_HEADING,1,0);(void)opt_add(ui,1,OPT_INTRO,L"4:3 aspect for 320x200 DOS intro screens",OK_CHECK,OF_BODY,1,0);(void)opt_add(ui,1,OPT_GAME,L"4:3 aspect for 320x200 DOS gameplay",OK_CHECK,OF_BODY,1,0);(void)opt_add(ui,1,OPT_WHEEL,L"Use mouse wheel to zoom in/out",OK_CHECK,OF_BODY,1,0);
    for(i=0;i<10;i++)(void)opt_add(ui,2,OPT_AUDIO+i,opt_audio_names[i],OK_AUDIO,OF_BODY,1,6);
    (void)opt_add(ui,2,OPT_CUSTOM_TITLE,L"Custom audio files",OK_TEXT,OF_HEADING,1,0);(void)opt_add(ui,2,OPT_CUSTOM_HELP,L"Choose a WAV file from your sound folder or a ZIP audio pack. civ64 copies the sound files into the GameData folder as CustomMusicSfx.zip and uses them from there.",OK_TEXT,OF_SMALL,1,0);
    (void)opt_add(ui,2,OPT_MUSIC_PATH,L"",OK_PATH,OF_MONO,1,0);(void)opt_add(ui,2,OPT_MUSIC_BROWSE,L"Choose file\x2026",OK_BUTTON,OF_BODY,1,0);(void)opt_add(ui,2,OPT_CUSTOM_FALLBACK,L"Missing tracks use Windows audio.",OK_TEXT,OF_SMALL,1,0);(void)opt_add(ui,2,OPT_CUSTOM_RESTART,L"New files take effect after restarting.",OK_TEXT,OF_SMALL,1,0);
    (void)opt_add(ui,2,OPT_CUSTOM_LIST,L"The 24 sound files a pack can replace",OK_DISCLOSE,OF_NAME,1,0);(void)opt_add(ui,2,OPT_CUSTOM_NAMES,L"",OK_TEXT,OF_MONO,1,0);
    (void)opt_add(ui,-1,OPT_FOOTER,L"Graphics changes apply immediately.",OK_TEXT,OF_BODY,0,0);(void)opt_add(ui,-1,OPT_RETRY,L"Retry save",OK_BUTTON,OF_BODY,0,0);(void)opt_add(ui,-1,IDOK,L"Done",OK_BUTTON,OF_NAME,0,0);opt_theme(ui);opt_page(ui,opt_tab_page(0));   /* MODERN-60: opens on the first tab, Display */
}
static INT_PTR CALLBACK options_proc(HWND dlg,UINT msg,WPARAM w,LPARAM l)
{
    OptionsUi *ui=(OptionsUi *)GetWindowLongPtrW(dlg,DWLP_USER);
    switch(msg){
    case WM_INITDIALOG:{MONITORINFO mi;int width,height,x,y;
        ui=(OptionsUi *)l;ui->dlg=dlg;(void)SetWindowLongPtrW(dlg,DWLP_USER,l);g_options=dlg;opt_create(ui);if(ui->failed){(void)EndDialog(dlg,-1);return TRUE;}
        app_icons_set(dlg);mi.cbSize=sizeof mi;
        if(GetMonitorInfoW(MonitorFromWindow(dlg,MONITOR_DEFAULTTONEAREST),&mi)){
            width=opt_px(ui,1040);height=opt_px(ui,1040);if(width>mi.rcWork.right-mi.rcWork.left-24)width=mi.rcWork.right-mi.rcWork.left-24;if(height>mi.rcWork.bottom-mi.rcWork.top-24)height=mi.rcWork.bottom-mi.rcWork.top-24;
            x=mi.rcWork.left+(mi.rcWork.right-mi.rcWork.left-width)/2;y=mi.rcWork.top+(mi.rcWork.bottom-mi.rcWork.top-height)/2;
            (void)SetWindowPos(dlg,NULL,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
        }
        opt_layout(ui);(void)SetFocus(opt_hwnd(ui,OPT_TAB));return FALSE;}
    case WM_SIZE:if(ui!=NULL)opt_layout(ui);return TRUE;
    case WM_GETMINMAXINFO:if(ui!=NULL){MINMAXINFO *mm=(MINMAXINFO *)l;mm->ptMinTrackSize.x=opt_px(ui,600);mm->ptMinTrackSize.y=opt_px(ui,400);}return TRUE;
    case WM_DPICHANGED:if(ui!=NULL){RECT *r=(RECT *)l;ui->dpi=(int)HIWORD(w);opt_fonts(ui);(void)SetWindowPos(dlg,NULL,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);opt_layout(ui);}return TRUE;
    case WM_COMMAND:if(ui!=NULL&&LOWORD(w)==OPT_FILTER){if(HIWORD(w)==CBN_SELCHANGE)opt_command(ui,OPT_FILTER);(void)InvalidateRect(opt_hwnd(ui,OPT_FILTER),NULL,FALSE);return TRUE;}   /* FILTER-65 */
        if(ui!=NULL&&LOWORD(w)==OPT_MODS_LIST){   /* CUSTOM-03: the list's highlight, a double click uses */
            if(HIWORD(w)==LBN_DBLCLK)opt_command(ui,OPT_MODS_USE);
            else if(HIWORD(w)==LBN_SELCHANGE){ui->mods_cursor=(int)SendMessageW(opt_hwnd(ui,OPT_MODS_LIST),LB_GETCURSEL,0,0);opt_refresh(ui);}
            return TRUE;}
        if(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL){(void)EndDialog(dlg,IDOK);return TRUE;}if(ui!=NULL&&HIWORD(w)==BN_CLICKED){opt_command(ui,LOWORD(w));return TRUE;}break;
    case WM_NOTIFY:if(ui!=NULL&&l!=0){NMHDR *hdr=(NMHDR *)l;if(hdr->idFrom==OPT_TAB&&hdr->code==TCN_SELCHANGE){opt_page(ui,opt_tab_page((int)SendMessageW(opt_hwnd(ui,OPT_TAB),TCM_GETCURSEL,0,0)));return TRUE;}
        if(hdr->code==TTN_GETDISPINFOW){NMTTDISPINFOW *tip=(NMTTDISPINFOW *)l;HWND target=(tip->uFlags&TTF_IDISHWND)?(HWND)hdr->idFrom:NULL;
            if(target==NULL)target=opt_hwnd(ui,(int)hdr->idFrom);
            (void)GetWindowTextW(target,ui->tooltip,32768);
            {int id=GetDlgCtrlID(target),source=id==OPT_MUSIC_PATH?3:id>=OPT_PATH&&id<OPT_PATH+OPT_FOLDERS?opt_folder_sources[id-OPT_PATH]:-1;
             const wchar_t *now=source>=0&&g_options_loaded!=NULL?g_options_loaded(source):NULL;   /* OPT-STATE-002 */
             if(now!=NULL&&now[0]&&g_options_state!=NULL&&(g_options_state(source)&HW_SOURCE_RESTART)&&lstrcmpiW(now,ui->tooltip)!=0){
                 wchar_t next[1024];(void)wcsncpy_s(next,1024,ui->tooltip,_TRUNCATE);
                 (void)swprintf_s(ui->tooltip,32768,L"After a restart: %s\nIn use now: %s",next,now);}}
            tip->lpszText=ui->tooltip;return TRUE;}}break;
    case WM_CTLCOLORDLG:if(ui!=NULL)return (INT_PTR)ui->background;break;
    case WM_MEASUREITEM:if(ui!=NULL&&l!=0&&((MEASUREITEMSTRUCT *)l)->CtlID==OPT_MODS_LIST){((MEASUREITEMSTRUCT *)l)->itemHeight=(UINT)opt_px(ui,OPT_MODS_ROW);return TRUE;}break;
    case WM_DRAWITEM:if(ui!=NULL&&l!=0&&((DRAWITEMSTRUCT *)l)->CtlID==OPT_MODS_LIST){opt_mods_draw(ui,(const DRAWITEMSTRUCT *)l);return TRUE;}
        if(ui!=NULL&&l!=0&&((DRAWITEMSTRUCT *)l)->CtlID==OPT_FILTER){opt_filter_item(ui,(const DRAWITEMSTRUCT *)l);return TRUE;}break;   /* FILTER-65 */
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORBTN:case WM_CTLCOLORLISTBOX:if(ui!=NULL){(void)SetTextColor((HDC)w,ui->fg);(void)SetBkColor((HDC)w,ui->panel);return (INT_PTR)ui->field;}break;
    case WM_PAINT:if(ui!=NULL){PAINTSTRUCT ps;RECT r;HDC dc=BeginPaint(dlg,&ps);(void)GetClientRect(dlg,&r);opt_fill(dc,&r,ui->bg);opt_line(dc,0,r.bottom-opt_px(ui,80),r.right,r.bottom-opt_px(ui,80),ui->edge,opt_px(ui,1));(void)EndPaint(dlg,&ps);return TRUE;}break;
    case WM_ERASEBKGND:return TRUE;
    case WM_MOUSEWHEEL:if(ui!=NULL){opt_scroll(ui,(short)HIWORD(w)>0?SB_LINEUP:SB_LINEDOWN,0);return TRUE;}break;
    case WM_THEMECHANGED:case WM_SYSCOLORCHANGE:case WM_SETTINGCHANGE:if(ui!=NULL)opt_theme(ui);return TRUE;
    case WM_CLOSE:(void)EndDialog(dlg,IDOK);return TRUE;
    case WM_DESTROY:g_options=NULL;break;
    case WM_NCDESTROY:if(ui!=NULL){int i;opt_icons_release(&ui->icons);for(i=0;i<OF_COUNT;i++)if(ui->fonts[i]!=NULL)(void)DeleteObject(ui->fonts[i]);if(ui->background!=NULL)(void)DeleteObject(ui->background);if(ui->field!=NULL)(void)DeleteObject(ui->field);}break;
    default:break;}
    return FALSE;
}
static void options_show(void)
{
    Tmpl t;OptionsUi ui;INITCOMMONCONTROLSEX cc={sizeof cc,ICC_TAB_CLASSES};INT_PTR result;
    DWORD style=DS_MODALFRAME|DS_SETFONT|DS_CENTER|WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_CLIPCHILDREN;
    if(g_quiet)return;if(g_options!=NULL){(void)SetForegroundWindow(g_options);return;}if(!InitCommonControlsEx(&cc))return;
    memset(&ui,0,sizeof ui);memset(&t,0,sizeof t);t_word(&t,LOWORD(style));t_word(&t,HIWORD(style));t_word(&t,0);t_word(&t,0);t_word(&t,0);t_word(&t,0);t_word(&t,0);t_word(&t,500);t_word(&t,480);t_word(&t,0);t_word(&t,0);t_str(&t,L"Civilization");t_word(&t,10);t_str(&t,L"Segoe UI");
    g_host_box++;hw_pause_begin();result=DialogBoxIndirectParamW(GetModuleHandleW(NULL),(LPCDLGTEMPLATEW)t.buf,g_hwnd,options_proc,(LPARAM)&ui);hw_pause_end();g_host_box--;
    if(result==-1)(void)hw_message_box(g_hwnd,L"The Settings window could not be created.",HOST_CAPTIONW,MB_OK|MB_ICONERROR);
}
