/*
 * pbs_assets.h - the Windows Birth's pictures and captions for the Birth synchronisation BS (extension
 * BS1; docs/verify/BRIEF-bs.md D1..D3, 3.2 item 1, 5.2 test 1).  Portable C (DESIGN.md 1).
 *
 * The presentation draws the Windows Birth ahead of the core (BS3), so it needs the Birth's eight
 * pictures ('CvPc' 128..135) and its 44 captions ('STR#' 139) before the core has loaded them.  They
 * are read here once, before the emulation starts, from the Mac-format resource files CivData0..4.rsc
 * of the run's data directory through the read-only host service host_data_read (host.h; never the
 * core's own files, ids or handles), and kept in presentation memory.  No game byte is in the source
 * or the binary: everything comes from the user's data at run time.
 *
 * The rules are the core's, transcribed from the translated core (claude/port/core, read-only):
 *  - the resource map: OpenResFile 1190:0000 with AddRFileFromImage 1190:1692 (the header's data and map
 *    offsets; the type count at map + 1Ch, the type entries from map + 1Eh, each reference list at map +
 *    the type-list offset + the type's offset, 12-byte references with a 3-byte data offset), over the
 *    first 0x16E360 bytes (the image block of 1190:003E); a resource's length is the long at the file's
 *    data offset + its data offset, its bytes follow (RestoMem 1190:0FDA reads them from the file);
 *  - the precedence: NewResource 1190:12EE inserts after the type's sentinel and GetResource 1190:0AEA
 *    takes the first match, so of the files opened in the order CivData0..4.rsc (WinMain 1008:013A..016A)
 *    the last one that has the resource wins, and within one file the last reference with that id; a
 *    file that does not exist is skipped, as OpenResFile skips it (1190:0023);
 *  - a caption: GetIndString 1100:078A (a big-endian count, then Pascal strings; an index <= 0 or above
 *    the count gives the empty string);
 *  - a picture: LoadGifPicture 10B8:11BC and PicDecompress 10B8:158C: big-endian width and height, the
 *    minimum code size, the colour count - 1, the colours (RGB), then GIF LZW sub-blocks; each pixel is
 *    the literal + colour base + 10 in the zero-filled raw-bits block of width * height + 5 bytes,
 *    including the decompressor's own effects on that block (findings H11: the row-end copy through the
 *    selector of the last write, which at a 64 KB tile boundary copies into the previous tile; C15: the
 *    KwKwK end byte written through the far pointer destPos - 1, which wraps inside its tile).
 * Refusals (never a fault): a missing resource, a malformed map, a truncated stream, a code beyond the
 * table, output past width * height, a table that would overflow without a clear code, a stream that
 * does not end with the end code, an access outside the raw-bits block.  Any refusal leaves the whole
 * store closed (all or nothing) with a status and a message; BS then stays off (D6, 4.4).
 */
#ifndef PBS_ASSETS_H
#define PBS_ASSETS_H

#include <stdint.h>

#define PBS_RSC_FILES 5            /* CivData0..4.rsc */
#define PBS_PIC_FIRST 128          /* 'CvPc' 128..135: the Birth's pictures (WINDOWS-INVENTORY 6.2) */
#define PBS_PICS 8
#define PBS_STR_LIST 139           /* 'STR#' 139: the Birth's captions */
#define PBS_TEXTS 44
#define PBS_IMAGE_MAX 0x16E360u    /* OpenResFile's image block, 1190:003E */
#define PBS_PIC_PIXELS_MAX 0x1000000u   /* larger pictures are refused (not in the data) */

enum PbsStatus { PBS_OK = 0, PBS_E_NONE, PBS_E_READ, PBS_E_FORMAT, PBS_E_MISSING, PBS_E_DECODE };

/* the decoder's result (pbs_cvpc_decode) */
enum PbsDecode {
    PBS_DEC_OK = 0,
    PBS_DEC_HEADER,       /* shorter than its header and colours, or a minimum code size above 10 */
    PBS_DEC_SIZE,         /* width or height 0, or more than PBS_PIC_PIXELS_MAX pixels */
    PBS_DEC_TRUNCATED,    /* the stream ends before the end code */
    PBS_DEC_CODE,         /* a code above the next free code (PicDecompress result 1) */
    PBS_DEC_PAST_END,     /* output past width * height (results 3, 4, 5) */
    PBS_DEC_TABLE,        /* a 4097th table entry without a clear code */
    PBS_DEC_RANGE         /* an access outside the raw-bits block or the code tables */
};

/* A decoded picture: the raw-bits block exactly as LoadGifPicture leaves it for colour base `base`. */
typedef struct PbsPic {
    int16_t id;
    uint16_t w, h;
    uint16_t ncolors;      /* the header's colour count - 1, plus 1 (1..256) */
    uint8_t min_code;      /* the header's minimum code size */
    uint8_t base;          /* the colour base it was decoded with */
    uint8_t rgb[768];      /* the file's colours, ncolors entries of (r, g, b) */
    uint8_t *px;           /* px_size = w * h + 5 bytes (host_alloc) */
    uint32_t px_size;
} PbsPic;

/* ---- pure functions (tests) -------------------------------------------------------------------- */
/* The resource (type, id) in one file's bytes as the core finds it there (the last reference with
 * that id): 1 with *off and *len the data's offset and length in img; 0 when the file has none; -1
 * for a map or a length the core's image would not hold, or data past the file's end. */
int pbs_rsc_find(const uint8_t *img, uint32_t len, const char type[4], int16_t id, uint32_t *off,
                 uint32_t *rlen);
/* GetIndString's string `index` of a 'STR#' resource: 0 with out[0..*n) (at most 255 bytes; *n 0 for
 * the empty string the core gives an index <= 0 or above the count), or -1 when the resource ends
 * inside the strings the core walks. */
int pbs_str_get(const uint8_t *res, uint32_t len, int16_t index, uint8_t out[256], uint32_t *n);
/* LoadGifPicture's and PicDecompress's work on one 'CvPc' resource for colour base `base`: a
 * PbsDecode; on PBS_DEC_OK *out holds the picture (free it with pbs_pic_free), otherwise nothing is
 * kept. */
int pbs_cvpc_decode(const uint8_t *res, uint32_t len, uint8_t base, PbsPic *out);
void pbs_pic_free(PbsPic *p);
/* The colour table GR_PicRead's zeroed 0x400-byte block holds after LoadGifPicture (10B8:12E8..141C):
 * 256 entries of (red, green, blue, flags); entries below the base and from base + count to 235 black,
 * the file's colours between (the count clamped so that base + count <= 236), flags 1 on a palette
 * device (g_noPaletteDevice 0) else 0, entries 236..255 zero. */
void pbs_pic_color_table(const PbsPic *p, int palette_device, uint8_t out[1024]);
/* the name of a PbsDecode, a PbsStatus */
const char *pbs_decode_name(int dec);
const char *pbs_status_name(int status);

/* ---- the store --------------------------------------------------------------------------------- */
/* Once per run before the emulation starts, after the data directory is set (civ64; the harness after
 * hh_set_datadir), only when the DOS profile is registered or a BS check asks for it: reads the five
 * files, finds 'CvPc' 128..135 and 'STR#' 139 by the core's precedence, decodes the pictures with colour
 * base 0 (the Birth's LoadPicture items; BS validates the script at t0, D3).  Returns a PbsStatus. */
int pbs_assets_open(void);
int pbs_assets_status(void);           /* the last result; PBS_E_NONE before any open */
const char *pbs_assets_message(void);  /* one sentence; "" when OK */
void pbs_assets_close(void);           /* frees everything (tests, the harness; never during a run) */
const PbsPic *pbs_pic(int16_t id);     /* 128..135 while open, else NULL */
/* the CivData file (0..4) a resource came from, -1 when not loaded: a picture id, or PBS_STR_LIST */
int pbs_assets_file_of(int16_t id);
/* GetIndString(139, index) on the kept 'STR#' 139: 0 with *s, *n (a Pascal string's bytes, the core's
 * empty string for an index outside 1..count), -1 when the store is not open */
int pbs_text(int16_t index, const uint8_t **s, uint32_t *n);
uint16_t pbs_text_count(void);         /* the list's count (0 when not open) */

#endif /* PBS_ASSETS_H */
