#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "pamiga_setup.h"

static uint32_t text_length(const uint8_t *text, uint32_t capacity)
{
    uint32_t n = 0u;
    while (n < capacity && text[n] != 0u) n++;
    return n;
}
static int append(uint8_t *buffer, uint32_t *used, const uint8_t *text, uint32_t length)
{
    if (text == NULL || *used >= PAMIGA_MENU_TEXT || length >= PAMIGA_MENU_TEXT - *used) return 0;
    memcpy(buffer + *used, text, length);
    *used += length; buffer[*used] = 0u;
    return 1;
}
static int source_text(const PamigaAssets *assets, unsigned hunk, uint32_t offset, uint8_t *buffer, uint32_t *used)
{
    uint32_t length;
    const uint8_t *text = pamiga_assets_string(assets, hunk, offset, &length);
    return append(buffer, used, text, length);
}
void pamiga_setup_free(PamigaSetup *s)
{
    if (s == NULL) return;
    pamiga_canvas_free(&s->canvas);
    memset(s, 0, sizeof *s);
}
int pamiga_setup_init(PamigaSetup *s, const PamigaAssets *assets)
{
    if (s == NULL) return 0;
    memset(s, 0, sizeof *s);
    if (assets == NULL) return 0;
    s->assets = assets; s->diffs = pamiga_assets_image(assets, "diffs.pix");
    s->palette = pamiga_assets_image(assets, "sp257.pix");
    if (s->palette == NULL || s->diffs == NULL || s->diffs->width != 320u || s->diffs->height != 200u) {
        memset(s, 0, sizeof *s); return 0;
    }
    return pamiga_canvas_init(&s->canvas, 320u, 200u);
}
static void portrait(PamigaSetup *s, int difficulty, int x, int y)
{
    /*0x750d8..75120 and0x751e4..7522e: native53x47, parity-selected source x.*/
    pamiga_canvas_image(&s->canvas, s->diffs, (int16_t)((difficulty & 1) ? 80 : 21),
                        (int16_t)(difficulty * 35 + 6), 53, 47, (int16_t)x, (int16_t)y, PAMIGA_BLIT_OPAQUE);
}
static int menu_text(PamigaSetup *s, const PamigaSetupView *v, uint8_t text[PAMIGA_MENU_TEXT], uint32_t *used)
{
    int i, count = 7 - v->competition;
    *used = 0u; text[0] = 0u;
    if (v->step == PAMIGA_SETUP_DIFFICULTY) return source_text(s->assets, 60u, 0x20u, text, used);
    if (v->step == PAMIGA_SETUP_COMPETITION) {
        if (!source_text(s->assets, 60u, 0x76u, text, used)) return 0;
        for (i = 7; i >= 3; i--) {
            uint8_t number = (uint8_t)('0' + i);
            if (!append(text, used, &number, 1u) || !source_text(s->assets, 60u, 0x90u, text, used)) return 0;
        }
        return 1;
    }
    if (!source_text(s->assets, 60u, 0xa2u, text, used)) return 0;
    for (i = 0; i < 2 * count; i++) {
        int record = i < count ? i + 1 : i - count + 9;
        if (!source_text(s->assets, 113u, 0x1260u + (uint32_t)record * 58u + 32u, text, used) ||
            !source_text(s->assets, 60u, i < count ? 0xb8u : 0xbcu, text, used)) return 0;
    }
    return 1;
}
static void outline(PamigaCanvas *c, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t colour)
{
    pamiga_canvas_fill(c, x, y, (int16_t)(w + 1), 1, colour);
    pamiga_canvas_fill(c, x, (int16_t)(y + h), (int16_t)(w + 1), 1, colour);
    pamiga_canvas_fill(c, x, y, 1, (int16_t)(h + 1), colour);
    pamiga_canvas_fill(c, (int16_t)(x + w), y, 1, (int16_t)(h + 1), colour);
}
static int field(PamigaSetup *s, const PamigaSetupView *v, const AmigaFont *font)
{
    uint32_t length = text_length(v->edit_text, sizeof v->edit_text), prompt_length;
    uint32_t caret = v->caret < length ? v->caret : length, first = 0u, i;
    int limit = v->step == PAMIGA_SETUP_TRIBE_NAME ? 11 : 13;
    int field_width = limit * 8 + 8, x = 168;
    const uint8_t *prompt = pamiga_assets_string(s->assets, 107u,
                        v->step == PAMIGA_SETUP_TRIBE_NAME ? 28u : 14u, &prompt_length);
    if (prompt == NULL) return 0;
    pamiga_canvas_fill(&s->canvas, 158, 88, 160, 32, 15);
    outline(&s->canvas, 158, 88, 160, 32, 11);
    pamiga_canvas_text(&s->canvas, font, 166, 90, prompt, prompt_length, 0, 15, 0);
    pamiga_canvas_fill(&s->canvas, 166, 104, (int16_t)(limit * 7), 11, 15);
    outline(&s->canvas, 166, 104, (int16_t)field_width, 11, 0);
    /* The Win16 core accepts longer names than the original Amiga field. Keep
       its limit intact and scroll the presentation within the native outline. */
    while (first < caret && pamiga_text_width(font, v->edit_text + first, caret - first) > field_width - 12) first++;
    s->edit_first = (uint16_t)first;
    for (i = first; i <= length; i++) {
        AmigaGlyph glyph;
        uint8_t ch = i < length ? v->edit_text[i] : (uint8_t)' ';
        int width;
        if (!amiga_font_glyph(font, ch, &glyph)) continue;
        width = glyph.advance;
        if (width < 0 || x + width >= 166 + field_width) break;
        pamiga_canvas_text(&s->canvas, font, (int16_t)x, 106, &ch, 1u, 0, 15, 1);
        if ((i >= v->selection_start && i < v->selection_end) || (i == caret && v->caret_visible))
            pamiga_canvas_recolour(&s->canvas, (int16_t)x, 105, (int16_t)width, 10, 15, 11);
        x += width;
    }
    return 1;
}
int pamiga_setup_draw(PamigaSetup *s, const PamigaSetupView *v)
{
    const AmigaFont *font;
    uint8_t text[PAMIGA_MENU_TEXT];
    uint32_t length = 0u;
    int k;
    if (s == NULL || s->assets == NULL || v == NULL || v->step < 0 || v->step > 4 ||
        v->difficulty < -1 || v->difficulty > 4 || v->competition < 0 || v->competition > 4 ||
        v->tribe < 0 || v->tribe > 15 || v->tribe == 8) return 0;
    font = pamiga_assets_font(s->assets, 7u);
    if (font == NULL) return 0;
    s->menu_active = 0;
    pamiga_canvas_palette(&s->canvas, s->palette->rgb);
    pamiga_canvas_image(&s->canvas, s->diffs, 0, 0, 320, 200, 0, 0, PAMIGA_BLIT_OPAQUE);
    if (v->step > 0 && v->difficulty >= 0) {
        pamiga_canvas_fill(&s->canvas, 0, 0, 150, 200, 0);
        portrait(s, v->difficulty, 20, 100);
        if (v->step > 1) {
            for (k = 6 - v->competition; k >= 0; k--) portrait(s, v->difficulty, 20 + 2 * k, 100 + 3 * k);
        }
    }
    if (v->step < PAMIGA_SETUP_LEADER_NAME) {
        if (!menu_text(s, v, text, &length) || !pamiga_menu_build(&s->menu, font, text, length, 160, 35)) return 0;
        pamiga_menu_draw(&s->canvas, &s->menu, v->selection);
        s->menu_active = v->step < PAMIGA_SETUP_TRIBE_NAME;
    } else {
        pamiga_canvas_fill(&s->canvas, 150, 0, 170, 200, 0);
        if (v->tribe == 0) {
            length = text_length(v->tribe_name, sizeof v->tribe_name);
            memcpy(text, v->tribe_name, length);
        } else {
            if (!source_text(s->assets, 113u, 0x1260u + (uint32_t)v->tribe * 58u + 16u, text, &length)) return 0;
            if (length == 0u && (!source_text(s->assets, 113u, 0x1260u + (uint32_t)v->tribe * 58u + 32u, text, &length) ||
                                !source_text(s->assets, 60u, 0xc0u, text, &length))) return 0;
        }
        pamiga_canvas_text(&s->canvas, font, (int16_t)(46 - pamiga_text_width(font, text, length) / 2), 92,
                            text, length, 15, 0, 0);
    }
    if (v->step >= PAMIGA_SETUP_TRIBE_NAME && !field(s, v, font)) return 0;
    return 1;
}
