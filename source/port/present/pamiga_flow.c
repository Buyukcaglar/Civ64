#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "dos/pdos_charmap.h" /*shared Windows-1252-to-ASCII policy, no DOS assets*/
#include "pamiga_flow.h"
#include "pamiga_core.h"

void pamiga_flow_reset(PamigaFlow *f)
{
    if (f == NULL) return;
    memset(f, 0, sizeof *f);
    f->menu_selection = -1; f->title_choice = -1;
    f->last_setup_step = -1; f->last_setup_result = -1;
    f->setup.difficulty = -1;
    f->generation = 1u;
}
#if CIV_OBSERVER
static int site(const ObsProbe *p, unsigned key, uint32_t ra)
{
    return p->id == key && p->site >= 0 && p->site == obs_callsite(OBS_PROBES[key].addr, ra);
}
static int signed_word(uint16_t word)
{
    return word < 0x8000u ? (int)word : (int)word - 65536;
}
static void scene(PamigaFlow *f, int value)
{
    if (f->scene != value) { f->scene = value; f->generation++; }
}
static void read_edit(PamigaFlow *f, uint64_t now,int admit)
{
    W16qEdit edit;
    uint8_t prefix[256];
    size_t caret, anchor;
    if (f->edit_window == 0u || !w16q_edit(f->edit_window, &edit)) return;
    /* Preserve core bytes/limit. Only displayed text and caret positions fold;
       raw high-bit bytes must never become native inline colour commands. */
    (void)pdos_fold((const uint8_t *)edit.text, edit.len, f->setup.edit_text, sizeof f->setup.edit_text);
    caret = pdos_fold((const uint8_t *)edit.text, edit.caret < edit.len ? edit.caret : edit.len, prefix, sizeof prefix);
    anchor = pdos_fold((const uint8_t *)edit.text, edit.anchor < edit.len ? edit.anchor : edit.len, prefix, sizeof prefix);
    f->setup.caret = (uint16_t)caret;
    f->setup.selection_start = (uint16_t)(anchor < caret ? anchor : caret);
    f->setup.selection_end = (uint16_t)(anchor > caret ? anchor : caret);
    f->setup.caret_visible = edit.focus;
    if(admit)f->text_ready = 1;
    f->edit_time_us = now;
    f->generation++;
}
static void poll_menu(PamigaFlow *f)
{
    int ok = 1, selected;
    if (!f->menu_active) return;
    selected = signed_word(w16q_rd16((vptr_t)PA_g_menuSelection, &ok));
    f->menu_polls++;
    if (!f->menu_ready) {
        if (f->menu_kind == PAMIGA_MENU_SETUP) {
            uint16_t h;
            int back = -1, visits = 0;
            for (h = w16q_wnd_first(f->menu_dialog); h != 0u && visits < 128; h = w16q_wnd_next(h), visits++) {
                W16qWnd w;
                if (w16q_wnd(h, &w) && w.id == 102u) back = w.enabled;
            }
            if (f->menu_items > 5) f->setup.step = PAMIGA_SETUP_TRIBE;
            else if (back == 0) f->setup.step = PAMIGA_SETUP_DIFFICULTY;
            else if (back == 1) f->setup.step = PAMIGA_SETUP_COMPETITION;
            f->setup.selection = 0;
        }
        f->menu_ready = 1; f->generation++;
    }
    if (ok && selected != f->menu_selection) {
        f->menu_selection = selected;
        if (f->menu_kind == PAMIGA_MENU_SETUP) {
            /* Native tribe rows omit the core's Custom item0. Keep the native
               bar on its previous row while that core preselection is active. */
            if (f->setup.step != PAMIGA_SETUP_TRIBE) f->setup.selection = selected;
            else if (selected > 0) f->setup.selection = selected - 1;
        }
        f->generation++;
    }
}
#endif
void pamiga_flow_event(PamigaFlow *f, const ObsEvent *e)
{
#if CIV_OBSERVER
    if (f == NULL || e == NULL) return;
    if (e->type == OBS_DLG_CREATE) {
        if (e->u.create.tmpl == 148u) f->movie_window = e->hwnd;
        if (e->u.create.tmpl == 151u) {
            f->brief_window = e->hwnd; f->brief_wait = f->brief_ready = 0; scene(f, PAMIGA_CORE_BRIEFING);
        }
    } else if (e->type == OBS_WND_CREATE) {
        if (f->menu_active && e->u.create.parent != 0u && e->u.create.id >= 500u && e->u.create.id <= 520u) {
            unsigned item = e->u.create.id - 500u;
            if (f->menu_dialog == 0u) f->menu_dialog = e->u.create.parent;
            if (f->menu_dialog == e->u.create.parent) {
                if (f->menu_item[item] == 0u) f->menu_items++;
                f->menu_item[item] = e->hwnd;
            }
        }
        if (e->u.create.id == 450u && f->text_active) f->edit_window = e->hwnd;
    } else if (e->type == OBS_EDIT && e->hwnd == f->edit_window) read_edit(f, e->t_us,e->u.edit.what==OBS_EDIT_SEL);
    else if (e->type == OBS_FOCUS && f->edit_window != 0u &&
             (e->hwnd == f->edit_window || e->u.act.other == f->edit_window)) {
        read_edit(f, e->t_us,0);
        /* OBS_FOCUS precedes EDIT's WM_SETFOCUS/WM_KILLFOCUS handler. */
        f->setup.caret_visible = e->hwnd == f->edit_window;
    }
    else if (e->type == OBS_WND_DESTROY && e->hwnd != 0u) {
        unsigned i;
        if (e->hwnd == f->menu_dialog) { f->menu_dialog = 0u; f->menu_ready = 0; }
        if (e->hwnd == f->edit_window) { f->edit_window = 0u; f->text_ready = 0; f->setup.caret_visible = 0; f->generation++; }
        if (e->hwnd == f->movie_window) f->movie_window = 0u;
        if (e->hwnd == f->brief_window) { f->brief_window = 0; f->brief_wait = f->brief_ready = 0; scene(f, PAMIGA_CORE_PLAY); }
        for (i = 0u; i < 21u; i++) if (f->menu_item[i] == e->hwnd) f->menu_item[i] = 0u;
    }
#else
    (void)f; (void)e;
#endif
}
void pamiga_flow_probe(PamigaFlow *f, const ObsProbe *p)
{
#if CIV_OBSERVER
    if (f == NULL || p == NULL) return;
    if (p->phase == OBS_ENTER) {
        if (p->id == OBS_P_WaitForKeyOrClick && p->ra == 0x10e81256u) {
            f->brief_wait = 1; f->brief_ready = 0; f->generation++;
        } else if (site(p, OBS_P_CreateSequencePlayer, 0x11e000a5u)) {
            scene(f, PAMIGA_CORE_INTRO); f->intro_start_us = p->t_us; f->intro_skipped = 0;
        } else if (site(p, OBS_P_SetGameCursor, 0x11e008d7u)) {
            f->intro_skipped = 1; f->generation++;
        } else if (site(p, OBS_P_SeekSequence, 0x11e001aau)) {
            scene(f, PAMIGA_CORE_BIRTH); f->birth_start_us = p->t_us; f->birth_skipped = 0; f->world_done = 0;
        } else if (site(p, OBS_P_SetGameCursor, 0x11e0094eu)) {
            f->birth_skipped = 1; f->generation++;
        } else if (site(p, OBS_P_RunNewGameSetup, 0x11e0020au)) scene(f, PAMIGA_CORE_SETUP);
        else if (site(p, OBS_P_GR_DialogClose, 0x11e00217u)) scene(f, PAMIGA_CORE_PLAY);
        else if (p->id == OBS_P_MenuZ) {
            f->menu_kind = site(p, OBS_P_MenuZ, 0x11e00729u) ? PAMIGA_MENU_TITLE :
                           site(p, OBS_P_MenuZ, 0x10e80528u) ? PAMIGA_MENU_SETUP : PAMIGA_MENU_OTHER;
            f->menu_active = 1; f->menu_ready = 0; f->menu_selection = -1; f->menu_items = 0;
            f->menu_dialog = 0u; memset(f->menu_item, 0, sizeof f->menu_item); f->generation++;
        } else if (site(p, OBS_P_IsKeyPending, 0x12200aa5u)) poll_menu(f);
        else if (site(p, OBS_P_RunTextInputDialog, 0x10e8056fu)) {
            f->text_active = 1; f->text_ready = 0; f->edit_window = 0;
            f->setup.step = f->last_setup_step == PAMIGA_SETUP_TRIBE && f->last_setup_result == 0 ?
                                PAMIGA_SETUP_TRIBE_NAME : PAMIGA_SETUP_LEADER_NAME;
            f->generation++;
        } else if (site(p, OBS_P_LoadGameFromFileDialog, 0x11e00807u) ||
                   site(p, OBS_P_CustomizeWorldDialog, 0x11e00826u) ||
                   site(p, OBS_P_ShowHallOfFame, 0x11e00847u)) scene(f, PAMIGA_CORE_BRANCH);
    } else if (p->phase == OBS_EXIT) {
        if (site(p, OBS_P_FlushInputEvents, 0x10380c3du) && f->brief_wait) {
            OBS_AT_EXIT(OBS_P_FlushInputEvents);
            /* A dismissal posted during the initial flush would be discarded. */
            f->brief_ready = 1; f->generation++;
        } else if (p->id == OBS_P_WaitForKeyOrClick && p->ra == 0x10e81256u) {
            OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);
            f->brief_wait = f->brief_ready = 0; f->generation++;
        } else if (site(p, OBS_P_GR_DialogOpen, 0x11e006c5u)) {
            OBS_AT_EXIT(OBS_P_GR_DialogOpen);
            scene(f, PAMIGA_CORE_TITLE);
        } else if (p->id == OBS_P_MenuZ) {
            int result = signed_word(w16q_ret_ax());
            OBS_AT_EXIT(OBS_P_MenuZ);
            if (site(p, OBS_P_MenuZ, 0x11e00729u)) { f->title_choice = result; f->intro_skipped = 1; }
            else if (site(p, OBS_P_MenuZ, 0x10e80528u)) {
                f->last_setup_step = f->setup.step; f->last_setup_result = result;
                if (result >= 0) {
                    if (f->setup.step == PAMIGA_SETUP_DIFFICULTY) f->setup.difficulty = result;
                    else if (f->setup.step == PAMIGA_SETUP_COMPETITION) f->setup.competition = result;
                    else if (f->setup.step == PAMIGA_SETUP_TRIBE) {
                        int count = 7 - f->setup.competition;
                        f->custom = result == 0;
                        f->setup.tribe = result == 0 ? 0 : result <= count ? result : result - count + 8;
                    }
                }
            }
            f->menu_active = 0; f->menu_ready = 0; f->generation++;
        } else if (p->id == OBS_P_BeginWorldCreation) {
            OBS_AT_EXIT(OBS_P_BeginWorldCreation);
            f->world_done = 1; f->generation++;
        } else if (site(p, OBS_P_RunTextInputDialog, 0x10e8056fu)) {
            OBS_AT_EXIT(OBS_P_RunTextInputDialog);
            if (f->setup.step == PAMIGA_SETUP_TRIBE_NAME)
                memcpy(f->setup.tribe_name, f->setup.edit_text, sizeof f->setup.tribe_name);
            f->last_setup_step = -1; f->text_active = f->text_ready = 0; f->generation++;
        } else if (p->id == OBS_P_RunNewGameSetup || p->id == OBS_P_RunIntroAndTitleMenu) {
            OBS_AT_EXIT(OBS_P_RunNewGameSetup);
            OBS_AT_EXIT(OBS_P_RunIntroAndTitleMenu);
            scene(f, PAMIGA_CORE_PLAY);
        } else if (site(p, OBS_P_LoadGameFromFileDialog, 0x11e00807u)) {
            OBS_AT_EXIT(OBS_P_LoadGameFromFileDialog);
            if (signed_word(w16q_ret_ax()) == -1) scene(f, PAMIGA_CORE_TITLE);
        } else if (site(p, OBS_P_CustomizeWorldDialog, 0x11e00826u)) {
            OBS_AT_EXIT(OBS_P_CustomizeWorldDialog);
            if (w16q_ret_ax() != 0u) scene(f, PAMIGA_CORE_TITLE);
        } else if (site(p, OBS_P_ShowHallOfFame, 0x11e00847u)) {
            OBS_AT_EXIT(OBS_P_ShowHallOfFame);
            scene(f, PAMIGA_CORE_TITLE);
        }
    }
#else
    (void)f; (void)p;
#endif
}
