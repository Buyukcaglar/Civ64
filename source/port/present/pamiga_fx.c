#include <stddef.h>
#include <string.h>
#include "pamiga_fx.h"
uint64_t pamiga_fx_ticks(uint64_t now,uint64_t start){return now>=start?(now-start)/20000u:0;}
unsigned pamiga_fx_rgb4_steps(const uint8_t rgb[768])
{
#ifdef CIV_ATARI_ST
    /* No Atari scene calls _VBfade/_SetPalettes/_SetColors. Its hardware
     * palette is fixed; imported Amiga transitions must add no input wait. */
    (void)rgb;return 0;
#else
    unsigned i,n=0;if(!rgb)return 0;
    for(i=0;i<96;i++)if(rgb[i]/17u>n)n=rgb[i]/17u;return n;
#endif
}
int pamiga_fx_rgb4_out(const uint8_t from[768],uint64_t ticks,unsigned step_ticks,uint8_t out[768])
{
#ifdef CIV_ATARI_ST
    (void)ticks;(void)step_ticks;
    if(!from||!out)return 0;memcpy(out,from,768);return 1;
#else
    unsigned i,n=step_ticks?(ticks/step_ticks>15?15:(unsigned)(ticks/step_ticks)):15;
    if(!from||!out)return 0;memcpy(out,from,768);
    for(i=0;i<96;i++){unsigned v=from[i]/17u;out[i]=(uint8_t)((v>n?v-n:0)*17u);}
    return n>=pamiga_fx_rgb4_steps(from);
#endif
}
int pamiga_fx_rgb4_in(const uint8_t target[768],uint64_t ticks,unsigned step_ticks,uint8_t out[768])
{
#ifdef CIV_ATARI_ST
    (void)ticks;(void)step_ticks;
    if(!target||!out)return 0;memcpy(out,target,768);return 1;
#else
    unsigned i,n=step_ticks?(ticks/step_ticks>15?15:(unsigned)(ticks/step_ticks)):15;
    if(!target||!out)return 0;memcpy(out,target,768);
    for(i=0;i<96;i++){unsigned v=target[i]/17u;out[i]=(uint8_t)((v<n?v:n)*17u);}
    return n>=pamiga_fx_rgb4_steps(target);
#endif
}
void pamiga_dissolve_begin(PamigaDissolve *d,uint64_t start)
{if(d){memset(d,0,sizeof *d);d->state=1;d->start_us=start;}}
int pamiga_dissolve_advance(PamigaDissolve *d,PamigaCanvas *dst,const PamigaCanvas *target,uint64_t now)
{
    uint64_t elapsed,budget;int changed=0;
    if(!d||!dst||!target||!dst->pixels||!target->pixels||dst->width!=320||dst->height!=200||
       target->width!=320||target->height!=200)return 0;
    elapsed=now>=d->start_us?now-d->start_us:0;
    /* A completed loop needs <50million nominal clocks. Saturating the time
     * before multiplication avoids overflow after long suspended sessions. */
    if(elapsed>10000000u)elapsed=10000000u;
#ifdef CIV_ATARI_ST
    /* Atari _FadePage 68238..68270: interleaved four-plane masks, no divide.
     * Nominal8MHz instruction budget; shifter/bus contention is unmeasured. */
    budget=elapsed*8000000u/1000000u;
#else
    budget=elapsed*7093790u/1000000u;
#endif
    while(d->accepted<65536u) {
        uint16_t state=d->state;
#ifdef CIV_ATARI_ST
        unsigned cost=242;
        if(d->accepted==65535u)cost+=4; /* final DBF expires instead of branching */
#else
        unsigned cost=706;
#endif
        /*706 fixed clocks:10CD4/10CE4..10D60, with320-pixel40-byte
         * plane stride, DIVU immediate maximum144 clocks and MOVEM/EA costs.
         * LFSR branch/rejection work is charged separately for every state.
         * This excludes ChipRAM/DMA/bus waits and is explicitly an estimate. */
        do {
            int carry=state&1u;state=(uint16_t)(state>>1);if(carry)state^=0xb400u;
            cost+=(unsigned)(8+(carry?16:10)+8+(state>=64000u?10:8));
        }while(state>=64000u);
        if(d->cycles+cost>budget)break;
        d->cycles+=cost;d->state=state;d->accepted++;
        dst->pixels[state]=target->pixels[state];changed=1;
    }
    if(changed){PresentRect r={0,0,320,200};present_rect_union(&dst->dirty,&r);}
    return d->accepted==65536u;
}
