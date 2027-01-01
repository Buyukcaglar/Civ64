/*
 * psnes_profile.h - the SNES graphics profile (OPT-GFX-SNES-02/03, docs/snes-graphics-record.md 10, 11).
 *
 * The profile shows the startup in the SNES edition's graphics: the cartridge's own intro and Birth, run on a SNES
 * without its sound unit (psnes_machine.h) at their own pace (the user's rules 1 and 2), and the title menu and the
 * four setup questions in the SNES edition's own screens, in the core's order with the core's choices (rule 3). The
 * screens are the cartridge's: the profile runs its own copy of the game from the reset through the edition's menu
 * and setup to the start of its Birth (with the default choices; the Birth's names are those), keeps the picture
 * unit's state at each screen (the templates) and writes the core's entries into them with the screen's own font.
 * Every other scene shows the core's frame (the Windows profile's) until its SNES drawing exists (tasks -04..-06).
 *
 * The image: psnes_gfx_open, before the profiles are registered (civ64: with the SNES audio source, from the same
 * cartridge image); the profile is registered when it holds the pinned image. Portable C.
 */
#ifndef CIV_PSNES_PROFILE_H
#define CIV_PSNES_PROFILE_H
#include <stddef.h>
#include <stdint.h>

#include "host.h"
#include "profile.h"

/* Copies the pinned cartridge image (psnes_audio_pinned: the size, a copier header skipped, the SHA-256): 0, or -1
 * (no copy kept). A second call replaces the first's copy. */
int psnes_gfx_open(const uint8_t *image, size_t size);
void psnes_gfx_close(void);
int psnes_gfx_ready(void);
/* the preparation (record 11): 1 when the five screens and the Birth's start are kept, 0 while it runs (a slice at
 * each presentation tick, from the profile's reset), -1 before that reset, after a failure or without the image */
int psnes_gfx_prepared(void);
/* why the profile is not available ("The SNES files have not been located.") */
const char *psnes_message(void);

extern const PresentProfile psnes_profile;

enum { PSNES_VIEW_CORE = 0, PSNES_VIEW_INTRO, PSNES_VIEW_MENU, PSNES_VIEW_BIRTH, PSNES_VIEW_SETUP, PSNES_VIEW_PLAY,
       PSNES_VIEW_CITY,                /* CITY: the edition's city page (psnes_city.h) over the whole frame */
       PSNES_VIEW_BUILD,               /* BUILD: its build list over the core's production list (psnes_production.h) */
       PSNES_VIEW_NAME,                /* NAME: its city name page over the core's city name dialog (psnes_name.h) */
       PSNES_VIEW_CITYVIEW,            /* CITYVIEW: its city picture over the core's city view (psnes_cityview.h) */
       PSNES_VIEW_SCENE,               /* SCENE: its city scenes run on a machine over the core's (psnes_scene.h) */
       PSNES_VIEW_REPORT,              /* REPORT: its advisor pages over the core's report window (psnes_report.h) */
       PSNES_VIEW_LEADER,              /* LEADER: its diplomacy screen on a machine over the core's (psnes_leader.h) */
       PSNES_VIEW_INFO,                /* INFO: its World reports' pages over the core's report window (psnes_info.h) */
       PSNES_VIEW_PEDIA,               /* PEDIA: its Civilopedia pages over the core's (psnes_pedia.h) */
       PSNES_VIEW_QUIZ,                /* QUIZ: the quiz in its advance page's layout (psnes_quiz.h) */
       PSNES_VIEW_ENDING };            /* ENDING: its endings run on a machine over the core's (psnes_ending.h) */
int psnes_view(void);
/* 1 when the profile can show a slot page (psnes_slots.h) now: save (1) over the play map or on the title menu's
 * backdrop, load (0) on that backdrop */
int psnes_slots_page_ok(int save);
/* 1 while the visible frame is one of the edition's own pages (the intro, menu, Birth and setup views, the city
 * page; not the play view, laid out as the core's frame) */
int psnes_startup_frame(void);

/* the filter stage (input.h; the guarded sync only): returns events, never posts them */
void psnes_input_reset(void);
int psnes_input_owned(const HostEvent *event);
int psnes_input_filter(const HostEvent *event, HostEvent *out, int max);
int psnes_input_release(HostEvent *out, int max);
/* MODERN-30 (tests/test_input.c): 1 when the message box over the core's dialog may look at event e, with view the
 * profile's (psnes_view's) and snes_visible whether the SNES graphics show: a press only while they show (a hidden
 * profile's view follows the core, and took the other graphics' clicks in the core's MenuZ boxes), a release always,
 * never an event in the SNES pages' own frame (PI_FRAME_SNES) or outside the play view.  Pure. */
int psnes_dialog_input(int snes_visible, int view, const HostEvent *e);
#endif
