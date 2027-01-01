/*
 * pdos_tables.h - the registered DOS data tables (extension D2; design
 * docs/verify/ext-d1-draft-E.md E.10; docs/dos/OFFSETS.md): resolution of a descriptor in the
 * program image and its validation.  The only module that resolves DOS addresses.
 */
#ifndef PDOS_TABLES_H
#define PDOS_TABLES_H

#include <stdint.h>

#include "pdos_exe.h"
#include "pdos_registry.h"

/* Resolves and validates d in img (E.10.2): the range lies inside its space and, for DGROUP, below
 * the initialised extent 6B30h; a segment reference's word is a relocation target and the range
 * lies in the far data segments; strings end within Max inside the space; ptrs targets are DGROUP
 * offsets inside the initialised extent with their strings ending within Max; the Shape holds.
 * 1 with the table's bytes in *p, *len; 0 with a short reason. */
int pdos_table_resolve(const PdosTableDesc *d, const PdosImage *img, const uint8_t **p, uint32_t *len,
                       const char **reason);

/* String i of a resolved str/strs/ptrs table (NULL when out of range): the bytes without the NUL. */
const uint8_t *pdos_table_string(const PdosTableDesc *d, const PdosImage *img, const uint8_t *p,
                                 uint32_t i, uint32_t *len);

#endif /* PDOS_TABLES_H */
