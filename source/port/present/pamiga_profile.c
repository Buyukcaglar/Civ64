#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "observe.h"
#include "pbuilt.h"
#include "pamiga_profile.h"
#include "pamiga_intro.h"
#include "pamiga_birth.h"
#include "pamiga_cursor.h"
#include "pamiga_briefing.h"
#include "pamiga_slots.h"
#include "input.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "pamiga_core.h"

static PamigaAssets *g_assets;
static PamigaIntro g_intro;
static PamigaBirth g_birth;
static PamigaSetup g_setup;
static PamigaPlay g_play;
static PamigaCity g_city;
static PamigaDialog g_dialog;
static PamigaProduction g_production;
static PamigaAerial g_aerial;
static PamigaPedia g_pedia;
static PamigaReports g_reports;
static PamigaSpace g_space;
static PamigaPalace g_palace;
static PamigaDiplomacy g_diplomacy;
static PamigaCanvas *g_diplomacy_canvas;
static PamigaEnding g_ending;
static PamigaWorld g_world;
static PamigaModal g_modal;
static PamigaCanvas *g_ending_canvas,*g_world_canvas,*g_modal_canvas,*g_slots_canvas;
static PamigaCanvas *g_report_canvas;
static PamigaCanvas g_brief;
static PamigaCanvas g_handoff;
static PamigaCanvas g_start_page;
static int g_start_valid,g_handoff_start,g_handoff_startup;
enum { OPEN_PAGES=8 };
static struct {PamigaCanvas page;uint32_t ra;uint16_t window,parent,tmpl;int used,modal,opened,startup;} g_open[OPEN_PAGES];
static int g_open_depth,g_handoff_open=-1;
#if CIV_OBSERVER
static int g_opening[OPEN_PAGES];
static int g_map_open;
#endif
static int g_handoff_valid,g_load_wait,g_brief_wait,g_return_wait,g_start_wait,g_return_finished;
static uint16_t g_handoff_parent,g_view_window,g_return_closing,g_start_window,g_start_closing;
static uint16_t g_list_window,g_list_parent;
static uint32_t g_load_source,g_load_view;
static PamigaMenu g_title;
static PamigaFlow g_flow;
#ifdef CIV_ATARI_ST
static char g_error[256] = "The Atari ST files have not been located.";
#else
static char g_error[256] = "The Amiga files have not been located.";
#endif
static int g_view, g_title_row, g_skip_intro, g_skip_birth, g_last_caret;
static int g_title_core_row,g_title_drawn_row,g_title_drawn;
static uint32_t g_draw_generation;
static uint64_t g_birth_start;
static int g_birth_started;
static PresentRect g_core_damage;
static int g_full;
static PamigaPointer g_pointer;
static PamigaCanvas *canvas(void);
static int startup_canvas(const PamigaCanvas *c);
static void advance(uint64_t now);
#if CIV_OBSERVER
static void drop_open(int i)
{
    int j;if(i<0||i>=OPEN_PAGES)return;
    for(j=0;j<g_open_depth&&j<OPEN_PAGES;j++)if(g_opening[j]==i)g_opening[j]=-1;
    pamiga_canvas_free(&g_open[i].page);memset(&g_open[i],0,sizeof g_open[i]);
    if(g_handoff_open==i)g_handoff_open=-1;
}
static int opening_template(uint32_t ra,int tmpl)
{
    /* Actual GR_DialogOpen callers used by the implemented native owners.
       A coincidentally equal template from another caller is not ownership. */
    switch(ra) {
    case 0x10100029u:return tmpl==129;
    case 0x10200045u:return tmpl==130;
    case 0x10981934u:return tmpl==130||tmpl==131;
    case 0x11080290u:return tmpl==143;
    case 0x11700656u:return tmpl==140;
    case 0x11602256u:return tmpl==142;
    case 0x12200102u:return tmpl==136||tmpl==145;
    case 0x10f00083u:return tmpl==137;
    case 0x10e003c7u:return tmpl==135;
    case 0x11c030c0u:return tmpl==141;
    case 0x11780041u:return tmpl==149;
    case 0x11702472u:return tmpl==146||tmpl==147;
    case 0x10180058u:case 0x103000f8u:case 0x1070004cu:
    case 0x10800137u:case 0x1080077cu:case 0x11380026u:
    case 0x115809b9u:case 0x118001d9u:case 0x1180154bu:
    case 0x11880036u:case 0x11b00a3bu:case 0x11b8150du:
    case 0x11d80097u:case 0x11d808b9u:case 0x11e00044u:return tmpl==148;
    default:return 0;
    }
}
static void begin_open(const ObsProbe *p)
{
    int level=g_open_depth++,i,tmpl=w16q_arg16(p,0);const PamigaCanvas *c=canvas();
    if(level>=OPEN_PAGES)return;
    g_opening[level]=-1;
    /* The first original movie window precedes CreateSequencePlayer. Its
       admitted native reset page is black; there is no prior game frame. */
    if(!c&&p->ra==0x11e00044u&&g_flow.scene==PAMIGA_CORE_BOOT&&g_intro.assets)c=&g_intro.canvas;
    if(!opening_template(p->ra,tmpl)||!c)return;
    for(i=0;i<OPEN_PAGES;i++)if(!g_open[i].used) {
        if(!pamiga_canvas_snapshot(&g_open[i].page,c))return;
        g_open[i].startup=startup_canvas(c);
        g_open[i].used=1;g_open[i].ra=p->ra;g_open[i].tmpl=(uint16_t)tmpl;g_open[i].parent=w16q_active();
        g_open[i].modal=tmpl==131||tmpl==135||tmpl==136||tmpl==145||tmpl==137||tmpl==141||tmpl==143||tmpl==146||tmpl==147||tmpl==149;
        g_opening[level]=i;return;
    }
}
static int active_open(void)
{
    uint16_t h;W16qWnd w;int i,any=0;
    for(i=0;i<OPEN_PAGES;i++)if(g_open[i].used&&g_open[i].window){any=1;break;}
    if(!any)return -1;h=w16q_active();
    if(!h||!w16q_wnd(h,&w)||!w.shown)return -1;
    for(i=0;i<OPEN_PAGES;i++)if(g_open[i].used&&g_open[i].window==h)return i;
    return -1;
}
static int opening_fence(const ObsProbe *p)
{
    if(p->phase==OBS_EXIT&&p->id==OBS_P_DrawUnitStackList&&p->ra==0x11c032a4u)return 1;
    /* Note135 is hidden during TextBoxSetup and only shown later. Its actual
       body draw completes immediately before the real OK/input loop. A failed
       native note must yield there instead of retaining an inert parent. */
    if(p->phase==OBS_EXIT&&p->id==OBS_P_TextBoxDrawAndClose&&p->ra==0x10e00655u) {
        OBS_AT_EXIT(OBS_P_TextBoxDrawAndClose);
        int i=active_open();return i>=0&&g_open[i].tmpl==135&&g_open[i].ra==0x10e003c7u;
    }
    if(p->phase==OBS_EXIT&&p->id==OBS_P_TextBoxSetup) {
        int i=active_open();return i>=0&&g_open[i].tmpl==135;
    }
    if(p->phase==OBS_ENTER) {
        if(p->id==OBS_P_IsKeyPending&&p->ra==0x12200aa5u)return 1;
        if(p->id==OBS_P_RunModalDialogLoop&&p->ra==0x11701c27u)return 1;
        if(p->id==OBS_P_RunPediaModalLoop)return 1;
        if(p->id==OBS_P_WaitForKeyOrClick)return 1;
    }
    if(p->phase!=OBS_EXIT||p->id!=OBS_P_CopyPortToWindow)return 0;
    {int ok=0;uint16_t h=w16q_rd16((vptr_t)w16q_arg32(p,2),&ok);
     if(!ok||h!=w16q_active())return 0;}
    switch(p->ra) {
    case 0x1030571au:case 0x10700dc2u:
    case 0x101803beu:case 0x101809a2u:case 0x10180cfau:case 0x10181e0au:case 0x10182122u:case 0x1018163eu:
    case 0x11880bcdu:case 0x1080055au:
    case 0x11b010feu:case 0x11b816dcu:
    case 0x10b010dcu:case 0x11380608u:case 0x11d802f4u:case 0x11d80946u:
    case 0x11800514u:case 0x11800f71u:case 0x11801361u:case 0x11801cb8u:case 0x11801764u:return 1;
    default:return 0;
    }
}
static void finish_open(int i,uint64_t now)
{
    advance(now);
    if(i>=0&&i<OPEN_PAGES&&g_open[i].used){drop_open(i);advance(now);}
}
static void hide_list(const ObsEvent *e)
{
    W16qWnd w;int i;const PamigaCanvas *c;
    if(e->type!=OBS_WND_HIDE||!g_list_window||g_view!=PAMIGA_VIEW_MODAL||
       w16q_active()!=g_list_window||!w16q_wnd(e->hwnd,&w)||w.parent!=g_list_window||
       w.id!=103||strcmp(w.cls,"LISTBOX")||active_open()>=0)return;
    c=canvas();if(!c)return;
    for(i=0;i<OPEN_PAGES;i++)if(!g_open[i].used) {
        if(!pamiga_canvas_snapshot(&g_open[i].page,c))return;
        g_open[i].used=g_open[i].opened=g_open[i].modal=1;g_open[i].tmpl=131;
        g_open[i].window=g_list_window;g_open[i].parent=g_list_parent;g_open[i].ra=0x10981934u;return;
    }
}
#endif
static void save_startup(void)
{
    /* Only an admitted startup page can replace this history. Generic modal
       captures and early/failed owner draws must never turn it into blank art. */
    if((g_view>=PAMIGA_VIEW_INTRO&&g_view<=PAMIGA_VIEW_SETUP)||g_view==PAMIGA_VIEW_BRIEFING) {
        const PamigaCanvas *c=canvas();
        if(c&&pamiga_canvas_snapshot(&g_start_page,c))g_start_valid=1;
    }
    g_start_wait=g_start_valid;
}
static void save_handoff(const PamigaCanvas *parent,uint16_t window)
{
    if(parent!=&g_handoff) {
        int startup=startup_canvas(parent);
        g_handoff_valid=parent&&pamiga_canvas_snapshot(&g_handoff,parent);
        g_handoff_startup=g_handoff_valid&&startup;
    }
    g_handoff_parent=g_handoff_valid?window:0;g_return_wait=g_return_finished=0;g_return_closing=0;
}
#if CIV_OBSERVER
static int return_view(int view)
{
    return view>=PAMIGA_VIEW_CITY&&view<=PAMIGA_VIEW_MODAL;
}
#endif
static int captures_parent(unsigned id)
{
    switch(id) {
    case OBS_P_GR_DialogOpen:case OBS_P_ShowTextDialog:case OBS_P_MenuZ:
    case OBS_P_PromptCityName:case OBS_P_RunTextEntryDialog:case OBS_P_ShowTextNoteDialog:
    case OBS_P_CustomizeWorldDialog:case OBS_P_CompleteResearch:case OBS_P_AskCivilizationQuizQuestion:
    case OBS_P_ShowUnitStackDialog:case OBS_P_ChooseCityProduction:
    case OBS_P_ShowCivilopediaSection:case OBS_P_ShowCivilopediaEntry:
    case OBS_P_ShowScienceReport:case OBS_P_ShowMilitaryReport:case OBS_P_ShowTradeReport:
    case OBS_P_ShowAttitudeAdvisor:case OBS_P_ShowCityStatus:case OBS_P_ShowIntelligenceAdvisor:
    case OBS_P_ShowCivDossier:case OBS_P_ShowNestedCivDossier:
    case OBS_P_ShowWondersOfTheWorld:case OBS_P_ShowTopFiveCities:case OBS_P_ShowCivilizationScore:
    case OBS_P_ShowWorldMap:case OBS_P_ShowDemographicsReport:case OBS_P_ShowHistorianReport:
    case OBS_P_ShowPowerGraph:case OBS_P_ShowHallOfFame:case OBS_P_ShowCivilizationRatingRanking:
    case OBS_P_RequestLeaderAudience:case OBS_P_ShowNewspaper:case OBS_P_RunReplayMenu:
    case OBS_P_ShowAboutBox:case OBS_P_ShowSpaceshipArrival:case OBS_P_ShowCivilizationDestroyed:case OBS_P_ShowConquerorEnding:
        return 1;
    default:return 0;
    }
}

void pamiga_close(void)
{
    int i;for(i=0;i<OPEN_PAGES;i++){pamiga_canvas_free(&g_open[i].page);memset(&g_open[i],0,sizeof g_open[i]);}
    g_open_depth=0;g_handoff_open=-1;
    g_report_canvas=NULL;
    g_diplomacy_canvas=NULL;
    g_ending_canvas=g_world_canvas=g_modal_canvas=g_slots_canvas=NULL;
    pamiga_intro_free(&g_intro); pamiga_birth_free(&g_birth); pamiga_setup_free(&g_setup);
    pamiga_play_free(&g_play);
    pamiga_city_free(&g_city);
    pamiga_dialog_free(&g_dialog);
    pamiga_production_free(&g_production);
    pamiga_aerial_free(&g_aerial);
    pamiga_pedia_free(&g_pedia);
    pamiga_reports_free(&g_reports);
    pamiga_space_free(&g_space);
    pamiga_palace_free(&g_palace);
    pamiga_diplomacy_free(&g_diplomacy);
    pamiga_ending_free(&g_ending);pamiga_world_free(&g_world);pamiga_modal_free(&g_modal);pamiga_slots_free();
    pamiga_canvas_free(&g_brief);
    pamiga_canvas_free(&g_handoff);g_handoff_valid=g_load_wait=g_brief_wait=g_return_wait=g_start_wait=g_return_finished=0;
    pamiga_canvas_free(&g_start_page);g_start_valid=g_handoff_start=g_handoff_startup=0;
#if CIV_OBSERVER
    g_map_open=0;
#endif
    g_start_window=g_start_closing=0;
    g_list_window=g_list_parent=0;
#ifdef CIV_ATARI_ST
    patari_assets_activate(NULL);
#endif
    pamiga_assets_close(g_assets); g_assets = NULL;
}
int pamiga_open(PamigaRead read, void *context)
{
    const uint8_t *title;
    const char *stage;
    uint32_t length;
    pamiga_close();
    if ((pbuilt_editions() & PBUILT_DOS) == 0u) {
        (void)snprintf(g_error, sizeof g_error, "This copy of civ64 was built without the DOS edition, which these "
                       "graphics need too.");
        return 0;
    }
    g_assets = pamiga_assets_open(read, context, g_error, sizeof g_error);
    if (g_assets == NULL) return 0;
#ifdef CIV_ATARI_ST
    patari_assets_activate(g_assets);
#endif
    title = pamiga_assets_string(g_assets, 113, 0x27c2, &length);
    stage = "intro";
    if (!pamiga_intro_init(&g_intro, g_assets)) goto failed;
    stage = "Birth images and palettes";
    if (!pamiga_birth_init(&g_birth, g_assets)) goto failed;
    stage = "setup";
    if (!pamiga_setup_init(&g_setup, g_assets)) goto failed;
    stage = "main map";
    if (!pamiga_play_init(&g_play, g_assets)) goto failed;
    stage = "city screen";
    if (!pamiga_city_init(&g_city, g_assets)) goto failed;
    stage = "common dialogs";
    if (!pamiga_dialog_init(&g_dialog, g_assets)) goto failed;
    stage = "production menu";
    if (!pamiga_production_init(&g_production, g_assets)) goto failed;
    stage = "aerial city view";
    if (!pamiga_aerial_init(&g_aerial, g_assets)) goto failed;
    stage = "Civilopedia";
    if (!pamiga_pedia_init(&g_pedia, g_assets)) goto failed;
    stage = "advisor reports";
    if (!pamiga_reports_init(&g_reports, g_assets)) goto failed;
    stage = "spaceship screen";
    if (!pamiga_space_init(&g_space, g_assets)) goto failed;
    stage = "palace screen";
    if (!pamiga_palace_init(&g_palace, g_assets)) goto failed;
    stage = "diplomatic audiences";
    if (!pamiga_diplomacy_init(&g_diplomacy, g_assets)) goto failed;
    stage="endings and newspaper";
    if(!pamiga_ending_init(&g_ending,g_assets))goto failed;
    stage="World reports";
    if(!pamiga_world_init(&g_world,g_assets))goto failed;
    stage="remaining dialogs";
    if(!pamiga_modal_init(&g_modal,g_assets))goto failed;
    stage="save and load menus";
    if(!pamiga_slots_init(g_assets))goto failed;
    stage = "briefing canvas";
    if (!pamiga_canvas_init(&g_brief, 320, 200)) goto failed;
    stage = "title menu";
    if (!pamiga_menu_build(&g_title, pamiga_assets_font(g_assets, 1), title, length, 100, 140)) goto failed;
    g_error[0] = 0; return 1;
failed:
#ifdef CIV_ATARI_ST
    (void)snprintf(g_error, sizeof g_error, "Cannot initialize the Atari ST %s. Scene resources may be incomplete or memory unavailable.", stage);
#else
    (void)snprintf(g_error, sizeof g_error, "Cannot initialize the Amiga %s. Scene resources may be incomplete or memory unavailable.", stage);
#endif
    pamiga_close(); return 0;
}
const char *pamiga_message(void) { return g_error; }
#ifdef CIV_ATARI_ST
const char *patari_warning(void){return g_assets?patari_assets_warning(g_assets):"";}
#endif
static int available(const char **reason)
{
    if (reason != NULL) *reason = g_error;
    return g_assets != NULL;
}
static void reset(void)
{
    int i;for(i=0;i<OPEN_PAGES;i++){pamiga_canvas_free(&g_open[i].page);memset(&g_open[i],0,sizeof g_open[i]);}
    g_open_depth=0;g_handoff_open=-1;
    pamiga_flow_reset(&g_flow); pamiga_input_reset();
    pamiga_play_reset(); g_play.valid = 0;g_play.camera_valid=g_play.zoom_pending=0;g_play.zoom=0;
    g_play.active_unit=-1;
    pamiga_canvas_free(&g_play.menu_base);
    pamiga_city_reset();g_city.generation=0;
    pamiga_dialog_reset();g_dialog.generation=0;
    pamiga_production_reset();g_production.generation=0;
    pamiga_aerial_reset();
    pamiga_pedia_reset();
    pamiga_reports_reset();
    pamiga_space_reset();
    pamiga_palace_reset();
    pamiga_diplomacy_reset();g_diplomacy_canvas=NULL;
    pamiga_ending_reset();pamiga_world_reset();pamiga_modal_reset();pamiga_slots_reset();
    g_ending_canvas=g_world_canvas=g_modal_canvas=g_slots_canvas=NULL;
    g_report_canvas=NULL;
    pamiga_pointer_reset(&g_pointer);
    pamiga_intro_reset(&g_intro); pamiga_birth_reset(&g_birth);
    g_view = PAMIGA_VIEW_CORE; g_title_row = 0; g_skip_intro = g_skip_birth = 0;
    g_handoff_valid=g_load_wait=g_brief_wait=g_return_wait=g_start_wait=g_return_finished=0;
    g_start_valid=g_handoff_start=g_handoff_startup=0;
#if CIV_OBSERVER
    g_map_open=0;
#endif
    g_handoff_parent=g_view_window=g_return_closing=g_start_window=g_start_closing=0;
    g_list_window=g_list_parent=0;
    g_load_source=g_load_view=0;
    g_title_core_row = -2;
    g_title_drawn = 0; g_title_drawn_row = -2;
    g_last_caret = -1; g_draw_generation = 0; g_birth_start = 0; g_birth_started = 0;
    memset(&g_core_damage, 0, sizeof g_core_damage); g_full = 1;
}
static void enter_play(int previous_scene)
{
    if(previous_scene!=PAMIGA_CORE_PLAY&&g_flow.scene==PAMIGA_CORE_PLAY) {
        /* New/load/setup and briefing can finish without a profile reset.
           A reused unit number must receive its first visibility check again. */
        g_play.valid=0;g_play.camera_valid=0;g_play.zoom_pending=0;g_play.active_unit=-1;
    }
}
static void event(const ObsEvent *e)
{
    int previous_scene=g_flow.scene;
    ObsEvent timed=*e;timed.t_us=pamiga_animation_time(e->t_us);e=&timed;
#if CIV_OBSERVER
    if(e->type==OBS_WND_CREATE) {
        int i;for(i=0;i<OPEN_PAGES;i++)if(g_open[i].used) {
            if(g_open[i].window==e->hwnd)drop_open(i);
            else if(g_open[i].parent==e->hwnd)g_open[i].parent=0;
        }
        if(e->hwnd==g_handoff_parent)g_handoff_parent=0;
        if(e->hwnd==g_return_closing)g_return_closing=0;
        if(e->hwnd==g_start_window)g_start_window=0;
        if(e->hwnd==g_start_closing)g_start_closing=0;
        if(e->hwnd==g_list_window)g_list_window=0;
        if(e->hwnd==g_list_parent)g_list_parent=0;
    }
    if(e->type==OBS_DLG_CREATE) {
        if(g_open_depth>0&&g_open_depth<=OPEN_PAGES) {
            int i=g_opening[g_open_depth-1];
            if(i>=0&&g_open[i].used&&g_open[i].tmpl==e->u.create.tmpl&&!g_open[i].window) {
                g_open[i].window=e->hwnd;
                if(g_open[i].tmpl==131){g_list_window=e->hwnd;g_list_parent=g_open[i].parent;}
            }
        }
        if(e->u.create.tmpl==151) {
            save_startup();
            if(canvas())save_handoff(canvas(),w16q_active());
            g_start_window=e->hwnd;
        } else if((e->u.create.tmpl==144&&(g_flow.scene==PAMIGA_CORE_BIRTH||g_flow.scene==PAMIGA_CORE_SETUP))||
                  (e->u.create.tmpl==139&&(g_flow.text_active||g_flow.scene==PAMIGA_CORE_INTRO||g_flow.scene==PAMIGA_CORE_TITLE))) {
            save_startup();g_start_window=e->hwnd;
        }
    }
    if(e->type==OBS_WND_HIDE||e->type==OBS_WND_DESTROY) {
        if(((g_view>=PAMIGA_VIEW_INTRO&&g_view<=PAMIGA_VIEW_SETUP)||g_view==PAMIGA_VIEW_BRIEFING)&&
           (e->hwnd==g_start_window||e->hwnd==g_flow.movie_window||e->hwnd==g_flow.edit_window||
            e->hwnd==g_flow.menu_dialog||e->hwnd==g_flow.brief_window)) {
            save_startup();if(e->hwnd!=g_flow.edit_window)g_start_closing=e->hwnd;
        }
        if(g_view==PAMIGA_VIEW_BRIEFING&&e->hwnd==g_flow.brief_window&&!g_brief_wait) {
            save_handoff(canvas(),0);g_brief_wait=g_handoff_valid;
        } else if(return_view(g_view)&&e->hwnd==g_view_window&&g_handoff_valid) {
            g_return_wait=1;g_return_finished=0;g_return_closing=e->hwnd;
        }
    }
    if(e->type==OBS_WND_DESTROY&&e->hwnd==g_start_window)g_start_window=0;
    hide_list(e);
    if(e->type==OBS_WND_DESTROY) {
        int i;for(i=0;i<OPEN_PAGES;i++)if(g_open[i].used&&g_open[i].window==e->hwnd) {
            if(g_view==PAMIGA_VIEW_HANDOFF&&g_handoff_open==i) {
                save_handoff(&g_open[i].page,g_open[i].parent);
                g_return_wait=1;g_return_finished=0;g_return_closing=e->hwnd;
            }
            drop_open(i);
        }
        if(e->hwnd==g_list_window)g_list_window=0;
        if(e->hwnd==g_list_parent)g_list_parent=0;
    }
#endif
    pamiga_flow_event(&g_flow,e);pamiga_play_event(e);pamiga_city_event(e);pamiga_dialog_event(e);
    pamiga_production_event(e);
    pamiga_aerial_event(e);
    pamiga_pedia_event(e);
    pamiga_reports_event(e);
    pamiga_space_event(e);
    pamiga_palace_event(e);
    pamiga_diplomacy_event(e);
    pamiga_ending_event(&g_ending,e);pamiga_world_event(e);pamiga_modal_event(e);
    enter_play(previous_scene);
#if CIV_OBSERVER
    if(e->type==OBS_FOCUS&&!e->hwnd) {
        int i=active_open();
        if(i>=0&&g_open[i].opened&&(g_open[i].tmpl==130||g_open[i].tmpl==131||g_open[i].tmpl==137)) {
            uint16_t child;W16qWnd w;int visits=0,found=0;
            const char *cls=g_open[i].tmpl==137?"EDIT":"LISTBOX";
            /* GRopen flags61 showed/activated this dialog and gave it focus.
               RunListBox's unconditional SetFocus(list) emits focus0 only
               after its LISTBOX creation failed. RunTextEntry likewise sets
               focus to EDIT103 after the initial text. A valid hidden list or
               edit exists here, so focus is not an early-ready fence. */
            for(child=w16q_wnd_first(g_open[i].window);child&&visits++<128;child=w16q_wnd_next(child))
                if(w16q_wnd(child,&w)&&w.id==103&&!strcmp(w.cls,cls)){found=1;break;}
            if(!found&&!child){drop_open(i);advance(e->t_us);}
        }
        if(g_flow.text_active&&!g_flow.edit_window&&g_start_window&&w16q_active()==g_start_window) {
            /* Setup's dynamic EDIT450 may fail CreateWindow12201818. Its
               following SetFocus12201824 then targets0, not a future edit. */
            g_start_wait=0;g_start_closing=0;advance(e->t_us);
        }
    }
    if(e->type==OBS_WND_SHOW||e->type==OBS_WND_ACTIVATE) {
        int i=active_open();
        /* Customize's hidden GRopen returns before loading custom artwork;
           its explicit ShowWindow110802C9 then shows/activates the real page. */
        if(i>=0&&g_open[i].opened&&g_open[i].tmpl==143&&g_open[i].ra==0x11080290u&&
           e->hwnd==g_open[i].window)finish_open(i,e->t_us);
    }
    if(e->type==OBS_WND_SHOW||(e->type==OBS_EDIT&&e->u.edit.what==OBS_EDIT_SEL)) {
        int i=active_open();W16qWnd child;
        if(i>=0&&w16q_wnd(e->hwnd,&child)&&child.parent==g_open[i].window&&child.id==103&&
           (((g_open[i].tmpl==130||g_open[i].tmpl==131)&&e->type==OBS_WND_SHOW&&!strcmp(child.cls,"LISTBOX"))||
            (g_open[i].tmpl==137&&e->type==OBS_EDIT&&!strcmp(child.cls,"EDIT"))))finish_open(i,e->t_us);
    }
#endif
}
static void probe(const ObsProbe *p)
{
    int previous_scene=g_flow.scene;
    int load=p->id==OBS_P_LoadGameFromFileDialog&&p->ra==0x11e00807u;
    int city_open=0,city_nested=0,start_boundary=0;
#if CIV_OBSERVER
    int start_enter=0;
#endif
    ObsProbe timed=*p;timed.t_us=pamiga_animation_time(p->t_us);p=&timed;
#if CIV_OBSERVER
    if(p->id==OBS_P_WdwMapOpen&&p->ra==0x10080210u) {
        if(p->phase==OBS_ENTER)g_map_open++;
        else {OBS_AT_EXIT(OBS_P_WdwMapOpen);if(g_map_open>0)g_map_open--;}
    }
    city_nested=p->id==OBS_P_ProcessCity&&p->phase==OBS_ENTER&&g_view==PAMIGA_VIEW_CITY;
    city_open=p->id==OBS_P_ProcessCity&&p->phase==OBS_ENTER&&(w16q_arg16(p,1)==1||city_nested);
    start_boundary=(p->phase==OBS_ENTER&&p->id==OBS_P_RunNewGameSetup&&p->ra==0x11e0020au)||
        (p->phase==OBS_ENTER&&p->id==OBS_P_DestroySequencePlayer&&p->ra==0x11e001e8u)||
        (p->phase==OBS_EXIT&&((p->id==OBS_P_MenuZ&&(p->ra==0x10e80528u||p->ra==0x11e00729u))||
         (p->id==OBS_P_RunTextInputDialog&&p->ra==0x10e8056fu)));
    start_enter=p->phase==OBS_ENTER&&((p->id==OBS_P_MenuZ&&(p->ra==0x10e80528u||p->ra==0x11e00729u))||
         (p->id==OBS_P_RunTextInputDialog&&p->ra==0x10e8056fu));
#endif
    /* Synchronous menu commands can open a child before the next display
       tick. Resolve the actual current owner before any snapshot is taken. */
    if(p->phase==OBS_ENTER&&(captures_parent(p->id)||load||city_open)) {
        advance(p->t_us);
#if CIV_OBSERVER
        save_handoff(canvas(),w16q_active());
#endif
    }
    if(city_nested)g_return_wait=g_handoff_valid;
#if CIV_OBSERVER
    if(p->id==OBS_P_GR_DialogOpen) {
        if(p->phase==OBS_ENTER)begin_open(p);
        else if(g_open_depth>0) {
            int level=--g_open_depth;
            if(level<OPEN_PAGES){int i=g_opening[level];if(i>=0&&g_open[i].used){
                if(!g_open[i].window)drop_open(i);else g_open[i].opened=1;
            }g_opening[level]=-1;}
        }
    }
#endif
    if(start_boundary) {
        save_startup();
#if CIV_OBSERVER
        if(canvas())save_handoff(canvas(),w16q_active());
#endif
    }
#if CIV_OBSERVER
    if(start_enter) {
        int ok=0;uint16_t h=w16q_rd16((vptr_t)w16q_arg32(p,0),&ok);
        save_startup();if(ok&&h)g_start_window=h;
    }
#endif
#if CIV_OBSERVER
    if(p->phase==OBS_EXIT&&p->id==OBS_P_WaitForKeyOrClick&&p->ra==0x10e81256u&&g_view==PAMIGA_VIEW_BRIEFING) {
        save_handoff(canvas(),0);g_brief_wait=g_handoff_valid;
    } else if(p->phase==OBS_EXIT&&p->id!=OBS_P_GR_DialogOpen&&captures_parent(p->id)&&
              return_view(g_view)&&g_handoff_valid&&g_view_window==w16q_active()) {
        g_return_wait=g_return_finished=1;g_return_closing=g_view_window;
    }
#endif
    if(load&&p->phase==OBS_ENTER) {
        g_load_wait=1;g_brief_wait=g_start_wait=0;
        g_load_source=pmap_src_current()->gen;g_load_view=pmap_view_current()->gen;
    }
    const PamigaCanvas *diplomacy_background=canvas();
    const PamigaCanvas *background=canvas();
    pamiga_birth_probe(&g_birth,p);
    /* Audience requests may recenter the map after entry. Capture that current
     * native view before the actual question opens, including dossier returns. */
    if(p->id==OBS_P_ShowTextDialog&&p->phase==OBS_ENTER&&p->ra==0x116021efu)
        diplomacy_background=g_flow.scene==PAMIGA_CORE_PLAY&&pamiga_play_draw(&g_play,p->t_us)?&g_play.canvas:NULL;
    /* A menu command can enter naming before the next presentation tick.
       Refresh its actual parent instead of capturing the closed popup. */
    if(p->id==OBS_P_PromptCityName&&p->phase==OBS_ENTER&&g_flow.scene==PAMIGA_CORE_PLAY) {
        if(pamiga_city_draw_current(&g_city,p->t_us))background=&g_city.canvas;
        else if(pamiga_play_draw(&g_play,p->t_us))background=&g_play.canvas;
    }
    pamiga_dialog_probe(&g_dialog,p,background);
    pamiga_production_probe(&g_production,p,background);
    pamiga_aerial_probe(&g_aerial,p);
    pamiga_pedia_probe(&g_pedia,p,background);
    pamiga_reports_probe(&g_reports,p,background);
    pamiga_space_probe(&g_space,p);
    pamiga_palace_probe(&g_palace,p);
    pamiga_diplomacy_probe(&g_diplomacy,p,diplomacy_background);
    pamiga_ending_probe(&g_ending,p,background);pamiga_world_probe(&g_world,p,background);
    pamiga_modal_probe(&g_modal,p,background);pamiga_slots_probe(p);
    pamiga_flow_probe(&g_flow,p);pamiga_play_probe(p);pamiga_city_probe(p);
#if CIV_OBSERVER
    if(load&&p->phase==OBS_EXIT&&(int16_t)w16q_ret_ax()==-1)g_load_wait=0;
#endif
    enter_play(previous_scene);
#if CIV_OBSERVER
    if(active_open()>=0&&opening_fence(p)) {
        int i=active_open();
        /* The existing owner receives this complete-draw/input-ready probe
           first. A failed owner then yields its finished core representation. */
        finish_open(i,p->t_us);
    }
#endif
}
static void core(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb, PresentRect r)
{
    (void)screen; (void)w; (void)h; (void)rgb;
    present_rect_union(&g_core_damage, &r);
}
static PamigaCanvas *scene_canvas(int view)
{
    if (view == PAMIGA_VIEW_INTRO || view == PAMIGA_VIEW_TITLE) return &g_intro.canvas;
    if (view == PAMIGA_VIEW_BIRTH) return &g_birth.canvas;
    if (view == PAMIGA_VIEW_SETUP) return &g_setup.canvas;
    if (view == PAMIGA_VIEW_PLAY) return &g_play.canvas;
    if (view == PAMIGA_VIEW_CITY) return &g_city.canvas;
    if (view == PAMIGA_VIEW_DIALOG) return &g_dialog.canvas;
    if (view == PAMIGA_VIEW_PRODUCTION) return &g_production.canvas;
    if (view == PAMIGA_VIEW_AERIAL) return &g_aerial.canvas;
    if (view == PAMIGA_VIEW_PEDIA) return &g_pedia.canvas;
    if (view == PAMIGA_VIEW_REPORT) return g_report_canvas;
    if (view == PAMIGA_VIEW_SPACE) return &g_space.canvas;
    if (view == PAMIGA_VIEW_PALACE) return &g_palace.canvas;
    if (view == PAMIGA_VIEW_DIPLOMACY) return g_diplomacy_canvas;
    if (view == PAMIGA_VIEW_ENDING) return g_ending_canvas;
    if (view == PAMIGA_VIEW_WORLD) return g_world_canvas;
    if (view == PAMIGA_VIEW_MODAL) return g_modal_canvas;
    if (view == PAMIGA_VIEW_SLOTS) return g_slots_canvas;
    if (view == PAMIGA_VIEW_BRIEFING) return &g_brief;
    if (view == PAMIGA_VIEW_HANDOFF) return g_handoff_open>=0?&g_open[g_handoff_open].page:
                                          g_handoff_start?(g_start_valid?&g_start_page:NULL):
                                          (g_handoff_valid?&g_handoff:NULL);
    return NULL;
}
static PamigaCanvas *canvas_for(int view)
{
    PamigaCanvas *c=scene_canvas(view);
    /* Stamp the originating page before it is captured. Overlay copies keep
       this policy even after the core has entered PLAY; full-page painters
       clear it when a native successor replaces the startup background. */
    if(c&&((view>=PAMIGA_VIEW_INTRO&&view<=PAMIGA_VIEW_SETUP)||
           view==PAMIGA_VIEW_BRIEFING||view==PAMIGA_VIEW_HANDOFF))
        c->startup_frame=startup_canvas(c);
    return c;
}
static PamigaCanvas *canvas(void){return canvas_for(g_view);}
static int startup_canvas(const PamigaCanvas *c)
{
    int i;if(!c)return 0;
    if(c==&g_intro.canvas||c==&g_birth.canvas||c==&g_setup.canvas||c==&g_brief)return 1;
    if(c==&g_start_page)return g_start_valid;
    if(c==&g_handoff)return g_handoff_valid&&g_handoff_startup;
    for(i=0;i<OPEN_PAGES;i++)if(c==&g_open[i].page)return g_open[i].used&&g_open[i].startup;
    return c->startup_frame;
}
int pamiga_startup_frame(void){return startup_canvas(canvas());}
static int map_handoff_window(void)
{
#if CIV_OBSERVER
    W16qWnd w;int ok=0;uint16_t h=w16q_active(),map=w16q_rd16((vptr_t)PA_g_mapWindowPort,&ok);
    if(h&&w16q_wnd(h,&w)&&w.shown) {
        /* CoreWinMain constructs map, overview and status in sequence. The
           two owned children can become active before their port is stored. */
        if(ok&&map&&w.parent==map&&(!strcmp(w.cls,"WdwSmMap")||!strcmp(w.cls,"WdwStatus")))return 1;
        /* The first map likewise activates inside CreateWindow, before the
           caller publishes g_mapWindowPort.hwnd. Scope to that constructor. */
        if(g_map_open&&!w.parent&&!strcmp(w.cls,"CIV"))return 1;
    }
    /* DGROUP g_mapWindowPort.hwnd; map publication can follow its creation.
       An unrelated active window must retain its own core/modal fallback. */
    return !h||(g_flow.movie_window&&h==g_flow.movie_window)||
           (g_start_closing&&h==g_start_closing&&(!w16q_wnd(h,&w)||!w.shown))||
           (g_brief_wait&&g_flow.brief_window&&h==g_flow.brief_window&&w16q_wnd(h,&w))||
           (ok&&map&&h==map&&w16q_wnd(map,&w)&&w.shown&&!strcmp(w.cls,"CIV"));
#else
    return 0;
#endif
}
static int return_handoff_window(void)
{
#if CIV_OBSERVER
    uint16_t h=w16q_active();W16qWnd w;
    return !h||(g_handoff_parent&&h==g_handoff_parent&&w16q_wnd(h,&w)&&w.shown)||
        (g_return_closing&&h==g_return_closing&&(!w16q_wnd(h,&w)||g_return_finished||!w.shown));
#else
    return 0;
#endif
}
static int startup_handoff_window(void)
{
#if CIV_OBSERVER
    uint16_t h=w16q_active();W16qWnd w;
    return !h||(g_start_closing&&h==g_start_closing&&(!w16q_wnd(h,&w)||!w.shown))||
           ((h==g_flow.movie_window||h==g_flow.menu_dialog||h==g_flow.brief_window||h==g_start_window)&&
                 w16q_wnd(h,&w));
#else
    return 0;
#endif
}
static int startup_scene(void)
{
    return g_flow.scene==PAMIGA_CORE_INTRO||g_flow.scene==PAMIGA_CORE_TITLE||
           g_flow.scene==PAMIGA_CORE_BIRTH||g_flow.scene==PAMIGA_CORE_SETUP||
           g_flow.scene==PAMIGA_CORE_BRIEFING||g_flow.scene==PAMIGA_CORE_BRANCH;
}
static uint16_t startup_owner(void)
{
#if CIV_OBSERVER
    uint16_t h=w16q_active();W16qWnd w;
    if(!h||!startup_scene()||!w16q_wnd(h,&w))return 0;
    if(h==g_start_window||h==g_flow.movie_window||h==g_flow.brief_window)return h;
    if((g_flow.menu_kind==PAMIGA_MENU_TITLE||g_flow.menu_kind==PAMIGA_MENU_SETUP)&&h==g_flow.menu_dialog)return h;
    if(g_flow.text_active&&g_flow.edit_window&&w16q_wnd(g_flow.edit_window,&w)&&w.parent==h)return h;
#endif
    return 0;
}
static int load_map_fresh(void)
{
    return !g_load_wait||(pmap_src_current()->gen!=g_load_source&&pmap_view_current()->gen!=g_load_view);
}
static int handoff_needed(void)
{
    if(g_handoff_valid&&((g_load_wait&&(g_flow.scene==PAMIGA_CORE_BRANCH||g_flow.scene==PAMIGA_CORE_PLAY))||
       (g_brief_wait&&(g_flow.scene==PAMIGA_CORE_PLAY||g_flow.scene==PAMIGA_CORE_BRIEFING)))
        &&map_handoff_window())return 1;
    if(g_handoff_valid&&g_return_wait&&g_flow.scene==PAMIGA_CORE_PLAY&&return_handoff_window())return 1;
    return g_start_wait&&g_start_valid&&startup_scene()&&
           startup_handoff_window();
}
int pamiga_input_local(int view,const HostEvent *event,HostEvent *local)
{
    PamigaCanvas *c;int press;
    if(!event||!local)return 0;*local=*event;
    press=event->type==HOST_EV_LBUTTONDOWN||event->type==HOST_EV_RBUTTONDOWN;
    if(!press&&event->type!=HOST_EV_MOUSEMOVE&&event->type!=HOST_EV_LBUTTONUP&&event->type!=HOST_EV_RBUTTONUP)return 1;
    if(view!=g_view||event->frame!=PI_FRAME_AMIGA){
        if(press)return 0;
        local->frame=0;local->ch=PI_CH_CAPTURE_LOST;return 1;
    }
    c=canvas_for(view);if(!c)return !press;
    if(!pamiga_canvas_point(c,&local->x,&local->y)&&press) {
        /* Tracked menus and native WaitForIt notes accept outside presses,
           including the expanded map beyond their 320x200 native page. */
        return view==PAMIGA_VIEW_MODAL&&(pamiga_modal_popup_ready()||pamiga_modal_note_ready());
    }
    return 1;
}
static void advance(uint64_t now)
{
    int next = PAMIGA_VIEW_CORE, caret = 0, birth_ready,handoff_hold=0,open_hold=0;
    const PamigaCanvas *previous_canvas=canvas();
    now=pamiga_animation_time(now);
    if (g_assets == NULL) return;
    g_handoff_start=0;
    if(g_load_wait&&g_view==PAMIGA_VIEW_SLOTS&&!pamiga_slots_live())
        save_handoff(canvas(),g_flow.movie_window);
    if (g_flow.scene == PAMIGA_CORE_INTRO || g_flow.scene == PAMIGA_CORE_TITLE) {
        uint64_t ticks = now >= g_flow.intro_start_us ? (now - g_flow.intro_start_us) / 20000u : 0;
        if (g_skip_intro || g_flow.intro_skipped) pamiga_intro_finish(&g_intro);
        else pamiga_intro_advance(&g_intro, ticks);
        next = g_intro.finished ? PAMIGA_VIEW_TITLE : PAMIGA_VIEW_INTRO;
        if(next==PAMIGA_VIEW_TITLE&&g_start_wait&&!g_flow.menu_active)next=PAMIGA_VIEW_CORE;
        if (next == PAMIGA_VIEW_TITLE) {
            if (g_flow.menu_ready && g_flow.menu_kind == PAMIGA_MENU_TITLE && g_title_core_row != g_flow.menu_selection) {
                g_title_row = g_flow.menu_selection < 5 ? g_flow.menu_selection : -1;
                g_title_core_row = g_flow.menu_selection;
            }
            if(!g_title_drawn||g_title_drawn_row!=g_title_row) {
                pamiga_menu_draw(&g_intro.canvas, &g_title, g_title_row);
                g_title_drawn=1;g_title_drawn_row=g_title_row;
            }
        }
    } else if (g_flow.scene == PAMIGA_CORE_BIRTH || g_flow.scene == PAMIGA_CORE_SETUP) {
        if (!g_birth_started || g_birth_start != g_flow.birth_start_us) {
            g_birth_started = 1; g_birth_start = g_flow.birth_start_us;
            g_skip_birth = 0;
        }
        birth_ready=pamiga_birth_advance(&g_birth, now >= g_birth_start ? (now - g_birth_start) / 20000u : 0,
                             g_flow.world_done);
        if (birth_ready && !g_skip_birth && !g_flow.birth_skipped && !g_birth.finished) next = PAMIGA_VIEW_BIRTH;
        else if (birth_ready && g_flow.scene == PAMIGA_CORE_BIRTH) next = PAMIGA_VIEW_BIRTH;
        else if ((g_flow.menu_ready && g_flow.menu_kind == PAMIGA_MENU_SETUP) || (g_flow.text_active&&g_flow.text_ready)) {
            PamigaSetupView view = g_flow.setup;
            int setup_ready=1;
            caret = view.caret_visible && ((now - g_flow.edit_time_us) / 80000u) % 2u == 0u;
            view.caret_visible = caret;
            if (g_view != PAMIGA_VIEW_SETUP || g_draw_generation != g_flow.generation || caret != g_last_caret) {
                setup_ready=pamiga_setup_draw(&g_setup, &view);
                if(setup_ready){g_draw_generation = g_flow.generation; g_last_caret = caret;}
                else {g_start_wait=0;g_start_closing=0;}
            }
            if(setup_ready)next = PAMIGA_VIEW_SETUP;
        }
    } else if (g_flow.scene == PAMIGA_CORE_BRIEFING && g_flow.brief_window && g_flow.brief_ready&&!g_brief_wait) {
        if (g_view == PAMIGA_VIEW_BRIEFING || pamiga_briefing_draw(&g_brief, g_assets)) next = PAMIGA_VIEW_BRIEFING;
        else {g_start_wait=0;g_start_closing=0;}
    } else if (g_flow.scene == PAMIGA_CORE_PLAY && pamiga_city_draw_current(&g_city, now)) {
        next = PAMIGA_VIEW_CITY;
    } else if (g_flow.scene == PAMIGA_CORE_PLAY && load_map_fresh()&&pamiga_play_draw(&g_play, now)) {
        next = PAMIGA_VIEW_PLAY;g_load_wait=g_brief_wait=0;
    }
    if(next==PAMIGA_VIEW_CORE&&handoff_needed()) {
        /* The recorded parent is presentation-only and inert. Actual native
           owners, generic dialogs and unsupported core menus still win below. */
        next=PAMIGA_VIEW_HANDOFF;handoff_hold=1;
        g_handoff_start=g_start_wait&&g_start_valid&&startup_scene()&&startup_handoff_window()&&
                        !(g_load_wait||g_brief_wait);
    }
    if (g_flow.menu_active && g_flow.menu_kind == PAMIGA_MENU_OTHER) next = PAMIGA_VIEW_CORE;
    {int base_view=next;
    g_ending_canvas=pamiga_ending_canvas(&g_ending,now);
    if(g_ending_canvas)next=PAMIGA_VIEW_ENDING;
    pamiga_world_advance(&g_world,now);
    g_world_canvas=pamiga_world_canvas(&g_world);
    if(g_world_canvas)next=PAMIGA_VIEW_WORLD;
    if (pamiga_space_draw(&g_space,now)) next = PAMIGA_VIEW_SPACE;
    pamiga_palace_advance(&g_palace,now);
    if (pamiga_palace_ready()) next = PAMIGA_VIEW_PALACE;
    g_diplomacy_canvas=pamiga_diplomacy_canvas(&g_diplomacy);
    if (g_diplomacy_canvas) next = PAMIGA_VIEW_DIPLOMACY;
    if (pamiga_dialog_draw(&g_dialog)) next = PAMIGA_VIEW_DIALOG;
    if (pamiga_production_draw(&g_production)) next = PAMIGA_VIEW_PRODUCTION;
    if (pamiga_aerial_draw(&g_aerial,now)) next = PAMIGA_VIEW_AERIAL;
    /* Resolve the current owner before capturing a tracked menu. The previous
       g_view may still be MODAL when a popup closes and reopens synchronously. */
    pamiga_reports_advance(&g_reports,now);
    g_report_canvas=pamiga_reports_canvas(&g_reports);
    if (g_report_canvas) next = PAMIGA_VIEW_REPORT;
    pamiga_pedia_advance(&g_pedia,now);
    if (pamiga_pedia_ready(&g_pedia)) next = PAMIGA_VIEW_PEDIA;
    if(g_ending_canvas&&pamiga_ending_foreground())next=PAMIGA_VIEW_ENDING;
    /* Native startup ownership starts before its MenuZ controls/edit/brief
       become ready. Never publish a generic rendering of that same HWND in
       the intervening handoff; unrelated child dialogs still draw normally. */
    g_modal.scene_window=startup_owner();
#if CIV_OBSERVER
    {int i=active_open();g_handoff_open=-1;
     if(i>=0) {
        if((next>=PAMIGA_VIEW_CITY&&next<=PAMIGA_VIEW_WORLD)||
           (g_open[i].ra==0x11e00044u&&g_open[i].window==g_flow.movie_window&&
            (next==PAMIGA_VIEW_INTRO||next==PAMIGA_VIEW_TITLE)))drop_open(i);
        else {
            next=PAMIGA_VIEW_HANDOFF;g_handoff_open=i;handoff_hold=open_hold=1;
            if(!g_open[i].modal||!g_open[i].opened)g_modal.scene_window=g_open[i].window;
        }
     }}
#endif
    g_modal.map_popup_owned=next==PAMIGA_VIEW_PLAY&&g_play.popup.active;
    g_modal.popup_parent=canvas_for(next);
#if CIV_OBSERVER
    {W16qMenu tracked;if(w16q_menu_state(&tracked)&&tracked.hwnd==pmap_view_current()->hwnd&&g_play.menu_base.pixels)
        g_modal.popup_parent=&g_play.menu_base;}
#endif
    g_modal_canvas=pamiga_modal_draw(&g_modal)?pamiga_modal_canvas(&g_modal):NULL;
    /* Tracking a menu does not change its parent HWND. It must remain above
       every native owner which is still valid for that same window. Generic
       forms remain below the specialized owner, as before. */
    if(g_modal_canvas&&(next==base_view||pamiga_modal_popup_ready()||open_hold)) {
        next=PAMIGA_VIEW_MODAL;
#if CIV_OBSERVER
        if(open_hold&&g_handoff_open>=0)drop_open(g_handoff_open);
#endif
    }
#if CIV_OBSERVER
    {W16qMenu tracked;
     if(w16q_menu_state(&tracked)&&!pamiga_modal_popup_ready()&&
        !(next==PAMIGA_VIEW_PLAY&&g_play.valid&&g_play.popup.active&&tracked.depth==1&&tracked.hwnd==pmap_view_current()->hwnd))
         next=PAMIGA_VIEW_CORE;}
#endif
    }
    /* The host's existing synchronous chooser owns these inputs. Only its
     * admitted cached native page is selected here; no file I/O during draw. */
    g_slots_canvas=pamiga_slots_live()?pamiga_slots_canvas():NULL;
    if(g_slots_canvas)next=PAMIGA_VIEW_SLOTS;
#if CIV_OBSERVER
    if (next != PAMIGA_VIEW_CORE && next != PAMIGA_VIEW_PLAY && next != PAMIGA_VIEW_CITY &&
        next != PAMIGA_VIEW_DIALOG && next != PAMIGA_VIEW_PRODUCTION && next != PAMIGA_VIEW_AERIAL && next != PAMIGA_VIEW_PEDIA && next != PAMIGA_VIEW_REPORT && next != PAMIGA_VIEW_SPACE && next != PAMIGA_VIEW_PALACE && next != PAMIGA_VIEW_DIPLOMACY&&next!=PAMIGA_VIEW_ENDING&&next!=PAMIGA_VIEW_WORLD&&next!=PAMIGA_VIEW_MODAL&&next!=PAMIGA_VIEW_SLOTS) {
        uint16_t active = w16q_active(), edit_parent = 0;
        W16qWnd edit;
        if (g_flow.edit_window != 0 && w16q_wnd(g_flow.edit_window, &edit)) edit_parent = edit.parent;
        /* An unrepresented modal must remain visible and operable in its core
           layout, never hidden behind a native scene with unrelated hit areas. */
        if (!handoff_hold&&active != 0 && active != g_flow.movie_window && active != g_flow.menu_dialog &&
            active != g_flow.brief_window && active != edit_parent)
            next = PAMIGA_VIEW_CORE;
    }
#else
    (void)handoff_hold;
#endif
    if(next!=PAMIGA_VIEW_CORE&&next!=PAMIGA_VIEW_HANDOFF) {
        g_return_wait=g_return_finished=0;g_return_closing=0;
        if(next==PAMIGA_VIEW_INTRO||next==PAMIGA_VIEW_BIRTH||next==PAMIGA_VIEW_SETUP||next==PAMIGA_VIEW_BRIEFING||next==PAMIGA_VIEW_PLAY||
           (next==PAMIGA_VIEW_TITLE&&g_flow.menu_active)){g_start_wait=0;g_start_closing=0;}
    }
#if CIV_OBSERVER
    g_view_window=next!=PAMIGA_VIEW_CORE&&next!=PAMIGA_VIEW_HANDOFF?w16q_active():0;
#endif
    if (next != g_view) { g_view = next; g_full = 1; }
    if(canvas()!=previous_canvas)g_full=1;
    if (canvas() != NULL) {
        int selector = 7;
#if CIV_OBSERVER
        W16qCursor current;
        if (g_view == PAMIGA_VIEW_PLAY && w16q_cursor(&current) && current.id == 133) selector = 2;
#endif
        (void)pamiga_pointer_update(&g_pointer, g_assets, canvas()->rgb, selector,
                                    g_view == PAMIGA_VIEW_INTRO || g_view == PAMIGA_VIEW_BIRTH ||
                                    (g_view == PAMIGA_VIEW_PEDIA && pamiga_pedia_pointer_hidden()) ||
                                    (g_view == PAMIGA_VIEW_PALACE && pamiga_palace_pointer_hidden()) ||
                                    (g_view == PAMIGA_VIEW_WORLD && pamiga_world_pointer_hidden()) ||
                                    (g_view == PAMIGA_VIEW_MODAL && pamiga_modal_pointer_hidden()) ||
                                    (g_view == PAMIGA_VIEW_ENDING && pamiga_ending_pointer_hidden()) ||
                                    (g_view == PAMIGA_VIEW_AERIAL && pamiga_aerial_pointer_hidden()) ||
                                    g_view == PAMIGA_VIEW_REPORT ||
                                    (g_view == PAMIGA_VIEW_PLAY && pamiga_play_pointer_hidden()) ||
                                    (g_view == PAMIGA_VIEW_CITY && pamiga_city_pointer_hidden()));
    }
}
static int shows_core(void) { return 0; }
static const PresentFrame *peek(void)
{
    PamigaCanvas *c = canvas();
    return c != NULL ? pamiga_canvas_peek(c) : pwin_frame();
}
static const PresentFrame *frame(PresentRect *damage)
{
    PamigaCanvas *c = canvas();
    const PresentFrame *f;
    if (c != NULL) f = pamiga_canvas_frame(c, damage);
    else { f = pwin_frame(); *damage = g_core_damage; memset(&g_core_damage, 0, sizeof g_core_damage); }
    if (g_full) { damage->l = damage->t = 0; damage->r = f->w; damage->b = f->h; g_full = 0; }
    return f;
}
static int cursor(PresentCursor *out, int *changed)
{
    *changed = 0;
    if (canvas() != NULL) return pamiga_pointer_take(&g_pointer, out, changed);
    return 0;
}
static int indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb[768])
{
    PamigaCanvas *c = canvas();
    if (c == NULL) return 0;
    return pamiga_canvas_indexed(c,px,w,h,rgb);
}
static uint8_t input_frame(void) { return g_view == PAMIGA_VIEW_CORE ? PI_FRAME_WINDOWS : PI_FRAME_AMIGA; }
const PresentProfile pamiga_profile = {
#ifdef CIV_ATARI_ST
    "atarist", available, reset, event, probe, core, advance, shows_core, frame, peek,
#else
    "amiga", available, reset, event, probe, core, advance, shows_core, frame, peek,
#endif
    cursor, indexed, input_frame, NULL, pamiga_in_play
};
const PamigaFlow *pamiga_flow(void) { return &g_flow; }
int pamiga_view(void) { return g_view; }
int pamiga_in_play(void) { return g_flow.scene==PAMIGA_CORE_PLAY; }
/* MODERN-47 (pamiga_profile.h): the shown page of the views from the city to the slots; a tracked menu's page none */
int pamiga_page_rect(PresentRect *r)
{
    PamigaCanvas *c;
    if(!r||g_view<PAMIGA_VIEW_CITY||g_view>PAMIGA_VIEW_SLOTS)return 0;
    if(g_view==PAMIGA_VIEW_MODAL&&pamiga_modal_popup_ready())return 0;
    c=canvas();
    if(!c||!c->pixels||c->width<1||c->height<1)return 0;
    if(!c->backdrop){r->l=0;r->t=0;r->r=c->width;r->b=c->height;return 1;}
    r->l=c->origin_x;r->t=c->origin_y;r->r=c->origin_x+c->width;r->b=c->origin_y+c->height;
    return 2;                          /* (the frame's clip is the caller's) */
}
/* MODERN-56 (pamiga_profile.h): the play page's minimap (rows 8..57) and status panel (rows 58..199) of its first 80
 * columns (pamiga_play.c's sidebar), clipped to the page */
int pamiga_tool_rects(PresentRect tf[2])
{
    PamigaCanvas *c;
    memset(tf,0,2*sizeof tf[0]);
    if(g_view!=PAMIGA_VIEW_PLAY||!g_play.valid)return 0;
    c=canvas();
    if(!c||!c->pixels||c->width<80||c->height<58)return 0;
    tf[0].l=0;tf[0].t=8;tf[0].r=80;tf[0].b=58;
    tf[1].l=0;tf[1].t=58;tf[1].r=80;tf[1].b=c->height<200?c->height:200;
    return tf[1].b>tf[1].t?2:1;
}
int pamiga_handoff_active(void){return g_view==PAMIGA_VIEW_HANDOFF;}
const PamigaMenu *pamiga_menu(void)
{
    if (g_view == PAMIGA_VIEW_TITLE) return &g_title;
    if (g_view == PAMIGA_VIEW_SETUP && g_setup.menu_active) return &g_setup.menu;
    return NULL;
}
void pamiga_select(int row)
{
    if (g_view == PAMIGA_VIEW_TITLE) g_title_row = row;
    else if (g_view == PAMIGA_VIEW_SETUP) { g_flow.setup.selection = row; g_flow.generation++; }
}
int pamiga_selected(void) { return g_view == PAMIGA_VIEW_TITLE ? g_title_row : g_flow.setup.selection; }
void pamiga_skip(void)
{
    if (g_view == PAMIGA_VIEW_INTRO) g_skip_intro = 1;
    else if (g_view == PAMIGA_VIEW_BIRTH) g_skip_birth = 1;
}
int pamiga_birth_complete(void) { return g_birth.finished || g_skip_birth; }
PamigaPlay *pamiga_play(void) { return &g_play; }
PamigaCity *pamiga_city(void) { return &g_city; }
PamigaDialog *pamiga_dialog(void) { return &g_dialog; }
PamigaProduction *pamiga_production(void) { return &g_production; }
PamigaPedia *pamiga_pedia(void) { return &g_pedia; }
PamigaReports *pamiga_reports(void) { return &g_reports; }
PamigaSpace *pamiga_space(void) { return &g_space; }
PamigaPalace *pamiga_palace(void) { return &g_palace; }
PamigaDiplomacy *pamiga_diplomacy(void) { return &g_diplomacy; }
PamigaEnding *pamiga_ending(void) { return &g_ending; }
PamigaWorld *pamiga_world(void) { return &g_world; }
PamigaModal *pamiga_modal(void) { return &g_modal; }
