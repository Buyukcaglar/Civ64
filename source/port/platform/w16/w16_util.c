/*
 * w16_util.c - reset of the Win16 emulation's GDI and USER state and the platform scratch
 * selector (portable C; DESIGN.md 3.7).
 *
 * Scratch selector 0x7FF8 (64 KB): structures that w16 passes into core (CREATESTRUCT,
 * MINMAXINFO, DRAWITEMSTRUCT, LOGFONT/TEXTMETRIC for EnumFunc, PAINTSTRUCT copies, list-box
 * buffers) are allocated in it as a stack, so nested callbacks get disjoint areas.  The area is
 * zero-filled when allocated.
 */
#include <string.h>

#include "host.h"
#include "w16_int.h"

static uint32_t g_scratch_top;

void (*w16_trace_fn)(const char *kind, uint32_t a, uint32_t b, const char *text);

void w16_dc_reset(void);       /* gdi_dc.c */

void w16_reset(void)
{
    VmSeg *s = vm_seg((uint16_t)VM_SEL_SCRATCH);
    if (s != NULL && s->kind == VM_SEG_FREE) {
        (void)vm_define_segment((uint16_t)VM_SEL_SCRATCH, VM_SEG_SCRATCH, NULL, 0u, 0x10000u);
    }
    g_scratch_top = 0u;
    w16_palette_reset();
    w16_font_reset();
    w16_gdi_reset();
    w16_dc_reset();
    w16_user_reset();
}

vptr_t w16_scratch_alloc(uint32_t n)
{
    uint32_t start = g_scratch_top;
    uint32_t size = (n + 1u) & ~1u;
    vptr_t p;
    if (size == 0u || start + size > 0x10000u) {
        host_log("w16: platform scratch selector exhausted");
        return 0u;
    }
    g_scratch_top = start + size;
    p = VM_PTR(VM_SEL_SCRATCH, start);
    mem_fill(p, 0u, size);
    return p;
}

uint32_t w16_scratch_mark(void)
{
    return g_scratch_top;
}

void w16_scratch_release(uint32_t mark)
{
    if (mark <= g_scratch_top) {
        g_scratch_top = mark;
    }
}
