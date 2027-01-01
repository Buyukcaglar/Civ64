/*
 * kernel_mem.c - KERNEL global memory of the Win16 emulation (portable C; DESIGN.md 3.1, 3.6;
 * prompt 5.5 "Global memory"): GlobalAlloc, GlobalLock, GlobalUnlock, GlobalFree, GlobalHandle
 * and GlobalSize over the vm block allocator.
 *
 * Handles are the block's first selector + 2 (vm_block_alloc), so the selector policy of
 * DESIGN 3.1 is also the handle policy.  GlobalLock returns sel:0 and counts locks on the
 * block's first tile; GlobalHandle returns the handle in AX and the selector in DX.  Blocks are
 * zero-filled whatever the flags (host_alloc): that is the recorded padding rule for flags
 * without GMEM_ZEROINIT (every game GlobalAlloc uses GHND or GMEM_ZEROINIT; the run-time heap
 * uses _WinAllocFlag | GMEM_MOVEABLE).  A request of 0 bytes gets a minimal block (vm choice).
 *
 * Q16, blocks with leaked lock counts (recorded rule; a choice, the Windows 3.1 behaviour is not
 * known here): lock counts are 16-bit and saturate at 0xFFFF; GlobalUnlock of an unlocked block
 * returns 0 and changes nothing; GlobalFree frees a block whatever its lock count and returns 0,
 * so a leaked lock never keeps a block alive (the free is logged).  An invalid handle makes
 * GlobalLock return NULL, GlobalUnlock 0, GlobalFree the handle (failure) and GlobalSize 0.
 */
#include "host.h"
#include "vm.h"
#include "w16_api.h"

/* largest block: 16 MB - 64 KB (platform fact, inferred: Windows 3.1 SDK, DESIGN 3.1) */
#define GLOBAL_MAX_BYTES 0xFF0000u

/* the first tile of the block that `hglb` names, or NULL */
static VmSeg *block_of(uint16_t hglb)
{
    uint16_t sel = vm_handle_to_sel(hglb);
    return sel != 0u ? vm_seg(sel) : NULL;
}

uint16_t w16_GlobalAlloc(uint16_t fuAlloc, uint32_t cbAlloc)
{
    uint16_t h = 0;
    if (cbAlloc > GLOBAL_MAX_BYTES) {
        return 0;
    }
    if (vm_block_alloc(cbAlloc, fuAlloc, &h) == 0u) {
        return 0;
    }
    return h;
}

vptr_t w16_GlobalLock(uint16_t hglb)
{
    VmSeg *s = block_of(hglb);
    if (s == NULL) {
        return 0u;
    }
    if (s->lock_count != 0xFFFFu) {
        s->lock_count++;
    }
    return VM_PTR(s->first_sel, 0u);
}

int16_t w16_GlobalUnlock(uint16_t hglb)
{
    VmSeg *s = block_of(hglb);
    if (s == NULL || s->lock_count == 0u) {
        return 0;
    }
    s->lock_count--;
    return (int16_t)(s->lock_count != 0u ? 1 : 0);
}

uint16_t w16_GlobalFree(uint16_t hglb)
{
    VmSeg *s = block_of(hglb);
    if (s == NULL) {
        return hglb;
    }
    if (s->lock_count != 0u) {
        /* MODERN-44: logged once per process. The game's map drawing frees a locked block per square, and each
         * host_log line went through OutputDebugStringA (about 2 % of a zoom +1 click's game part). */
        static int logged;
        if (!logged) {
            logged = 1;
            host_log("w16: GlobalFree of a locked block (Q16 rule: freed; logged once)");
        }
    }
    (void)vm_block_free(s->first_sel);
    return 0;
}

uint32_t w16_GlobalHandle(uint16_t uGlobalSel)
{
    VmSeg *s = vm_seg(uGlobalSel);
    if (s == NULL || s->kind != VM_SEG_BLOCK) {
        return 0u;
    }
    return ((uint32_t)s->first_sel << 16) | s->handle;
}

uint32_t w16_GlobalSize(uint16_t hglb)
{
    VmSeg *s = block_of(hglb);
    const VmSeg *last;
    if (s == NULL) {
        return 0u;
    }
    last = vm_seg((uint16_t)(s->first_sel + 8u * (s->ntiles - 1u)));
    return ((uint32_t)(s->ntiles - 1u) << 16) + last->limit + 1u;
}
