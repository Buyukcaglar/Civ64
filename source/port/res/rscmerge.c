/*
 * rscmerge.c - the CivData resource files read as the core reads them and merged for a graphics mod (rscmerge.h;
 * MOD-02, docs/graphics-mods-record.md).  Portable C: <stdint.h>, <stddef.h>, <string.h> and host.h only.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "rscmerge.h"

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* [pos, pos + n) inside [0, lim) */
static int within(uint32_t pos, uint32_t n, uint32_t lim)
{
    return pos <= lim && n <= lim - pos;
}

/* ---- reading (OpenResFile 1190:0000, AddRFileFromImage 1190:1692) ------------------------------------------------ */
int rsc_parse(const uint8_t *img, uint32_t len, RscMap *m)
{
    uint32_t lim = len < RSC_IMAGE_MAX ? len : RSC_IMAGE_MAX;
    uint32_t data_off, map_off, cursor, total = 0u, n = 0u;
    uint16_t type_list, name_list, ntypes, t;
    memset(m, 0, sizeof *m);
    if (img == NULL || lim < 16u) {
        return -1;
    }
    data_off = be32(img);
    map_off = be32(img + 4);
    if (!within(map_off, 0x1Eu, lim)) {
        return -1;
    }
    type_list = be16(img + map_off + 0x18u);
    name_list = be16(img + map_off + 0x1Au);
    ntypes = (uint16_t)(be16(img + map_off + 0x1Cu) + 1u);   /* 1190:0191: the count - 1, read at map + 1Ch */
    for (t = 0u, cursor = map_off + 0x1Eu; t < ntypes; t++, cursor += 8u) {
        if (!within(cursor, 8u, lim)) {
            return -1;
        }
        total += (uint16_t)(be16(img + cursor + 4u) + 1u);
        if (total > RSC_MAX_REFS) {
            return -1;
        }
    }
    if (total == 0u) {
        m->map_attr = be16(img + map_off + 0x16u);
        return 0;
    }
    m->refs = (RscRef *)host_alloc((size_t)total * sizeof *m->refs);
    for (t = 0u, cursor = map_off + 0x1Eu; t < ntypes; t++, cursor += 8u) {
        uint16_t nres = (uint16_t)(be16(img + cursor + 4u) + 1u), k;
        uint32_t refs = map_off + type_list + be16(img + cursor + 6u);   /* 1190:0242: map + list + refs */
        for (k = 0u; k < nres; k++) {
            uint32_t r = refs + 12u * (uint32_t)k, doff, pos;
            int16_t noff;
            RscRef *e = &m->refs[n++];
            if (!within(r, 12u, lim)) {
                rsc_free(m);
                return -1;
            }
            memcpy(e->type, img + cursor, 4u);
            e->tix = t;
            e->id = (int16_t)be16(img + r);
            noff = (int16_t)be16(img + r + 2u);
            e->attr = img[r + 4u];
            e->name_len = -1;
            if (noff != -1) {
                /* 1190:0399: the name's length byte, then its bytes (the core keeps at most 31 of them) */
                uint32_t at = map_off + name_list + (uint32_t)(uint16_t)noff;
                if (noff < 0 || !within(at, 1u, lim) || !within(at + 1u, img[at], lim)) {
                    rsc_free(m);
                    return -1;
                }
                e->name_len = img[at];
                e->name = img + at + 1u;
            }
            /* the 3-byte data offset (1190:02F8..0330), the length at the file's data offset + it (1190:0464) */
            doff = ((uint32_t)img[r + 5u] << 16) | ((uint32_t)img[r + 6u] << 8) | img[r + 7u];
            pos = data_off + doff;
            if (pos < data_off || !within(pos, 4u, lim) || !within(pos + 4u, be32(img + pos), len)) {
                rsc_free(m);
                return -1;
            }
            e->len = be32(img + pos);
            e->data = img + pos + 4u;
        }
    }
    m->count = n;
    m->map_attr = be16(img + map_off + 0x16u);
    return 0;
}

void rsc_free(RscMap *m)
{
    if (m != NULL) {
        host_free(m->refs);
        memset(m, 0, sizeof *m);
    }
}

int rsc_find(const RscMap *m, const char type[4], int16_t id)
{
    int found = -1;
    uint32_t i;
    for (i = 0u; m != NULL && i < m->count; i++) {
        if (m->refs[i].id == id && memcmp(m->refs[i].type, type, 4u) == 0) {
            found = (int)i;                 /* a later reference wins (NewResource 1190:12EE) */
        }
    }
    return found;
}

/* ---- the merge ------------------------------------------------------------------------------------------------- */
typedef struct Slot {
    const RscRef *meta;                 /* the type, id, attributes and name written */
    const RscRef *data;                 /* the bytes written */
} Slot;

typedef struct Group {
    char type[4];
    uint32_t first, count;              /* slots[first .. first + count) */
} Group;

typedef struct Plan {
    const RscMap *orig, *mod;
    const uint8_t *accepted;            /* per mod reference: 1 used */
    Slot *slots;
    Group *groups;
    uint32_t nslots, ngroups;
} Plan;

/* the mod's accepted reference for (type, id), or NULL */
static const RscRef *mod_for(const Plan *p, const char type[4], int16_t id)
{
    int k = rsc_find(p->mod, type, id);
    return k >= 0 && p->accepted[k] ? &p->mod->refs[k] : NULL;
}

/* any type entry of the original with this type */
static int orig_has_type(const Plan *p, const char type[4])
{
    uint32_t i;
    for (i = 0u; i < p->orig->count; i++) {
        if (memcmp(p->orig->refs[i].type, type, 4u) == 0) {
            return 1;
        }
    }
    return 0;
}

static void slot(Plan *p, const RscRef *meta, const RscRef *data)
{
    p->slots[p->nslots].meta = meta;
    p->slots[p->nslots].data = data;
    p->nslots++;
    p->groups[p->ngroups - 1u].count++;
}

static void group(Plan *p, const char type[4])
{
    Group *g = &p->groups[p->ngroups++];
    memcpy(g->type, type, 4u);
    g->first = p->nslots;
    g->count = 0u;
}

/* the mod's accepted references of `type` that the original lacks, in the mod's order (each (type, id) once) */
static void mod_only(Plan *p, const char type[4])
{
    uint32_t i;
    for (i = 0u; i < p->mod->count; i++) {
        const RscRef *r = &p->mod->refs[i];
        if (p->accepted[i] && memcmp(r->type, type, 4u) == 0 && rsc_find(p->orig, r->type, r->id) < 0) {
            slot(p, r, r);
        }
    }
}

/* the merged file's references: the original's type entries in order, each (type, id) of the mod taking the data
 * of the original's references with that id; the mod-only references of a type after the original's last entry of
 * that type; then each type the original lacks, in the order the mod names it */
static void plan(Plan *p)
{
    uint32_t i, j;
    p->nslots = 0u;
    p->ngroups = 0u;
    for (i = 0u; i < p->orig->count; i = j) {
        const RscRef *r = &p->orig->refs[i];
        uint32_t k;
        int last = 1;
        group(p, r->type);
        for (j = i; j < p->orig->count && p->orig->refs[j].tix == r->tix; j++) {
            const RscRef *o = &p->orig->refs[j];
            const RscRef *m = mod_for(p, o->type, o->id);
            slot(p, o, m != NULL ? m : o);
        }
        for (k = j; k < p->orig->count && last; k++) {
            last = memcmp(p->orig->refs[k].type, r->type, 4u) != 0;
        }
        if (last) {
            mod_only(p, r->type);
        }
    }
    for (i = 0u; i < p->mod->count; i++) {
        const RscRef *r = &p->mod->refs[i];
        uint32_t k;
        int seen = 0;
        if (!p->accepted[i] || orig_has_type(p, r->type)) {
            continue;
        }
        for (k = 0u; k < i && !seen; k++) {
            seen = p->accepted[k] && memcmp(p->mod->refs[k].type, r->type, 4u) == 0;
        }
        if (!seen) {
            group(p, r->type);
            mod_only(p, r->type);
        }
    }
}

/* the merged file's size and its map's offsets: 0, or -1 when an offset would not fit its field */
static int measure(const Plan *p, uint32_t *size, uint32_t *data_len, uint32_t *name_list)
{
    uint32_t i, names = 0u, data = 0u;
    for (i = 0u; i < p->nslots; i++) {
        data += 4u + p->slots[i].data->len;
        if (data > RSC_IMAGE_MAX) {
            return -1;
        }
        if (p->slots[i].meta->name_len >= 0) {
            names += 1u + (uint32_t)p->slots[i].meta->name_len;
        }
    }
    *name_list = 0x1Eu + 8u * p->ngroups + 12u * p->nslots;
    *data_len = data;
    *size = 256u + data + *name_list + names;
    if (*name_list > 0xFFFFu || names > 0x8000u || p->ngroups > 0x10000u) {
        return -1;
    }
    return 0;
}

static void write_file(const Plan *p, uint8_t *out, uint32_t size, uint32_t data_len, uint32_t name_list)
{
    uint32_t map = 256u + data_len, at = 256u, names = 0u, i, g;
    uint8_t *mp = out + map;
    memset(out, 0, size);
    put32(out, 256u);
    put32(out + 4, map);
    put32(out + 8, data_len);
    put32(out + 12, size - map);
    memcpy(mp, out, 16u);                           /* the map's copy of the header */
    put16(mp + 0x16, p->orig->count > 0u ? p->orig->map_attr : p->mod->map_attr);
    put16(mp + 0x18, 0x1Cu);
    put16(mp + 0x1A, name_list);
    put16(mp + 0x1C, p->ngroups - 1u);
    for (g = 0u; g < p->ngroups; g++) {
        const Group *gr = &p->groups[g];
        uint8_t *te = mp + 0x1Eu + 8u * g;
        memcpy(te, gr->type, 4u);
        put16(te + 4, gr->count - 1u);
        put16(te + 6, 2u + 8u * p->ngroups + 12u * gr->first);   /* from the type list (map + 1Ch) */
        for (i = gr->first; i < gr->first + gr->count; i++) {
            const Slot *s = &p->slots[i];
            uint8_t *r = mp + 0x1Eu + 8u * p->ngroups + 12u * i;
            uint32_t doff = at - 256u;
            put16(r, (uint16_t)s->meta->id);
            if (s->meta->name_len >= 0) {
                put16(r + 2, names);
                mp[name_list + names] = (uint8_t)s->meta->name_len;
                memcpy(mp + name_list + names + 1u, s->meta->name, (size_t)s->meta->name_len);
                names += 1u + (uint32_t)s->meta->name_len;
            } else {
                put16(r + 2, 0xFFFFu);
            }
            r[4] = s->meta->attr;
            r[5] = (uint8_t)(doff >> 16);
            r[6] = (uint8_t)(doff >> 8);
            r[7] = (uint8_t)doff;
            put32(out + at, s->data->len);
            if (s->data->len > 0u) {
                memcpy(out + at + 4u, s->data->data, s->data->len);
            }
            at += 4u + s->data->len;
        }
    }
}

int rsc_merge(const RscMap *orig, const RscMap *mod, const RscMergeOps *ops, uint8_t **out, uint32_t *out_len)
{
    static const RscMap empty = {NULL, 0u, 0u};
    Plan p;
    uint8_t *accepted;
    uint32_t i, used = 0u, size = 0u, data_len = 0u, name_list = 0u;
    int r = 0;
    *out = NULL;
    *out_len = 0u;
    if (orig == NULL) {
        orig = &empty;
    }
    if (mod == NULL || mod->count == 0u) {
        return 0;
    }
    if (orig->count + mod->count > RSC_MAX_REFS) {
        return -1;
    }
    accepted = (uint8_t *)host_alloc(mod->count);
    for (i = 0u; i < mod->count; i++) {
        const RscRef *m = &mod->refs[i];
        if (rsc_find(mod, m->type, m->id) == (int)i) {
            accepted[i] = (uint8_t)(ops != NULL && ops->accept != NULL ? ops->accept(ops->ctx, m) != 0 : 1);
            used += accepted[i];
        }
    }
    memset(&p, 0, sizeof p);
    p.orig = orig;
    p.mod = mod;
    p.accepted = accepted;
    p.slots = (Slot *)host_alloc((size_t)(orig->count + mod->count) * sizeof *p.slots);
    p.groups = (Group *)host_alloc((size_t)(orig->count + mod->count) * sizeof *p.groups);
    for (;;) {
        if (used == 0u) {
            break;                                  /* nothing of the mod: the original as it is */
        }
        plan(&p);
        if (measure(&p, &size, &data_len, &name_list) == 0 && size <= RSC_IMAGE_MAX) {
            break;
        }
        for (i = mod->count; i-- > 0u;) {
            if (accepted[i]) {
                accepted[i] = 0u;               /* the last accepted resource given up first */
                used--;
                if (ops != NULL && ops->too_big != NULL) {
                    ops->too_big(ops->ctx, &mod->refs[i]);
                }
                break;
            }
        }
    }
    if (used > 0u) {
        *out = (uint8_t *)host_alloc(size);
        write_file(&p, *out, size, data_len, name_list);
        *out_len = size;
        r = (int)used;
    }
    host_free(p.groups);
    host_free(p.slots);
    host_free(accepted);
    return r;
}
