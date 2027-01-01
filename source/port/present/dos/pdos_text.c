/*
 * pdos_text.c - the DOS text files (pdos_text.h; design ext-d1-draft-E.md E.8).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_text.h"

#define CTRL_Z 0x1Au

static int is_space(uint8_t c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
}

int pdos_text_record(const uint8_t *data, uint32_t size, uint32_t *pos, PdosRec *rec)
{
    uint32_t i = *pos, j, len;
    if (i >= size || data[i] == CTRL_Z) {
        return 0;
    }
    j = i;
    while (j < size && data[j] != '\n' && data[j] != CTRL_Z) {
        j++;
    }
    len = j - i;
    if (j < size && data[j] == '\n' && len > 0u && data[j - 1u] == '\r') {
        len--;                                 /* CR LF reads as LF */
    }
    if (len == 0u) {
        return 0;                              /* %[ matches nothing */
    }
    rec->off = i;
    rec->len = len;
    while (j < size && is_space(data[j])) {    /* the "\n" directive: all white space */
        j++;
    }
    *pos = j;
    return 1;
}

void pdos_lines_free(PdosLines *l)
{
    host_free(l->rec);
    memset(l, 0, sizeof *l);
}

int pdos_lines_parse(const uint8_t *data, uint32_t size, PdosLines *out)
{
    uint32_t pos = 0u, n = 0u;
    PdosRec r;
    memset(out, 0, sizeof *out);
    while (pdos_text_record(data, size, &pos, &r)) {
        if (r.len > PDOS_TEXT_RECORD_MAX) {
            return PDOS_D_TEXT;
        }
        n++;
    }
    out->rec = (PdosRec *)host_alloc((size_t)(n != 0u ? n : 1u) * sizeof(PdosRec));
    out->data = data;
    out->count = n;
    pos = 0u;
    n = 0u;
    while (pdos_text_record(data, size, &pos, &r)) {
        out->rec[n++] = r;
    }
    return PDOS_D_OK;
}

/* strcmp: both compared up to their first NUL */
static int cstr_eq(const uint8_t *a, uint32_t alen, const uint8_t *b, uint32_t blen)
{
    const uint8_t *z = (const uint8_t *)memchr(a, 0, alen);
    if (z != NULL) {
        alen = (uint32_t)(z - a);
    }
    z = (const uint8_t *)memchr(b, 0, blen);
    if (z != NULL) {
        blen = (uint32_t)(z - b);
    }
    return alen == blen && memcmp(a, b, alen) == 0;
}

/* R:1F4D:01C5..01EA: the 16-bit sum of the sign-extended name[i] * i; the high byte cleared */
static uint32_t name_hash(const uint8_t *name, uint32_t len)
{
    uint32_t h = 0u, i;
    for (i = 0u; i < len && name[i] != 0u; i++) {
        int32_t c = name[i] < 0x80u ? (int32_t)name[i] : (int32_t)name[i] - 256;
        h += (uint32_t)(c * (int32_t)i);
    }
    return h & 0xFFu;
}

void pdos_section_lookup(const uint8_t *data, uint32_t size, const uint8_t *name, uint32_t name_len,
                         const PdosRec *scan, uint32_t nscan, PdosLookup *out)
{
    uint32_t h = name_hash(name, name_len), i;
    memset(out, 0, sizeof *out);
    while (out->probes < 256u) {               /* DOS: unbounded (FORMATS 3.4); here then the scan */
        uint32_t slot = h + h / 32u, v;
        out->probes++;
        if (2u * slot + 2u > size) {
            break;
        }
        v = pdos_le16(data + 2u * slot);
        if (v > 0x1FFu && v != 0x3030u) {      /* a cached offset: read one record there */
            uint32_t p = v;
            PdosRec r;
            if (pdos_text_record(data, size, &p, &r) && r.len <= PDOS_TEXT_RECORD_MAX &&
                cstr_eq(data + r.off, r.len, name, name_len)) {
                out->how = PDOS_LOOKUP_INDEX;
                out->found = v;
                out->after = p;
                return;
            }
            h = (h + 1u) & 0xFFu;
            continue;
        }
        break;                                 /* an empty slot */
    }
    for (i = 0u; i < nscan; i++) {             /* step 4: the records from 0200h */
        if (cstr_eq(data + scan[i].off, scan[i].len, name, name_len)) {
            uint32_t p = scan[i].off;
            PdosRec r;
            (void)pdos_text_record(data, size, &p, &r);
            out->how = PDOS_LOOKUP_SCAN;
            out->found = scan[i].off;
            out->after = p;
            return;
        }
    }
}

/* step 5 on the stream after the name record: skip '*' records, then each record and one space up
 * to the next '*' record.  1 with the counts (and the text written to `to` when not NULL); 0 when
 * the name group runs to the end (kept as -1); -1 when a text runs to the end (refused). */
static int collect(const uint8_t *data, uint32_t size, uint32_t pos, uint8_t *to, uint32_t *records,
                   uint32_t *len)
{
    PdosRec r;
    uint32_t n = 0u, total = 0u;
    for (;;) {
        if (!pdos_text_record(data, size, &pos, &r)) {
            return 0;
        }
        if (data[r.off] != '*') {
            break;
        }
    }
    for (;;) {
        if (r.len > PDOS_TEXT_RECORD_MAX) {
            return -1;
        }
        if (to != NULL) {
            memcpy(to + total, data + r.off, r.len);
            to[total + r.len] = ' ';
        }
        total += r.len + 1u;
        n++;
        if (!pdos_text_record(data, size, &pos, &r)) {
            return -1;
        }
        if (data[r.off] == '*') {
            break;
        }
    }
    *records = n;
    *len = total;
    return 1;
}

void pdos_sections_free(PdosSections *s)
{
    host_free(s->sec);
    host_free(s->text);
    memset(s, 0, sizeof *s);
}

int pdos_sections_parse(const uint8_t *data, uint32_t size, PdosSections *out)
{
    uint32_t pos, nscan = 0u, nnames = 0u, i, total = 0u, at = 0u;
    PdosRec r, *scan;
    int result = PDOS_D_OK;
    memset(out, 0, sizeof *out);
    if (size < PDOS_TEXT_INDEX_BYTES) {
        return PDOS_D_TEXT;
    }
    pos = PDOS_TEXT_SCAN_START;
    if (data[pos] != CTRL_Z && !pdos_text_record(data, size, &pos, &r)) {
        return PDOS_D_TEXT;                    /* an empty first record: the DOS scan would hang */
    }
    pos = PDOS_TEXT_SCAN_START;
    while (pdos_text_record(data, size, &pos, &r)) {
        if (r.len > PDOS_TEXT_RECORD_MAX) {
            return PDOS_D_TEXT;
        }
        nscan++;
        if (r.off >= PDOS_TEXT_INDEX_BYTES && data[r.off] == '*') {
            nnames++;
        }
    }
    scan = (PdosRec *)host_alloc((size_t)(nscan != 0u ? nscan : 1u) * sizeof(PdosRec));
    out->sec = (PdosSection *)host_alloc((size_t)(nnames != 0u ? nnames : 1u) * sizeof(PdosSection));
    pos = PDOS_TEXT_SCAN_START;
    nscan = 0u;
    while (pdos_text_record(data, size, &pos, &r)) {
        scan[nscan++] = r;
        if (r.off >= PDOS_TEXT_INDEX_BYTES && data[r.off] == '*') {
            out->sec[out->count++].name = r;
        }
    }
    for (i = 0u; i < out->count && result == PDOS_D_OK; i++) {
        PdosSection *s = &out->sec[i];
        uint32_t recs = 0u, len = 0u;
        int c;
        pdos_section_lookup(data, size, data + s->name.off, s->name.len, scan, nscan, &s->lookup);
        s->records = -1;
        if (s->lookup.how == PDOS_LOOKUP_NONE) {
            continue;
        }
        c = collect(data, size, s->lookup.after, NULL, &recs, &len);
        if (c < 0) {
            result = PDOS_D_TEXT;
        } else if (c > 0) {
            s->records = (int32_t)recs;
            s->text_len = len;
            total += len;
        }
    }
    if (result == PDOS_D_OK) {
        out->text = (uint8_t *)host_alloc(total != 0u ? total : 1u);
        for (i = 0u; i < out->count; i++) {
            PdosSection *s = &out->sec[i];
            uint32_t recs, len;
            if (s->records < 0) {
                continue;
            }
            (void)collect(data, size, s->lookup.after, out->text + at, &recs, &len);
            s->text = out->text + at;
            at += len;
        }
        out->data = data;
        out->size = size;
    }
    host_free(scan);
    if (result != PDOS_D_OK) {
        pdos_sections_free(out);
    }
    return result;
}

int pdos_sections_find(const PdosSections *s, const char *name, const uint8_t **text, uint32_t *len)
{
    uint32_t i, n = (uint32_t)strlen(name);
    for (i = 0u; i < s->count; i++) {
        const PdosSection *e = &s->sec[i];
        if (cstr_eq(s->data + e->name.off, e->name.len, (const uint8_t *)name, n)) {
            if (e->records < 0) {
                break;
            }
            if (text != NULL) {
                *text = e->text;
            }
            if (len != NULL) {
                *len = e->text_len;
            }
            return (int)e->records;
        }
    }
    if (text != NULL) {
        *text = NULL;
    }
    if (len != NULL) {
        *len = 0u;
    }
    return -1;
}
