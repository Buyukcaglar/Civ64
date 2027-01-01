/* Read-only bridge from the existing Win16 core to the Amiga presentation.
 * Core call sites are the same ones already observed by the DOS profile.
 * No DOS assets, DOS timing or DOS presentation state are required. */
#ifndef CIV_PAMIGA_FLOW_H
#define CIV_PAMIGA_FLOW_H
#include "pamiga_setup.h"
struct ObsEvent;
struct ObsProbe;
enum PamigaCoreScene { PAMIGA_CORE_BOOT = 0, PAMIGA_CORE_INTRO, PAMIGA_CORE_TITLE,
                       PAMIGA_CORE_BIRTH, PAMIGA_CORE_SETUP, PAMIGA_CORE_PLAY,
                       PAMIGA_CORE_BRANCH, PAMIGA_CORE_BRIEFING };
enum { PAMIGA_MENU_NONE = 0, PAMIGA_MENU_TITLE, PAMIGA_MENU_SETUP, PAMIGA_MENU_OTHER };
typedef struct PamigaFlow {
    int scene, menu_kind, menu_active, menu_ready, menu_selection, menu_items;
    int text_active, text_ready, title_choice, intro_skipped, birth_skipped, world_done;
    int last_setup_step, last_setup_result, custom;
    uint16_t menu_dialog, menu_item[21], edit_window, movie_window;
    uint16_t brief_window;
    int brief_wait, brief_ready;
    uint32_t generation, menu_polls;
    uint64_t intro_start_us, birth_start_us, edit_time_us;
    PamigaSetupView setup;
} PamigaFlow;
void pamiga_flow_reset(PamigaFlow *flow);
void pamiga_flow_event(PamigaFlow *flow, const struct ObsEvent *event);
void pamiga_flow_probe(PamigaFlow *flow, const struct ObsProbe *probe);
#endif
