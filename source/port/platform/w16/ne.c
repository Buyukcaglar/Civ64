/*
 * ne.c - Win16 New Executable loader (see ne.h).  Portable C.
 */
#include <string.h>

#include "ne.h"
#include "vm.h"

/* Every read of the file is bounded (review finding m10): bytes beyond the end read as 0. */
static uint8_t rd8(const NeFile *ne, uint32_t o)
{
    return (o < ne->size) ? ne->data[o] : 0u;
}

static uint16_t rd16(const NeFile *ne, uint32_t o)
{
    if (o + 2u > ne->size) {
        return 0;
    }
    return (uint16_t)(ne->data[o] | ((uint16_t)ne->data[o + 1u] << 8));
}

static uint32_t rd32(const NeFile *ne, uint32_t o)
{
    return (uint32_t)rd16(ne, o) | ((uint32_t)rd16(ne, o + 2u) << 16);
}

static void pstr(const NeFile *ne, uint32_t o, char *buf, int bufsize)
{
    uint32_t n;
    uint32_t i;
    if (bufsize <= 0) {
        return;
    }
    buf[0] = '\0';
    if (o >= ne->size) {
        return;
    }
    n = ne->data[o];
    if (n > (uint32_t)bufsize - 1u) {
        n = (uint32_t)bufsize - 1u;
    }
    for (i = 0; i < n && o + 1u + i < ne->size; i++) {
        buf[i] = (char)ne->data[o + 1u + i];
    }
    buf[i] = '\0';
}

int ne_parse(NeFile *ne, const uint8_t *data, uint32_t size)
{
    uint32_t h;
    uint32_t shift;
    uint32_t i;
    uint32_t p;
    uint32_t end;
    uint16_t ordinal;
    memset(ne, 0, sizeof *ne);
    ne->data = data;
    ne->size = size;
    if (size < 0x40u || data[0] != 'M' || data[1] != 'Z') {
        return -1;
    }
    h = rd16(ne, 0x3Cu);
    if (h + 0x40u > size || data[h] != 'N' || data[h + 1u] != 'E') {
        return -2;
    }
    ne->ne = h;
    ne->entry_off = rd16(ne, h + 0x04u);
    ne->entry_len = rd16(ne, h + 0x06u);
    ne->flags = rd16(ne, h + 0x0Cu);
    ne->autodata = rd16(ne, h + 0x0Eu);
    ne->heap = rd16(ne, h + 0x10u);
    ne->stack = rd16(ne, h + 0x12u);
    ne->ip = rd16(ne, h + 0x14u);
    ne->cs = rd16(ne, h + 0x16u);
    ne->sp = rd16(ne, h + 0x18u);
    ne->ss = rd16(ne, h + 0x1Au);
    ne->nseg = rd16(ne, h + 0x1Cu);
    ne->nmod = rd16(ne, h + 0x1Eu);
    ne->segtab = rd16(ne, h + 0x22u);
    ne->restab = rd16(ne, h + 0x24u);
    ne->resnametab = rd16(ne, h + 0x26u);
    ne->modreftab = rd16(ne, h + 0x28u);
    ne->impnametab = rd16(ne, h + 0x2Au);
    ne->nonres_off = rd32(ne, h + 0x2Cu);
    ne->align = rd16(ne, h + 0x32u);
    if (ne->nseg > NE_MAX_SEG || ne->nmod > NE_MAX_MOD) {
        return -3;
    }
    if (ne->align > 15u) {
        return -4;          /* a shift count the format never uses (and C cannot shift by) */
    }
    shift = 1u << (ne->align ? ne->align : 9u);
    /* modules */
    for (i = 0; i < ne->nmod; i++) {
        uint16_t o = rd16(ne, h + ne->modreftab + 2u * i);
        pstr(ne, h + ne->impnametab + o, ne->modules[i], (int)sizeof ne->modules[i]);
    }
    pstr(ne, h + ne->resnametab, ne->module_name, (int)sizeof ne->module_name);
    /* segments */
    for (i = 0; i < ne->nseg; i++) {
        uint32_t e = h + ne->segtab + 8u * i;
        uint16_t off = rd16(ne, e);
        uint16_t ln = rd16(ne, e + 2u);
        uint16_t fl = rd16(ne, e + 4u);
        uint16_t mn = rd16(ne, e + 6u);
        NeSegment *s = &ne->seg[i + 1u];
        s->number = (uint16_t)(i + 1u);
        s->sel = (uint16_t)(0x1000u + 8u * i);
        s->file_offset = (uint32_t)off * shift;
        s->length = ln ? ln : (off ? 0x10000u : 0u);
        s->flags = fl;
        s->min_alloc = mn ? mn : 0x10000u;
        if ((fl & NE_SEG_RELOCINFO) != 0u && off != 0u) {
            s->reloc_table = s->file_offset + s->length;
            s->nreloc = rd16(ne, s->reloc_table);
        }
    }
    /* entry table */
    p = h + ne->entry_off;
    end = p + ne->entry_len;
    ordinal = 1;
    while (p < end && p < size) {
        uint8_t count = rd8(ne, p);
        uint8_t ind;
        uint32_t k;
        if (count == 0u) {
            break;
        }
        ind = rd8(ne, p + 1u);
        p += 2u;
        for (k = 0; k < count; k++) {
            if (ind == 0u) {
                ordinal++;
                continue;
            }
            if (ne->nentry < NE_MAX_ENTRY) {
                NeEntry *en = &ne->entry[ne->nentry++];
                en->ordinal = ordinal;
                if (ind == 0xFFu) {
                    en->flags = rd8(ne, p);
                    en->seg = rd8(ne, p + 3u);
                    en->off = rd16(ne, p + 4u);
                } else {
                    en->flags = rd8(ne, p);
                    en->seg = ind;
                    en->off = rd16(ne, p + 1u);
                }
            }
            p += (ind == 0xFFu) ? 6u : 3u;
            ordinal++;
        }
    }
    /* resources */
    if (ne->restab != ne->resnametab) {
        uint32_t base = h + ne->restab;
        uint16_t align = rd16(ne, base);
        uint32_t rshift;
        uint32_t q = base + 2u;
        if (align > 15u) {
            return -5;
        }
        rshift = 1u << align;
        for (;;) {
            uint16_t tid = rd16(ne, q);
            uint16_t count;
            uint32_t k;
            if (tid == 0u) {
                break;
            }
            count = rd16(ne, q + 2u);
            q += 8u;
            for (k = 0; k < count; k++) {
                uint16_t roff = rd16(ne, q);
                uint16_t rlen = rd16(ne, q + 2u);
                uint16_t rfl = rd16(ne, q + 4u);
                uint16_t nid = rd16(ne, q + 6u);
                q += 12u;
                if (ne->nres < NE_MAX_RES) {
                    NeResource *r = &ne->res[ne->nres++];
                    if (tid & 0x8000u) {
                        r->type_id = (uint16_t)(tid & 0x7FFFu);
                    } else {
                        pstr(ne, base + tid, r->type_name, (int)sizeof r->type_name);
                    }
                    if (nid & 0x8000u) {
                        r->name_id = (uint16_t)(nid & 0x7FFFu);
                    } else {
                        pstr(ne, base + nid, r->name, (int)sizeof r->name);
                    }
                    r->offset = (uint32_t)roff * rshift;
                    r->length = (uint32_t)rlen * rshift;
                    r->flags = rfl;
                }
            }
        }
    }
    return 0;
}

int ne_reloc(const NeFile *ne, uint16_t segno, uint16_t k, NeReloc *out)
{
    const NeSegment *s;
    uint32_t p;
    uint16_t t1;
    uint16_t t2;
    if (segno == 0u || segno > ne->nseg) {
        return -1;
    }
    s = &ne->seg[segno];
    if (k >= s->nreloc) {
        return -1;
    }
    p = s->reloc_table + 2u + 8u * k;
    memset(out, 0, sizeof *out);
    out->seg = segno;
    out->srctype = rd8(ne, p);
    out->flags = rd8(ne, p + 1u);
    out->offset = rd16(ne, p + 2u);
    t1 = rd16(ne, p + 4u);
    t2 = rd16(ne, p + 6u);
    out->target1 = t1;
    out->target2 = t2;
    out->kind = (uint8_t)(out->flags & 3u);
    switch (out->kind) {
    case NE_RK_INTERNAL:
        if ((t1 & 0xFFu) == 0xFFu) {
            int e;
            for (e = 0; e < ne->nentry; e++) {
                if (ne->entry[e].ordinal == t2) {
                    out->target_seg = ne->entry[e].seg;
                    out->target_off = ne->entry[e].off;
                }
            }
        } else {
            out->target_seg = (uint16_t)(t1 & 0xFFu);
            out->target_off = t2;
        }
        break;
    case NE_RK_ORDINAL:
        out->module = t1;
        out->ordinal = t2;
        break;
    case NE_RK_NAME:
        out->module = t1;
        out->ordinal = t2;      /* offset into the imported-names table */
        break;
    default:
        out->ordinal = t1;      /* OS fixup type */
        break;
    }
    return 0;
}

int ne_reloc_locations(const NeFile *ne, const NeReloc *r, uint16_t *locs, int max)
{
    const NeSegment *s = &ne->seg[r->seg];
    int n = 0;
    uint32_t cur = r->offset;
    if ((r->flags & 4u) != 0u) {
        if (max > 0) {
            locs[0] = r->offset;
        }
        return 1;
    }
    while (cur != 0xFFFFu && cur < s->length && n < max) {
        int j;
        for (j = 0; j < n; j++) {
            if (locs[j] == cur) {
                return n;          /* loop guard */
            }
        }
        locs[n++] = (uint16_t)cur;
        if (cur + 2u > s->length) {
            break;
        }
        cur = rd16(ne, s->file_offset + cur);
    }
    return n;
}

int ne_import_name(const NeFile *ne, uint16_t name_off, char *buf, int bufsize)
{
    pstr(ne, ne->ne + ne->impnametab + name_off, buf, bufsize);
    return 0;
}

const NeResource *ne_find_resource(const NeFile *ne, uint16_t type_id, uint16_t name_id)
{
    int i;
    for (i = 0; i < ne->nres; i++) {
        if (ne->res[i].type_id == type_id && ne->res[i].name_id == name_id) {
            return &ne->res[i];
        }
    }
    return 0;
}

/* the module ne_load loaded last: resource APIs (LoadCursor, ...) read its resources */
static const NeFile *g_loaded;

const NeFile *ne_loaded(void)
{
    return g_loaded;
}

int ne_load(const NeFile *ne)
{
    uint32_t n;
    g_loaded = ne;
    for (n = 1; n <= ne->nseg; n++) {
        const NeSegment *s = &ne->seg[n];
        if ((s->flags & NE_SEG_DATA) == 0u) {
            if (vm_define_segment(s->sel, VM_SEG_CODE, 0, 0, s->min_alloc) != 0) {
                return -1;
            }
            continue;
        }
        {
            uint32_t alloc = s->min_alloc;
            const uint8_t *img = 0;
            uint32_t len = (s->file_offset != 0u) ? s->length : 0u;
            if (n == ne->autodata) {
                alloc = s->min_alloc + ne->stack + ne->heap;   /* stack, then local heap */
            }
            if (s->file_offset > ne->size || len > ne->size - s->file_offset) {
                return -2;          /* checked before the pointer is formed */
            }
            if (s->file_offset != 0u) {
                img = ne->data + s->file_offset;
            }
            if (vm_define_segment(s->sel, VM_SEG_DATA, img, len, alloc) != 0) {
                return -3;
            }
        }
    }
    /* data-segment relocations (all in DGROUP for this file) */
    for (n = 1; n <= ne->nseg; n++) {
        const NeSegment *s = &ne->seg[n];
        uint16_t k;
        if ((s->flags & NE_SEG_DATA) == 0u) {
            continue;
        }
        for (k = 0; k < s->nreloc; k++) {
            NeReloc r;
            uint16_t locs[64];
            int nl;
            int j;
            if (ne_reloc(ne, (uint16_t)n, k, &r) != 0) {
                return -4;
            }
            if (r.kind != NE_RK_INTERNAL || r.srctype != 3u || (r.flags & 4u) != 0u) {
                return -5;          /* only internal far pointers occur in data (prompt 5.1) */
            }
            if (r.target_seg == 0u || r.target_seg > ne->nseg) {
                return -6;          /* unresolved entry: no target segment */
            }
            nl = ne_reloc_locations(ne, &r, locs, 64);
            for (j = 0; j < nl; j++) {
                uint16_t tsel = (uint16_t)(0x1000u + 8u * (uint32_t)(r.target_seg - 1u));
                mem_wr32(VM_PTR(s->sel, locs[j]), VM_PTR(tsel, r.target_off));
            }
        }
    }
    return 0;
}
