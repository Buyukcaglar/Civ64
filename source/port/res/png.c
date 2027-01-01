/*
 * png.c - a reader of PNG images held in memory (extension WL5; png.h) and, for Modern (MODERN-03a/04), the
 * reader of every PNG with its alpha and a writer.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "png.h"
#include "zip.h"

static int fail(char *err, size_t n, const char *msg)
{
    size_t k = strlen(msg);
    if (err != NULL && n > 0u) {
        if (k >= n) {
            k = n - 1u;
        }
        memcpy(err, msg, k);
        err[k] = '\0';
    }
    return -1;
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint32_t adler32(const uint8_t *p, size_t len)
{
    uint32_t a = 1u;
    uint32_t b = 0u;
    while (len > 0u) {
        size_t k = len < 5552u ? len : 5552u;   /* MODERN-15: the sums stay below 2^32 (zlib's NMAX) */
        len -= k;
        while (k-- > 0u) {
            a += *p++;
            b += a;
        }
        a %= 65521u;
        b %= 65521u;
    }
    return (b << 16) | a;
}

static uint8_t paeth(uint8_t a, uint8_t b, uint8_t c)
{
    int p = (int)a + (int)b - (int)c;
    int pa = p > (int)a ? p - (int)a : (int)a - p;
    int pb = p > (int)b ? p - (int)b : (int)b - p;
    int pc = p > (int)c ? p - (int)c : (int)c - p;
    if (pa <= pb && pa <= pc) {
        return a;
    }
    return pb <= pc ? b : c;
}

/* the rows' filters undone in place (raw: h rows of 1 + stride bytes); 0, or -1 for an unknown filter type */
static int unfilter(uint8_t *raw, uint32_t h, uint32_t stride, uint32_t bpp)
{
    uint32_t y;
    const uint8_t *prev = NULL;
    for (y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * (stride + 1u);
        uint8_t f = row[0];
        uint8_t *cur = row + 1;
        uint32_t x;
        if (f > 4u) {
            return -1;
        }
        if (prev != NULL && f != 0u) {
            /* MODERN-15: per filter type (the loop below's arithmetic; paeth(0, b, 0) is b) */
            uint32_t x0 = bpp < stride ? bpp : stride;
            switch (f) {
            case 1:
                for (x = bpp; x < stride; x++) {
                    cur[x] = (uint8_t)(cur[x] + cur[x - bpp]);
                }
                break;
            case 2:
                for (x = 0; x < stride; x++) {
                    cur[x] = (uint8_t)(cur[x] + prev[x]);
                }
                break;
            case 3:
                for (x = 0; x < x0; x++) {
                    cur[x] = (uint8_t)(cur[x] + (uint8_t)(prev[x] / 2u));
                }
                for (; x < stride; x++) {
                    cur[x] = (uint8_t)(cur[x] + (uint8_t)(((unsigned)cur[x - bpp] + (unsigned)prev[x]) / 2u));
                }
                break;
            default:
                for (x = 0; x < x0; x++) {
                    cur[x] = (uint8_t)(cur[x] + prev[x]);
                }
                for (; x < stride; x++) {
                    cur[x] = (uint8_t)(cur[x] + paeth(cur[x - bpp], prev[x], prev[x - bpp]));
                }
                break;
            }
            prev = cur;
            continue;
        }
        for (x = 0; x < stride; x++) {
            uint8_t a = (uint8_t)(x >= bpp ? cur[x - bpp] : 0u);
            uint8_t b = (uint8_t)(prev != NULL ? prev[x] : 0u);
            uint8_t c = (uint8_t)((prev != NULL && x >= bpp) ? prev[x - bpp] : 0u);
            switch (f) {
            case 1:
                cur[x] = (uint8_t)(cur[x] + a);
                break;
            case 2:
                cur[x] = (uint8_t)(cur[x] + b);
                break;
            case 3:
                cur[x] = (uint8_t)(cur[x] + (uint8_t)(((unsigned)a + (unsigned)b) / 2u));
                break;
            case 4:
                cur[x] = (uint8_t)(cur[x] + paeth(a, b, c));
                break;
            default:
                break;
            }
        }
        prev = cur;
    }
    return 0;
}

int png_decode(const uint8_t *data, uint32_t size, int32_t max_side, PngImage *img, char *err, size_t n)
{
    static const uint8_t sig[8] = {0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    uint32_t pal[256];
    uint32_t npal = 0u;
    uint32_t w = 0u;
    uint32_t h = 0u;
    uint32_t depth = 0u;
    uint32_t ctype = 0u;
    uint32_t chans;
    uint32_t bits;
    uint32_t stride;
    uint32_t bpp;
    uint32_t idat_total = 0u;
    uint32_t raw_len;
    uint32_t used = 0u;
    uint32_t pos;
    uint32_t y;
    int idat_seen = 0;
    int idat_done = 0;
    int end = 0;
    uint8_t *z;
    uint8_t *raw;
    uint32_t zl = 0u;
    img->w = 0;
    img->h = 0;
    img->px = NULL;
    if (max_side > PNG_MAX_SIDE) {
        max_side = PNG_MAX_SIDE;         /* the rows' bytes stay far below 2^32 */
    }
    if (data == NULL || size < 8u + 25u || memcmp(data, sig, 8u) != 0) {
        return fail(err, n, "The file is not a PNG image (no PNG signature).");
    }
    /* the chunks: lengths, CRCs, order; IHDR's fields; PLTE; the IDAT bytes' total */
    for (pos = 8u; !end;) {
        uint32_t len;
        const uint8_t *type;
        if (size - pos < 12u) {
            return fail(err, n, "The PNG image ends before its IEND chunk.");
        }
        len = be32(data + pos);
        type = data + pos + 4u;
        if (len > 0x7FFFFFFFu || len > size - pos - 12u) {
            return fail(err, n, "A PNG chunk leaves the file.");
        }
        if (zip_crc32(0u, type, (size_t)len + 4u) != be32(data + pos + 8u + len)) {
            return fail(err, n, "A PNG chunk's CRC is wrong (the file is damaged).");
        }
        if (pos == 8u) {
            if (memcmp(type, "IHDR", 4u) != 0 || len != 13u) {
                return fail(err, n, "The PNG image does not start with its IHDR chunk.");
            }
            w = be32(type + 4u);
            h = be32(type + 8u);
            depth = type[12];
            ctype = type[13];
            if (type[14] != 0u || type[15] != 0u) {
                return fail(err, n, "The PNG image uses an unknown compression or filter method.");
            }
            if (type[16] != 0u) {
                return fail(err, n, "The PNG image is interlaced (not supported).");
            }
            if (!((depth == 8u && (ctype == 0u || ctype == 2u || ctype == 4u || ctype == 6u)) ||
                  (ctype == 3u && (depth == 1u || depth == 2u || depth == 4u || depth == 8u)))) {
                return fail(err, n, "The PNG image's colour type or bit depth is not supported.");
            }
            if (w == 0u || h == 0u || max_side < 1 || w > (uint32_t)max_side || h > (uint32_t)max_side) {
                return fail(err, n, "The PNG image's size is not accepted.");
            }
        } else if (memcmp(type, "IHDR", 4u) == 0) {
            return fail(err, n, "The PNG image has a second IHDR chunk.");
        } else if (memcmp(type, "PLTE", 4u) == 0) {
            uint32_t i;
            if (idat_seen || len == 0u || len % 3u != 0u || len > 768u) {
                return fail(err, n, "The PNG image's palette is not valid.");
            }
            npal = len / 3u;
            for (i = 0; i < npal; i++) {
                const uint8_t *c = type + 4u + 3u * i;
                pal[i] = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
            }
        } else if (memcmp(type, "IDAT", 4u) == 0) {
            if (idat_done) {
                return fail(err, n, "The PNG image's IDAT chunks are not consecutive.");
            }
            idat_seen = 1;
            idat_total += len;              /* at most the file's size: no wrap */
        } else if (memcmp(type, "IEND", 4u) == 0) {
            end = 1;
        } else if ((type[0] & 0x20u) == 0u) {
            return fail(err, n, "The PNG image has an unknown critical chunk.");
        }
        if (idat_seen && memcmp(type, "IDAT", 4u) != 0) {
            idat_done = 1;
        }
        pos += 12u + len;
    }
    if (!idat_seen || idat_total < 6u) {
        return fail(err, n, "The PNG image has no image data.");
    }
    if (ctype == 3u && npal == 0u) {
        return fail(err, n, "The PNG image has no palette.");
    }
    chans = ctype == 2u ? 3u : ctype == 6u ? 4u : ctype == 4u ? 2u : 1u;
    bits = chans * depth;
    stride = (w * bits + 7u) / 8u;          /* w <= max_side: no wrap for any accepted side */
    bpp = bits >= 8u ? bits / 8u : 1u;
    raw_len = h * (stride + 1u);
    z = (uint8_t *)host_alloc(idat_total);
    for (pos = 8u; pos < size;) {
        uint32_t len = be32(data + pos);
        if (memcmp(data + pos + 4u, "IDAT", 4u) == 0) {
            memcpy(z + zl, data + pos + 8u, len);
            zl += len;
        }
        if (memcmp(data + pos + 4u, "IEND", 4u) == 0) {
            break;
        }
        pos += 12u + len;
    }
    if ((z[0] & 0x0Fu) != 8u || (z[0] >> 4) > 7u || (z[1] & 0x20u) != 0u ||
        (((uint32_t)z[0] << 8) | z[1]) % 31u != 0u) {
        host_free(z);
        return fail(err, n, "The PNG image's data stream has a bad header.");
    }
    raw = (uint8_t *)host_alloc(raw_len);
    if (zip_inflate(z + 2u, zl - 2u, raw, raw_len, &used) != 0 || zl - 2u - used < 4u ||
        be32(z + 2u + used) != adler32(raw, raw_len)) {
        host_free(z);
        host_free(raw);
        return fail(err, n, "The PNG image's data do not inflate to its rows.");
    }
    host_free(z);
    if (unfilter(raw, h, stride, bpp) != 0) {
        host_free(raw);
        return fail(err, n, "The PNG image has an unknown row filter.");
    }
    img->px = (uint32_t *)host_alloc((size_t)w * (size_t)h * sizeof(uint32_t));
    for (y = 0; y < h; y++) {
        const uint8_t *row = raw + (size_t)y * (stride + 1u) + 1u;
        uint32_t *out = img->px + (size_t)y * w;
        uint32_t x;
        for (x = 0; x < w; x++) {
            uint32_t v;
            if (ctype == 3u) {
                uint32_t bit = x * depth;
                uint32_t idx = ((uint32_t)row[bit / 8u] >> (8u - depth - bit % 8u)) & ((1u << depth) - 1u);
                if (idx >= npal) {
                    host_free(raw);
                    png_free(img);
                    return fail(err, n, "The PNG image uses a colour its palette does not have.");
                }
                v = pal[idx];
            } else if (ctype == 2u || ctype == 6u) {
                const uint8_t *c = row + (size_t)x * chans;
                v = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
            } else {
                uint32_t g = row[(size_t)x * chans];
                v = (g << 16) | (g << 8) | g;
            }
            out[x] = v;
        }
    }
    host_free(raw);
    img->w = (int32_t)w;
    img->h = (int32_t)h;
    return 0;
}

void png_free(PngImage *img)
{
    if (img->px != NULL) {
        host_free(img->px);
    }
    img->px = NULL;
    img->w = 0;
    img->h = 0;
}

/* ---- MODERN-03a: every PNG a Modern pack may hold, with its alpha; and the encoder ------------------------------ */

/* sample i of a row at bit depth d (1, 2, 4, 8: the value; 16: the big-endian word) */
static uint32_t sample(const uint8_t *row, uint32_t i, uint32_t d)
{
    if (d == 16u) {
        return ((uint32_t)row[2u * i] << 8) | row[2u * i + 1u];
    }
    if (d == 8u) {
        return row[i];
    }
    {
        uint32_t bit = i * d;
        return ((uint32_t)row[bit / 8u] >> (8u - d - bit % 8u)) & ((1u << d) - 1u);
    }
}

/* a sample of depth d as 8 bits */
static uint32_t to8(uint32_t v, uint32_t d)
{
    switch (d) {
    case 1u: return v ? 255u : 0u;
    case 2u: return v * 85u;
    case 4u: return v * 17u;
    case 16u: return v >> 8;
    default: return v;
    }
}

int png_decode_rgba(const uint8_t *data, size_t size, PngImage *img, char *err, size_t n)
{
    static const uint8_t sig[8] = {0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    static const uint8_t ax0[7] = {0u, 4u, 0u, 2u, 0u, 1u, 0u};
    static const uint8_t ay0[7] = {0u, 0u, 4u, 0u, 2u, 0u, 1u};
    static const uint8_t adx[7] = {8u, 8u, 4u, 4u, 2u, 2u, 1u};
    static const uint8_t ady[7] = {8u, 8u, 8u, 4u, 4u, 2u, 2u};
    uint32_t pal[256];
    uint32_t npal = 0u;
    uint32_t trns[3] = {0u, 0u, 0u};
    int has_trns = 0;
    uint32_t w = 0u;
    uint32_t h = 0u;
    uint32_t depth = 0u;
    uint32_t ctype = 0u;
    uint32_t ilace = 0u;
    uint32_t chans;
    uint32_t bits;
    uint64_t idat_total = 0u;
    uint64_t raw_len = 0u;
    size_t used = 0u;
    size_t pos;
    uint32_t pass;
    int idat_seen = 0;
    int idat_done = 0;
    int end = 0;
    uint8_t *z;
    uint8_t *raw;
    uint8_t *at;
    size_t zl = 0u;
    uint32_t i;
    img->w = 0;
    img->h = 0;
    img->px = NULL;
    for (i = 0; i < 256u; i++) {
        pal[i] = 0xFF000000u;
    }
    if (data == NULL || size < 8u + 25u || memcmp(data, sig, 8u) != 0) {
        return fail(err, n, "The file is not a PNG image (no PNG signature).");
    }
    for (pos = 8u; !end;) {
        uint32_t len;
        const uint8_t *type;
        if (size - pos < 12u) {
            return fail(err, n, "The PNG image ends before its IEND chunk.");
        }
        len = be32(data + pos);
        type = data + pos + 4u;
        if (len > 0x7FFFFFFFu || (size_t)len > size - pos - 12u) {
            return fail(err, n, "A PNG chunk leaves the file.");
        }
        if (zip_crc32(0u, type, (size_t)len + 4u) != be32(data + pos + 8u + len)) {
            return fail(err, n, "A PNG chunk's CRC is wrong (the file is damaged).");
        }
        if (pos == 8u) {
            if (memcmp(type, "IHDR", 4u) != 0 || len != 13u) {
                return fail(err, n, "The PNG image does not start with its IHDR chunk.");
            }
            w = be32(type + 4u);
            h = be32(type + 8u);
            depth = type[12];
            ctype = type[13];
            ilace = type[16];
            if (type[14] != 0u || type[15] != 0u || ilace > 1u) {
                return fail(err, n, "The PNG image uses an unknown compression, filter or interlace method.");
            }
            if (!(((ctype == 0u) && (depth == 1u || depth == 2u || depth == 4u || depth == 8u || depth == 16u)) ||
                  ((ctype == 3u) && (depth == 1u || depth == 2u || depth == 4u || depth == 8u)) ||
                  ((ctype == 2u || ctype == 4u || ctype == 6u) && (depth == 8u || depth == 16u)))) {
                return fail(err, n, "The PNG image's colour type or bit depth is not valid.");
            }
            if (w == 0u || h == 0u || w > 0x7FFFFFFFu || h > 0x7FFFFFFFu ||
                (uint64_t)w * (uint64_t)h > (uint64_t)(SIZE_MAX / 4u)) {
                return fail(err, n, "The PNG image's size is not valid.");
            }
        } else if (memcmp(type, "IHDR", 4u) == 0) {
            return fail(err, n, "The PNG image has a second IHDR chunk.");
        } else if (memcmp(type, "PLTE", 4u) == 0) {
            if (idat_seen || len == 0u || len % 3u != 0u || len > 768u) {
                return fail(err, n, "The PNG image's palette is not valid.");
            }
            npal = len / 3u;
            for (i = 0; i < npal; i++) {
                const uint8_t *c = type + 4u + 3u * i;
                pal[i] = 0xFF000000u | ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
            }
        } else if (memcmp(type, "tRNS", 4u) == 0) {
            if (ctype == 3u) {
                for (i = 0; i < len && i < 256u; i++) {
                    pal[i] = (pal[i] & 0x00FFFFFFu) | ((uint32_t)type[4u + i] << 24);
                }
            } else if (ctype == 0u && len >= 2u) {
                trns[0] = ((uint32_t)type[4] << 8) | type[5];
                has_trns = 1;
            } else if (ctype == 2u && len >= 6u) {
                for (i = 0; i < 3u; i++) {
                    trns[i] = ((uint32_t)type[4u + 2u * i] << 8) | type[5u + 2u * i];
                }
                has_trns = 1;
            }
        } else if (memcmp(type, "IDAT", 4u) == 0) {
            if (idat_done) {
                return fail(err, n, "The PNG image's IDAT chunks are not consecutive.");
            }
            idat_seen = 1;
            idat_total += len;
        } else if (memcmp(type, "IEND", 4u) == 0) {
            end = 1;
        } else if ((type[0] & 0x20u) == 0u) {
            return fail(err, n, "The PNG image has an unknown critical chunk.");
        }
        if (idat_seen && memcmp(type, "IDAT", 4u) != 0) {
            idat_done = 1;
        }
        pos += 12u + (size_t)len;
    }
    if (!idat_seen || idat_total < 6u) {
        return fail(err, n, "The PNG image has no image data.");
    }
    if (ctype == 3u && npal == 0u) {
        return fail(err, n, "The PNG image has no palette.");
    }
    chans = ctype == 2u ? 3u : ctype == 6u ? 4u : ctype == 4u ? 2u : 1u;
    bits = chans * depth;
    for (pass = 0; pass < (ilace ? 7u : 1u); pass++) {
        uint64_t pw = ilace ? (w > ax0[pass] ? (w - ax0[pass] + adx[pass] - 1u) / adx[pass] : 0u) : w;
        uint64_t ph = ilace ? (h > ay0[pass] ? (h - ay0[pass] + ady[pass] - 1u) / ady[pass] : 0u) : h;
        if (pw != 0u && ph != 0u) {
            raw_len += ph * ((pw * bits + 7u) / 8u + 1u);
        }
    }
    if (raw_len > (uint64_t)SIZE_MAX) {          /* MODERN-03c: no 4 GB cap; only this machine's address space */
        return fail(err, n, "The PNG image's rows exceed this machine's address space.");
    }
    z = (uint8_t *)host_alloc((size_t)idat_total);
    for (pos = 8u; pos < size;) {
        uint32_t len = be32(data + pos);
        if (memcmp(data + pos + 4u, "IDAT", 4u) == 0) {
            memcpy(z + zl, data + pos + 8u, len);
            zl += len;
        }
        if (memcmp(data + pos + 4u, "IEND", 4u) == 0) {
            break;
        }
        pos += 12u + (size_t)len;
    }
    if ((z[0] & 0x0Fu) != 8u || (z[0] >> 4) > 7u || (z[1] & 0x20u) != 0u ||
        (((uint32_t)z[0] << 8) | z[1]) % 31u != 0u) {
        host_free(z);
        return fail(err, n, "The PNG image's data stream has a bad header.");
    }
    raw = (uint8_t *)host_alloc((size_t)raw_len);
    if (zip_inflate_mem(z + 2u, (size_t)zl - 2u, raw, (size_t)raw_len, &used) != 0 || zl - 2u - used < 4u ||
        be32(z + 2u + used) != adler32(raw, (size_t)raw_len)) {
        host_free(z);
        host_free(raw);
        return fail(err, n, "The PNG image's data do not inflate to its rows.");
    }
    host_free(z);
    img->px = (uint32_t *)host_alloc((size_t)w * (size_t)h * sizeof(uint32_t));
    at = raw;
    for (pass = 0; pass < (ilace ? 7u : 1u); pass++) {
        uint32_t x0 = ilace ? ax0[pass] : 0u;
        uint32_t y0 = ilace ? ay0[pass] : 0u;
        uint32_t dx = ilace ? adx[pass] : 1u;
        uint32_t dy = ilace ? ady[pass] : 1u;
        uint32_t pw = w > x0 ? (w - x0 + dx - 1u) / dx : 0u;
        uint32_t ph = h > y0 ? (h - y0 + dy - 1u) / dy : 0u;
        uint32_t stride = (uint32_t)(((uint64_t)pw * bits + 7u) / 8u);
        uint32_t bpp = bits >= 8u ? bits / 8u : 1u;
        uint32_t y;
        if (pw == 0u || ph == 0u) {
            continue;
        }
        if (unfilter(at, ph, stride, bpp) != 0) {
            host_free(raw);
            png_free(img);
            return fail(err, n, "The PNG image has an unknown row filter.");
        }
        for (y = 0; y < ph; y++) {
            const uint8_t *row = at + (size_t)y * (stride + 1u) + 1u;
            uint32_t *out = img->px + (size_t)(y0 + y * dy) * w;
            uint32_t x;
            for (x = 0; x < pw; x++) {
                uint32_t v;
                if (ctype == 3u) {
                    uint32_t idx = sample(row, x, depth);
                    if (idx >= npal) {
                        host_free(raw);
                        png_free(img);
                        return fail(err, n, "The PNG image uses a colour its palette does not have.");
                    }
                    v = pal[idx];
                } else if (ctype == 2u || ctype == 6u) {
                    uint32_t r = sample(row, x * chans, depth);
                    uint32_t g = sample(row, x * chans + 1u, depth);
                    uint32_t b = sample(row, x * chans + 2u, depth);
                    uint32_t a = ctype == 6u ? to8(sample(row, x * chans + 3u, depth), depth)
                                 : (has_trns && r == trns[0] && g == trns[1] && b == trns[2]) ? 0u
                                                                                               : 255u;
                    v = (a << 24) | (to8(r, depth) << 16) | (to8(g, depth) << 8) | to8(b, depth);
                } else {
                    uint32_t gs = sample(row, x * chans, depth);
                    uint32_t g8 = to8(gs, depth);
                    uint32_t a = ctype == 4u ? to8(sample(row, x * chans + 1u, depth), depth)
                                 : (has_trns && gs == trns[0]) ? 0u
                                                                : 255u;
                    v = (a << 24) | (g8 << 16) | (g8 << 8) | g8;
                }
                out[x0 + x * dx] = v;
            }
        }
        at += (size_t)ph * (stride + 1u);
    }
    host_free(raw);
    img->w = (int32_t)w;
    img->h = (int32_t)h;
    return 0;
}

static uint8_t *put32be(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
    return p + 4;
}

/* a chunk of len bytes of data at p: the chunk's end */
static uint8_t *chunk(uint8_t *p, const char *type, const uint8_t *data, uint32_t len)
{
    uint8_t *t;
    p = put32be(p, len);
    t = p;
    memcpy(p, type, 4u);
    if (len != 0u) {
        memcpy(p + 4, data, len);
    }
    p += 4u + len;
    return put32be(p, zip_crc32(0u, t, (size_t)len + 4u));
}

uint8_t *png_encode(const uint32_t *px, int32_t w, int32_t h, int alpha, size_t *size)
{
    uint32_t cn = alpha ? 4u : 3u;
    size_t stride = (size_t)w * cn + 1u;
    size_t raw_len = stride * (size_t)h;
    size_t nblk = raw_len / 65535u + 1u;
    size_t zlen = 2u + raw_len + 5u * nblk + 4u;
    uint8_t *raw;
    uint8_t *zb;
    uint8_t *out;
    uint8_t *p;
    uint8_t hdr[13];
    size_t i;
    size_t at;
    int32_t x;
    int32_t y;
    *size = 0u;
    if (w <= 0 || h <= 0 || zlen > 0x7FFFFFFFu) {
        return NULL;
    }
    raw = (uint8_t *)host_alloc(raw_len);
    for (y = 0; y < h; y++) {
        uint8_t *r = raw + (size_t)y * stride;
        const uint32_t *s = px + (size_t)y * (size_t)w;
        r[0] = 0u;
        for (x = 0; x < w; x++) {
            uint8_t *c = r + 1 + (size_t)x * cn;
            c[0] = (uint8_t)(s[x] >> 16);
            c[1] = (uint8_t)(s[x] >> 8);
            c[2] = (uint8_t)s[x];
            if (alpha) {
                c[3] = (uint8_t)(s[x] >> 24);
            }
        }
    }
    zb = (uint8_t *)host_alloc(zlen);
    zb[0] = 0x78u;                            /* deflate, 32 KB window; stored blocks */
    zb[1] = 0x01u;
    for (i = 0, at = 2u; i < nblk; i++) {
        size_t k = raw_len - i * 65535u < 65535u ? raw_len - i * 65535u : 65535u;
        zb[at++] = (uint8_t)(i + 1u == nblk ? 1u : 0u);
        zb[at++] = (uint8_t)k;
        zb[at++] = (uint8_t)(k >> 8);
        zb[at++] = (uint8_t)~k;
        zb[at++] = (uint8_t)(~k >> 8);
        memcpy(zb + at, raw + i * 65535u, k);
        at += k;
    }
    (void)put32be(zb + at, adler32(raw, raw_len));
    at += 4u;
    host_free(raw);
    (void)put32be(hdr, (uint32_t)w);
    (void)put32be(hdr + 4, (uint32_t)h);
    hdr[8] = 8u;
    hdr[9] = (uint8_t)(alpha ? 6u : 2u);
    hdr[10] = 0u;
    hdr[11] = 0u;
    hdr[12] = 0u;
    out = (uint8_t *)host_alloc(8u + 25u + 12u + at + 12u);
    memcpy(out, "\x89PNG\r\n\x1A\n", 8u);
    p = chunk(out + 8, "IHDR", hdr, 13u);
    p = chunk(p, "IDAT", zb, (uint32_t)at);
    p = chunk(p, "IEND", NULL, 0u);
    host_free(zb);
    *size = (size_t)(p - out);
    return out;
}

/* ---- MODERN-57: a compressed PNG (the mod kit's pictures) ------------------------------------------------------ */
/* the deflate stream's bits, least significant first (RFC 1951 3.1.1) */
typedef struct ZBits {
    uint8_t *b;
    size_t n, cap;
    uint32_t acc;
    int nb;
} ZBits;

static void zb_put(ZBits *z, uint32_t v, int n)
{
    z->acc |= v << z->nb;
    z->nb += n;
    while (z->nb >= 8) {
        if (z->n == z->cap) {
            size_t cap = z->cap * 2u + 4096u;
            uint8_t *nb = (uint8_t *)host_alloc(cap);
            if (z->n > 0u) {
                memcpy(nb, z->b, z->n);
            }
            host_free(z->b);
            z->b = nb;
            z->cap = cap;
        }
        z->b[z->n++] = (uint8_t)z->acc;
        z->acc >>= 8;
        z->nb -= 8;
    }
}

/* a Huffman code of `len` bits, written most significant bit first */
static void zb_code(ZBits *z, uint32_t code, int len)
{
    uint32_t r = 0u;
    int i;
    for (i = 0; i < len; i++) {
        r = (r << 1) | ((code >> i) & 1u);
    }
    zb_put(z, r, len);
}

/* the fixed literal/length code (RFC 1951 3.2.6) */
static void zb_lit(ZBits *z, uint32_t v)
{
    if (v <= 143u) {
        zb_code(z, 0x30u + v, 8);
    } else if (v <= 255u) {
        zb_code(z, 0x190u + (v - 144u), 9);
    } else if (v <= 279u) {
        zb_code(z, v - 256u, 7);
    } else {
        zb_code(z, 0xC0u + (v - 280u), 8);
    }
}

static const uint16_t g_len_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83,
                                        99, 115, 131, 163, 195, 227, 258};
static const uint8_t g_len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5,
                                        5, 0};
static const uint16_t g_dist_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769,
                                         1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t g_dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11,
                                         11, 12, 12, 13, 13};

static void zb_match(ZBits *z, uint32_t len, uint32_t dist)
{
    int i = 28;
    while (g_len_base[i] > len) {
        i--;
    }
    zb_lit(z, 257u + (uint32_t)i);
    zb_put(z, len - g_len_base[i], g_len_extra[i]);
    i = 29;
    while (g_dist_base[i] > dist) {
        i--;
    }
    zb_code(z, (uint32_t)i, 5);
    zb_put(z, dist - g_dist_base[i], g_dist_extra[i]);
}

#define ZH_BITS 15
#define ZH_SIZE (1u << ZH_BITS)
#define ZW_SIZE 32768u
#define ZCHAIN 48

/* raw[0..n) as one zlib stream of fixed-Huffman blocks with LZ77 matches (a hash of three bytes, chains of at most
 * ZCHAIN entries in a 32 KB window): *len bytes (host_alloc) */
static uint8_t *zlib_fixed(const uint8_t *raw, size_t n, size_t *len)
{
    ZBits z;
    int32_t *head = (int32_t *)host_alloc(ZH_SIZE * sizeof(int32_t));
    int32_t *prev = (int32_t *)host_alloc(ZW_SIZE * sizeof(int32_t));
    size_t i = 0u;
    uint32_t i32;
    memset(&z, 0, sizeof z);
    for (i32 = 0u; i32 < ZH_SIZE; i32++) {
        head[i32] = -1;
    }
    zb_put(&z, 0x78u, 8);
    zb_put(&z, 0x01u, 8);
    zb_put(&z, 1u, 1);                        /* the last block */
    zb_put(&z, 1u, 2);                        /* fixed Huffman codes */
    while (i < n) {
        uint32_t best = 0u;
        uint32_t bdist = 0u;
        uint32_t h = 0u;
        if (i + 2u < n) {
            int32_t c;
            int k = 0;
            h = (((uint32_t)raw[i] << 10) ^ ((uint32_t)raw[i + 1u] << 5) ^ raw[i + 2u]) & (ZH_SIZE - 1u);
            for (c = head[h]; c >= 0 && k < ZCHAIN; c = prev[(size_t)c & (ZW_SIZE - 1u)], k++) {
                size_t cand = (size_t)c;
                uint32_t l = 0u;
                if (i - cand > ZW_SIZE - 1u) {
                    break;
                }
                while (l < 258u && i + l < n && raw[cand + l] == raw[i + l]) {
                    l++;
                }
                if (l > best) {
                    best = l;
                    bdist = (uint32_t)(i - cand);
                    if (l == 258u) {
                        break;
                    }
                }
            }
        }
        if (best >= 3u) {
            size_t e = i + best;
            zb_match(&z, best, bdist);
            for (; i < e; i++) {
                if (i + 2u < n) {
                    h = (((uint32_t)raw[i] << 10) ^ ((uint32_t)raw[i + 1u] << 5) ^ raw[i + 2u]) & (ZH_SIZE - 1u);
                    prev[i & (ZW_SIZE - 1u)] = head[h];
                    head[h] = (int32_t)i;
                }
            }
        } else {
            if (i + 2u < n) {
                prev[i & (ZW_SIZE - 1u)] = head[h];
                head[h] = (int32_t)i;
            }
            zb_lit(&z, raw[i]);
            i++;
        }
    }
    zb_lit(&z, 256u);
    if (z.nb > 0) {
        zb_put(&z, 0u, 8 - z.nb);             /* the last byte filled */
    }
    {
        uint32_t a = adler32(raw, n);
        zb_put(&z, (a >> 24) & 0xFFu, 8);
        zb_put(&z, (a >> 16) & 0xFFu, 8);
        zb_put(&z, (a >> 8) & 0xFFu, 8);
        zb_put(&z, a & 0xFFu, 8);
    }
    host_free(head);
    host_free(prev);
    *len = z.n;
    return z.b;
}

uint8_t *png_encode_small(const uint32_t *px, int32_t w, int32_t h, int alpha, size_t *size)
{
    uint32_t cn = alpha ? 4u : 3u;
    size_t stride = (size_t)w * cn + 1u;
    size_t raw_len;
    size_t zl = 0u;
    uint8_t *raw;
    uint8_t *zb;
    uint8_t *out;
    uint8_t *p;
    uint8_t hdr[13];
    int32_t x;
    int32_t y;
    *size = 0u;
    if (w <= 0 || h <= 0 || (size_t)w > 0x7FFFFFFFu / cn / (size_t)h) {
        return NULL;
    }
    raw_len = stride * (size_t)h;
    raw = (uint8_t *)host_alloc(raw_len);
    for (y = 0; y < h; y++) {
        uint8_t *r = raw + (size_t)y * stride;
        const uint32_t *s = px + (size_t)y * (size_t)w;
        r[0] = 1u;                            /* the Sub filter: runs of one colour become zeros */
        for (x = 0; x < w; x++) {
            uint8_t *c = r + 1 + (size_t)x * cn;
            uint32_t v = s[x];
            uint32_t u = x > 0 ? s[x - 1] : 0u;
            c[0] = (uint8_t)((v >> 16) - (u >> 16));
            c[1] = (uint8_t)((v >> 8) - (u >> 8));
            c[2] = (uint8_t)(v - u);
            if (alpha) {
                c[3] = (uint8_t)((v >> 24) - (u >> 24));
            }
        }
    }
    zb = zlib_fixed(raw, raw_len, &zl);
    host_free(raw);
    if (zb == NULL || zl > 0x7FFFFFFFu) {
        host_free(zb);
        return NULL;
    }
    (void)put32be(hdr, (uint32_t)w);
    (void)put32be(hdr + 4, (uint32_t)h);
    hdr[8] = 8u;
    hdr[9] = (uint8_t)(alpha ? 6u : 2u);
    hdr[10] = 0u;
    hdr[11] = 0u;
    hdr[12] = 0u;
    out = (uint8_t *)host_alloc(8u + 25u + 12u + zl + 12u);
    memcpy(out, "\x89PNG\r\n\x1A\n", 8u);
    p = chunk(out + 8, "IHDR", hdr, 13u);
    p = chunk(p, "IDAT", zb, (uint32_t)zl);
    p = chunk(p, "IEND", NULL, 0u);
    host_free(zb);
    *size = (size_t)(p - out);
    return out;
}
