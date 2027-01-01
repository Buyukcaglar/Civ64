/* Amiga startup composition, reconstructed from game HUNK 48, synthetic
 * 0x65000..0x659f8. See docs/amiga-graphics-port.md for timing limits.
 * Pure presentation; the caller supplies elapsed PAL VBlank ticks. */
#ifndef CIV_PAMIGA_INTRO_H
#define CIV_PAMIGA_INTRO_H
#include "pamiga_assets.h"
#include "pamiga_draw.h"
#include "pamiga_fx.h"

typedef struct PamigaIntro {
    const PamigaAssets *assets;       /* borrowed for this object's lifetime */
    PamigaCanvas canvas, band, target;
    PamigaDissolve dissolve;
    const AmigaImage *birth[2], *logo;
    const uint8_t *credit;
    uint32_t credit_length;
    unsigned next_credit;
#ifdef CIV_ATARI_ST
    uint32_t credit_offset;
#endif
    int position, strips, finished, dissolving;
} PamigaIntro;
enum { PAMIGA_INTRO_REVEAL = 3463, PAMIGA_INTRO_STRIPS = 80,
       PAMIGA_INTRO_HOLD = 500, PAMIGA_INTRO_END = 4043 };
/* Fresh/freed owner required; assets must remain open. */
int pamiga_intro_init(PamigaIntro *intro, const PamigaAssets *assets);
void pamiga_intro_free(PamigaIntro *intro);
void pamiga_intro_reset(PamigaIntro *intro);
/* Monotonic elapsed PAL50 ticks. Tick3463 is69.26s. The user's PAL policy
 * also maps the CPU-work dissolve to microseconds. Hidden/visible share time. */
void pamiga_intro_advance(PamigaIntro *intro, uint64_t elapsed_ticks);
/* Completes to the original black background plus transparent logo. Does not
 * post input, select a title action, change the core, or advance any clock. */
void pamiga_intro_finish(PamigaIntro *intro);
#endif
