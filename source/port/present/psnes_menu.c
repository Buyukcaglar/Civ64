/*
 * psnes_menu.c - the SNES graphics' menu bar and menus (psnes_menu.h; docs/snes-graphics-record.md 14).
 *
 * The box is the SNES edition's menu frame (the unit and game menus, VRAM 5800h's BG1 entries 10h corner, 11h edge,
 * 12h side, mirrored at the other sides; their 4 bits a pixel at VRAM 3000h): five rows black, dark, white, darker,
 * dark round a gray-lilac fill, a bolt in each corner.  The letters are the in-game font's (stroke 1, shadow 2) in
 * palette 0's colours, the chosen entry's in palette 1's red, as the edition draws them (dumps of its menus in the
 * analysis viewer, build/snes-analysis/emu).  The colours are the dumps' CGRAM words as XRGB (no cartridge bytes
 * here); the glyphs are read from the cartridge.  Nothing of the core or the emulation is written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "psnes_menu.h"
#include "psnes_play.h"
#include "vm.h"                         /* CIV_OBSERVER */
#include "w16_obs.h"

#define FONT_D2 0x120000u               /* the in-game font: 2 bits a pixel, a glyph two 8 x 8 tiles 16 apart */
#define GLYPH_H 16
#define PITCH 8                         /* the edition's fixed advance */
#define SPACE_PROP 4                    /* a blank's advance where the letters close up */

#define C_FILL PSNES_MENU_FILL          /* palette 0: 3 (the fill) */
#define C_INK PSNES_MENU_INK            /* 1: the letters' stroke */
#define C_SHADOW PSNES_MENU_SHADOW      /* 2: their shadow, the frame's white line */
#define C_GRAY PSNES_MENU_GRAY          /* 4: a grayed entry's stroke */
#define C_DARK PSNES_MENU_DARK          /* 5 */
#define C_DARKER PSNES_MENU_DARKER      /* 6 */
#define C_BLACK 0x00000000u             /* F, and the bolts (9..B) */
#define C_RED PSNES_MENU_RED            /* palette 1: 1 (the chosen entry) */

#define BORDER 5                        /* the frame's rows (outer to inner: black, dark, white, darker, dark) */
#define GAP_FIXED 16                    /* between an item and its accelerator at the edition's advance */
#define TITLE_INSET 4                   /* the first title's letters from the bar's left (the windowless canvas
                                           shows the bar from the map client's left, a few pixels in) */

static const uint32_t edge[BORDER] = {C_BLACK, C_DARK, C_SHADOW, C_DARKER, C_DARK};

/* entry 10h's 8 x 8 (the top-left corner): F black, 5 dark, 2 white, 6 darker, 3 fill, 9..B the bolt */
static const char *const corner[8] = {
    "FFFFFFFF",
    "F5555555",
    "F5222222",
    "F52BA236",
    "F52A9236",
    "F5222356",
    "F5233565",
    "F5266653",
};

/* a check mark and a popup item's triangle (1: ink) */
static const char *const check[6] = {"......1", ".....11", "1...11.", "11.11..", ".111...", "..1...."};
static const char *const arrow[7] = {"1...", "11..", "111.", "1111", "111.", "11..", "1..."};

static uint32_t corner_rgb(char c)
{
    switch (c) {
    case '5': return C_DARK;
    case '2': return C_SHADOW;
    case '6': return C_DARKER;
    case '3': return C_FILL;
    default: return C_BLACK;
    }
}

static void put(PresentFrame *f, const PresentRect *clip, int32_t x, int32_t y, uint32_t c)
{
    if (x < 0 || y < 0 || x >= f->w || y >= f->h) return;
    if (clip != NULL && (x < clip->l || x >= clip->r || y < clip->t || y >= clip->b)) return;
    f->px[(size_t)y * (size_t)f->w + (size_t)x] = c;
}

static void fill_in(PresentFrame *f, const PresentRect *clip, int32_t l, int32_t t, int32_t r, int32_t b, uint32_t c)
{
    int32_t x, y;
    if (clip != NULL) {
        if (l < clip->l) l = clip->l;
        if (t < clip->t) t = clip->t;
        if (r > clip->r) r = clip->r;
        if (b > clip->b) b = clip->b;
    }
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > f->w) r = f->w;
    if (b > f->h) b = f->h;
    for (y = t; y < b; y++)
        for (x = l; x < r; x++) f->px[(size_t)y * (size_t)f->w + (size_t)x] = c;
}

static void fill(PresentFrame *f, int32_t l, int32_t t, int32_t r, int32_t b, uint32_t c)
{
    fill_in(f, NULL, l, t, r, b, c);
}

/* the glyph of code's pixel (col, row): 0 blank, 1 stroke, 2 shadow, 3 (unused) */
unsigned psnes_glyph_px(const uint8_t *rom, unsigned code, unsigned col, unsigned row)
{
    unsigned top = (code / 16u) * 32u + code % 16u, half = row / 8u, r = row % 8u, sh = 7u - col;
    const uint8_t *src = rom + FONT_D2 + (top + half * 16u) * 16u;
    return ((src[2u * r] >> sh) & 1u) | ((src[2u * r + 1u] >> sh) & 1u) << 1;
}

/* the glyph's first and last inked columns (0, -1: none) */
static void glyph_span(const uint8_t *rom, unsigned code, int *first, int *last)
{
    unsigned c, r;
    *first = 0;
    *last = -1;
    if (code == 0u) return;
    for (c = 0; c < 8u; c++)
        for (r = 0; r < (unsigned)GLYPH_H; r++)
            if (psnes_glyph_px(rom, code, c, r) != 0u) {
                if (*last < 0) *first = (int)c;
                *last = (int)c;
                break;
            }
}

/* a character's advance: the edition's 8, or (prop) its inked columns and one blank */
static int advance(const uint8_t *rom, int ch, int prop)
{
    unsigned code = psnes_font_code(ch);
    int first, last;
    if (!prop) return PITCH;
    glyph_span(rom, code, &first, &last);
    return last < 0 ? SPACE_PROP : last - first + 2;
}

static int32_t text_w(const uint8_t *rom, const char *s, int prop)
{
    int32_t w = 0;
    for (; *s != '\0'; s++) w += advance(rom, (unsigned char)*s, prop);
    return w;
}

/* s at (x, y) in ink with its shadow, the mnemonic's letter underlined, clipped to clip */
static void text(PresentFrame *f, const uint8_t *rom, const char *s, int32_t x, int32_t y, uint32_t ink,
                 uint32_t shadow, int prop, int mnemonic, const PresentRect *clip)
{
    int i;
    for (i = 0; s[i] != '\0'; i++) {
        unsigned code = psnes_font_code((unsigned char)s[i]), c, r;
        int first = 0, last = 7;
        if (prop) glyph_span(rom, code, &first, &last);
        if (code != 0u)
            for (r = 0; r < (unsigned)GLYPH_H; r++)
                for (c = 0; c < 8u; c++) {
                    unsigned v = psnes_glyph_px(rom, code, c, r);
                    if (v != 0u) put(f, clip, x + (int32_t)c - first, y + (int32_t)r, v == 1u ? ink : shadow);
                }
        if (i == mnemonic && code != 0u) {
            int32_t u;
            if (!prop) glyph_span(rom, code, &first, &last);
            for (u = first; u <= last; u++) put(f, clip, x + u - (prop ? first : 0), y + GLYPH_H - 1, ink);
        }
        x += advance(rom, (unsigned char)s[i], prop);
    }
}

static void pattern(PresentFrame *f, const char *const *rows, int nrows, int32_t x, int32_t y, uint32_t ink,
                    const PresentRect *clip)
{
    int r, c;
    for (r = 0; r < nrows; r++)
        for (c = 0; rows[r][c] != '\0'; c++)
            if (rows[r][c] == '1') put(f, clip, x + c, y + r, ink);
}

/* the edition's menu box over r (its frame, then the fill) inside clip */
void psnes_menu_box_in(PresentFrame *f, const PresentRect *r, const PresentRect *clip)
{
    int32_t w = r->r - r->l, h = r->b - r->t, k, x, y;
    if (w < 16 || h < 16) {
        fill_in(f, clip, r->l, r->t, r->r, r->b, C_FILL);
        return;
    }
    fill_in(f, clip, r->l + BORDER, r->t + BORDER, r->r - BORDER, r->b - BORDER, C_FILL);
    for (k = 0; k < BORDER; k++) {
        fill_in(f, clip, r->l + 8, r->t + k, r->r - 8, r->t + k + 1, edge[k]);
        fill_in(f, clip, r->l + 8, r->b - 1 - k, r->r - 8, r->b - k, edge[k]);
        fill_in(f, clip, r->l + k, r->t + 8, r->l + k + 1, r->b - 8, edge[k]);
        fill_in(f, clip, r->r - 1 - k, r->t + 8, r->r - k, r->b - 8, edge[k]);
    }
    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++) {
            uint32_t c = corner_rgb(corner[y][x]);
            put(f, clip, r->l + x, r->t + y, c);
            put(f, clip, r->r - 1 - x, r->t + y, c);
            put(f, clip, r->l + x, r->b - 1 - y, c);
            put(f, clip, r->r - 1 - x, r->b - 1 - y, c);
        }
}

void psnes_menu_box(PresentFrame *f, const PresentRect *r)
{
    psnes_menu_box_in(f, r, NULL);
}

/* the bar over its visible part v */
static void draw_bar(PresentFrame *f, const uint8_t *rom, const PsnesMenuModel *m, const PresentRect *v)
{
    const PresentRect *b = &m->bar;
    int32_t y = b->t + (b->b - b->t - GLYPH_H) / 2;
    int i;
    if (y < b->t) y = b->t;
    fill_in(f, v, b->l, b->t, b->r, b->b, C_FILL);
    fill_in(f, v, b->l, b->t, b->r, b->t + 1, C_SHADOW);
    fill_in(f, v, b->l, b->b - 2, b->r, b->b - 1, C_DARK);
    fill_in(f, v, b->l, b->b - 1, b->r, b->b, C_BLACK);
    for (i = 0; i < m->ntitles; i++) {
        const PsnesMenuItem *t = &m->title[i];
        int32_t w = text_w(rom, t->text, 0), x = (t->r.l + t->r.r - w) / 2;
        uint32_t ink = i == m->sel ? C_RED : (t->flags & PSNES_MF_GRAYED) != 0u ? C_GRAY : C_INK;
        if (i == 0 && x < b->l + TITLE_INSET) x = b->l + TITLE_INSET;
        text(f, rom, t->text, x, y, ink, C_SHADOW, 0, t->mnemonic, v);
    }
}

/* a row's middle: the core's rows (frame top + 1 .. bottom - 1) spread over the box's inside, so that the first and
 * the last rows' letters clear its frame */
static int32_t row_mid(const PsnesMenuPopup *p, const PresentRect *r)
{
    int32_t core_t = p->frame.t + 1, core_h = p->frame.b - p->frame.t - 2;
    int32_t in_t = p->frame.t + BORDER, in_h = p->frame.b - p->frame.t - 2 * BORDER;
    int64_t mid2 = (int64_t)r->t + r->b - 2 * (int64_t)core_t;
    if (core_h <= 0 || in_h <= 0) return (r->t + r->b) / 2;
    return in_t + (int32_t)(mid2 * in_h / (2 * (int64_t)core_h));
}

static void draw_popup(PresentFrame *f, const uint8_t *rom, const PsnesMenuPopup *p)
{
    PresentRect in = p->frame;
    int32_t left, right, wl = 0, wa = 0;
    int i, checks = 0, subs = 0, prop;
    in.l += BORDER;
    in.r -= BORDER;
    in.t += BORDER;
    in.b -= BORDER;
    psnes_menu_box(f, &p->frame);
    for (i = 0; i < p->n; i++) {
        checks |= (p->item[i].flags & PSNES_MF_CHECKED) != 0u;
        subs |= (p->item[i].flags & PSNES_MF_POPUP) != 0u;
    }
    left = in.l + (checks ? 12 : 3);
    right = in.r - 3 - (subs ? 8 : 0);
    /* the edition's advance where every row fits, else the letters closed up */
    for (prop = 0; prop < 2; prop++) {
        wl = wa = 0;
        for (i = 0; i < p->n; i++) {
            int32_t a = text_w(rom, p->item[i].text, prop), b = text_w(rom, p->item[i].accel, prop);
            if (a > wl) wl = a;
            if (b > wa) wa = b;
        }
        if (left + wl + (wa > 0 ? (prop ? PITCH : GAP_FIXED) + wa : 0) <= right) break;
    }
    if (prop > 1) prop = 1;
    for (i = 0; i < p->n; i++) {
        const PsnesMenuItem *it = &p->item[i];
        int32_t mid = row_mid(p, &it->r), y = mid - GLYPH_H / 2 - 1;   /* the letters' rows 3..14 about mid */
        int grayed = (it->flags & PSNES_MF_GRAYED) != 0u;
        uint32_t ink = i == p->sel ? C_RED : grayed ? C_GRAY : C_INK;
        uint32_t shadow = i == p->sel && grayed ? C_FILL : C_SHADOW;
        if ((it->flags & PSNES_MF_SEPARATOR) != 0u) {
            fill(f, in.l + 2, mid - 1, in.r - 2, mid, C_DARK);
            fill(f, in.l + 2, mid, in.r - 2, mid + 1, C_SHADOW);
            continue;
        }
        if ((it->flags & PSNES_MF_CHECKED) != 0u) {
            pattern(f, check, 6, in.l + 3, mid - 2, C_SHADOW, &in);
            pattern(f, check, 6, in.l + 2, mid - 3, ink, &in);
        }
        text(f, rom, it->text, left, y, ink, shadow, prop, it->mnemonic, &in);
        if (it->accel[0] != '\0')
            text(f, rom, it->accel, right - text_w(rom, it->accel, prop), y, ink, shadow, prop, -1, &in);
        if ((it->flags & PSNES_MF_POPUP) != 0u) {
            pattern(f, arrow, 7, in.r - 8, mid - 2, C_SHADOW, &in);
            pattern(f, arrow, 7, in.r - 9, mid - 3, ink, &in);
        }
    }
}

void psnes_menu_draw(PresentFrame *f, const uint8_t *rom, const PsnesMenuModel *m)
{
    int i;
    if (f == NULL || f->px == NULL || rom == NULL || m == NULL) return;
    for (i = 0; !present_rect_empty(&m->bar) && i < m->nbarvis && i < PSNES_MENU_BARVIS; i++)
        draw_bar(f, rom, m, &m->barvis[i]);
    for (i = 0; i < m->npop && i < PSNES_MENU_POPUPS; i++) draw_popup(f, rom, &m->pop[i]);
}

int psnes_menu_rects(const PsnesMenuModel *m, PresentRect *out, int max)
{
    int n = 0, i;
    if (m == NULL) return 0;
    if (!present_rect_empty(&m->bar) && n < max) out[n++] = m->bar;
    for (i = 0; i < m->npop && i < PSNES_MENU_POPUPS && n < max; i++) out[n++] = m->pop[i].frame;
    return n;
}

#if CIV_OBSERVER
static PresentRect rect_of(const W16Rect *r)
{
    PresentRect o;
    o.l = r->l;
    o.t = r->t;
    o.r = r->r;
    o.b = r->b;
    return o;
}

static void item_of(PsnesMenuItem *o, const W16qMenuItem *it)
{
    const char *tab = strchr(it->raw, '\t');
    size_t n;
    o->flags = it->flags;
    o->mnemonic = it->mnemonic;
    n = strlen(it->text);
    if (n >= sizeof o->text) n = sizeof o->text - 1u;
    memcpy(o->text, it->text, n);
    if (tab != NULL) {
        n = strlen(tab + 1);
        if (n >= sizeof o->accel) n = sizeof o->accel - 1u;
        memcpy(o->accel, tab + 1, n);
    }
    if (it->has_rect) o->r = rect_of(&it->rect);
}
#endif

int psnes_menu_read(PsnesMenuModel *m, uint16_t hwnd)
{
#if CIV_OBSERVER
    static W16qRgn vis;
    W16Rect bar, items[PSNES_MENU_TITLES];
    W16qMenu st;
    W16qMenuItem it;
    uint16_t hm = 0u;
    int n, i, k, open;
    memset(m, 0, sizeof *m);
    m->sel = -1;
    if (hwnd == 0u || (n = w16q_menu_bar(hwnd, &hm, &bar, items, PSNES_MENU_TITLES)) <= 0) return 0;
    m->bar = rect_of(&bar);
    if (w16q_wnd_vis(hwnd, &vis) == 0 && vis.n <= PSNES_MENU_BARVIS)
        for (i = 0; i < vis.n; i++) {
            PresentRect r = rect_of(&vis.r[i]);
            if (r.l < m->bar.l) r.l = m->bar.l;
            if (r.t < m->bar.t) r.t = m->bar.t;
            if (r.r > m->bar.r) r.r = m->bar.r;
            if (r.b > m->bar.b) r.b = m->bar.b;
            if (!present_rect_empty(&r)) m->barvis[m->nbarvis++] = r;
        }
    for (i = 0; i < n && i < PSNES_MENU_TITLES; i++) {
        if (!w16q_menu_item(hm, i, &it)) break;
        item_of(&m->title[i], &it);
        m->title[i].r = rect_of(&items[i]);
    }
    m->ntitles = i;
    open = w16q_menu_state(&st) == 1 && st.hwnd == hwnd;
    /* the highlighted title by its rectangle (the loop's position need not be the bar's: pamiga_bar_selected) */
    for (i = 0; open && st.lv[0].hmenu == hm && !st.lv[0].sys && st.lv[0].sel >= 0 && i < m->ntitles; i++)
        if (items[i].l == st.lv[0].sel_rect.l && items[i].r == st.lv[0].sel_rect.r) m->sel = i;
    for (k = 1; open && k <= st.depth && k < W16Q_MENU_LEVELS && m->npop < PSNES_MENU_POPUPS; k++) {
        PsnesMenuPopup *p = &m->pop[m->npop];
        if (st.lv[k].sys) break;                /* the system menu: the core's */
        p->frame = rect_of(&st.lv[k].frame);
        p->sel = st.lv[k].sel;
        for (i = 0; i < st.lv[k].n && i < PSNES_MENU_ITEMS; i++) {
            if (!w16q_menu_item(st.lv[k].hmenu, i, &it) || !it.has_rect) break;
            item_of(&p->item[i], &it);
        }
        p->n = i;
        m->npop++;
    }
    return 1;
#else
    memset(m, 0, sizeof *m);
    m->sel = -1;
    (void)hwnd;
    return 0;
#endif
}
