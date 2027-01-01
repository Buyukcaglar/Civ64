/* Native map image rules: HUNK32 0x5347e/0x54118/0x542ce; sprite capture
 * HUNK59 0x7671c. Coordinates below are Amiga atlas coordinates, not DOS
 * handles. Win16 PmapSrc helpers determine game semantics without mutation. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "observe.h"
#include "dos/pdos_charmap.h"
#include "pamiga_map.h"

int pamiga_map_art_init(PamigaMapArt *a, const PamigaAssets *assets)
{
    const uint8_t *hunk;
    uint32_t length;
    unsigned i;
    if (a == NULL || assets == NULL) return 0;
    memset(a, 0, sizeof *a); a->assets = assets;
    a->terrain = pamiga_assets_image(assets, "ter257.pix");
    a->sprites = pamiga_assets_image(assets, "sp257.pix");
    a->background = pamiga_assets_image(assets, "sp299.pix");
    a->palette = pamiga_assets_image(assets, "sp256.pal");
    hunk = pamiga_assets_hunk(assets, 113, &length);
    if (a->terrain == NULL || a->sprites == NULL || a->background == NULL || a->palette == NULL ||
        hunk == NULL || length < 0x23e4u || a->sprites->width < 320 || a->sprites->height < 192) return 0;
    for (i = 0; i < 8; i++) {
        unsigned primary = ((unsigned)hunk[0x23c4u + 2u*i] << 8) | hunk[0x23c5u + 2u*i];
        unsigned secondary = ((unsigned)hunk[0x23d4u + 2u*i] << 8) | hunk[0x23d5u + 2u*i];
        if (primary > 31 || secondary > 31) return 0;
        a->primary[i] = (uint8_t)primary; a->secondary[i] = (uint8_t)secondary;
    }
    return 1;
}
#if CIV_OBSERVER
static int wrap(int x) { int result = x % 80; return result < 0 ? result + 80 : result; }
static void sprite(PamigaCanvas *c, const AmigaImage *image, int sx, int sy, int width, int height, int x, int y)
{
    pamiga_canvas_image(c, image, (int16_t)sx, (int16_t)sy, (int16_t)width, (int16_t)height,
                         (int16_t)x, (int16_t)y, PAMIGA_BLIT_ZERO);
}
static void icon(const PamigaMapArt *a, PamigaCanvas *c, unsigned id, int x, int y)
{
    if (id <= 6) sprite(c, a->sprites, (int)id * 16, 32, 16, 16, x, y);
    else if (id >= 8 && id <= 15) {
        unsigned j = id - 8;
        sprite(c, a->sprites, 129 + 8*(int)(j & 3u), 33 + 8*(int)(j >> 2), 7, 7, x, y);
    } else if (id >= 16 && id <= 31) sprite(c, a->sprites, 1 + 16*(int)(id - 16), 113, 15, 15, x, y);
}
static void outline(PamigaCanvas *c, int x, int y, int dx, int dy, uint8_t pen)
{
    pamiga_canvas_fill(c, (int16_t)x, (int16_t)y, (int16_t)(dx + 1), 1, pen);
    pamiga_canvas_fill(c, (int16_t)x, (int16_t)(y + dy), (int16_t)(dx + 1), 1, pen);
    pamiga_canvas_fill(c, (int16_t)x, (int16_t)y, 1, (int16_t)(dy + 1), pen);
    pamiga_canvas_fill(c, (int16_t)(x + dx), (int16_t)y, 1, (int16_t)(dy + 1), pen);
}
static void shadow_text(const PamigaMapArt *a, PamigaCanvas *c, const uint8_t *text, uint32_t length, int x, int y, uint8_t pen)
{
    const AmigaFont *font = pamiga_assets_font(a->assets, 1);
    pamiga_canvas_text(c, font, (int16_t)x, (int16_t)(y + 1), text, length, 0, 0, 0);
    pamiga_canvas_text(c, font, (int16_t)x, (int16_t)y, text, length, pen, 0, 0);
}
static void city(const PamigaMapArt *a, PamigaCanvas *c, const PmapSrc *s, int wx, int wy, int x, int y)
{
    int index = mw_city_at(s, wx, wy), owner, population, civ;
    uint8_t record[28];
    char number[12];
    if (index < 0) return;
    memcpy(record, s->city(s, index), sizeof record); owner = record[11];
    if (owner > 7 || (owner != s->human && !s->reveal && record[8] == 0)) return;
    outline(c, x + 1, y + 1, 13, 13, 15);
    outline(c, x + 2, y + 1, 12, 12, a->secondary[owner]);
    pamiga_canvas_fill(c, (int16_t)(x + 2), (int16_t)(y + 2), 12, 12, a->primary[owner]);
    icon(a, c, 28, x + 1, y + 1);
    pamiga_canvas_recolour(c, (int16_t)(x + 2), (int16_t)(y + 2), 12, 12, 5, a->secondary[owner]);
    population = (int8_t)record[owner == s->human || s->reveal ? 7 : 8];
    if (record[6] & 1u) sprite(c, a->sprites, 32, 128, 8, 16, x + 5, y + 2);
    else {
        int length = snprintf(number, sizeof number, "%d", population);
        pamiga_canvas_text(c, pamiga_assets_font(a->assets, 1), (int16_t)(x + (population < 10 ? 6 : 3)),
                           (int16_t)(y + 5), (const uint8_t *)number, (uint32_t)length, 0, 0, 0);
    }
    if (mw_unit_at(s, wx, wy, &civ) != -1 || record[26] != 0xff) outline(c, x, y, 15, 15, 0);
    if (record[0] & 0x80u) icon(a, c, 29, x + 1, y + 1);
}
#endif
void pamiga_map_tile(const PamigaMapArt *a, PamigaCanvas *c, const PmapSrc *s,
                      int wx, int wy, int16_t x, int16_t y)
{
#if CIV_OBSERVER
    int terrain, known, mask = 0, d;
    if (a == NULL || a->assets == NULL || c == NULL || s == NULL || wy < 0 || wy >= 50) return;
    wx = wrap(wx); terrain = mw_terrain(s, wx, wy); known = mw_known(s, wx, wy);
    pamiga_canvas_fill(c, x, y, 16, 16, 0);
    if (terrain == 10) {
        int q, rotated;
        static const int special_mask[6] = {0x1c,0xc1,7,0x70,0x8f,0xf8};
        for (d = 1; d <= 8; d++) {
            int ny = wy + s->dir_dy[d];
            if (ny >= 0 && ny < 50 && mw_terrain(s, wrap(wx + s->dir_dx[d]), ny) != 10) mask |= 1 << (d - 1);
        }
        rotated = (mask << 2) | ((mask >> 6) & 3);
        for (q = 0; q < 4; q++) {
            int variant = (rotated >> (2 * q)) & 7;
            int dx = q == 1 || q == 2 ? 8 : 0, dy = q >= 2 ? 8 : 0;
            sprite(c, a->terrain, variant * 16 + dx, 176 + dy, 8, 8, x + dx, y + dy);
        }
        for (q = 0; q < 6; q++) if (mask == special_mask[q])
            pamiga_canvas_image(c, a->background, (int16_t)(224 + 16*q), 100, 16, 16, x, y, PAMIGA_BLIT_OPAQUE);
        for (d = 1; d <= 8; d += 2)
            if (mw_terrain(s, wrap(wx + s->dir_dx[d]), wy + s->dir_dy[d]) == 11)
                sprite(c, a->terrain, 128 + 16*(d/2), 176, 16, 16, x, y);
    } else {
        pamiga_canvas_image(c, a->background, 256, 120, 16, 16, x, y, PAMIGA_BLIT_OPAQUE);
    }
    if ((known & 2) && terrain != 10 && s->draw_mode == 0 && !(known & 1)) icon(a, c, 4, x, y);
    if (terrain == 11) {
        mask = 0;
        for (d = 1; d <= 8; d += 2) {
            int neighbor = mw_terrain(s, wx + s->dir_dx[d], wy + s->dir_dy[d]);
            if (neighbor == 10 || neighbor == 11) mask |= 1 << (d/2);
        }
        if (mask != 0) sprite(c, a->sprites, mask * 16, (s->px(s, wx, wy + 150) & 8u) ? 80 : 64, 16, 16, x, y);
    } else if (terrain >= 0 && terrain < 10) {
        mask = 0;
        for (d = 1; d <= 8; d += 2) {
            int ny = wy + s->dir_dy[d];
            if (ny >= 0 && ny < 50 && mw_terrain(s, wrap(wx + s->dir_dx[d]), ny) == terrain) mask |= 1 << (d/2);
        }
        if (terrain >= 6) mask = 0; /* native normal-detail atlas shares variant0 */
        sprite(c, a->terrain, mask * 16, terrain * 16, 16, 16, x, y);
        if (terrain == 2 && ((wy * 11 + wx * 7) & 2) == 0)
            sprite(c, a->sprites, 153, 41, 7, 7, x + 4, y + 4);
    }
    if (known & 0x40) icon(a, c, 6, x, y);
    if (known & 8) {
        int isolated = 1;
        for (d = 1; d <= 8; d++) {
            int neighbor = mw_known(s, wx + s->dir_dx[d], wy + s->dir_dy[d]);
            if (neighbor & 8) {
                int rail = (known & 0x11) && (neighbor & 0x11);
                isolated = 0;
                sprite(c, a->sprites, (rail ? 128 : 0) + 16*(d-1), rail ? 96 : 48, 16, 16, x, y);
            }
        }
        if (isolated) pamiga_canvas_fill(c, (int16_t)(x + 7), (int16_t)(y + 7), 2, 2, known & 0x10 ? 0 : 6);
    }
    if ((known & 4) && s->draw_mode == 0) icon(a, c, 5, x, y);
    if (terrain >= 0 && terrain <= 11 && mw_special(s, wx, wy)) icon(a, c, (unsigned)(16 + terrain), x, y);
    if (mw_hut(s, terrain, wx, wy)) icon(a, c, 31, x, y);
    if (known & 0x20) icon(a, c, 30, x, y);
    if (s->city_mode == 0 && s->draw_mode != 2 && !s->reveal)
        for (d = 1; d <= 8; d += 2) {
            int index = wrap(wx + s->dir_dx[d]) * 50 + wy + s->dir_dy[d];
            if (((1u << (s->human & 15)) & s->vis(s, index)) == 0)
                sprite(c, a->sprites, 80 + 16*(d/2), 128, 16, 16, x, y);
        }
    if ((known & 1) && s->draw_mode == 0) city(a, c, s, wx, wy, x, y);
#else
    (void)a; (void)c; (void)s; (void)wx; (void)wy; (void)x; (void)y;
#endif
}
void pamiga_map_unit_record(const PamigaMapArt *a, PamigaCanvas *c, const PmapSrc *s,
                             int civilization, const uint8_t record[12], int16_t x, int16_t y)
{
#if CIV_OBSERVER
    uint8_t pixels[225];
    AmigaImage image;
    unsigned ix, iy, type;
    if (a == NULL || c == NULL || s == NULL || record == NULL || civilization < 0 || civilization > 7) return;
    type = record[3];
    if (type >= 28) return;
    for (iy = 0; iy < 15; iy++) for (ix = 0; ix < 15; ix++) {
        unsigned sx = 1u + (type % 20u) * 16u + ix, sy = 161u + (type / 20u) * 16u + iy;
        uint8_t pixel = a->sprites->pixels[sy * a->sprites->width + sx];
#ifdef CIV_ATARI_ST
        /* _InitSprites 40bd0..40c26: ST artwork has native four-bit
         * placeholders2/10, with white/gray detail recoloured first. */
        if (a->primary[civilization] == 15 && pixel == 15) pixel = 11;
        if (a->primary[civilization] == 7 && pixel == 7) pixel = 3;
        if (pixel == 2) pixel = a->primary[civilization];
        if (pixel == 10) pixel = a->secondary[civilization];
#else
        if (a->primary[civilization] == 15 && pixel == 31) pixel = 11;
        if (a->primary[civilization] == 7 && pixel == 7) pixel = 3;
        if (pixel == 29) pixel = a->primary[civilization];
        if (pixel == 25) pixel = a->secondary[civilization];
#endif
        pixels[iy * 15u + ix] = pixel;
    }
    memset(&image, 0, sizeof image); image.width = image.height = 15; image.pixels = pixels;
    if (record[10] != 0xff) sprite(c, &image, 0, 0, 15, 15, x + 1, y + 1);
    sprite(c, &image, 0, 0, 15, 15, x, y);
    {
        uint8_t ink = civilization == 1 ? 9 : 15;
        if (record[0] & 8u) icon(a, c, 29, x, y);
        else if (record[0] & 4u) shadow_text(a, c, (const uint8_t *)"F", 1, x + 4, y + 7, ink);
        if (civilization == s->human && record[6] != 0xff) shadow_text(a, c, (const uint8_t *)"G", 1, x + 4, y + 7, ink);
        if ((record[0] & 0xc2u) && s->unit_types[type * 22u + 2u] != 1) {
            uint8_t letter = 'R';
            if (record[0] & 0x40u) letter = type == 0 ? 'I' : '?';
            if (record[0] & 0x80u) {
                letter = 'M';
                if (record[0] & 0x40u) letter = 'F';
                if (record[0] & 2u) letter = 'P';
            }
            shadow_text(a, c, &letter, 1, x + 4, y + 7, ink);
            outline(c, x - 1, y - 1, 15, 15, 7);
        }
    }
    if (record[0] & 1u) {
        pamiga_canvas_recolour(c, x, y, 16, 16, 5, 7); pamiga_canvas_recolour(c, x, y, 16, 16, 8, 7);
    }
#else
    (void)a; (void)c; (void)s; (void)civilization; (void)record; (void)x; (void)y;
#endif
}
void pamiga_map_unit(const PamigaMapArt *a, PamigaCanvas *c, const PmapSrc *s,
                      int civilization, int unit, int16_t x, int16_t y)
{
#if CIV_OBSERVER
    uint8_t record[12];
    if (s == NULL || civilization < 0 || civilization > 7 || unit < 0 || unit > 127) return;
    memcpy(record, s->unit(s, civilization, unit), sizeof record);
    if (record[3] >= 28 || (mw_terrain(s, record[1], record[2]) == 10 && (record[0] & 1u) &&
        s->unit_types[record[3] * 22u + 2u] != 2)) return;
    pamiga_map_unit_record(a, c, s, civilization, record, x, y);
#else
    (void)a; (void)c; (void)s; (void)civilization; (void)unit; (void)x; (void)y;
#endif
}
void pamiga_map_label(const PamigaMapArt *a, PamigaCanvas *c, const char *name, int16_t x, int16_t y)
{
#if CIV_OBSERVER
    uint8_t folded[256];
    size_t source_length = 0, length;
    if (a == NULL || c == NULL || name == NULL || y >= (int)c->height-16) return;
    while (source_length < 255 && name[source_length] != 0) source_length++;
    length = pdos_fold((const uint8_t *)name, source_length, folded, sizeof folded);
    while (length != 0 && pamiga_text_width(pamiga_assets_font(a->assets, 1), folded, (uint32_t)length) > (int)c->width+7 - x) {
        if (length >= 2 && (length < 3 || folded[length-3] != ' ')) folded[length-2] = '.';
        length--;
    }
    shadow_text(a, c, folded, (uint32_t)length, x - 8 > 80 ? x - 8 : 80, y + 16, 11);
#else
    (void)a; (void)c; (void)name; (void)x; (void)y;
#endif
}
