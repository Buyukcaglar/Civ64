/*
 * dos.h - the virtual DOS of the port (DESIGN.md section 5.4): INT 21h services for the
 * Borland run-time (`int 21h` in segment 1000) and the KERNEL file functions (_lopen family),
 * which share one handle table as in Windows 3.1.  Portable C.
 *
 * The virtual machine has one drive, C:, whose directory \CIV is the run's data directory
 * (no other directory exists).  The current drive is C: and the current directory \CIV; the
 * module file is C:\CIV\CIV.EXE.  Names are reduced to DOS 8.3 form (upper case, name part
 * truncated to 8 and extension to 3 characters, as DOS does); only names in \CIV reach the
 * host (host_file_*), so nothing outside the data directory can be opened or written.
 */
#ifndef CIV_DOS_H
#define CIV_DOS_H

#include <stdint.h>

#include "vm.h"

typedef struct DosRegs {
    uint16_t ax, bx, cx, dx, si, di, ds, es;
    uint8_t cf;                       /* carry flag on return (1 = error, AX = DOS error) */
} DosRegs;

#define DOS_MAX_HANDLES 20u           /* PSP job file table size (platform fact, inferred) */
#define DOS_DRIVE 2u                  /* C: (0 = A:) */
#define DOS_NDRIVES 5u                /* drives reported by INT 21h 0Eh (LASTDRIVE=E) */
#define DOS_DIR "\\CIV"               /* the data directory on the virtual drive */
#define DOS_MODULE_PATH "C:\\CIV\\CIV.EXE"

/* DOS error codes */
enum DosError {
    DOSERR_FUNCTION = 1, DOSERR_NOT_FOUND = 2, DOSERR_PATH = 3, DOSERR_TOO_MANY = 4,
    DOSERR_ACCESS = 5, DOSERR_HANDLE = 6, DOSERR_ACCESS_CODE = 12, DOSERR_DRIVE = 15
};

void dos_init(void);                  /* close every file; reset drive and directory */
void dos_shutdown(void);

/* INT 21h with the registers of the call; memory operands are DS:DX / DS:SI in the VM */
void dos_int21(DosRegs *r);

/* INT 1Ah service 00h (the start-up's replaced Cpu_Int1A, prompt 5.4): CX:DX = timer ticks since
 * midnight from the virtual time of day, AL = 0 (no midnight rollover) */
void dos_int1a(DosRegs *r);

/* the canonical 8.3 name (in DOS_DIR) of an ASCIIZ VM path, for KERNEL OpenFile's
 * OFSTRUCT.szPathName and for tests; returns a DOS error code (0 = ok) */
int dos_canonical(vptr_t path, char *name, uint32_t name_size);

/* KERNEL-level helpers over the same handle table (w16 _lopen family) */
int dos_handle_is_file(uint16_t h);

#endif /* CIV_DOS_H */
