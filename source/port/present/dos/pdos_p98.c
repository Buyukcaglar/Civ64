/*
 * pdos_p98.c - the PC-98 edition's pictures and sprite files (pdos_p98.h; docs/pc98-graphics-record.md 2).
 *
 * A picture: the header (10dc:2161: 4800h, 38h, 640, 400, then 24 words of palette), then four chunks, a
 * length word and the code of one plane each (2a1b:019a, blue, red, green, intensity), each decoded by
 * 2ab6:000e into 32000 bytes of video memory.  The plane code is LZ77 with flag bits (as LZEXE's): a flag
 * word read low bit first, refilled as soon as its 16th bit is used; bit 1 copies a byte; bits 0 0 a b take
 * a + 2 bytes (a, b the next two bits, first the high one) from 256 - byte back; bits 0 1 take a word w,
 * offset (w >> 11 | E0h) << 8 | (w & FFh) (13 bits back), count w >> 8 & 7 plus 2, or when that is 0 the
 * next byte: 0 ends the plane, 1 is the program's segment step (nothing here), else that byte plus 1.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_p98.h"

#define P98_SIG 0x4800u            /* the first word, 10dc:2183 */
#define P98_HEADER 0x38u           /* the header's size, 4 words and 16 x 3 palette bytes */

typedef struct Lz {
    const uint8_t *p;
    uint32_t n;                    /* the file's size: the code may run to the end (the last plane) */
    uint32_t pos;
    uint16_t flags;
    uint32_t left;                 /* flag bits left in `flags` */
    int stale;                     /* the flag word was refilled from past the file's end */
} Lz;

static int lz_byte(Lz *z, uint8_t *v)
{
    if (z->pos >= z->n) {
        return PDOS_D_TRUNC;
    }
    *v = z->p[z->pos++];
    return PDOS_D_OK;
}

/* the 2ab6:002d step: shift the flag word, refill it after its 16th bit */
static int lz_bit(Lz *z, uint32_t *b)
{
    if (z->stale) {
        return PDOS_D_TRUNC;
    }
    *b = z->flags & 1u;
    z->flags = (uint16_t)(z->flags >> 1);
    if (--z->left == 0u) {
        if (z->pos > z->n || z->n - z->pos < 2u) {
            z->stale = 1;          /* refused only when one of its bits is used */
            z->pos = z->n;
        } else {
            z->flags = pdos_le16(z->p + z->pos);
            z->pos += 2u;
        }
        z->left = 16u;
    }
    return PDOS_D_OK;
}

/* one plane from p[start..): its bytes beyond 32000 are dropped (they are not in the visible plane, and
 * a copy into the plane never reads them); *end = the position after its end byte */
static int lz_plane(const uint8_t *p, uint32_t n, uint32_t start, uint8_t *out, uint32_t *end)
{
    Lz z;
    uint32_t len = 0u;
    int r;

    if (start > n || n - start < 2u) {
        return PDOS_D_TRUNC;
    }
    z.p = p;
    z.n = n;
    z.pos = start + 2u;
    z.flags = pdos_le16(p + start);
    z.left = 16u;
    z.stale = 0;
    for (;;) {
        uint32_t b, count;
        uint32_t back;
        uint8_t lo, hi;

        if ((r = lz_bit(&z, &b)) != PDOS_D_OK) {
            return r;
        }
        if (b) {                                    /* 2ab6:0039 */
            if ((r = lz_byte(&z, &lo)) != PDOS_D_OK) {
                return r;
            }
            if (len < PDOS_P98_PLANE) {
                out[len] = lo;
            }
            len++;
            continue;
        }
        if ((r = lz_bit(&z, &b)) != PDOS_D_OK) {
            return r;
        }
        if (!b) {                                   /* 2ab6:004a: a short copy */
            uint32_t a, c;
            if ((r = lz_bit(&z, &a)) != PDOS_D_OK || (r = lz_bit(&z, &c)) != PDOS_D_OK ||
                (r = lz_byte(&z, &lo)) != PDOS_D_OK) {
                return r;
            }
            count = (a << 1 | c) + 2u;
            back = 256u - lo;
        } else {                                    /* 2ab6:006c: a long copy */
            if ((r = lz_byte(&z, &lo)) != PDOS_D_OK || (r = lz_byte(&z, &hi)) != PDOS_D_OK) {
                return r;
            }
            back = 65536u - (((uint32_t)(hi >> 3) | 0xE0u) << 8 | lo);
            count = hi & 7u;
            if (count != 0u) {
                count += 2u;
            } else {
                uint8_t e;
                if ((r = lz_byte(&z, &e)) != PDOS_D_OK) {
                    return r;
                }
                if (e == 0u) {                      /* 2ab6:00bb */
                    *end = z.pos;
                    return len < PDOS_P98_PLANE ? PDOS_D_SIZE : PDOS_D_OK;
                }
                if (e == 1u) {                      /* 2ab6:0095: the segment step */
                    continue;
                }
                count = (uint32_t)e + 1u;
            }
        }
        if (back > len) {
            return PDOS_D_LZW;                      /* before the plane: the memory below it */
        }
        while (count-- > 0u) {
            if (len < PDOS_P98_PLANE) {
                out[len] = out[len - back];
            }
            len++;
        }
    }
}

int pdos_p98_pic_decode(const uint8_t *p, uint32_t n, PdosP98Pic *out, uint8_t *buf)
{
    uint8_t *planes = buf + PDOS_P98_PX;
    uint32_t pos, k, i;

    memset(out, 0, sizeof *out);
    if (n < P98_HEADER + 2u) {
        return PDOS_D_TRUNC;
    }
    if (pdos_le16(p) != P98_SIG || pdos_le16(p + 2) != P98_HEADER) {
        return PDOS_D_CHUNK;
    }
    if (pdos_le16(p + 4) != PDOS_P98_WIDTH || pdos_le16(p + 6) != PDOS_P98_HEIGHT) {
        return PDOS_D_SIZE;
    }
    for (i = 0; i < 48u; i++) {
        out->rgb4[i / 3u][i % 3u] = (uint8_t)(p[8u + i] & 0x0Fu);
    }
    pos = P98_HEADER;
    for (k = 0; k < 4u; k++) {
        uint32_t len, end;
        int r;
        if (pos > n || n - pos < 2u) {
            return PDOS_D_TRUNC;
        }
        len = pdos_le16(p + pos);
        if (k < 3u && n - pos - 2u < len) {
            return PDOS_D_TRUNC;
        }
        r = lz_plane(p, n, pos + 2u, planes + k * PDOS_P98_PLANE, &end);
        if (r != PDOS_D_OK) {
            return r;
        }
        if (end > pos + 2u + len) {
            if (k < 3u) {
                return PDOS_D_CHUNK;                /* the next plane's length word would be misread */
            }
            out->overrun = 1u;
        }
        pos += 2u + len;
    }
    for (i = 0; i < PDOS_P98_PX; i++) {
        uint32_t byte = i >> 3, m = 0x80u >> (i & 7u);
        uint8_t c = 0;
        for (k = 0; k < 4u; k++) {
            if (planes[k * PDOS_P98_PLANE + byte] & m) {
                c = (uint8_t)(c | 1u << k);
            }
        }
        buf[i] = c;
    }
    out->px = buf;
    return PDOS_D_OK;
}

int pdos_p98_spc_open(const uint8_t *p, uint32_t n, PdosP98Spc *out)
{
    uint32_t i;

    memset(out, 0, sizeof *out);
    if (n < 2u) {
        return PDOS_D_TRUNC;
    }
    out->count = pdos_le16(p);
    if (out->count == 0u) {
        return PDOS_D_SIZE;
    }
    if ((n - 2u) / 2u < out->count) {
        return PDOS_D_TRUNC;
    }
    for (i = 0; i < out->count; i++) {
        uint32_t q = (uint32_t)pdos_le16(p + 2u + 2u * i) * 16u, w, h, y;
        if (q > n || n - q < 4u) {
            return PDOS_D_TRUNC;
        }
        w = pdos_le16(p + q);
        h = pdos_le16(p + q + 2u);
        if (w == 0u || h == 0u) {
            return PDOS_D_SIZE;
        }
        q += 4u;
        for (y = 0; y < h; y++) {
            uint32_t bytes;
            if (n - q < 4u) {
                return PDOS_D_TRUNC;
            }
            bytes = pdos_le16(p + q);
            q += 4u;
            if ((n - q) / 4u < bytes) {
                return PDOS_D_TRUNC;
            }
            q += 4u * bytes;
        }
    }
    out->p = p;
    out->n = n;
    return PDOS_D_OK;
}

void pdos_p98_spc_size(const PdosP98Spc *s, uint32_t i, uint16_t *w, uint16_t *h)
{
    uint32_t q;

    *w = *h = 0;
    if (s->p == NULL || i >= s->count) {
        return;
    }
    q = (uint32_t)pdos_le16(s->p + 2u + 2u * i) * 16u;
    *w = pdos_le16(s->p + q);
    *h = pdos_le16(s->p + q + 2u);
}

void pdos_p98_spc_draw(const PdosP98Spc *s, uint32_t i, uint8_t *dst, int32_t stride, int32_t dw, int32_t dh,
                       int32_t x, int32_t y)
{
    static const uint8_t bit_of[4] = {2u, 1u, 8u, 4u};   /* red, blue, intensity, green (1000:1e50) */
    uint32_t q, w, h, row;

    if (s->p == NULL || i >= s->count) {
        return;
    }
    q = (uint32_t)pdos_le16(s->p + 2u + 2u * i) * 16u;
    w = pdos_le16(s->p + q);
    h = pdos_le16(s->p + q + 2u);
    q += 4u;
    for (row = 0; row < h; row++) {
        uint32_t bytes = pdos_le16(s->p + q), first = pdos_le16(s->p + q + 2u), j;
        int32_t py = y + (int32_t)row;
        q += 4u;
        for (j = 0; j < bytes; j++, q += 4u) {
            uint32_t b;
            if (py < 0 || py >= dh) {
                continue;
            }
            for (b = 0; b < 8u; b++) {
                uint32_t sx = (first + j) * 8u + b, k;
                int32_t px = x + (int32_t)sx;
                uint8_t c = 0, m = (uint8_t)(0x80u >> b);
                if (sx >= w || px < 0 || px >= dw) {
                    continue;
                }
                for (k = 0; k < 4u; k++) {
                    if (s->p[q + k] & m) {
                        c = (uint8_t)(c | bit_of[k]);
                    }
                }
                if (c != 0u) {
                    dst[(size_t)py * (size_t)stride + (size_t)px] = c;
                }
            }
        }
    }
}
