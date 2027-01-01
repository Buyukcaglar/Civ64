#ifndef CIV_PAMIGA_CLOCK_H
#define CIV_PAMIGA_CLOCK_H
#include <stdint.h>
/* One clock domain for origins, animation advancement and input deadlines.
 * Live hosts use their pause-aware presentation clock; headless callers retain
 * deterministic explicit emulated time. Neither helper advances game time. */
uint64_t pamiga_animation_time(uint64_t virtual_now_us);
uint64_t pamiga_now_us(void);
#endif
