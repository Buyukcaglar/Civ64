#ifndef CIV_PAMIGA_PROFILE_H
#define CIV_PAMIGA_PROFILE_H
#include "pamiga_assets.h"
#include "pamiga_flow.h"
#include "profile.h"
#include "host.h"
#include "pamiga_play.h"
#include "pamiga_city.h"
#include "pamiga_dialog.h"
#include "pamiga_production.h"
#include "pamiga_aerial.h"
#include "pamiga_pedia.h"
#include "pamiga_reports.h"
#include "pamiga_space.h"
#include "pamiga_palace.h"
#include "pamiga_diplomacy.h"
#include "pamiga_ending.h"
#include "pamiga_world.h"
#include "pamiga_modal.h"
enum { PAMIGA_VIEW_CORE = 0, PAMIGA_VIEW_INTRO, PAMIGA_VIEW_TITLE, PAMIGA_VIEW_BIRTH, PAMIGA_VIEW_SETUP,
       PAMIGA_VIEW_PLAY, PAMIGA_VIEW_BRIEFING, PAMIGA_VIEW_CITY, PAMIGA_VIEW_DIALOG, PAMIGA_VIEW_PRODUCTION,
       PAMIGA_VIEW_AERIAL, PAMIGA_VIEW_PEDIA, PAMIGA_VIEW_REPORT, PAMIGA_VIEW_SPACE, PAMIGA_VIEW_PALACE,
       PAMIGA_VIEW_DIPLOMACY,PAMIGA_VIEW_ENDING,PAMIGA_VIEW_WORLD,PAMIGA_VIEW_MODAL,PAMIGA_VIEW_SLOTS,
       PAMIGA_VIEW_HANDOFF };
/* Startup only, before observer registration. Owns an immutable asset store. */
int pamiga_open(PamigaRead read, void *context);
void pamiga_close(void);
const char *pamiga_message(void);
extern const PresentProfile pamiga_profile;
const PamigaFlow *pamiga_flow(void);
int pamiga_view(void);
int pamiga_in_play(void);
/* Cached displayed-frame origin, including retained startup snapshots. */
int pamiga_startup_frame(void);
/* MODERN-47 (present.c's popup layer): the page a view other than the play page shows (its city, dialogs, reports,
 * Civilopedia, ...): 1 a page of its own (the frame is the page: *r the whole frame), 2 a page over a captured play
 * page (*r its rectangle in the frame), 0 none (the play page, the core's frame, the menus the page tracks). */
int pamiga_page_rect(PresentRect *r);
/* MODERN-56 (present.c's tool windows' layer): on the play page, its minimap (tf[0]) and status panel (tf[1]) in the
 * frame (the page): their count; 0 elsewhere (both empty) */
int pamiga_tool_rects(PresentRect tf[2]);
/* Cached only; safe at host input arrival outside the observer guard. */
int pamiga_handoff_active(void);
const PamigaMenu *pamiga_menu(void);
void pamiga_select(int row);
int pamiga_selected(void);
void pamiga_skip(void);
int pamiga_birth_complete(void);
PamigaPlay *pamiga_play(void);
PamigaCity *pamiga_city(void);
PamigaDialog *pamiga_dialog(void);
PamigaProduction *pamiga_production(void);
PamigaPedia *pamiga_pedia(void);
PamigaReports *pamiga_reports(void);
PamigaSpace *pamiga_space(void);
PamigaPalace *pamiga_palace(void);
PamigaDiplomacy *pamiga_diplomacy(void);
PamigaEnding *pamiga_ending(void);
PamigaWorld *pamiga_world(void);
PamigaModal *pamiga_modal(void);
/* Guarded filter stage only: returns events, never posts them. */
void pamiga_input_reset(void);
int pamiga_input_owned(const HostEvent *event);
/* Translate only the routed owner's shown page; stale releases lose capture. */
int pamiga_input_local(int view,const HostEvent *event,HostEvent *local);
int pamiga_input_filter(const HostEvent *event, HostEvent *out, int max);
int pamiga_input_release(HostEvent *out, int max);
#endif
