/*
 * rscmerge.h - the Mac-format resource files of the Windows game (CivData0..4.rsc) read as the core reads them, and
 * merged for a graphics mod (MOD-02; docs/graphics-mods-modern-custom-plan-20261102.md D1, docs/graphics-mods-
 * record.md).  Portable C (base prompt 1): <stdint.h>, <stddef.h>, <string.h> and host.h only; no game byte.
 *
 * The map is read as OpenResFile 1190:0000 and AddRFileFromImage 1190:1692 read it (present/bs/pbs_assets.h holds
 * the same rules for one resource): the header's data and map offsets; the type-list and name-list offsets at map +
 * 18h and 1Ah; the type count - 1 at map + 1Ch and the 8-byte type entries from map + 1Eh; each reference list at map
 * + the type-list offset + the type's offset, 12-byte references (id, name offset, attributes, a 3-byte data offset);
 * a name at map + the name-list offset + its offset (a Pascal string); a resource's length at the file's data offset +
 * its data offset, its bytes after it.  The map must lie in the first RSC_IMAGE_MAX bytes, the core's image block
 * (1190:003E), and every resource inside the file.
 *
 * A merge writes a new file: a 256-byte header block (the four header longs, then zeros), the data, then the map
 * (type list at map + 1Ch, as the core assumes), so that the whole file, map included, must fit RSC_IMAGE_MAX.
 */
#ifndef CIV_RES_RSCMERGE_H
#define CIV_RES_RSCMERGE_H

#include <stddef.h>
#include <stdint.h>

#define RSC_IMAGE_MAX 0x16E360u     /* OpenResFile's image block, 1190:003E (1,500,000 bytes) */
#define RSC_MAX_REFS 8192u          /* references in one file (CivData0..3.rsc hold fewer than 1500) */

/* one reference, its name and data borrowed from the file's bytes */
typedef struct RscRef {
    char type[4];
    uint32_t tix;                   /* its type entry in the type list (0, 1, ...) */
    int16_t id;
    uint8_t attr;
    int16_t name_len;               /* -1: no name (name offset -1) */
    const uint8_t *name;            /* name_len bytes */
    const uint8_t *data;            /* len bytes, after the length long */
    uint32_t len;
} RscRef;

/* a file's references in map order (types in order, each type's references in order) */
typedef struct RscMap {
    RscRef *refs;                   /* host_alloc; NULL when count is 0 */
    uint32_t count;
    uint16_t map_attr;              /* the map's attributes (map + 16h), kept by a merge */
} RscMap;

/* Reads img[0..len) as the core does: 0, or -1 for a map or a resource outside the file or the image block, or more
 * than RSC_MAX_REFS references (*m is then empty and needs no rsc_free). */
int rsc_parse(const uint8_t *img, uint32_t len, RscMap *m);
void rsc_free(RscMap *m);

/* The reference that the core uses for (type, id) in m, the last one with that id (NewResource 1190:12EE inserts
 * after the type's sentinel and GetResource takes the first match): its index, or -1. */
int rsc_find(const RscMap *m, const char type[4], int16_t id);

/* What the merge asks and tells: accept(ctx, r) for each (type, id) of the mod (its last reference), 1 when the
 * mod's resource may replace the original's or join it, 0 refused (the original stays); too_big(ctx, r) for an
 * accepted resource given up because the merged file would not fit RSC_IMAGE_MAX (the last accepted first). */
typedef struct RscMergeOps {
    int (*accept)(void *ctx, const RscRef *r);
    void (*too_big)(void *ctx, const RscRef *r);
    void *ctx;
} RscMergeOps;

/* The merged file of the original orig (may be empty: no original) and the mod mod: every reference of orig in its
 * order, with the data of the mod's accepted resource of the same (type, id) when there is one, then the mod's
 * accepted (type, id) the original lacks (types the original lacks after its types).  The number of the mod's
 * resources used (>= 1) with *out (host_alloc) and *out_len; 0 when none is used, every accepted one refused or
 * given up (nothing is written: the original is used as it is); -1 when the two together hold more than
 * RSC_MAX_REFS references (nothing is written). */
int rsc_merge(const RscMap *orig, const RscMap *mod, const RscMergeOps *ops, uint8_t **out, uint32_t *out_len);

#endif /* CIV_RES_RSCMERGE_H */
