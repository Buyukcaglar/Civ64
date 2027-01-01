/* Amiga Birth artwork driven by the Windows Birth's semantic progress. */
#ifndef CIV_PAMIGA_BIRTH_H
#define CIV_PAMIGA_BIRTH_H
#include "pamiga_assets.h"
#include "pamiga_draw.h"
#include "bs/pbs_view.h" /* shared timing table only; no DOS image/store access */
struct ObsProbe;
typedef struct PamigaBirth {
    const PamigaAssets *assets;
    PamigaCanvas canvas;
    const AmigaImage *picture[9], *palette[9];
    const uint8_t *line[45];
    uint32_t length[45];
    unsigned line_picture[45];
    PbsWarp warp;
    uint32_t movie;
    int active, valid, held, finished, drawn;
    int32_t warp_frame, rendered_frame;
} PamigaBirth;
int pamiga_birth_init(PamigaBirth *birth, const PamigaAssets *assets);
void pamiga_birth_free(PamigaBirth *birth);
void pamiga_birth_reset(PamigaBirth *birth);
/* Guarded callback, before flow. Seek resets and snapshots the script; do not
 * reset again when the flow changes to Birth. */
void pamiga_birth_probe(PamigaBirth *birth, const struct ObsProbe *probe);
/* Guarded advance. Returns canvas admission. ticks/world_done are retained for
 * caller compatibility; Windows progress exclusively controls completion. */
int pamiga_birth_advance(PamigaBirth *birth, uint64_t ticks, int world_done);
#endif
