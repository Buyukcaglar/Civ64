#ifndef CIV_PAMIGA_PALACE_H
#define CIV_PAMIGA_PALACE_H
#include "pamiga_assets.h"
#include "pamiga_ui.h"
#include "host.h"
#include "dos/pdos_scn_palace.h"
struct ObsProbe;
struct ObsEvent;
typedef struct PamigaPalace {
    PamigaCanvas canvas,base,prior;
    PamigaMenu king,prompt;
    const PamigaAssets *assets;
} PamigaPalace;
int pamiga_palace_init(PamigaPalace *palace,const PamigaAssets *assets);
void pamiga_palace_free(PamigaPalace *palace);
void pamiga_palace_reset(void);
void pamiga_palace_probe(PamigaPalace *palace,const struct ObsProbe *probe);
void pamiga_palace_event(const struct ObsEvent *event);
/* Advance private native reveal/fade work at the supplied presentation time.
 * Call only from the guarded profile advance path, before ready/admission. */
void pamiga_palace_advance(PamigaPalace *palace,uint64_t now);
int pamiga_palace_ready(void);
int pamiga_palace_pointer_hidden(void);
int pamiga_palace_owned(const HostEvent *event);
int pamiga_palace_filter(PamigaPalace *palace,const HostEvent *event,HostEvent *out,int max);
int pamiga_palace_release(PamigaPalace *palace,HostEvent *out,int max);
/* Pure composition into caller-owned canvases; never alters interactive state.
 * The caller supplies an already captured palace state. */
int pamiga_palace_render(PamigaPalace *palace,const PdosPalaceState *state,int alt_sky);
#endif
