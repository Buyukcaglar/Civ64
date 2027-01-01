/*
 * pbs_testdata.h - synthetic test data of the BS unit tests (test_pbs_assets.c, test_pbs_movie.c;
 * extension BS): an independent GIF LZW model and encoder, CvPc resources and Mac resource files built
 * from it.  No game byte.  Test code only (static inline helpers; the including test owns the output).
 */
#ifndef PBS_TESTDATA_H
#define PBS_TESTDATA_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---- an independent LZW model: the emitter (codes, bits, the decoder's table and width) ----------- */
typedef struct Lzw {
    int min, clear, eoi, next, width, prev;
    int prefix[4096];
    uint8_t suffix[4096];
    int len[4096];
    uint8_t *bytes;      /* the packed codes */
    size_t nbytes, capb;
    uint32_t acc;
    int nacc;
    uint8_t *ideal;      /* the roots of the ideal output */
    size_t npx, cappx;
    int overflow;        /* the model would add a 4097th entry */
    int maxw;            /* the widest code emitted */
} Lzw;

static inline void lzw_init(Lzw *z, int min)
{
    int i;
    memset(z, 0, sizeof *z);
    z->min = min;
    z->clear = 1 << min;
    z->eoi = z->clear + 1;
    z->next = z->eoi + 1;
    z->width = min + 1;
    z->prev = -1;
    for (i = 0; i < z->clear; i++) {
        z->prefix[i] = -1;
        z->suffix[i] = (uint8_t)i;
        z->len[i] = 1;
    }
    z->capb = 1u << 16;
    z->bytes = (uint8_t *)malloc(z->capb);
    z->cappx = 1u << 16;
    z->ideal = (uint8_t *)malloc(z->cappx);
}

static inline void lzw_free(Lzw *z)
{
    free(z->bytes);
    free(z->ideal);
}

static inline void put_byte(Lzw *z, uint8_t b)
{
    if (z->nbytes == z->capb) {
        z->capb *= 2u;
        z->bytes = (uint8_t *)realloc(z->bytes, z->capb);
    }
    z->bytes[z->nbytes++] = b;
}

static inline void put_px(Lzw *z, uint8_t v)
{
    if (z->npx == z->cappx) {
        z->cappx *= 2u;
        z->ideal = (uint8_t *)realloc(z->ideal, z->cappx);
    }
    z->ideal[z->npx++] = v;
}

/* the string of a code (roots), written to the ideal output */
static inline void out_string(Lzw *z, int c)
{
    uint8_t tmp[4096];
    int n = 0;
    while (c >= 0 && n < 4096) {
        tmp[n++] = z->suffix[c];
        c = z->prefix[c];
    }
    while (n > 0) {
        put_px(z, tmp[--n]);
    }
}

static inline int first_of(const Lzw *z, int c)
{
    while (z->prefix[c] >= 0) {
        c = z->prefix[c];
    }
    return z->suffix[c];
}

/* emit one code with the decoder's current width, then the decoder's table step */
static inline void emit(Lzw *z, int code)
{
    z->acc |= (uint32_t)code << z->nacc;
    z->nacc += z->width;
    z->maxw = z->width > z->maxw ? z->width : z->maxw;
    while (z->nacc >= 8) {
        put_byte(z, (uint8_t)z->acc);
        z->acc >>= 8;
        z->nacc -= 8;
    }
    if (code == z->clear) {
        z->next = z->eoi + 1;
        z->width = z->min + 1;
        z->prev = -1;
        return;
    }
    if (code == z->eoi) {
        return;
    }
    if (z->prev < 0) {
        out_string(z, code);
        z->prev = code;
        return;
    }
    if (z->next >= 4096) {
        z->overflow = 1;
    } else {
        z->prefix[z->next] = z->prev;
        z->suffix[z->next] = (uint8_t)first_of(z, code < z->next ? code : z->prev);
        z->len[z->next] = z->len[z->prev] + 1;
    }
    out_string(z, code);
    z->next++;
    if (z->next >= (1 << z->width) && z->width < 12) {
        z->width++;
    }
    z->prev = code;
}

static inline void lzw_flush(Lzw *z)
{
    if (z->nacc > 0) {
        put_byte(z, (uint8_t)z->acc);
    }
    z->acc = 0u;
    z->nacc = 0;
}

/* a greedy LZW encoder (an encoder dictionary of its own) over px[0..n), clear at a full table */
static int16_t g_dict[4096][256];
static inline void lzw_encode(Lzw *z, const uint8_t *px, size_t n)
{
    int w = -1;
    int dnext = z->eoi + 1;
    size_t i;
    memset(g_dict, 0xFF, sizeof g_dict);
    emit(z, z->clear);
    for (i = 0u; i < n; i++) {
        int c = px[i];
        if (w < 0) {
            w = c;
            continue;
        }
        if (g_dict[w][c] >= 0) {
            w = g_dict[w][c];
            continue;
        }
        emit(z, w);
        g_dict[w][c] = (int16_t)dnext++;
        w = c;
        if (dnext == 4096) {
            emit(z, w);
            w = -1;
            emit(z, z->clear);
            memset(g_dict, 0xFF, sizeof g_dict);
            dnext = z->eoi + 1;
        }
    }
    if (w >= 0) {
        emit(z, w);
    }
    emit(z, z->eoi);
    lzw_flush(z);
}

/* a 'CvPc' resource: header, colours, the packed codes in sub-blocks of `blk` bytes, terminator */
static inline uint8_t *cvpc(const Lzw *z, int w, int h, int ncol, int blk, uint32_t *len)
{
    uint8_t *r = (uint8_t *)malloc(6u + 3u * (size_t)ncol + z->nbytes + z->nbytes / (size_t)blk + 8u);
    uint32_t p = 0u;
    size_t i = 0u;
    int k;
    r[p++] = (uint8_t)(w >> 8);
    r[p++] = (uint8_t)w;
    r[p++] = (uint8_t)(h >> 8);
    r[p++] = (uint8_t)h;
    r[p++] = (uint8_t)z->min;
    r[p++] = (uint8_t)(ncol - 1);
    for (k = 0; k < ncol; k++) {
        r[p++] = (uint8_t)(k * 3);
        r[p++] = (uint8_t)(k * 5 + 1);
        r[p++] = (uint8_t)(255 - k);
    }
    while (i < z->nbytes) {
        size_t n = z->nbytes - i < (size_t)blk ? z->nbytes - i : (size_t)blk;
        r[p++] = (uint8_t)n;
        memcpy(r + p, z->bytes + i, n);
        p += (uint32_t)n;
        i += n;
    }
    r[p++] = 0u;
    *len = p;
    return r;
}

/* the ideal pixels (root + base + 10) against the decoded block; n pixels; -1 when equal */
/* ---- Mac resource files ---------------------------------------------------------------------------- */
typedef struct Res {
    const char *type;
    int16_t id;
    const uint8_t *data;
    uint32_t len;
} Res;

static inline void wbe16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static inline void wbe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* a resource file of the given resources (types grouped in their first order, references in the given
 * order); returns its length */
static inline uint32_t rsc_build(uint8_t *out, const Res *r, int n)
{
    const uint32_t data_off = 256u;
    uint32_t p = data_off, map_off, tl, refs;
    uint32_t doff[32];
    const char *types[8];
    int ntypes = 0, i, t;
    memset(out, 0, 256u);
    for (i = 0; i < n; i++) {
        doff[i] = p - data_off;
        wbe32(out + p, r[i].len);
        memcpy(out + p + 4u, r[i].data, r[i].len);
        p += 4u + r[i].len;
        for (t = 0; t < ntypes && memcmp(types[t], r[i].type, 4u) != 0; t++) {
        }
        if (t == ntypes) {
            types[ntypes++] = r[i].type;
        }
    }
    map_off = p;
    memset(out + map_off, 0, 0x1Cu);
    wbe16(out + map_off + 0x18u, 0x1Cu);
    tl = map_off + 0x1Cu;
    wbe16(out + tl, (uint32_t)(ntypes - 1) & 0xFFFFu);
    refs = 2u + 8u * (uint32_t)ntypes;       /* the reference lists after the type list */
    for (t = 0; t < ntypes; t++) {
        int cnt = 0;
        uint8_t *e = out + tl + 2u + 8u * (uint32_t)t;
        memcpy(e, types[t], 4u);
        wbe16(e + 6u, refs);
        for (i = 0; i < n; i++) {
            if (memcmp(r[i].type, types[t], 4u) == 0) {
                uint8_t *f = out + tl + refs;
                wbe16(f, (uint16_t)r[i].id);
                wbe16(f + 2u, 0xFFFFu);
                f[4] = 0u;
                f[5] = (uint8_t)(doff[i] >> 16);
                f[6] = (uint8_t)(doff[i] >> 8);
                f[7] = (uint8_t)doff[i];
                wbe32(f + 8u, 0u);
                refs += 12u;
                cnt++;
            }
        }
        wbe16(e + 4u, (uint32_t)(cnt - 1) & 0xFFFFu);
    }
    wbe16(out + map_off + 0x1Au, refs);      /* the (empty) name list */
    p = tl + refs;
    wbe32(out, data_off);
    wbe32(out + 4, map_off);
    wbe32(out + 8, map_off - data_off);
    wbe32(out + 12, p - map_off);
    return p;
}

#endif /* PBS_TESTDATA_H */
