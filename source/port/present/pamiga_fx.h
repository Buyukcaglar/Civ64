/* Pure native presentation work. No host clock, VM, input, I/O or RNG calls. */
#ifndef CIV_PAMIGA_FX_H
#define CIV_PAMIGA_FX_H
#include "pamiga_draw.h"
typedef struct PamigaDissolve {
    uint64_t start_us,cycles;
    uint32_t accepted;
    uint16_t state;
} PamigaDissolve;
uint64_t pamiga_fx_ticks(uint64_t now,uint64_t start);
/* Only the32 native RGB4 pens change. Each channel moves one nibble per
 * completed step; native6FF0A/7003C wait before loading that step. */
unsigned pamiga_fx_rgb4_steps(const uint8_t rgb[768]);
int pamiga_fx_rgb4_out(const uint8_t from[768],uint64_t ticks,unsigned step_ticks,uint8_t out[768]);
int pamiga_fx_rgb4_in(const uint8_t target[768],uint64_t ticks,unsigned step_ticks,uint8_t out[768]);
/* Native10CAA exact accepted-coordinate order/count. CPU pace is a nominal
 * 7.09379MHz68000 instruction-work model, not measured hardware timing;
 * see docs/amiga-timing-reveals.md. Source and destination must be320x200. */
void pamiga_dissolve_begin(PamigaDissolve *d,uint64_t start_us);
int pamiga_dissolve_advance(PamigaDissolve *d,PamigaCanvas *dst,const PamigaCanvas *target,uint64_t now);
#endif
