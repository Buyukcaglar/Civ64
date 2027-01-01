/*
 * pdos_tables.c - the registered DOS data tables (pdos_tables.h; design ext-d1-draft-E.md E.10).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_tables.h"

#define DGROUP_BASE (PDOS_DGROUP_SEG * 16u)
#define DGROUP_END (DGROUP_BASE + PDOS_DGROUP_EXTENT)
#define FAR_BASE (PDOS_FAR_DATA_SEG * 16u)

/* the bytes of d's address space */
static const uint8_t *space_of(const PdosTableDesc *d, const PdosImage *img, uint32_t *size)
{
    *size = 0u;
    switch (d->space) {
    case PDOS_SP_ROOT:
        *size = img->root.size;
        return img->root.image;
    case PDOS_SP_OVL:
        if (d->ovl < 1u || d->ovl > PDOS_OVERLAYS || img->exe == NULL ||
            img->ovl[d->ovl].number != d->ovl) {
            return NULL;
        }
        *size = img->ovl[d->ovl].size;
        return img->exe + img->ovl[d->ovl].lm;
    case PDOS_SP_DRV:
        *size = img->drv_size;
        return img->drv;
    default:
        return NULL;
    }
}

/* a NUL in base[from .. min(limit, from + max + 1)): its offset, or -1 */
static int32_t nul_within(const uint8_t *base, uint32_t from, uint32_t limit, uint32_t max)
{
    const uint8_t *z;
    uint32_t end;
    if (from >= limit) {
        return -1;
    }
    end = limit - from > max + 1u ? from + max + 1u : limit;
    z = (const uint8_t *)memchr(base + from, 0, end - from);
    return z == NULL ? -1 : (int32_t)(z - base);
}

static int fail(const char **reason, const char *why)
{
    *reason = why;
    return 0;
}

int pdos_table_resolve(const PdosTableDesc *d, const PdosImage *img, const uint8_t **p, uint32_t *len,
                       const char **reason)
{
    uint32_t size, start, length, i;
    const uint8_t *base = space_of(d, img, &size);
    *p = NULL;
    *len = 0u;
    *reason = "";
    if (base == NULL || size == 0u) {
        return fail(reason, "no such address space");
    }
    if (d->count == 0u || d->count > 0x10000u || d->stride == 0u || d->stride > 0x100u ||
        d->max > 0x1000u ||
        ((d->kind == PDOS_TK_U16 || d->kind == PDOS_TK_PTRS || d->kind == PDOS_TK_IMM16) &&
         d->stride < 2u)) {
        return fail(reason, "a malformed descriptor");
    }
    if (d->space == PDOS_SP_ROOT) {
        if ((d->flags & PDOS_TF_SEGREF) != 0u) {
            uint32_t w = DGROUP_BASE + d->seg;
            if ((uint32_t)d->seg + 2u > PDOS_DGROUP_EXTENT || w + 2u > size) {
                return fail(reason, "its segment word lies beyond the initialised extent");
            }
            if (!pdos_root_is_reloc(&img->root, w)) {
                return fail(reason, "its segment word is not relocated");
            }
            start = (uint32_t)pdos_le16(base + w) * 16u + d->off;
        } else {
            start = (uint32_t)d->seg * 16u + d->off;
        }
    } else {
        start = d->off;
    }
    if (start >= size) {
        return fail(reason, "its address leaves the image");
    }
    if (d->kind == PDOS_TK_STR || d->kind == PDOS_TK_STRS) {
        uint32_t q = start;
        for (i = 0u; i < d->count; i++) {
            int32_t z = nul_within(base, q, size, d->max);
            if (z < 0) {
                return fail(reason, "a string does not end within its Max");
            }
            q = (uint32_t)z + 1u;
        }
        length = q - start;
    } else if (d->kind >= PDOS_TK_BYTES && d->kind <= PDOS_TK_IMM16) {
        length = d->count * d->stride;
    } else {
        return fail(reason, "an unknown kind");
    }
    if (size - start < length) {
        return fail(reason, "its range leaves the image");
    }
    if (d->space == PDOS_SP_ROOT) {
        if ((d->flags & PDOS_TF_SEGREF) != 0u && (start < FAR_BASE || start + length > DGROUP_BASE)) {
            return fail(reason, "its range lies outside the far data segments");
        }
        if (start + length > DGROUP_END) {
            return fail(reason, "its range passes DGROUP's initialised extent");
        }
    }
    if (d->kind == PDOS_TK_PTRS) {
        if (d->space != PDOS_SP_ROOT || d->stride < 2u) {
            return fail(reason, "pointers outside the root");
        }
        for (i = 0u; i < d->count; i++) {
            uint32_t q = pdos_le16(base + start + d->stride * i);
            if (q >= PDOS_DGROUP_EXTENT) {
                return fail(reason, "a pointer leaves the initialised extent");
            }
            if (nul_within(base, DGROUP_BASE + q, DGROUP_END, d->max) < 0) {
                return fail(reason, "a string does not end within its Max");
            }
        }
    }
    switch (d->shape) {
    case PDOS_TS_NONE:
        break;
    case PDOS_TS_LAST_FFFF:
        if (d->kind != PDOS_TK_U16 || pdos_le16(base + start + d->stride * (d->count - 1u)) != 0xFFFFu) {
            return fail(reason, "its last word is not FFFFh");
        }
        break;
    case PDOS_TS_RANGE:
        for (i = 0u; i < d->count; i++) {
            uint32_t v;
            if (d->kind == PDOS_TK_BYTES) {
                v = base[start + d->stride * i];
            } else if (d->kind == PDOS_TK_U16) {
                v = pdos_le16(base + start + d->stride * i);
            } else {
                return fail(reason, "a range check of a string table");
            }
            if (v < d->shape_a || v > d->shape_b) {
                return fail(reason, "an element lies outside its range");
            }
        }
        break;
    case PDOS_TS_GROUPS0: {
        uint32_t q = 0u, g;
        if (d->kind != PDOS_TK_BYTES || d->shape_b == 0u) {
            return fail(reason, "a group check of a non-byte table");
        }
        for (g = 0u; g < d->shape_a; g++) {
            for (;;) {
                if (q >= length) {
                    return fail(reason, "its groups run past the table");
                }
                if (base[start + q] == 0u) {
                    q++;
                    break;
                }
                q += d->shape_b;
            }
        }
        if (q != length) {
            return fail(reason, "its groups do not fill the table");
        }
        break;
    }
    default:
        return fail(reason, "an unknown shape");
    }
    *p = base + start;
    *len = length;
    return 1;
}

const uint8_t *pdos_table_string(const PdosTableDesc *d, const PdosImage *img, const uint8_t *p,
                                 uint32_t i, uint32_t *len)
{
    const uint8_t *s = NULL;
    *len = 0u;
    if (p == NULL || i >= d->count) {
        return NULL;
    }
    if (d->kind == PDOS_TK_STR || d->kind == PDOS_TK_STRS) {
        uint32_t k;
        s = p;
        for (k = 0u; k < i; k++) {
            s += strlen((const char *)s) + 1u;   /* validated: each ends within Max */
        }
    } else if (d->kind == PDOS_TK_PTRS) {
        s = img->root.image + DGROUP_BASE + pdos_le16(p + d->stride * i);
    } else {
        return NULL;
    }
    *len = (uint32_t)strlen((const char *)s);
    return s;
}
