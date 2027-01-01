/* Amiga resource readers. No game data are compiled in. All inputs are borrowed,
 * all returned buffers are owned and freed with the matching release function.
 * RNC1, the supplied edition's 0206 PIX, and ordinary indexed ILBM are supported.
 * Rendering/layout/animation are separate from decoding. Every decode/unpack
 * output must be a fresh object or have been released first: these functions
 * initialise it, they do not release a previous owner. Failure leaves it empty.
 * Font queries require a successfully decoded, unmodified AmigaFont. */
#ifndef CIV_AMIGA_RESOURCE_H
#define CIV_AMIGA_RESOURCE_H
#include <stdint.h>

#define AMIGA_RESOURCE_MAX (16u * 1024u * 1024u)
#define AMIGA_IMAGE_MAX_W 640u
#define AMIGA_IMAGE_MAX_H 400u

enum AmigaResourceResult {
    AMIGA_RESOURCE_OK = 0, AMIGA_RESOURCE_TRUNCATED, AMIGA_RESOURCE_FORMAT,
    AMIGA_RESOURCE_RANGE, AMIGA_RESOURCE_CRC, AMIGA_RESOURCE_UNSUPPORTED
};
typedef struct AmigaBuffer { uint8_t *data; uint32_t size; } AmigaBuffer;
typedef struct AmigaImage {
    uint16_t width, height, colours;
    uint8_t *pixels, *alpha;
    uint8_t rgb[768];                 /* RGB4 expanded to 8 bits, 0..255 */
    uint16_t transparent;
    uint8_t masking;
    uint32_t display_mode;
} AmigaImage;
typedef struct AmigaFont {
    AmigaBuffer raw;
    const uint8_t *body;
    uint32_t body_size, bitmap, locations, spacing, kerning;
    uint16_t height, baseline, modulo, nominal_width;
    uint8_t first, last;
} AmigaFont;
typedef struct AmigaGlyph {
    uint16_t width, bit_offset;
    int16_t advance, bearing;       /* tf_CharSpace and tf_CharKern, respectively;
                                      advance alone is not Text()'s cursor delta */
} AmigaGlyph;

/* Uncompressed inputs are copied. RNC1 requires both CRCs and the exact output size. */
int amiga_resource_unpack(const uint8_t *data, uint32_t size, AmigaBuffer *out);
void amiga_buffer_free(AmigaBuffer *buffer);
/* Accepts raw or RNC1-wrapped PIX/ILBM. Refusal leaves an empty image. */
int amiga_image_decode(const uint8_t *data, uint32_t size, AmigaImage *out);
void amiga_image_free(AmigaImage *image);
int amiga_font_decode(const uint8_t *data, uint32_t size, AmigaFont *out);
void amiga_font_free(AmigaFont *font);
/* Declared character range only; an unknown character is refused, never guessed. */
int amiga_font_glyph(const AmigaFont *font, unsigned code, AmigaGlyph *glyph);
int amiga_font_pixel(const AmigaFont *font, const AmigaGlyph *glyph, unsigned x, unsigned y);
/* Validate a complete, uncompressed HUNK executable and borrow one CODE/DATA
 * hunk's bytes. No relocation is applied and no machine code is executed.
 * A valid BSS request succeeds with a NULL view and size0. Inputs/returned
 * views remain owned by the caller. */
int amiga_hunk_view(const uint8_t *data, uint32_t size, unsigned index,
                    const uint8_t **body, uint32_t *body_size);
const char *amiga_resource_reason(int result);
#endif
