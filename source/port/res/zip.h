/*
 * zip.h - a read-only reader of ZIP archives held in memory, for phase R of the extension track (the
 * user's requirement of 2026-10-10: the game's files may come from CivWin.zip / CivDos.zip; STATUS.md
 * "Extension track", ext-X0-acceptance.md D9).  Portable C (base prompt 1); no third-party code.
 *
 * Accepted: single-disk archives (APPNOTE 6.3.x) without ZIP64, entries stored (method 0) or deflated
 * (method 8, RFC 1951), with or without a data descriptor.  Refused, each with a message: ZIP64 fields,
 * multi-disk archives, encrypted entries, other methods (named), Unix symbolic links, names that are not
 * safe relative paths (absolute, a drive or ':', a ".." or empty component, control characters, a
 * component ending in '.' or ' ', a DOS device name), names equal ignoring ASCII case, local headers
 * that disagree with the central directory, entries whose data overlap or leave the archive, and the
 * limits below.  Data are checked when extracted: the exact uncompressed size and the CRC-32.
 */
#ifndef CIV_RES_ZIP_H
#define CIV_RES_ZIP_H

#include <stddef.h>
#include <stdint.h>

#define ZIP_MAX_ENTRIES 4096u
#define ZIP_MAX_NAME 255u
#define ZIP_MAX_ENTRY_SIZE (64u * 1024u * 1024u)    /* one entry, uncompressed */
#define ZIP_MAX_TOTAL_SIZE (512u * 1024u * 1024u)   /* all entries, uncompressed */

typedef struct ZipEntry {
    char name[ZIP_MAX_NAME + 1u];   /* as stored, '\' turned into '/', a directory ends in '/' */
    uint32_t crc32;
    uint32_t csize;                 /* compressed size */
    uint32_t usize;                 /* uncompressed size */
    uint32_t local_off;             /* the local header */
    uint32_t data_off;              /* the compressed data */
    uint16_t method;
    uint16_t flags;
    uint16_t mtime, mdate;          /* the central directory's last-modified time and date (MS-DOS form) */
    int is_dir;
} ZipEntry;

typedef struct ZipArchive {
    const uint8_t *data;            /* borrowed: the caller keeps the bytes alive */
    uint32_t size;
    ZipEntry *entries;              /* host_alloc */
    uint32_t count;
} ZipArchive;

/* Parses and validates the archive's directory: 0, or -1 with a sentence in err (the archive is then
 * empty and needs no zip_close). */
int zip_open(ZipArchive *z, const uint8_t *data, uint32_t size, char *err, size_t n);
void zip_close(ZipArchive *z);

/* The entry named `name` (ASCII case-insensitive, '/' or '\' separators): its index, or -1. */
int zip_find(const ZipArchive *z, const char *name);

/* The one file entry, in any folder, whose last component equals `name` ignoring ASCII case: its
 * index and the length of its folder prefix (up to and including the last '/') in *prefix (may be
 * NULL); -1 when there is none, -2 when there is more than one (extension D2, ext-d1-draft-E E.2.1:
 * the DOS source's folder inside a ZIP, and phase R's search for civ.exe). */
int zip_find_base(const ZipArchive *z, const char *name, size_t *prefix);

/* Entry `index` into out (exactly its usize bytes): inflates or copies, then checks the size and the
 * CRC-32.  0, or -1 with a sentence in err. */
int zip_extract(const ZipArchive *z, uint32_t index, uint8_t *out, char *err, size_t n);

/* CRC-32 (ISO-HDLC, as ZIP uses it): start with 0. */
uint32_t zip_crc32(uint32_t crc, const uint8_t *p, size_t n);

/* Raw DEFLATE (RFC 1951) of in[0..in_len) into exactly out_len bytes of out: 0 when the stream ends
 * (final block) having written exactly out_len bytes; a negative code otherwise (bad block type, bad
 * code lengths, an incomplete or over-subscribed code, a length or distance code out of range, a
 * distance beyond the output, the input exhausted, more output than out_len).  *used gets the bytes
 * of input consumed (may be NULL). */
int zip_inflate(const uint8_t *in, uint32_t in_len, uint8_t *out, uint32_t out_len, uint32_t *used);

/* MODERN-03c (the user's rule of 2026-11-02, docs/modern-pack-format.md: no caps; ZIP64 entries of 4 GB or more):
 * zip_inflate_mem is zip_inflate with size_t lengths.  zip_inflate_stream inflates `total` bytes from input that a
 * fill callback hands over in windows (0 with the next window, len 0 or -1: no more), either into out (sink NULL; out
 * holds total bytes) or through a sliding window of 66 KB to a sink (out NULL; the sink gets the bytes in order, and
 * a sink returning other than 0 stops the inflate with -15).  -14 when fewer than total bytes came, -2 when more;
 * *used (may be NULL) the input consumed. */
typedef int (*ZipFill)(void *ctx, const uint8_t **buf, size_t *len);
typedef int (*ZipSink)(void *ctx, const uint8_t *p, size_t n);
int zip_inflate_mem(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len, size_t *used);
int zip_inflate_stream(ZipFill fill, void *fctx, ZipSink sink, void *sctx, uint8_t *out, uint64_t total, uint64_t *used);

#endif /* CIV_RES_ZIP_H */
