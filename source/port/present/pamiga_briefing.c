#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "dos/pdos_charmap.h"
#include "pamiga_briefing.h"
#include "pamiga_core.h"

#if CIV_OBSERVER
static int append(uint8_t *dst, uint32_t *used, const uint8_t *src, uint32_t n)
{
    if (src == NULL || *used >= 2048 || n >= 2048-*used) return 0;
    memcpy(dst+*used, src, n); *used += n; dst[*used] = 0; return 1;
}
static int source(uint8_t *dst, uint32_t *used, const PamigaAssets *assets, unsigned hunk, uint32_t offset)
{
    uint32_t n;
    const uint8_t *text = pamiga_assets_string(assets, hunk, offset, &n);
    return append(dst, used, text, n);
}
static int name(uint32_t address, uint8_t out[128])
{
    uint8_t raw[32];
    uint32_t n = 0;
    if (w16q_read((vptr_t)address, raw, sizeof raw) != sizeof raw) return 0;
    while (n < sizeof raw && raw[n]) n++;
    (void)pdos_fold(raw, n, out, 128); return 1;
}
static void cut(PamigaCanvas *c, const AmigaImage *art, int sx, int sy, int x, int y)
{
    pamiga_canvas_image(c, art, (int16_t)sx, (int16_t)sy, 8, 8, (int16_t)x, (int16_t)y, PAMIGA_BLIT_OPAQUE);
}
static void border(PamigaCanvas *c, const AmigaImage *art)
{
    int i;
    /* 2fb92 chooses RandomBelow(2)*32. Use its first original variant locally;
       presentation must not draw from the shared simulation random stream. */
    cut(c, art, 192, 120, 0, 0); cut(c, art, 200, 120, 312, 0);
    cut(c, art, 208, 120, 0, 192); cut(c, art, 216, 120, 312, 192);
    for (i = 8; i < 192; i += 8) { cut(c, art, 216, 128, 0, i); cut(c, art, 200, 128, 312, i); }
    for (i = 8; i < 312; i += 8) { cut(c, art, 192, 128, i, 0); cut(c, art, 208, 128, i, 192); }
}
#endif
int pamiga_briefing_draw(PamigaCanvas *c, const PamigaAssets *assets)
{
#if CIV_OBSERVER
    uint8_t text[2048], leader[128], plural[128];
    uint32_t used = 0, n, i, column = 0;
    const uint8_t *line;
    const AmigaImage *portrait = pamiga_assets_image(assets, "diffs.pix");
    const AmigaImage *art = pamiga_assets_image(assets, "sp299.pix");
    const AmigaImage *palette = pamiga_assets_image(assets, "sp257.pix");
    const AmigaFont *font = pamiga_assets_font(assets, 1);
    unsigned number = 0, known = 0;
    int ok = 1, found = 0;
    int human = core_word(PA_g_humanPlayer, &ok);
    int difficulty = core_word(PA_g_difficultyLevel, &ok);
    if (!ok || human <= 0 || human > 7 || difficulty > 4 || c == NULL || portrait == NULL || art == NULL ||
        palette == NULL || font == NULL || !name(PA_g_leaderNames+32u*(unsigned)human, leader) ||
        !name(PA_g_civPluralNames+32u*(unsigned)human, plural)) return 0;
    text[0] = 0;
    while (pamiga_assets_line(assets, "king.txt", number++, &line, &n)) {
        if (!found) { if (n == 5 && memcmp(line, "*INIT", 5) == 0) found = 1; continue; }
        if (n == 0 || line[0] == '*') break;
        for (i = 0; i < n; i++) {
            if (n-i >= 6 && memcmp(line+i, "$RPLC1", 6) == 0) {
                if (!append(text, &used, leader, (uint32_t)strlen((const char *)leader))) return 0;
                i += 5;
            } else if (n-i >= 3 && memcmp(line+i, "$US", 3) == 0) {
                if (!append(text, &used, plural, (uint32_t)strlen((const char *)plural))) return 0;
                i += 2;
            } else if (!append(text, &used, line+i, 1)) return 0;
        }
        if (!append(text, &used, (const uint8_t *)" ", 1)) return 0;
    }
    if (!found) return 0;
    /* Native63000(80): carets become space+LF; long paragraphs wrap only at
       the next single space after80characters. Existing source hard breaks
       and long player names therefore retain the original geometry. */
    for (i = 0; i < used; i++) {
        if (text[i] == '^') {
            text[i] = ' '; column = 0;
            if (i+1 < used) text[i+1] = '\n';
            else if (!append(text, &used, (const uint8_t *)"\n", 1)) return 0;
        } else if (text[i] == '\n') column = 0;
        else if (++column > 80 && text[i] == ' ' && (i+1 == used || text[i+1] != ' ')) { text[i] = '\n'; column = 0; }
    }
    if (column > 0 && !append(text, &used, (const uint8_t *)"\n", 1)) return 0;
    for (i = 0; i < 71; i++) {
        uint16_t bits = (uint16_t)core_word(PA_g_civKnownAdvances+10u*(unsigned)human+2u*(i/16u), &ok);
        if (!ok) return 0;
        if ((bits & (1u << (i%16u))) == 0) continue;
        if (!source(text, &used, assets, 113, 0x258u+22u*i) || !source(text, &used, assets, 60, 0xc8u)) return 0;
        if (++known == 2 && !source(text, &used, assets, 60, 0xccu)) return 0;
    }
    if (!source(text, &used, assets, 60, 0xceu)) return 0;
    pamiga_canvas_palette(c, palette->rgb); pamiga_canvas_fill(c, 0, 0, 320, 200, 15); border(c, art);
    pamiga_canvas_image(c, portrait, (int16_t)((difficulty&1) ? 80 : 21), (int16_t)(6+35*difficulty),
                         53, 47, 134, 20, PAMIGA_BLIT_OPAQUE);
    {
        uint32_t start = 0, last_break = 0;
        int y = 81, width = 0;
        for (i = 0; i < used && y <= 192; i++) {
            if (text[i] == ' ' || text[i] == '\n') last_break = i;
            width += pamiga_text_width(font, text+i, 1);
            if (text[i] == '\n' || width > 99*8) {
                uint32_t end = text[i] == '\n' ? i : last_break >= start ? last_break : i;
                pamiga_canvas_text(c, font, 88, (int16_t)y, text+start, end-start, 0, 0, 0);
                y += font->height; start = end+1; i = end; width = 0;
            }
        }
        if (start < used && y <= 192)
            pamiga_canvas_text(c, font, 88, (int16_t)y, text+start, used-start, 0, 0, 0);
    }
    return 1;
#else
    (void)c; (void)assets; return 0;
#endif
}
