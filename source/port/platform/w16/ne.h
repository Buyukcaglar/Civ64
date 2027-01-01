/*
 * ne.h - Win16 New Executable loader of the civ64 port (portable C).
 *
 * Parses the data directory's civ.exe from a caller-supplied byte buffer (the back end reads
 * the file; nothing is copied into the port's sources or binary) and loads its data segments
 * into the emulated images (DESIGN.md 3.1, prompt 5.1).  Reference: claude/tools/civdis/ne.py.
 */
#ifndef CIV_NE_H
#define CIV_NE_H

#include <stdint.h>

#define NE_MAX_SEG 256
#define NE_MAX_RES 128
#define NE_MAX_ENTRY 64
#define NE_MAX_MOD 8

#define NE_SEG_DATA 0x0001u
#define NE_SEG_RELOCINFO 0x0100u

enum NeRelocKind { NE_RK_INTERNAL = 0, NE_RK_ORDINAL = 1, NE_RK_NAME = 2, NE_RK_OSFIXUP = 3 };

typedef struct NeSegment {
    uint16_t number;          /* 1-based */
    uint16_t sel;             /* 0x1000 + 8 * (number - 1) */
    uint32_t file_offset;
    uint32_t length;          /* bytes in the file (0 in the table means 0x10000) */
    uint32_t min_alloc;       /* 0 in the table means 0x10000 */
    uint16_t flags;
    uint32_t reloc_table;     /* file offset of the relocation records (count word + records) */
    uint16_t nreloc;
} NeSegment;

typedef struct NeReloc {      /* one relocation record, resolved */
    uint16_t seg;             /* segment number holding the record */
    uint8_t srctype;          /* 0 LOBYTE, 2 SEGMENT, 3 FAR_ADDR, 5 OFFSET, 11 PTR48, 13 OFFSET32 */
    uint8_t flags;            /* bit 2 additive, bits 0..1 kind */
    uint16_t offset;          /* first patched location */
    uint16_t target1, target2;
    /* resolved target */
    uint8_t kind;             /* enum NeRelocKind */
    uint16_t target_seg;      /* internal: segment number */
    uint16_t target_off;
    uint16_t module;          /* ordinal/name: 1-based module index */
    uint16_t ordinal;
} NeReloc;

typedef struct NeResource {
    uint16_t type_id;         /* integer type (high bit removed), 0 if named */
    uint16_t name_id;         /* integer name, 0 if named */
    char type_name[16];
    char name[16];
    uint32_t offset;          /* file offset */
    uint32_t length;
    uint16_t flags;
} NeResource;

typedef struct NeEntry {
    uint16_t ordinal;
    uint8_t seg;
    uint8_t flags;
    uint16_t off;
} NeEntry;

typedef struct NeFile {
    const uint8_t *data;
    uint32_t size;
    uint32_t ne;              /* offset of the NE header */
    uint16_t entry_off, entry_len, flags, autodata, heap, stack, ip, cs, sp, ss;
    uint16_t nseg, nmod, segtab, restab, resnametab, modreftab, impnametab;
    uint32_t nonres_off;
    uint16_t align;
    NeSegment seg[NE_MAX_SEG + 1];   /* index = segment number */
    NeResource res[NE_MAX_RES];
    int nres;
    NeEntry entry[NE_MAX_ENTRY];
    int nentry;
    char modules[NE_MAX_MOD][16];
    char module_name[16];
} NeFile;

/* returns 0 on success, a negative code if the file is not a usable NE image */
int ne_parse(NeFile *ne, const uint8_t *data, uint32_t size);

/* relocation record k (0-based) of segment segno; returns 0 on success */
int ne_reloc(const NeFile *ne, uint16_t segno, uint16_t k, NeReloc *out);

/* chain expansion: the locations a non-additive record patches (read from the FILE bytes,
 * i.e. before any patch).  Writes up to max locations, returns the count. */
int ne_reloc_locations(const NeFile *ne, const NeReloc *r, uint16_t *locs, int max);

/* imported procedure name of an import-by-name record */
int ne_import_name(const NeFile *ne, uint16_t name_off, char *buf, int bufsize);

const NeResource *ne_find_resource(const NeFile *ne, uint16_t type_id, uint16_t name_id);

/* define all segments in the VM (code: limits only; data: images) and apply the data-segment
 * relocations.  The DGROUP image gets the stack and local heap appended (stack, then heap).
 * Returns 0 on success. */
int ne_load(const NeFile *ne);

/* the module ne_load loaded last (it must stay alive while the VM runs), or NULL */
const NeFile *ne_loaded(void);

#endif /* CIV_NE_H */
