/*
 * pdos_exe.h - the DOS program image (extension D2; design docs/verify/ext-d1-draft-E.md E.5;
 * docs/dos/EXECUTABLE.md): MZ headers, the EXEPACK decoder of CIV.EXE's root, CIV_UNP.EXE as the
 * accepted alternative, the 23 overlays appended to CIV.EXE, the driver MGRAPHIC.EXE and the
 * relocation lookup.  Mirrors gen/dos/dosexe.py.  Portable C (DESIGN.md 1).
 *
 * Address spaces (EXECUTABLE 3): R:ssss:oooo is the root's linear ssss*16 + oooo; DGROUP:oooo is
 * R:2B01:oooo; O<n>:oooo an offset in overlay n's load module; G:0000:oooo an offset in
 * MGRAPHIC.EXE's load module.  Only pdos_tables.c resolves addresses.
 */
#ifndef PDOS_EXE_H
#define PDOS_EXE_H

#include <stdint.h>

#include "pdos_common.h"

#define PDOS_DGROUP_SEG 0x2B01u       /* EXECUTABLE 4, 5: an immediate of the DOS code */
#define PDOS_DGROUP_EXTENT 0x6B30u    /* DGROUP's initialised bytes end here (FORMATS 6) */
#define PDOS_FAR_DATA_SEG 0x2604u     /* the far data segments R:2604..R:2B00 (EXECUTABLE 4) */
#define PDOS_DRV_DATA 0x13C0u         /* MGRAPHIC.EXE: its data segment in the load module */
#define PDOS_OVERLAYS 23
#define PDOS_ROOT_MAX 0xA0000u        /* 640 KiB: the conventional-memory limit (E.5.2) */

typedef struct PdosMz {
    uint32_t base;          /* file offset of the header */
    uint32_t header;        /* e_cparhdr * 16 */
    uint32_t image_end;     /* e_cp * 512 - (e_cblp ? 512 - e_cblp : 0), relative to base */
    uint16_t cs, ip, ss, sp;
    uint16_t ovl;           /* the word at 1Ah (the overlay number) */
    uint16_t nrel, lfarlc;  /* header relocations: count and table offset */
} PdosMz;

/* The MZ header at p[base..]: PDOS_D_OK, PDOS_D_TRUNC (fewer than 28 bytes) or PDOS_D_MZ (E.5.1). */
int pdos_mz_parse(const uint8_t *p, uint32_t n, uint32_t base, PdosMz *out);

/* The unpacked root: owned (host_alloc) until pdos_root_free. */
typedef struct PdosRoot {
    uint8_t *image;         /* the load module, `size` bytes, segment words as in the file */
    uint32_t size;
    uint16_t *pairs;        /* the relocations as (offset, segment) words in table order */
    uint32_t *sorted;       /* their linear addresses, ascending (pdos_root_is_reloc) */
    uint32_t nreloc;
    uint16_t cs, ip, ss, sp;  /* the real entry point and stack */
    uint32_t file_end;      /* the root's image end in the file: the overlays follow */
    uint32_t commands;      /* EXEPACK commands decoded (0 for CIV_UNP.EXE) */
} PdosRoot;

/* CIV.EXE's EXEPACK root, unpacked in place on one buffer as the stub does (E.5.2): PDOS_D_OK, or
 * PDOS_D_TRUNC, PDOS_D_MZ, PDOS_D_EXEPACK with nothing allocated. */
int pdos_exepack(const uint8_t *exe, uint32_t n, PdosRoot *out);
/* CIV_UNP.EXE: the root is its load module and its header relocations (E.5.3). */
int pdos_unpacked(const uint8_t *exe, uint32_t n, PdosRoot *out);
void pdos_root_free(PdosRoot *r);
int pdos_root_is_reloc(const PdosRoot *r, uint32_t linear);

typedef struct PdosOverlay {
    uint32_t base;          /* the MZ header's file offset */
    uint32_t lm;            /* the load module's file offset */
    uint32_t size;          /* its length */
    uint16_t number;        /* the word at 1Ah: 1..23 in order */
    uint16_t nrel;
} PdosOverlay;

/* The overlays appended after `start` (EXECUTABLE 6.1, E.5.4): from `start` skip zero bytes, parse
 * an MZ header, take its load module; exactly 23, numbers 1..23 in order, the last ending exactly at
 * the end of the file.  out[1..23]; out[0] unused.  PDOS_D_OK or PDOS_D_MZ / PDOS_D_TRUNC. */
int pdos_overlays(const uint8_t *exe, uint32_t n, uint32_t start, PdosOverlay out[PDOS_OVERLAYS + 1]);

/* The whole image as pdos_tables reads it. */
typedef struct PdosImage {
    PdosRoot root;
    const uint8_t *exe;     /* the file the overlays lie in (CIV.EXE or CIV_UNP.EXE), borrowed */
    uint32_t exe_size;
    PdosOverlay ovl[PDOS_OVERLAYS + 1];
    const uint8_t *drv;     /* MGRAPHIC.EXE's load module, borrowed */
    uint32_t drv_size;
    PdosMz drv_mz;
} PdosImage;

#endif /* PDOS_EXE_H */
