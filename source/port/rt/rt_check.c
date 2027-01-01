/*
 * rt_check.c - checked-build verification shared by the run-time functions (DESIGN.md 4).
 * rt functions read their arguments from the stack slots, as the listing does; in the checked
 * build each slot is compared with the C argument the caller passed, which exposes a caller
 * that pushed the wrong words.  Compiled in both variants (only the checked macros call it).
 */
#include "rt_int.h"

void rt_check_arg(uint16_t bp, uint16_t off, uint32_t value, uint16_t width, const char *what)
{
    vptr_t p = FR_PTR(bp, off);
    uint32_t slot;
    if (width == 1u) {
        slot = mem_rd8(p);
    } else if (width == 2u) {
        slot = mem_rd16(p);
    } else {
        slot = mem_rd32(p);
    }
    if (slot != value) {
        vm_fault(VM_FAULT_INTERNAL, p, what);
    }
}
