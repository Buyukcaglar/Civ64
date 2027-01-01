/*
 * kernel_file.c - KERNEL file functions of the Win16 emulation (portable C; prompt 5.5 "Files";
 * DESIGN.md 3.6): _lopen, _lcreat, _lread, _lwrite, _llseek, _lclose, _hread and _hwrite.
 *
 * Each function issues the INT 21h service that Windows 3.1's KERNEL issues for it (platform
 * fact, inferred: Windows 3.1 SDK and DOS reference; the KERNEL file functions are thin wrappers
 * over the DOS handle calls), on the virtual DOS of dos.c.  The handle table is therefore the one
 * rt's open/creat use: 20 entries, 0..4 pre-opened, a new file gets the lowest free handle, and
 * paths resolve on the virtual drive with 8.3 names.  Failure returns HFILE_ERROR (-1).
 *
 *   _lopen(path, mode)     3Dh with AL = mode (OF_READ 0, OF_WRITE 1, OF_READWRITE 2; the
 *                          OF_SHARE_* bits 0x10..0x70 are accepted and have no effect: one task)
 *   _lcreat(path, attr)    3Ch with CX = attr (a new or truncated file; read-write)
 *   _lread/_lwrite         3Fh/40h; _lwrite with a count of 0 truncates at the position (DOS);
 *                          civ64 only: the preferences' window rectangles first (F103)
 *   _llseek(h, off, org)   42h with CX:DX = off and AL = origin; DX:AX = new position
 *   _lclose(h)             3Eh; 0 on success
 *   _hread/_hwrite         3Fh/40h repeated in pieces that never cross a 64 KB tile of the huge
 *                          buffer, until the count is done or a piece comes back short; the
 *                          result is the total, or -1 if the first piece fails (choice: the
 *                          piece size is the room left in the tile, at most 0xFFFF bytes; a
 *                          count of 0 is one 0-byte call, so _hwrite truncates like _lwrite)
 */
#include "dos.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"

/* run one INT 21h service; returns 1 on success (CF clear) */
static int dos_call(DosRegs *r)
{
    dos_int21(r);
    return r->cf == 0u;
}

static void regs_init(DosRegs *r, uint16_t ax)
{
    r->ax = ax;
    r->bx = 0u;
    r->cx = 0u;
    r->dx = 0u;
    r->si = 0u;
    r->di = 0u;
    r->ds = 0u;
    r->es = 0u;
    r->cf = 0u;
}

int16_t w16__lopen(vptr_t lpszFilename, int16_t fnOpenMode)
{
    DosRegs r;
    regs_init(&r, (uint16_t)(0x3D00u | ((uint16_t)fnOpenMode & 0x00FFu)));
    r.ds = VM_SEL(lpszFilename);
    r.dx = VM_OFF(lpszFilename);
    if (!dos_call(&r)) {
        return -1;
    }
    return vm_s16(r.ax);
}

int16_t w16__lcreat(vptr_t lpszFilename, int16_t fnAttribute)
{
    DosRegs r;
    regs_init(&r, 0x3C00u);
    r.cx = (uint16_t)fnAttribute;
    r.ds = VM_SEL(lpszFilename);
    r.dx = VM_OFF(lpszFilename);
    if (!dos_call(&r)) {
        return -1;
    }
    return vm_s16(r.ax);
}

/* one read or write piece of at most 0xFFFF bytes that stays inside the buffer's segment;
 * returns the bytes moved, or -1 */
static int32_t piece(int16_t hf, vptr_t buf, uint16_t n, int write)
{
    DosRegs r;
    regs_init(&r, write ? 0x4000u : 0x3F00u);
    r.bx = (uint16_t)hf;
    r.cx = n;
    r.ds = VM_SEL(buf);
    r.dx = VM_OFF(buf);
    if (!dos_call(&r)) {
        return -1;
    }
    return (int32_t)r.ax;
}

uint16_t w16__lread(int16_t hf, vptr_t hpvBuffer, uint16_t cbBuffer)
{
    int32_t n = piece(hf, hpvBuffer, cbBuffer, 0);
    return n < 0 ? 0xFFFFu : (uint16_t)n;
}

uint16_t w16__lwrite(int16_t hf, vptr_t hpvBuffer, uint16_t cbBuffer)
{
    int32_t n;
    w16_layout_on_write(hpvBuffer, cbBuffer);   /* civ64's civ.prf rectangles (FIDELITY F103) */
    n = piece(hf, hpvBuffer, cbBuffer, 1);
    return n < 0 ? 0xFFFFu : (uint16_t)n;
}

int32_t w16__llseek(int16_t hf, int32_t lOffset, int16_t nOrigin)
{
    DosRegs r;
    uint32_t off = (uint32_t)lOffset;
    regs_init(&r, (uint16_t)(0x4200u | ((uint16_t)nOrigin & 0x00FFu)));
    r.bx = (uint16_t)hf;
    r.cx = (uint16_t)(off >> 16);
    r.dx = (uint16_t)(off & 0xFFFFu);
    if (!dos_call(&r)) {
        return -1;
    }
    return vm_s32(((uint32_t)r.dx << 16) | r.ax);
}

int16_t w16__lclose(int16_t hf)
{
    DosRegs r;
    regs_init(&r, 0x3E00u);
    r.bx = (uint16_t)hf;
    if (!dos_call(&r)) {
        return -1;
    }
    return 0;
}

static int32_t huge_rw(int16_t hf, vptr_t buf, int32_t count, int write)
{
    uint32_t left;
    uint32_t done = 0u;
    vptr_t p = buf;
    if (count < 0) {
        return -1;              /* choice: a negative LONG count is refused */
    }
    if (count == 0) {
        return piece(hf, p, 0u, write);   /* one 0-byte call: a write truncates (DOS) */
    }
    left = (uint32_t)count;
    while (left != 0u) {
        uint32_t room = 0x10000u - VM_OFF(p);
        uint32_t n = left;
        int32_t got;
        if (n > room) {
            n = room;
        }
        if (n > 0xFFFFu) {
            n = 0xFFFFu;
        }
        got = piece(hf, p, (uint16_t)n, write);
        if (got < 0) {
            return done == 0u ? -1 : (int32_t)done;
        }
        done += (uint32_t)got;
        left -= (uint32_t)got;
        if ((uint32_t)got < n) {
            break;
        }
        p = hp_add(p, got);
    }
    return (int32_t)done;
}

int32_t w16__hread(int16_t hf, vptr_t hpvBuffer, int32_t cbBuffer)
{
    return huge_rw(hf, hpvBuffer, cbBuffer, 0);
}

int32_t w16__hwrite(int16_t hf, vptr_t hpvBuffer, int32_t cbBuffer)
{
    return huge_rw(hf, hpvBuffer, cbBuffer, 1);
}
