/*
 * pdos_font.c - FONTS.CV (pdos_font.h; design ext-d1-draft-E.md E.7).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_font.h"

int pdos_font_parse(const uint8_t *data, uint32_t size, PdosFontSet *out)
{
    uint32_t count, n;
    memset(out, 0, sizeof *out);
    if (size < 2u) {
        return PDOS_D_TRUNC;
    }
    count = pdos_le16(data);
    if (count < 1u || count > PDOS_FONT_MAX || 2u + 2u * count > size) {
        return PDOS_D_FONT;
    }
    for (n = 1u; n <= count; n++) {
        PdosFont *f = &out->font[n];
        uint32_t p = pdos_le16(data + 2u * n);
        uint32_t rows, end;
        if (p < 8u || p > size) {
            return PDOS_D_FONT;
        }
        f->first = data[p - 8u];
        f->last = data[p - 7u];
        f->bpr = data[p - 6u];
        f->fixed = data[p - 5u];
        f->height = data[p - 4u];
        f->spacing = data[p - 3u];
        f->extra = data[p - 2u];
        f->byte7 = data[p - 1u];
        if (f->last < f->first || (f->bpr != 1u && f->bpr != 2u)) {
            return PDOS_D_FONT;
        }
        f->k = (uint16_t)(f->last - f->first + 1u);
        f->bitmap = p;
        f->stride = (uint32_t)f->k << (f->bpr - 1u);
        rows = (uint32_t)f->height + f->extra;
        end = p + f->stride * rows;            /* at most 255 + 512 * 510: no overflow */
        if (end > size) {
            return PDOS_D_FONT;
        }
        if (f->fixed == 0u) {
            if (p - 8u < f->k) {
                return PDOS_D_FONT;
            }
            f->widths = data + (p - 8u - f->k);
        }
    }
    out->data = data;
    out->size = size;
    out->count = (int)count;
    return PDOS_D_OK;
}

const PdosFont *pdos_fontset_font(const PdosFontSet *s, int n)
{
    if (s == NULL || n < 1 || n > s->count) {
        return NULL;
    }
    return &s->font[n];
}

uint16_t pdos_fontset_row(const PdosFontSet *s, int n, int code, int row)
{
    const PdosFont *f = pdos_fontset_font(s, n);
    uint32_t a;
    uint8_t hi, lo;
    if (f == NULL || code < f->first || code > f->last || row < 0 ||
        row >= (int)f->height + (int)f->extra) {
        return 0u;
    }
    a = f->bitmap + (uint32_t)row * f->stride + (uint32_t)(code - f->first) * f->bpr;
    hi = a < s->size ? s->data[a] : 0u;
    lo = a + 1u < s->size ? s->data[a + 1u] : 0u;   /* xchg bl, bh: the first byte is the high one */
    return (uint16_t)((uint32_t)hi << 8 | lo);
}

int16_t pdos_fontset_advance(const PdosFontSet *s, int n, int code)
{
    const PdosFont *f = pdos_fontset_font(s, n);
    uint8_t v;
    if (f == NULL || code < 0 || code >= 0x80 || code < f->first || code > f->last) {
        return 0;
    }
    v = (uint8_t)((f->fixed != 0u ? f->fixed : f->widths[code - f->first]) + f->spacing);
    return (int16_t)(v >= 0x80u ? (int)v - 256 : (int)v);
}

uint8_t pdos_fontset_line_height(const PdosFontSet *s, int n)
{
    const PdosFont *f = pdos_fontset_font(s, n);
    return f == NULL ? 0u : (uint8_t)(f->height + f->extra);
}
