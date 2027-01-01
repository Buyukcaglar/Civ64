/*
 * psnes_pedia_page.c - the SNES graphics' Civilopedia pages (psnes_pedia.h; docs/snes-graphics-record.md 33).
 *
 * The edition's advance page (C1:EFBE, the viewer's dumps of advances 01h, 0Fh, 10h): mode 1, the logo pattern on
 * BG3, on BG1 the gold frame rows 1..10 / columns 2..13 (tiles 064h corner, 065h edge, 066h side, palette 4) round
 * the picture (rows 2..9, columns 3..12, palette 7), the name box rows 3..9 / columns 15..30 and the lower box rows
 * 12..26 / columns 1..30 (060h corner, 061h edge, 062h side, 063h fill, palette 5), the bulbs 067h over 068h at
 * columns 16, 17 and 27, 28 of rows 4, 5; on BG2 the name at rows 6, 7 from column 16 and the panel: "unit/build"
 * (C1:F60F's first ten letters) and "/wonder" (C1:F61D) at x 48 of rows 13, 14, the items 16 pixels apart from y 128
 * (a unit's figure in the civilization's colours or a building's icon at x 24, its name at x 48), or "New Techno"
 * (C1:F625) at x 24 and "Needed" (C1:F630) at x 136 with the advances below them; the turn button of four objects at
 * (224, 104).  The tiles 060h..06Fh are C9:0000 and the objects CA:06E3, both packed for C6:00B8; the palettes 4, 5
 * C9:0958, the objects' CA:07C5.  An advance's picture (the edition's advance a + 1 for the core's a): its tiles
 * C6:00B8 of bank:C1:F37E[a] (32 to 80 tiles; bank C9 below the edition's advance 35, else CA; the edition numbers
 * its advances in the core's order, Alphabet, Laws, Currency ..), its 10 x 8 map bank:C1:F875[a], its
 * colours bank:C1:F404[a].  The text is the in-game font: palette 4 (colour 1 the dark ink, 2 the light shadow) for
 * the names, palette 5 (blue) for the panel's words.  The quiz uses the same page: the asked advance's picture in
 * the frame, its title and pages in a box of the frame's height, the core's text, then its answers (the circle 4Eh
 * before each, the chosen one red, the two advances in the edition's names) in the lower box.  Pure C over the given
 * image and model.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "psnes_menu.h"
#include "psnes_pedia.h"
#include "psnes_play.h"
#include "psnes_ppu.h"

#define ROM(b, o) ((uint32_t)((b) - 0xC0) << 16 | (uint32_t)(o))
#define SHEET ROM(0xC9, 0x0000)         /* the page's tiles 060h..06Fh (C6:00B8) */
#define OBJS ROM(0xCA, 0x06E3)          /* the objects (C6:00B8) */
#define PAL45 ROM(0xC9, 0x0958)         /* the palettes 4, 5 */
#define OBJPAL ROM(0xCA, 0x07C5)        /* the object palettes 0..7 */
#define PIC_SRC ROM(0xC1, 0xF37E)       /* an advance's packed tiles: offsets in its bank */
#define PIC_PAL ROM(0xC1, 0xF404)       /* its colours */
#define PIC_MAP ROM(0xC1, 0xF875)       /* its map */
#define PANEL_WORDS ROM(0xC1, 0xF60F)   /* "unit/building", "/wonder", "New Techno", "Needed", each ended by FFh */
#define BUTTONS ROM(0xD2, 0x1580)       /* the Information pages' buttons: up k 0, 1, down 6, 7, over 10h + k */
#define BUTTON_PAL ROM(0xC3, 0x6462)    /* their colours, normal, */
#define BUTTON_OFF ROM(0xC3, 0x64C2)    /* not available */
#define NAME_WON ROM(0xC8, 0x0C72)      /* the names, each ended by FFh: the wonders (Pyramid ..), */
#define NAME_IMP ROM(0xC8, 0x0D43)      /* the improvements (Palace ..), */
#define NAME_UNIT ROM(0xC8, 0x0E20)     /* the units (SETTLER ..), */
#define NAME_ADV ROM(0xC8, 0x0EFB)      /* the advances (Alphabet ..: the core's order) */
#define ROM_END ROM(0xD3, 0x0000)

#define W PSNES_PPU_W
#define H PSNES_PPU_LINES
#define HF 0x4000u
#define VF 0x8000u
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))

#define T_BOX 0x060u                    /* the sheet: a box's corner, edge, side, fill */
#define T_FRAME 0x064u                  /* the gold frame's corner, edge, side */
#define T_BULB 0x067u                   /* a bulb, 067h over 068h */
enum { P_FRAME = 4, P_BOX = 5 };        /* the map's palettes */
enum { W_UNIT, W_WONDER, W_TECHNO, W_NEEDED };

#define PIC_X 24                        /* the picture */
#define PIC_Y 16
#define LINE_X 16                       /* the lower box's lines */
#define LINE_Y 104
#define BUTTON_X 224                    /* the arrow buttons and the turn button */
#define INDEX_Y 40                      /* the index's first line */
#define CIRCLE 0x4Eu                    /* the font's circle before an answer (psnes_leader.c) */

/* ---- C6:00B8 ---------------------------------------------------------------------------------------------------- */
/* the n bits of the stream from bit `at`, the first one lowest */
static unsigned bits(const uint8_t *rom, uint32_t at, unsigned n)
{
    unsigned v = 0, i;
    for (i = 0; i < n; i++, at++) v |= (unsigned)((rom[at >> 3] >> (at & 7u)) & 1u) << i;
    return v;
}

size_t psnes_pedia_unpack(const uint8_t *rom, uint32_t size, uint32_t src, uint8_t *out, size_t cap)
{
    unsigned count, n, i, area, code[256], len[256];
    uint32_t p = src, at, end;
    size_t k;
    if (rom == NULL || (uint64_t)src + 4u > size) return 0u;
    count = (unsigned)(rom[p] | rom[p + 1u] << 8);
    n = (unsigned)(rom[p + 2u] | rom[p + 3u] << 8);
    p += 4u;
    if (count > cap || n == 0u || n > 256u || (uint64_t)p + 2u * n + 2u > size) return 0u;
    area = (unsigned)(rom[p + 2u * n] | rom[p + 2u * n + 1u] << 8);
    if ((uint64_t)p + 2u * n + 2u + area > size) return 0u;
    at = 8u * (p + 2u * n + 2u);
    for (i = 0; i < n; i++) {           /* the codes, each its length's bits */
        len[i] = rom[p + n + i];
        if (len[i] > 16u) return 0u;
        code[i] = bits(rom, at, len[i]);
        at += len[i];
    }
    at = 8u * (p + 2u * n + 2u + area);
    end = 8u * size;
    for (k = 0; k < count; k++) {       /* the first symbol whose code the next bits match */
        unsigned window = 0;
        if (at + 16u > end) return 0u;
        window = bits(rom, at, 16u);
        for (i = 0; i < n && (len[i] == 0u || (window & ((1u << len[i]) - 1u)) != code[i]); i++) {}
        if (i == n) return 0u;
        out[k] = rom[p + i];
        at += len[i];
    }
    return count;
}

/* ---- the art ------------------------------------------------------------------------------------------------- */
static uint32_t word(const uint8_t *rom, uint32_t at)
{
    return (uint32_t)(rom[at] | rom[at + 1u] << 8);
}

static void colours(const uint8_t *rom, uint32_t at, uint32_t pal[16])
{
    int c;
    for (c = 0; c < 16; c++)
        pal[c] = psnes_ppu_xrgb((uint16_t)(rom[at + 2u * (unsigned)c] | rom[at + 2u * (unsigned)c + 1u] << 8));
}

int psnes_pedia_art_init(PsnesPediaArt *a, const uint8_t *rom, uint32_t size)
{
    memset(a, 0, sizeof *a);
    if (rom == NULL || size < ROM_END) return 0;
    if (psnes_pedia_unpack(rom, size, SHEET, a->sheet, sizeof a->sheet) != sizeof a->sheet ||
        psnes_pedia_unpack(rom, size, OBJS, a->obj, sizeof a->obj) != sizeof a->obj)
        return 0;
    colours(rom, PAL45, a->pal[0]);
    colours(rom, PAL45 + 32u, a->pal[1]);
    colours(rom, OBJPAL + 32u, a->objpal[0]);
    colours(rom, OBJPAL + 64u, a->objpal[1]);
    colours(rom, BUTTON_PAL, a->button[0]);
    colours(rom, BUTTON_OFF, a->button[1]);
    memcpy(a->red, a->pal[0], sizeof a->red);
    a->red[1] = PSNES_MENU_RED;                 /* the menus' chosen entry (record 14) */
    a->rom = rom;
    a->size = size;
    a->ok = 1;
    return 1;
}

int psnes_pedia_picture(const PsnesPediaArt *a, int advance, uint8_t tiles[PSNES_PEDIA_PICTURE], uint16_t map[80],
                        uint32_t pal[16])
{
    uint32_t bank, at, k;
    size_t n;
    int i;
    if (a == NULL || !a->ok || advance < 0 || advance >= PSNES_PEDIA_ADVANCES) return 0;
    bank = advance < 34 ? ROM(0xC9, 0) : ROM(0xCA, 0);      /* C1:F1C0: X = 2a below 44h, bank C9 */
    k = 2u * (unsigned)advance;
    at = bank + word(a->rom, PIC_SRC + k);
    n = psnes_pedia_unpack(a->rom, a->size, at, tiles, PSNES_PEDIA_PICTURE);   /* 32 to 80 tiles */
    if (n < 32u * 32u || n % 32u != 0u) return 0;
    memset(tiles + n, 0, PSNES_PEDIA_PICTURE - n);
    at = bank + word(a->rom, PIC_MAP + k);
    if (at + 160u > a->size) return 0;
    for (i = 0; i < 80; i++) map[i] = (uint16_t)word(a->rom, at + 2u * (unsigned)i);
    at = bank + word(a->rom, PIC_PAL + k);
    if (at + 32u > a->size) return 0;
    colours(a->rom, at, pal);
    return 1;
}

/* ---- the words ------------------------------------------------------------------------------------------------ */
int psnes_pedia_wrap(const char *text, char line[][PSNES_PEDIA_COLS + 1], int at, int max)
{
    const char *s = text;
    while (*s != '\0' && at < max) {
        size_t n = 0, cut = 0;
        while (*s == ' ') s++;
        if (*s == '\0') break;
        while (s[n] != '\0' && s[n] != '\r' && s[n] != '\n' && n < PSNES_PEDIA_COLS) {
            if (s[n] == ' ') cut = n;
            n++;
        }
        if (s[n] != '\0' && s[n] != '\r' && s[n] != '\n' && s[n] != ' ' && cut != 0u) n = cut;    /* at a space */
        memcpy(line[at], s, n);
        line[at][n] = '\0';
        while (n > 0u && line[at][n - 1u] == ' ') line[at][--n] = '\0';
        at++;
        s += strlen(line[at - 1]);
        while (*s == ' ') s++;
        if (*s == '\r') s += s[1] == '\n' ? 2 : 1;      /* a paragraph's end: its line ends */
        else if (*s == '\n') s++;
    }
    return at;
}

void psnes_pedia_rules(PsnesPediaModel *m, const int8_t prereq[][2], int nadv, const int16_t unit_req[28],
                       const int16_t impr_req[46])
{
    int a = m->entry.id, i;
    m->nallows = m->nleads = m->nneeds = 0;
    m->needs[0] = m->needs[1] = -1;
    if (m->entry.cat != PSNES_PEDIA_ADVANCE || a < 0 || a >= nadv) return;
    for (i = 0; i < 2; i++)
        if (prereq[a][i] >= 0 && prereq[a][i] < nadv && (i == 0 || prereq[a][1] != prereq[a][0]))
            m->needs[m->nneeds++] = prereq[a][i];
    for (i = 0; i < 28 && m->nallows < PSNES_PEDIA_PANEL; i++)          /* the units, then the improvements */
        if (unit_req[i] == a) m->allows[m->nallows++] = (int16_t)i;
    for (i = 1; i < 46 && m->nallows < PSNES_PEDIA_PANEL; i++)
        if (impr_req[i] == a) m->allows[m->nallows++] = (int16_t)-i;
    for (i = 0; i < nadv && m->nleads < PSNES_PEDIA_PANEL; i++) {
        int other;
        if (prereq[i][0] != a && prereq[i][1] != a) continue;
        other = prereq[i][0] == a ? prereq[i][1] : prereq[i][0];
        m->leads[m->nleads][0] = (int8_t)i;
        m->leads[m->nleads++][1] = (int8_t)(other >= 0 && other < nadv && other != a ? other : -1);
    }
}

void psnes_pedia_clamp(PsnesPediaModel *m)
{
    if (m->kind == PSNES_PEDIA_INDEX) {
        if (m->sel >= m->count) m->sel = m->count - 1;
        if (m->sel < 0) m->sel = 0;
        if (m->sel < m->top) m->top = m->sel;
        if (m->sel >= m->top + PSNES_PEDIA_SHOWN) m->top = m->sel - PSNES_PEDIA_SHOWN + 1;
        if (m->top > m->count - PSNES_PEDIA_SHOWN) m->top = m->count - PSNES_PEDIA_SHOWN;
        if (m->top < 0) m->top = 0;
    } else {
        if (m->first > m->nlines - PSNES_PEDIA_ROWS) m->first = m->nlines - PSNES_PEDIA_ROWS;
        if (m->first < 0) m->first = 0;
        if (m->panel < 0 || m->panel >= PSNES_PEDIA_PANELS) m->panel = 0;
    }
}

/* ---- the drawing ---------------------------------------------------------------------------------------------- */
/* the page's pixel (x, y): the frame's row y is the page's row y + 1 (psnes_report_page.c) */
static void put(uint32_t *px, int x, int y, uint32_t c)
{
    if (x >= 0 && x < W && y >= 1 && y <= H) px[(size_t)(y - 1) * W + (size_t)x] = c;
}

/* an 8 x 8 tile of 4 bits a pixel at d, colour 0 left */
static void tile(uint32_t *px, const uint8_t *d, const uint32_t pal[16], int x, int y, int hf, int vf)
{
    int r, c;
    for (r = 0; r < 8; r++) {
        int s = vf ? 7 - r : r;
        for (c = 0; c < 8; c++) {
            int b = hf ? c : 7 - c;
            unsigned v = ((d[2 * s] >> b) & 1u) | ((d[2 * s + 1] >> b) & 1u) << 1 | ((d[16 + 2 * s] >> b) & 1u) << 2 |
                         ((d[17 + 2 * s] >> b) & 1u) << 3;
            if (v != 0u) put(px, x + c, y + r, pal[v]);
        }
    }
}

static void set(uint16_t map[28][32], int r, int c, uint16_t e)
{
    if (r >= 0 && r < 28 && c >= 0 && c < 32) map[r][c] = e;
}

static void box(uint16_t map[28][32], int r0, int c0, int r1, int c1, unsigned t, unsigned p, int fill)
{
    int r, c;
    for (c = c0 + 1; c < c1; c++) {
        set(map, r0, c, E(t + 1u, p));
        set(map, r1, c, (uint16_t)(E(t + 1u, p) | VF | HF));
    }
    for (r = r0 + 1; r < r1; r++) {
        set(map, r, c0, E(t + 2u, p));
        set(map, r, c1, (uint16_t)(E(t + 2u, p) | HF | VF));
        for (c = c0 + 1; fill && c < c1; c++) set(map, r, c, E(t + 3u, p));
    }
    set(map, r0, c0, E(t, p));
    set(map, r0, c1, (uint16_t)(E(t, p) | HF));
    set(map, r1, c0, (uint16_t)(E(t, p) | VF));
    set(map, r1, c1, (uint16_t)(E(t, p) | HF | VF));
}

static void bulbs(uint16_t map[28][32], int r, int c)
{
    int k;
    for (k = 0; k < 2; k++) {
        set(map, r, c + k, E(T_BULB, P_BOX));
        set(map, r + 1, c + k, E(T_BULB + 1u, P_BOX));
    }
}

static void layer(uint32_t *px, const PsnesPediaArt *a, uint16_t map[28][32])
{
    int r, c;
    for (r = 0; r < 28; r++)
        for (c = 0; c < 32; c++) {
            unsigned e = map[r][c], t = e & 0x3FFu;
            if (t < T_BOX || t >= T_BOX + 16u) continue;
            tile(px, a->sheet + 32u * (t - T_BOX), a->pal[((e >> 10) & 7u) == P_FRAME ? 0 : 1], 8 * c, 8 * r,
                 (e & HF) != 0u, (e & VF) != 0u);
        }
}

/* codes (the font's own, else ASCII) in the in-game font at (x, y), left of x_end, in pal's ink 1 and shadow 2 */
static void text(uint32_t *px, const uint8_t *rom, const uint8_t *s, size_t n, int codes, int x, int y, int x_end,
                 const uint32_t pal[16])
{
    size_t i;
    for (i = 0; i < n && x + 8 <= x_end; i++, x += 8) {
        unsigned code = codes ? s[i] : psnes_font_code(s[i]), r, c;
        for (r = 0; code != 0u && r < 16u; r++)
            for (c = 0; c < 8u; c++) {
                unsigned v = psnes_glyph_px(rom, code, c, r);
                if (v != 0u) put(px, x + (int)c, y + (int)r, v == 1u ? pal[1] : pal[2]);
            }
    }
}

static void say(uint32_t *px, const uint8_t *rom, const char *s, int x, int y, int x_end, const uint32_t pal[16])
{
    text(px, rom, (const uint8_t *)s, strlen(s), 0, x, y, x_end, pal);
}

/* the cartridge's name `index` of the list at t (each ended by FFh): its codes, *n of them */
static const uint8_t *cart(const uint8_t *rom, uint32_t t, int index, size_t *n)
{
    int k;
    for (k = 0; k < index; k++) {
        while (rom[t] != 0xFFu) t++;
        t++;
    }
    for (*n = 0; *n < 40u && rom[t + *n] != 0xFFu; (*n)++) {}
    return rom + t;
}

/* that name at (x, y) */
static void name(uint32_t *px, const uint8_t *rom, uint32_t t, int index, int max, int x, int y,
                 const uint32_t pal[16])
{
    size_t n;
    const uint8_t *s = cart(rom, t, index, &n);
    text(px, rom, s, n < (size_t)max ? n : (size_t)max, 1, x, y, W, pal);
}

static void words(uint32_t *px, const PsnesPediaArt *a, int which, int max, int x, int y)
{
    name(px, a->rom, PANEL_WORDS, which, max, x, y, a->pal[1]);
}

/* a 16 x 16 button of the Information pages (k: 0 up, 6 down) at (x, y) */
static void button(uint32_t *px, const PsnesPediaArt *a, unsigned k, int on, int x, int y)
{
    unsigned i;
    for (i = 0; i < 4u; i++)
        tile(px, a->rom + BUTTONS + 32u * (k + (i & 1u) + (i & 2u ? 0x10u : 0u)), a->button[on ? 0 : 1],
             x + 8 * (int)(i & 1u), y + 8 * (int)(i >> 1), 0, 0);
}

/* the turn button's four objects (the dumps: the first panel's, red to the right, and the last's, red to the left) */
static void turn(uint32_t *px, const PsnesPediaArt *a, int last)
{
    static const uint8_t k_first[4][3] = {{2, 1, 1}, {1, 0, 1}, {1, 1, 2}, {2, 0, 2}};     /* tile, palette, flip */
    static const uint8_t k_last[4][3] = {{1, 0, 0}, {2, 1, 0}, {2, 0, 3}, {1, 1, 3}};
    int i;
    for (i = 0; i < 4; i++) {
        const uint8_t *o = last ? k_last[i] : k_first[i];
        tile(px, a->obj + 32u * o[0], a->objpal[o[1]], BUTTON_X + 8 * (i & 1), LINE_Y + 8 * (i >> 1), o[2] & 1,
             (o[2] & 2) != 0);
    }
}

/* the arrow buttons right of the lines when there is more than a page */
static void arrows(uint32_t *px, const PsnesPediaArt *a, int up, int down, int top_y, int bottom_y)
{
    if (!up && !down) return;
    button(px, a, 0u, up, BUTTON_X, top_y);
    button(px, a, 6u, down, BUTTON_X, bottom_y);
}

static void unit_at(uint32_t *px, const PsnesMapArt *ma, int civ, int type, int x, int y, int scale)
{
    uint8_t out[PSNES_SQ * PSNES_SQ];
    int r, c, i, j;
    memset(out, 0, sizeof out);
    if (ma == NULL || !psnes_map_unit(ma, civ, (unsigned)type, 0u, 0, out)) return;
    for (r = 0; r < PSNES_SQ; r++)
        for (c = 0; c < PSNES_SQ; c++)
            for (i = 0; out[r * PSNES_SQ + c] != 0u && i < scale; i++)
                for (j = 0; j < scale; j++)
                    put(px, x + scale * c + j, y + scale * r + i, ma->rgb[out[r * PSNES_SQ + c]]);
}

static void terrain_at(uint32_t *px, const PsnesMapArt *ma, int t, int x, int y)
{
    uint8_t out[PSNES_SQ * PSNES_SQ];
    PsnesSq q;
    int r, c, k;
    if (ma == NULL || t < 0 || t > 11) return;
    memset(&q, 0, sizeof q);
    q.t = (int8_t)t;
    for (k = 0; k < 8; k++) q.tn[k] = (int8_t)(t == 11 ? (k % 4 == 0 ? 11 : 2) : t);     /* a river from N to S */
    q.ci = -1;
    psnes_map_draw(ma, &q, 0, out);
    for (r = 0; r < PSNES_SQ; r++)
        for (c = 0; c < PSNES_SQ; c++) put(px, x + c, y + r, ma->rgb[out[r * PSNES_SQ + c]]);
}

/* a building's icon (24 x 16) at (x, y), each pixel scale x scale */
static void icon_at(uint32_t *px, const PsnesCityArt *ca, int id, int x, int y, int scale)
{
    static uint32_t s[W * 16];
    int r, c, i, j;
    if (ca == NULL || !ca->ok) return;
    if (scale == 1) {
        psnes_city_icon(px, ca, id, x, y);
        return;
    }
    for (i = 0; i < W * 16; i++) s[i] = 0xFF000000u;
    psnes_city_icon(s, ca, id, 0, 1);
    for (r = 0; r < 16; r++)
        for (c = 0; c < 24; c++)
            for (i = 0; s[r * W + c] != 0xFF000000u && i < scale; i++)
                for (j = 0; j < scale; j++) put(px, x + scale * c + j, y + scale * r + i, s[r * W + c]);
}

/* the advance's picture in the gold frame */
static void advance_picture(uint32_t *px, const PsnesPediaArt *a, int advance)
{
    static uint8_t tiles[PSNES_PEDIA_PICTURE];
    uint16_t map[80];
    uint32_t pal[16];
    int i;
    if (!psnes_pedia_picture(a, advance, tiles, map, pal)) return;
    for (i = 0; i < 80; i++) {
        unsigned e = map[i], t = e & 0x3FFu;
        if (t < 80u)
            tile(px, tiles + 32u * t, pal, PIC_X + 8 * (i % 10), PIC_Y + 8 * (i / 10), (e & HF) != 0u, (e & VF) != 0u);
    }
}

/* the gold frame's inside: the advance's picture, the unit, the building, the terrain */
static void picture(uint32_t *px, const PsnesPediaModel *m, const PsnesPediaArt *a, const PsnesCityArt *ca,
                    const PsnesMapArt *ma)
{
    int r, c;
    switch (m->entry.cat) {
    case PSNES_PEDIA_ADVANCE: advance_picture(px, a, m->entry.id); break;
    case PSNES_PEDIA_UNIT: unit_at(px, ma, m->civ, m->entry.id, PIC_X + 8, PIC_Y, 4); break;
    case PSNES_PEDIA_IMPROVEMENT: icon_at(px, ca, m->entry.id, PIC_X + 4, PIC_Y + 8, 3); break;
    case PSNES_PEDIA_TERRAIN:
        for (r = 0; r < 4; r++)
            for (c = 0; c < 5; c++) terrain_at(px, ma, m->entry.id, PIC_X + 16 * c, PIC_Y + 16 * r);
        break;
    default: break;
    }
}

/* the name in the name box from column c at y: on two lines (the first 16 above) when it is longer than the box (the
   bulbs then left out) */
static int title(uint32_t *px, const PsnesPediaArt *a, const char *s, int c, int x_end, int y)
{
    char first[PSNES_PEDIA_NAME], second[PSNES_PEDIA_NAME];
    size_t len = strlen(s), w = (size_t)(x_end - 8 * c) / 8u, i;
    if (len <= w) {
        say(px, a->rom, s, 8 * c, y, x_end, a->pal[0]);
        return 1;
    }
    for (i = w; i > 0u && s[i] != ' '; i--) {}
    if (i == 0u) i = w;
    memcpy(first, s, i);
    first[i] = '\0';
    strncpy(second, s + i + (s[i] == ' '), sizeof second - 1u);
    second[sizeof second - 1u] = '\0';
    say(px, a->rom, first, 8 * c, y - 16, x_end, a->pal[0]);
    say(px, a->rom, second, 8 * c, y, x_end, a->pal[0]);
    return 0;
}

static void panel(uint32_t *px, const PsnesPediaModel *m, const PsnesPediaArt *a, const PsnesCityArt *ca,
                  const PsnesMapArt *ma)
{
    int i, y;
    switch (m->panel) {
    case PSNES_PEDIA_ALLOWS:
        words(px, a, W_UNIT, 10, 48, LINE_Y);
        words(px, a, W_WONDER, 10, 128, LINE_Y);
        for (i = 0, y = 128; i < m->nallows && i < 5; i++, y += 16) {
            int k = m->allows[i];
            if (k >= 0) {
                unit_at(px, ma, m->civ, k, 24, y, 1);
                name(px, a->rom, NAME_UNIT, k, 22, 48, y, a->pal[0]);
            } else {
                icon_at(px, ca, -k, 24, y, 1);
                if (-k < 25) name(px, a->rom, NAME_IMP, -k - 1, 22, 48, y, a->pal[0]);
                else name(px, a->rom, NAME_WON, -k - 25, 22, 48, y, a->pal[0]);
            }
        }
        break;
    case PSNES_PEDIA_NEEDS:
        words(px, a, W_NEEDED, 10, 24, LINE_Y);
        for (i = 0; i < m->nneeds; i++) name(px, a->rom, NAME_ADV, m->needs[i], 13, 24, 128 + 16 * i, a->pal[0]);
        break;
    default:
        words(px, a, W_TECHNO, 13, 24, LINE_Y);
        words(px, a, W_NEEDED, 13, 136, LINE_Y);
        for (i = 0, y = 128; i < m->nleads && i < 5; i++, y += 16) {
            name(px, a->rom, NAME_ADV, m->leads[i][0], 13, 24, y, a->pal[0]);
            if (m->leads[i][1] >= 0) name(px, a->rom, NAME_ADV, m->leads[i][1], 11, 136, y, a->pal[0]);
        }
        break;
    }
    turn(px, a, m->panel == PSNES_PEDIA_LEADS);
}

static void entry_draw(uint32_t *px, const PsnesPediaModel *m, const PsnesPediaArt *a, const PsnesCityArt *ca,
                       const PsnesMapArt *ma)
{
    uint16_t map[28][32];
    int framed = m->entry.cat != PSNES_PEDIA_CONCEPT, i, r, c;
    memset(map, 0, sizeof map);
    if (framed) {
        box(map, 1, 2, 10, 13, T_FRAME, P_FRAME, 0);
        for (r = 2; r <= 9; r++)
            for (c = 3; c <= 12; c++) set(map, r, c, E(T_BOX + 3u, P_BOX));     /* the box's fill behind the art */
    }
    box(map, 3, framed ? 15 : 2, 9, 30, T_BOX, P_BOX, 1);
    box(map, 12, 1, 26, 30, T_BOX, P_BOX, 1);
    if (m->entry.cat == PSNES_PEDIA_ADVANCE && strlen(m->entry.name) <= 14u) {
        bulbs(map, 4, 16);
        bulbs(map, 4, 27);
    }
    layer(px, a, map);
    if (framed) picture(px, m, a, ca, ma);
    (void)title(px, a, m->entry.name, framed ? 16 : 3, 240, 48);
    if (m->entry.cat == PSNES_PEDIA_ADVANCE && m->page == 1) {
        panel(px, m, a, ca, ma);
        return;
    }
    for (i = 0; i < PSNES_PEDIA_ROWS && m->first + i < m->nlines; i++)
        say(px, a->rom, m->line[m->first + i], LINE_X, LINE_Y + 16 * i, BUTTON_X, a->pal[0]);
    arrows(px, a, m->first > 0, m->first + PSNES_PEDIA_ROWS < m->nlines, LINE_Y, LINE_Y + 80);
}

static void index_draw(uint32_t *px, const PsnesPediaModel *m, const PsnesPediaArt *a, const PsnesCityArt *ca,
                       const PsnesMapArt *ma)
{
    uint16_t map[28][32];
    int i;
    memset(map, 0, sizeof map);
    box(map, 1, 1, 26, 30, T_BOX, P_BOX, 1);
    layer(px, a, map);
    say(px, a->rom, m->title, 24, 16, 240, a->pal[1]);
    for (i = 0; i < PSNES_PEDIA_SHOWN && m->top + i < m->count; i++) {
        const PsnesPediaItem *it = &m->item[m->top + i];
        int y = INDEX_Y + 16 * i;
        switch (it->cat) {
        case PSNES_PEDIA_ADVANCE:
            tile(px, a->sheet + 32u * (T_BULB - T_BOX), a->pal[1], 24, y, 0, 0);
            tile(px, a->sheet + 32u * (T_BULB + 1u - T_BOX), a->pal[1], 24, y + 8, 0, 0);
            break;
        case PSNES_PEDIA_IMPROVEMENT: icon_at(px, ca, it->id, 16, y, 1); break;
        case PSNES_PEDIA_UNIT: unit_at(px, ma, m->civ, it->id, 20, y, 1); break;
        case PSNES_PEDIA_TERRAIN: terrain_at(px, ma, it->id, 20, y); break;
        default: break;
        }
        say(px, a->rom, it->name, 48, y, BUTTON_X, m->top + i == m->sel ? a->red : a->pal[0]);
    }
    arrows(px, a, m->top > 0, m->top + PSNES_PEDIA_SHOWN < m->count, INDEX_Y, INDEX_Y + 144);
}

void psnes_pedia_draw(uint32_t *px, const PsnesPediaModel *m, const PsnesPediaArt *a, const PsnesReportArt *ra,
                      const PsnesCityArt *ca, const PsnesMapArt *ma)
{
    if (m == NULL || a == NULL || !a->ok || m->kind == PSNES_PEDIA_NONE) return;
    if (ra != NULL && ra->ok) psnes_report_backdrop(px, ra);
    else memset(px, 0, (size_t)W * H * sizeof *px);
    if (m->kind == PSNES_PEDIA_INDEX) index_draw(px, m, a, ca, ma);
    else entry_draw(px, m, a, ca, ma);
}

int psnes_pedia_hit(const PsnesPediaModel *m, int x, int y, int *arg)
{
    int py = y + 1, k;                  /* the frame's row y is the page's y + 1 */
    if (arg != NULL) *arg = -1;
    if (m == NULL || m->kind == PSNES_PEDIA_NONE) return PSNES_PEDIA_HIT_NONE;
    if (m->kind == PSNES_PEDIA_INDEX) {
        int more = m->count > PSNES_PEDIA_SHOWN;
        if (more && x >= BUTTON_X && x < BUTTON_X + 16 && py >= INDEX_Y && py < INDEX_Y + 16) return PSNES_PEDIA_HIT_UP;
        if (more && x >= BUTTON_X && x < BUTTON_X + 16 && py >= INDEX_Y + 144 && py < INDEX_Y + 160)
            return PSNES_PEDIA_HIT_DOWN;
        if (x < 16 || x >= BUTTON_X || py < INDEX_Y || py >= INDEX_Y + 16 * PSNES_PEDIA_SHOWN)
            return PSNES_PEDIA_HIT_NONE;
        k = m->top + (py - INDEX_Y) / 16;
        if (k >= m->count) return PSNES_PEDIA_HIT_NONE;
        if (arg != NULL) *arg = k;
        return PSNES_PEDIA_HIT_LINE;
    }
    if (m->entry.cat == PSNES_PEDIA_ADVANCE && m->page == 1) {
        if (x >= BUTTON_X && x < BUTTON_X + 16 && py >= LINE_Y && py < LINE_Y + 16) return PSNES_PEDIA_HIT_TURN;
        return PSNES_PEDIA_HIT_PAGE;
    }
    if (m->nlines > PSNES_PEDIA_ROWS && x >= BUTTON_X && x < BUTTON_X + 16) {
        if (py >= LINE_Y && py < LINE_Y + 16) return PSNES_PEDIA_HIT_UP;
        if (py >= LINE_Y + 80 && py < LINE_Y + 96) return PSNES_PEDIA_HIT_DOWN;
    }
    return PSNES_PEDIA_HIT_PAGE;
}

/* ---- the quiz ---------------------------------------------------------------------------------------------------- */
void psnes_quiz_clamp(PsnesQuizModel *m)
{
    if (m->first > m->nlines - PSNES_PEDIA_ROWS) m->first = m->nlines - PSNES_PEDIA_ROWS;
    if (m->first < 0) m->first = 0;
    if (m->n > PSNES_QUIZ_OPTIONS) m->n = PSNES_QUIZ_OPTIONS;
    if (m->n < 0) m->n = 0;
    if (m->sel >= m->n) m->sel = m->n - 1;
    if (m->top > m->n - PSNES_PEDIA_ROWS) m->top = m->n - PSNES_PEDIA_ROWS;
    if (m->top < 0) m->top = 0;
}

/* answer k at y: the circle, then its two advances in the edition's names ("<a> and <b>"), else the core's text */
static void answer(uint32_t *px, const PsnesQuizModel *m, const PsnesPediaArt *a, int k, int y, const uint32_t pal[16])
{
    static const char and_w[] = " and ";
    static const uint8_t circle = CIRCLE;
    uint8_t codes[96];
    const uint8_t *s;
    size_t n, len;
    int i, a0 = m->pair[k][0], a1 = m->pair[k][1];
    text(px, a->rom, &circle, 1u, 1, LINE_X, y, BUTTON_X, pal);
    if (a0 < 0 || a0 >= PSNES_PEDIA_ADVANCES || a1 < 0 || a1 >= PSNES_PEDIA_ADVANCES) {
        say(px, a->rom, m->option[k], LINE_X + 8, y, BUTTON_X, pal);
        return;
    }
    s = cart(a->rom, NAME_ADV, a0, &len);
    memcpy(codes, s, len);
    n = len;
    for (i = 0; and_w[i] != '\0'; i++) codes[n++] = (uint8_t)psnes_font_code(and_w[i]);
    s = cart(a->rom, NAME_ADV, a1, &len);
    memcpy(codes + n, s, len);
    text(px, a->rom, codes, n + len, 1, LINE_X + 8, y, BUTTON_X, pal);
}

void psnes_quiz_draw(uint32_t *px, const PsnesQuizModel *m, const PsnesPediaArt *a, const PsnesReportArt *ra)
{
    uint16_t map[28][32];
    int i, r, c;
    if (m == NULL || a == NULL || !a->ok || !m->shown) return;
    if (ra != NULL && ra->ok) psnes_report_backdrop(px, ra);
    else memset(px, 0, (size_t)W * H * sizeof *px);
    memset(map, 0, sizeof map);
    box(map, 1, 2, 10, 13, T_FRAME, P_FRAME, 0);
    for (r = 2; r <= 9; r++)
        for (c = 3; c <= 12; c++) set(map, r, c, E(T_BOX + 3u, P_BOX));
    box(map, 1, 15, 10, 30, T_BOX, P_BOX, 1);          /* the title box: the frame's height */
    box(map, 12, 1, 26, 30, T_BOX, P_BOX, 1);
    layer(px, a, map);
    advance_picture(px, a, m->advance);
    (void)title(px, a, m->title, 16, 240, 40);
    say(px, a->rom, m->pages, 128, 64, 240, a->pal[1]);
    if (m->stage == PSNES_QUIZ_ANSWERS) {
        for (i = 0; i < PSNES_PEDIA_ROWS && m->top + i < m->n; i++)
            answer(px, m, a, m->top + i, LINE_Y + 16 * i, m->top + i == m->sel ? a->red : a->pal[0]);
        arrows(px, a, m->top > 0, m->top + PSNES_PEDIA_ROWS < m->n, LINE_Y, LINE_Y + 80);
        return;
    }
    for (i = 0; i < PSNES_PEDIA_ROWS && m->first + i < m->nlines; i++) {
        int k = m->first + i;
        say(px, a->rom, m->line[k], LINE_X, LINE_Y + 16 * i, BUTTON_X,
            m->ink[k] == PSNES_QUIZ_RED ? a->red : m->ink[k] == PSNES_QUIZ_BLUE ? a->pal[1] : a->pal[0]);
    }
    arrows(px, a, m->first > 0, m->first + PSNES_PEDIA_ROWS < m->nlines, LINE_Y, LINE_Y + 80);
}

int psnes_quiz_hit(const PsnesQuizModel *m, int x, int y, int *arg)
{
    int py = y + 1, k, more;            /* the frame's row y is the page's y + 1 */
    if (arg != NULL) *arg = -1;
    if (m == NULL || !m->shown) return PSNES_PEDIA_HIT_NONE;
    more = m->stage == PSNES_QUIZ_ANSWERS ? m->n > PSNES_PEDIA_ROWS : m->nlines > PSNES_PEDIA_ROWS;
    if (more && x >= BUTTON_X && x < BUTTON_X + 16) {
        if (py >= LINE_Y && py < LINE_Y + 16) return PSNES_PEDIA_HIT_UP;
        if (py >= LINE_Y + 80 && py < LINE_Y + 96) return PSNES_PEDIA_HIT_DOWN;
    }
    if (m->stage != PSNES_QUIZ_ANSWERS) return PSNES_PEDIA_HIT_PAGE;
    if (x < LINE_X || x >= BUTTON_X || py < LINE_Y || py >= LINE_Y + 16 * PSNES_PEDIA_ROWS) return PSNES_PEDIA_HIT_NONE;
    k = m->top + (py - LINE_Y) / 16;
    if (k >= m->n) return PSNES_PEDIA_HIT_NONE;
    if (arg != NULL) *arg = k;
    return PSNES_PEDIA_HIT_LINE;
}
