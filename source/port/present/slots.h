/*
 * slots.h - the DOS Save/Load slot screens in place of the host's file chooser (extension SL; the user's direction
 * of 2026-10-16; present/dos/pdos_scn_slots.h).  The back ends' host_choose_file runs the modal loop (only they may
 * poll host events); this bridge keeps the presentation's side inside the observer's guard (W16_OBS_IN_OTHER,
 * W16_OBS_OTHER_COMMAND, as a harness command):
 *
 *   if (present_slots_begin(save)) {          the DOS profile is visible at row 4's or row 29's chooser: drawn
 *       loop: present_slots_tick()            the presentation tick, unthrottled; PRESENT_SLOTS_SWITCHED when the
 *                                             Windows graphics became visible (the host's chooser follows, in the
 *                                             same chooser call)
 *             present_slots_event(&ev, name)  each host event (as the arrival stage stamped it): GOING, CHOSEN
 *                                             (name: the 8.3 file) or CANCELLED
 *       present_slots_end();
 *   }
 *
 * HOST_EV_QUIT is not given to the screen: the back end ends the loop (cancelled) and keeps the event for the core.
 * The keys are converted to the DOS keys R:1D05:0031 reads (R:1D05:0AC9: an ASCII byte, or the scan code for a key
 * without one): Up and Down, Return and Space, Escape, Alt+H and Alt+V (Alt from VK_MENU's press and release, as
 * the arrival stage delivers them), every other key with a character its hotkey byte, F1..F12 and the movement
 * keys the byte 0; modifiers and the keys without a BIOS code are ignored.  Mouse events use their N point
 * (HostEvent.frame PI_FRAME_N), any other frame is no row.  Under CIV_OBSERVER 0 nothing is shown (begin 0).
 * Portable C (DESIGN.md 1).
 */
#ifndef CIV_PRESENT_SLOTS_H
#define CIV_PRESENT_SLOTS_H

#include "host.h"

enum { PRESENT_SLOTS_CANCELLED = -1, PRESENT_SLOTS_GOING = 0, PRESENT_SLOTS_CHOSEN = 1,
       PRESENT_SLOTS_SWITCHED = 2 };

/* save 0: Open, 1: Save As. DOS, Amiga, Atari ST and SNES (psnes_slots.h) have independent native presentations.
   1: the selected slot screen takes input, 0: the host's chooser. */
int present_slots_begin(int save);
/* one host event: PRESENT_SLOTS_GOING, _CHOSEN (name) or _CANCELLED */
int present_slots_event(const HostEvent *ev, char name[13]);
/* Consumed native chooser keys retain ownership after its synchronous loop
 * closes, until the ordinary dispatcher observes their physical release. */
int present_slots_key_filter(const HostEvent *event);
/* Raw paired releases observed inside the synchronous native chooser are
 * returned to the ordinary dispatcher, never posted directly by this bridge. */
int present_slots_release(HostEvent *out,int max);
/* Native same-window chooser entry flushes pre-opening keyboard actions,
 * cleans up their ups, then blocks delivered physical holds until actual up.
 * Non-key queued events and the DOS host-focus policy remain unchanged. */
int present_slots_native(void);
int present_slots_entry_event(const HostEvent *event);
void present_slots_entry_finish(void);
/* Full presentation/arrival reset only; ordinary chooser close preserves holds. */
void present_slots_reset(void);
/* the presentation tick (present_tick_flush at the virtual time): PRESENT_SLOTS_GOING, or _SWITCHED when the
   visible profile leaves the slot screen's profile (the host chooser follows) */
int present_slots_tick(void);
/* the chooser call ends (the screen stays until the chooser's exit probe) */
void present_slots_end(void);

#endif /* CIV_PRESENT_SLOTS_H */
