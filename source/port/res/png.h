/*
 * png.h - a reader of PNG images held in memory, for extension WL5 (the user's direction of 2026-10-20 about 23:00
 * UTC, docs/ext-WL5-record.md: the windowless play's Windows menu background from the user's own image file beside
 * civ64.exe, read at run time, never compiled in).  Portable C (base prompt 1); no third-party code: the image data
 * are inflated by zip_inflate (zip.h) and the chunks checked with zip_crc32 (PNG's CRC is ZIP's).
 *
 * Accepted (PNG specification, 2nd edition): the signature, IHDR first, then any chunks; IDAT chunks consecutive; IEND.
 * Every chunk's CRC is checked.  Non-interlaced images only, compression and filter method 0, the five row filters.
 * Colour types 0 (gray), 2 (RGB), 4 (gray + alpha), 6 (RGB + alpha) at bit depth 8, and 3 (palette, PLTE before the
 * image data) at bit depth 1, 2, 4 or 8.  The zlib stream: method 8, no preset dictionary, the header check and the
 * Adler-32 of the inflated bytes.  Alpha is ignored (each pixel's colour as stored); ancillary chunks (gAMA, sRGB,
 * tRNS, text ...) are skipped.  Refused, each with a sentence: anything else, a side of 0 or above max_side (checked
 * before anything is allocated), a palette index beyond PLTE, data that do not inflate to exactly the image's rows.
 */
#ifndef CIV_RES_PNG_H
#define CIV_RES_PNG_H

#include <stddef.h>
#include <stdint.h>

#define PNG_MAX_SIDE 4096           /* a larger max_side is taken as this */

typedef struct PngImage {
    int32_t w, h;
    uint32_t *px;                   /* w * h pixels 0x00RRGGBB, rows top to bottom (host_alloc; png_free) */
} PngImage;

/* Decodes data[0..size): 0 with *img filled, or -1 with a sentence in err (then img->px is NULL, nothing to free). */
int png_decode(const uint8_t *data, uint32_t size, int32_t max_side, PngImage *img, char *err, size_t n);
void png_free(PngImage *img);

/* MODERN-03a (a Modern pack's images, docs/modern-pack-format.md: no size cap): every PNG of the specification,
 * colour types 0, 2, 3, 4 and 6 at every bit depth they allow (16-bit samples keep their high byte), Adam7
 * interlacing, tRNS.  img->px holds 0xAARRGGBB (alpha 255 where the image has none).  The only size limits are
 * the arithmetic ones: w * h pixels of 4 bytes must fit size_t, and the compressed data and the filtered rows
 * 4 GB each (zip_inflate's lengths).  0, or -1 with a sentence in err.  png_decode is unchanged. */
int png_decode_rgba(const uint8_t *data, size_t size, PngImage *img, char *err, size_t n);
/* MODERN-04: an 8-bit RGB (alpha 0) or RGBA (alpha 1) PNG of the w x h pixels 0xAARRGGBB, its deflate stream in
 * stored blocks: the bytes (host_alloc; the caller frees) and *size, or NULL for an empty or too large image. */
uint8_t *png_encode(const uint32_t *px, int32_t w, int32_t h, int alpha, size_t *size);
/* MODERN-57 (the mod kit's pictures): the same image compressed (the Sub filter, one fixed-Huffman deflate block with
 * LZ77 matches in a 32 KB window); NULL for an empty or too large image */
uint8_t *png_encode_small(const uint32_t *px, int32_t w, int32_t h, int alpha, size_t *size);

#endif /* CIV_RES_PNG_H */
