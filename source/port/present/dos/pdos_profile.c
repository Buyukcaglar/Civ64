/*
 * pdos_profile.c - the DOS graphics profile (profile.h; extension prompt 5.2 O6, 5.5, D-2; DESIGN.md
 * 12.5, 12.7; claude/port/docs/verify/ext-d1-draft-A.md 8.1, 8.4, RV1-18; ext-d1-draft-B.md 2.1).
 *
 * Registered when the DOS asset store is open (pdos_assets_status() == PDOS_OK; E.4.2), for the whole
 * run.  From D4a on the profile presents its own frames: the N frame (320 x 200, page 0 of the N
 * machine) and the A frame (the Windows layout: the core frame, with element surfaces composed over it
 * once the A renderers of D5..D7 set them), chosen by pdos_compose_kind (draft B 6.3).  It never shows
 * the core frame itself (shows_core_frame 0): it is shown through the presentation tick, which
 * exercises the tick, switching and the 7.4 determinism.  The callbacks run in draft B 2.1's order;
 * area C's sequencer (pdos_seq_*, D4b2b1; draft C C.3, C.11) is called where 2.1 places it, and its
 * timelines draw the intro on the N machine; pdos_reskin's R elements (extension D5b) are called at
 * 2.1's step 4 and with the scene renderers' probes; the setup pages (pdos_scn_setup, extension D5c: drawn by
 * the sequencer's calls) keep their shadow owner's dialog windows from the observer's events before the shadow
 * engine sees them; extension D6b: the logical replay (pdos_replay: its entry reads just before the shadow engine,
 * its frames closed just after the engine's exit draws, both inside 2.1's step 4 at an entry and step 2 at an
 * exit) and the shapes by provenance (pdos_prov: 2.1's entry step 5 and exit step 4); extension D6e: the play
 * screen's A elements (pdos_aplay, B 2's `pdos_play.c`: the small map, the Status window, the play palette's return)
 * at 2.1's step 4 of on_event, entry step 6, exit step 3 and every core present (extension DBL: and every tick, the
 * blink's own clock, pdos_ublink.h); the calls of the later renderers
 * (the other pdos_scn_*) are not yet there and are marked where they will go.
 *
 * The profile reads the emulation through w16q_* inside the observer's guard (O3, O4), writes only
 * presentation memory and draws no random number (P0).  frame(), peek(), cursor() and indexed() only
 * compose what on_event, on_probe, on_core_present and advance drew (7.4).  Portable C (prompt 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_aplay.h"                       /* extension D6e */
#include "pdos_assets.h"
#include "pdos_clock.h"                       /* OPT-GFX-EGA-07: the run's frame period */
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_cursor.h"
#include "pdos_ega.h"                         /* OPT-GFX-EGA-04: the program's driver */
#include "pdos_fontmap.h"
#include "pdos_fx.h"                          /* extension D7a: the return to the map */
#include "pdos_inst.h"                        /* MODERN-52: this instance, the one shown */
#include "pdos_obs44.h"                       /* MODERN-44: update_wover's serial */
#include "pdos_p98st.h"                       /* OPT-GFX-PC98-04: BASE.PIC's palette */
#include "pdos_pal.h"
#include "pdos_prov.h"
#include "pdos_rdlg.h"                      /* extension D7f */
#include "pdos_replay.h"
#include "pdos_reskin.h"
#include "pdos_scene.h"
#include "pdos_scn_city.h"                    /* extension D7d */
#include "pdos_scn_leader.h"                  /* extension D7k */
#include "pdos_scn_news.h"                    /* extension D7i */
#include "pdos_scn_report.h"                  /* extension D7a */
#include "pdos_scn_palace.h"                  /* extension D7j */
#include "pdos_scn_pedia.h"                   /* extension D7h */
#include "pdos_scn_space.h"                   /* extension D7l */
#include "pdos_scn_cityview.h"                /* extension D7e */
#include "pdos_scn_setup.h"
#include "pdos_scn_slots.h"                   /* extension SL */
#include "pdos_scn_init.h"
#include "pdos_seq.h"
#include "pdos_shadow.h"
#include "pdos_shapes98.h"                    /* OPT-GFX-PC98-04: the PC-98 map sprites */
#include "pdos_ui.h"
#include "present.h"
#include "pmap.h"
#include "w16_obs.h"

static int g_cur_reported;            /* the pointer's last reported state (cursor callback) */
static uint32_t g_cur_gen;
static int g_handoff_on;
#if CIV_OBSERVER
static int g_handoff_armed,g_handoff_epoch,g_handoff_to_play;
static unsigned g_handoff_fresh;
static uint32_t g_handoff_view;
static uint16_t g_handoff_closed;
#endif

int pdos_profile_handoff(void){return g_handoff_on;}

/* OPT-GFX-EGA-07: the driver (pdos_common.h).  MODERN-52: instance 0's is set by civ64 (VGA while the other two
 * instances are in use), instance 1 is the EGA driver's and instance 2 the PC-98's for the whole run (pdos_inst.h) */
static int g_ega_driver = PDOS_INSTANCE == 1;
static int g_p98_driver = PDOS_INSTANCE == 2;   /* OPT-GFX-PC98-03: the PC-98 driver (pdos_common.h) */

void pdos_profile_set_ega(int on)
{
#if PDOS_INSTANCE == 0
    g_ega_driver = on != 0;
#else
    (void)on;                                    /* MODERN-52: the instance's own driver */
#endif
}

int pdos_profile_ega(void)
{
    return g_ega_driver;
}

void pdos_profile_set_p98(int on)
{
#if PDOS_INSTANCE == 0
    g_p98_driver = on != 0;
#else
    (void)on;
#endif
}

/* MODERN-52: the EGA and PC-98 instances cut their own shape sets from the shared store (pdos_assets.c opens
 * instance 0's); both draw with the EGA set (pdos_shape: the PC-98's sprites over it) */
static void instance_shapes(void)
{
#if PDOS_INSTANCE != 0
    const PdosPic *src[PDOS_SRC_COUNT];
    uint16_t main_colour[8], second_colour[8];
    uint32_t bad = 0u;
    if (pdos_shapes_store_ega() == NULL && pdos_assets_shape_args(src, main_colour, second_colour) == 0 &&
        pdos_shapes_open_ega(src, main_colour, second_colour, &bad) != PDOS_D_OK) {
        pdos_diag_note(PDOS_DIAG_TABLE);
    }
#endif
}

int pdos_profile_p98(void)
{
    return g_p98_driver;
}

static int dos_available(const char **reason)
{
    if (pdos_assets_status() == PDOS_OK) {
        return 1;
    }
    if (reason != NULL) {
        *reason = pdos_assets_message();
    }
    return 0;
}

#if CIV_OBSERVER
/* the topmost N row with a bound window becomes the N scene window (7.2); extension D5a (S4): only a window
 * of a logical-layer template (7.2's table; "else the topmost visible window of the logical-layer
 * templates"), the only windows with a logical shadow to attach to page 0 (pdos_shadow.h).  So dialog 139
 * (the title menu, row 2) over dialog 148 (row 25) leaves 148 the N window, as D4a's binding did. */
static void update_n_window(void)
{
    int level;
    uint16_t hwnd = 0u;
    for (level = pdos_scene_depth() - 1; level >= 0; level--) {
        const PdosSceneRow *r = pdos_scene_at(level);
        if (r->cls == PDOS_N && pdos_scene_hwnd_at(level) != 0u && pdos_shadow_logical_template(r->dlg)) {
            hwnd = pdos_scene_hwnd_at(level);
            break;
        }
    }
    pdos_shadow_set_n_window(hwnd);
}

static int rect_hit(const W16Rect *a, const W16Rect *b)
{
    return a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b;
}

/* extension D5a (P1, D4a second review): the top-level ancestor of a window (itself when top-level), 0 when
 * a window of the chain is unknown; the chain is bounded */
static uint16_t top_level_of(uint16_t h)
{
    uint16_t desk = w16q_desktop();
    int depth;
    for (depth = 0; depth < 32 && h != 0u; depth++) {
        W16qWnd w;
        if (!w16q_wnd(h, &w)) {
            return 0u;
        }
        if (w.parent == 0u || w.parent == desk) {
            return h;
        }
        h = w.parent;
    }
    return 0u;
}

/* 6.4, the generic fallback: the visible top-level windows above the N scene window's top-level ancestor
 * (D5a, P1; the window itself when it is top-level, as every WI 4.2 dialog is) that intersect its client and
 * are not R elements: windows bound to R rows of the scene stack, and (extension D5b, Choice B4) the windows
 * pdos_reskin shows as R elements, such as a #MsgBox */
/* MODERN-44 (audit F5): the scene stack's serial (pdos_scene_serial: bumped by every push, pop, bind, ready change and
 * reset) at a computation whose top non-R row was not a ready N row (so 0 windows over it, whatever the windows) and
 * which set wover 0.  While the serial and pdos_compose_wover are unchanged the computation would set 0 again, which
 * changes nothing (pdos_compose_set_wover: its ensure ran, no diagnosis for 0); the verify mode computes and
 * compares */
static int g_wq_valid;
static uint32_t g_wq_serial;

static void update_wover(void)
{
    const PdosSceneRow *top;
    int n = 0;
    int skip = PDOS_OBS44 && g_wq_valid && g_wq_serial == pdos_scene_serial() && pdos_compose_wover() == 0;
    if (skip && !present_verify_on) {
        return;
    }
    top = pdos_scene_top_non_r();
    g_wq_valid = !(top != NULL && top->cls == PDOS_N && pdos_scene_is_ready(top->row));
    g_wq_serial = pdos_scene_serial();
    if (skip) {
        obs_verify_note(OBS_VFY_WOVER, !g_wq_valid);
    }
    if (top != NULL && top->cls == PDOS_N && pdos_scene_is_ready(top->row)) {
        uint16_t scene = 0u;
        int level;
        for (level = pdos_scene_depth() - 1; level >= 0; level--) {
            if (pdos_scene_at(level) == top) {
                scene = pdos_scene_hwnd_at(level);
                break;
            }
        }
        if (scene != 0u) {
            W16qWnd sw;
            uint16_t anc = top_level_of(scene);          /* D5a (P1) */
            /* extension D5f: a hidden scene window (the title dialog at its creation, dialog 143 at its close) has
               nothing over it */
            if (anc != 0u && w16q_wnd(scene, &sw) && sw.shown) {
                uint16_t h = w16q_wnd_first(w16q_desktop());
                while (h != 0u && h != anc) {
                    W16qWnd w;
                    if (w16q_wnd(h, &w) && w.shown && rect_hit(&w.wr, &sw.cr)) {
                        int is_r = pdos_reskin_is_elem(h);  /* D5b: an R element (B4: a #MsgBox) */
                        for (level = 0; level < pdos_scene_depth(); level++) {
                            is_r |= pdos_scene_at(level)->cls == PDOS_R && pdos_scene_hwnd_at(level) == h;
                        }
                        if (!is_r) {
                            n++;
                        }
                    }
                    h = w16q_wnd_next(h);
                }
            }
        }
    }
    pdos_compose_set_wover(n);
}

static int handoff_site(const ObsProbe *p,uint16_t id,uint32_t ra)
{
    int s;
    if(p->id!=id)return 0;
    s=obs_callsite(OBS_PROBES[id].addr,ra);
    return s>=0?p->site==s:p->ra==ra;
}

static void handoff_epoch(void)
{
    g_handoff_epoch=1;g_handoff_fresh=0;g_handoff_view=pmap_view_current()->gen;
}

/* The native page is kept only over the known game transition. A real R/W
   owner or an unrepresented shown top-level window always retains priority. */
static int handoff_window(uint16_t h)
{
    W16qWnd w;int i,ok=1;uint16_t map=w16q_rd16((vptr_t)0x12b00004u,&ok);
    if(!h)return 1;
    if(h==g_handoff_closed&&(!w16q_wnd(h,&w)||!w.shown))return 1;
    if(ok&&h==map&&w16q_wnd(h,&w)&&w.shown&&strcmp(w.cls,"CIV")==0)return 1;
    for(i=0;i<pdos_scene_depth();i++)
        if(pdos_scene_at(i)->cls==PDOS_N&&pdos_scene_hwnd_at(i)==h)return 1;
    return 0;
}

static int handoff_foreign(void)
{
    uint16_t h;int visits=0;W16qWnd w;
    if(!handoff_window(w16q_active()))return 1;
    for(h=w16q_wnd_first(w16q_desktop());h&&visits++<128;h=w16q_wnd_next(h)) {
        if(!w16q_wnd(h,&w)||!w.shown)continue;
        if(strcmp(w.cls,"WdwSmMap")==0||strcmp(w.cls,"WdwStatus")==0)continue;
        if(!handoff_window(h))return 1;
    }
    return 0;
}

static int handoff_map_ready(void)
{
    static const uint32_t ports[2]={0x12b0001cu,0x12b00034u};
    const PmapView *v=pmap_view_current();W16qWnd w;unsigned expected=0;int i,ok=1;
    uint16_t map=w16q_rd16((vptr_t)0x12b00004u,&ok);
    if(!ok||!map||!w16q_wnd(map,&w)||!w.shown||strcmp(w.cls,"CIV")!=0||
       v->hwnd!=map||!v->gen||(g_handoff_epoch&&v->gen==g_handoff_view))return 0;
    for(i=0;i<2;i++) {
        uint16_t h=w16q_rd16((vptr_t)ports[i],&ok);
        if(!ok)return 0;
        if(h&&w16q_wnd(h,&w)&&w.shown&&(w.style&0x20000000u)==0)expected|=1u<<i;
    }
    return (!g_handoff_epoch||(g_handoff_fresh&expected)==expected)&&pdos_aplay_ready(expected);
}

/* Dialog151's row is pushed before GR_DialogOpen returns its HWND. Its DOS
 * briefing is drawn only at that return. During the intervening core paints,
 * retain the already drawn setup page instead of exposing the Windows dialog.
 * This is composition admission only: row27 stays genuinely not ready. */
static int handoff_init_opening(const PdosCore *c,const PdosSceneRow *top)
{
    int i;
    if(!c||c->scene!=PDOS_CS_SETUP||!pdos_setup_shown()||!top||top->cls!=PDOS_N||
       top->row!=27u||pdos_scene_is_ready(27u)||pdos_compose_wover()||handoff_foreign())return 0;
    for(i=pdos_scene_depth()-2;i>=0;i--)
        if(pdos_scene_at(i)->cls==PDOS_N&&pdos_scene_is_ready(pdos_scene_at(i)->row))return 1;
    return 0;
}

/* The first core movie dialog is shown before CreateSequencePlayer starts the
 * DOS intro clock. Retain its initial admitted black N page over those paints,
 * only inside the known RunIntro/movie opening; never over a foreign modal. */
static int handoff_boot_opening(const PdosCore *c,const PdosSceneRow *top)
{
    int i;
    if(!c||c->scene!=PDOS_CS_BOOT||!top||top->cls!=PDOS_N||
       (top->row!=1u&&top->row!=25u)||pdos_scene_is_ready(top->row)||
       (!pdos_seq_movie_opening()&&!c->movie_wnd)||pdos_compose_wover()||handoff_foreign())return 0;
    for(i=0;i<pdos_scene_depth();i++)if(pdos_scene_at(i)->cls==PDOS_N&&pdos_scene_at(i)->row==1u)return 1;
    return 0;
}

static void handoff_update(void)
{
    const PdosCore *c=pdos_seq_core();const PdosSceneRow *top=pdos_scene_top();
    g_handoff_on=0;
    if(g_handoff_armed) {
        if(c->scene==PDOS_CS_TITLE||c->scene==PDOS_CS_INTRO||c->scene==PDOS_CS_BIRTH||
           (c->scene==PDOS_CS_SETUP&&!g_handoff_to_play)) {
            g_handoff_armed=0;
        } else if(c->scene==PDOS_CS_PLAY&&handoff_map_ready()) {
            g_handoff_armed=g_handoff_epoch=0;
        } else if((!top||(top->cls!=PDOS_R&&top->cls!=PDOS_W))&&
                  !pdos_scene_wants_n()&&!pdos_compose_wover()&&!handoff_foreign()) {
            g_handoff_on=1;
        }
    }
    if(handoff_init_opening(c,top)||handoff_boot_opening(c,top))g_handoff_on=1;
    pdos_compose_set_handoff_n(g_handoff_on);
}

static void handoff_probe_before(const ObsProbe *p)
{
    if(p->phase==OBS_ENTER&&p->id==OBS_P_RunNewGameSetup) {
        handoff_epoch();g_handoff_armed=g_handoff_to_play=0;
    }
    if(handoff_site(p,OBS_P_LoadGameFromFileDialog,0x11e00807u)) {
        if(p->phase==OBS_ENTER) {
            g_handoff_armed=pdos_compose_kind()==PDOS_FRAME_N;g_handoff_to_play=0;handoff_epoch();
        } else if(p->phase==OBS_EXIT) {
            if(w16q_ret_ax()==0xffffu)g_handoff_armed=g_handoff_epoch=g_handoff_to_play=0;
            else {g_handoff_armed=g_handoff_to_play=1;handoff_epoch();}
        }
    }
    /* The core awaiting the player's input ends the game transition. The fresh view may never come
       (pmap_inview.c take_initial_view is one-shot, and a covered World Map or Status never draws);
       DOS input must not stay suspended over the player's first move. */
    if(p->phase==OBS_ENTER&&(p->id==OBS_P_BlinkActiveUnitUntilInput||p->id==OBS_P_WaitForKeyOrClick)&&
       g_handoff_armed&&pdos_seq_core()->scene==PDOS_CS_PLAY)
        g_handoff_armed=g_handoff_epoch=0;
    if(p->phase==OBS_EXIT) {
        if(p->id==OBS_P_DrawSmTiles)g_handoff_fresh|=1u;
        if(p->id==OBS_P_DrawStatusCivPanels||p->id==OBS_P_DrawUnitInfoPanel)g_handoff_fresh|=2u;
    }
}

static void handoff_event_before(const ObsEvent *e)
{
    int i;
    if(e->type!=OBS_WND_DESTROY)return;
    for(i=pdos_scene_depth()-1;i>=0;i--) {
        const PdosSceneRow *r=pdos_scene_at(i);
        if(r->cls==PDOS_N&&pdos_scene_hwnd_at(i)==e->hwnd&&pdos_scene_is_ready(r->row)) {
            g_handoff_armed=1;g_handoff_closed=e->hwnd;
            if(r->row==27u)g_handoff_to_play=1;
            break;
        }
    }
}

static void follow_cursor(void)
{
    W16qCursor c;
    pdos_cursor_set_id(w16q_cursor(&c) ? (int)c.id : 0);
}
#endif

/* C.11.5: area C's scene rule (a live DOS intro hides the pointer), then B's table (6.7) */
static void cursor_update(void)
{
    /* extension SL: the slot screen shows the pointer (O11:0076, O11:03E4) */
    /* extension D7a: an O14 report hides it (O14:0000 R:01A8:0268 .. O14:013B R:01A8:0250) */
    /* extension D7j: the palace hides it while DOS draws (O17:0009, O17:030E, O17:070A; R:0403:0796), shows it in
       the selection waits (O17:022C, O17:06C3) and the view's wait (R:0403:0808); the final wait keeps it hidden */
    /* extension D7d: the city screen's cursors hide it (R:0D12:5000, 522B, 53D3) */
    /* extension D7l2: the spaceship arrival hides it (R:0238:073B before O2:0BD7; nothing shows it there) */
    /* extension D7e: the founding (O22:0ED2 .. 1143) and the city animations (O19:16A5 .. 18A2, 18CD .. 1AC7,
       1B74 .. 1C89) hide it; the city view alone does not; extension D7k: the leader screen hides it while it
       loads (O6:17D1 .. O6:2332) */
    /* extension D7i: the newspaper and the discovery hide it (O21:0018 .. 041C, R:0ADE:1584 .. 19A7), the quiz except
       for its answers (O16:0411 .. 044D); New Cabinet shows it for its wait (O5:1D01) */
    pdos_cursor_set_hidden_rule(g_handoff_on || (pdos_seq_pointer_hidden() && !pdos_slots_live()) || pdos_report_pointer_hidden() ||
                                pdos_palace_pointer_hidden() || pdos_city_pointer_hidden() ||
                                pdos_space_pointer_hidden() || pdos_cityview_pointer_hidden() ||
                                pdos_leader_pointer_hidden() || pdos_pedia_pointer_hidden() ||   /* D7h */
                                pdos_news_pointer_hidden());
    pdos_cursor_update();
}

/* extension D5f (ruling 8): the row a gate counter counts for: the scene row on top of the stack; above another
 * row, the picture dialog's row 25 counts for that row (the function that opened the dialog: the intro's player,
 * ShowHallOfFame, a play picture's); 0 with an empty stack */
#define ROW_PICTURE 25u
#define ROW_FRAME 98u                         /* extension D7a: the O14 frame (Advisors and reports) */
#if PDOS_INSTANCE == 0                          /* registered by instance 0 only (below); unused in the others */
static uint16_t diag_row(void)
{
    int d = pdos_scene_depth();
    const PdosSceneRow *t = pdos_scene_top();
    const PdosSceneRow *b = d >= 2 ? pdos_scene_at(d - 2) : NULL;
    if (t == NULL) {
        return 0u;
    }
    /* ---- extension D7a: while a report of pdos_scn_report's table shows, its frame's rows (25 over 98, row 98 alone
     * in CloseReportScreen's wait) count for the report's row below them (the opener: 67 for City Status); extension
     * D7c: also while a quiet report runs (no N frame) ---- */
    if (pdos_report_active()) {
        int i;
        for (i = d - 1; i >= 0; i--) {
            const PdosSceneRow *r = pdos_scene_at(i);
            if (r->row != ROW_PICTURE && r->row != ROW_FRAME) {
                return r->row;
            }
        }
    }
    /* ---- end of extension D7a ---- */
    return (t->row == ROW_PICTURE && b != NULL) ? b->row : t->row;
}
#endif

/* ---- extension D7a: the return to the map's fade-in (pdos_fx.h; decision 3, ruling 3) -------------------------------
 * an N scene shown again before the fade's end abandons it (C.9: the play palette is then the target at once) */
static void return_check(uint64_t t_us)
{
    if (pdos_fx_return_active() && pdos_scene_wants_n()) {
        pdos_fx_return_abandon(&pdos_ma()->dac, t_us);
    }
}
/* ---- end of extension D7a ---- */

/* OPT-GFX-PC98-04 (docs/pc98-graphics-record.md 4.5): on the PC-98 driver the map's shapes are the PC-98 sprites,
 * in BASE.PIC's palette at the play palette's entries 16..31; without the PC-98 store DOS EGA's */
static void p98_map(void)
{
    const PdosP98Pic *base = g_p98_driver && pdos_p98_store_ready() ? pdos_p98_pic("BASE.PIC") : NULL;
    uint32_t bad = 0u;
    if (base == NULL) {
        pdos_shapes98_close();
        pdos_ega_set_p98(NULL);
        return;
    }
    if (pdos_shapes98_store() == NULL && pdos_shapes98_open(&bad) != PDOS_D_OK) {
        pdos_diag_note(PDOS_DIAG_TABLE);
    }
    pdos_ega_set_p98(base->rgb4);
}

static void dos_reset(void)
{
    g_handoff_on=0;
#if CIV_OBSERVER
    g_handoff_armed=g_handoff_epoch=g_handoff_to_play=0;g_handoff_fresh=0;
    g_handoff_view=0;g_handoff_closed=0;
    g_wq_valid = 0;                                 /* MODERN-44: update_wover computes */
#endif
#if PDOS_INSTANCE == 0
    pdos_diag_set_row_fn(diag_row);                 /* extension D5f (MODERN-52: the shared counters' rows, instance 0's) */
#endif
    instance_shapes();                              /* MODERN-52 */
    pdos_compose_reset();
    pdos_mach_set_p98(pdos_mn(), g_p98_driver);     /* OPT-GFX-PC98-03: the N machine's 640 x 400 pages (A: EGA's) */
    pdos_ega_select(g_ega_driver || g_p98_driver);  /* OPT-GFX-EGA-07: the run's driver (the reset gave VGA) */
    /* FORUM-63: G#27 with the root's map (O2:020E) is the EGA program's first palette write and nothing sets the
     * registers again, so both machines hold it for the whole run.  The intro's own call reaches only its machine
     * (N); without this the play machine (A) kept the BIOS's register 5, magenta, where DOS shows black: the
     * railroads, the city walls and the terrain's shadows.  No effect on VGA or PC-98 (pdos_ega_root_map). */
    pdos_ega_root_map(pdos_mn());
    pdos_ega_root_map(pdos_ma());
    p98_map();
    /* its frame period: 60 Hz on EGA, the PC-98's 56.42 Hz VSYNC (docs/pc98-graphics-record.md 7) */
    pdos_set_frame_clk(g_p98_driver ? PDOS_FRAME_CLK_P98 : g_ega_driver ? PDOS_FRAME_CLK_EGA : PDOS_FRAME_CLK);
    pdos_set_sound_div(g_p98_driver ? 0u : PDOS_SOUND_DIV);   /* the PC-98's tick: every VSYNC (record 4.4) */
    pdos_scene_reset();
    pdos_shadow_reset();
    pdos_setup_reset();                             /* extension D5c: its shadow owner "setup" (B 7.5) */
    pdos_replay_reset();                            /* extension D6b: its macros (owner "replay", B 7.3) */
    pdos_prov_reset();                              /* extension D6b: the handles' provenance (B 8.5) */
    pdos_slots_reset();                             /* extension SL: the slot screens (pdos_scn_slots) */
    pdos_reskin_reset();                            /* extension D5b: after the composition's reset */
    pdos_aplay_reset();                             /* extension D6e: its macros (owner "aplay", B 7.3), its elements */
    pdos_report_reset();                            /* extension D7a: its owner "report" (B 7.5), pdos_prov's T1 rule */
    pdos_palace_reset();                            /* extension D7j: its owner "palace" (B 7.5), pdos_prov's T7 rule */
    pdos_leader_reset();                            /* extension D7k: the font map's LEADER_FONT, pdos_prov's T2, T5
                                                       (its surfaces through the owner "palace") */
    pdos_city_reset();                              /* extension D7d: its owner "city" (B 7.5) */
    pdos_space_reset();                             /* extension D7l: its owner "space", T18, the place hook after the
                                                       report's (chained) */
    pdos_cityview_reset();                          /* extension D7e: its owner "cityview" (B 7.5) */
    pdos_rdlg_reset();                              /* extension D7f: the DOS list, entry, production, buy, stack boxes */
    pdos_pedia_reset();                             /* extension D7h: the Civilopedia (its surfaces through the owner
                                                       "palace") */
    pdos_news_reset();                              /* extension D7i: the newspaper, the cabinet, the discoveries, the
                                                       quiz (their shadows through the owner "report") */
    pdos_fontmap_reset();
    pdos_cursor_reset();
    (void)pdos_page2_from_store(pdos_mn());        /* the page-2 art the panels, textures and borders copy */
    (void)pdos_page2_from_store(pdos_ma());
    /* the play palette before the first play state: SP257.PIC's (equal to SP256.PAL, PALETTE 5), so
     * that the pointer is visible on A frames; WdwMapOpen's exit sets it up again (5.5) */
    if (!pdos_ega_active()) {                       /* OPT-GFX-EGA-04: EGRAPHIC takes no M0; no slots on EGA */
        pdos_play_first(pdos_play(), &pdos_ma()->dac, pdos_pic(PDOS_F_SP257_PIC));
    }
    g_cur_reported = 0;
    g_cur_gen = 0u;
    pdos_seq_reset();                               /* area C (D4b2b1): after the scene stack's reset */
    cursor_update();
}

static void dos_on_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    handoff_event_before(e);
#endif
    pdos_scene_on_event(e);                         /* 1. window-bound rows pop */
    pdos_seq_on_event(e);                           /* 2. area C: its timelines reach e's time (C.5.3) */
    pdos_setup_on_event(e);                         /*    extension D5c: the dialog-144 windows its owner claims */
    pdos_report_on_event(e);                        /*    extension D7a: the report window its owner claims, its end */
    pdos_palace_on_event(e);                        /*    extension D7j: the palace window, its end at its destroy */
    pdos_leader_on_event(e);                        /*    extension D7k: the leader window, its show and end */
    pdos_city_on_event(e);                          /*    extension D7d: the city window its owner claims, its end */
    pdos_space_on_event(e);                         /*    extension D7l: the spaceship window, the Launch button */
    pdos_cityview_on_event(e);                      /*    extension D7e: the scenes' window and ports, their ends */
    pdos_pedia_on_event(e);                         /*    extension D7h: the Civilopedia's dialogs 130 */
    pdos_news_on_event(e);                          /*    extension D7i: the scenes' windows, the cover, their ends */
    pdos_shadow_on_event(e);                        /* 3. copies, hooks, unexplained */
    pdos_reskin_on_event(e);                        /* 4. the R elements (extension D5b); */
    pdos_rdlg_on_event(e);                          /*    extension D7f: dialogs 131, 136 (the buy question), 137, 140,
                                                       141 as DOS boxes (after the covers pdos_reskin closes) */
    pdos_aplay_on_event(e);                         /*    extension D6e: the Status window's texts (pdos_aplay) */
    pdos_city_sync(e->t_us);                        /*    extension D7d: the city screen shown while its level is on top */
#if CIV_OBSERVER
    update_n_window();
    update_wover();
    handoff_update();
    if (e->type == OBS_CURSOR) {
        follow_cursor();
    }
#endif
    return_check(e->t_us);                          /* extension D7a */
    cursor_update();
}

static void dos_on_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    handoff_probe_before(p);
#endif
    if (p->phase == OBS_ENTER) {
        pdos_scene_on_probe(p);                     /* 1. push */
        pdos_seq_on_probe(p);                       /* 2. area C: timelines to p's time, then the flow */
        pdos_fontmap_on_probe(p);                   /* 3. SetCivFont, SetTextFontSizeColor */
        pdos_replay_on_probe(p);                    /* 4. entry reads: the replay's frame (D6b), which its macros' */
        pdos_shadow_on_probe(p);                    /*    targets read; macros and brackets */
        pdos_prov_on_probe(p);                      /* 5. shapes by provenance (D6b) */
        /* 6. the scene renderers' probes (D4b..D7): */
        pdos_reskin_on_probe(p);                    /*    the R elements' MenuZ calls and key polls (D5b) */
        pdos_slots_on_probe(p);                     /*    extension SL: the Load and Save Game choosers */
        pdos_aplay_on_probe(p);                     /*    extension D6e: the play screen's captures, the return */
        pdos_report_on_probe(p);                    /*    extension D7a: the O14 frame's openers, title, pens */
        pdos_palace_on_probe(p);                    /*    extension D7j: the palace, its prompt, labels, reveal */
        pdos_leader_on_probe(p);                    /*    extension D7k: the leader screen, the core's idle frames */
        pdos_city_on_probe(p);                      /*    extension D7d: ProcessCity(mode 1), its window and ports */
        pdos_space_on_probe(p);                     /*    extension D7l: the parts, the frames, the stars */
        pdos_cityview_on_probe(p);                  /*    extension D7e: the city view, the founding, the animations */
        pdos_news_on_probe(p);                      /*    extension D7i: the newspaper, the cabinet, the discoveries, the
                                                       quiz */
        pdos_rdlg_on_probe(p);                      /*    extension D7f: the production list's city, the buy text, the
                                                       unit stack's ring and wake */
        pdos_pedia_on_probe(p);                     /*    extension D7h: the Civilopedia's index, entries and pages */
        /* T7: each core cycle steps the map slots (5.5); extension D7a: not while the return's fade-in runs
           (R:0238:1BFC stops them, R:0238:1C8E restarts them after the fade without a capture, OPEN L12) */
        if (p->id == OBS_P_CyclePaletteColors && !pdos_fx_return_active() &&
            !pdos_ega_active()) {                   /* OPT-GFX-EGA-04: R:1DC4:062D, no map slots on EGA */
            pdos_play_cycle(pdos_play(), &pdos_ma()->dac);
        }
    } else {
        pdos_seq_advance(p->t_us);                  /* 1. area C: its timelines reach the probe's time first */
        pdos_shadow_on_probe(p);                    /* 2. exit draws: leave sees the returning row */
        pdos_replay_on_probe(p);                    /*    the replay's frame closes after its leave (D6b) */
        pdos_reskin_on_probe(p);                    /* 3. the scene renderers' probes (D5b: MenuZ's exit); */
        pdos_slots_on_probe(p);                     /*    extension SL: the choosers' exits (before the pop) */
        pdos_aplay_on_probe(p);                     /*    extension D6e: the small map and the Status window drawn */
        pdos_report_on_probe(p);                    /*    extension D7a: the title again after the replay's leave */
        pdos_palace_on_probe(p);                    /*    extension D7j: the choices (the waits' exits), its end */
        pdos_leader_on_probe(p);                    /*    extension D7k: the leader port's first bitmap */
        pdos_city_on_probe(p);                      /*    extension D7d: the ports' bitmaps, ProcessCity's end */
        pdos_space_on_probe(p);                     /*    extension D7l: the spaceship screen's open (its port) */
        pdos_cityview_on_probe(p);                  /*    extension D7e: the ports' bitmaps, the scenes' ends */
        pdos_pedia_on_probe(p);                     /*    extension D7h: a page's, an entry's, the index's end */
        pdos_news_on_probe(p);                      /*    extension D7i: the quiz's answers, the scenes' ends */
        pdos_prov_on_probe(p);                      /* 4. shapes by provenance (D6b) */
        pdos_fontmap_on_probe(p);                   /* 5. */
        if (p->id == OBS_P_WdwMapOpen) {            /* the first play state (5.5 item 1) */
            OBS_AT_EXIT(OBS_P_WdwMapOpen);
            /* extension D7d2: R:01A8:0810's O5:1455 runs for every branch that reaches play (New Game, Load, EARTH,
               Customize; SCENES 1 step 8): SP299.PIC into page 1 and its (160, 50, 160 x 150) into page 2
               (O5:1474..14A4, SPRITES 2 steps 3 and 4), the art the city screen's panel texture (R:0D12:710D,
               page 2's (208, 100)) and building icons (R:0D12:7045) copy.  Only Birth's R:01A8:054E..0576 restored
               it before, so after Load a Saved Game page 2 still held the intro's BIRTH1.PIC (O2:028C); then
               R:01A8:0815's box texture flag DGROUP:2F98 := 1, likewise set only by Birth before */
            (void)pdos_page2_from_store(pdos_mn());
            (void)pdos_page2_from_store(pdos_ma());
            pdos_mn()->box_texture = 1u;
            if (!pdos_ega_active()) {               /* OPT-GFX-EGA-04: R:01A8:0867's M0 does nothing on EGA */
                pdos_play_first(pdos_play(), &pdos_ma()->dac, pdos_pic(PDOS_F_SP257_PIC));
            }
            /* unit MACB1 (the user's report of 2026-10-22: after a load, the first advisor report showed the portrait
               in wrong colours, the later ones right): R:01A8:014D..016A, after the start's SP257.PIC palette
               (R:01A8:0848), calls R:0238:1B44 when DGROUP:6B32 is 1 (Load a Saved Game), whose R:0238:1BEB sets the
               play palette with the government's BACK palette over entries 128..255, the colours the portraits
               (GOVT*.PIC) and the court use.  The port set it only at a report's return (palette_back), so until the
               first report closed the loaded game's play palette kept SP257's upper entries */
            if (pdos_seq_title_last() == 1) {
                pdos_aplay_palette_back();
            }
        }
        pdos_scene_on_probe(p);                     /* 6. pop (Choice B24) */
        pdos_seq_on_probe(p);                       /* 7. area C: the flow at the exit */
    }
    pdos_city_sync(p->t_us);                        /* extension D7d: after the push or the pop */
#if CIV_OBSERVER
    update_n_window();
    update_wover();
    handoff_update();
#endif
    return_check(p->t_us);                          /* extension D7a */
    cursor_update();
}

static void dos_on_core_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768,
                                PresentRect r)
{
    (void)screen;
    (void)rgb768;
    present_rect_clip(&r, w, h);
    pdos_compose_set_core(present_core_xrgb());     /* extension D6fS-a: the covers' hold composes with it */
    pdos_compose_core_present(r);
    pdos_aplay_present();                           /* extension D6e: the elements at their windows (B 6.2) */
    pdos_rdlg_present();                            /* extension D7f: its boxes built or placed (the frame's canvas) */
    pdos_news_present();                            /* extension D7i: the A newspaper at its DOS place */
    pdos_reskin_set_windowless(present_windowless_showing());   /* extension D7g3: the Status rectangle shown */
    pdos_reskin_present();                          /* extension D6f: the menu bar, the boxes' canvas (B 11.3) */
#if CIV_OBSERVER
    handoff_update();
#endif
    cursor_update();
}

/* every tick, whether the DOS profile is visible or not (C.5.6, the hidden-profile rule: present_tick
 * advances every registered profile), so a switch shows the DOS view at the same virtual time (T2) */
static void dos_advance(uint64_t now_us)
{
    pdos_seq_advance(now_us);                       /* 1. area C: the timelines draw up to `now` on pdos_mn */
    (void)pdos_fx_return_run(&pdos_ma()->dac, now_us);   /*    extension D7a: the return's fade-in (TX, M1) */
    pdos_palace_advance(now_us);                    /*    extension D7j: the palace's reveal (G#10, TX) */
    pdos_space_advance(now_us);                     /*    extension D7l: the spaceship's five cycling slots (TX) */
    pdos_aplay_advance(now_us);                     /*    extension DBL: the blink on the DOS game's own clock */
    pdos_city_advance(now_us);                      /*    extension D7d: the CHANGE face's and the cursors' blinks */
    pdos_cityview_advance(now_us);                  /*    extension D7e: the fades, cycling and dissolve (TX) */
    pdos_rdlg_advance(now_us);                      /*    extension D7f: the text entry's cursor blink (SCENES 10.4) */
    pdos_report_advance(now_us);                    /*    extension D7n: the conquered leader's effects (TX) */
    pdos_news_advance(now_us);                      /*    extension D7i: the discovery's fade (TX) */
#if CIV_OBSERVER
    handoff_update();
#endif
    cursor_update();                           /* 2. */
}

static int dos_shows_core_frame(void)
{
    return 0;                                       /* shown through the tick (8.4) */
}

static const PresentFrame *dos_frame(PresentRect *damage)
{
    const PresentFrame *f;
    pdos_compose_set_fine(present_regions_on);      /* PERF-68 (step 3) */
    f = pdos_compose_frame(present_core_xrgb(), damage);
    {
        /* PERF-68 (step 3): what the frame changed inside its damage, to the layer (present.h present_frame_parts) */
        PresentRect pl[PRESENT_PARTS_MAX];
        int n = pdos_compose_frame_parts(pl, PRESENT_PARTS_MAX);
        present_frame_parts(damage, pl, damage != NULL ? n : -1);
    }
    return f;
}

static const PresentFrame *dos_peek(void)
{
    pdos_compose_set_fine(present_regions_on);      /* PERF-68 (step 3) */
    return pdos_compose_peek(present_core_xrgb());
}

static int dos_cursor(PresentCursor *out, int *changed)
{
    const PdosCursorImg *c = pdos_cursor_current();
    if (c == NULL) {
        *changed = 0;
        g_cur_reported = 0;
        return 0;                                   /* the game's cursor (scroll arrows) */
    }
    out->argb = c->hidden ? NULL : c->argb;
    out->w = c->w;
    out->h = c->h;
    out->hx = c->hx;
    out->hy = c->hy;
    *changed = (!g_cur_reported || c->gen != g_cur_gen) ? 1 : 0;
    g_cur_reported = 1;
    g_cur_gen = c->gen;
    return 1;
}

static int dos_indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768])
{
    return pdos_compose_indexed(px, w, h, rgb768);
}

static uint8_t dos_input_frame(void)
{
    return pdos_compose_input_frame();
}

/* pdos_seq.h (extension D4b4, the Birth auto-continue): the sequencer asks through the profile, which
 * implements the present layer's renderer interface */
int pdos_profile_visible(void)
{
    /* MODERN-52: the DOS profile visible with this instance the one shown */
    return present_profile_visible() == PRESENT_PROFILE_DOS && pdosx_selected() == PDOS_INSTANCE;
}

int pdos_profile_native_visible(void)
{
    int v = present_profile_visible();
    return v == PRESENT_PROFILE_AMIGA || v == PRESENT_PROFILE_ATARI_ST;
}

int pdos_profile_bs_active(void)
{
    return present_birth_sync_active();         /* extension BS4 (BRIEF-bs.md D7) */
}

/* ---- extension UX3 (begin; the user's direction of 2026-10-16 about 10:21) ----
 * profile.h square_only: DOS Birth keeps square pixels under the 4:3 option (pdos_seq.h pdos_seq_square_scene;
 * extension UX5: the intro and title menu no longer); every other N frame follows the option */
static int dos_square_only(void)
{
    return pdos_seq_square_scene();
}
/* ---- extension UX3 (end) ---- */

/* extension A43: profile.h in_play: the core in play (the end of the setup, GR_DialogClose ra 11E0:0217, or a loaded
 * game's start; pdos_seq.h PDOS_CS_PLAY): the A frame and the in-play 320x200 screens follow the gameplay item */
static int dos_in_play(void)
{
    const PdosCore *c = pdos_seq_core();
    return c != NULL && c->scene == PDOS_CS_PLAY;
}

const PresentProfile pdos_profile = {
    "dos",
    dos_available,
    dos_reset,
    dos_on_event,
    dos_on_probe,
    dos_on_core_present,
    dos_advance,
    dos_shows_core_frame,
    dos_frame,
    dos_peek,
    dos_cursor,
    dos_indexed,
    dos_input_frame,
    dos_square_only,                                /* extension UX3 */
    dos_in_play,                                    /* extension A43 */
};

/* MODERN-44: pdos_obs44.h's verify mode for the DOS files that the include rule keeps from present.h and observe.h */
int pdos_obs44_verify(void)
{
    return present_verify_on;
}

void pdos_obs44_note_cursor(int differs)
{
    obs_verify_note(OBS_VFY_CURSOR, differs);
}
