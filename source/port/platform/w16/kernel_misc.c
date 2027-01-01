/*
 * kernel_misc.c - small KERNEL services of the Win16 emulation (portable C; prompt 5.5 "Start-up
 * and environment", "Global memory"; DESIGN.md 3.5, 5): GetFreeSpace, GlobalCompact,
 * MakeProcInstance, FreeProcInstance, lstrcpy, lstrlen and hmemcpy; and USER's
 * GetFreeSystemResources, whose recorded constants belong with GetFreeSpace's.
 *
 * Recorded constants (choice; prompt 5.5: "Return recorded constants that pass, identical in both
 * builds"; FIDELITY F14).  CheckStartupResources (11E8:0000) refuses to start when
 * GetFreeSpace(0) < 2,500,000 or when the GDI or SYSTEM percentage is below 35; the same values
 * are read again later (CheckLowResourcesWarning, ExtractGameSpriteShapes, SetMapViewAndRedraw,
 * OpenResFile's GlobalCompact):
 *   GetFreeSpace (any flags)          16,711,680 bytes (0xFF0000: 16 MB - 64 KB, the largest
 *                                     block GlobalAlloc grants, DESIGN.md 10)
 *   GlobalCompact (any request)       16,711,680 bytes (the largest free block)
 *   GetFreeSystemResources SYSTEM 0   75 (the smaller of the two heaps, as Windows 3.1 defines it)
 *                          GDI 1      80
 *                          USER 2     75
 *                          other      0 (choice: an undefined flag; no game call passes one)
 * They are not derived from the emulated heaps, so a run's resource checks never depend on what
 * it allocated.
 */
#include "prov.h"
#include "vm.h"
#include "w16_api.h"

#define W16_FREE_SPACE 0x00FF0000u
#define W16_FREE_SYSTEM 75u
#define W16_FREE_GDI 80u
#define W16_FREE_USER 75u

uint32_t w16_GetFreeSpace(uint16_t fuFlags)
{
    (void)fuFlags;                 /* GMEM_NOT_BANKED (0x1000) and 0 give the same constant */
    return W16_FREE_SPACE;
}

uint32_t w16_GlobalCompact(uint32_t dwMinFree)
{
    (void)dwMinFree;
    return W16_FREE_SPACE;
}

uint16_t w16_GetFreeSystemResources(uint16_t fuSysResource)
{
    switch (fuSysResource) {
    case 0u:
        return W16_FREE_SYSTEM;
    case 1u:
        return W16_FREE_GDI;
    case 2u:
        return W16_FREE_USER;
    default:
        return 0u;
    }
}

/* DESIGN.md 3.5 (choice, FIDELITY F5): no instance thunks; the code value is its own instance */
vptr_t w16_MakeProcInstance(vptr_t lpProc, uint16_t hinst)
{
    (void)hinst;
    return lpProc;
}

void w16_FreeProcInstance(vptr_t lpProc)
{
    (void)lpProc;
}

/* lstrcpy: copies the string and its terminator in ascending order and returns the destination.
 * A null source or destination selector returns NULL without copying (choice: Windows 3.1's
 * KERNEL validates the pointers; the game passes neither). */
vptr_t w16_lstrcpy(vptr_t lpszString1, vptr_t lpszString2)
{
    uint32_t i;
    if (VM_SEL(lpszString1) == 0u || VM_SEL(lpszString2) == 0u) {
        return 0u;
    }
    for (i = 0u;; i++) {
        uint8_t c = mem_rd8(fp_add(lpszString2, i));
        mem_wr8(fp_add(lpszString1, i), c);
        if (c == 0u) {
            break;
        }
    }
    return lpszString1;
}

/* lstrlen: bytes before the terminator; a null selector gives 0 (choice, as for lstrcpy).  The
 * scan stays within the 64 KB segment (far pointer): a string without a terminator before the
 * selector limit faults on the limit, as the original's read would. */
int16_t w16_lstrlen(vptr_t lpszString)
{
    uint32_t i;
    if (VM_SEL(lpszString) == 0u) {
        return 0;
    }
    for (i = 0u; mem_rd8(fp_add(lpszString, i)) != 0u; i++) {
    }
    return vm_s16(i);
}

/* hmemcpy: cbCopy bytes from huge source to huge destination, crossing 64 KB tiles by AHINCR,
 * in ascending order (choice for overlapping ranges; the game's copies do not overlap).  A count
 * of 0 or less copies nothing. */
void w16_hmemcpy(vptr_t hpvDest, vptr_t hpvSource, int32_t cbCopy)
{
    vptr_t d = hpvDest;
    vptr_t s = hpvSource;
    uint32_t left;
    if (cbCopy <= 0) {
        return;
    }
    if (w16_prov_on) {
        w16_prov_copy(hpvDest, hpvSource, (uint32_t)cbCopy, 1);   /* MODERN-02b: the words move with the bytes */
    }
    left = (uint32_t)cbCopy;
    while (left != 0u) {
        uint32_t room_d = 0x10000u - VM_OFF(d);
        uint32_t room_s = 0x10000u - VM_OFF(s);
        uint32_t n = left;
        uint32_t i;
        uint8_t *hd;
        const uint8_t *hs;
        if (n > room_d) {
            n = room_d;
        }
        if (n > room_s) {
            n = room_s;
        }
        hd = mem_host(d, n);
        hs = mem_host(s, n);
        for (i = 0u; i < n; i++) {
            hd[i] = hs[i];
        }
        left -= n;
        d = hp_add(d, (int32_t)n);
        s = hp_add(s, (int32_t)n);
    }
}
