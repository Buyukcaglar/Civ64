/*
 * psnes_brief.c - the SNES graphics' briefing (psnes_brief.h; docs/snes-graphics-record.md 35).
 *
 * The page is the edition's tribe page (record 11's template TRIBE) changed in a copy: the portrait's nine objects
 * take the difficulty page's block of the core's level (its tiles and its palette; both pages hold the five
 * portraits' tiles and colours alike, checked in the viewer), the heading and the list leave the box, the quill goes,
 * and the core's text is drawn into the box after the picture unit has drawn the page.  The bridge reads the core's
 * g_messageText and g_difficultyLevel when the briefing's window first shows; nothing of the core is written.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "pamiga_core.h"
#include "psnes_brief.h"
#include "psnes_menu.h"
#include "psnes_names.h"
#include "psnes_play.h"
#include "w16_obs.h"

#define TEXT_MAX 1024
#define BOX_X 32                        /* the box's inside: page x of column 4 */
#define BOX_Y 96                        /* page y of row 12 */
#define FILL 0x013u                     /* the box's fill tile (palette 1) */

static const uint8_t k_portrait[9] = {7, 8, 9, 12, 13, 14, 17, 18, 19};   /* the tribe page's portrait objects */

static struct {
    uint16_t hwnd;
    uint32_t generation;
    PsnesBriefModel m;
} g;

int psnes_brief_wrap(const char *text, PsnesBriefModel *m)
{
    const char *s = text;
    int at = 0;
    while (*s != '\0' && at < PSNES_BRIEF_LINES) {
        size_t n = 0, cut = 0;
        while (*s == ' ') s++;
        if (*s == '\0') break;
        while (s[n] != '\0' && n < PSNES_BRIEF_COLS) {
            if (s[n] == ' ') cut = n;
            n++;
        }
        if (s[n] != '\0' && s[n] != ' ' && cut != 0u) n = cut;     /* at a blank */
        memcpy(m->line[at], s, n);
        m->line[at][n] = '\0';
        while (n > 0u && m->line[at][n - 1u] == ' ') m->line[at][--n] = '\0';
        s += strlen(m->line[at]);
        at++;
    }
    m->nlines = at;
    m->first = 0;
    return at;
}

/* object i's palette (its attributes' bits 1..3) */
static unsigned obj_pal(const PsnesPpu *p, int i)
{
    return (unsigned)(p->oam[4 * i + 3] >> 1) & 7u;
}

int psnes_brief_page(PsnesPpu *p, const PsnesPpu *diff, int level)
{
    uint16_t *map = p->vram + (((unsigned)p->bgsc[0] & 0xFCu) << 8 & 0x7C00u);
    uint16_t clear = map[0], fill = (uint16_t)((map[12 * 32 + 4] & 0x2000u) | 1u << 10 | FILL);
    int k, x, y, ok = level >= 0 && level <= 4;
    for (y = 1; y <= 2; y++)
        for (x = 0; x < 32; x++) map[y * 32 + x] = clear;
    for (y = 12; y <= 25; y++)
        for (x = 4; x <= 27; x++) map[y * 32 + x] = fill;
    p->oam[1] = 0xE0u;                  /* the quill below the picture */
    for (k = 0; ok && k < 9; k++) {
        int from = 7 + 25 * level + 5 * (k / 3) + k % 3;
        if (obj_pal(p, k_portrait[k]) != 1u || obj_pal(diff, from) != (unsigned)level + 1u) ok = 0;
    }
    for (k = 0; ok && k < 9; k++) {
        int to = k_portrait[k], from = 7 + 25 * level + 5 * (k / 3) + k % 3;
        p->oam[4 * to + 2] = diff->oam[4 * from + 2];
        p->oam[4 * to + 3] = diff->oam[4 * from + 3];
    }
    return ok;
}

void psnes_brief_text(uint32_t *px, const uint8_t *rom, const PsnesPpu *p, const PsnesBriefModel *m)
{
    uint32_t stroke = psnes_ppu_xrgb(p->cgram[17]), shadow = psnes_ppu_xrgb(p->cgram[18]);
    int i;
    for (i = 0; i < PSNES_BRIEF_ROWS && m->first + i < m->nlines; i++) {
        const char *s = m->line[m->first + i];
        int x = BOX_X, y = BOX_Y + 16 * i, k;
        for (k = 0; s[k] != '\0' && k < PSNES_BRIEF_COLS; k++, x += 8) {
            unsigned code = psnes_font_code((uint8_t)s[k]), r, c;
            for (r = 0; code != 0u && r < 16u; r++)
                for (c = 0; c < 8u; c++) {
                    unsigned v = psnes_glyph_px(rom, code, c, r);
                    int fy = y + (int)r - 1;
                    if (v != 0u && fy >= 0 && fy < PSNES_PPU_LINES)
                        px[(size_t)fy * PSNES_PPU_W + (size_t)(x + (int)c)] = v == 1u ? stroke : shadow;
                }
        }
    }
}

void psnes_brief_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
}

const PsnesBriefModel *psnes_brief_model(void)
{
    return &g.m;
}

uint32_t psnes_brief_generation(void)
{
    return g.generation;
}

int psnes_brief_more(void)
{
    return g.m.first + PSNES_BRIEF_ROWS < g.m.nlines;
}

void psnes_brief_next(void)
{
    if (!psnes_brief_more()) return;
    g.m.first += PSNES_BRIEF_ROWS;
    g.generation++;
}

int psnes_brief_read(uint16_t hwnd)
{
#if CIV_OBSERVER
    static char raw[TEXT_MAX], text[TEXT_MAX];
    int ok = 1, level;
    uint32_t n, i;
    size_t w = 0;
    if (hwnd == 0u) return 0;
    if (hwnd == g.hwnd) return g.m.nlines > 0;
    g.hwnd = hwnd;
    g.generation++;
    n = w16q_strn((vptr_t)PA_g_messageText, raw, sizeof raw);
    if (n >= sizeof raw) n = 0u;
    for (i = 0; i < n; i++) {           /* folded, its line breaks and runs of blanks one blank */
        const char *r = raw[i] == '\r' || raw[i] == '\n' ? " " : pdos_fold_byte((uint8_t)raw[i]);
        size_t len = strlen(r);
        if (w + len + 1u > sizeof text) break;
        if (r[0] == ' ' && len == 1u && (w == 0u || text[w - 1u] == ' ')) continue;
        memcpy(text + w, r, len);
        w += len;
    }
    text[w] = '\0';
    (void)psnes_names_swap(text, sizeof text);  /* the Zulus as the edition's Japanese (record 42) */
    level = core_word(PA_g_difficultyLevel, &ok);
    g.m.level = ok && level >= 0 && level <= 4 ? level : 0;
    return psnes_brief_wrap(text, &g.m) > 0;
#else
    (void)hwnd;
    return 0;
#endif
}
