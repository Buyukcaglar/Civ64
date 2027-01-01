#include <stddef.h>
#include <string.h>
#include "observe.h"
#include "input.h"
#include "pamiga_profile.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "pamiga_core.h"

static uint8_t g_keys[256];
static uint8_t g_pass_keys[256]; /*1=map,2=EDIT*/
static uint16_t g_pass_window[256]; /*exact originating window*/
static int g_mouse, g_drag, g_pending, g_choose, g_stage, g_kind;
static uint16_t g_dialog;
static uint32_t g_poll;
static uint64_t g_expires;
static int g_birth_sent;
static int g_intro_sent;
static int g_brief_sent;
static int g_mouse_view, g_pending_step;
static uint16_t g_mouse_dialog;
void pamiga_input_reset(void)
{
    memset(g_keys, 0, sizeof g_keys); g_mouse = 0; g_drag = -1; g_pending = -1;
    memset(g_pass_keys, 0, sizeof g_pass_keys);memset(g_pass_window,0,sizeof g_pass_window);
    g_mouse_view = 0; g_pending_step = -1;
    g_mouse_dialog = 0;
    g_choose = g_stage = g_kind = 0; g_dialog = 0; g_poll = 0; g_expires = 0; g_birth_sent = 0;
    g_intro_sent = g_brief_sent = 0;
}
int pamiga_input_owned(const HostEvent *e)
{
    return pamiga_modal_owned(e)||pamiga_world_owned(e)||pamiga_ending_owned(e)||pamiga_diplomacy_owned(e) || pamiga_palace_owned(e) || pamiga_space_owned(e) || pamiga_reports_owned(e) || pamiga_pedia_owned(e) || pamiga_aerial_owned(e) || pamiga_production_owned(e) || pamiga_dialog_owned(e) || pamiga_city_owned(e) || pamiga_play_owned(e) ||
           ((e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP) && g_keys[e->vk & 255u]) ||
           ((e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP) && g_pass_keys[e->vk & 255u]) ||
           (g_mouse && (e->type == HOST_EV_LBUTTONUP || e->type == HOST_EV_MOUSEMOVE));
}
#if CIV_OBSERVER
static int key(HostEvent *out, int max, unsigned vk, unsigned scan, unsigned ch)
{
    if (max < 2) return 0;
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN; out[0].vk = (uint16_t)vk; out[0].scan = (uint16_t)scan;
    out[0].ch = (uint16_t)(0x8000u | ch);
    out[1] = out[0]; out[1].type = HOST_EV_KEYUP; out[1].ch = 0;
    return 2;
}
static uint16_t control(uint16_t parent, unsigned id)
{
    uint16_t h;
    unsigned count = 0;
    for (h = w16q_wnd_first(parent); h != 0 && count++ < 128; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}
static void queue(int item, int choose)
{
    const PamigaFlow *f = pamiga_flow();
    g_pending = item; g_choose = choose; g_stage = 0; g_dialog = 0;
    g_kind = pamiga_view() == PAMIGA_VIEW_TITLE ? PAMIGA_MENU_TITLE : PAMIGA_MENU_SETUP;
    g_pending_step = f->setup.step;
    g_expires = pamiga_now_us() + 5000000u;
    if (f->menu_ready && f->menu_kind == g_kind) g_dialog = f->menu_dialog;
}
static int native_row(void)
{
    return pamiga_selected();
}
static int core_item(int row)
{
    const PamigaFlow *f = pamiga_flow();
    return row + (pamiga_view() == PAMIGA_VIEW_SETUP && f->setup.step == PAMIGA_SETUP_TRIBE ? 1 : 0);
}
/* Native bars have five headings; the core has eight, including hidden Edit,
 * City and Help titles. Like DOS, their keyboard bar traversal is unavailable.
 * Keep ordinary map movement, native report keys and dialog/EDIT keys intact. */
static int native_menu_key(const HostEvent *e,int view)
{
    unsigned vk=e->vk&255u;uint16_t map=pmap_view_current()->hwnd,focus;
    W16qMenu state;W16qWnd w;int tracking,blocked;
    if(present_profile_visible()!=PRESENT_PROFILE_AMIGA||e->frame!=PI_FRAME_AMIGA||
       (e->type!=HOST_EV_KEYDOWN&&e->type!=HOST_EV_CHAR))return 0;
    /* Once Alt was consumed on the map, its following letters/characters must
       not reach the core as a Windows mnemonic. Its physical up stays owned. */
    if(g_keys[0x12u])blocked=1;
    else {
        if(!map||w16q_active()!=map)return 0;
        tracking=w16q_menu_state(&state)&&state.hwnd==map&&!state.lv[0].sys;
        focus=w16q_focus();
        if(!tracking&&focus&&w16q_wnd(focus,&w)&&strcmp(w.cls,"EDIT")==0)return 0;
        blocked=tracking&&(vk==0x12u||vk==0x25u||vk==0x27u||vk==0x23u||vk==0x24u||vk==0x79u);
        if(!tracking&&view==PAMIGA_VIEW_PLAY&&vk==0x12u)blocked=1;
    }
    if(!blocked)return 0;
    /* An earlier raw/menu/report press keeps its existing paired-up owner.
       Suppress its repeat here without creating a second owner of that up. */
    if(e->type==HOST_EV_KEYDOWN&&!pamiga_input_owned(e))g_keys[vk]=1;
    return 1;
}
/* DISPLAY-69 (H; the user's report of 2026-11-25): Escape on a native map root menu.  The core's Win16 menu loop
 * follows Windows 3.1's two-stage Escape (user_menutrack.c key(): the popup closes, tracking stays on the bar at depth
 * 0), which no native menu owner draws (pamiga_popup.c admits the root only at depth 1), so advance() showed the
 * core's own Windows screen until a second Escape.  Here Escape at depth 1 ends the whole loop as the native
 * right-button cancel does (pamiga_play.c: the core loop's outside right press, at -1, -1), its up kept (g_keys).
 * Deeper levels keep the core's Escape (back to depth 1, which the native owner draws). */
static int native_menu_escape(const HostEvent *e,HostEvent *out,int max)
{
    uint16_t map=pmap_view_current()->hwnd;W16qMenu state;
    if(max<2||e->type!=HOST_EV_KEYDOWN||(e->vk&255u)!=0x1Bu||g_keys[0x1Bu]||
       present_profile_visible()!=PRESENT_PROFILE_AMIGA||e->frame!=PI_FRAME_AMIGA||
       !map||w16q_active()!=map||!w16q_menu_state(&state)||state.hwnd!=map||state.lv[0].sys||state.depth!=1)
        return 0;
    memset(out,0,2u*sizeof *out);
    out[0].type=HOST_EV_RBUTTONDOWN;out[0].buttons=2u;out[0].x=out[0].y=-1;
    out[1]=out[0];out[1].type=HOST_EV_RBUTTONUP;out[1].buttons=0u;
    g_keys[0x1Bu]=1;
    return 2;
}
#endif
int pamiga_input_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    const PamigaFlow *f = pamiga_flow();
    const PamigaMenu *menu = pamiga_menu();
    HostEvent local;
    int view = pamiga_view(), row;
    if (max < 1) return 0;
    /* Raw keys still need their original keyup, even if another page now
     * owns input. Repeats may continue only in the originating map/EDIT. */
    if(e->type==HOST_EV_KEYUP&&g_pass_keys[e->vk&255u]) {
        g_pass_keys[e->vk&255u]=0;g_pass_window[e->vk&255u]=0;
        out[0]=*e;out[0].frame=0;return 1;
    }
    /* Consumed menu keys precede raw-repeat dispatch. Already forwarded map
       keys still get their paired raw up above, but cannot repeat into a bar. */
    if(e->type==HOST_EV_KEYDOWN&&g_keys[e->vk&255u])return 0;
    if(e->type==HOST_EV_KEYUP&&g_keys[e->vk&255u]){g_keys[e->vk&255u]=0;return 0;}
    {int n=native_menu_escape(e,out,max);if(n)return n;}   /* DISPLAY-69 (H) */
    if(native_menu_key(e,view))return 0;
    if(e->type==HOST_EV_KEYDOWN&&g_pass_keys[e->vk&255u]) {
        unsigned vk=e->vk&255u;uint16_t origin=g_pass_window[vk];W16qWnd w;
        if(g_pass_keys[vk]==1&&view==PAMIGA_VIEW_PLAY&&origin&&pmap_view_current()->hwnd==origin)
            return pamiga_play_filter(pamiga_play(),e,out,max);
        if(g_pass_keys[vk]==2&&f->text_active&&f->edit_window==origin&&origin&&
           w16q_focus()==origin&&w16q_wnd(origin,&w)&&w.shown&&w.enabled) {
            out[0]=*e;out[0].frame=0;return 1;
        }
        return 0;
    }
    /* A consumed skip/ack/menu key stays with its owner until physical up,
     * including repeats after a screen/profile change. Live EDIT keys use the
     * separate pass-through set and retain their ordinary repeat behavior. */
    /* A native root and its generic children share one exact tracked-menu
       session and ROOT coordinates. Keep the original press owner until up;
       ordinary map gestures and unrelated/reopened menus never cross views. */
    if(e->frame==PI_FRAME_AMIGA&&e->ch!=PI_CH_CAPTURE_LOST&&
       present_profile_visible()==PRESENT_PROFILE_AMIGA&&
       (view==PAMIGA_VIEW_PLAY||view==PAMIGA_VIEW_MODAL)) {
        uint16_t play_window,modal_window;uint32_t play_serial,modal_serial;int n;
        if(view==PAMIGA_VIEW_MODAL&&pamiga_play_owned(e)&&
           pamiga_play_menu_context(e,&play_window,&play_serial)&&
           pamiga_modal_menu_context(e,&modal_window,&modal_serial)&&
           play_window==modal_window&&play_serial==modal_serial&&
           pamiga_input_local(view,e,&local)&&
           (n=pamiga_modal_menu_point(pamiga_modal(),&local,out,max))!=0) {
            pamiga_play_menu_finish(e);return n;
        }
        if(view==PAMIGA_VIEW_PLAY&&pamiga_modal_owned(e)&&
           pamiga_modal_menu_context(e,&modal_window,&modal_serial)&&
           pamiga_play_menu_context(e,&play_window,&play_serial)&&
           play_window==modal_window&&play_serial==modal_serial&&
           pamiga_input_local(view,e,&local)&&
           (n=pamiga_play_menu_point(pamiga_play(),&local,out,max))!=0) {
            pamiga_modal_menu_finish(e);return n;
        }
    }
    if(pamiga_modal_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_MODAL,e,&local))return 0;e=&local;return pamiga_modal_filter(pamiga_modal(),e,out,max);}
    if(pamiga_world_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_WORLD,e,&local))return 0;e=&local;return pamiga_world_filter(pamiga_world(),e,out,max);}
    if(pamiga_ending_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_ENDING,e,&local))return 0;e=&local;return pamiga_ending_filter(pamiga_ending(),e,out,max);}
    if(pamiga_diplomacy_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_DIPLOMACY,e,&local))return 0;e=&local;return pamiga_diplomacy_filter(pamiga_diplomacy(),e,out,max);}
    if(pamiga_palace_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_PALACE,e,&local))return 0;e=&local;return pamiga_palace_filter(pamiga_palace(),e,out,max);}
    if(pamiga_space_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_SPACE,e,&local))return 0;e=&local;return pamiga_space_filter(pamiga_space(),e,out,max);}
    if(pamiga_reports_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_REPORT,e,&local))return 0;e=&local;return pamiga_reports_filter(pamiga_reports(),e,out,max);}
    if(pamiga_pedia_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_PEDIA,e,&local))return 0;e=&local;return pamiga_pedia_filter(pamiga_pedia(),e,out,max);}
    if(pamiga_aerial_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_AERIAL,e,&local))return 0;e=&local;return pamiga_aerial_filter(e,out,max);}
    if(pamiga_production_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_PRODUCTION,e,&local))return 0;e=&local;return pamiga_production_filter(pamiga_production(),e,out,max);}
    if(pamiga_dialog_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_DIALOG,e,&local))return 0;e=&local;return pamiga_dialog_filter(pamiga_dialog(),e,out,max);}
    if(pamiga_city_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_CITY,e,&local))return 0;e=&local;return pamiga_city_filter(pamiga_city(), e, out, max);}
    if(pamiga_play_owned(e)){if(!pamiga_input_local(PAMIGA_VIEW_PLAY,e,&local))return 0;e=&local;return pamiga_play_filter(pamiga_play(), e, out, max);}
    if (e->type == HOST_EV_LBUTTONUP && g_mouse) {
        g_mouse = 0;
        row = menu != NULL ? pamiga_menu_hit(menu, e->x, e->y) : -1;
        if (e->frame == PI_FRAME_AMIGA && e->ch != PI_CH_CAPTURE_LOST && view == g_mouse_view &&
            f->menu_dialog == g_mouse_dialog && row >= 0 && g_drag >= 0) queue(core_item(row), 1);
        g_drag = -1; return 0;
    }
    if (g_mouse && e->type == HOST_EV_MOUSEMOVE && e->frame != PI_FRAME_AMIGA) return 0;
    if (e->frame != PI_FRAME_AMIGA) { out[0] = *e; return 1; }
    if (e->type == HOST_EV_QUIT) { out[0] = *e; out[0].frame = 0; return 1; }
    if(!pamiga_input_local(view,e,&local))return 0;e=&local;
    if(view==PAMIGA_VIEW_HANDOFF) {
        if(e->type==HOST_EV_KEYDOWN)g_keys[e->vk&255u]=1;
        if(e->type==HOST_EV_LBUTTONDOWN){g_mouse=1;g_mouse_view=view;g_drag=-1;}
        return 0;
    }
    if(view==PAMIGA_VIEW_MODAL)return pamiga_modal_filter(pamiga_modal(),e,out,max);
    if(view==PAMIGA_VIEW_WORLD)return pamiga_world_filter(pamiga_world(),e,out,max);
    if(view==PAMIGA_VIEW_ENDING)return pamiga_ending_filter(pamiga_ending(),e,out,max);
    if (view == PAMIGA_VIEW_DIPLOMACY) return pamiga_diplomacy_filter(pamiga_diplomacy(),e,out,max);
    if (view == PAMIGA_VIEW_PALACE) return pamiga_palace_filter(pamiga_palace(),e,out,max);
    if (view == PAMIGA_VIEW_SPACE) return pamiga_space_filter(pamiga_space(),e,out,max);
    if (view == PAMIGA_VIEW_REPORT) return pamiga_reports_filter(pamiga_reports(),e,out,max);
    if (view == PAMIGA_VIEW_PEDIA) return pamiga_pedia_filter(pamiga_pedia(),e,out,max);
    if (view == PAMIGA_VIEW_AERIAL) return pamiga_aerial_filter(e,out,max);
    if (view == PAMIGA_VIEW_PRODUCTION) return pamiga_production_filter(pamiga_production(),e,out,max);
    if (view == PAMIGA_VIEW_DIALOG) return pamiga_dialog_filter(pamiga_dialog(),e,out,max);
    if (view == PAMIGA_VIEW_CITY) return pamiga_city_filter(pamiga_city(), e, out, max);
    if (view == PAMIGA_VIEW_PLAY) {
        int n=pamiga_play_filter(pamiga_play(),e,out,max);
        if(e->type==HOST_EV_KEYDOWN&&n==1&&out[0].type==HOST_EV_KEYDOWN&&out[0].vk==e->vk)
            {g_pass_keys[e->vk&255u]=1;g_pass_window[e->vk&255u]=pmap_view_current()->hwnd;}
        return n;
    }
    if (view == PAMIGA_VIEW_BRIEFING) {
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_LBUTTONDOWN) {
            if (e->type == HOST_EV_KEYDOWN) {
                unsigned vk = e->vk & 255u;
                if (g_keys[vk]) return 0;
                g_keys[vk] = 1;
                if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;
            } else { g_mouse = 1; g_mouse_view = view; g_drag = -1; }
            if (f->brief_ready && !g_brief_sent) { g_brief_sent = 1; return key(out, max, 0x0d, 28, 0x0d); }
        }
        return 0;
    }
    if (view == PAMIGA_VIEW_INTRO || view == PAMIGA_VIEW_BIRTH) {
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_LBUTTONDOWN) {
            if (e->type == HOST_EV_KEYDOWN) {
                unsigned vk = e->vk & 255u;
                if (g_keys[vk]) return 0;
                g_keys[vk] = 1;
                if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;
            } else { g_mouse = 1; g_mouse_view = view; g_drag = -1; }
            if (view == PAMIGA_VIEW_BIRTH && !f->world_done) return 0;
            pamiga_skip();
            /* If the core already reached its menu, this action only finishes
               the visible movie; never accidentally choose a menu item. */
            if (view == PAMIGA_VIEW_INTRO && f->scene == PAMIGA_CORE_INTRO && !g_intro_sent) {
                g_intro_sent = 1; return key(out, max, 0x1b, 1, 0x1b);
            }
            if (view == PAMIGA_VIEW_BIRTH && f->scene == PAMIGA_CORE_BIRTH && !g_birth_sent) {
                g_birth_sent = 1; return key(out, max, 0x1b, 1, 0x1b);
            }
        }
        return 0;
    }
    if (menu != NULL) {
        if (e->type == HOST_EV_LBUTTONDOWN) {
            g_mouse = 1; g_mouse_view = view; g_mouse_dialog = f->menu_dialog;
            g_drag = pamiga_menu_hit(menu, e->x, e->y);
            if (g_drag >= 0) pamiga_select(g_drag);
            else if (view == PAMIGA_VIEW_SETUP && f->setup.step == PAMIGA_SETUP_TRIBE) queue(0, 1);
            return 0;
        }
        if (e->type == HOST_EV_MOUSEMOVE) {
            row = pamiga_menu_hit(menu, e->x, e->y);
            if (g_mouse && row >= 0) { g_drag = row; pamiga_select(row); }
            return 0;
        }
        if (e->type == HOST_EV_KEYDOWN) {
            unsigned vk = e->vk & 255u;
            g_keys[vk] = 1; row = native_row();
            if (vk == 0x26u || vk == 0x28u) {
                row += vk == 0x26u ? -1 : 1;
                if (row < 0) row = 0;
                if (row >= menu->items) row = menu->items-1;
                pamiga_select(row); queue(core_item(row), 0);
            } else if ((vk == 0x0du || vk == 0x20u) && row >= 0) queue(core_item(row), 1);
            else if (vk == 0x1bu && view == PAMIGA_VIEW_SETUP) {
                if (f->setup.step == PAMIGA_SETUP_TRIBE) queue(0, 1);
                else { g_pending = -1; return core_click(control(f->menu_dialog, 102), out, max); }
            } else if (e->ch != 0u) {
                unsigned i, ch = e->ch & 127u;
                if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
                for (i = 0; i < menu->lines; i++) {
                    const PamigaMenuLine *line = &menu->line[i];
                    unsigned j;
                    if (line->item <= row) continue;
                    for (j = 0; j < line->length; j++) {
                        unsigned first = menu->text[line->offset + j];
                        if (first == ' ' || first == '_') continue;
                        if (first >= 'a' && first <= 'z') first -= 'a' - 'A';
                        if (first == ch) { pamiga_select(line->item); queue(core_item(line->item), 1); return 0; }
                        break;
                    }
                }
            }
        }
        return 0;
    }
    if (view == PAMIGA_VIEW_SETUP && f->text_active) {
        /* The Win16 EDIT owns its text, selection, clipboard and character
           limit. Keyboard events retain their original bytes and order. */
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR) {
            if (e->type == HOST_EV_KEYDOWN) {
                g_pass_keys[e->vk & 255u] = 2;g_pass_window[e->vk & 255u]=f->edit_window;
            }
            out[0] = *e; out[0].frame = 0; return 1;
        }
    }
    return 0;
#else
    (void)e; (void)out; (void)max; return 0;
#endif
}
int pamiga_input_release(HostEvent *out, int max)
{
#if CIV_OBSERVER
    const PamigaFlow *f = pamiga_flow();
    uint64_t now = pamiga_now_us();
    int n;
    if (max < 3) return 0;
    n=pamiga_modal_release(pamiga_modal(),out,max);if(n)return n;
    n=pamiga_world_release(pamiga_world(),out,max);if(n)return n;
    n=pamiga_ending_release(pamiga_ending(),out,max);if(n)return n;
    n=pamiga_diplomacy_release(pamiga_diplomacy(),out,max);if(n)return n;
    n=pamiga_palace_release(pamiga_palace(),out,max);if(n)return n;
    n=pamiga_reports_release(pamiga_reports(),out,max);if(n)return n;
    n=pamiga_pedia_release(pamiga_pedia(),out,max);if(n)return n;
    n=pamiga_production_release(pamiga_production(),out,max);if(n)return n;
    n=pamiga_aerial_release(out,max);if(n)return n;
    n=pamiga_dialog_release(pamiga_dialog(),out,max);if(n)return n;
    n=pamiga_city_release(out,max);if(n)return n;
    n=pamiga_play_release(pamiga_play(),out,max);if(n)return n;
    if (!f->brief_ready) g_brief_sent = 0;
    if (f->scene != PAMIGA_CORE_BIRTH) g_birth_sent = 0;
    /* Windows now owns Birth progress/end. Never synthesize an extra skip to
     * finish an independent native queue or accidentally dismiss setup. */
    if (g_pending < 0) return 0;
    /* Both registered native profiles are polled. A hidden startup owner
       must not finish its old selection/OK sequence after a graphics switch. */
    if(present_profile_visible()!=PRESENT_PROFILE_AMIGA){g_pending=-1;return 0;}
    if ((g_kind == PAMIGA_MENU_SETUP && (f->scene != PAMIGA_CORE_SETUP || f->setup.step != g_pending_step)) ||
        (g_kind == PAMIGA_MENU_TITLE && f->scene != PAMIGA_CORE_INTRO && f->scene != PAMIGA_CORE_TITLE)) {
        g_pending = -1; return 0;
    }
    if (pamiga_view() == PAMIGA_VIEW_CORE) { g_pending = -1; return 0; }
    if (now >= g_expires || (g_dialog != 0 && f->menu_dialog != g_dialog)) { g_pending = -1; return 0; }
    if (!f->menu_ready || f->menu_kind != g_kind) {
        if (g_kind == PAMIGA_MENU_TITLE && f->scene == PAMIGA_CORE_INTRO && g_stage == 0 && !g_intro_sent) {
            g_intro_sent = 1; g_stage = -1; return key(out, max, 0x1b, 1, 0x1b);
        }
        return 0;
    }
    if (g_stage < 0) g_stage = 0;
    if (g_pending >= f->menu_items || g_pending >= 21) { g_pending = -1; return 0; }
    if (g_stage == 0) {
        n = core_click(f->menu_item[g_pending], out, max);
        if (n != 0) { g_dialog = f->menu_dialog; g_poll = f->menu_polls; g_stage = 1; }
        return n;
    }
    if (f->menu_polls == g_poll || f->menu_selection != g_pending) return 0;
    g_pending = -1;
    return g_choose ? core_click(control(f->menu_dialog, 101), out, max) : 0;
#else
    (void)out; (void)max; return 0;
#endif
}
