#include "present.h"
/* The clock bridge itself must read raw VM time, even in the Atari namespace. */
#ifdef CIV_ATARI_ST
#undef w16q_now_us
#endif
#include "w16_obs.h"
#include "pamiga_clock.h"
uint64_t pamiga_animation_time(uint64_t virtual_now_us)
{
    return present_animation_time(virtual_now_us);
}
uint64_t pamiga_now_us(void)
{
#if CIV_OBSERVER
    return present_animation_time(w16q_now_us());
#else
    return present_animation_time(0);
#endif
}
