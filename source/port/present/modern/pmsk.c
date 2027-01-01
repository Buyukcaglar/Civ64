/*
 * pmsk.c - the Modern graphics' game-style overlays (MODERN-19; pmsk.h, docs/modern-style-conformance-20261103.md).
 *
 * The art: the pack's `startup` section, roles "style/..." (gen/modern/make_style.py, build_pack.py):
 *   style/menubar, style/sidebar, style/water   textures (tiled in host pixels from the element's corner)
 *   style/menu-icon/0..7                        the menu bar's icons by the menu's position (File .. Help)
 *   style/hourglass, style/coins                the Status panel's icons (science: the core's own research bulb,
 *                                               pic200/icon/status/research_N, the user's decision D5)
 *   style/laurel, style/corner, style/minimap-corner   ornaments (the corners drawn for the top left, mirrored)
 * and two atlases in the startup fonts' form at heights the startup screens never use: PMSK_PX_CAPS (Perpetua Titling
 * MT, the menus' and captions' capitals) and PMSK_PX_BODY (Garamond, the Status panel's text).  Without
 * style/menubar, style/sidebar or either atlas the module does nothing.
 *
 * Damage: an element whose content (its window's place, the lines it shows, the menu's state, the layout) changed
 * since the last compose is painted whole; otherwise only where the compose just wrote (*out), so the decorations
 * drawn with alpha never stack.  Pixels another window or an open popup menu covers are left alone.
 */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "modern/pmsk.h"
#include "modern/pmst_int.h"
#include "pmod.h"
#include "pmod_int.h"
#include "present.h"                            /* MODERN-44: present_verify_on */
#include "profile.h"
#include "pspeed.h"                             /* MODERN-44: the verify mode's X lines */
#include "prov.h"
#include "scale.h"
#include "w16_obs.h"
#include "wl.h"

/* ---- pure parts --------------------------------------------------------------------------------------------------- */
void pmsk_menu_label(const char *in, char *out, int n)
{
    int k = 0;
    if (n <= 0) {
        return;
    }
    while (in != NULL && *in != '\0' && *in != '\t' && k < n - 1) {
        unsigned char c = (unsigned char)*in++;
        if (c == '&') {
            if (*in != '&') {
                continue;
            }
            in++;
        }
        if ((c >= 'a' && c <= 'z') || (c >= 0xE0u && c <= 0xFEu && c != 0xF7u)) {
            c = (unsigned char)(c - 0x20u);
        }
        out[k++] = (char)c;
    }
    out[k] = '\0';
}

const char *pmsk_dos_title(int first_cmd)
{
    switch (first_cmd / 100) {
    case 1:
        return "GAME";
    case 3:
        return "ORDERS";
    case 4:
        return "ADVISORS";
    case 5:
        return "WORLD";
    case 6:
        return "CIVILOPEDIA";
    default:
        return NULL;
    }
}

void pmsk_radio_rows(const PmskRadio *in, int n, PmskRadio *rows)
{
    int i, k;
    for (i = 0; i < n; i++) {
        rows[i] = in[i];
        for (k = 0; k < n; k++) {       /* the column: the same parent and left edge */
            if (in[k].parent == in[i].parent && in[k].l == in[i].l && in[k].r > rows[i].r) {
                rows[i].r = in[k].r;
            }
        }
    }
}

int pmsk_radio_look(int selected, int hovered, int focused, uint32_t *fill, uint32_t *edge)
{
    /* pmst_draw.c option(), without its pressed state (the core's control takes the click at once) */
    *fill = selected ? PMST_SELECTED : hovered ? PMST_HOVER : PMST_STONE;
    *edge = focused ? PMST_GOLD : selected ? PMST_SELECTED : PMST_HOVER;
    return selected || hovered || focused;
}

void pmsk_radio_label(const char *in, char *out, int n)
{
    int k = 0;
    if (n <= 0) {
        return;
    }
    while (in != NULL && *in == ' ') {
        in++;
    }
    while (in != NULL && *in != '\0' && *in != '\t' && k < n - 1) {
        char c = *in++;
        if (c == '&') {
            if (*in != '&') {
                continue;
            }
            in++;
        }
        out[k++] = c;
    }
    while (k > 0 && out[k - 1] == ' ') {
        k--;
    }
    out[k] = '\0';
}

void pmsk_card_state(PmskWordFn word, PmskIndexFn index, PmskKindFn kind, void *ctx, int32_t l, int32_t t, int32_t r,
                     int32_t b, PmskCard *out)
{
    int32_t x, y;
    memset(out, 0, sizeof *out);
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            uint32_t wd = word(ctx, x, y);
            uint32_t kd = wd >> W16_PROV_KIND_SHIFT;
            if (kd == W16_PROV_PIC) {
                int k = kind(ctx, wd);
                int s = 0;
                if (k == 2) {
                    out->fort = 1;
                } else if (k == 1 && !out->sentry && pmod_verify(wd, index(ctx, x, y), &s) && s == 2) {
                    out->sentry = 1;
                }
            } else if (kd == W16_PROV_GLYPH && out->letter == 0) {
                uint32_t ch = w16q_prov_glyph_char(wd);
                if ((ch >= 'A' && ch <= 'Z') || ch == '?') {
                    out->letter = (int)ch;
                }
            }
        }
    }
}

int pmsk_unit_mark(const PmskCard *st)
{
    if (st->letter != 0) {
        return 0;                       /* the core's order letter shows (the composite draws its glyphs) */
    }
    return st->fort ? 'F' : st->sentry ? 'S' : 0;
}

typedef struct Inst {
    int32_t x, y, x0, x1;                /* the cell origin; the ink columns [x0, x1) */
    int32_t face;
    uint8_t ch;
    uint8_t inside;                     /* some of its ink lies inside the rectangle */
} Inst;

static int is_letter(uint8_t c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0u && c != 0xD7u && c != 0xF7u);
}

static int inst_cmp(const Inst *a, const Inst *b)
{
    if (a->y != b->y) {
        return a->y < b->y ? -1 : 1;
    }
    if (a->x != b->x) {
        return a->x < b->x ? -1 : 1;
    }
    return 0;
}

int pmsk_read_lines(PmskWordFn word, void *ctx, int32_t l, int32_t t, int32_t r, int32_t b, int32_t gap,
                    PmskLine *lines, int max)
{
    enum { CAP = 512 };
    Inst in[CAP];
    int ni = 0;
    int nl = 0;
    int32_t x, y;
    int i, j;
    if (word == NULL || lines == NULL || max <= 0 || r <= l || b <= t) {
        return 0;
    }
    /* every glyph pixel names its instance: the cell's origin (screen pixel less its place in the cell) */
    for (y = t; y < b + W16_PROV_GLYPH_H; y++) {
        for (x = l; x < r + W16_PROV_GLYPH_W; x++) {
            uint32_t w = word(ctx, x, y);
            int32_t ox, oy;
            if ((w >> W16_PROV_KIND_SHIFT) != W16_PROV_GLYPH) {
                continue;
            }
            ox = x - (int32_t)w16q_prov_glyph_x(w);
            oy = y - (int32_t)w16q_prov_glyph_y(w);
            if (ox < l || ox >= r || oy < t || oy >= b) {
                continue;
            }
            for (i = 0; i < ni; i++) {
                if (in[i].x == ox && in[i].y == oy && in[i].ch == (uint8_t)w16q_prov_glyph_char(w)) {
                    if (x < r && y < b) {
                        in[i].inside = 1u;
                    }
                    if (x + 1 > in[i].x1) {
                        in[i].x1 = x + 1;
                    }
                    if (x < in[i].x0) {
                        in[i].x0 = x;
                    }
                    break;
                }
            }
            if (i == ni && ni < CAP) {
                in[ni].x = ox;
                in[ni].y = oy;
                in[ni].x0 = x;
                in[ni].x1 = x + 1;
                in[ni].face = (int32_t)w16q_prov_glyph_face(w);
                in[ni].ch = (uint8_t)w16q_prov_glyph_char(w);
                in[ni].inside = (uint8_t)(x < r && y < b);
                ni++;
            }
        }
    }
    /* a glyph with no ink inside is another window's (a map label under a frameless window's border) */
    for (i = 0; i < ni; i++) {
        if (!in[i].inside) {
            in[i].ch = 0u;
        }
    }
    /* a shadow (the same glyph one pixel up and left of another) is dropped: its text is the other's */
    for (i = 0; i < ni; i++) {
        for (j = 0; j < ni; j++) {
            if (i != j && in[j].ch == in[i].ch && in[j].face == in[i].face && in[j].x - in[i].x >= 0 &&
                in[j].x - in[i].x <= 1 && in[j].y - in[i].y >= 0 && in[j].y - in[i].y <= 1 &&
                (in[j].x != in[i].x || in[j].y != in[i].y)) {
                in[i].ch = 0u;
            }
        }
    }
    /* reading order */
    for (i = 1; i < ni; i++) {
        Inst v = in[i];
        for (j = i; j > 0 && inst_cmp(&in[j - 1], &v) > 0; j--) {
            in[j] = in[j - 1];
        }
        in[j] = v;
    }
    for (i = 0; i < ni; i++) {
        PmskLine *ln = NULL;
        if (in[i].ch == 0u) {
            continue;
        }
        if (nl > 0 && lines[nl - 1].y == in[i].y && in[i].x0 - lines[nl - 1].x1 <= gap &&
            in[i].x >= lines[nl - 1].x) {
            uint8_t pc;
            int letters;
            ln = &lines[nl - 1];
            pc = ln->n > 0 ? ln->ch[ln->n - 1] : 0u;
            letters = is_letter(pc) && is_letter(in[i].ch);
            /* a space: four or more clear columns between the inks (the core's serif font leaves at most three
               between the letters of a word, "1" in the figure column included, and five or more at a space); or,
               between two letters, three or more columns from the last ink to the next glyph's cell (a space
               advances three: "of Turn", whose f reaches its cell's end and whose T starts at its cell's start,
               leaves only three clear columns; a figure or a point keeps its own narrow ink in a wider cell) */
            if ((in[i].x0 - ln->x1 >= 4 || (letters && in[i].x - ln->x1 >= 3)) && ln->n < PMSK_LINE_MAX) {
                ln->ch[ln->n++] = (uint8_t)' ';
            }
        } else if (nl < max) {
            ln = &lines[nl++];
            memset(ln, 0, sizeof *ln);
            ln->x = in[i].x;
            ln->y = in[i].y;
            ln->face = in[i].face;
        } else {
            break;
        }
        if (ln->n < PMSK_LINE_MAX) {
            ln->ch[ln->n++] = in[i].ch;
        }
        if (in[i].x1 > ln->x1) {
            ln->x1 = in[i].x1;
        }
    }
    return nl;
}

/* the units in the core's order (UNIT.TXT, the Civilopedia's pic1200 + N): the status line naming the active unit
 * chooses its portrait (the Windows status panel draws no picture of the active unit, only of the other units on its
 * square: MODERN-32) */
static const char *const k_units[28] = {
    "Settlers", "Militia", "Phalanx", "Legion", "Musketeers", "Riflemen", "Cavalry", "Knights", "Catapult", "Cannon",
    "Chariot", "Armor", "Mech. Inf.", "Artillery", "Fighter", "Bomber", "Trireme", "Sail", "Frigate", "Ironclad",
    "Cruiser", "Battleship", "Submarine", "Carrier", "Transport", "Nuclear", "Diplomat", "Caravan"};

int pmsk_status_unit(const PmskLine *lines, int nlines, const int *stat)
{
    int i, k;
    for (i = 0; i < nlines; i++) {
        const PmskLine *l = &lines[i];
        if (stat[i] || l->face == 0) {
            continue;
        }
        for (k = 0; k < 28; k++) {
            size_t n = strlen(k_units[k]);
            if ((size_t)l->n >= n && memcmp(l->ch, k_units[k], n) == 0 &&
                ((size_t)l->n == n || l->ch[n] == ' ' || l->ch[n] == '(')) {
                return k;
            }
        }
    }
    return -1;
}

int32_t pmsk_status_file(int k, const int32_t *figure, const int32_t *portrait, int32_t pic)
{
    /* MODERN-32: the unit the lines name first (its map figure, else its portrait); the panel's picture (the square's
     * other units) only when no line names one */
    if (k >= 0 && k < 28) {
        return figure[k] >= 0 ? figure[k] : portrait[k];
    }
    return pic;
}

#if CIV_OBSERVER
/* ---- what pmsk_on_present read --------------------------------------------------------------------------------- */
#define SK_WMAX 64
#define SK_IMAX 12
#define PMSK_PX_CAPS 90
#define PMSK_PX_BODY 92

typedef struct SkRect {
    int32_t l, t, r, b;
} SkRect;
typedef struct SkWnd {
    SkRect w, c, cap, sys, mn, mx;
    char cls[40];
    char text[64];
    int active;
    uint16_t top;                       /* the top-level window holding it (the windowless canvas's piece or float) */
} SkWnd;
typedef struct SkMenu {
    int n;
    SkRect bar;
    SkRect it[SK_IMAX];
    char label[SK_IMAX][32];
    int grey[SK_IMAX];
    int sel;                            /* the open title, -1 none */
} SkMenu;

static SkWnd g_w[SK_WMAX];
static uint32_t g_gen = 1u;             /* pmsk_on_present's count: what the composes read is read once a present
                                           (MODERN-18 composes a frame in bands and jobs) */
static uint32_t g_status_gen, g_city_gen;
static int g_city_wnd = -1, g_city_is;
static uint64_t g_city_hash;            /* the city dialog's words at the last scan */
static int g_nw;
static SkMenu g_menu;
static uint16_t g_hw[SK_WMAX];          /* MODERN-30: each window's handle (kept apart: not in the windows' signatures) */

/* MODERN-30: the boxes' options (the core's RanDoMRadio controls, MenuZ's items 500 + k) read at the present; their
 * hover and focus read again at the ticks (pmsk_poll) */
#define SK_RMAX 24
typedef struct SkRad {
    SkRect ctl;                         /* the control's rectangle (screen pixels) */
    SkRect row;                         /* the row: ctl widened to its column (pmsk_radio_rows) */
    int widx, pidx;                     /* its window and its parent's (g_w), -1 none */
    uint16_t hwnd, parent;
    int enabled, checked, hover, focus;
    char label[64];
} SkRad;
static SkRad g_rad[SK_RMAX];
static int g_nrad;

/* ---- the art -------------------------------------------------------------------------------------------------- */
static struct {
    const PmodPack *pack;
    int tried, ok;
    PmstFont caps, body;
    int32_t tex_menubar, tex_sidebar, tex_water;
    int32_t icon[8], hourglass, coins, laurel, corner, mcorner;
    int32_t portrait[28];               /* style/portrait/NN: the units' Civilopedia paintings */
    int32_t citizen;                    /* the content citizen (pic200/icon/citizen/2) by the population; -2 unread */
    int32_t figure[28];                 /* the units' map figures (pic200/unit/NN) for the Status portrait; -2 unread */
} A;

/* the elements' last content (a change paints the element whole): the windows' captions, the menu bar, the Status
 * panel, the minimap, the city screen, then the option rows (MODERN-30) */
#define SK_RAD0 (SK_WMAX + 4)
#define SK_FRM0 (SK_RAD0 + SK_RMAX)      /* MODERN-49: each window's Greek-key frame corners */
#define SK_ELEMS (SK_FRM0 + SK_WMAX)
static uint64_t g_sig[SK_ELEMS];
/* MODERN-27 (pmsk_need): the elements are only looked at; those that would paint whole (their signature changed)
 * give their rectangle into g_need, nothing painted and no signature kept */
static int g_probe;
static PresentRect g_need;
/* MODERN-28 (pmsk_clip_changed): a changed element paints only where the compose's damage meets it, as an unchanged
 * one (the pass composes the rest of it later, each part with its overlays after it) */
static int g_clipchg;
/* MODERN-48 (pmsk_compose_aside): the popup layer's magnified compose: the popups' elements (captions, the city
 * screen, the option rows) painted where its damage meets them, no signature kept; the menu bar, the Status window and
 * the World Map (not popups) left out */
static int g_skaside;

/* the status lines last read while the panel was wholly visible */
#define SK_LINES 24
static PmskLine g_lines[SK_LINES];
static int g_nlines;
static int32_t g_unit_file = -1, g_bulb_file = -1, g_sun_file = -1;   /* a unit (of the square), the bulb, the sun */
static uint64_t g_status_hash;          /* the status client's words at the last reading (0 none) */
static void pix_free(void);
static void sr_forget(void);            /* MODERN-44 */

static SkRect sk(const W16Rect *r)
{
    SkRect o;
    o.l = r->l;
    o.t = r->t;
    o.r = r->r;
    o.b = r->b;
    return o;
}

static int empty(const SkRect *r)
{
    return r->r <= r->l || r->b <= r->t;
}

/* ASCII names equal but for case (Win16 class names) */
static int ci_eq(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++) {
        char x = *a >= 'a' && *a <= 'z' ? (char)(*a - 32) : *a;
        char y = *b >= 'a' && *b <= 'z' ? (char)(*b - 32) : *b;
        if (x != y) {
            return 0;
        }
    }
    return *a == *b;
}

static int window_at(int32_t x, int32_t y);

static void wnd_add(uint16_t h, uint16_t active, int depth, uint16_t top)
{
    W16qWnd q;
    uint16_t c;
    if (depth > 16 || w16q_wnd(h, &q) != 1 || !q.shown) {
        return;
    }
    for (c = w16q_wnd_first(h); c != 0u; c = w16q_wnd_next(c)) {
        wnd_add(c, active, depth + 1, top);
    }
    if (g_nw < SK_WMAX) {
        SkWnd *w = &g_w[g_nw++];
        w->w = sk(&q.wr);
        w->c = sk(&q.cr);
        w->cap = sk(&q.cap);
        w->sys = sk(&q.sys);
        w->mn = sk(&q.min);
        w->mx = sk(&q.max);
        memcpy(w->cls, q.cls, sizeof w->cls);
        w->cls[sizeof w->cls - 1u] = '\0';
        memcpy(w->text, q.text, sizeof w->text - 1u);
        w->text[sizeof w->text - 1u] = '\0';
        w->active = h == active;
        w->top = top;
        g_hw[g_nw - 1] = h;
        if (ci_eq(q.cls, "RanDoMRadio") && g_nrad < SK_RMAX) {
            SkRad *rd = &g_rad[g_nrad++];
            uint16_t v = 0u;
            memset(rd, 0, sizeof *rd);          /* the signature hashes the whole entry */
            rd->ctl = sk(&q.wr);
            rd->row = rd->ctl;
            rd->widx = g_nw - 1;
            rd->pidx = -1;
            rd->hwnd = h;
            rd->parent = q.parent;
            rd->enabled = q.enabled != 0u;
            rd->checked = w16q_wnd_word(h, 0, &v) == 1 && v != 0u;   /* CheckRandomRadioButton's word 0 */
            pmsk_radio_label(q.text, rd->label, (int)sizeof rd->label);
        }
    }
}

/* MODERN-30: the rows' hover (the pointer on an enabled row's own control, the topmost window there) and keyboard
 * focus: 1 when either changed */
static int rad_state(void)
{
    int32_t x = 0, y = 0;
    uint16_t f = w16q_focus();
    int i, changed = 0, at;
    w16q_cursor_pos(&x, &y);
    at = window_at(x, y);
    for (i = 0; i < g_nrad; i++) {
        SkRad *rd = &g_rad[i];
        int hov = rd->enabled && at == rd->widx;
        int foc = rd->hwnd == f;
        changed |= hov != rd->hover || foc != rd->focus;
        rd->hover = hov;
        rd->focus = foc;
    }
    return changed;
}
#endif

void pmsk_on_present(void)
{
#if CIV_OBSERVER
    uint16_t d;
    uint16_t c;
    W16qMenu ms;
    int i;
    if (pmod_pack() == NULL) {
        return;
    }
    g_gen++;
    g_nw = 0;
    g_nrad = 0;
    memset(&g_menu, 0, sizeof g_menu);
    g_menu.sel = -1;
    d = w16q_desktop();
    {
        uint16_t first = d != 0u ? w16q_wnd_first(d) : 0u;   /* the topmost top-level window is the active one */
        for (c = first; c != 0u; c = w16q_wnd_next(c)) {
            wnd_add(c, first, 0, c);
        }
    }
    if (g_nrad > 0) {                   /* MODERN-30: the option rows, their parents, hover and focus */
        PmskRadio in[SK_RMAX];
        PmskRadio rows[SK_RMAX];
        for (i = 0; i < g_nrad; i++) {
            in[i].parent = g_rad[i].parent;
            in[i].l = g_rad[i].ctl.l;
            in[i].t = g_rad[i].ctl.t;
            in[i].r = g_rad[i].ctl.r;
            in[i].b = g_rad[i].ctl.b;
        }
        pmsk_radio_rows(in, g_nrad, rows);
        for (i = 0; i < g_nrad; i++) {
            int k;
            g_rad[i].row.r = rows[i].r;
            for (k = 0; k < g_nw; k++) {
                if (g_hw[k] == g_rad[i].parent) {
                    g_rad[i].pidx = k;
                    break;
                }
            }
        }
        (void)rad_state();
    }
    for (c = d != 0u ? w16q_wnd_first(d) : 0u; c != 0u; c = w16q_wnd_next(c)) {
        W16qWnd q;
        uint16_t hm = 0u;
        W16Rect bar;
        W16Rect items[SK_IMAX];
        int n;
        if (w16q_wnd(c, &q) != 1 || !q.shown || strcmp(q.cls, "CIV") != 0) {
            continue;
        }
        n = w16q_menu_bar(c, &hm, &bar, items, SK_IMAX);
        if (n <= 0) {
            continue;
        }
        g_menu.n = n;
        g_menu.bar = sk(&bar);
        for (i = 0; i < n; i++) {
            W16qMenuItem mi;
            g_menu.it[i] = sk(&items[i]);
            if (w16q_menu_item(hm, i, &mi) == 1) {
                const char *dos = NULL;
                pmsk_menu_label(mi.raw, g_menu.label[i], (int)sizeof g_menu.label[i]);
                g_menu.grey[i] = (mi.flags & 0x0003u) != 0u;     /* MF_GRAYED, MF_DISABLED */
                if ((mi.flags & 0x0010u) != 0u) {               /* MF_POPUP: its id is the popup (pdos_reskin.c) */
                    int k;
                    for (k = 0; k < 64; k++) {                  /* its first command (not a separator or popup) */
                        W16qMenuItem it;
                        if (w16q_menu_item(mi.id, k, &it) != 1) {
                            break;
                        }
                        if ((it.flags & 0x0810u) == 0u) {       /* MF_SEPARATOR, MF_POPUP */
                            dos = pmsk_dos_title((int)it.id);
                            break;
                        }
                    }
                }
                if (dos != NULL) {                              /* D1: the DOS graphics' name of the menu */
                    snprintf(g_menu.label[i], sizeof g_menu.label[i], "%s", dos);
                }
            }
        }
        if (w16q_menu_state(&ms) == 1 && ms.hwnd == c && !ms.lv[0].sys && ms.lv[0].sel >= 0) {
            /* the open title by its rectangle (the loop's item numbering need not be the bar's) */
            SkRect r = sk(&ms.lv[0].sel_rect);
            int32_t mx = (r.l + r.r) / 2;
            for (i = 0; i < n; i++) {
                if (mx >= g_menu.it[i].l && mx < g_menu.it[i].r) {
                    g_menu.sel = i;
                    break;
                }
            }
        }
        break;
    }
#endif
}

void pmsk_reset(void)
{
#if CIV_OBSERVER
    pmst_font_free(&A.caps);
    pmst_font_free(&A.body);
    pix_free();
    memset(&A, 0, sizeof A);
    memset(g_sig, 0, sizeof g_sig);
    sr_forget();
    g_status_hash = 0u;
    g_nlines = 0;
    g_nw = 0;
    g_nrad = 0;
    memset(&g_menu, 0, sizeof g_menu);
#endif
}

int pmsk_poll(void)
{
#if CIV_OBSERVER
    return g_nrad > 0 && pmod_pack() != NULL && rad_state();
#else
    return 0;
#endif
}

#if CIV_OBSERVER
/* ---- the art loaded ------------------------------------------------------------------------------------------- */
static int font_of(int32_t px, PmstFont *f)
{
    int32_t cells = -1;
    int32_t file = pmod_startup_font(px, &cells);
    PmodImg im;
    uint8_t *json = NULL;
    size_t n = 0;
    int r;
    if (file < 0 || cells < 0 || pmod_img_get(file, &im) != 0 || pmod_file_bytes(cells, &json, &n) != 0) {
        return -1;
    }
    r = pmst_font_load(f, im.px, im.w, im.h, json, n);
    host_free(json);
    return r;
}

static int art_ready(void)
{
    const PmodPack *pk = pmod_pack();
    int i;
    if (pk != A.pack) {
        pmst_font_free(&A.caps);
        pmst_font_free(&A.body);
        pix_free();
        memset(&A, 0, sizeof A);
        g_status_hash = 0u;
        A.pack = pk;
        memset(g_sig, 0, sizeof g_sig);
        sr_forget();
    }
    if (pk == NULL) {
        return 0;
    }
    if (!A.tried) {
        char role[40];
        A.tried = 1;
        A.tex_menubar = pmod_startup_image("style/menubar");
        A.tex_sidebar = pmod_startup_image("style/sidebar");
        A.tex_water = pmod_startup_image("style/water");
        for (i = 0; i < 8; i++) {
            snprintf(role, sizeof role, "style/menu-icon/%d", i);
            A.icon[i] = pmod_startup_image(role);
        }
        A.hourglass = pmod_startup_image("style/hourglass");
        A.coins = pmod_startup_image("style/coins");
        A.laurel = pmod_startup_image("style/laurel");
        A.corner = pmod_startup_image("style/corner");
        A.mcorner = pmod_startup_image("style/minimap-corner");
        for (i = 0; i < 28; i++) {
            snprintf(role, sizeof role, "style/portrait/%02d", i);
            A.portrait[i] = pmod_startup_image(role);
        }
        A.citizen = -2;
        for (i = 0; i < 28; i++) {
            A.figure[i] = -2;
        }
        A.ok = A.tex_menubar >= 0 && A.tex_sidebar >= 0 && font_of(PMSK_PX_CAPS, &A.caps) == 0 &&
               font_of(PMSK_PX_BODY, &A.body) == 0;
        if (A.tried && !A.ok && A.tex_menubar >= 0) {
            pmod_pack_note("MODERN-19 style: the roles or the atlases are incomplete; the overlays are off");
        }
    }
    return A.ok;
}

/* ---- the paint context ------------------------------------------------------------------------------------------ */
typedef struct Ctx {
    uint32_t *view;
    int32_t cw, ch;
    const PresentLayout *L;
    SkRect clip;                        /* host pixels this paint may write */
    int owner;                          /* the element's window index (g_w), -1 none */
    int owner2;                         /* MODERN-30: a second window it may paint over (an option row's box), -1 */
    int menubar;                       /* the element is the menu bar (its pixels need not be its window's own) */
    PresentRect wrote;
    /* MODERN-19b (D2): on the windowless canvas the layout's logical pixels are the canvas's; the element's window
     * shows at its frame place plus (dx, dy) (its piece's or float's translation), and a canvas pixel's frame pixel
     * is pwl_point's */
    int wl;
    int32_t dx, dy;
    int32_t ext;                        /* the Status piece's rows inserted at its cut (wl.h WL2), 0 none */
    int32_t lcx, lcy, lfx, lfy, lok;    /* pwl_point's last answer (a host pixel's neighbours share it) */
    int32_t mlx, mly, mown, mres;       /* may's last logical pixel, its owner and its answer (-1 none) */
    /* MODERN-44 (F6): the paint into tgt (tw pixels a row, its pixel (tl, tt) the view's host pixel (tl, tt)) instead
     * of the view; while cap: dep 1 when a blend met a pixel nothing of the paint wrote before (the paint then depends
     * on what lies under it), fb the frame points its ownership read, fpop 1 when a popup's chrome was among them */
    uint32_t *tgt;
    int32_t tl, tt, tw;
    int cap, dep, fpop;
    SkRect fb;
} Ctx;

static const uint32_t IVORY = 0xECE4CDu;
static const uint32_t CAPS_INK = 0xE5D6AAu;
static const uint32_t GOLD = 0xA78D58u;
static const uint32_t GOLD_HI = 0xD6BE87u;
static const uint32_t GOLD_LO = 0x463A24u;

static int32_t hx_of(const PresentLayout *L, int32_t x)
{
    return L->ox + (int32_t)ceil((double)x * L->sw / L->w - 0.5);
}
static int32_t hy_of(const PresentLayout *L, int32_t y)
{
    return L->oy + (int32_t)ceil((double)y * L->sh / L->h - 0.5);
}
static SkRect host_rect(const PresentLayout *L, const SkRect *r)
{
    SkRect o;
    o.l = hx_of(L, r->l);
    o.t = hy_of(L, r->t);
    o.r = hx_of(L, r->r);
    o.b = hy_of(L, r->b);
    return o;
}

static int window_at(int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < g_nw; i++) {
        if (x >= g_w[i].w.l && y >= g_w[i].w.t && x < g_w[i].w.r && y < g_w[i].w.b) {
            return i;
        }
    }
    return -1;
}

/* an element's frame rectangle r where it shows in the view (host pixels): moved by the element's translation */
static SkRect hr(const Ctx *c, const SkRect *r)
{
    SkRect m = *r;
    m.l += c->dx;
    m.r += c->dx;
    m.t += c->dy;
    m.b += c->dy;
    return host_rect(c->L, &m);
}

/* the frame point of the view's logical point (x, y): itself, or on the windowless canvas pwl_point's (0: a black part
 * of the canvas, nothing of the frame) */
static int frame_point(Ctx *c, int32_t x, int32_t y, int32_t *fx, int32_t *fy)
{
    if (!c->wl) {
        *fx = x;
        *fy = y;
        return 1;
    }
    if (c->lok < 0 || x != c->lcx || y != c->lcy) {
        int part = -1;
        c->lcx = x;
        c->lcy = y;
        c->lok = pwl_point(x, y, -1, &c->lfx, &c->lfy, &part) == 1;
    }
    *fx = c->lfx;
    *fy = c->lfy;
    return c->lok;
}

/* floor(n / d), d > 0 */
static int32_t lfloor(int64_t n, int64_t d)
{
    int64_t q = n / d;
    return (int32_t)(n % d != 0 && n < 0 ? q - 1 : q);
}

static int may_l(Ctx *c, int32_t x, int32_t y);

/* 1 when the element may paint host pixel (hx, hy): inside the clip, its logical pixel the element's window's (no
 * window or popup menu over it) */
static int may(Ctx *c, int32_t hx, int32_t hy)
{
    int32_t x, y;
    if (hx < c->clip.l || hy < c->clip.t || hx >= c->clip.r || hy >= c->clip.b || hx < 0 || hy < 0 ||
        hx >= c->cw || hy >= c->ch) {
        return 0;
    }
    x = lfloor((2 * (int64_t)(hx - c->L->ox) + 1) * c->L->w, 2 * (int64_t)c->L->sw);
    y = lfloor((2 * (int64_t)(hy - c->L->oy) + 1) * c->L->h, 2 * (int64_t)c->L->sh);
    return may_l(c, x, y);
}

/* may's logical part: the element may paint over the view's logical pixel (x, y) */
static int may_l(Ctx *c, int32_t x, int32_t y)
{
    uint32_t w;
    if (c->mres >= 0 && x == c->mlx && y == c->mly && c->owner == c->mown) {
        return c->mres;                 /* the logical pixel's host pixels share the answer */
    }
    c->mlx = x;
    c->mly = y;
    c->mown = c->owner;
    c->mres = 0;
    if (!frame_point(c, x, y, &x, &y)) {
        return 0;
    }
    if (c->cap) {
        if (c->fb.r <= c->fb.l) {       /* MODERN-44: the frame points read (the cache's mirror check) */
            c->fb.l = x;
            c->fb.t = y;
            c->fb.r = x + 1;
            c->fb.b = y + 1;
        } else {
            if (x < c->fb.l) c->fb.l = x;
            if (y < c->fb.t) c->fb.t = y;
            if (x + 1 > c->fb.r) c->fb.r = x + 1;
            if (y + 1 > c->fb.b) c->fb.b = y + 1;
        }
    }
    w = pmod_mirror_word(x, y);
    if ((w >> W16_PROV_KIND_SHIFT) == W16_PROV_CHROME) {
        uint32_t e = w16q_prov_chrome_element(w);
        if (e >= W16_CHROME_POPUP && e <= W16_CHROME_POPUP_SHADOW) {
            c->fpop = 1;
            return 0;
        }
    }
    if (c->owner < 0) {
        c->mres = 1;
    } else {
        int at = window_at(x, y);
        c->mres = at == c->owner || (c->owner2 >= 0 && at == c->owner2);
    }
    return c->mres;
}

/* r cut to the clip and the view: 0 when nothing of it is left */
static int cut(const Ctx *c, SkRect *r)
{
    if (r->l < c->clip.l) r->l = c->clip.l;
    if (r->t < c->clip.t) r->t = c->clip.t;
    if (r->r > c->clip.r) r->r = c->clip.r;
    if (r->b > c->clip.b) r->b = c->clip.b;
    if (r->l < 0) r->l = 0;
    if (r->t < 0) r->t = 0;
    if (r->r > c->cw) r->r = c->cw;
    if (r->b > c->ch) r->b = c->ch;
    return r->r > r->l && r->b > r->t;
}

/* the compose's written rectangle grown by e */
static void wrote_add(Ctx *c, const SkRect *e)
{
    if (c->wrote.r <= c->wrote.l) {
        c->wrote.l = e->l;
        c->wrote.t = e->t;
        c->wrote.r = e->r;
        c->wrote.b = e->b;
    } else {
        if (e->l < c->wrote.l) c->wrote.l = e->l;
        if (e->t < c->wrote.t) c->wrote.t = e->t;
        if (e->r > c->wrote.r) c->wrote.r = e->r;
        if (e->b > c->wrote.b) c->wrote.b = e->b;
    }
}

/* per-column tables of a call (texture): the logical column and the image column of each host column */
static struct {
    int32_t *lx, *ix;
    int32_t n;
} g_cols;

static int cols(const Ctx *c, int32_t n)
{
    (void)c;
    if (n > g_cols.n) {
        int32_t *a = (int32_t *)host_alloc(sizeof(int32_t) * (size_t)n);
        int32_t *b = (int32_t *)host_alloc(sizeof(int32_t) * (size_t)n);
        if (a == NULL || b == NULL) {
            host_free(a);
            host_free(b);
            return 0;
        }
        host_free(g_cols.lx);
        host_free(g_cols.ix);
        g_cols.lx = a;
        g_cols.ix = b;
        g_cols.n = n;
    }
    return 1;
}

static void put(Ctx *c, int32_t hx, int32_t hy, uint32_t rgb, uint32_t a)
{
    uint32_t *p;
    if (a == 0u || !may(c, hx, hy)) {
        return;
    }
    if (c->tgt != NULL) {
        p = c->tgt + (size_t)(hy - c->tt) * (size_t)c->tw + (size_t)(hx - c->tl);
        if (c->cap && a < 255u && (*p >> 24) != 0u) {
            c->dep = 1;                 /* MODERN-44: a blend over what lies under the element */
        }
    } else {
        p = c->view + (size_t)hy * (size_t)c->cw + (size_t)hx;
    }
    if (a >= 255u) {
        *p = rgb & 0xFFFFFFu;
    } else {
        uint32_t o = *p;
        uint32_t r = (((rgb >> 16) & 255u) * a + ((o >> 16) & 255u) * (255u - a) + 127u) / 255u;
        uint32_t g = (((rgb >> 8) & 255u) * a + ((o >> 8) & 255u) * (255u - a) + 127u) / 255u;
        uint32_t b = ((rgb & 255u) * a + (o & 255u) * (255u - a) + 127u) / 255u;
        *p = (r << 16) | (g << 8) | b;
    }
    if (c->wrote.r <= c->wrote.l) {
        c->wrote.l = hx;
        c->wrote.t = hy;
        c->wrote.r = hx + 1;
        c->wrote.b = hy + 1;
    } else {
        if (hx < c->wrote.l) c->wrote.l = hx;
        if (hy < c->wrote.t) c->wrote.t = hy;
        if (hx + 1 > c->wrote.r) c->wrote.r = hx + 1;
        if (hy + 1 > c->wrote.b) c->wrote.b = hy + 1;
    }
}

static void fill(Ctx *c, SkRect r, uint32_t rgb, uint32_t a)
{
    int32_t x, y;
    if (!cut(c, &r)) {
        return;
    }
    for (y = r.t; y < r.b; y++) {
        for (x = r.l; x < r.r; x++) {
            put(c, x, y, rgb, a);
        }
    }
}

/* a texture tiled in host pixels from (ax, ay), scaled so that one image pixel is k host pixels (k <= 1 reduces) */
static void texture(Ctx *c, SkRect r, int32_t file, int32_t ax, int32_t ay, double k)
{
    PmodImg im;
    int32_t x, y;
    int level = 0;
    double kk = k;
    if (file < 0 || !cut(c, &r)) {
        return;
    }
    while (kk < 0.5 && level < PMOD_LEVELS - 1) {
        kk *= 2.0;
        level++;
    }
    if (pmod_img_level(file, level, &im) != 0 || im.w < 1 || im.h < 1) {
        return;
    }
    if (!cols(c, r.r - r.l)) {
        return;
    }
    for (x = r.l; x < r.r; x++) {       /* each column's logical pixel and image column, once */
        int32_t ix = (int32_t)floor((double)(x - ax) / kk);
        ix %= im.w;
        if (ix < 0) ix += im.w;
        g_cols.lx[x - r.l] = lfloor((2 * (int64_t)(x - c->L->ox) + 1) * c->L->w, 2 * (int64_t)c->L->sw);
        g_cols.ix[x - r.l] = ix;
    }
    for (y = r.t; y < r.b; y++) {
        int32_t iy = (int32_t)floor((double)(y - ay) / kk);
        int32_t ly = lfloor((2 * (int64_t)(y - c->L->oy) + 1) * c->L->h, 2 * (int64_t)c->L->sh);
        const uint32_t *src;
        uint32_t *dst = c->tgt != NULL ? c->tgt + (size_t)(y - c->tt) * (size_t)c->tw
                                       : c->view + (size_t)y * (size_t)c->cw;
        int32_t off = c->tgt != NULL ? c->tl : 0;       /* MODERN-44: dst[x - off] is host pixel x */
        int any = 0;
        iy %= im.h;
        if (iy < 0) iy += im.h;
        src = im.px + (size_t)iy * (size_t)im.w;
        for (x = r.l; x < r.r; x++) {
            if (may_l(c, g_cols.lx[x - r.l], ly)) {
                dst[x - off] = src[g_cols.ix[x - r.l]] & 0xFFFFFFu;
                any = 1;
            }
        }
        if (any) {
            SkRect e = r;
            e.t = y;
            e.b = y + 1;
            wrote_add(c, &e);
        }
    }
}

/* an image into r (uniform contain, centred; flip bits 1 x, 2 y; MODERN-32: bit 4 in the sentry look,
 * pmod_sentry_look), area-sampled, alpha-blended times `alpha` */
static void image(Ctx *c, SkRect r, int32_t file, int flip, uint32_t alpha)
{
    PmodImg im;
    double s, ox, oy, fp;
    int level = 0;
    int32_t x, y, dw, dh, x0c, x1c, y0c, y1c;
    SkRect v = r;
    if (file < 0 || r.r <= r.l || r.b <= r.t || !cut(c, &v) || pmod_img_get(file, &im) != 0 || im.w < 1 ||
        im.h < 1) {
        return;
    }
    s = (double)(r.r - r.l) / im.w;
    if ((double)(r.b - r.t) / im.h < s) {
        s = (double)(r.b - r.t) / im.h;
    }
    fp = 1.0 / s;
    while (fp >= 2.0 && level < PMOD_LEVELS - 1) {
        fp /= 2.0;
        level++;
    }
    if (level > 0 && pmod_img_level(file, level, &im) != 0) {
        return;
    }
    s = s * (1 << level);
    dw = (int32_t)floor(im.w * s + 0.5);
    dh = (int32_t)floor(im.h * s + 0.5);
    ox = r.l + ((r.r - r.l) - dw) / 2;
    oy = r.t + ((r.b - r.t) - dh) / 2;
    /* only the pixels the clip holds */
    x0c = v.l - (int32_t)ox > 0 ? v.l - (int32_t)ox : 0;
    x1c = v.r - (int32_t)ox < dw ? v.r - (int32_t)ox : dw;
    y0c = v.t - (int32_t)oy > 0 ? v.t - (int32_t)oy : 0;
    y1c = v.b - (int32_t)oy < dh ? v.b - (int32_t)oy : dh;
    for (y = y0c; y < y1c; y++) {
        double vv = (y + 0.5) / s - 0.5;
        int32_t y0 = (int32_t)floor(vv);
        double fy = vv - y0;
        for (x = x0c; x < x1c; x++) {
            double u = (x + 0.5) / s - 0.5;
            int32_t x0 = (int32_t)floor(u);
            double fx = u - x0;
            double acc[4] = {0.0, 0.0, 0.0, 0.0};
            int j, i;
            for (j = 0; j < 2; j++) {
                for (i = 0; i < 2; i++) {
                    int32_t sx = x0 + i, sy = y0 + j;
                    double wt = (i ? fx : 1.0 - fx) * (j ? fy : 1.0 - fy);
                    uint32_t p;
                    double a;
                    if (sx < 0) sx = 0;
                    if (sy < 0) sy = 0;
                    if (sx >= im.w) sx = im.w - 1;
                    if (sy >= im.h) sy = im.h - 1;
                    if (flip & 1) sx = im.w - 1 - sx;
                    if (flip & 2) sy = im.h - 1 - sy;
                    p = im.px[(size_t)sy * (size_t)im.w + (size_t)sx];
                    a = (double)(p >> 24) / 255.0;
                    acc[0] += wt * a * ((p >> 16) & 255u);
                    acc[1] += wt * a * ((p >> 8) & 255u);
                    acc[2] += wt * a * (p & 255u);
                    acc[3] += wt * a;
                }
            }
            if (acc[3] > 0.001) {
                uint32_t rgb = ((uint32_t)(acc[0] / acc[3] + 0.5) << 16) | ((uint32_t)(acc[1] / acc[3] + 0.5) << 8) |
                               (uint32_t)(acc[2] / acc[3] + 0.5);
                if (flip & 4) {
                    rgb = pmod_sentry_look(rgb) & 0xFFFFFFu;
                }
                put(c, (int32_t)ox + x, (int32_t)oy + y, rgb, (uint32_t)(acc[3] * alpha + 0.5));
            }
        }
    }
}

/* ---- text ------------------------------------------------------------------------------------------------------- */
static int32_t cap_of(const PmstFont *f)
{
    const PmstGlyph *g = pmst_glyph(f, 'H');
    return g != NULL && g->h > 0 ? g->h : (f->ascent > 0 ? f->ascent * 7 / 10 : 1);
}

/* the width in host pixels of cp[0..n) at cap height cap */
static double text_width(const PmstFont *f, const uint32_t *cp, size_t n, double cap)
{
    double k = cap / cap_of(f);
    double w = 0.0;
    size_t i;
    for (i = 0; i < n; i++) {
        const PmstGlyph *g = pmst_glyph(f, cp[i]);
        if (g != NULL) {
            w += g->adv * k;
        } else if (cp[i] == ' ') {
            w += cap * 0.3;
        }
    }
    return w;
}

/* cp[0..n) with its baseline at host y `base`, from host x `x`, cap height cap: area-sampled coverage */
static void text(Ctx *c, const PmstFont *f, const uint32_t *cp, size_t n, double x, double base, double cap,
                 uint32_t rgb)
{
    double k = cap / cap_of(f);
    size_t i;
    for (i = 0; i < n; i++) {
        const PmstGlyph *g = pmst_glyph(f, cp[i]);
        double gx0, gy0;
        int32_t hx0, hy0, hx1, hy1, hx, hy;
        if (g == NULL) {
            x += cp[i] == ' ' ? cap * 0.3 : 0.0;
            continue;
        }
        gx0 = x + g->ox * k;
        gy0 = base - f->ascent * k + g->oy * k;
        hx0 = (int32_t)floor(gx0);
        hy0 = (int32_t)floor(gy0);
        hx1 = (int32_t)ceil(gx0 + g->w * k);
        hy1 = (int32_t)ceil(gy0 + g->h * k);
        if (hx0 < c->clip.l) hx0 = c->clip.l;      /* only the pixels the clip holds */
        if (hy0 < c->clip.t) hy0 = c->clip.t;
        if (hx1 > c->clip.r) hx1 = c->clip.r;
        if (hy1 > c->clip.b) hy1 = c->clip.b;
        for (hy = hy0; hy < hy1; hy++) {
            double v0 = (hy - gy0) / k, v1 = (hy + 1 - gy0) / k;
            for (hx = hx0; hx < hx1; hx++) {
                double u0 = (hx - gx0) / k, u1 = (hx + 1 - gx0) / k;
                double sum = 0.0, area = (u1 - u0) * (v1 - v0);
                int32_t a0 = (int32_t)floor(u0), a1 = (int32_t)ceil(u1);
                int32_t b0 = (int32_t)floor(v0), b1 = (int32_t)ceil(v1);
                int32_t ax, by;
                for (by = b0; by < b1; by++) {
                    double vy = (by + 1 < v1 ? by + 1 : v1) - (by > v0 ? by : v0);
                    if (by < 0 || by >= g->h || vy <= 0.0) {
                        continue;
                    }
                    for (ax = a0; ax < a1; ax++) {
                        double ux = (ax + 1 < u1 ? ax + 1 : u1) - (ax > u0 ? ax : u0);
                        if (ax < 0 || ax >= g->w || ux <= 0.0) {
                            continue;
                        }
                        sum += ux * vy * f->alpha[(size_t)(g->y + by) * (size_t)f->aw + (size_t)(g->x + ax)];
                    }
                }
                if (area > 0.0 && sum > 0.0) {
                    double a = sum / area;
                    put(c, hx, hy, rgb, (uint32_t)(a > 255.0 ? 255.0 : a + 0.5));
                }
            }
        }
        x += g->adv * k;
    }
}

/* bytes of a core face as code points (the Win16 game's text is Windows-1252) */
static size_t cps(const uint8_t *s, size_t n, int32_t face, uint32_t *out, size_t max)
{
    (void)face;
    return pmst_cp1252(s, n, out, max);
}

/* ---- the shapes --------------------------------------------------------------------------------------------- */
static void bevel_in(Ctx *c, SkRect r, int32_t t, uint32_t hi, uint32_t mid, uint32_t lo)
{
    SkRect e;
    if (t < 1) t = 1;
    e = r; e.b = e.t + t; fill(c, e, hi, 255u);                         /* top */
    e = r; e.r = e.l + t; fill(c, e, hi, 255u);                         /* left */
    e = r; e.t = e.b - t; fill(c, e, lo, 255u);                         /* bottom */
    e = r; e.l = e.r - t; fill(c, e, lo, 255u);                         /* right */
    e.l = r.l + t; e.t = r.t + t; e.r = r.r - t; e.b = r.t + 2 * t; fill(c, e, mid, 255u);
    e.l = r.l + t; e.t = r.t + t; e.r = r.l + 2 * t; e.b = r.b - t; fill(c, e, mid, 255u);
    e.l = r.l + t; e.t = r.b - 2 * t; e.r = r.r - t; e.b = r.b - t; fill(c, e, mid, 255u);
    e.l = r.r - 2 * t; e.t = r.t + t; e.r = r.r - t; e.b = r.b - t; fill(c, e, mid, 255u);
}

static void bevel(Ctx *c, SkRect r, int32_t t)
{
    bevel_in(c, r, t, GOLD_HI, GOLD, GOLD_LO);
}

static void corners(Ctx *c, SkRect r, int32_t file, int32_t size)
{
    SkRect q;
    if (file < 0 || size < 4) {
        return;
    }
    q.l = r.l; q.t = r.t; q.r = r.l + size; q.b = r.t + size; image(c, q, file, 0, 255u);
    q.l = r.r - size; q.r = r.r; image(c, q, file, 1, 255u);
    q.t = r.b - size; q.b = r.b; image(c, q, file, 3, 255u);
    q.l = r.l; q.r = r.l + size; image(c, q, file, 2, 255u);
}

/* a frame from a top-left corner image (style/minimap-corner: Greek-key knots on a double gold rule): the corners
 * mirrored at size S, and the edges between them from the corner's profile across its edge (its middle row and
 * column), so the rule runs on unbroken */
static void corner_frame(Ctx *c, SkRect r, int32_t file, int32_t S)
{
    PmodImg im;
    int32_t k, n, i;
    if (file < 0 || S < 4 || r.r - r.l < 2 * S || r.b - r.t < 2 * S || pmod_img_get(file, &im) != 0 || im.w < 2 ||
        im.h < 2) {
        return;
    }
    corners(c, r, file, S);
    n = S / 2;                          /* the profile's depth: half the corner (the rule lies in its first tenth) */
    for (k = 0; k < n; k++) {
        int32_t sxy = (int32_t)((k + 0.5) * im.w / S);
        uint32_t ph = im.px[(size_t)(im.h / 2) * (size_t)im.w + (size_t)(sxy < im.w ? sxy : im.w - 1)];
        uint32_t pv = im.px[(size_t)(sxy < im.h ? sxy : im.h - 1) * (size_t)im.w + (size_t)(im.w / 2)];
        uint32_t ah = ph >> 24, av = pv >> 24;
        for (i = r.t + S > c->clip.t ? r.t + S : c->clip.t; i < r.b - S && i < c->clip.b && ah > 0u; i++) {
            /* the left and right edges (within the clip's rows) */
            put(c, r.l + k, i, ph & 0xFFFFFFu, ah);
            put(c, r.r - 1 - k, i, ph & 0xFFFFFFu, ah);
        }
        for (i = r.l + S > c->clip.l ? r.l + S : c->clip.l; i < r.r - S && i < c->clip.r && av > 0u; i++) {
            /* the top and bottom edges (within the clip's columns) */
            put(c, i, r.t + k, pv & 0xFFFFFFu, av);
            put(c, i, r.b - 1 - k, pv & 0xFFFFFFu, av);
        }
    }
}

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    size_t i;
    for (i = 0; i < n; i++) {
        h = (h ^ b[i]) * 1099511628211ull;
    }
    return h;
}

/* ---- the menu bar ------------------------------------------------------------------------------------------- */
static void paint_menubar(Ctx *c, double s)
{
    SkRect B = hr(c, &g_menu.bar);
    int32_t bh;
    if (c->wl) {
        B.l = c->L->ox;                 /* the windowless canvas's bar piece runs across the canvas (wl.h WL2) */
        B.r = c->L->ox + c->L->sw;
    }
    bh = B.b - B.t;
    int i;
    double common = bh * 0.34;          /* one label size for the whole bar: the largest every label fits at */
    texture(c, B, A.tex_menubar, B.l, B.t, (double)bh / 64.0);
    for (i = 0; i < g_menu.n; i++) {
        SkRect R = hr(c, &g_menu.it[i]);
        uint32_t cp[32];
        size_t n = pmst_cp1252((const uint8_t *)g_menu.label[i], strlen(g_menu.label[i]), cp, 32);
        double cap = common, icon = bh * 0.62, gap = bh * 0.14;
        double room = (R.r - R.l) - (bh * 0.40 > 4.0 ? bh * 0.40 : 4.0);
        int use_icon = i < 8 && A.icon[i] >= 0;
        while (cap > bh * 0.24 && text_width(&A.caps, cp, n, cap) + (use_icon ? icon + gap : 0.0) > room) {
            cap *= 0.92;
        }
        common = cap;
    }
    {
        SkRect e = B;
        int32_t t = (int32_t)(s / 2 + 0.5) > 0 ? (int32_t)(s / 2 + 0.5) : 1;
        e.t = B.b - t; fill(c, e, GOLD, 255u);
        e.t = B.b - 2 * t; e.b = B.b - t; fill(c, e, GOLD_LO, 255u);
    }
    for (i = 0; i < g_menu.n; i++) {
        SkRect R = hr(c, &g_menu.it[i]);
        uint32_t cp[32];
        size_t n = pmst_cp1252((const uint8_t *)g_menu.label[i], strlen(g_menu.label[i]), cp, 32);
        double cap = common, icon = bh * 0.62, gap = bh * 0.14, w;
        double room = (R.r - R.l) - (bh * 0.40 > 4.0 ? bh * 0.40 : 4.0);   /* clear of the dividers */
        int use_icon = i < 8 && A.icon[i] >= 0;
        if (g_menu.sel == i) {
            SkRect e = R;
            e.b = B.b - 2;
            fill(c, e, 0x3A3F42u, 150u);
            e.t = B.b - (int32_t)(s + 1.5);
            fill(c, e, GOLD_HI, 255u);
        }
        w = text_width(&A.caps, cp, n, cap) + (use_icon ? icon + gap : 0.0);
        if (w > room && use_icon) {
            use_icon = 0;
            w = text_width(&A.caps, cp, n, cap);
        }
        {
            double x = R.l + ((R.r - R.l) - w) / 2.0;
            double base = B.t + (bh + cap) / 2.0;
            if (use_icon) {
                SkRect q;
                q.l = (int32_t)x;
                q.t = B.t + (int32_t)((bh - icon) / 2);
                q.r = q.l + (int32_t)icon;
                q.b = q.t + (int32_t)icon;
                image(c, q, A.icon[i], 0, g_menu.grey[i] ? 110u : 255u);
                x += icon + gap;
            }
            text(c, &A.caps, cp, n, x, base, cap, g_menu.grey[i] ? 0x7A7468u : CAPS_INK);
        }
        if (i + 1 < g_menu.n) {
            SkRect e;
            int32_t t = s >= 2.0 ? 2 : 1;
            e.l = R.r - t / 2;
            e.r = e.l + 1;
            e.t = B.t + bh / 4;
            e.b = B.b - bh / 4;
            fill(c, e, GOLD, 220u);
            if (t > 1) {
                e.l++;
                e.r++;
                fill(c, e, GOLD_LO, 200u);
            }
        }
    }
}

/* ---- a caption -------------------------------------------------------------------------------------------- */
static void paint_caption(Ctx *c, const SkWnd *w)
{
    SkRect C = hr(c, &w->cap);
    SkRect keep[3];
    int32_t ch = C.b - C.t;
    uint32_t cp[64];
    size_t n;
    char label[64];
    double cap = ch * 0.40, tw;
    int k;
    keep[0] = hr(c, &w->sys);
    keep[1] = hr(c, &w->mn);
    keep[2] = hr(c, &w->mx);
    {
        /* the caption less its boxes: the boxes keep the pack's chrome art */
        SkRect saved = c->clip;
        int32_t l = C.l, r = C.r;
        for (k = 0; k < 3; k++) {
            if (empty(&w->sys) && k == 0) continue;
            if (empty(&w->mn) && k == 1) continue;
            if (empty(&w->mx) && k == 2) continue;
            if (keep[k].r <= C.l + (C.r - C.l) / 2) {
                if (keep[k].r > l) l = keep[k].r;
            } else if (keep[k].l < r) {
                r = keep[k].l;
            }
        }
        if (c->clip.l < l) c->clip.l = l;
        if (c->clip.r > r) c->clip.r = r;
        texture(c, C, A.tex_menubar, C.l, C.t, (double)ch / 64.0);
        {
            SkRect e = C;
            e.t = C.b - 1;
            fill(c, e, GOLD, 255u);
        }
        pmsk_menu_label(w->text, label, (int)sizeof label);
        n = pmst_cp1252((const uint8_t *)label, strlen(label), cp, 64);
        while ((tw = text_width(&A.caps, cp, n, cap)) > (r - l) - 8 && cap > ch * 0.25) {
            cap *= 0.92;
        }
        text(c, &A.caps, cp, n, l + ((r - l) - tw) / 2.0, C.t + (ch + cap) / 2.0, cap,
             w->active ? CAPS_INK : 0xA89F8Cu);
        c->clip = saved;
    }
}

/* ---- the Status panel ----------------------------------------------------------------------------------------- */
static uint32_t mirror_word(void *ctx, int32_t x, int32_t y)
{
    (void)ctx;
    return pmod_mirror_word(x, y);
}

/* MODERN-32: pmsk_card_state's readers of the mirror (card_kind is defined with the pack's kinds below) */
static uint8_t mirror_index(void *ctx, int32_t x, int32_t y)
{
    (void)ctx;
    return pmod_mirror_index(x, y);
}
static int card_kind(void *ctx, uint32_t w);

/* The pack's rectangle assets of the kinds the overlays read (built once a pack, lazily; again while some file names
 * are still unknown, at most once a present): for each kind the asset indices whose file name holds the kind's
 * needle, ordered by picture id, then by their pack order, so a picture's assets of a kind are one short range,
 * searched in pack order (the first match as before) with no name compared per pixel */
enum { PK_UNIT, PK_RESEARCH, PK_WARMING, PK_CITY7, PK_FORT, PK_FRAME, PK_N };   /* MODERN-49: FRAME */
static const char *const k_pk_needle[PK_N] = {"__unit__", "__status__research_", "__status__warming_",
                                              "__icon__city7__", "__city__city_walls", "pic200__frame__"};
static struct {
    const PmodPack *pack;
    int32_t nassets;
    int32_t unnamed;                    /* the rectangle assets whose name was unknown at the build */
    uint32_t gen;                       /* the present of the last build */
    int built;
    int32_t *ix[PK_N];
    int32_t n[PK_N];
} g_pix;

static int pix_cmp(const void *a, const void *b)
{
    const PmodPack *pk = g_pix.pack;
    int32_t i = *(const int32_t *)a, j = *(const int32_t *)b;
    int32_t pi = pk->assets[i].pic, pj = pk->assets[j].pic;
    return pi != pj ? (pi < pj ? -1 : 1) : (i < j ? -1 : (i > j));
}

static void pix_free(void)
{
    int k;
    for (k = 0; k < PK_N; k++) {
        host_free(g_pix.ix[k]);
    }
    memset(&g_pix, 0, sizeof g_pix);
}

static int pix_ready(const PmodPack *pk)
{
    int32_t i;
    int k;
    if (pk == NULL) {
        return 0;
    }
    if (g_pix.pack == pk && g_pix.nassets == pk->nassets && g_pix.built &&
        (g_pix.unnamed == 0 || g_pix.gen == g_gen)) {
        return 1;
    }
    pix_free();
    g_pix.pack = pk;
    g_pix.nassets = pk->nassets;
    g_pix.gen = g_gen;
    for (k = 0; k < PK_N && pk->nassets > 0; k++) {
        g_pix.ix[k] = (int32_t *)host_alloc(sizeof(int32_t) * (size_t)pk->nassets);
        if (g_pix.ix[k] == NULL) {
            pix_free();
            return 0;
        }
    }
    for (i = 0; i < pk->nassets; i++) {
        const char *name;
        if (pk->assets[i].w <= 0) {
            continue;
        }
        name = pmod_file_name(pk->assets[i].e.file);
        if (name == NULL) {
            g_pix.unnamed++;
            continue;
        }
        for (k = 0; k < PK_N; k++) {
            if (strstr(name, k_pk_needle[k]) != NULL) {
                g_pix.ix[k][g_pix.n[k]++] = i;
            }
        }
    }
    for (k = 0; k < PK_N; k++) {
        if (g_pix.n[k] > 1) {
            qsort(g_pix.ix[k], (size_t)g_pix.n[k], sizeof g_pix.ix[k][0], pix_cmp);
        }
    }
    g_pix.built = 1;
    return 1;
}

/* the first pack asset (in pack order) of kind `kind` (PK_*) of the picture rectangle under PIC word w, or NULL */
static const PmodAsset *pic_find(uint32_t w, int kind)
{
    const PmodPack *pk = pmod_pack();
    const PmodPic *pic = pmod_pic(w16q_prov_pic_id(w));
    int32_t x = (int32_t)w16q_prov_pic_x(w), y = (int32_t)w16q_prov_pic_y(w);
    int32_t lo = 0, hi, id, k;
    const int32_t *ix;
    if (pic == NULL || !pix_ready(pk)) {
        return NULL;
    }
    ix = g_pix.ix[kind];
    id = (int32_t)pic->id;
    hi = g_pix.n[kind];
    while (lo < hi) {                   /* the picture's first asset of the kind */
        int32_t m = lo + (hi - lo) / 2;
        if (pk->assets[ix[m]].pic < id) {
            lo = m + 1;
        } else {
            hi = m;
        }
    }
    for (k = lo; k < g_pix.n[kind] && pk->assets[ix[k]].pic == id; k++) {
        const PmodAsset *a = &pk->assets[ix[k]];
        if (x >= a->x && y >= a->y && x < a->x + a->w && y < a->y + a->h) {
            return a;
        }
    }
    return NULL;
}

/* the pack's art file of the picture rectangle under PIC word w; -1 none */
static int32_t pic_art(uint32_t w, int kind)
{
    const PmodAsset *a = pic_find(w, kind);
    return a != NULL ? a->e.file : -1;
}

/* the status client read: its lines and the pictures (a unit: the first of the square's others, the research bulb, the
 * warming sun) */
static void read_status(const SkWnd *w, int whole)
{
    uint64_t h = 1469598103934665603ull;
    int32_t x, y;
    if (!whole) {
        return;                         /* part of it is covered: keep the last reading */
    }
    for (y = w->c.t; y < w->c.b; y++) { /* the client's words: unchanged, the reading stands */
        for (x = w->c.l; x < w->c.r; x++) {
            h = (h ^ pmod_mirror_word(x, y)) * 1099511628211ull;
        }
    }
    h = fnv(fnv(h, &w->c, sizeof w->c), &g_pix.pack, sizeof g_pix.pack);
    if (h == g_status_hash && pmod_pack() == g_pix.pack) {
        return;
    }
    g_status_hash = h;
    g_nlines = pmsk_read_lines(mirror_word, NULL, w->c.l, w->c.t, w->c.r, w->c.b, 16, g_lines, SK_LINES);
    g_unit_file = g_bulb_file = g_sun_file = -1;
    for (y = w->c.t; y < w->c.b && (g_unit_file < 0 || g_bulb_file < 0 || g_sun_file < 0); y++) {
        for (x = w->c.l; x < w->c.r; x++) {
            uint32_t wd = pmod_mirror_word(x, y);
            if ((wd >> W16_PROV_KIND_SHIFT) != W16_PROV_PIC) {
                continue;
            }
            if (g_unit_file < 0) {
                g_unit_file = pic_art(wd, PK_UNIT);
            }
            if (g_bulb_file < 0) {
                g_bulb_file = pic_art(wd, PK_RESEARCH);
            }
            if (g_sun_file < 0) {
                g_sun_file = pic_art(wd, PK_WARMING);
            }
        }
    }
}

/* the pack file of the first asset whose file name holds `needle`, -1 none */
static int32_t asset_file(const char *needle)
{
    const PmodPack *pk = pmod_pack();
    int32_t i;
    for (i = 0; pk != NULL && i < pk->nassets; i++) {
        const char *name = pmod_file_name(pk->assets[i].e.file);
        if (name != NULL && strstr(name, needle) != NULL) {
            return pk->assets[i].e.file;
        }
    }
    return -1;
}

static int has(const PmskLine *l, uint8_t ch)
{
    int i;
    for (i = 0; i < l->n; i++) {
        if (l->ch[i] == ch) {
            return 1;
        }
    }
    return 0;
}

static int is_year(const PmskLine *l)
{
    return l->n >= 4 && ((l->ch[l->n - 2] == 'B' && l->ch[l->n - 1] == 'C') ||
                         (l->ch[l->n - 2] == 'A' && l->ch[l->n - 1] == 'D'));
}

/* a line's characters as code points, the bytes in [from, to) without the given picture characters */
static size_t line_cps(const PmskLine *l, int from, int to, uint32_t *out, size_t max)
{
    uint8_t b[PMSK_LINE_MAX];
    int i, n = 0;
    for (i = from; i < to && i < l->n; i++) {
        if (l->face != 0 && (l->ch[i] == '$' || l->ch[i] == '#')) {
            continue;
        }
        b[n++] = l->ch[i];
    }
    while (n > 0 && b[n - 1] == ' ') {
        n--;
    }
    i = 0;
    while (i < n && b[i] == ' ') {
        i++;
    }
    return cps(b + i, (size_t)(n - i), l->face, out, max);
}

static void paint_status(Ctx *c, const SkWnd *w, double s)
{
    SkRect wc = w->c;
    SkRect C;
    int32_t pad = (int32_t)(4 * s + 0.5);
    int32_t t = s >= 2.0 ? (int32_t)(s / 1.5) : 1;
    SkRect W, B, U;
    int stat[SK_LINES];
    int nstat = 0, i;
    int32_t rows, rowh;
    double cap;
    uint32_t cp[PMSK_LINE_MAX];
    size_t n;
    wc.b += c->ext;                     /* D2: on the windowless canvas the Status piece reaches the canvas's bottom */
    C = hr(c, &wc);
    texture(c, C, A.tex_sidebar, C.l, C.t, 1.0);
    for (i = 0; i < g_nlines; i++) {
        stat[i] = has(&g_lines[i], '$') || (g_lines[i].face != 0 && has(&g_lines[i], '#')) || is_year(&g_lines[i]);
        nstat += stat[i];
    }
    /* the water bar */
    W.l = C.l + pad;
    W.r = C.r - pad;
    W.t = C.t + pad;
    W.b = W.t + (int32_t)(24 * s + 0.5);
    texture(c, W, A.tex_water >= 0 ? A.tex_water : A.tex_sidebar, W.l, W.t,
            A.tex_water >= 0 ? (double)(W.b - W.t) / 128.0 : 1.0);
    bevel(c, W, t);
    /* the status box: the population, the year, the treasury with the rates and the research bulb (D5) */
    rows = nstat > 2 ? nstat : 2;
    rowh = (int32_t)(16 * s + 0.5);
    B.l = W.l;
    B.r = W.r;
    B.t = W.b + pad;
    B.b = B.t + rows * rowh + 2 * pad;
    bevel(c, B, t);
    cap = rowh * 0.46;
    {
        int row = 0;
        for (i = 0; i < g_nlines; i++) {
            const PmskLine *l = &g_lines[i];
            double base;
            double x = B.l + pad;
            double ic = rowh * 0.86;
            SkRect q;
            if (!stat[i]) {
                continue;
            }
            base = B.t + pad + row * rowh + (rowh + cap) / 2.0;
            q.t = B.t + pad + row * rowh + (int32_t)((rowh - ic) / 2);
            q.b = q.t + (int32_t)ic;
            if (is_year(l)) {
                q.l = (int32_t)x;
                q.r = q.l + (int32_t)ic;
                image(c, q, A.hourglass, 0, 255u);
                x += ic + pad;
                n = line_cps(l, 0, l->n, cp, PMSK_LINE_MAX);
                text(c, &A.body, cp, n, x, base, cap, IVORY);
            } else if (l->face != 0 && has(l, '$')) {
                int k = 0;
                while (k < l->n && l->ch[k] != '$') {
                    k++;
                }
                q.l = (int32_t)x;
                q.r = q.l + (int32_t)ic;
                image(c, q, A.coins, 0, 255u);
                x += ic + pad;
                n = line_cps(l, 0, k, cp, PMSK_LINE_MAX);
                text(c, &A.body, cp, n, x, base, cap, IVORY);
                x = B.l + pad + (B.r - B.l) * 0.42;
                q.l = (int32_t)x;
                q.r = q.l + (int32_t)ic;
                /* science (D5): the core's research bulb in its current state (the pack's art of the picture the
                   core drew), beside the tax, luxury and science rates */
                image(c, q, g_bulb_file, 0, 255u);
                x += ic + pad;
                n = line_cps(l, k + 1, l->n, cp, PMSK_LINE_MAX);
                text(c, &A.body, cp, n, x, base, cap, IVORY);
            } else {
                if (A.citizen == -2) {
                    A.citizen = asset_file("__icon__citizen__2");
                }
                if (A.citizen >= 0) {
                    SkRect f = q;
                    f.l = (int32_t)x + (int32_t)(ic / 4);
                    f.r = f.l + (int32_t)(ic / 2);
                    image(c, f, A.citizen, 0, 255u);
                }
                n = line_cps(l, 0, l->n, cp, PMSK_LINE_MAX);
                text(c, &A.body, cp, n, x + ic + pad, base, cap, IVORY);
                if (g_sun_file >= 0) {
                    q.r = B.r - pad;
                    q.l = q.r - (int32_t)ic;
                    image(c, q, g_sun_file, 0, 255u);
                }
            }
            row++;
        }
    }
    /* the unit box: the portrait in its gold frame, the unit's lines beside it, the laurel below */
    U.l = B.l;
    U.r = B.r;
    U.t = B.b + pad;
    U.b = C.b - pad;
    if (U.b - U.t < 4 * pad) {
        return;
    }
    bevel(c, U, t);
    {
        int32_t pw = (U.r - U.l) * 30 / 100;
        int32_t uf = -1;
        SkRect P;
        double tx, y, ucap = 9.0 * s, lh;
        int32_t textb = U.t;
        int k = pmsk_status_unit(g_lines, g_nlines, stat);
        P.l = U.l + 2 * pad;
        P.t = U.t + 2 * pad;
        P.r = P.l + pw;
        P.b = P.t + pw * 11 / 10;
        /* MODERN-32: the unit the lines name first.  The pictures the core draws in the panel are the OTHER units of
         * the active unit's square (DrawUnitInfoPanel 11F0:4D25/4D5B: the city's garrison slots and the stack, never
         * the unit itself), so with a stack or in a city the first of them showed another unit's figure; they stay the
         * portrait only when no line names a unit */
        if (k >= 0 && A.figure[k] == -2) {
            char name[32];
            snprintf(name, sizeof name, "pic200__unit__%02d.", k);
            A.figure[k] = asset_file(name);
        }
        /* the unit's map figure, as the core's own unit picture shows it (the sample's portrait) */
        uf = pmsk_status_file(k, A.figure, A.portrait, g_unit_file);
        if (uf >= 0) {
            SkRect in = P;
            fill(c, P, 0x15181Au, 255u);
            in.l += 2 * t;
            in.t += 2 * t;
            in.r -= 2 * t;
            in.b -= 2 * t;
            image(c, in, uf, 0, 255u);
            bevel(c, P, t);
            tx = P.r + 2 * pad;
        } else {
            tx = U.l + 2 * pad;
        }
        /* one size for all lines, the largest that fits the column */
        for (i = 0; i < g_nlines; i++) {
            double tw;
            if (stat[i]) {
                continue;
            }
            n = line_cps(&g_lines[i], 0, g_lines[i].n, cp, PMSK_LINE_MAX);
            tw = text_width(&A.body, cp, n, ucap);
            if (tw > (U.r - 2 * pad) - tx && tw > 0.0) {
                ucap *= ((U.r - 2 * pad) - tx) / tw;
            }
        }
        lh = ucap * 1.75;
        y = U.t + 2 * pad + ucap * 1.25;
        for (i = 0; i < g_nlines; i++) {
            if (stat[i] || y > U.b - pad) {
                continue;
            }
            n = line_cps(&g_lines[i], 0, g_lines[i].n, cp, PMSK_LINE_MAX);
            text(c, &A.body, cp, n, tx, y, ucap, IVORY);
            textb = (int32_t)(y + ucap * 0.4);
            y += lh;
        }
        if (P.b > textb && uf >= 0) {
            textb = P.b;
        }
        if (A.laurel >= 0) {
            int32_t avail = U.b - 2 * pad - textb - 2 * pad;
            int32_t size = (U.r - U.l) * 58 / 100;
            if (size > avail) {
                size = avail;
            }
            if (size >= (U.r - U.l) / 4) {
                SkRect q;
                q.l = U.l + ((U.r - U.l) - size) / 2;
                q.r = q.l + size;
                q.b = U.b - 3 * pad;
                q.t = q.b - size;
                image(c, q, A.laurel, 0, 255u);
            }
        }
    }
}

/* ---- the city screen (the accepted city view of 2026-11-03) ------------------------------------------------------- */
/* The core paints the Food Storage and production panels with the panel border's colour (MATERIAL 31), which the pack
 * draws as the border's gold; a 31 pixel off the band's edge is a fill, not a line, and shows the panels' stone
 * (MATERIAL 32's art; MODERN-49: before, only a 31 pixel inside a whole 7 x 7 of 31, paint_city).
 * MODERN-47 (the user's report of 2026-11-09 UTC: "For modern graphics, every unit is seen with a rectangle around them
 * from the city window, that rectangle shall not present"): no unit cards.  MODERN-19 to MODERN-32 painted each unit
 * the core drew in the dialog (the units supported, the units present, the units on the city's map squares) as a card
 * over its counter's rectangle: the figure on charcoal in a gold bevel (steel when sentried), the walls whole over a
 * fortified one, the order letter.  Now the composite's own drawing shows, as for the window's other pictures and the
 * units on the map: the pack's figure (pic200/unit/NN) in its civilization's colour on the window's ground, a
 * sentried unit in the sentry look (pmod_sentry_look: the core's grey verified through two substitutions), the core's
 * order letter in the core's font, a stack's shape under its unit on the city's map.  The core's walls over a
 * fortified unit (DrawUnitAt 1110:0FF6: DrawMapSprite 0x1D, pic200's city-walls frame at 418, 226) read as a frame
 * again (the pack's walls art at the classic frame's pixels: corner brackets), so the composite leaves them out in the
 * city window (pmod_comp.c fw_hide; the map keeps its walls) and, by the lead's decision of 2026-11-09 UTC, this
 * overlay writes the state the cards showed by their frame as a letter at the unit's lower right, frameless: 'F'
 * fortified, 'S' sentried (pmsk_unit_mark; none where the core wrote its own order letter), ivory in the panels' text
 * face (the buttons' labels) with a shadow. */
#define SK_FILL_R 3
#define SK_UNITS 48
typedef struct SkUnit {
    SkRect r;                           /* logical: the unit's picture (on the city's map at its 3/4 size) */
    int letter;                         /* pmsk_unit_mark: 'F', 'S' or 0 */
} SkUnit;
static SkUnit g_units[SK_UNITS];
static int g_nunits;
/* MODERN-49 (the user's report of 2026-11-12: "units in the left pane over draws shields and unhappy faces"): below a
 * unit the dialog lists (the units supported, the units present) the core draws its upkeep icons (pic200/icon/city7:
 * the shield, the unhappy face, the food) and then the unit's 30 pixel picture over them: the classic picture is
 * opaque (the unit's card), its lower rows hide the icons' tops, so the icons show only their lower halves under the
 * card.  The pack's figure has no card since MODERN-47: the icons' tops were missing, the shield and the face cut flat
 * under the figure.  Each icon whose rectangle meets a listed unit's is drawn whole by this overlay, over the figure:
 * the icon's art at its classic rectangle */
#define SK_ICONS 64
typedef struct SkIcon {
    SkRect r;                           /* logical: the icon's 14 x 14 rectangle */
    int32_t file;                       /* its art */
} SkIcon;
static SkIcon g_icons[SK_ICONS];
static int g_nicons;
/* MODERN-50 (the user's report of 2026-11-13: "Food Storage font size is too big to fit in its area, and the font is
 * garbled/wrong", "The production item name (Mfg. Plant in this case) font is garbled and wrong", "These two fonts'
 * sizes shall be the same"): the panes' headings (the core's white face-16 text on the MATERIAL 31 bands).  Since
 * MODERN-49 a band's inside is the stone (paint_city), painted over the composite's pack glyph wherever the classic
 * glyph had no pixel: the ink showed only on the classic glyph's pixels (ragged, double-struck), and the atlas glyph
 * reached past the strip.  The composite now draws a heading's glyph pixels as the band (pmod_comp.c glyph_head, the
 * same test as head_px); this overlay writes each heading in the panes' Modern face (the Exit button's), ivory,
 * centred in its strip, every heading at one size: the largest at which each fits its strip */
#define SK_HEADS 4
typedef struct SkHead {
    SkRect r;                           /* logical: the strip, its gold rule included */
    PmskLine line;
} SkHead;
static SkHead g_heads[SK_HEADS];
static int g_nheads;

/* the city screen's own push buttons (Exit, the improvement list's scroll arrows): the core paints them with the
 * Windows 3.1 button colours (a MATERIAL 7 face in white, grey and black edges); the accepted city view's are small
 * charcoal buttons in a thin gold frame, a gold chevron or the label in the cream serif */
#define SK_BTNS 12
typedef struct SkBtn {
    SkRect r;                           /* logical, the edges included */
    int dir;                            /* the arrow: 0 none (a label), 1 down, 2 up, 3 left, 4 right */
    int nl;
    PmskLine label;
} SkBtn;
static SkBtn g_btn[SK_BTNS];
static int g_nbtn;

/* the pack asset of kind `kind` (PK_*) under PIC word w, or NULL */
static const PmodAsset *pic_asset(uint32_t w, int kind)
{
    return pic_find(w, kind);
}

/* MODERN-32: a picture claim over a city-window unit: 2 the walls over a fortified unit, 1 a unit's figure, 0 else */
static int card_kind(void *ctx, uint32_t w)
{
    (void)ctx;
    return pic_asset(w, PK_FORT) != NULL ? 2 : pic_asset(w, PK_UNIT) != NULL ? 1 : 0;
}

static int mat_is(int32_t x, int32_t y, uint32_t index)
{
    uint32_t w = pmod_mirror_word(x, y);
    return (w >> W16_PROV_KIND_SHIFT) == W16_PROV_MATERIAL && w16q_prov_material_index(w) == index;
}

static int mat_edge(int32_t x, int32_t y)
{
    uint32_t w = pmod_mirror_word(x, y);
    uint32_t i = w16q_prov_material_index(w);
    return (w >> W16_PROV_KIND_SHIFT) == W16_PROV_MATERIAL && (i == 0u || i == 8u || i == 15u || i == 248u || i == 255u);
}

/* the buttons inside the client: a face of MATERIAL 7 whose top left neighbours are a light edge, grown over its
 * edges (at most three pixels a side); the arrow (MATERIAL 248 or 0 inside the face) gives the direction */
static void btn_scan(const SkWnd *w)
{
    int32_t x, y, k;
    g_nbtn = 0;
    for (y = w->c.t + 1; y < w->c.b && g_nbtn < SK_BTNS; y++) {
        for (x = w->c.l + 1; x < w->c.r && g_nbtn < SK_BTNS; x++) {
            SkBtn *b;
            SkRect f;
            int32_t ax0 = 1 << 30, ay0 = 1 << 30, ax1 = -1, ay1 = -1, i, j, inside = 0;
            if (!mat_is(x, y, 7u) || !mat_edge(x - 1, y) || !mat_edge(x, y - 1)) {
                continue;
            }
            for (k = 0; k < g_nbtn; k++) {
                if (x >= g_btn[k].r.l && x < g_btn[k].r.r && y >= g_btn[k].r.t && y < g_btn[k].r.b) {
                    inside = 1;
                    break;
                }
            }
            if (inside) {
                continue;
            }
            f.l = x;
            f.t = y;
            f.r = x;
            while (f.r < w->c.r && mat_is(f.r, y, 7u)) {
                f.r++;
            }
            f.b = y;
            while (f.b < w->c.b && mat_is(x, f.b, 7u)) {
                f.b++;
            }
            if (f.r - f.l < 10 || f.b - f.t < 6) {
                continue;
            }
            b = &g_btn[g_nbtn];
            memset(b, 0, sizeof *b);
            b->r = f;
            for (k = 0; k < 3 && b->r.l > w->c.l && mat_edge(b->r.l - 1, (f.t + f.b) / 2); k++) b->r.l--;
            for (k = 0; k < 3 && b->r.t > w->c.t && mat_edge((f.l + f.r) / 2, b->r.t - 1); k++) b->r.t--;
            for (k = 0; k < 3 && b->r.r < w->c.r && mat_edge(b->r.r, (f.t + f.b) / 2); k++) b->r.r++;
            for (k = 0; k < 3 && b->r.b < w->c.b && mat_edge((f.l + f.r) / 2, b->r.b); k++) b->r.b++;
            for (j = f.t + 1; j < f.b - 1; j++) {
                for (i = f.l + 1; i < f.r - 1; i++) {
                    if (mat_is(i, j, 248u) || mat_is(i, j, 0u)) {
                        if (i < ax0) ax0 = i;
                        if (i > ax1) ax1 = i;
                        if (j < ay0) ay0 = j;
                        if (j > ay1) ay1 = j;
                    }
                }
            }
            if (ax1 >= ax0 && ay1 >= ay0) {
                int32_t top = 0, bot = 0, lef = 0, rig = 0;
                for (i = ax0; i <= ax1; i++) {
                    top += mat_is(i, ay0, 248u) || mat_is(i, ay0, 0u);
                    bot += mat_is(i, ay1, 248u) || mat_is(i, ay1, 0u);
                }
                for (j = ay0; j <= ay1; j++) {
                    lef += mat_is(ax0, j, 248u) || mat_is(ax0, j, 0u);
                    rig += mat_is(ax1, j, 248u) || mat_is(ax1, j, 0u);
                }
                if (ax1 - ax0 >= ay1 - ay0) {
                    b->dir = top > bot ? 1 : 2;
                } else {
                    b->dir = lef > rig ? 4 : 3;
                }
            } else {
                b->nl = pmsk_read_lines(mirror_word, NULL, f.l, f.t - 4, f.r, f.b, 12, &b->label, 1);
            }
            g_nbtn++;
        }
    }
}

/* the distance from (px, py) to the segment (ax, ay)-(bx, by) */
static double seg_dist(double px, double py, double ax, double ay, double bx, double by)
{
    double dx = bx - ax, dy = by - ay, t = 0.0, l2 = dx * dx + dy * dy;
    if (l2 > 0.0) {
        t = ((px - ax) * dx + (py - ay) * dy) / l2;
        t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
    }
    dx = px - (ax + t * dx);
    dy = py - (ay + t * dy);
    return sqrt(dx * dx + dy * dy);
}

static void paint_btn(Ctx *c, const SkBtn *b, double s)
{
    SkRect H = hr(c, &b->r);
    int32_t t = s >= 2.0 ? (int32_t)(s / 1.5) : 1;
    int32_t hx, hy, h = H.b - H.t;
    int32_t y;
    int owner = c->owner;
    /* the button may be a child window of the dialog (the city's Exit and arrows are): its pixels are its own */
    c->owner = window_at((b->r.l + b->r.r) / 2, (b->r.t + b->r.b) / 2);
    if (c->owner != owner && c->owner >= 0 &&
        (g_w[c->owner].w.l < b->r.l - 2 || g_w[c->owner].w.r > b->r.r + 2 || g_w[c->owner].w.t < b->r.t - 2 ||
         g_w[c->owner].w.b > b->r.b + 2)) {
        c->owner = owner;               /* not the button's own window: the dialog's */
    }
    for (y = H.t; y < H.b; y++) {       /* the charcoal face, a little lighter at the top */
        SkRect e = H;
        double f = h > 1 ? (double)(y - H.t) / (h - 1) : 0.0;
        uint32_t v = (uint32_t)(0x34 - f * 0x14);
        e.t = y;
        e.b = y + 1;
        fill(c, e, (v << 16) | ((v + 3u) << 8) | (v + 5u), 255u);
    }
    bevel(c, H, t > 1 ? t / 2 : 1);
    if (b->dir != 0) {
        double cx = (H.l + H.r) / 2.0, cy = (H.t + H.b) / 2.0;
        double a = h * 0.22, th = s * 0.9 + 0.6;
        double x0, y0, x1, y1, x2, y2;
        if (b->dir == 1 || b->dir == 2) {
            double d = b->dir == 1 ? 1.0 : -1.0;
            x0 = cx - 1.6 * a; y0 = cy - d * a * 0.8;
            x1 = cx;           y1 = cy + d * a * 0.8;
            x2 = cx + 1.6 * a; y2 = y0;
        } else {
            double d = b->dir == 4 ? 1.0 : -1.0;
            x0 = cx - d * a * 0.8; y0 = cy - 1.6 * a;
            x1 = cx + d * a * 0.8; y1 = cy;
            x2 = x0;               y2 = cy + 1.6 * a;
        }
        for (hy = (int32_t)(cy - 2.0 * a - th); hy <= (int32_t)(cy + 2.0 * a + th); hy++) {
            if (hy < c->clip.t || hy >= c->clip.b) {
                continue;
            }
            for (hx = (int32_t)(cx - 2.0 * a - th); hx <= (int32_t)(cx + 2.0 * a + th); hx++) {
                double d0 = seg_dist(hx + 0.5, hy + 0.5, x0, y0, x1, y1);
                double d1 = seg_dist(hx + 0.5, hy + 0.5, x1, y1, x2, y2);
                double d = (d0 < d1 ? d0 : d1) - th / 2.0;
                double cov = d <= -0.5 ? 1.0 : (d >= 0.5 ? 0.0 : 0.5 - d);
                if (cov > 0.0) {
                    put(c, hx, hy, GOLD_HI, (uint32_t)(cov * 255.0 + 0.5));
                }
            }
        }
    } else if (b->nl > 0) {
        uint32_t cp[PMSK_LINE_MAX];
        size_t n = cps(b->label.ch, (size_t)b->label.n, b->label.face, cp, PMSK_LINE_MAX);
        double cap = h * 0.36, tw;
        while ((tw = text_width(&A.body, cp, n, cap)) > (H.r - H.l) - 4 * t && cap > h * 0.2) {
            cap *= 0.92;
        }
        text(c, &A.body, cp, n, H.l + ((H.r - H.l) - tw) / 2.0, H.t + (h + cap) / 2.0, cap, IVORY);
    }
    c->owner = owner;
}

/* 1 when the dialog is the city screen (its resource rows: the city7 yield icons); its units in g_units (MODERN-47:
 * each one's picture rectangle and state letter) */
static int city_scan(const SkWnd *w)
{
    int32_t x, y, k;
    int city = 0;
    uint8_t drop[SK_UNITS];
    /* the city's map (ProcessCity 1030:083D: 5 x 5 squares of 24 pixels from client pixel (214, 44), SetTileScale(3,
     * 4)): its units' pictures are drawn at 3/4 of their size */
    int32_t bx = w->c.l + 214, by = w->c.t + 44;
    g_nunits = 0;
    g_nicons = 0;
    for (y = w->c.t; y < w->c.b; y += 2) {
        for (x = w->c.l; x < w->c.r; x += 2) {
            uint32_t wd = pmod_mirror_word(x, y);
            const PmodAsset *a;
            int32_t dx, dy;
            SkRect r;
            if ((wd >> W16_PROV_KIND_SHIFT) != W16_PROV_PIC) {
                continue;
            }
            if (pic_asset(wd, PK_CITY7) != NULL) {
                city = 1;
                continue;
            }
            a = pic_asset(wd, PK_UNIT);
            if (a == NULL) {
                continue;
            }
            dx = (int32_t)w16q_prov_pic_x(wd) - a->x;
            dy = (int32_t)w16q_prov_pic_y(wd) - a->y;
            if (x >= bx && y >= by && x < bx + 5 * 24 && y < by + 5 * 24) {
                r.l = x - dx * 3 / 4;   /* the estimate lies at the corner or a pixel past it */
                r.t = y - dy * 3 / 4;
                r.r = r.l + (a->w * 3 + 3) / 4;
                r.b = r.t + (a->h * 3 + 3) / 4;
            } else {
                r.l = x - dx;
                r.t = y - dy;
                r.r = r.l + a->w;
                r.b = r.t + a->h;
            }
            for (k = 0; k < g_nunits; k++) {
                if (g_units[k].r.l - r.l <= 1 && r.l - g_units[k].r.l <= 1 && g_units[k].r.t - r.t <= 1 &&
                    r.t - g_units[k].r.t <= 1) {
                    break;
                }
            }
            if (k == g_nunits && g_nunits < SK_UNITS) {
                memset(&g_units[g_nunits], 0, sizeof g_units[0]);
                g_units[g_nunits].r = r;
                g_nunits++;
            }
        }
    }
    /* a stack on the city's map: the plain shape 2 pixels down and right under its unit (DrawUnit 1110:0F70): the
     * unit's letter only */
    for (k = 0; k < g_nunits; k++) {
        int32_t i;
        drop[k] = 0u;
        for (i = 0; i < g_nunits; i++) {
            int32_t ex = g_units[k].r.l - g_units[i].r.l, ey = g_units[k].r.t - g_units[i].r.t;
            if (ex >= 1 && ex <= 3 && ey >= 1 && ey <= 3) {
                drop[k] = 1u;
            }
        }
    }
    for (k = 0, y = 0; k < g_nunits; k++) {
        if (!drop[k]) {
            g_units[y++] = g_units[k];
        }
    }
    g_nunits = (int)y;
    for (k = 0; k < g_nunits; k++) {    /* MODERN-49: the icons a listed unit's picture covers in part */
        const SkRect *u = &g_units[k].r;
        if (u->l >= bx && u->t >= by && u->l < bx + 5 * 24 && u->t < by + 5 * 24) {
            continue;                   /* the city's map: no icons */
        }
        for (y = u->t; y < u->b + 14; y++) {    /* the claims below its picture's foot (the icons' lower rows) */
            for (x = u->l - 14; x < u->r + 14; x++) {
                uint32_t wd;
                const PmodAsset *a;
                SkRect r;
                int32_t i;
                if (x < w->c.l || y < w->c.t || x >= w->c.r || y >= w->c.b) {
                    continue;
                }
                wd = pmod_mirror_word(x, y);
                if ((wd >> W16_PROV_KIND_SHIFT) != W16_PROV_PIC || (a = pic_asset(wd, PK_CITY7)) == NULL ||
                    a->e.file < 0) {
                    continue;
                }
                r.l = x - ((int32_t)w16q_prov_pic_x(wd) - a->x);    /* drawn 1:1 off the map */
                r.t = y - ((int32_t)w16q_prov_pic_y(wd) - a->y);
                r.r = r.l + a->w;
                r.b = r.t + a->h;
                if (!(r.l < u->r && u->l < r.r && r.t < u->b && u->t < r.b)) {
                    continue;
                }
                for (i = 0; i < g_nicons; i++) {
                    if (g_icons[i].r.l == r.l && g_icons[i].r.t == r.t && g_icons[i].file == a->e.file) {
                        break;
                    }
                }
                if (i == g_nicons && g_nicons < SK_ICONS) {
                    g_icons[g_nicons].r = r;
                    g_icons[g_nicons].file = a->e.file;
                    g_nicons++;
                }
            }
        }
    }
    for (k = 0; k < g_nunits; k++) {    /* each one's state, from the pixels of its rectangle */
        PmskCard st;
        SkRect r = g_units[k].r;
        if (r.l >= bx && r.t >= by && r.l < bx + 5 * 24 && r.t < by + 5 * 24) {
            r.r--;                      /* the city's map: not the next square's first column or row */
            r.b--;
        }
        pmsk_card_state(mirror_word, mirror_index, card_kind, NULL, r.l, r.t, r.r, r.b, &st);
        g_units[k].letter = pmsk_unit_mark(&st);
    }
    return city;
}

/* MODERN-50: 1 when the glyph pixel (x, y) is a pane heading's: two pixels round it at least one MATERIAL 31 and no
 * word but glyphs, 31 and the border's MATERIAL 0 (pmod_comp.c glyph_head, which draws such a pixel as the band) */
static int head_px(int32_t x, int32_t y)
{
    int32_t dx, dy;
    int b31 = 0;
    if ((pmod_mirror_word(x, y) >> W16_PROV_KIND_SHIFT) != W16_PROV_GLYPH) {
        return 0;
    }
    for (dy = -2; dy <= 2; dy++) {
        for (dx = -2; dx <= 2; dx++) {
            uint32_t w = pmod_mirror_word(x + dx, y + dy);
            uint32_t k = w >> W16_PROV_KIND_SHIFT;
            if (k == W16_PROV_MATERIAL) {
                uint32_t i = w16q_prov_material_index(w);
                if (i == 31u) {
                    b31 = 1;
                } else if (i != 0u) {
                    return 0;
                }
            } else if (k != W16_PROV_GLYPH) {
                return 0;
            }
        }
    }
    return b31;
}

/* MODERN-50: a band's pixel for the headings' strips: a 31 or a heading's glyph */
static int head_band(int32_t x, int32_t y)
{
    uint32_t w = pmod_mirror_word(x, y);
    if ((w >> W16_PROV_KIND_SHIFT) == W16_PROV_MATERIAL && w16q_prov_material_index(w) == 31u) {
        return 1;
    }
    return head_px(x, y);
}

/* MODERN-50: the headings (g_heads): the dialog's lines of text whose glyphs are heading glyphs (head_px), each with
 * its strip: from a glyph pixel of it the band's run of 31s and heading glyphs up, down, left and right */
static void head_scan(const SkWnd *w)
{
    PmskLine ln[48];
    int n = pmsk_read_lines(mirror_word, NULL, w->c.l, w->c.t, w->c.r, w->c.b, 12, ln, 48);
    int i;
    g_nheads = 0;
    for (i = 0; i < n && g_nheads < SK_HEADS; i++) {
        int32_t x, y, gx = -1, gy = -1;
        SkRect r;
        for (y = ln[i].y; y < ln[i].y + 24 && y < w->c.b && gx < 0; y++) {
            for (x = ln[i].x; x < ln[i].x1 && x < w->c.r; x++) {
                /* a glyph of this line (its cell origin's row; the Exit button's label above the production
                 * heading reached it, "Change Production"), a heading's */
                if (y - (int32_t)w16q_prov_glyph_y(pmod_mirror_word(x, y)) == ln[i].y && head_px(x, y)) {
                    gx = x;
                    gy = y;
                    break;
                }
            }
        }
        if (gx < 0 || ln[i].n <= 0) {
            continue;
        }
        r.t = gy;
        while (r.t > w->c.t && head_band(gx, r.t - 1)) r.t--;
        r.b = gy + 1;
        while (r.b < w->c.b && head_band(gx, r.b)) r.b++;
        r.l = gx;
        while (r.l > w->c.l && head_band(r.l - 1, gy)) r.l--;
        r.r = gx + 1;
        while (r.r < w->c.r && head_band(r.r, gy)) r.r++;
        if (r.b - r.t < 7 || r.b - r.t > 24 || r.r - r.l < 16) {
            continue;
        }
        g_heads[g_nheads].r = r;
        g_heads[g_nheads].line = ln[i];
        g_nheads++;
    }
}

/* MODERN-50: the headings in the panes' face, ivory, at one cap height for all: each centred in its strip's inside
 * (the strip less its rule), its capitals' top to its descenders' foot ('H' to 'g') filling at most 0.86 of the
 * inside's height, its width at most the inside's less a margin of 0.4 cap a side */
static void paint_heads(Ctx *c)
{
    const PmstGlyph *gh = pmst_glyph(&A.body, 'H');
    const PmstGlyph *gg = pmst_glyph(&A.body, 'g');
    double d = 0.25, cap = 1e9;
    int i;
    if (g_nheads <= 0) {
        return;
    }
    if (gh != NULL && gg != NULL && gh->h > 0) {
        d = (double)(gg->oy + gg->h - A.body.ascent) / gh->h;     /* the descent below the baseline, in caps */
        d = d < 0.0 ? 0.0 : d;
    }
    for (i = 0; i < g_nheads; i++) {
        SkRect in = g_heads[i].r, H;
        uint32_t cp[PMSK_LINE_MAX];
        size_t n = cps(g_heads[i].line.ch, (size_t)g_heads[i].line.n, g_heads[i].line.face, cp, PMSK_LINE_MAX);
        double k, w1;
        in.l++; in.t++; in.r--; in.b--;
        H = hr(c, &in);
        k = 0.86 * (H.b - H.t) / (1.0 + d);
        w1 = text_width(&A.body, cp, n, 1.0);
        if (w1 > 0.0 && k * (w1 + 0.8) > (H.r - H.l)) {
            k = (H.r - H.l) / (w1 + 0.8);
        }
        cap = k < cap ? k : cap;
    }
    for (i = 0; i < g_nheads; i++) {
        SkRect in = g_heads[i].r, H;
        uint32_t cp[PMSK_LINE_MAX];
        size_t n = cps(g_heads[i].line.ch, (size_t)g_heads[i].line.n, g_heads[i].line.face, cp, PMSK_LINE_MAX);
        double tw;
        in.l++; in.t++; in.r--; in.b--;
        H = hr(c, &in);
        tw = text_width(&A.body, cp, n, cap);
        text(c, &A.body, cp, n, H.l + ((H.r - H.l) - tw) / 2.0, H.t + ((H.b - H.t) - cap * (1.0 + d)) / 2.0 + cap,
             cap, IVORY);
    }
}

/* city_scan once a present for the first dialog asked (the city screen is the only one it finds) */
static int city_of(const SkWnd *w, int idx)
{
    uint64_t h;
    int32_t x, y;
    if (g_city_gen != g_gen || g_city_wnd != idx) {
        if (g_city_gen == g_gen && g_city_is) {
            return 0;                   /* the city screen is another dialog this present */
        }
        h = fnv(fnv(1469598103934665603ull, &w->c, sizeof w->c), &g_pix.pack, sizeof g_pix.pack);
        for (y = w->c.t; y < w->c.b; y++) {     /* the dialog's words: unchanged, the scan stands */
            for (x = w->c.l; x < w->c.r; x++) {
                uint32_t wd = pmod_mirror_word(x, y);
                h = (h ^ wd) * 1099511628211ull;
                if ((wd >> W16_PROV_KIND_SHIFT) == W16_PROV_PIC) {
                    h = (h ^ pmod_mirror_index(x, y)) * 1099511628211ull;   /* MODERN-32: a unit's grey */
                }
            }
        }
        g_city_gen = g_gen;
        if (idx != g_city_wnd || h != g_city_hash || pmod_pack() != g_pix.pack) {
            g_city_wnd = idx;
            g_city_hash = h;
            g_city_is = city_scan(w);
            if (g_city_is) {
                btn_scan(w);
                head_scan(w);           /* MODERN-50 */
            } else {
                g_nbtn = 0;
                g_nheads = 0;
            }
        }
    }
    return g_city_is;
}

static int32_t material_file(int32_t index)
{
    const PmodPack *pk = pmod_pack();
    int32_t i;
    for (i = 0; pk != NULL && i < pk->nmaterials; i++) {
        if (pk->materials[i].index == index) {
            return pk->materials[i].e.file;
        }
    }
    return -1;
}

/* MODERN-49: 1 a 31 pixel, 2 a glyph (text over a band counts as the band for its edge), else 0 */
static int band31(int32_t x, int32_t y)
{
    uint32_t w = pmod_mirror_word(x, y);
    uint32_t k = w >> W16_PROV_KIND_SHIFT;
    if (k == W16_PROV_MATERIAL && w16q_prov_material_index(w) == 31u) {
        return 1;
    }
    return k == W16_PROV_GLYPH ? 2 : 0;
}

/* MODERN-49: 1 when logical pixel (gx, gy) (at (x, y) in the scanned rows run, lw x lh, when inside them) belongs to a
 * band: 31 or text; outside the client never */
static int band_at(const uint8_t *run, int32_t lw, int32_t lh, int32_t x, int32_t y, int32_t gx, int32_t gy,
                   const SkWnd *w)
{
    if (gx < w->c.l || gy < w->c.t || gx >= w->c.r || gy >= w->c.b) {
        return 0;
    }
    if (x >= 0 && y >= 0 && x < lw && y < lh) {
        return run[(size_t)y * (size_t)lw + (size_t)x] != 0u;
    }
    return band31(gx, gy) != 0;
}

static void paint_city(Ctx *c, const SkWnd *w, double s)
{
    SkRect C = hr(c, &w->c);
    int32_t file = material_file(32);
    PmodImg im;
    int32_t lx0, ly0, lx1, ly1, lw, lh, x, y, hx, hy, i;
    uint8_t *run = NULL, *fl = NULL;
    double k = s / 4.0;                 /* the stone's image pixels: 4 a logical pixel, like the pack's rules */
    /* the fills: the logical rectangle the clip covers, with a margin of SK_FILL_R for the edge test (band_at) */
    lx0 = (int32_t)floor(((double)(c->clip.l - c->L->ox)) * c->L->w / c->L->sw) - c->dx - SK_FILL_R - 1;
    ly0 = (int32_t)floor(((double)(c->clip.t - c->L->oy)) * c->L->h / c->L->sh) - c->dy - SK_FILL_R - 1;
    lx1 = (int32_t)ceil(((double)(c->clip.r - c->L->ox)) * c->L->w / c->L->sw) - c->dx + SK_FILL_R + 1;
    ly1 = (int32_t)ceil(((double)(c->clip.b - c->L->oy)) * c->L->h / c->L->sh) - c->dy + SK_FILL_R + 1;
    if (lx0 < w->c.l) lx0 = w->c.l;
    if (ly0 < w->c.t) ly0 = w->c.t;
    if (lx1 > w->c.r) lx1 = w->c.r;
    if (ly1 > w->c.b) ly1 = w->c.b;
    lw = lx1 - lx0;
    lh = ly1 - ly0;
    if (file >= 0 && lw > 0 && lh > 0 && pmod_img_get(file, &im) == 0 && im.w > 0 && im.h > 0) {
        run = (uint8_t *)host_alloc((size_t)lw * (size_t)lh);
        fl = (uint8_t *)host_alloc((size_t)lw * (size_t)lh);
    }
    if (run != NULL && fl != NULL) {
        /* MODERN-49 (the user's report of 2026-11-12: "'Food Storage' and Production Pane's frames has holes"): a 31
         * pixel is a fill unless it lies on the band's edge: a 4-neighbour neither 31 nor the band's own text
         * (GLYPH) nor outside the client.  The bands (the headings' strips, the divider between the panes, the
         * production pane's foot) show the stone inside one gold rule, a logical pixel wide, along every edge they
         * share with a pane's or the window's ground: closed frames.  Before, a 31 pixel was a fill only inside a
         * whole 7 x 7 of 31: a strip narrower than 7 (beside the headings' text, the divider, the foot) stayed gold
         * in parts and stone in others (the "holes") */
        for (y = 0; y < lh; y++) {
            uint8_t *row = run + (size_t)y * (size_t)lw;
            for (x = 0; x < lw; x++) {
                row[x] = (uint8_t)band31(lx0 + x, ly0 + y);
            }
        }
        for (y = 0; y < lh; y++) {
            for (x = 0; x < lw; x++) {
                int32_t gx = lx0 + x, gy = ly0 + y;
                uint8_t f = run[(size_t)y * (size_t)lw + (size_t)x] == 1u ||
                            (run[(size_t)y * (size_t)lw + (size_t)x] == 2u && head_px(gx, gy));   /* MODERN-50 */
                if (f) {
                    f = (uint8_t)(band_at(run, lw, lh, x - 1, y, gx - 1, gy, w) &&
                                  band_at(run, lw, lh, x + 1, y, gx + 1, gy, w) &&
                                  band_at(run, lw, lh, x, y - 1, gx, gy - 1, w) &&
                                  band_at(run, lw, lh, x, y + 1, gx, gy + 1, w));
                }
                fl[(size_t)y * (size_t)lw + (size_t)x] = f;
            }
        }
        memcpy(run, fl, (size_t)lw * (size_t)lh);
        if (pmod_img_get(file, &im) == 0) {
            for (hy = c->clip.t; hy < c->clip.b; hy++) {
                int32_t ly = (int32_t)floor(((double)(hy - c->L->oy) + 0.5) * c->L->h / c->L->sh) - c->dy - ly0;
                int32_t iy;
                if (ly < 0 || ly >= lh) {
                    continue;
                }
                iy = (int32_t)floor((double)(hy - C.t) / k) % im.h;
                if (iy < 0) iy += im.h;
                for (hx = c->clip.l; hx < c->clip.r; hx++) {
                    int32_t lx = (int32_t)floor(((double)(hx - c->L->ox) + 0.5) * c->L->w / c->L->sw) - c->dx - lx0;
                    int32_t ix;
                    if (lx < 0 || lx >= lw || !run[(size_t)ly * (size_t)lw + (size_t)lx]) {
                        continue;
                    }
                    ix = (int32_t)floor((double)(hx - C.l) / k) % im.w;
                    if (ix < 0) ix += im.w;
                    put(c, hx, hy, im.px[(size_t)iy * (size_t)im.w + (size_t)ix], 255u);
                }
            }
        }
    }
    host_free(run);
    host_free(fl);
    paint_heads(c);                     /* MODERN-50: over the strips' stone */
    for (i = 0; i < g_nicons; i++) {    /* MODERN-49: the upkeep icons under the listed units, whole */
        image(c, hr(c, &g_icons[i].r), g_icons[i].file, 0, 255u);
    }
    /* MODERN-47: each unit's state letter at its picture's lower right, frameless: ivory in the buttons' face, a shadow
     * a step down and right; its cap height 0.3 of the picture's, at least 7 host pixels (legible at 1:1) */
    for (i = 0; i < g_nunits; i++) {
        SkRect H;
        uint32_t cp;
        double cap, sh, tx, base;
        if (g_units[i].letter == 0) {
            continue;
        }
        H = hr(c, &g_units[i].r);
        cap = (H.b - H.t) * 0.3 > 7.0 ? (H.b - H.t) * 0.3 : 7.0;
        sh = cap / 8.0 > 1.0 ? cap / 8.0 : 1.0;
        cp = (uint32_t)g_units[i].letter;
        tx = H.r - sh - text_width(&A.body, &cp, 1, cap);
        base = H.b - sh;
        text(c, &A.body, &cp, 1, tx + sh, base + sh, cap, 0x000000u);
        text(c, &A.body, &cp, 1, tx, base, cap, IVORY);
    }
    for (i = 0; i < g_nbtn; i++) {
        paint_btn(c, &g_btn[i], s);
    }
}

/* ---- the boxes' options (MODERN-30) ---------------------------------------------------------------------------- */
/* a label's cap height in host pixels: this share of its row's height (the core's own text in a box's rows, as the
 * composite draws it: its capitals about 30 host pixels in rows 55 apart at 2543 x 1492) */
#define SK_RAD_CAP 0.55

/* the box's ground beside row rd: the first MATERIAL word on its top line from the right (where the control's label
 * does not reach) and its frame pixel: 1, or 0 none */
static int rad_ground(const SkRad *rd, uint32_t *w, int32_t *gx, int32_t *gy)
{
    int32_t x;
    for (x = rd->row.r - 1; x >= rd->row.l && x >= rd->row.r - 16; x--) {
        uint32_t v = pmod_mirror_word(x, rd->row.t);
        if ((v >> W16_PROV_KIND_SHIFT) == W16_PROV_MATERIAL) {
            *w = v;
            *gx = x;
            *gy = rd->row.t;
            return 1;
        }
    }
    return 0;
}

/* an entry's single image (pmod_frame_at's frame): 0 when it has several frames (not asked: no time noted), -1 when
 * its image is missing, 1 */
static int ground_entry(const PmodEntry *e, PmodImg *im)
{
    if (e->fr.n > 1) {
        return 0;
    }
    return pmod_img_get(pmod_frame_at(&e->fr, e->file, 0u, 0u), im) == 0 && im->w >= 1 && im->h >= 1 ? 1 : -1;
}

/* the composite's own art of MATERIAL word w at frame pixel (gx, gy) (pmod_comp.c art_any: the pack's material of its
 * palette index, else the first window rule matching it, pmod_ui.c pmod_ui_rule): its image, tiled in host space, *kx
 * and *ky its image pixels per host pixel: 1, or 0 when the pack draws it otherwise (none, a material in the
 * civilization's colour, several frames, a blend) */
static int ground_img(const Ctx *c, uint32_t w, int32_t gx, int32_t gy, PmodImg *im, double *kx, double *ky)
{
    const PmodPack *pk = pmod_pack();
    const PmodEntry *e = NULL;
    int32_t index, mi, i;
    if (pk == NULL || (w >> W16_PROV_KIND_SHIFT) != W16_PROV_MATERIAL) {
        return 0;
    }
    index = (int32_t)(w16q_prov_material_index(w) & 255u);
    mi = pk->material_of[index];
    if (mi >= 0) {                              /* art_of: the material, unless its image is missing */
        int g = ground_entry(&pk->materials[mi].e, im);
        if (g == 0 || (g == 1 && pk->materials[mi].match_colour)) {
            return 0;
        }
        if (g == 1) {
            e = &pk->materials[mi].e;
        }
    }
    if (e == NULL) {                            /* pmod_ui_rule: the first rule with an image */
        const char *cls = pmod_ui_window_class(pmod_ui_window_at(gx, gy));
        for (i = 0; i < pk->nrules && e == NULL; i++) {
            const PmodRule *r = &pk->rules[i];
            int g;
            if ((r->kind >= 0 && (uint32_t)r->kind != W16_PROV_MATERIAL) || (r->index >= 0 && r->index != index) ||
                (r->window_class[0] != '\0' && strcmp(r->window_class, cls != NULL ? cls : "") != 0)) {
                continue;
            }
            g = ground_entry(&r->e, im);
            if (g == 0) {
                return 0;
            }
            if (g == 1) {
                e = &r->e;
            }
        }
        if (e == NULL) {
            return 0;
        }
    }
    if (e->blend != PMOD_BLEND_NORMAL && e->blend != PMOD_BLEND_OPAQUE) {
        return 0;
    }
    *kx = e->sx > 0.0 ? e->sx * ((double)c->L->w / (double)c->L->sw) : 1.0;
    *ky = e->sy > 0.0 ? e->sy * ((double)c->L->h / (double)c->L->sh) : 1.0;
    return 1;
}

/* a box whose ground the pack draws otherwise (a picture: the diplomats' and advisors' scenes; no ground found): the
 * panels' stone (MATERIAL 32's image), 4 image pixels a logical pixel tiled in host space like the pack's rules for the
 * dialogs' flat colours, so the rows read as a stone list with their ivory labels; 1, or 0 without it */
static int stone_img(const Ctx *c, PmodImg *im, double *kx, double *ky)
{
    int32_t file = material_file(32);
    if (file < 0 || pmod_img_get(file, im) != 0 || im->w < 1 || im->h < 1) {
        return 0;
    }
    *kx = 4.0 * ((double)c->L->w / (double)c->L->sw);
    *ky = 4.0 * ((double)c->L->h / (double)c->L->sh);
    return 1;
}

/* an option row (pmst_draw.c option()): the box's own ground over the control's diamond and label (else the stone),
 * the selected, hovered or focused row's fill and edge, the label in ivory left aligned at the setup rows' inset */
static void paint_radio(Ctx *c, const SkRad *rd, double s)
{
    SkRect R = hr(c, &rd->row);
    SkRect q = R;
    PmodImg im;
    double kx = 1.0, ky = 1.0;
    uint32_t fill_rgb, edge_rgb, gw = 0u;
    int32_t gx = 0, gy = 0;
    int lit = pmsk_radio_look(rd->checked, rd->hover, rd->focus, &fill_rgb, &edge_rgb);
    memset(&im, 0, sizeof im);
    if (!cut(c, &q)) {
        return;
    }
    if (lit) {
        /* the edge and the fill cover the row */
    } else if ((rad_ground(rd, &gw, &gx, &gy) && ground_img(c, gw, gx, gy, &im, &kx, &ky)) ||
               stone_img(c, &im, &kx, &ky)) {
        int32_t hx, hy;
        for (hy = q.t; hy < q.b; hy++) {
            double ty = (double)hy * ky;
            int32_t iy;
            ty -= (double)im.h * (double)(int64_t)(ty / im.h);
            iy = (int32_t)ty % im.h;
            for (hx = q.l; hx < q.r; hx++) {
                double tx = (double)hx * kx;
                tx -= (double)im.w * (double)(int64_t)(tx / im.w);
                put(c, hx, hy, im.px[(size_t)iy * (size_t)im.w + (size_t)((int32_t)tx % im.w)] & 0xFFFFFFu, 255u);
            }
        }
    } else {
        fill(c, R, PMST_STONE, 255u);
    }
    if (lit) {
        int32_t t = (int32_t)(s + 0.5);
        SkRect in = R;
        if (t < 1) {
            t = 1;
        }
        fill(c, R, edge_rgb, 255u);
        in.l += t;
        in.t += t;
        in.r -= t;
        in.b -= t;
        fill(c, in, fill_rgb, 255u);
    }
    {
        uint32_t cp[64];
        size_t n = cps((const uint8_t *)rd->label, strlen(rd->label), 0, cp, 64);
        double h = (double)(R.b - R.t);
        double cap = h * SK_RAD_CAP;
        double room = (double)(R.r - R.l) - h * (PMST_ROW_TEXT_L + PMST_ROW_TEXT_R) / PMST_OPTION_H;
        double tw = text_width(&A.body, cp, n, cap);
        if (n == 0 || cap < 1.0 || room < 1.0) {
            return;
        }
        if (tw > room) {
            cap *= room / tw;           /* shrunk to fit its row */
        }
        text(c, &A.body, cp, n, R.l + h * PMST_ROW_TEXT_L / PMST_OPTION_H, R.t + (h + cap) / 2.0, cap,
             rd->enabled ? PMST_IVORY : PMST_DISABLED);
    }
}

/* ---- the compose ------------------------------------------------------------------------------------------------ */
/* 1 when w16 drew window idx's caption: a third or more of its rows' words are the caption's chrome.  A window whose
 * frame and caption the host draws (the OS native windows, NW-09d: frameless in w16) shows the windows below there,
 * and gets no caption of ours either; decided once a present */
static int8_t g_capok[SK_WMAX];
static uint32_t g_capgen = 0xFFFFFFFFu;

static int cap_drawn(int idx)
{
    const SkWnd *w = &g_w[idx];
    if (g_capgen != g_gen) {
        g_capgen = g_gen;
        memset(g_capok, -1, sizeof g_capok);
    }
    if (g_capok[idx] < 0) {
        int32_t x, y, n = 0, all = 0;
        for (y = w->cap.t; y < w->cap.b; y++) {
            for (x = w->cap.l; x < w->cap.r; x++) {
                uint32_t wd = pmod_mirror_word(x, y);
                uint32_t e = w16q_prov_chrome_element(wd);
                all++;
                n += (wd >> W16_PROV_KIND_SHIFT) == W16_PROV_CHROME &&
                     (e == W16_CHROME_CAPTION_ACTIVE || e == W16_CHROME_CAPTION_INACTIVE);
            }
        }
        g_capok[idx] = (int8_t)(all > 0 && 3 * n >= all);
    }
    return g_capok[idx];
}

static int whole_visible(const SkWnd *w, int idx)
{
    int32_t x, y;
    for (y = w->c.t; y < w->c.b; y += 2) {
        for (x = w->c.l; x < w->c.r; x += 2) {
            uint32_t wd;
            if (window_at(x, y) != idx) {
                return 0;
            }
            wd = pmod_mirror_word(x, y);
            if ((wd >> W16_PROV_KIND_SHIFT) == W16_PROV_CHROME &&
                w16q_prov_chrome_element(wd) >= W16_CHROME_POPUP) {
                return 0;
            }
        }
    }
    return 1;
}

/* ---- MODERN-44 (the audit's F6): the Status panel's raster ---------------------------------------------------------
 * The Status panel (paint_status) was painted again over every damage that reached it: about 8 % of the core's thread
 * at idle and at clicks (MODERN-43 profiles), nearly all of it may_l's ownership per logical pixel (pwl_point).  Its
 * paint starts with the sidebar texture over its whole rectangle, opaque wherever the element may paint, and every
 * later part lies inside that rectangle and paints only where the texture did: so the panel's pixels do not depend on
 * what lies under it.  The whole panel is painted once into g_sr.px (prefilled 0xFF000000: every pixel a paint writes
 * has its top byte 0) and copied where a damage asks for it.  A blend over a pixel not painted before (no texture) makes
 * the raster depend on what lies under it: then it is painted as before.  It is painted again when its signature
 * (the lines, the pictures, the layout, its place) or its ownership's inputs change: the window list (window_at), the
 * windowless canvas's arrangement (pwl_point), the view's size, the pack, and a popup's chrome over the frame points
 * it read (pmsk_mirror_changed: the mirror's changed rectangles; a change there is read for popup chrome).  The verify
 * mode paints each copied rectangle afresh into a copy and compares it: an X line with stale 10 */
static struct {
    int ok;
    uint64_t key;
    SkRect r;                           /* the rectangle painted (the element's, inside the view) */
    uint32_t *px;                       /* r's pixels, 0xFF000000 where nothing was painted */
    size_t cap;
    SkRect fb;                          /* the frame points its ownership read (empty: none) */
    int fpop;                           /* a popup's chrome among them */
    int dep;                            /* key's paint depends on what lies under it: painted as before */
    PresentRect wrote;                  /* the paint's written rectangle */
    uint32_t *vt;                       /* the verify mode's copy */
    size_t vcap;
} g_sr;
static SkRect g_mchg;                   /* the mirror's changes since the raster's last check (empty: none) */

static void sr_forget(void)
{
    g_sr.ok = 0;
    g_sr.dep = 0;
}

static void sr_mchg_add(int32_t l, int32_t t, int32_t r, int32_t b)
{
    if (r <= l || b <= t) {
        return;
    }
    if (g_mchg.r <= g_mchg.l) {
        g_mchg.l = l;
        g_mchg.t = t;
        g_mchg.r = r;
        g_mchg.b = b;
    } else {
        if (l < g_mchg.l) g_mchg.l = l;
        if (t < g_mchg.t) g_mchg.t = t;
        if (r > g_mchg.r) g_mchg.r = r;
        if (b > g_mchg.b) g_mchg.b = b;
    }
}

static uint64_t hash_words(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    size_t i;
    for (i = 0; i + 8u <= n; i += 8u) {
        uint64_t w;
        memcpy(&w, b + i, 8u);
        h = (h ^ w) * 1099511628211ull;
        h ^= h >> 29;
    }
    for (; i < n; i++) {
        h = (h ^ b[i]) * 1099511628211ull;
    }
    return h;
}

/* the inputs of the panel's ownership and look besides its signature */
static uint64_t sr_key(const Ctx *c, uint64_t sig, int widx)
{
    uint64_t h = fnv(sig, &c->cw, sizeof c->cw);
    int i;
    h = fnv(h, &c->ch, sizeof c->ch);
    h = fnv(h, &widx, sizeof widx);
    h = fnv(h, &g_nw, sizeof g_nw);
    h = fnv(h, &A.pack, sizeof A.pack);
    for (i = 0; i < g_nw && i < SK_WMAX; i++) {
        h = fnv(h, &g_w[i].w, sizeof g_w[i].w);
    }
    if (c->wl) {
        const PwlArr *a = pwl_arr();
        const PwlScene *sc = pwl_scene();
        if (a != NULL) {
            h = hash_words(h, a, sizeof *a);
        }
        if (sc != NULL) {
            h = hash_words(h, sc, offsetof(PwlScene, skin));   /* (the frame, the pieces' regions, the floats) */
            h = hash_words(h, sc->flin, sizeof sc->flin);
        }
    }
    return h;
}

/* 1 when a word of the mirror inside r is a popup's chrome */
static int popup_in(SkRect r)
{
    int32_t x, y, mw = 0, mh = 0;
    pmod_mirror_dims(&mw, &mh);
    if (r.l < 0) r.l = 0;
    if (r.t < 0) r.t = 0;
    if (r.r > mw) r.r = mw;
    if (r.b > mh) r.b = mh;
    for (y = r.t; y < r.b; y++) {
        for (x = r.l; x < r.r; x++) {
            uint32_t w = pmod_mirror_word(x, y);
            if ((w >> W16_PROV_KIND_SHIFT) == W16_PROV_CHROME) {
                uint32_t e = w16q_prov_chrome_element(w);
                if (e >= W16_CHROME_POPUP && e <= W16_CHROME_POPUP_SHADOW) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* the raster still the panel's for the mirror (its changes since the last check read) */
static int sr_mirror_ok(void)
{
    SkRect q;
    int ok = 1;
    if (g_mchg.r > g_mchg.l && g_sr.fb.r > g_sr.fb.l) {
        q.l = g_mchg.l > g_sr.fb.l ? g_mchg.l : g_sr.fb.l;
        q.t = g_mchg.t > g_sr.fb.t ? g_mchg.t : g_sr.fb.t;
        q.r = g_mchg.r < g_sr.fb.r ? g_mchg.r : g_sr.fb.r;
        q.b = g_mchg.b < g_sr.fb.b ? g_mchg.b : g_sr.fb.b;
        if (q.r > q.l && q.b > q.t) {
            ok = !g_sr.fpop && !popup_in(q);
        }
    }
    memset(&g_mchg, 0, sizeof g_mchg);
    return ok;
}

/* the panel painted into g_sr.px over rectangle r: 1 when the raster may be used */
static int sr_paint(Ctx *c, const SkWnd *w, double s, SkRect r)
{
    size_t n = (size_t)(r.r - r.l) * (size_t)(r.b - r.t);
    size_t i;
    SkRect clip = c->clip;
    PresentRect wrote = c->wrote;
    g_sr.ok = 0;
    if (n > g_sr.cap) {
        host_free(g_sr.px);
        g_sr.px = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_sr.cap = g_sr.px != NULL ? n : 0u;
        if (g_sr.px == NULL) {
            return 0;
        }
    }
    for (i = 0u; i < n; i++) {
        g_sr.px[i] = 0xFF000000u;
    }
    c->clip = r;
    c->tgt = g_sr.px;
    c->tl = r.l;
    c->tt = r.t;
    c->tw = r.r - r.l;
    c->cap = 1;
    c->dep = 0;
    c->fpop = 0;
    memset(&c->fb, 0, sizeof c->fb);
    memset(&c->wrote, 0, sizeof c->wrote);
    c->mres = -1;
    paint_status(c, w, s);
    g_sr.wrote = c->wrote;
    g_sr.r = r;
    g_sr.fb = c->fb;
    g_sr.fpop = c->fpop;
    g_sr.ok = !c->dep;
    c->tgt = NULL;
    c->cap = 0;
    c->clip = clip;
    c->wrote = wrote;
    c->mres = -1;
    memset(&g_mchg, 0, sizeof g_mchg);
    return g_sr.ok;
}

/* the verify mode: clip painted afresh into a copy of the view's pixels as they were before the raster's copy (vt,
 * clip's size), compared with the view */
static void sr_verify(Ctx *c, const SkWnd *w, double s, SkRect clip)
{
    int32_t cwd = clip.r - clip.l;
    int32_t x, y;
    uint64_t nd = 0u;
    int32_t fx = -1, fy = -1;
    PresentRect wrote = c->wrote;
    c->tgt = g_sr.vt;
    c->tl = clip.l;
    c->tt = clip.t;
    c->tw = cwd;
    c->mres = -1;
    paint_status(c, w, s);
    c->tgt = NULL;
    c->wrote = wrote;
    c->mres = -1;
    for (y = clip.t; y < clip.b; y++) {
        const uint32_t *a = c->view + (size_t)y * (size_t)c->cw;
        const uint32_t *b = g_sr.vt + (size_t)(y - clip.t) * (size_t)cwd;
        for (x = clip.l; x < clip.r; x++) {
            if (((a[x] ^ b[x - clip.l]) & 0xFFFFFFu) != 0u && nd++ == 0u) {
                fx = x;
                fy = y;
            }
        }
    }
    pspeed_verify(nd, (uint64_t)cwd * (uint64_t)(clip.b - clip.t), clip.l, clip.t, clip.r, clip.b, fx, fy, 10);
}

/* paint_status over c->clip through the raster (kind 2 of run) */
static void status_run(Ctx *c, const SkWnd *w, double s, uint64_t sig, SkRect whole, int widx)
{
    SkRect r = whole;
    SkRect q = c->clip;
    uint64_t key;
    int32_t x, y;
    int vfy = 0;
    if (r.l < 0) r.l = 0;
    if (r.t < 0) r.t = 0;
    if (r.r > c->cw) r.r = c->cw;
    if (r.b > c->ch) r.b = c->ch;
    if (q.l < r.l) q.l = r.l;
    if (q.t < r.t) q.t = r.t;
    if (q.r > r.r) q.r = r.r;
    if (q.b > r.b) q.b = r.b;
    if (q.r <= q.l || q.b <= q.t) {
        return;
    }
    key = sr_key(c, sig, widx);
    if (!g_sr.ok && g_sr.dep && g_sr.key == key) {
        paint_status(c, w, s);          /* (its paint depends on what lies under it: as before) */
        return;
    }
    if (!g_sr.ok || g_sr.key != key || g_sr.r.l != r.l || g_sr.r.t != r.t || g_sr.r.r != r.r || g_sr.r.b != r.b ||
        !sr_mirror_ok()) {
        g_sr.key = key;
        g_sr.dep = 0;
        if (!sr_paint(c, w, s, r)) {
            g_sr.dep = g_sr.px != NULL;
            paint_status(c, w, s);      /* as before: the paint depends on what lies under it */
            return;
        }
    }
    if (present_verify_on) {
        size_t n = (size_t)(q.r - q.l) * (size_t)(q.b - q.t);
        if (n > g_sr.vcap) {
            host_free(g_sr.vt);
            g_sr.vt = (uint32_t *)host_alloc(n * sizeof(uint32_t));
            g_sr.vcap = g_sr.vt != NULL ? n : 0u;
        }
        if (g_sr.vt != NULL) {
            for (y = q.t; y < q.b; y++) {
                memcpy(g_sr.vt + (size_t)(y - q.t) * (size_t)(q.r - q.l), c->view + (size_t)y * (size_t)c->cw + q.l,
                       (size_t)(q.r - q.l) * sizeof(uint32_t));
            }
            vfy = 1;
        }
    }
    for (y = q.t; y < q.b; y++) {
        const uint32_t *src = g_sr.px + (size_t)(y - r.t) * (size_t)(r.r - r.l);
        uint32_t *dst = c->view + (size_t)y * (size_t)c->cw;
        int32_t l = -1, rr = -1;
        for (x = q.l; x < q.r; x++) {
            uint32_t v = src[x - r.l];
            if ((v >> 24) == 0u) {
                dst[x] = v;
                if (l < 0) {
                    l = x;
                }
                rr = x + 1;
            }
        }
        if (l >= 0) {
            SkRect e;
            e.l = l;
            e.t = y;
            e.r = rr;
            e.b = y + 1;
            wrote_add(c, &e);
        }
    }
    if (q.l == r.l && q.t == r.t && q.r == r.r && q.b == r.b && g_sr.wrote.r > g_sr.wrote.l) {
        SkRect e;                       /* the whole panel: the written rectangle a paint gives */
        e.l = g_sr.wrote.l;
        e.t = g_sr.wrote.t;
        e.r = g_sr.wrote.r;
        e.b = g_sr.wrote.b;
        wrote_add(c, &e);
    }
    if (vfy) {
        sr_verify(c, w, s, q);
    }
}

/* ---- MODERN-49: the Greek-key frame's corners (the user's report of 2026-11-12: "on modern graphics popup windows
 * 'frame' looks incomplete") ----
 * The core draws the border of its own windows (the Civilopedia, ...) from picture 200's 16 x 16 key pieces
 * (pic200/frame/00..07) as a pinwheel: the top run from the left edge to one piece short of the right, the right run
 * from the top to one piece short of the bottom, the bottom and left runs alike, so each corner square holds the end
 * of one run and the next run starts beside it.  In the 1991 colours (brown keys on lavender) the joins read as a
 * pattern; the pack's gilded keys on charcoal show them as cut keys and gaps.  The overlay covers each corner square
 * of a window's frame with a corner block: the frame's charcoal, a bevelled gold square ring and a gold boss in its
 * middle, so the four runs end alike at four alike corners (at 1:1 and every scale; the runs' pieces between are the
 * pack's, unchanged).  The frame: the bounding box of the window's frame pieces (each piece's rectangle from its
 * claim), when each corner square's middle is a frame piece's claim. */
typedef struct SkFrm {
    SkRect box;                         /* logical: the frame's outer rectangle */
    int32_t t;                          /* its band: a piece's size */
    int mask;                           /* the corners found (1 TL, 2 TR, 4 BL, 8 BR) */
    uint32_t ground;                    /* the pieces' charcoal */
} SkFrm;
static SkFrm g_frm[SK_WMAX];

static int frm_scan(const SkWnd *w, SkFrm *f)
{
    int32_t x, y, n = 0, k;
    memset(f, 0, sizeof *f);
    for (y = w->c.t; y < w->c.b; y += 8) {      /* (8 < a piece: every piece met) */
        for (x = w->c.l; x < w->c.r; x += 8) {
            uint32_t wd = pmod_mirror_word(x, y);
            const PmodAsset *a;
            SkRect r;
            if ((wd >> W16_PROV_KIND_SHIFT) != W16_PROV_PIC || (a = pic_asset(wd, PK_FRAME)) == NULL) {
                continue;
            }
            r.l = x - ((int32_t)w16q_prov_pic_x(wd) - a->x);
            r.t = y - ((int32_t)w16q_prov_pic_y(wd) - a->y);
            r.r = r.l + a->w;
            r.b = r.t + a->h;
            if (n++ == 0) {
                PmodImg im;
                f->box = r;
                f->t = a->h;
                f->ground = 0x1C1E21u;
                if (pmod_img_get(a->e.file, &im) == 0 && im.w > 8 && im.h > 8) {
                    f->ground = im.px[(size_t)(im.h / 32) * (size_t)im.w + (size_t)(im.w / 32)] & 0xFFFFFFu;
                }
            } else {
                if (r.l < f->box.l) f->box.l = r.l;
                if (r.t < f->box.t) f->box.t = r.t;
                if (r.r > f->box.r) f->box.r = r.r;
                if (r.b > f->box.b) f->box.b = r.b;
            }
        }
    }
    if (n < 8 || f->t < 4 || f->box.r - f->box.l < 3 * f->t || f->box.b - f->box.t < 3 * f->t) {
        return 0;
    }
    for (k = 0; k < 4; k++) {
        int32_t cx = (k & 1) ? f->box.r - f->t / 2 - 1 : f->box.l + f->t / 2;
        int32_t cy = (k & 2) ? f->box.b - f->t / 2 - 1 : f->box.t + f->t / 2;
        uint32_t wd = pmod_mirror_word(cx, cy);
        if ((wd >> W16_PROV_KIND_SHIFT) == W16_PROV_PIC && pic_asset(wd, PK_FRAME) != NULL) {
            f->mask |= 1 << k;
        }
    }
    return f->mask != 0;
}

static void paint_frm(Ctx *c, const SkFrm *f)
{
    int k;
    for (k = 0; k < 4; k++) {
        SkRect q;
        SkRect H;
        SkRect e;
        int32_t S, t, b;
        if (!(f->mask & (1 << k))) {
            continue;
        }
        q.l = (k & 1) ? f->box.r - f->t : f->box.l;
        q.t = (k & 2) ? f->box.b - f->t : f->box.t;
        q.r = q.l + f->t;
        q.b = q.t + f->t;
        H = hr(c, &q);
        S = H.r - H.l < H.b - H.t ? H.r - H.l : H.b - H.t;
        if (S < 4) {
            continue;
        }
        fill(c, H, f->ground, 255u);
        t = (S + 12) / 16;                      /* the ring's bevel: a sixteenth, at least a pixel */
        e = H;
        b = (S * 3 + 16) / 32;                  /* the ring inset by about a tenth */
        e.l += b; e.t += b; e.r -= b; e.b -= b;
        bevel_in(c, e, t, GOLD_HI, GOLD, GOLD_LO);
        b = (S * 11 + 16) / 32;                 /* the boss: the middle third */
        e = H;
        e.l += b; e.t += b; e.r -= b; e.b -= b;
        if (e.r - e.l >= 2) {
            fill(c, e, GOLD, 255u);
            bevel_in(c, e, t, GOLD_HI, GOLD, GOLD_LO);
        }
    }
}

static void run(Ctx *c, int elem, uint64_t sig, SkRect whole, const PresentRect *dmg, int kind, int widx, double s)
{
    SkRect clip;
    int all = g_sig[elem] != sig;
    if (g_probe) {
        if (all && whole.r > whole.l && whole.b > whole.t) {
            PresentRect q;
            q.l = whole.l;
            q.t = whole.t;
            q.r = whole.r;
            q.b = whole.b;
            present_rect_union(&g_need, &q);
        }
        return;
    }
    if (g_skaside) {
        if ((kind == 0 && g_skaside != 3) || (g_skaside == 1 && (kind == 2 || kind == 3))) {   /* (DISPLAY-69 (N): 3
                                                                                                    the bar's too) */
            return;                             /* (MODERN-56: the tool windows' aside, 2, paints the Status panel and
                                                   the minimap's decorations) */
        }
        all = 0;                                /* MODERN-48: the damage only, the view's signature kept */
    } else {
        g_sig[elem] = sig;
    }
    if (all && !g_clipchg) {
        clip = whole;
    } else {
        clip.l = dmg->l > whole.l ? dmg->l : whole.l;
        clip.t = dmg->t > whole.t ? dmg->t : whole.t;
        clip.r = dmg->r < whole.r ? dmg->r : whole.r;
        clip.b = dmg->b < whole.b ? dmg->b : whole.b;
        if (clip.r <= clip.l || clip.b <= clip.t) {
            return;
        }
    }
    c->clip = clip;
    c->mres = -1;
    c->owner = kind == 0 ? -1 : kind == 5 ? g_rad[widx].widx : widx;
    c->owner2 = kind == 5 ? g_rad[widx].pidx : -1;   /* MODERN-30: a row's widening lies over its box */
    if (kind == 5) {
        paint_radio(c, &g_rad[widx], s);
    } else if (kind == 0) {
        /* the menu bar: its window is the CIV window, the topmost owner of its pixels */
        c->owner = window_at(g_menu.bar.l + 1, g_menu.bar.t + 1);
        paint_menubar(c, s);
    } else if (kind == 1) {
        paint_caption(c, &g_w[widx]);
    } else if (kind == 2) {
        status_run(c, &g_w[widx], s, sig, whole, widx);   /* MODERN-44 (F6): through the panel's raster */
    } else if (kind == 4) {
        paint_city(c, &g_w[widx], s);
    } else if (kind == 6) {
        paint_frm(c, &g_frm[widx]);             /* MODERN-49 */
    } else {
        /* the World Map: the sample's inset double gold rule with Greek-key corners, over the map's edge */
        SkRect C = hr(c, &g_w[widx].c);
        int32_t in = (int32_t)(s + 0.5);
        C.l += in;
        C.t += in;
        C.r -= in;
        C.b -= in;
        corner_frame(c, C, A.mcorner >= 0 ? A.mcorner : A.corner, (int32_t)(30 * s + 0.5));
    }
}

/* MODERN-19b (D2): where window w shows in the view: on the windowless canvas through its piece (the map window, the
 * World Map, the Status window: their top-level windows are the scene's) or the topmost float holding its centre,
 * *piece the piece (PWL_M, PWL_W, PWL_S) or -1 for a float; 0 when the canvas does not show it.  Elsewhere at its
 * place, *piece -1. */
static int place(const SkWnd *w, int wl, int32_t *dx, int32_t *dy, int *piece)
{
    const PwlArr *a;
    const PwlScene *sc;
    int32_t cx = (w->w.l + w->w.r) / 2, cy = (w->w.t + w->w.b) / 2;
    int k;
    *dx = *dy = 0;
    *piece = -1;
    if (!wl) {
        return 1;
    }
    a = pwl_arr();
    sc = pwl_scene();
    if (a == NULL || sc == NULL) {
        return 0;
    }
    for (k = 0; k < PWL_PIECES; k++) {
        if (sc->win[k].ok && sc->win[k].hwnd == w->top) {
            if (!a->p[k].on) {
                return 0;
            }
            *dx = a->p[k].dx;
            *dy = a->p[k].dy;
            *piece = k;
            return 1;
        }
    }
    for (k = a->nfloat - 1; k >= 0; k--) {
        const PresentRect *r = &a->f[k].src;
        if (cx >= r->l && cx < r->r && cy >= r->t && cy < r->b) {
            *dx = a->f[k].dx;
            *dy = a->f[k].dy;
            return 1;
        }
    }
    return 0;
}
#endif

void pmsk_compose(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                  PresentRect *out)
{
#if CIV_OBSERVER
    Ctx c;
    PresentRect dmg;
    int32_t mw = 0, mh = 0;
    double s;
    int i, wl;
    uint64_t base;
    if (f == NULL || view == NULL || out == NULL || L == NULL || L->sw <= 0 || L->sh <= 0 || L->w <= 0 ||
        L->h <= 0 || !present_modern_active() || present_profile_visible() != PRESENT_PROFILE_WINDOWS ||
        !art_ready()) {
        return;
    }
    pmod_mirror_dims(&mw, &mh);
    wl = pwl_showing();
    if (wl) {
        /* D2: the windowless canvas is the view's frame; the mirror is the screen's */
        const PwlArr *a = pwl_arr();
        const PwlScene *sc = pwl_scene();
        if (a == NULL || sc == NULL || f->w != a->cw || f->h != a->ch || L->w != f->w || L->h != f->h ||
            sc->fw != mw || sc->fh != mh) {
            return;
        }
    } else if (f->w != mw || f->h != mh || mw != L->w || mh != L->h) {
        return;
    }
    memset(&c, 0, sizeof c);
    c.view = view;
    c.cw = cw;
    c.ch = ch;
    c.L = L;
    c.wl = wl;
    c.lok = -1;
    c.mres = -1;
    dmg = *out;
    s = (double)L->sw / L->w;
    base = fnv(fnv(1469598103934665603ull, L, sizeof *L), &wl, sizeof wl);
    if (g_menu.n > 0) {
        uint64_t sig = fnv(fnv(base, &g_menu, sizeof g_menu), &g_nw, sizeof g_nw);
        const PwlArr *a = wl ? pwl_arr() : NULL;
        SkRect whole;
        if (!wl || (a != NULL && a->p[PWL_B].on)) {
            if (a != NULL) {
                c.dx = a->p[PWL_B].dx;      /* the bar piece's translation */
                c.dy = a->p[PWL_B].dy;
            }
            whole = hr(&c, &g_menu.bar);
            if (wl) {
                whole.l = L->ox;
                whole.r = L->ox + L->sw;
            }
            sig = fnv(fnv(sig, &c.dx, sizeof c.dx), &c.dy, sizeof c.dy);
            run(&c, SK_WMAX, sig, whole, &dmg, 0, -1, s);
        }
    }
    for (i = 0; i < g_nw && i < SK_WMAX; i++) {
        const SkWnd *w = &g_w[i];
        uint64_t sig = fnv(fnv(base, w, sizeof *w), &i, sizeof i);
        int piece = -1;
        SkRect wc;
        if (!place(w, wl, &c.dx, &c.dy, &piece)) {
            continue;
        }
        c.ext = wl && piece == PWL_S && pwl_arr() != NULL ? pwl_arr()->s_ext : 0;
        sig = fnv(fnv(fnv(sig, &c.dx, sizeof c.dx), &c.dy, sizeof c.dy), &c.ext, sizeof c.ext);
        c.lok = -1;
        c.mres = -1;
        if (!empty(&w->cap) && piece < 0 && cap_drawn(i)) {   /* a piece shows its client alone (wl.h) */
            run(&c, i, sig ^ 0x51u, hr(&c, &w->cap), &dmg, 1, i, s);
        }
        if (g_skaside == 1 && (strcmp(w->cls, "WdwStatus") == 0 || strcmp(w->cls, "WdwSmMap") == 0)) {
            continue;                           /* MODERN-48: not popups */
        }
        if (strcmp(w->cls, "WdwStatus") == 0 && !empty(&w->c)) {
            if (g_status_gen != g_gen) {
                g_status_gen = g_gen;
                read_status(w, whole_visible(w, i));
            }
            sig = fnv(sig, g_lines, sizeof g_lines[0] * (size_t)g_nlines);
            sig = fnv(sig, &g_unit_file, sizeof g_unit_file);
            sig = fnv(sig, &g_bulb_file, sizeof g_bulb_file);
            sig = fnv(sig, &g_sun_file, sizeof g_sun_file);
            wc = w->c;
            wc.b += c.ext;
            run(&c, SK_WMAX + 1, sig, hr(&c, &wc), &dmg, 2, i, s);
        } else if (strcmp(w->cls, "WdwSmMap") == 0 && !empty(&w->c)) {
            /* decorations over the minimap: the damage alone (never stacked) */
            if (!g_probe) {
                g_sig[SK_WMAX + 2] = 0u;
            }
            run(&c, SK_WMAX + 2, 0u, hr(&c, &w->c), &dmg, 3, i, s);
        } else if (strcmp(w->cls, "CIVDIALOG") == 0 && !empty(&w->c) && city_of(w, i)) {
            sig = fnv(sig, g_btn, sizeof g_btn[0] * (size_t)g_nbtn);
            sig = fnv(sig, g_units, sizeof g_units[0] * (size_t)g_nunits);   /* MODERN-47: the letters */
            run(&c, SK_WMAX + 3, sig, hr(&c, &w->c), &dmg, 4, i, s);
        }
        if (strcmp(w->cls, "WdwStatus") != 0 && strcmp(w->cls, "WdwSmMap") != 0 && !empty(&w->c) &&
            frm_scan(w, &g_frm[i])) {
            /* MODERN-49: the frame's corners, over the window's own overlays */
            uint64_t fs = fnv(fnv(sig, &g_frm[i], sizeof g_frm[i]), &i, sizeof i) ^ 0x49u;
            SkRect fb = g_frm[i].box;
            run(&c, SK_FRM0 + i, fs, hr(&c, &fb), &dmg, 6, i, s);
        }
    }
    for (i = 0; i < g_nrad; i++) {          /* MODERN-30: the boxes' option rows, over their boxes */
        const SkRad *rd = &g_rad[i];
        uint64_t sig;
        int piece = -1;
        if (!place(&g_w[rd->widx], wl, &c.dx, &c.dy, &piece)) {
            continue;
        }
        c.ext = 0;
        c.lok = -1;
        c.mres = -1;
        sig = fnv(fnv(fnv(base, rd, sizeof *rd), &c.dx, sizeof c.dx), &c.dy, sizeof c.dy) ^ 0x30u;
        run(&c, SK_RAD0 + i, sig, hr(&c, &rd->row), &dmg, 5, i, s);
    }
    if (c.wrote.r > c.wrote.l && !g_probe) {
        present_rect_union(out, &c.wrote);
    }
#else
    (void)f;
    (void)view;
    (void)cw;
    (void)ch;
    (void)L;
    (void)out;
#endif
}

static void aside_as(int mode, const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                     const struct PresentLayout *L, PresentRect *out)
{
#if CIV_OBSERVER
    int pr = g_probe;
    int cc = g_clipchg;
    g_probe = 0;
    g_clipchg = 0;
    g_skaside = mode;
    pmsk_compose(f, view, cw, ch, L, out);
    g_skaside = 0;
    g_probe = pr;
    g_clipchg = cc;
#else
    (void)mode;
    (void)f;
    (void)view;
    (void)cw;
    (void)ch;
    (void)L;
    (void)out;
#endif
}

/* DISPLAY-69 (N; pmsk.h) */
void pmsk_compose_aside_bar(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                            const struct PresentLayout *L, PresentRect *out)
{
    aside_as(3, f, view, cw, ch, L, out);
}

/* MODERN-56 (pmsk.h) */
void pmsk_compose_aside_tool(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                             const struct PresentLayout *L, PresentRect *out)
{
    aside_as(2, f, view, cw, ch, L, out);
}

void pmsk_compose_aside(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                        PresentRect *out)
{
#if CIV_OBSERVER
    aside_as(1, f, view, cw, ch, L, out);
#else
    (void)f;
    (void)view;
    (void)cw;
    (void)ch;
    (void)L;
    (void)out;
#endif
}

void pmsk_mirror_changed(int32_t l, int32_t t, int32_t r, int32_t b)
{
#if CIV_OBSERVER
    sr_mchg_add(l, t, r, b);
#else
    (void)l;
    (void)t;
    (void)r;
    (void)b;
#endif
}

void pmsk_clip_changed(int on)
{
#if CIV_OBSERVER
    g_clipchg = on != 0;
#else
    (void)on;
#endif
}

int pmsk_need(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
              const PresentRect *out, PresentRect *need)
{
#if CIV_OBSERVER
    PresentRect o = *out;
    memset(&g_need, 0, sizeof g_need);
    g_probe = 1;
    pmsk_compose(f, view, cw, ch, L, &o);
    g_probe = 0;
    present_rect_clip(&g_need, cw, ch);
    *need = g_need;
    return need->r > need->l && need->b > need->t &&
           !(need->l >= out->l && need->t >= out->t && need->r <= out->r && need->b <= out->b);
#else
    /* MODERN-27: no style overlay without the observer (pmsk_compose paints none) */
    (void)f;
    (void)view;
    (void)cw;
    (void)ch;
    (void)L;
    (void)out;
    memset(need, 0, sizeof *need);
    return 0;
#endif
}
