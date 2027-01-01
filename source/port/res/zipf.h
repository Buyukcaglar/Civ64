/*
 * zipf.h - a read-only reader of ZIP archives on disk, without caps, for Modern packs (MODERN-03a; the user's rule of
 * 2026-11-02 in docs/modern-pack-format.md: no caps on asset count, file size or pack size).  zip.h's in-memory
 * reader and its limits stay as they are for their callers (phase R, D2); this one sits beside it.  Portable C (stdio
 * with 64-bit seeks); the data are inflated by zip_inflate_stream and checked with zip_crc32 (zip.h).
 *
 * The archive is never read whole: zipf_open reads the end records and the central directory, and zipf_read reads
 * one entry's local header and data when asked.  Accepted (APPNOTE 6.3.x): single-disk archives, with or without
 * ZIP64 (the ZIP64 end record and locator, the 0x0001 extra field's sizes and offset), any number of entries, any
 * archive size; entries stored (method 0) or deflated (method 8), with or without a data descriptor.  Names are kept
 * as stored with '\' turned into '/'; lookups compare them ignoring ASCII case.  Of names equal ignoring case the
 * first in the directory is found.  zipf_open refuses, with a sentence: a file that is not a ZIP, a multi-disk
 * archive, a central directory that leaves the file or does not parse.  zipf_read refuses an entry, with a sentence:
 * an encrypted entry, another method (named), a local header that does not match, data that leave the archive, a
 * wrong size or CRC-32.  MODERN-03c: there is no size limit; an entry of 4 GB or more (ZIP64 sizes) is read through
 * zipf_read_to in windows (zip_inflate_stream), and zipf_read refuses only what this machine cannot address.
 */
#ifndef CIV_RES_ZIPF_H
#define CIV_RES_ZIPF_H

#include <stddef.h>
#include <stdint.h>

typedef struct ZipfEntry {
    const char *name;               /* into the archive's name store */
    uint64_t csize, usize;          /* compressed and uncompressed sizes */
    uint64_t local_off;             /* the local header */
    uint32_t crc32;
    uint16_t method, flags;
    int is_dir;
} ZipfEntry;

typedef struct ZipfArchive {
    void *f;                        /* the open FILE */
    uint64_t size;
    ZipfEntry *e;                   /* host_alloc */
    uint64_t count;
    char *names;                    /* host_alloc: every name, NUL-terminated */
    uint64_t *hash;                 /* open addressing: entry + 1, 0 empty (host_alloc) */
    uint64_t hcap;
} ZipfArchive;

/* Opens path and reads its directory: 0, or -1 with a sentence in err (nothing to close then). */
int zipf_open(ZipfArchive *z, const char *path, char *err, size_t n);
void zipf_close(ZipfArchive *z);
/* the entry named `name` (ASCII case ignored, '/' or '\'), or -1 */
int64_t zipf_find(const ZipfArchive *z, const char *name);
/* Entry `index` into a new buffer (host_alloc, *len bytes; the caller frees with host_free): 0, or -1 with a
 * sentence in err. */
int zipf_read(const ZipfArchive *z, uint64_t index, uint8_t **out, size_t *len, char *err, size_t n);
/* Entry `index` streamed to sink in order (pieces of at most 1 MB, the CRC-32 checked over all of them): 0, or -1
 * with a sentence in err.  A sink returning other than 0 stops the read, and err is then "stopped". */
typedef int (*ZipfSink)(void *ctx, const uint8_t *p, size_t n);
int zipf_read_to(const ZipfArchive *z, uint64_t index, ZipfSink sink, void *ctx, char *err, size_t n);

#endif /* CIV_RES_ZIPF_H */
