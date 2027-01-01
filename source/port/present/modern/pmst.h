/*
 * pmst.h - the Modern profile's own startup screens (MODERN-16; docs/modern-civ1re-conformance.md).
 *
 * The user's direction of 2026-11-03: the Modern graphics follow the accepted Civ1RE Modern implementation for the
 * screens Civ1RE made: the full-screen Intro (the panorama's pan, the twenty credits, the title's reveal and the
 * dissolve, about 73 s, ended by any key or click), the title menu, the five setup and name pages with the ruler's
 * portrait of the selected tribe changing with the selection, the Birth's eight scenes and the first briefing, on a
 * 1280 x 800 canvas fitted into the window, with the pack's art (its `startup` section).
 *
 * As the DOS, Birth-synchronisation and SNES screens do, the screens own only the presentation: the core keeps its
 * rules, RNG and choices, and runs its own intro, menus, Birth, dialogs and briefing concurrently, unseen.  The
 * screens follow the core through the observer (PamigaFlow) and hand the player's choices to it as the clicks and
 * keys the core's own dialogs take (an item and OK, Go Back, the name's keys to its EDIT, the briefing's key).  No
 * presentation clock touches the core; without input nothing is posted (P0).  While Modern is on and the Windows
 * profile visible, the Windows profile's frame is this module's (profile_win.c), and Modern's compositor rests.
 * Portable C.
 */
#ifndef CIV_PRESENT_MODERN_PMST_H
#define CIV_PRESENT_MODERN_PMST_H

#include <stdint.h>

#include "frame.h"
#include "host.h"
#include "profile.h"

struct ObsEvent;
struct ObsProbe;

void pmst_reset(void);
/* the observer's deliveries (present.c's listeners) */
void pmst_on_event(const struct ObsEvent *e);
void pmst_on_probe(const struct ObsProbe *p);
/* the presentation tick, visible or not: the art's preparation (a step a tick), the Intro's clock, the screens */
void pmst_advance(uint64_t now_us);
/* 1 while the Windows profile shows this module's frame */
int pmst_shown(void);
/* MODERN-18: 1 while the Birth shows and the core still makes its world (present.c paces the shows then) */
int pmst_world_making(void);
/* 1 once after pmst_shown changed (present.c redraws the whole client, as a switch does) */
int pmst_take_switch(void);
const PresentFrame *pmst_frame(PresentRect *damage);
const PresentFrame *pmst_peek(void);
/* the pointer: hidden during the Intro and the Birth (Civ1RE's cinematic frames have none); 0 the game's */
int pmst_cursor(PresentCursor *out, int *changed);
/* the filter stage (input.c): the events this module takes, translates or passes */
int pmst_input_owned(const HostEvent *e);
int pmst_input_filter(const HostEvent *e, HostEvent *out, int max);
int pmst_input_release(HostEvent *out, int max);
/* MODERN-17: a key or click on its way to the core (present_input_filter, every event): while the core's intro plays
 * and these screens are not shown, it ends the Modern Intro too (Civ1RE's global skip: one skip ends every
 * edition's intro, EV-111) */
void pmst_note_input(const HostEvent *e);
/* MODERN-17: the Load and Save pages, present/slots.c's back end while Modern's screens can show: the chooser being
 * entered (1 Load, 2 Save, 0 none); open (1, or 0: the host's chooser); one event (PRESENT_SLOTS_GOING, _CHOSEN with
 * name, _CANCELLED); a key the page took, until its release; live; closed */
int pmst_slots_pending(void);
int pmst_slots_open(void);
int pmst_slots_input(const HostEvent *e, char name[13]);
int pmst_slots_key_filter(const HostEvent *e);
int pmst_slots_live(void);
void pmst_slots_close(void);
/* a key press these screens took or passed, until its release (present/slots.c: a key held into the chooser) */
int pmst_key_held(const HostEvent *e);
/* the Intro ended at the menu, the presentation alone (the harness's `modernstartup skip`; the core is not told) */
void pmst_skip_intro(void);
/* one line for the run's diagnostics */
const char *pmst_diag(void);
/* MODERN-23: the screen these screens show, by name ("intro", "menu", "birth", "page", "brief", ...), or "game" while
 * they show none (the speed log's V lines: a skip's time) */
const char *pmst_view_name(void);

#endif /* CIV_PRESENT_MODERN_PMST_H */
