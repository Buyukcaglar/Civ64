#ifndef CIV_PAMIGA_BRIEFING_H
#define CIV_PAMIGA_BRIEFING_H
#include "pamiga_assets.h"
#include "pamiga_draw.h"
/* Native post-setup page, HUNK59 757b0..75948. State reads only inside the
 * observer guard. No core text, rules, random stream or audio is changed. */
int pamiga_briefing_draw(PamigaCanvas *canvas, const PamigaAssets *assets);
#endif
