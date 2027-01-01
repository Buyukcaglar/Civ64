#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "pamiga_ui.h"

int pamiga_menu_build(PamigaMenu *m, const AmigaFont *font, const uint8_t *text,
                      uint32_t length, int16_t x, int16_t y)
{
    uint32_t i, start = 0u;
    int max_width = 0, max_lines;
    if (m == NULL) return 0;
    memset(m, 0, sizeof *m);
    if (font == NULL || text == NULL || length >= PAMIGA_MENU_TEXT || x < 0 || x >= 320 || y < 0 || y >= 192) return 0;
    m->font = font; m->x = x; m->y = y;
    m->row_height = (int16_t)(font->height == 9u ? 8u : font->height);
    if (m->row_height <= 0) return 0;
    max_lines = (192 - y) / m->row_height;
    if (max_lines > PAMIGA_MENU_LINES) max_lines = PAMIGA_MENU_LINES;
    memcpy(m->text, text, length);
    for (i = 0u; i < length && text[i] != 0u; i++) {
        if (text[i] == '\n') {
            PamigaMenuLine *line;
            int width;
            if (m->lines >= max_lines) break;
            line = &m->line[m->lines++];
            line->offset = (uint16_t)start; line->length = (uint16_t)(i - start);
            if (line->length > 0u && m->text[i - 1u] == '\r') line->length--;
            line->item = -1;
            if (line->length > 0u && (text[start] == ' ' || text[start] == '_')) line->item = (int16_t)m->items++;
            width = pamiga_text_width(font, m->text + start, line->length);
            if (width > max_width) max_width = width;
            start = i + 1u;
        }
    }
    if (max_width > 1024 || m->lines == 0u) { memset(m, 0, sizeof *m); return 0; }
    m->width = (int16_t)(max_width + 8);
    m->height = (int16_t)(m->lines * m->row_height + 6);
    return 1;
}
void pamiga_menu_frame(PamigaCanvas *c, int16_t x, int16_t y, int16_t w, int16_t h, int fill)
{
    /*0x5abc0: fill7;0x5ad06 inner top/right8, bottom/left15;0x5ac88 outer0.
      Line endpoints are inclusive in the native graphics driver. */
    if (fill) pamiga_canvas_fill(c, (int16_t)(x + 1), (int16_t)(y + 1), w, h, 7);
    pamiga_canvas_fill(c, (int16_t)(x + 1), (int16_t)(y + 1), (int16_t)(w + 1), 1, 8);
    pamiga_canvas_fill(c, (int16_t)(x + 1), (int16_t)(y + h + 1), (int16_t)(w + 1), 1, 15);
    pamiga_canvas_fill(c, (int16_t)(x + w + 1), (int16_t)(y + 1), 1, (int16_t)(h + 1), 8);
    pamiga_canvas_fill(c, (int16_t)(x + 1), (int16_t)(y + 2), 1, h, 15);
    pamiga_canvas_fill(c, x, y, (int16_t)(w + 3), 1, 0);
    pamiga_canvas_fill(c, x, (int16_t)(y + h + 2), (int16_t)(w + 3), 1, 0);
    pamiga_canvas_fill(c, x, y, 1, (int16_t)(h + 3), 0);
    pamiga_canvas_fill(c, (int16_t)(x + w + 2), y, 1, (int16_t)(h + 3), 0);
}
void pamiga_menu_draw(PamigaCanvas *c, const PamigaMenu *m, int selection)
{
    unsigned i;
    uint8_t background = 7u, foreground;
    if (c == NULL || c->pixels == NULL || m == NULL || m->font == NULL || m->lines == 0u) return;
    if ((m->y & 1) != 0) {
        if (m->x < c->width && m->y < c->height) background = c->pixels[(uint32_t)m->y * c->width + (uint32_t)m->x];
    } else if(!m->external_frame) pamiga_menu_frame(c, m->x, m->y, m->width, m->height, !m->textured);
    foreground = background == 15u ? 3u : 15u;
    for (i = 0u; i < m->lines; i++) {
        const PamigaMenuLine *line = &m->line[i];
        int16_t y = (int16_t)(m->y + 5 + (int)i * m->row_height);
        if (line->item < 0 && m->row_height > 9)
            pamiga_canvas_text(c, m->font, (int16_t)(m->x + 5), (int16_t)(y + 1),
                                m->text + line->offset, line->length, 0, background, 0);
        pamiga_canvas_text(c, m->font, (int16_t)(m->x + 5), y, m->text + line->offset,
                            line->length, line->item < 0 ? foreground :
                                (m->disabled & (1u << (unsigned)line->item)) ? 3 : 0, background, 0);
        if (line->item >= 0 && line->item == selection) {
            pamiga_canvas_recolour(c, (int16_t)(m->x + 3), (int16_t)(y - 1),
                                    (int16_t)(m->width - 3), m->row_height, background, 11);
            if ((m->y & 1) == 0)
                pamiga_canvas_recolour(c, (int16_t)(m->x + 3), (int16_t)(y - 1),
                                        (int16_t)(m->width - 3), m->row_height, 21, 9);
        }
    }
}
int pamiga_menu_hit(const PamigaMenu *m, int32_t x, int32_t y)
{
    int row;
    if (m == NULL || m->font == NULL || m->row_height <= 0 || x < m->x || x > m->x + m->width || y < m->y + 4) return -1;
    row = (int)((y - m->y - 4) / m->row_height);
    if (row >= m->lines) return -1;
    return m->line[row].item;
}
