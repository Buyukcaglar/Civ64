/*
 * psnes_production.h - the SNES graphics' build list: the observer bridge (OPT-GFX-SNES-04;
 * docs/snes-graphics-record.md 21).
 *
 * While the core's production list (ChooseCityProduction 1170:05CA, dialog template 140: its list control 104, OK
 * 101, Cancel 102, Help 103) is the active window, the profile shows the edition's production change page
 * (psnes_build_draw, psnes_city.h) instead of the core's dialog.  The items are the core's (its signed production
 * codes and its labels' turns and attack/defence/moves, read when its modal loop starts); a choice is made in the
 * core's own list and confirmed with its own buttons (pamiga_production.c's steps).  Nothing of the core is written.
 * Portable C; the observer parts under CIV_OBSERVER only.
 */
#ifndef CIV_PSNES_PRODUCTION_H
#define CIV_PSNES_PRODUCTION_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_city.h"

void psnes_production_reset(void);
void psnes_production_event(const ObsEvent *e);
void psnes_production_probe(const ObsProbe *p);
/* 1 while the core's production list is the active window with its items read */
int psnes_production_ready(void);
const PsnesBuildList *psnes_production_list(void);
/* changes whenever the list or its chosen item or first line changes */
uint32_t psnes_production_generation(void);
/* the page's input (PI_FRAME_SNES points): Up, Down, Page Up, Page Down, Home and End choose, Enter, Space or a
 * click on a line build it, a line's "H" or F1 the core's help on it, Escape, Backspace or the right button (the
 * edition's B) the core's Cancel; returns no events (the core's steps follow in psnes_production_release) */
int psnes_production_filter(const HostEvent *e, HostEvent *out, int max);
/* the queued choice's next step: the core's list focused, its selection moved to the item, its button clicked */
int psnes_production_release(HostEvent *out, int max);
#endif
