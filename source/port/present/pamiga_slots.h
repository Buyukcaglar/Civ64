#ifndef CIV_PAMIGA_SLOTS_H
#define CIV_PAMIGA_SLOTS_H
#include "pamiga_assets.h"
#include "pamiga_ui.h"
#include "host.h"
struct ObsProbe;
enum { PAMIGA_SLOTS_NONE=0,PAMIGA_SLOTS_LOAD=1,PAMIGA_SLOTS_SAVE=2 };
int pamiga_slots_init(const PamigaAssets *assets);
void pamiga_slots_free(void);
void pamiga_slots_reset(void);
void pamiga_slots_probe(const struct ObsProbe *probe);
int pamiga_slots_pending(void);
int pamiga_slots_open(void);
/* Matches PRESENT_SLOTS_GOING/CHOSEN/CANCELLED. Called under observer guard. */
int pamiga_slots_input(const HostEvent *event,char name[13]);
/* Keep consumed physical keys owned through chooser close/reopen. Called by
 * the ordinary input dispatcher when the synchronous chooser is not polling. */
int pamiga_slots_key_filter(const HostEvent *event);
void pamiga_slots_close(void);
int pamiga_slots_live(void);
/* Cached accessor: no core/host reads, valid until the chooser exit probe. */
PamigaCanvas *pamiga_slots_canvas(void);
#endif
