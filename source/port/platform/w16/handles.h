/*
 * handles.h - deterministic per-kind handle pools of the Win16 emulation (DESIGN.md 3.6).
 * Portable C.
 *
 * A pool hands out the even, non-zero 16-bit values first, first + 2, ..., first + 2(count-1).
 * Policy (review finding B2, the same rule as the selector allocator): never-used values first,
 * in ascending order; after that the value released longest ago (first in, first out), so a
 * stale handle stays invalid for as long as possible.  An exhausted pool returns 0.  The
 * original numeric values are unknown (fidelity register: "original numeric value unknown; port
 * scheme").
 */
#ifndef CIV_HANDLES_H
#define CIV_HANDLES_H

#include <stdint.h>

#define W16_POOL_MAX 8192u

typedef struct W16HandlePool {
    uint16_t first;                       /* first handle value (even, non-zero) */
    uint16_t count;                       /* number of values (<= W16_POOL_MAX) */
    uint16_t next_new;                    /* index of the next never-used value */
    uint16_t head;                        /* release queue: oldest entry */
    uint16_t queued;                      /* entries in the release queue */
    uint32_t releases;                    /* values released so far */
    uint8_t state[W16_POOL_MAX];          /* 0 never used, 1 live, 2 released */
    uint16_t queue[W16_POOL_MAX];         /* released indices in release order (ring) */
} W16HandlePool;

/* pool ranges (DESIGN 3.6; all values below 0x8000, so signed 16-bit compares see them
 * positive) */
#define W16_HWND_FIRST 0x2000u            /* HWND and HMENU (USER objects): 2,048 values */
#define W16_HWND_COUNT 2048u
#define W16_HDC_FIRST 0x3000u             /* HDC: 2,048 values */
#define W16_HDC_COUNT 2048u
#define W16_GDI_FIRST 0x4000u             /* pens, brushes, fonts, bitmaps, palettes, regions */
#define W16_GDI_COUNT 8192u
#define W16_STOCK_FIRST 0x0E00u           /* stock objects: 0x0E00 + 2*index, never released */
#define W16_TIMER_FIRST 0x0002u           /* window-less timer ids (SetTimer with hwnd 0) */
#define W16_TIMER_COUNT 128u

void hpool_init(W16HandlePool *p, uint16_t first, uint16_t count);
uint16_t hpool_alloc(W16HandlePool *p);   /* 0: exhausted */
int hpool_free(W16HandlePool *p, uint16_t h);   /* 0, or -1 if h is not live in this pool */
int hpool_live(const W16HandlePool *p, uint16_t h);

#endif /* CIV_HANDLES_H */
