/*
 * handles.c - deterministic per-kind handle pools (see handles.h).  Portable C.
 */
#include <string.h>

#include "handles.h"
#include "w16_obs.h"

void hpool_init(W16HandlePool *p, uint16_t first, uint16_t count)
{
    memset(p, 0, sizeof *p);
    p->first = first;
    p->count = (uint16_t)(count > W16_POOL_MAX ? W16_POOL_MAX : count);
}

static int hpool_index(const W16HandlePool *p, uint16_t h)
{
    uint32_t d;
    if (h < p->first || ((uint32_t)(h - p->first) & 1u) != 0u) {
        return -1;
    }
    d = (uint32_t)(h - p->first) >> 1;
    return d < p->count ? (int)d : -1;
}

uint16_t hpool_alloc(W16HandlePool *p)
{
    uint16_t i;
    W16_OBS_FORBID_ALLOC("handle allocation");
    if (p->next_new < p->count) {
        i = p->next_new++;
    } else if (p->queued != 0u) {
        i = p->queue[p->head];
        p->head = (uint16_t)((p->head + 1u) % p->count);
        p->queued--;
    } else {
        return 0;
    }
    p->state[i] = 1u;
    return (uint16_t)(p->first + 2u * i);
}

int hpool_free(W16HandlePool *p, uint16_t h)
{
    int i = hpool_index(p, h);
    if (i < 0 || p->state[i] != 1u) {
        return -1;
    }
    p->state[i] = 2u;
    p->queue[(p->head + p->queued) % p->count] = (uint16_t)i;
    p->queued++;
    p->releases++;
    return 0;
}

int hpool_live(const W16HandlePool *p, uint16_t h)
{
    int i = hpool_index(p, h);
    return i >= 0 && p->state[i] == 1u;
}
