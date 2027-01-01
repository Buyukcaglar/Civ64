/*
 * zipf.c - a reader of ZIP archives on disk without caps, ZIP64 included (MODERN-03a; zipf.h).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "host.h"
#include "zip.h"
#include "zipf.h"

#if defined(_WIN32)
#define ZF_SEEK(f, o) _fseeki64((f), (long long)(o), SEEK_SET)
#define ZF_SEEK_END(f) _fseeki64((f), 0, SEEK_END)
#define ZF_TELL(f) ((int64_t)_ftelli64(f))
#else
#define ZF_SEEK(f, o) fseeko((f), (off_t)(o), SEEK_SET)
#define ZF_SEEK_END(f) fseeko((f), 0, SEEK_END)
#define ZF_TELL(f) ((int64_t)ftello(f))
#endif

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

static uint32_t rd16(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p)
{
    return rd16(p) | (rd16(p + 2) << 16);
}

static uint64_t rd64(const uint8_t *p)
{
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

/* n bytes at offset off: 0, or -1 */
static int rd_at(FILE *f, uint64_t off, void *buf, size_t n)
{
    if (ZF_SEEK(f, off) != 0) {
        return -1;
    }
    return fread(buf, 1u, n, f) == n ? 0 : -1;
}

static uint64_t name_hash(const char *s)
{
    uint64_t h = 1469598103934665603u;
    for (; *s != '\0'; s++) {
        unsigned c = (unsigned char)*s;
        if (c == '\\') {
            c = '/';
        } else if (c >= 'A' && c <= 'Z') {
            c += 32u;
        }
        h = (h ^ c) * 1099511628211u;
    }
    return h;
}

static int name_eq(const char *a, const char *b)
{
    for (;; a++, b++) {
        unsigned x = (unsigned char)*a;
        unsigned y = (unsigned char)*b;
        x = x == '\\' ? '/' : (x >= 'A' && x <= 'Z') ? x + 32u : x;
        y = y == '\\' ? '/' : (y >= 'A' && y <= 'Z') ? y + 32u : y;
        if (x != y) {
            return 0;
        }
        if (x == 0u) {
            return 1;
        }
    }
}

int zipf_open(ZipfArchive *z, const char *path, char *err, size_t n)
{
    FILE *f;
    uint8_t tail[22u + 65535u];
    uint8_t loc[20];
    uint8_t e64[56];
    size_t tn;
    size_t i;
    int64_t at = -1;
    uint64_t size;
    uint64_t count;
    uint64_t cd_size;
    uint64_t cd_off;
    uint8_t *cd;
    uint64_t pos;
    uint64_t k;
    size_t names_len = 0u;
    char *np;
    memset(z, 0, sizeof *z);
    f = path != NULL ? fopen(path, "rb") : NULL;
    if (f == NULL) {
        return fail(err, n, "The ZIP file cannot be opened.");
    }
    if (ZF_SEEK_END(f) != 0 || ZF_TELL(f) < 22) {
        fclose(f);
        return fail(err, n, "The file is not a ZIP archive (too short).");
    }
    size = (uint64_t)ZF_TELL(f);
    tn = size < sizeof tail ? (size_t)size : sizeof tail;
    if (rd_at(f, size - tn, tail, tn) != 0) {
        fclose(f);
        return fail(err, n, "The ZIP file cannot be read.");
    }
    for (i = tn - 22u + 1u; i-- > 0u;) {
        if (rd32(tail + i) == 0x06054B50u && i + 22u + rd16(tail + i + 20u) <= tn) {
            at = (int64_t)i;
            break;
        }
    }
    if (at < 0) {
        fclose(f);
        return fail(err, n, "The file is not a ZIP archive (no end of central directory).");
    }
    {
        const uint8_t *e = tail + at;
        uint64_t eocd = size - tn + (uint64_t)at;
        if (rd16(e + 4) != 0u && rd16(e + 4) != 0xFFFFu) {
            fclose(f);
            return fail(err, n, "The ZIP archive spans several disks (not supported).");
        }
        count = rd16(e + 10);
        cd_size = rd32(e + 12);
        cd_off = rd32(e + 16);
        if (eocd >= 20u && rd_at(f, eocd - 20u, loc, sizeof loc) == 0 && rd32(loc) == 0x07064B50u) {
            uint64_t z64 = rd64(loc + 8);
            if (rd32(loc + 16) > 1u) {
                fclose(f);
                return fail(err, n, "The ZIP archive spans several disks (not supported).");
            }
            if (z64 > size - 56u || rd_at(f, z64, e64, sizeof e64) != 0 || rd32(e64) != 0x06064B50u) {
                fclose(f);
                return fail(err, n, "The ZIP archive's ZIP64 end record is not valid.");
            }
            count = rd64(e64 + 32);
            cd_size = rd64(e64 + 40);
            cd_off = rd64(e64 + 48);
        }
    }
    if (cd_off > size || cd_size > size - cd_off || cd_size > (uint64_t)SIZE_MAX ||
        count > cd_size / 46u + 1u) {
        fclose(f);
        return fail(err, n, "The ZIP archive's central directory leaves the file.");
    }
    cd = (uint8_t *)host_alloc(cd_size != 0u ? (size_t)cd_size : 1u);
    if (cd_size != 0u && rd_at(f, cd_off, cd, (size_t)cd_size) != 0) {
        host_free(cd);
        fclose(f);
        return fail(err, n, "The ZIP archive's central directory cannot be read.");
    }
    /* the names' total, then the entries */
    for (k = 0, pos = 0; k < count; k++) {
        uint32_t nl;
        if (cd_size - pos < 46u || rd32(cd + pos) != 0x02014B50u) {
            host_free(cd);
            fclose(f);
            return fail(err, n, "The ZIP archive's central directory does not parse.");
        }
        nl = rd16(cd + pos + 28);
        pos += 46u + nl + rd16(cd + pos + 30) + rd16(cd + pos + 32);
        if (pos > cd_size) {
            host_free(cd);
            fclose(f);
            return fail(err, n, "The ZIP archive's central directory does not parse.");
        }
        names_len += nl + 1u;
    }
    z->e = (ZipfEntry *)host_alloc((size_t)(count != 0u ? count : 1u) * sizeof(ZipfEntry));
    z->names = (char *)host_alloc(names_len != 0u ? names_len : 1u);
    np = z->names;
    for (k = 0, pos = 0; k < count; k++) {
        const uint8_t *c = cd + pos;
        uint32_t nl = rd16(c + 28);
        uint32_t xl = rd16(c + 30);
        ZipfEntry *e = &z->e[k];
        const uint8_t *x = c + 46 + nl;
        uint32_t j;
        e->flags = (uint16_t)rd16(c + 8);
        e->method = (uint16_t)rd16(c + 10);
        e->crc32 = rd32(c + 16);
        e->csize = rd32(c + 20);
        e->usize = rd32(c + 24);
        e->local_off = rd32(c + 42);
        /* the ZIP64 extra field: the sizes and the offset that the 32-bit fields mark 0xFFFFFFFF, in this order */
        for (j = 0; j + 4u <= xl;) {
            uint32_t id = rd16(x + j);
            uint32_t len = rd16(x + j + 2u);
            if (j + 4u + len > xl) {
                break;
            }
            if (id == 0x0001u) {
                uint32_t q = j + 4u;
                if (e->usize == 0xFFFFFFFFu && q + 8u <= j + 4u + len) {
                    e->usize = rd64(x + q);
                    q += 8u;
                }
                if (e->csize == 0xFFFFFFFFu && q + 8u <= j + 4u + len) {
                    e->csize = rd64(x + q);
                    q += 8u;
                }
                if (e->local_off == 0xFFFFFFFFu && q + 8u <= j + 4u + len) {
                    e->local_off = rd64(x + q);
                }
            }
            j += 4u + len;
        }
        for (j = 0; j < nl; j++) {
            char ch = (char)c[46 + j];
            np[j] = ch == '\\' ? '/' : ch;
        }
        np[nl] = '\0';
        e->name = np;
        e->is_dir = nl > 0u && np[nl - 1u] == '/';
        np += nl + 1u;
        pos += 46u + nl + xl + rd16(c + 32);
    }
    host_free(cd);
    z->f = f;
    z->size = size;
    z->count = count;
    for (z->hcap = 16u; z->hcap < 2u * count + 2u; z->hcap *= 2u) {
    }
    z->hash = (uint64_t *)host_alloc((size_t)z->hcap * sizeof(uint64_t));
    for (k = 0; k < count; k++) {
        uint64_t h;
        int dup = 0;
        for (h = name_hash(z->e[k].name) & (z->hcap - 1u); z->hash[h] != 0u; h = (h + 1u) & (z->hcap - 1u)) {
            if (name_eq(z->e[z->hash[h] - 1u].name, z->e[k].name)) {
                dup = 1;                      /* the first stays */
                break;
            }
        }
        if (!dup) {
            z->hash[h] = k + 1u;
        }
    }
    return 0;
}

void zipf_close(ZipfArchive *z)
{
    if (z->f != NULL) {
        fclose((FILE *)z->f);
    }
    host_free(z->e);
    host_free(z->names);
    host_free(z->hash);
    memset(z, 0, sizeof *z);
}

int64_t zipf_find(const ZipfArchive *z, const char *name)
{
    uint64_t h;
    if (z->hcap == 0u || name == NULL) {
        return -1;
    }
    for (h = name_hash(name) & (z->hcap - 1u); z->hash[h] != 0u; h = (h + 1u) & (z->hcap - 1u)) {
        if (name_eq(z->e[z->hash[h] - 1u].name, name)) {
            return (int64_t)(z->hash[h] - 1u);
        }
    }
    return -1;
}

/* MODERN-03c (the user's rule of 2026-11-02: no caps): an entry is read in windows of ZF_CHUNK input bytes and goes to
 * the sink through zip_inflate_stream's sliding window, so an entry of 4 GB or more (ZIP64 sizes) is read, never
 * skipped, and neither its compressed nor its inflated bytes need to be in memory at once. */
#define ZF_CHUNK ((size_t)1 << 20)

typedef struct ZfIn {
    FILE *f;
    uint64_t left;                  /* compressed bytes still to read */
    uint8_t *buf;
    int bad;                        /* a read failed */
} ZfIn;

static int zf_fill(void *ctx, const uint8_t **buf, size_t *len)
{
    ZfIn *in = (ZfIn *)ctx;
    size_t k = in->left < (uint64_t)ZF_CHUNK ? (size_t)in->left : ZF_CHUNK;
    *buf = NULL;
    *len = 0u;
    if (k == 0u) {
        return -1;
    }
    if (fread(in->buf, 1u, k, in->f) != k) {
        in->bad = 1;
        return -1;
    }
    in->left -= k;
    *buf = in->buf;
    *len = k;
    return 0;
}

typedef struct ZfCrc {
    ZipfSink sink;
    void *ctx;
    uint32_t crc;
    uint64_t got;
    int stopped;
} ZfCrc;

static int zf_out(void *ctx, const uint8_t *p, size_t k)
{
    ZfCrc *c = (ZfCrc *)ctx;
    c->crc = zip_crc32(c->crc, p, k);
    c->got += k;
    if (c->sink != NULL && c->sink(c->ctx, p, k) != 0) {
        c->stopped = 1;
        return -1;
    }
    return 0;
}

int zipf_read_to(const ZipfArchive *z, uint64_t index, ZipfSink sink, void *ctx, char *err, size_t n)
{
    const ZipfEntry *e;
    uint8_t lh[30];
    uint64_t data;
    ZfIn in;
    ZfCrc c;
    int r;
    if (index >= z->count) {
        return fail(err, n, "No such ZIP entry.");
    }
    e = &z->e[index];
    if ((e->flags & 1u) != 0u) {
        return fail(err, n, "The ZIP entry is encrypted (not supported).");
    }
    if (e->method != 0u && e->method != 8u) {
        return fail(err, n, e->method == 9u ? "The ZIP entry uses Deflate64 (not supported)."
                            : e->method == 12u ? "The ZIP entry uses BZIP2 (not supported)."
                            : e->method == 14u ? "The ZIP entry uses LZMA (not supported)."
                            : e->method == 93u ? "The ZIP entry uses Zstandard (not supported)."
                                               : "The ZIP entry uses an unknown compression method.");
    }
    if (e->local_off > z->size - 30u || rd_at((FILE *)z->f, e->local_off, lh, sizeof lh) != 0 ||
        rd32(lh) != 0x04034B50u) {
        return fail(err, n, "The ZIP entry's local header is not valid.");
    }
    data = e->local_off + 30u + rd16(lh + 26) + rd16(lh + 28);
    if (data > z->size || e->csize > z->size - data) {
        return fail(err, n, "The ZIP entry's data leave the archive.");
    }
    if (e->method == 0u && e->csize != e->usize) {
        return fail(err, n, "The stored ZIP entry's sizes differ.");
    }
    if (ZF_SEEK((FILE *)z->f, data) != 0) {
        return fail(err, n, "The ZIP entry cannot be read.");
    }
    memset(&in, 0, sizeof in);
    in.f = (FILE *)z->f;
    in.left = e->csize;
    in.buf = (uint8_t *)host_alloc(ZF_CHUNK);
    memset(&c, 0, sizeof c);
    c.sink = sink;
    c.ctx = ctx;
    if (e->method == 0u) {
        const uint8_t *b;
        size_t k;
        r = 0;
        while (r == 0 && in.left > 0u) {
            if (zf_fill(&in, &b, &k) != 0 || zf_out(&c, b, k) != 0) {
                r = -1;
            }
        }
    } else {
        r = zip_inflate_stream(zf_fill, &in, zf_out, &c, NULL, e->usize, NULL);
    }
    host_free(in.buf);
    if (c.stopped) {
        return fail(err, n, "stopped");
    }
    if (in.bad) {
        return fail(err, n, "The ZIP entry cannot be read.");
    }
    if (r != 0 || c.got != e->usize) {
        return fail(err, n, "The ZIP entry does not inflate to its size.");
    }
    if (c.crc != e->crc32) {
        return fail(err, n, "The ZIP entry's CRC-32 is wrong.");
    }
    return 0;
}

typedef struct ZfBuf {
    uint8_t *p;
    size_t len;
    size_t cap;
} ZfBuf;

static int zf_append(void *ctx, const uint8_t *p, size_t k)
{
    ZfBuf *b = (ZfBuf *)ctx;
    if (k > b->cap - b->len) {
        return -1;                  /* more than the declared size: zipf_read_to reports it */
    }
    memcpy(b->p + b->len, p, k);
    b->len += k;
    return 0;
}

int zipf_read(const ZipfArchive *z, uint64_t index, uint8_t **out, size_t *len, char *err, size_t n)
{
    ZfBuf b;
    *out = NULL;
    *len = 0u;
    if (index >= z->count) {
        return fail(err, n, "No such ZIP entry.");
    }
    if (z->e[index].usize > (uint64_t)(SIZE_MAX - 1u)) {
        return fail(err, n, "The ZIP entry is larger than this machine's address space (read it with zipf_read_to).");
    }
    b.cap = (size_t)z->e[index].usize;
    b.len = 0u;
    b.p = (uint8_t *)host_alloc(b.cap != 0u ? b.cap : 1u);
    if (zipf_read_to(z, index, zf_append, &b, err, n) != 0) {
        if (err != NULL && n > 0u && strcmp(err, "stopped") == 0) {
            (void)fail(err, n, "The ZIP entry does not inflate to its size.");
        }
        host_free(b.p);
        return -1;
    }
    *out = b.p;
    *len = b.len;
    return 0;
}
