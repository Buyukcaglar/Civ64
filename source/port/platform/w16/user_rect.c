/*
 * user_rect.c - USER rectangle helpers of the Win16 emulation (portable C; prompt 5.5): SetRect,
 * OffsetRect, InflateRect and PtInRect on Win16 RECTs (four signed 16-bit fields left, top,
 * right, bottom) in emulated memory.
 *
 * Platform facts (inferred, Windows 3.1 SDK reference): the three setters return nothing in
 * Win16 and do 16-bit arithmetic (sums wrap); PtInRect is TRUE when left <= x < right and
 * top <= y < bottom (a point on the left or top edge is inside, one on the right or bottom edge
 * is not), with the POINT passed by value as one 32-bit word (x low, y high).
 */
#include "vm.h"
#include "w16_api.h"

static int16_t rd(vptr_t r, uint32_t i)
{
    return mem_rds16(fp_add(r, 2u * i));
}

static void wr(vptr_t r, uint32_t i, int32_t v)
{
    mem_wr16(fp_add(r, 2u * i), (uint16_t)((uint32_t)v & 0xFFFFu));
}

void w16_SetRect(vptr_t lprc, int16_t nLeft, int16_t nTop, int16_t nRight, int16_t nBottom)
{
    wr(lprc, 0u, nLeft);
    wr(lprc, 1u, nTop);
    wr(lprc, 2u, nRight);
    wr(lprc, 3u, nBottom);
}

void w16_OffsetRect(vptr_t lprc, int16_t x, int16_t y)
{
    wr(lprc, 0u, (int32_t)rd(lprc, 0u) + x);
    wr(lprc, 1u, (int32_t)rd(lprc, 1u) + y);
    wr(lprc, 2u, (int32_t)rd(lprc, 2u) + x);
    wr(lprc, 3u, (int32_t)rd(lprc, 3u) + y);
}

void w16_InflateRect(vptr_t lprc, int16_t xAmt, int16_t yAmt)
{
    wr(lprc, 0u, (int32_t)rd(lprc, 0u) - xAmt);
    wr(lprc, 1u, (int32_t)rd(lprc, 1u) - yAmt);
    wr(lprc, 2u, (int32_t)rd(lprc, 2u) + xAmt);
    wr(lprc, 3u, (int32_t)rd(lprc, 3u) + yAmt);
}

int16_t w16_PtInRect(vptr_t lprc, uint32_t pt)
{
    int16_t x = vm_s16(pt & 0xFFFFu);
    int16_t y = vm_s16(pt >> 16);
    return (int16_t)(x >= rd(lprc, 0u) && x < rd(lprc, 2u) && y >= rd(lprc, 1u) && y < rd(lprc, 3u));
}
