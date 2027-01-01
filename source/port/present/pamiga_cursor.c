#include <stddef.h>
#include <string.h>
#include "pamiga_cursor.h"
void pamiga_pointer_reset(PamigaPointer *p)
{
    memset(p, 0, sizeof *p); p->selector = -1; p->hidden = -1; p->changed = 1;
}
int pamiga_pointer_update(PamigaPointer *p, const PamigaAssets *assets,
                          const uint8_t rgb[768], int selector, int hidden)
{
    uint32_t size;
    const uint8_t *hunk = pamiga_assets_hunk(assets, 57, &size);
    unsigned x, y;
    if (hunk == NULL || size < 0x408u || rgb == NULL) return 0;
    if (p->selector < 0) memcpy(p->sprite, hunk + 0x368u, 56);
    if (selector != p->selector) {
        /* Native 0x70236 copies only48 bytes for the alternate pointer. Keep
           the final8 bytes in the common56-byte sprite, as the original does. */
        memcpy(p->sprite, hunk + (selector == 7 ? 0x368u : 0x3a0u), selector == 7 ? 56u : 48u);
        p->selector = selector;
    }
    if (p->hidden != hidden) { p->hidden = hidden; p->changed = 1; }
    for (y = 0; y < 12; y++) {
        const uint8_t *row = p->sprite + 4u + y * 4u;
        unsigned a = ((unsigned)row[0] << 8) | row[1], b = ((unsigned)row[2] << 8) | row[3];
        /* Hardware sprite rows are16 bits. The game's SetPointer width is9;
           retain all bits, including the alternate's wider nonzero pixels. */
        for (x = 0; x < 16; x++) {
            unsigned colour = ((a >> (15u - x)) & 1u) | (((b >> (15u - x)) & 1u) << 1);
            const uint8_t *c = rgb + (16u + colour) * 3u;
            uint32_t pixel = colour == 0 ? 0 : 0xff000000u | ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
            if (p->argb[y * 16u + x] != pixel) { p->argb[y * 16u + x] = pixel; p->changed = 1; }
        }
    }
    return 1;
}
int pamiga_pointer_take(PamigaPointer *p, PresentCursor *out, int *changed)
{
    out->argb = p->hidden ? NULL : p->argb; out->w = 16; out->h = 12; out->hx = out->hy = 0;
    *changed = p->changed; p->changed = 0; return 1;
}
