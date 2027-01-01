/* Portable, bounded Amiga asset decoding. Format evidence and the independent
 * inspection reader: gen/amiga/assets.py. RNC1 protocol reference: ScummVM's
 * common/compression/rnc_deco.cpp; IFF layout: Commodore ILBM specification.
 * The readers use no emulated memory, clock, RNG, or file operations. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "host.h"
#include "amiga_resource.h"

static uint16_t abe16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] * 256u + p[1]);
}
static uint32_t abe32(const uint8_t *p)
{
    return ((uint32_t)abe16(p) << 16) | abe16(p + 2);
}
static uint16_t acrc(const uint8_t *p, uint32_t n)
{
    uint32_t i;
    uint16_t crc = 0u;
    for (i = 0u; i < n; i++) {
        int k;
        crc ^= p[i];
        for (k = 0; k < 8; k++) {
            crc = (uint16_t)((crc >> 1) ^ ((crc & 1u) ? 0xA001u : 0u));
        }
    }
    return crc;
}
typedef struct ArBits {
    const uint8_t *data;
    uint32_t size, pos, value;
    unsigned count;
    int error;
} ArBits;
typedef struct ArTree {
    uint16_t code[16];
    uint8_t length[16], count;
} ArTree;

static uint32_t ar_bits(ArBits *b, unsigned n)
{
    uint32_t value;
    if (b->error || n > 16u) { b->error = 1; return 0u; }
    while (b->count < n) {
        uint32_t word;
        if (b->pos >= b->size) { b->error = 1; return 0u; }
        word = b->data[b->pos];
        if (b->size - b->pos > 1u) word |= (uint32_t)b->data[b->pos + 1u] << 8;
        b->pos += 2u;
        b->value |= word << b->count;
        b->count += 16u;
    }
    value = b->value & ((1u << n) - 1u);
    b->value >>= n;
    b->count -= n;
    return value;
}
static int ar_tree(ArBits *b, ArTree *t)
{
    uint32_t count = ar_bits(b, 5u), code = 0u;
    unsigned i, width;
    if (b->error || count > 16u) return 0;
    if (count == 0u) return t->count != 0u;
    memset(t, 0, sizeof *t);
    t->count = (uint8_t)count;
    for (i = 0u; i < count; i++) t->length[i] = (uint8_t)ar_bits(b, 4u);
    if (b->error) return 0;
    for (width = 1u; width < 16u; width++) {
        for (i = 0u; i < count; i++) {
            if (t->length[i] == width) {
                if (code >= 65536u) return 0;
                t->code[i] = (uint16_t)(code >> (16u - width));
                code += 1u << (16u - width);
            }
        }
    }
    return code != 0u;
}
static uint32_t ar_number(ArBits *b, const ArTree *t)
{
    uint32_t code = 0u;
    unsigned width, i;
    for (width = 1u; width < 16u && !b->error; width++) {
        code = code * 2u + ar_bits(b, 1u);
        for (i = 0u; i < t->count; i++) {
            if (t->length[i] == width && t->code[i] == code) {
                return i < 2u ? i : (1u << (i - 1u)) + ar_bits(b, i - 1u);
            }
        }
    }
    b->error = 1;
    return 0u;
}
void amiga_buffer_free(AmigaBuffer *b)
{
    if (b != NULL) { if (b->data != NULL) host_free(b->data); memset(b, 0, sizeof *b); }
}
int amiga_resource_unpack(const uint8_t *data, uint32_t size, AmigaBuffer *out)
{
    ArBits bits;
    ArTree trees[3];
    uint32_t wanted, packed, used = 0u, block;
    int result = AMIGA_RESOURCE_FORMAT;
    if (out == NULL) return AMIGA_RESOURCE_RANGE;
    memset(out, 0, sizeof *out);
    if (data == NULL || size == 0u || size > AMIGA_RESOURCE_MAX + 18u) return AMIGA_RESOURCE_RANGE;
    if (size < 3u || memcmp(data, "RNC", 3u) != 0) {
        if (size > AMIGA_RESOURCE_MAX) return AMIGA_RESOURCE_RANGE;
        out->data = (uint8_t *)host_alloc(size);
        memcpy(out->data, data, size); out->size = size;
        return AMIGA_RESOURCE_OK;
    }
    if (size < 18u) return AMIGA_RESOURCE_TRUNCATED;
    if (data[3] != 1u) return AMIGA_RESOURCE_UNSUPPORTED;
    wanted = abe32(data + 4); packed = abe32(data + 8);
    if (wanted == 0u || wanted > AMIGA_RESOURCE_MAX || packed != size - 18u || data[17] == 0u)
        return AMIGA_RESOURCE_RANGE;
    if (acrc(data + 18, packed) != abe16(data + 14)) return AMIGA_RESOURCE_CRC;
    memset(&bits, 0, sizeof bits); memset(trees, 0, sizeof trees);
    bits.data = data + 18; bits.size = packed;
    if (ar_bits(&bits, 2u) != 0u || bits.error) return AMIGA_RESOURCE_UNSUPPORTED;
    out->data = (uint8_t *)host_alloc(wanted); out->size = wanted;
    for (block = 0u; block < data[17]; block++) {
        uint32_t count, j;
        if (!ar_tree(&bits, trees) || !ar_tree(&bits, trees + 1) || !ar_tree(&bits, trees + 2)) goto fail;
        count = ar_bits(&bits, 16u);
        if (bits.error || count == 0u) goto fail;
        for (j = 0u; j < count; j++) {
            uint32_t n = ar_number(&bits, trees);
            if (bits.error || n > wanted - used) goto fail;
            if (n != 0u) {
                if (bits.pos > bits.size || n > bits.size - bits.pos) goto fail;
                memcpy(out->data + used, bits.data + bits.pos, n);
                bits.pos += n; used += n;
            }
            if (j + 1u < count) {
                uint32_t distance = ar_number(&bits, trees + 1) + 1u;
                n = ar_number(&bits, trees + 2) + 2u;
                if (bits.error || distance > used || n > wanted - used) goto fail;
                while (n-- != 0u) { out->data[used] = out->data[used - distance]; used++; }
            }
        }
    }
    if (used != wanted) goto fail;
    if (acrc(out->data, wanted) != abe16(data + 12)) { result = AMIGA_RESOURCE_CRC; goto fail; }
    return AMIGA_RESOURCE_OK;
fail:
    amiga_buffer_free(out);
    return result;
}

void amiga_image_free(AmigaImage *image)
{
    if (image == NULL) return;
    if (image->pixels != NULL) host_free(image->pixels);
    if (image->alpha != NULL) host_free(image->alpha);
    memset(image, 0, sizeof *image);
}
static int ai_allocate(AmigaImage *image, uint16_t w, uint16_t h)
{
    if (w == 0u || h == 0u || w > AMIGA_IMAGE_MAX_W || h > AMIGA_IMAGE_MAX_H) return 0;
    image->width = w; image->height = h;
    image->pixels = (uint8_t *)host_alloc((size_t)w * h);
    image->alpha = (uint8_t *)host_alloc((size_t)w * h);
    memset(image->alpha, 255, (size_t)w * h);
    return 1;
}
typedef struct ApLzw {
    const uint8_t *data;
    uint32_t size, pos, bits;
    unsigned available, width, next, previous;
    uint16_t prefix[2048];
    uint8_t suffix[2048], stack[2049];
    unsigned stack_size;
} ApLzw;
static int ap_byte(ApLzw *z, uint8_t *byte)
{
    unsigned code, current, root, hops = 0u;
    if (z->stack_size != 0u) { *byte = z->stack[--z->stack_size]; return 1; }
    while (z->available < z->width) {
        if (z->pos > z->size || z->size - z->pos < 2u) return 0;
        z->bits |= (uint32_t)abe16(z->data + z->pos) << z->available;
        z->pos += 2u; z->available += 16u;
    }
    code = z->bits & ((1u << z->width) - 1u);
    z->bits >>= z->width; z->available -= z->width;
    if (code > z->next || code == 256u) return 0; /* first-entry stale prefix is never admitted */
    current = code;
    if (code == z->next) {
        if (z->next == 256u || z->previous >= z->next) return 0;
        root = z->previous;
        while (root >= 256u) {
            if (root >= z->next || root == 256u || ++hops > 2048u) return 0;
            root = z->prefix[root];
        }
        z->stack[z->stack_size++] = (uint8_t)root;
        current = z->previous;
    }
    while (current >= 256u) {
        if (current >= z->next || current == 256u || ++hops > 2048u || z->stack_size >= 2048u) return 0;
        z->stack[z->stack_size++] = z->suffix[current];
        current = z->prefix[current];
    }
    z->stack[z->stack_size++] = (uint8_t)current;
    z->prefix[z->next] = (uint16_t)z->previous;
    z->suffix[z->next] = (uint8_t)current;
    z->next++;
    if (z->next == (1u << z->width)) {
        z->width++;
        if (z->width == 12u) { z->width = 9u; z->next = 256u; }
    }
    z->previous = code;
    *byte = z->stack[--z->stack_size];
    return 1;
}
static int ai_pix(const uint8_t *data, uint32_t size, AmigaImage *image)
{
    ApLzw *z;
    uint32_t wanted, used = 0u;
    unsigned i;
    uint8_t last = 0u;
    int result = AMIGA_RESOURCE_FORMAT;
    if (size < 74u) return AMIGA_RESOURCE_TRUNCATED;
    if (data[0] != 2u || data[1] != 6u || data[71] != 11u) return AMIGA_RESOURCE_UNSUPPORTED;
    if (abe16(data + 2) > 320u || abe16(data + 4) > 200u || !ai_allocate(image, abe16(data + 2), abe16(data + 4)))
        return AMIGA_RESOURCE_RANGE;
    image->colours = 32u;
    for (i = 0u; i < 32u; i++) {
        uint16_t colour = abe16(data + 6u + 2u * i);
        if (colour > 0xfffu) return AMIGA_RESOURCE_FORMAT;
        image->rgb[3u * i] = (uint8_t)(((colour >> 8) & 15u) * 17u);
        image->rgb[3u * i + 1u] = (uint8_t)(((colour >> 4) & 15u) * 17u);
        image->rgb[3u * i + 2u] = (uint8_t)((colour & 15u) * 17u);
    }
    z = (ApLzw *)host_alloc(sizeof *z);
    z->data = data; z->size = size; z->pos = 72u; z->bits = data[70];
    z->available = 8u; z->width = 9u; z->next = 256u;
    wanted = (uint32_t)image->width * image->height;
    while (used < wanted) {
        uint8_t byte;
        uint32_t count = 1u;
        if (!ap_byte(z, &byte)) goto done;
        if (byte == 0x90u) {
            if (!ap_byte(z, &byte)) goto done;
            if (byte == 0u) last = 0x90u;
            else {
                if (byte == 1u) goto done;
                count = (uint32_t)byte - 1u;
            }
        } else last = byte;
        if (last >= 32u || count > wanted - used) goto done;
        memset(image->pixels + used, last, count); used += count;
    }
    result = AMIGA_RESOURCE_OK;
done:
    host_free(z);
    return result;
}

static int ai_ilbm(const uint8_t *data, uint32_t size, AmigaImage *image)
{
    const uint8_t *header = NULL, *palette = NULL, *body = NULL, *mode = NULL;
    uint32_t end, pos = 12u, palette_size = 0u, body_size = 0u, row, total, src = 0u, used = 0u;
    uint8_t *planar;
    unsigned planes, masking, compression, y, p, x;
    int result = AMIGA_RESOURCE_FORMAT;
    if (size < 12u || memcmp(data, "FORM", 4u) != 0 || memcmp(data + 8, "ILBM", 4u) != 0)
        return AMIGA_RESOURCE_UNSUPPORTED;
    if (abe32(data + 4) > size - 8u) return AMIGA_RESOURCE_TRUNCATED;
    end = abe32(data + 4) + 8u;
    while (pos < end) {
        const uint8_t *tag;
        uint32_t n;
        if (end - pos < 8u) return AMIGA_RESOURCE_TRUNCATED;
        tag = data + pos; n = abe32(tag + 4); pos += 8u;
        if (n > end - pos || (n & 1u) > end - pos - n) return AMIGA_RESOURCE_TRUNCATED;
        if (memcmp(tag, "BMHD", 4u) == 0) {
            if (header != NULL || n != 20u) return AMIGA_RESOURCE_FORMAT;
            header = data + pos;
        } else if (memcmp(tag, "CMAP", 4u) == 0) {
            if (palette != NULL || n == 0u || n > 768u || n % 3u != 0u) return AMIGA_RESOURCE_FORMAT;
            palette = data + pos; palette_size = n;
        } else if (memcmp(tag, "BODY", 4u) == 0) {
            if (body != NULL) return AMIGA_RESOURCE_FORMAT;
            body = data + pos; body_size = n;
        } else if (memcmp(tag, "CAMG", 4u) == 0) {
            if (mode != NULL || n != 4u) return AMIGA_RESOURCE_FORMAT;
            mode = data + pos;
        }
        pos += n + (n & 1u);
    }
    if (header == NULL || palette == NULL || body == NULL) return AMIGA_RESOURCE_FORMAT;
    image->display_mode = mode != NULL ? abe32(mode) : 0u;
    if ((image->display_mode & 0x880u) != 0u) return AMIGA_RESOURCE_UNSUPPORTED;
    planes = header[8]; masking = header[9]; compression = header[10];
    if (planes == 0u || planes > 8u || masking > 2u || compression > 1u) return AMIGA_RESOURCE_UNSUPPORTED;
    if (!ai_allocate(image, abe16(header), abe16(header + 2))) return AMIGA_RESOURCE_RANGE;
    image->colours = (uint16_t)(palette_size / 3u);
    image->masking = (uint8_t)masking; image->transparent = abe16(header + 12);
    for (pos = 0u; pos < palette_size; pos++) image->rgb[pos] = (uint8_t)((palette[pos] >> 4) * 17u);
    row = (((uint32_t)image->width + 15u) / 16u) * 2u;
    total = row * (planes + (masking == 1u ? 1u : 0u)) * image->height;
    planar = (uint8_t *)host_alloc(total);
    if (compression == 0u) {
        if (body_size != total) goto done;
        memcpy(planar, body, total);
    } else {
        while (used < total) {
            uint32_t n;
            uint8_t control;
            if (src >= body_size) goto done;
            control = body[src++];
            if (control == 128u) continue;
            n = control < 128u ? (uint32_t)control + 1u : 257u - control;
            if (n > row - used % row) goto done;
            if (control < 128u) {
                if (n > body_size - src) goto done;
                memcpy(planar + used, body + src, n); src += n;
            } else {
                if (src >= body_size) goto done;
                memset(planar + used, body[src++], n);
            }
            used += n;
        }
    }
    for (y = 0u; y < image->height; y++) {
        for (p = 0u; p < planes; p++) {
            uint32_t start = (y * (planes + (masking == 1u ? 1u : 0u)) + p) * row;
            for (x = 0u; x < image->width; x++) {
                image->pixels[(uint32_t)y * image->width + x] |=
                    (uint8_t)(((planar[start + x / 8u] >> (7u - x % 8u)) & 1u) << p);
            }
        }
        for (x = 0u; x < image->width; x++) {
            uint32_t at = (uint32_t)y * image->width + x;
            if (image->pixels[at] >= image->colours) goto done;
            if (masking == 2u && image->pixels[at] == image->transparent) image->alpha[at] = 0u;
            if (masking == 1u) {
                uint32_t start = (y * (planes + 1u) + planes) * row;
                image->alpha[at] = (uint8_t)(((planar[start + x / 8u] >> (7u - x % 8u)) & 1u) ? 255u : 0u);
            }
        }
    }
    result = AMIGA_RESOURCE_OK;
done:
    host_free(planar);
    return result;
}
int amiga_image_decode(const uint8_t *data, uint32_t size, AmigaImage *out)
{
    AmigaBuffer raw;
    int result;
    if (out == NULL) return AMIGA_RESOURCE_RANGE;
    memset(out, 0, sizeof *out);
    result = amiga_resource_unpack(data, size, &raw);
    if (result != AMIGA_RESOURCE_OK) return result;
    result = raw.size >= 2u && raw.data[0] == 2u && raw.data[1] == 6u ?
        ai_pix(raw.data, raw.size, out) : ai_ilbm(raw.data, raw.size, out);
    amiga_buffer_free(&raw);
    if (result != AMIGA_RESOURCE_OK) amiga_image_free(out);
    return result;
}
void amiga_font_free(AmigaFont *font)
{
    if (font == NULL) return;
    amiga_buffer_free(&font->raw);
    memset(font, 0, sizeof *font);
}
static int16_t asigned16(uint16_t word)
{
    return (int16_t)(word < 0x8000u ? (int32_t)word : (int32_t)word - 65536);
}
int amiga_font_glyph(const AmigaFont *f, unsigned code, AmigaGlyph *glyph)
{
    uint32_t index;
    if (f == NULL || glyph == NULL || f->body == NULL || code < f->first || code > f->last) return 0;
    index = code - f->first;
    glyph->bit_offset = abe16(f->body + f->locations + index * 4u);
    glyph->width = abe16(f->body + f->locations + index * 4u + 2u);
    glyph->advance = f->spacing != 0u ? asigned16(abe16(f->body + f->spacing + index * 2u)) : asigned16(f->nominal_width);
    glyph->bearing = f->kerning != 0u ? asigned16(abe16(f->body + f->kerning + index * 2u)) : 0;
    return 1;
}
int amiga_font_pixel(const AmigaFont *f, const AmigaGlyph *g, unsigned x, unsigned y)
{
    uint32_t bit, at;
    if (f == NULL || g == NULL || f->body == NULL || x >= g->width || y >= f->height) return 0;
    bit = (uint32_t)g->bit_offset + x;
    if (bit >= (uint32_t)f->modulo * 8u) return 0;
    at = f->bitmap + (uint32_t)y * f->modulo + bit / 8u;
    if (at >= f->body_size) return 0;
    return (f->body[at] >> (7u - bit % 8u)) & 1u;
}
int amiga_font_decode(const uint8_t *data, uint32_t size, AmigaFont *out)
{
    uint32_t body_size, pos, count, i;
    uint8_t *relocated = NULL;
    const uint8_t *raw, *body;
    int result, ended = 0;
    if (out == NULL) return AMIGA_RESOURCE_RANGE;
    memset(out, 0, sizeof *out);
    result = amiga_resource_unpack(data, size, &out->raw);
    if (result != AMIGA_RESOURCE_OK) return result;
    raw = out->raw.data; size = out->raw.size;
    result = AMIGA_RESOURCE_FORMAT;
    if (size < 32u || abe32(raw) != 1011u || abe32(raw + 4) != 0u || abe32(raw + 8) != 1u ||
        abe32(raw + 12) != 0u || abe32(raw + 16) != 0u || abe32(raw + 24) != 1001u) goto fail;
    if (abe32(raw + 28) > (size - 32u) / 4u || abe32(raw + 28) > (abe32(raw + 20) & 0x3fffffffu)) goto fail;
    body_size = abe32(raw + 28) * 4u;
    if (body_size < 110u) goto fail;
    body = raw + 32u;
    if (abe32(body) != 0x70004e75u || abe16(body + 18) != 0xf80u) goto fail;
    /* FSF_COLORFONT requires ColorTextFont tables that this monochrome reader
       deliberately does not interpret (TextFont.tf_Style is body offset 80). */
    if ((body[80] & 0x40u) != 0u) { result = AMIGA_RESOURCE_UNSUPPORTED; goto fail; }
    relocated = (uint8_t *)host_alloc(body_size);
    pos = 32u + body_size;
    while (pos <= size && size - pos >= 4u) {
        uint32_t tag = abe32(raw + pos); pos += 4u;
        if (tag == 1010u) { ended = pos == size; break; }
        if (tag == 1008u) {
            for (;;) {
                if (pos > size || size - pos < 4u) goto fail;
                count = abe32(raw + pos); pos += 4u;
                if (count == 0u) break;
                if (size - pos < 4u || count > (size - pos - 4u) / 4u) goto fail;
                pos += count * 4u + 4u;
            }
            continue;
        }
        if (tag != 1004u) goto fail;
        for (;;) {
            if (pos > size || size - pos < 4u) goto fail;
            count = abe32(raw + pos); pos += 4u;
            if (count == 0u) break;
            if (size - pos < 4u || abe32(raw + pos) != 0u) goto fail;
            pos += 4u;
            if (count > (size - pos) / 4u) goto fail;
            for (i = 0u; i < count; i++) {
                uint32_t at = abe32(raw + pos); pos += 4u;
                if ((at & 1u) != 0u || at > body_size - 4u || relocated[at]) goto fail;
                relocated[at] = 1u;
            }
        }
    }
    if (!ended) goto fail;
    out->body = body; out->body_size = body_size;
    out->height = abe16(body + 78); out->nominal_width = abe16(body + 82); out->baseline = abe16(body + 84);
    out->first = body[90]; out->last = body[91]; out->bitmap = abe32(body + 92);
    out->modulo = abe16(body + 96); out->locations = abe32(body + 98);
    out->spacing = abe32(body + 102); out->kerning = abe32(body + 106);
    if (!relocated[92] || !relocated[98] || (out->spacing && !relocated[102]) || (out->kerning && !relocated[106])) goto fail;
    if (out->height == 0u || out->height > 64u || out->baseline >= out->height ||
        out->nominal_width > 0x7fffu || out->modulo == 0u || out->first > out->last ||
        out->bitmap >= body_size || (uint32_t)out->modulo * out->height > body_size - out->bitmap) goto fail;
    count = (uint32_t)out->last - out->first + 1u;
    if (out->locations >= body_size || count * 4u > body_size - out->locations ||
        out->spacing >= body_size || (out->spacing && count * 2u > body_size - out->spacing) ||
        out->kerning >= body_size || (out->kerning && count * 2u > body_size - out->kerning)) goto fail;
    for (i = out->first; i <= out->last; i++) {
        AmigaGlyph glyph;
        if (!amiga_font_glyph(out, i, &glyph) || glyph.width > 64u ||
            (uint32_t)glyph.bit_offset + glyph.width > (uint32_t)out->modulo * 8u) goto fail;
    }
    host_free(relocated);
    return AMIGA_RESOURCE_OK;
fail:
    if (relocated != NULL) host_free(relocated);
    amiga_font_free(out);
    return result;
}
const char *amiga_resource_reason(int result)
{
    switch (result) {
    case AMIGA_RESOURCE_OK: return "Decoded";
    case AMIGA_RESOURCE_TRUNCATED: return "Truncated Amiga resource";
    case AMIGA_RESOURCE_FORMAT: return "Malformed Amiga resource";
    case AMIGA_RESOURCE_RANGE: return "Amiga resource size or index out of range";
    case AMIGA_RESOURCE_CRC: return "Amiga resource CRC mismatch";
    case AMIGA_RESOURCE_UNSUPPORTED: return "Unsupported Amiga resource format";
    default: return "Unknown Amiga resource error";
    }
}
