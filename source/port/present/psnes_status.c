/*
 * psnes_status.c - the SNES graphics' Status window (psnes_status.h; docs/snes-graphics-record.md 16).
 *
 * The content is observed as the Amiga graphics observe it (pamiga_play.c): between DrawStatusCivPanels' entry and
 * its exit the texts drawn into the status port's bitmap (g_statusBackPort's, 12D8:459A) are the info panel's lines,
 * the DrawTile calls outside DrawMiniPalace its research and warming signs (their shapes' steps in
 * g_statusIconShapes); between DrawUnitInfoPanel's entry and its exit the texts are the unit panel's lines and the
 * DrawUnitAt calls its units (the records read at the call).  Each panel's content replaces the last at its
 * function's exit.  The window is drawn into its own client image (the panels from the client's size, as the core's
 * Get*Rect place them), then into the frame over its visible region less the exclusions, as the map is
 * (psnes_play.c).  The status bar's entries are read from the cartridge (C4:1B34, 4 bits a pixel, colour numbers of
 * the play screen's palette 0); its colours are the dumps' CGRAM words as XRGB (the analysis viewer,
 * build/snes-analysis/emu), no cartridge bytes here.  Nothing of the core or the emulation is written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "host.h"
#include "map/pmap.h"
#include "pamiga_core.h"
#include "psnes_menu.h"
#include "psnes_names.h"
#include "psnes_play.h"
#include "psnes_status.h"
#include "w16_obs.h"

#define TILES 0x041B34u                 /* C4:1B34: the play screen's BG1 entries 10h..3Fh (32 bytes each) */
#define T_POINT 0x18u                   /* the decimal point (rows 5, 6; its shadow 7) */
#define T_DIGIT_TOP 0x20u               /* a big digit d: rows 6, 7 of entry 20h + d over entry 30h + d */
#define T_DIGIT 0x30u
#define T_BC 0x2Au                      /* small capitals B, C (2Ah, 2Bh), A, D (3Ah, 3Bh): rows 0..6, shadow 7 */
#define T_AD 0x3Au
#define T_BULB_TOP 0x2Cu                /* the research bulb: rows 1..7 of 2Ch over 3Ch */
#define T_BULB 0x3Cu
#define T_PEOPLE 0x2Eu                  /* the population sign */
#define T_GOLD 0x2Fu                    /* the gold sign */
#define CLEAR 0x0189u                   /* colours left (the box's fill: 0, 3, 7, 8) */
#define C_BACK 0x00292129u              /* the play screen's surround of the map */
#define FRAME 4                         /* a box's frame outside the core's sunken border */
#define CELL_UP 3                       /* a glyph cell's top above the core's text origin (capitals on rows 3..13:
                                           the info panel's three lines inside its fill with a pixel to spare) */
#define PITCH 8
#define SPACE_PROP 4
#define EXCL_MAX 16
#define VA_STATUS_BACK_BMP 0x12D8459Au  /* g_statusBackPort (12D8:4580) +1Ah: its graf's bitmap */

/* the status bar's colour numbers as XRGB (palette 0 of a play dump: 4..6 the frame's grays, 9..B and F black, C..E
 * the bulb's gold) */
static const uint32_t k_rgb[16] = {
    0u,          PSNES_MENU_INK, PSNES_MENU_SHADOW, PSNES_MENU_FILL, 0x00847B8Cu, 0x00635A6Bu, 0x0042314Au, 0u,
    0u,          0x00000000u,    0x00000000u,       0x00000000u,     0x00E7BD00u, 0x00845A00u, 0x00EFC608u, 0u,
};

typedef struct Pen {
    PresentFrame *f;
    const uint8_t *rom;
    PresentRect clip;
} Pen;

static void put(const Pen *p, int32_t x, int32_t y, uint32_t c)
{
    if (x < p->clip.l || y < p->clip.t || x >= p->clip.r || y >= p->clip.b) return;
    if (x < 0 || y < 0 || x >= p->f->w || y >= p->f->h) return;
    p->f->px[(size_t)y * (size_t)p->f->w + (size_t)x] = c;
}

/* entry t's rows r0..r1 - 1 at (x, y) (row r0 at y), the box's fill left */
static void tile(const Pen *p, unsigned t, unsigned r0, unsigned r1, int32_t x, int32_t y)
{
    const uint8_t *d = p->rom + TILES + (uint32_t)(t - 0x10u) * 32u;
    unsigned r, c;
    for (r = r0; r < r1; r++)
        for (c = 0; c < 8u; c++) {
            unsigned s = 7u - c;
            unsigned v = ((d[2u * r] >> s) & 1u) | ((d[2u * r + 1u] >> s) & 1u) << 1 |
                         ((d[16u + 2u * r] >> s) & 1u) << 2 | ((d[17u + 2u * r] >> s) & 1u) << 3;
            if (!(CLEAR >> v & 1u)) put(p, x + (int32_t)c, y + (int32_t)(r - r0), k_rgb[v]);
        }
}

static int digit(char c)
{
    return c >= '0' && c <= '9';
}

static int letter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

/* 1 when s[i] begins the era of a year ("3540 BC", "1500 AD": the core's AppendGameYearText) */
static int era(const char *s, size_t i)
{
    return i >= 2u && s[i - 1u] == ' ' && digit(s[i - 2u]) &&
           ((s[i] == 'B' && s[i + 1u] == 'C') || (s[i] == 'A' && s[i + 1u] == 'D')) && !letter(s[i + 2u]);
}

/* the status bar's entry for s[i] (its place in the line: big digits, the era, the point, the signs), 0: the font's */
static unsigned entry(const char *s, size_t i)
{
    char c = s[i];
    if (digit(c)) return T_DIGIT + (unsigned)(c - '0');
    if (c == '.' && i > 0u && digit(s[i - 1u]) && digit(s[i + 1u])) return T_POINT;
    if (c == '#') return T_PEOPLE;
    if (c == '$') return T_GOLD;
    if (era(s, i)) return c == 'B' ? T_BC : T_AD;
    if (i > 0u && era(s, i - 1u)) return (c == 'C' ? T_BC : T_AD) + 1u;
    return 0u;
}

static int glyph_span(const uint8_t *rom, unsigned code, int *first, int *last)
{
    unsigned c, r;
    *first = 0;
    *last = -1;
    for (c = 0; code != 0u && c < 8u; c++)
        for (r = 0; r < 16u; r++)
            if (psnes_glyph_px(rom, code, c, r) != 0u) {
                if (*last < 0) *first = (int)c;
                *last = (int)c;
                break;
            }
    return *last >= 0;
}

static int32_t advance(const uint8_t *rom, const char *s, size_t i, int prop)
{
    int first, last;
    if (!prop || entry(s, i) != 0u) return PITCH;
    return glyph_span(rom, psnes_font_code((unsigned char)s[i]), &first, &last) ? last - first + 2 : SPACE_PROP;
}

/* a line at the core's text origin (x, y): the cell's top CELL_UP above it; the letters closed up (each its inked
 * columns and one blank) when the edition's advance would leave the panel */
static void line(const Pen *p, const PsnesStatusLine *l)
{
    const char *s = l->s;
    int32_t x = l->x, y = l->y - CELL_UP, w = 0;
    size_t i;
    int prop;
    for (i = 0; s[i] != '\0'; i++) w += advance(p->rom, s, i, 0);
    prop = x + w > p->clip.r;
    for (i = 0; s[i] != '\0'; i++) {
        unsigned t = entry(s, i);
        if (t >= T_DIGIT && t <= T_DIGIT + 9u) {
            tile(p, t - T_DIGIT + T_DIGIT_TOP, 6u, 8u, x, y + 5);
            tile(p, t, 0u, 8u, x, y + 7);
        } else if (t != 0u) {
            tile(p, t, 0u, 8u, x, y + 7);
        } else {
            unsigned code = psnes_font_code((unsigned char)s[i]), c, r;
            int first = 0, last = 7;
            if (prop) (void)glyph_span(p->rom, code, &first, &last);
            for (r = 0; code != 0u && r < 16u; r++)
                for (c = 0; c < 8u; c++) {
                    unsigned v = psnes_glyph_px(p->rom, code, c, r);
                    if (v != 0u)
                        put(p, x + (int32_t)c - first, y + (int32_t)r, v == 1u ? PSNES_MENU_INK : PSNES_MENU_SHADOW);
                }
        }
        x += advance(p->rom, s, i, prop);
    }
}

void psnes_status_rects(int32_t cw, int32_t ch, PresentRect *palace, PresentRect *info, PresentRect *unit)
{
    int32_t di = (cw - 140) / 2, si = (ch - 240) / 4;  /* IDIV: toward zero, as C's */
    if (si > 10) si = 10;
    if (si < 0) si = 0;
    /* SetRect, then InflateRect by -1 */
    palace->l = di;
    palace->t = si + 1;
    palace->r = cw - di - 1;
    palace->b = si + 29;
    info->l = di;
    info->t = 2 * si + 31;
    info->r = cw - di - 1;
    info->b = 2 * si + 69;
    unit->l = di;
    unit->t = 3 * si + 71;
    unit->r = cw - di - 1;
    unit->b = ch - si - 1;
}

/* the core's pixels of r (cw wide images); keep: a colour not copied (none: ~0) */
static void copy(uint32_t *px, const uint32_t *core, int32_t cw, int32_t ch, PresentRect r, uint32_t keep)
{
    int32_t x, y;
    present_rect_clip(&r, cw, ch);
    for (y = r.t; y < r.b; y++)
        for (x = r.l; x < r.r; x++) {
            size_t at = (size_t)y * (size_t)cw + (size_t)x;
            if (core[at] != keep) px[at] = core[at];
        }
}

/* the box round panel r (its border lines at r.r and r.b included): the box's fill is the core's [l + 1, r) */
static PresentRect around(const PresentRect *r)
{
    PresentRect b;
    b.l = r->l - FRAME;
    b.t = r->t - FRAME;
    b.r = r->r + 1 + FRAME;
    b.b = r->b + 1 + FRAME;
    return b;
}

static PresentRect inside(const PresentRect *r)
{
    PresentRect b = *r;
    b.l++;
    b.t++;
    return b;
}

static PresentRect whole(const PresentRect *r)
{
    PresentRect b = *r;
    b.r++;
    b.b++;
    return b;
}

void psnes_status_draw(uint32_t *px, int32_t cw, int32_t ch, const PsnesStatusModel *m, const PsnesMapArt *a,
                       const uint8_t *rom, const uint32_t *core)
{
    PresentFrame f;
    PresentRect palace, info, unit, r;
    Pen p;
    size_t i;
    int k;
    if (px == NULL || core == NULL || cw < 1 || ch < 1) return;
    memset(&p, 0, sizeof p);
    f.w = cw;
    f.h = ch;
    f.px = px;
    memset(&f.damage, 0, sizeof f.damage);
    p.f = &f;
    p.rom = rom;
    psnes_status_rects(cw, ch, &palace, &info, &unit);
    for (i = 0; i < (size_t)cw * (size_t)ch; i++) px[i] = C_BACK;
    if (!m->civ.valid) {
        copy(px, core, cw, ch, whole(&palace), ~0u);
        copy(px, core, cw, ch, whole(&info), ~0u);
    } else {
        uint32_t fill;
        r = around(&palace);
        psnes_menu_box(&f, &r);
        copy(px, core, cw, ch, inside(&palace), ~0u);
        r = around(&info);
        psnes_menu_box(&f, &r);
        p.clip = inside(&info);
        for (k = 0; k < m->civ.n && k < PSNES_STATUS_CIV_LINES; k++) line(&p, &m->civ.line[k]);
        if (m->civ.research >= 0) {
            tile(&p, T_BULB_TOP, 1u, 8u, m->civ.rx + 4, m->civ.ry);
            tile(&p, T_BULB, 0u, 8u, m->civ.rx + 4, m->civ.ry + 7);
        }
        /* the warming sign: the core's pixels less its panel's fill (at the panel's last inner pixel) */
        fill = info.r - 1 >= 0 && info.r - 1 < cw && info.b - 1 >= 0 && info.b - 1 < ch
                   ? core[(size_t)(info.b - 1) * (size_t)cw + (size_t)(info.r - 1)]
                   : ~0u;
        if (m->civ.warming >= 0) {
            r.l = m->civ.wx;
            r.t = m->civ.wy;
            r.r = r.l + 16;
            r.b = r.t + 16;
            if (r.l < p.clip.l) r.l = p.clip.l;
            if (r.t < p.clip.t) r.t = p.clip.t;
            if (r.r > p.clip.r) r.r = p.clip.r;
            if (r.b > p.clip.b) r.b = p.clip.b;
            copy(px, core, cw, ch, r, fill);
        }
    }
    if (!m->unit.valid) {
        copy(px, core, cw, ch, whole(&unit), ~0u);
        return;
    }
    r = around(&unit);
    psnes_menu_box(&f, &r);
    p.clip = inside(&unit);
    for (k = 0; k < m->unit.n && k < PSNES_STATUS_UNIT_LINES; k++) line(&p, &m->unit.line[k]);
    for (k = 0; a != NULL && k < m->unit.nicon && k < PSNES_STATUS_ICONS; k++) {
        const PsnesStatusIcon *u = &m->unit.icon[k];
        uint8_t idx[PSNES_SQ * PSNES_SQ];
        int32_t x, y;
        memset(idx, 0, sizeof idx);
        if (!psnes_map_unit(a, u->civ, u->type, u->flags, 0, idx)) continue;
        for (y = 0; y < 2 * PSNES_SQ; y++)
            for (x = 0; x < 2 * PSNES_SQ; x++) {
                uint8_t v = idx[(y >> 1) * PSNES_SQ + (x >> 1)];
                if (v != 0u) put(&p, u->x + x, u->y + y, a->rgb[v]);
            }
    }
}

#if CIV_OBSERVER
static struct {
    PsnesStatusModel now, next;         /* the content shown; the one being observed */
    int civ_open, unit_open, palace_open, icon_open;
    uint16_t bmp;
    uint32_t gen, drawn_gen;
    int force;
    uint16_t hwnd;                      /* the window as last drawn */
    int32_t cx, cy, cw, ch;
    int nvis, nexcl;
    W16Rect vis[W16_RGN_MAX];
    PresentRect excl[EXCL_MAX];
    uint32_t *px, *core;                /* the client's image and the core's client pixels, cw x ch */
    int32_t pw, ph;
} s;

static int arg(const ObsProbe *p, unsigned i)
{
    return w16q_arg16(p, i);
}

void psnes_status_clear(void)
{
    memset(&s.now, 0, sizeof s.now);
    memset(&s.next, 0, sizeof s.next);
    s.civ_open = s.unit_open = s.palace_open = s.icon_open = 0;
    s.bmp = 0u;
    s.gen++;
    s.force = 1;
}

void psnes_status_force(void)
{
    s.force = 1;
}

void psnes_status_free(void)
{
    if (s.px != NULL) host_free(s.px);
    if (s.core != NULL) host_free(s.core);
    s.px = s.core = NULL;
    s.pw = s.ph = 0;
    s.force = 1;
}

void psnes_status_event(const ObsEvent *e)
{
    const ObsDraw *d;
    PsnesStatusLine *l;
    uint8_t raw[128];
    uint32_t n;
    int *count, max;
    if (e == NULL || e->type != OBS_DRAW || (d = e->u.draw) == NULL ||
        (d->op != OBS_OP_TEXTOUT && d->op != OBS_OP_DRAWTEXT) || d->screen || s.bmp == 0u || d->hbmp != s.bmp ||
        s.icon_open || s.palace_open)
        return;
    if (s.unit_open) {
        count = &s.next.unit.n;
        max = PSNES_STATUS_UNIT_LINES;
        l = &s.next.unit.line[*count < max ? *count : 0];
    } else if (s.civ_open) {
        count = &s.next.civ.n;
        max = PSNES_STATUS_CIV_LINES;
        l = &s.next.civ.line[*count < max ? *count : 0];
    } else {
        return;
    }
    if (*count >= max) return;
    n = d->text_len < sizeof raw ? d->text_len : (uint32_t)sizeof raw;
    n = w16q_read(d->text_vptr, raw, n);
    (void)psnes_fold(raw, n, (uint8_t *)l->s, sizeof l->s);
    l->x = d->op == OBS_OP_TEXTOUT ? d->x : d->rect.l;
    l->y = d->op == OBS_OP_TEXTOUT ? d->y : d->rect.t;
    (*count)++;
}

void psnes_status_probe(const ObsProbe *p)
{
    if (p->phase == OBS_ENTER) {
        if (p->id == OBS_P_DrawStatusCivPanels) {
            memset(&s.next.civ, 0, sizeof s.next.civ);
            s.next.civ.research = s.next.civ.warming = -1;
            s.civ_open++;
            s.bmp = (uint16_t)core_word(VA_STATUS_BACK_BMP, NULL);
        } else if (p->id == OBS_P_DrawUnitInfoPanel) {
            memset(&s.next.unit, 0, sizeof s.next.unit);
            s.unit_open++;
            s.bmp = (uint16_t)core_word(VA_STATUS_BACK_BMP, NULL);
        } else if (p->id == OBS_P_DrawMiniPalace) {
            s.palace_open++;
        } else if (p->id == OBS_P_DrawUnitAt) {
            int civ = arg(p, 0), unit = arg(p, 1), k = s.next.unit.nicon;
            uint8_t rec[12];
            s.icon_open++;
            if (s.unit_open && k < PSNES_STATUS_ICONS && civ >= 0 && civ < 8 && unit >= 0 && unit < 128 &&
                w16q_read((vptr_t)(PA_g_units + 1536u * (unsigned)civ + 12u * (unsigned)unit), rec, 12) == 12) {
                PsnesStatusIcon *u = &s.next.unit.icon[k];
                u->civ = (uint8_t)civ;
                u->type = rec[3];
                u->flags = rec[0];
                u->x = (int16_t)arg(p, 2);
                u->y = (int16_t)arg(p, 3);
                s.next.unit.nicon++;
            }
        } else if (p->id == OBS_P_DrawTile && s.civ_open && !s.unit_open && !s.palace_open) {
            uint16_t h = (uint16_t)arg(p, 0);
            unsigned i;
            for (i = 0; h != 0u && i < 8u; i++)
                if ((uint16_t)core_word(PA_g_statusIconShapes + 2u * i, NULL) == h) break;
            if (h != 0u && i < 4u) {
                s.next.civ.research = (int)i;
                s.next.civ.rx = (int16_t)arg(p, 3);
                s.next.civ.ry = (int16_t)arg(p, 4);
            } else if (h != 0u && i < 8u) {
                s.next.civ.warming = (int)i - 4;
                s.next.civ.wx = (int16_t)arg(p, 3);
                s.next.civ.wy = (int16_t)arg(p, 4);
            }
        }
    } else if (p->phase == OBS_EXIT) {
        if (p->id == OBS_P_DrawStatusCivPanels) {
            OBS_AT_EXIT(OBS_P_DrawStatusCivPanels);
            if (s.civ_open) s.civ_open--;
            s.next.civ.valid = 1;
            s.now.civ = s.next.civ;
            s.gen++;
        } else if (p->id == OBS_P_DrawUnitInfoPanel) {
            OBS_AT_EXIT(OBS_P_DrawUnitInfoPanel);
            if (s.unit_open) s.unit_open--;
            s.next.unit.valid = 1;
            s.now.unit = s.next.unit;
            s.gen++;
        } else if (p->id == OBS_P_DrawMiniPalace) {
            OBS_AT_EXIT(OBS_P_DrawMiniPalace);
            if (s.palace_open) s.palace_open--;
        } else if (p->id == OBS_P_DrawUnitAt) {
            OBS_AT_EXIT(OBS_P_DrawUnitAt);
            if (s.icon_open) s.icon_open--;
        }
    }
}

static int meets(const PresentRect *a, const PresentRect *b)
{
    return a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b;
}

static int excluded(int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < s.nexcl; i++)
        if (x >= s.excl[i].l && x < s.excl[i].r && y >= s.excl[i].t && y < s.excl[i].b) return 1;
    return 0;
}

int psnes_status_update(PresentFrame *f, const PsnesMapArt *a, const uint8_t *rom, const PresentFrame *core,
                        const PresentRect *dmg)
{
    uint16_t h = (uint16_t)core_word(PA_g_statusWindowPort, NULL);
    W16qWnd w;
    W16qRgn rgn;
    PresentRect client, excl[EXCL_MAX];
    int32_t cx, cy, cw, ch, x, y;
    int nexcl, redraw = s.force, i;
    if (f == NULL || rom == NULL || core == NULL || core->px == NULL) return 0;
    if (h == 0u || !w16q_wnd(h, &w) || !w.shown || (w.style & 0x20000000u) != 0u ||
        (!s.now.civ.valid && !s.now.unit.valid) || w16q_wnd_client_vis(h, &cx, &cy, &rgn) != 0 || rgn.n <= 0) {
        s.hwnd = 0u;
        return 0;
    }
    cw = w.cr.r - w.cr.l;
    ch = w.cr.b - w.cr.t;
    if (cw < 1 || ch < 1) return 0;
    client.l = cx;
    client.t = cy;
    client.r = cx + cw;
    client.b = cy + ch;
    nexcl = pmap_map_exclusions(excl, EXCL_MAX);
    if (nexcl > EXCL_MAX) nexcl = EXCL_MAX;
    if (nexcl < 0) nexcl = 0;
    if (dmg != NULL && !present_rect_empty(dmg) && meets(dmg, &client)) redraw = 1;
    if (h != s.hwnd || cx != s.cx || cy != s.cy || cw != s.cw || ch != s.ch || rgn.n != s.nvis ||
        memcmp(rgn.r, s.vis, (size_t)rgn.n * sizeof rgn.r[0]) != 0 || nexcl != s.nexcl ||
        memcmp(excl, s.excl, (size_t)nexcl * sizeof excl[0]) != 0 || s.gen != s.drawn_gen)
        redraw = 1;
    if (!redraw) return 0;
    if (s.px == NULL || s.pw != cw || s.ph != ch) {
        size_t n = (size_t)cw * (size_t)ch;
        psnes_status_free();
        s.px = (uint32_t *)host_alloc(n * sizeof *s.px);
        s.core = (uint32_t *)host_alloc(n * sizeof *s.core);
        s.pw = cw;
        s.ph = ch;
    }
    s.force = 0;
    s.hwnd = h;
    s.cx = cx;
    s.cy = cy;
    s.cw = cw;
    s.ch = ch;
    s.nvis = rgn.n;
    memcpy(s.vis, rgn.r, (size_t)rgn.n * sizeof rgn.r[0]);
    s.nexcl = nexcl;
    memcpy(s.excl, excl, (size_t)nexcl * sizeof excl[0]);
    s.drawn_gen = s.gen;
    /* the core's client (black where it leaves the frame) */
    for (y = 0; y < ch; y++)
        for (x = 0; x < cw; x++) {
            int32_t fx = cx + x, fy = cy + y;
            uint32_t v = 0u;
            if (fx >= 0 && fy >= 0 && fx < core->w && fy < core->h)
                v = core->px[(size_t)fy * (size_t)core->w + (size_t)fx];
            s.core[(size_t)y * (size_t)cw + (size_t)x] = v;
        }
    psnes_status_draw(s.px, cw, ch, &s.now, a, rom, s.core);
    for (i = 0; i < rgn.n; i++) {
        PresentRect r;
        r.l = rgn.r[i].l;
        r.t = rgn.r[i].t;
        r.r = rgn.r[i].r;
        r.b = rgn.r[i].b;
        if (r.l < client.l) r.l = client.l;
        if (r.t < client.t) r.t = client.t;
        if (r.r > client.r) r.r = client.r;
        if (r.b > client.b) r.b = client.b;
        present_rect_clip(&r, f->w, f->h);
        if (present_rect_empty(&r)) continue;
        for (y = r.t; y < r.b; y++) {
            const uint32_t *src = s.px + (size_t)(y - cy) * (size_t)cw;
            uint32_t *dst = f->px + (size_t)y * (size_t)f->w;
            for (x = r.l; x < r.r; x++)
                if (s.nexcl == 0 || !excluded(x, y)) dst[x] = src[x - cx];
        }
        present_frame_damage(f, r);
    }
    return 1;
}
#else
void psnes_status_clear(void)
{
}

void psnes_status_force(void)
{
}

void psnes_status_free(void)
{
}

void psnes_status_event(const ObsEvent *e)
{
    (void)e;
}

void psnes_status_probe(const ObsProbe *p)
{
    (void)p;
}

int psnes_status_update(PresentFrame *f, const PsnesMapArt *a, const uint8_t *rom, const PresentFrame *core,
                        const PresentRect *dmg)
{
    (void)f;
    (void)a;
    (void)rom;
    (void)core;
    (void)dmg;
    return 0;
}
#endif
