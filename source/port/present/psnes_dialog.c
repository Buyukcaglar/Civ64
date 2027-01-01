/*
 * psnes_dialog.c - the SNES graphics' message and choice boxes (psnes_dialog.h; docs/snes-graphics-record.md 26).
 *
 * The box is psnes_menu's (the edition's menu frame and fill), the letters the in-game font's (stroke 1, shadow 2)
 * in palette 0's colours, the chosen option's in palette 1's red, a disabled one's in the grayed entries' colour;
 * the core's '$' is the font's coin (4Dh).  The core's text is read at MenuZ's entry from ShowTextDialog (its
 * arguments: the dialog's port, whose first word is the window, and the text), with the one-shot options MenuZ resets
 * at its exit (the picture, the columns, the plain-lines mode, the disabled options).  The newspaper's headline is
 * g_messageText at ShowNewspaper's entry (its lines joined: the box wraps them), its window the dialog 148 created
 * while it runs; a discovery's text (CompleteResearch's dialog 146 or 147) is g_messageText at that dialog's creation,
 * shown the same way.  The other boxes are read from the core's windows while their routines run: a note (dialog 135,
 * ShowTextNoteDialog's title argument and g_messageText), Find City (131: its prompt 106 and the rows its list 103
 * shows, w16q_lb_item_h's height each), the unit stack (141: the ring from ShowUnitStackDialog's unit, g_units), and
 * an active message box (#MsgBox, w16q_msgbox).  Nothing of the core is written (P0); a click on an option is the
 * core's click on its control (a list row or a stack row: the core's click at that row).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "pamiga_core.h"
#include "psnes_dialog.h"
#include "psnes_leader.h"
#include "psnes_menu.h"
#include "psnes_names.h"
#include "psnes_play.h"
#include "w16_obs.h"

#define GLYPH_H 16
#define PITCH 8                         /* the edition's fixed advance */
#define SPACE_PROP 4                    /* a blank's advance where the letters close up */
#define OPT_INDENT 8                    /* an option's letters from its row's left */
#define TITLE_GAP 4                     /* between the title and the options */
#define COIN 0x4Du                      /* the font's coin: the core's '$' */
#define CAPTIONS 7                      /* g_messagePictureCaptions: the reports' and the advisors' */
#define FROM_SHOW_TEXT 0x12200130u      /* MenuZ's return in ShowTextDialog (1220:012D) */
#define ID_OK 101u
#define ID_HELP 102u
#define ID_OPTION 500u
#define ID_LIST 103u                    /* Find City's list and prompt */
#define ID_PROMPT 106u
#define NEWS_DIALOG 148                 /* ShowNewspaper's GR_DialogOpen(148, 61h) */
#define DISCOVERY_DIALOG 146            /* CompleteResearch's GR_DialogOpen(92h + di): 146, 147 */
#define NOTE_DIALOG 135                 /* ShowTextNoteDialog's */
#define FIND_DIALOG 131                 /* ShowFindCityDialog's (RunListBoxDialog) */
#define STACK_DIALOG 141                /* ShowUnitStackDialog's */
#define STACK_ROW 33                    /* UnitStackDialogSubclassProc's rows: (y - 5) / 33 */
#define STACK_HOME 14u                  /* a stack row's home city from this letter */
#define ICON_W 20                       /* a unit's icon (16 pixels) and its gap before the letters */
#define NAME_UNIT 0x080E20u             /* C8:0E20: the cartridge's unit names, each ended by FFh */
#define NAME_COUNTRY 0x080000u          /* C8:0000: the countries' names by tribe ("Rome" ..), CA:03B9's */
#define TEXT_SPACE 0x040A3Eu            /* C4:0A3E: the spaceship's texts (C2:6A12, C2:5CC7) */
#define SAY_SITE 0x107020C0u            /* ShowTextDialog's return in LaunchSpaceship (1070:20BB) */
#define ASK_SITE 0x10700F99u            /* its return in EvaluateAndShowSpaceship's launch question (1070:0F94) */

/* ---- the drawing ------------------------------------------------------------------------------------------------ */
static unsigned code_of(int c)
{
    return c == '$' ? COIN : psnes_font_code(c);
}

/* the glyph's first and last inked columns (0, -1: none) */
static void span(const uint8_t *rom, unsigned code, int *first, int *last)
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

static int32_t advance(const uint8_t *rom, int ch, int prop)
{
    int first, last;
    if (!prop) return PITCH;
    span(rom, code_of(ch), &first, &last);
    return last < 0 ? SPACE_PROP : last - first + 2;
}

/* the width of s's first n characters (n < 0: all) */
static int32_t width(const uint8_t *rom, const char *s, int n, int prop)
{
    int32_t w = 0;
    int i;
    for (i = 0; s[i] != '\0' && (n < 0 || i < n); i++) w += advance(rom, (unsigned char)s[i], prop);
    return w;
}

static int inside(const PresentRect *r, int32_t x, int32_t y)
{
    return x >= r->l && x < r->r && y >= r->t && y < r->b;
}

static PresentRect meet(const PresentRect *a, const PresentRect *b)
{
    PresentRect r;
    r.l = a->l > b->l ? a->l : b->l;
    r.t = a->t > b->t ? a->t : b->t;
    r.r = a->r < b->r ? a->r : b->r;
    r.b = a->b < b->b ? a->b : b->b;
    if (r.r < r.l) r.r = r.l;
    if (r.b < r.t) r.b = r.t;
    return r;
}

static void put(PresentFrame *f, const PresentRect *clip, int32_t x, int32_t y, uint32_t c)
{
    if (x < 0 || y < 0 || x >= f->w || y >= f->h || !inside(clip, x, y)) return;
    f->px[(size_t)y * (size_t)f->w + (size_t)x] = c;
}

static void fill(PresentFrame *f, const PresentRect *clip, int32_t l, int32_t t, int32_t r, int32_t b, uint32_t c)
{
    int32_t x, y;
    for (y = t; y < b; y++)
        for (x = l; x < r; x++) put(f, clip, x, y, c);
}

/* s's first n characters (n < 0: all) at (x, y) in ink with the shadow, inside clip */
static void text(PresentFrame *f, const uint8_t *rom, const char *s, int n, int32_t x, int32_t y, uint32_t ink,
                 int prop, const PresentRect *clip)
{
    int i;
    for (i = 0; s[i] != '\0' && (n < 0 || i < n); i++) {
        unsigned code = code_of((unsigned char)s[i]), c, r;
        int first = 0, last = 7;
        if (prop) span(rom, code, &first, &last);
        if (code != 0u)
            for (r = 0; r < (unsigned)GLYPH_H; r++)
                for (c = 0; c < 8u; c++) {
                    unsigned v = psnes_glyph_px(rom, code, c, r);
                    if (v != 0u)
                        put(f, clip, x + (int32_t)c - first, y + (int32_t)r, v == 1u ? ink : PSNES_MENU_SHADOW);
                }
        x += advance(rom, (unsigned char)s[i], prop);
    }
}

size_t psnes_dialog_fold(const char *t, size_t n, char *out, size_t cap)
{
    size_t i, w = 0u;
    if (cap == 0u) return 0u;
    for (i = 0; i < n && t[i] != '\0'; i++) {
        const char *r = t[i] == '\r' || t[i] == '\n' ? "\n" : pdos_fold_byte((uint8_t)t[i]);
        size_t len = strlen(r);
        if (t[i] == '\r' && i + 1u < n && t[i + 1u] == '\n') i++;
        if (w + len + 1u > cap) break;
        memcpy(out + w, r, len);
        w += len;
    }
    out[w] = '\0';
    return psnes_names_swap(out, cap);  /* the Zulus as the edition's Japanese (record 42) */
}

/* s's lines at most w wide: broken at its line breaks, else after the last blank that fits (a word longer than a
 * line at the character); their count (at most max) */
static int wrap(const uint8_t *rom, const char *s, int32_t w, int prop, PsnesDialogLine *line, int max)
{
    int n = 0, i = 0, len = (int)strlen(s);
    while (i < len && n < max) {
        int start = i, end = i, blank = -1;
        int32_t x = 0;
        while (end < len && s[end] != '\n') {
            int32_t a = advance(rom, (unsigned char)s[end], prop);
            if (x + a > w && end > start) break;
            if (s[end] == ' ') blank = end;
            x += a;
            end++;
        }
        if (end < len && s[end] != '\n' && s[end] != ' ' && blank > start) end = blank;
        line[n].start = start;
        line[n].len = end - start;
        line[n].y = 0;
        n++;
        i = end;
        if (i < len && (s[i] == '\n' || s[i] == ' ')) i++;
    }
    return n;
}

int psnes_dialog_layout(const uint8_t *rom, const PsnesDialogModel *m, PsnesDialogLayout *l)
{
    int prop, i, cols = m->cols < 1 ? 1 : m->cols > 4 ? 4 : m->cols;
    int n = m->n < 0 ? 0 : m->n > PSNES_DLG_OPTIONS ? PSNES_DLG_OPTIONS : m->n;
    int area = m->kind == PSNES_DLG_LIST && !present_rect_empty(&m->area);    /* the rows in the core's list */
    memset(l, 0, sizeof *l);
    l->x = m->box.l + PSNES_DLG_INSET;
    l->right = m->box.r - PSNES_DLG_INSET;
    l->bottom = m->box.b - PSNES_DLG_INSET;
    for (i = 0; i < m->nbut && i < PSNES_DLG_BUTTONS && !area; i++)
        if (m->but[i].r.t - 2 < l->bottom) l->bottom = m->but[i].r.t - 2;
    for (prop = 0; prop <= 1; prop++) {
        int32_t y = m->box.t + PSNES_DLG_INSET, colw = (l->right - l->x) / cols;
        l->prop = prop;
        l->cap_y = -1;
        if (m->caption[0] != '\0') {
            l->cap_y = y;
            y += PSNES_DLG_LINE;
        }
        l->nlines = wrap(rom, m->title, l->right - l->x, prop, l->line, PSNES_DLG_LINES);
        for (i = 0; i < l->nlines; i++) {
            l->line[i].y = y;
            y += PSNES_DLG_LINE;
        }
        if (n > 0 && (l->nlines > 0 || l->cap_y >= 0)) y += TITLE_GAP;
        for (i = 0; i < n; i++) {
            int32_t ry = y + (int32_t)(i / cols) * PSNES_DLG_LINE, rx = l->x + (int32_t)(i % cols) * colw;
            if (area) {
                l->opt[i].l = m->area.l;
                l->opt[i].t = m->area.t + i * PSNES_DLG_LINE;
                l->opt[i].r = m->area.r;
                l->opt[i].b = l->opt[i].t + PSNES_DLG_LINE;
                continue;
            }
            l->opt[i].l = rx;
            l->opt[i].t = ry;
            l->opt[i].r = rx + colw;
            l->opt[i].b = ry + PSNES_DLG_LINE;
        }
        if (n > 0 && !area) y += (int32_t)((n - 1) / cols + 1) * PSNES_DLG_LINE;
        l->fits = y <= l->bottom;
        if (l->fits) break;
    }
    return l->fits;
}

/* a core button: raised in the box's colours, its label centred (red while pressed) */
static void button(PresentFrame *f, const uint8_t *rom, const PsnesDialogButton *b, const PresentRect *clip)
{
    PresentRect r = b->r, in = meet(clip, &b->r);
    int prop = width(rom, b->text, -1, 0) > r.r - r.l - 4;
    int32_t w = width(rom, b->text, -1, prop);
    fill(f, &in, r.l, r.t, r.r, r.b, PSNES_MENU_FILL);
    fill(f, &in, r.l, r.t, r.r, r.t + 1, PSNES_MENU_SHADOW);
    fill(f, &in, r.l, r.t, r.l + 1, r.b, PSNES_MENU_SHADOW);
    fill(f, &in, r.l, r.b - 1, r.r, r.b, PSNES_MENU_DARKER);
    fill(f, &in, r.r - 1, r.t, r.r, r.b, PSNES_MENU_DARKER);
    text(f, rom, b->text, -1, (r.l + r.r - w) / 2, (r.t + r.b - GLYPH_H) / 2,
         b->pressed ? PSNES_MENU_RED : PSNES_MENU_INK, prop, &in);
}

/* a stack row's unit (civ << 8 | type) at (x, y), its 16 x 16 pixels as the map's (rgb), inside clip */
static void icon(PresentFrame *f, const PsnesMapArt *a, int unit, int32_t x, int32_t y, const PresentRect *clip)
{
    uint8_t px[PSNES_SQ * PSNES_SQ];
    int r, c;
    memset(px, 0, sizeof px);
    if (a == NULL || !psnes_map_unit(a, unit >> 8 & 7, (unsigned)(unit & 0xFF), 0u, 0, px)) return;
    for (r = 0; r < PSNES_SQ; r++)
        for (c = 0; c < PSNES_SQ; c++)
            if (px[r * PSNES_SQ + c] != 0u) put(f, clip, x + c, y + r, a->rgb[px[r * PSNES_SQ + c]]);
}

void psnes_dialog_draw(PresentFrame *f, const uint8_t *rom, const PsnesDialogModel *m, const PsnesMapArt *a)
{
    PsnesDialogLayout l;
    int v, k;
    if (m->hwnd == 0u || m->nvis < 1) return;
    (void)psnes_dialog_layout(rom, m, &l);
    for (v = 0; v < m->nvis && v < PSNES_DLG_VIS; v++) {
        PresentRect c = m->vis[v], area = {l.x, m->box.t + PSNES_DLG_INSET, l.right, l.bottom}, tc;
        psnes_menu_box_in(f, &m->box, &c);
        tc = meet(&c, &area);
        if (l.cap_y >= 0) text(f, rom, m->caption, -1, l.x, l.cap_y, PSNES_MENU_INK, l.prop, &tc);
        for (k = 0; k < l.nlines; k++)
            text(f, rom, m->title + l.line[k].start, l.line[k].len, l.x, l.line[k].y, PSNES_MENU_INK, l.prop, &tc);
        for (k = 0; k < m->n && k < PSNES_DLG_OPTIONS; k++) {
            PresentRect oc = meet(&tc, &l.opt[k]);
            uint32_t ink = m->disabled >> k & 1u ? PSNES_MENU_GRAY
                           : !m->list && k == m->sel ? PSNES_MENU_RED
                                                     : PSNES_MENU_INK;
            int32_t x = l.opt[k].l + (m->list ? 0 : OPT_INDENT);
            if (m->kind == PSNES_DLG_STACK) icon(f, a, m->icon[k], x, l.opt[k].t, &oc);
            text(f, rom, m->option[k], -1, x + m->indent, l.opt[k].t, ink, l.prop, &oc);
        }
        for (k = 0; k < m->nbut && k < PSNES_DLG_BUTTONS; k++) button(f, rom, &m->but[k], &c);
    }
}

void psnes_dialog_fit(const uint8_t *rom, const PsnesDialogModel *m, PsnesDialogModel *out)
{
    PsnesDialogLine line[PSNES_DLG_LINES];
    int32_t ww = m->box.r - m->box.l, wh = m->box.b - m->box.t, tw = ww - 2 * PSNES_DLG_INSET, w = 0, bw, bh;
    int n = 0, prop, i;
    if (out != m) memcpy(out, m, sizeof *out);
    if (tw > PSNES_DLG_FIT) tw = PSNES_DLG_FIT;
    if (tw < PITCH) return;             /* too narrow: the window's box */
    for (prop = 0; prop <= 1; prop++) {
        n = wrap(rom, m->title, tw, prop, line, PSNES_DLG_LINES);
        if (n * PSNES_DLG_LINE + 2 * PSNES_DLG_INSET <= wh) break;
    }
    if (prop > 1) prop = 1;
    for (i = 0; i < n; i++) {
        int32_t lw = width(rom, m->title + line[i].start, line[i].len, prop);
        if (lw > w) w = lw;
    }
    bw = w + 2 * PSNES_DLG_INSET;
    bh = (n > 0 ? n : 1) * PSNES_DLG_LINE + 2 * PSNES_DLG_INSET;
    if (bw > ww) bw = ww;
    if (bh > wh) bh = wh;
    out->box.l = m->box.l + (ww - bw) / 2;
    out->box.t = m->box.t + (wh - bh) / 2;
    out->box.r = out->box.l + bw;
    out->box.b = out->box.t + bh;
    out->nvis = 0;
    for (i = 0; i < m->nvis && i < PSNES_DLG_VIS; i++) {
        PresentRect r = meet(&m->vis[i], &out->box);
        if (!present_rect_empty(&r)) out->vis[out->nvis++] = r;
    }
}

int psnes_dialog_hit(const uint8_t *rom, const PsnesDialogModel *m, int32_t x, int32_t y)
{
    PsnesDialogLayout l;
    int k, in = 0;
    if (m->hwnd == 0u) return PSNES_DLG_HIT_OUT;
    for (k = 0; k < m->nvis && k < PSNES_DLG_VIS; k++)
        if (inside(&m->vis[k], x, y)) in = 1;
    if (!in) return PSNES_DLG_HIT_OUT;
    for (k = 0; k < m->nbut && k < PSNES_DLG_BUTTONS; k++)
        if (inside(&m->but[k].r, x, y)) return PSNES_DLG_HIT_BUTTON;
    if (m->list) return PSNES_DLG_HIT_BOX;
    (void)psnes_dialog_layout(rom, m, &l);
    for (k = 0; k < m->n && k < PSNES_DLG_OPTIONS; k++)
        if (inside(&l.opt[k], x, y) && l.opt[k].t < l.bottom && !(m->disabled >> k & 1u)) return k;
    return PSNES_DLG_HIT_BOX;
}

/* ---- the core's boxes ------------------------------------------------------------------------------------------- */
/* ---- the spaceship's launch --------------------------------------------------------------------------------- */
/* the cartridge's text at t as text (its codes back to the characters psnes_font_code gives them) up to FFh or FDh
 * (a choice's next entry); the codes read */
static size_t cart_text(const uint8_t *rom, uint32_t t, char *out, size_t cap)
{
    size_t n, w = 0u;
    int c;
    for (n = 0u; n < 64u && rom[t + n] != 0xFFu && rom[t + n] != 0xFDu; n++) {
        unsigned code = rom[t + n];
        for (c = code == 0u ? ' ' : 0x21; c < 0x7F && code != 0u && psnes_font_code(c) != code; c++) {
        }
        if (c < 0x7F && w + 1u < cap) out[w++] = (char)c;
    }
    out[w] = '\0';
    return n;
}

/* the cartridge's text `index` of the word table at t (in bank `bank`) */
static size_t cart_entry(const uint8_t *rom, uint32_t t, int index, uint32_t bank, char *out, size_t cap)
{
    uint32_t at = t + 2u * (uint32_t)index;
    return cart_text(rom, bank | (uint32_t)(rom[at] | rom[at + 1u] << 8), out, cap);
}

int psnes_dialog_launch(const uint8_t *rom, PsnesDialogModel *m, int which, int tribe, int value)
{
    char a[40], b[40], c[40];
    if (rom == NULL) return 0;
    if (which == PSNES_DLG_SAY) {
        /* C2:6A12: "<country> LAUNCH spaceship" (CA:03B9's name, text 0) / " Estimate arrival in <year> AD" */
        if (tribe < 1 || tribe > 14) return 0;
        (void)cart_entry(rom, NAME_COUNTRY, tribe - 1, 0x080000u, a, sizeof a);
        (void)cart_entry(rom, TEXT_SPACE, 0, 0x040000u, b, sizeof b);
        (void)cart_entry(rom, TEXT_SPACE, 1, 0x040000u, c, sizeof c);
        (void)snprintf(m->title, sizeof m->title, "%s%s\n%s %d AD", a, b, c, value);
        return 1;
    }
    if (which == PSNES_DLG_ASK) {
        /* C2:5CC7: "Confirm spaceship launch" (text 5), the chance with "chance of success" (6), the choice "No
         * launch" FDh "Launch CONFIRMED!" (7) */
        size_t n;
        uint32_t at = TEXT_SPACE + 14u;
        if (m->n < 2) return 0;
        (void)cart_entry(rom, TEXT_SPACE, 5, 0x040000u, a, sizeof a);
        (void)cart_entry(rom, TEXT_SPACE, 6, 0x040000u, b, sizeof b);
        (void)snprintf(m->title, sizeof m->title, "%s\n%d%% %s", a, value, b);
        at = 0x040000u | (uint32_t)(rom[at] | rom[at + 1u] << 8);
        n = cart_text(rom, at, m->option[0], PSNES_DLG_OPTION);
        if (rom[at + n] != 0xFDu) return 0;
        (void)cart_text(rom, at + (uint32_t)n + 1u, m->option[1], PSNES_DLG_OPTION);
        return 1;
    }
    return 0;
}

static struct {
    int menus;                          /* MenuZ's nesting */
    int owner;                          /* the nesting of the box's MenuZ, 0: none */
    PsnesDialogModel text;              /* its window, caption, title, options and one-shot options */
    int taken[2];                      /* a press taken (left, right): its release taken too */
    int news;                           /* ShowNewspaper runs */
    uint16_t news_hwnd;                 /* its window, 0: not yet */
    char headline[PSNES_DLG_TITLE];
    uint16_t disc_hwnd;                 /* a discovery's window (dialog 146 or 147), 0: none */
    char disc_text[PSNES_DLG_TITLE];    /* its text: g_messageText at its creation */
    int notes;                          /* ShowTextNoteDialog runs */
    uint16_t note_hwnd;                 /* its window (dialog 135) */
    char note_title[PSNES_DLG_CAPTION];
    int finds;                          /* ShowFindCityDialog runs */
    uint16_t find_hwnd;                 /* its window (dialog 131) */
    int stacks, stack_civ, stack_unit;  /* ShowUnitStackDialog runs: its civ and unit */
    uint16_t stack_hwnd;                /* its window (dialog 141) */
    uint32_t site;                      /* the last ShowTextDialog's return */
    int launch_civ;                     /* LaunchSpaceship's civilization */
    int launch;                         /* the box's MenuZ is the launch's: PSNES_DLG_SAY or _ASK, 0: none */
} g;

void psnes_dialog_reset(void)
{
    memset(&g, 0, sizeof g);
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

#endif

int psnes_dialog_menuz(const ObsProbe *p, PsnesDialogModel *m)
{
#if CIV_OBSERVER
    char raw[1024], *seg, *bar;
    int ok = 1, pic, k;
    uint32_t n;
    memset(m->caption, 0, sizeof m->caption);
    memset(m->title, 0, sizeof m->title);
    memset(m->option, 0, sizeof m->option);
    m->n = 0;
    m->hwnd = (uint16_t)core_word(w16q_arg32(p, 0), &ok);
    n = w16q_strn((vptr_t)w16q_arg32(p, 2), raw, sizeof raw);
    if (!ok || m->hwnd == 0u || n == 0u || n >= sizeof raw - 1u) return 0;
    bar = strchr(raw, '_');
    (void)psnes_dialog_fold(raw, bar != NULL ? (size_t)(bar - raw) : n, m->title, sizeof m->title);
    for (seg = bar; seg != NULL && m->n < PSNES_DLG_OPTIONS; seg = bar) {
        char *o = m->option[m->n];
        seg++;
        bar = strchr(seg, '_');
        (void)psnes_dialog_fold(seg, bar != NULL ? (size_t)(bar - seg) : strlen(seg), o, PSNES_DLG_OPTION);
        for (k = 0; o[k] != '\0'; k++)
            if (o[k] == '\n') o[k] = ' ';
        m->n++;
    }
    pic = core_word(PA_g_messagePicture, &ok);
    if (pic >= 0 && pic < CAPTIONS) {
        char cap[64];
        int good = 1;
        uint32_t at = w16q_rd32((vptr_t)(PA_g_messagePictureCaptions + 4u * (unsigned)pic), &good);
        if (good && w16q_strn((vptr_t)at, cap, sizeof cap) > 0u)
            (void)psnes_dialog_fold(cap, sizeof cap, m->caption, sizeof m->caption);
    }
    m->cols = core_word(PA_g_menuColumns, &ok);
    if (m->cols < 1) m->cols = 1;
    if (m->n > 15 && m->cols == 1) m->cols = 2;
    m->list = core_word(PA_g_messageUnderscoreAsList, &ok) == 1;
    m->disabled = (uint16_t)core_word(PA_g_menuDisabledMask, &ok);
    return ok;
#else
    (void)p;
    (void)m;
    return 0;
#endif
}

#if CIV_OBSERVER

static uint16_t child(uint16_t parent, unsigned id)
{
    uint16_t h;
    int n = 0;
    for (h = w16q_wnd_first(parent); h != 0u && n++ < 128; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}
#endif

#if CIV_OBSERVER
static void read_headline(char *s, size_t cap);
#endif

void psnes_dialog_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    if (e->type == OBS_DLG_CREATE) {
        unsigned t = e->u.create.tmpl;
        if (g.news && g.news_hwnd == 0u && t == NEWS_DIALOG) g.news_hwnd = e->hwnd;
        if (g.disc_hwnd == 0u && (t == DISCOVERY_DIALOG || t == DISCOVERY_DIALOG + 1u)) {
            g.disc_hwnd = e->hwnd;
            read_headline(g.disc_text, sizeof g.disc_text);
        }
        if (g.notes && g.note_hwnd == 0u && t == NOTE_DIALOG) g.note_hwnd = e->hwnd;
        if (g.finds && g.find_hwnd == 0u && t == FIND_DIALOG) g.find_hwnd = e->hwnd;
        if (g.stacks && g.stack_hwnd == 0u && t == STACK_DIALOG) g.stack_hwnd = e->hwnd;
    }
    if (e->type == OBS_WND_DESTROY && e->hwnd != 0u) {
        if (e->hwnd == g.news_hwnd) g.news_hwnd = 0u;
        if (e->hwnd == g.disc_hwnd) g.disc_hwnd = 0u;
        if (e->hwnd == g.note_hwnd) g.note_hwnd = 0u;
        if (e->hwnd == g.find_hwnd) g.find_hwnd = 0u;
        if (e->hwnd == g.stack_hwnd) g.stack_hwnd = 0u;
    }
#else
    (void)e;
#endif
}

#if CIV_OBSERVER
/* a core string at p folded into out (cap bytes with the NUL) */
static void core_text(uint32_t p, char *out, size_t cap)
{
    char raw[PSNES_DLG_TITLE];
    uint32_t n = w16q_strn((vptr_t)p, raw, sizeof raw);
    if (n >= sizeof raw) n = 0u;
    (void)psnes_dialog_fold(raw, n, out, cap);
}

/* the note's title without the stars round it (the font has none: "** Civilization Note **") */
static void read_note_title(const ObsProbe *p)
{
    char *s = g.note_title;
    size_t i = 0u, n;
    core_text(w16q_arg32(p, 4), s, sizeof g.note_title);
    while (s[i] == '*' || s[i] == ' ') i++;
    n = strlen(s + i);
    memmove(s, s + i, n + 1u);
    while (n > 0u && (s[n - 1u] == '*' || s[n - 1u] == ' ')) s[--n] = '\0';
}

/* the headline (or a discovery's text) into s: the core's g_messageText folded, its line breaks and runs of blanks
   one blank */
static void read_headline(char *s, size_t cap)
{
    size_t i, w = 0u;
    core_text(PA_g_messageText, s, cap);
    for (i = 0; s[i] != '\0'; i++) {
        char c = s[i] == '\n' ? ' ' : s[i];
        if (c == ' ' && (w == 0u || s[w - 1u] == ' ')) continue;
        s[w++] = c;
    }
    while (w > 0u && s[w - 1u] == ' ') w--;
    s[w] = '\0';
}
#endif

void psnes_dialog_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->id == OBS_P_ShowNewspaper) {
        if (p->phase == OBS_ENTER) {
            g.news = 1;
            g.news_hwnd = 0u;
            read_headline(g.headline, sizeof g.headline);
        } else {
            OBS_AT_EXIT(OBS_P_ShowNewspaper);
            g.news = 0;
            g.news_hwnd = 0u;
        }
        return;
    }
    if (p->id == OBS_P_ShowTextNoteDialog) {   /* (prefix, name, title, ...): far strings */
        if (p->phase == OBS_ENTER) {
            g.notes = 1;
            g.note_hwnd = 0u;
            read_note_title(p);
        } else {
            OBS_AT_EXIT(OBS_P_ShowTextNoteDialog);
            g.notes = 0;
            g.note_hwnd = 0u;
        }
        return;
    }
    if (p->id == OBS_P_ShowFindCityDialog) {
        if (p->phase == OBS_EXIT) OBS_AT_EXIT(OBS_P_ShowFindCityDialog);
        g.finds = p->phase == OBS_ENTER;
        g.find_hwnd = 0u;
        return;
    }
    if (p->id == OBS_P_ShowUnitStackDialog) {  /* (civ, unit) */
        if (p->phase == OBS_ENTER) {
            g.stack_civ = (int16_t)w16q_arg16(p, 0);
            g.stack_unit = (int16_t)w16q_arg16(p, 1);
        } else {
            OBS_AT_EXIT(OBS_P_ShowUnitStackDialog);
        }
        g.stacks = p->phase == OBS_ENTER;
        g.stack_hwnd = 0u;
        return;
    }
    if (p->id == OBS_P_LaunchSpaceship) {      /* (civ) */
        g.launch_civ = (int16_t)w16q_arg16(p, 0);
        return;
    }
    if (p->id == OBS_P_ShowTextDialog) {
        if (p->phase == OBS_ENTER) g.site = p->ra;
        else OBS_AT_EXIT(OBS_P_ShowTextDialog);
        return;
    }
    if (p->id != OBS_P_MenuZ) return;
    if (p->phase == OBS_ENTER) {
        g.menus++;
        if (g.owner == 0 && p->ra == FROM_SHOW_TEXT && psnes_dialog_menuz(p, &g.text)) {
            g.owner = g.menus;
            g.launch = g.site == SAY_SITE ? PSNES_DLG_SAY : g.site == ASK_SITE ? PSNES_DLG_ASK : 0;
        }
    } else {
        OBS_AT_EXIT(OBS_P_MenuZ);
        if (g.owner != 0 && g.menus == g.owner) g.owner = 0;
        if (g.menus > 0) g.menus--;
    }
#else
    (void)p;
#endif
}

#if CIV_OBSERVER
/* the core's buttons hb[0..n-1] that are shown: their places, labels ('&' removed) and states */
static void buttons(PsnesDialogModel *m, const uint16_t *hb, int n)
{
    int i;
    for (i = 0; i < n && m->nbut < PSNES_DLG_BUTTONS; i++) {
        W16qWnd b;
        W16qBtn st;
        PsnesDialogButton *o = &m->but[m->nbut];
        size_t k, j = 0;
        if (hb[i] == 0u || !w16q_wnd(hb[i], &b) || !b.shown) continue;
        o->r = rect_of(&b.wr);
        for (k = 0; b.text[k] != '\0' && j + 1u < sizeof o->text; k++)
            if (b.text[k] != '&') o->text[j++] = b.text[k];
        o->text[j] = '\0';
        o->pressed = w16q_btn(hb[i], &st) && st.pressed;
        m->nbut++;
    }
}

static int class_is(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++)
        if ((*a | 0x20) != (*b | 0x20)) return 0;
    return *a == *b;
}

/* the message box: its caption, its laid-out lines (each a line of the box's text) and buttons */
static void read_msgbox(PsnesDialogModel *m, const W16qWnd *w, const W16qMsgBox *mb)
{
    uint16_t hb[3];
    size_t at = 0;
    int i;
    (void)psnes_dialog_fold(w->text, sizeof w->text, m->caption, sizeof m->caption);
    for (i = 0; i < mb->nlines && i < W16Q_MB_LINES && at + 1u < sizeof m->title; i++) {
        if (i > 0) m->title[at++] = '\n';
        at += psnes_dialog_fold(mb->line[i], W16Q_MB_LINE_LEN, m->title + at, sizeof m->title - at);
    }
    for (i = 0; i < 3; i++) hb[i] = i < mb->nbtn ? mb->btn[i].hwnd : 0u;
    buttons(m, hb, 3);
}

/* Find City: the prompt, the list's rows in the core list's place (the edition's 16-pixel lines; the first the core
 * shows, later when the chosen one would be below them), the chosen one; a row's click point the core's row of its
 * item (the list's row height each) */
static void read_list(PsnesDialogModel *m, uint16_t h)
{
    uint16_t lb = child(h, ID_LIST), pr = child(h, ID_PROMPT), hb[2];
    W16qWnd w;
    int count, top, sel, rows, lines, first, k, ih;
    if (pr != 0u && w16q_wnd(pr, &w) && w.shown)
        (void)psnes_dialog_fold(w.text, sizeof w.text, m->caption, sizeof m->caption);
    hb[0] = child(h, ID_OK);
    hb[1] = child(h, ID_HELP);
    buttons(m, hb, 2);
    if (lb == 0u || !w16q_wnd(lb, &w) || !w.shown || (ih = w16q_lb_item_h(lb)) <= 0) return;
    count = w16q_lb_count(lb);
    top = w16q_lb_top(lb);
    sel = w16q_lb_sel(lb);
    rows = (w.cr.b - w.cr.t) / ih;
    lines = (w.cr.b - w.cr.t) / PSNES_DLG_LINE;
    if (top < 0 || count <= 0 || rows < 1 || lines < 1) return;
    m->area = rect_of(&w.cr);
    first = sel >= top + lines && sel < top + rows ? sel - lines + 1 : top;
    for (k = 0; k < lines && first + k < count && first + k < top + rows && m->n < PSNES_DLG_OPTIONS; k++) {
        char raw[PSNES_DLG_OPTION], *o = m->option[m->n];
        int j;
        if (w16q_lb_item(lb, first + k, raw, (int)sizeof raw) < 0) break;
        (void)psnes_dialog_fold(raw, sizeof raw, o, PSNES_DLG_OPTION);
        for (j = 0; o[j] != '\0'; j++)
            if (o[j] == '\n') o[j] = ' ';
        m->px[m->n] = (int16_t)(w.cr.l + 8);
        m->py[m->n] = (int16_t)(w.cr.t + (first + k - top) * ih + ih / 2);
        m->n++;
    }
    if (sel >= first && sel < first + m->n) m->sel = sel - first;
}

/* the cartridge's name `index` in the table at t (each ended by FFh) as text */
static void cart_name(const uint8_t *rom, uint32_t t, int index, char *out, size_t cap)
{
    size_t n = 0u, w = 0u;
    int k = 0, c;
    while (k < index && n++ < 4096u)
        if (rom[t++] == 0xFFu) k++;
    for (n = 0u; n < 32u && rom[t + n] != 0xFFu && w + 1u < cap; n++) {
        unsigned code = rom[t + n];
        for (c = code == 0u ? ' ' : 0x21; c < 0x7F && code != 0u && psnes_font_code(c) != code; c++) {
        }
        if (c < 0x7F) out[w++] = (char)c;
    }
    out[w] = '\0';
}

/* the unit stack: a row each of the ring from the core's unit (its icon, the cartridge's name, (V) for a veteran,
 * the home city), at most the rows of the core's window; a row's click point the core's (y - 5) / 33 */
static void read_stack(const uint8_t *rom, PsnesDialogModel *m, const W16qWnd *d)
{
    uint16_t hb = child(d->hwnd, ID_OK);
    W16qWnd o;
    int civ = g.stack_civ, u = g.stack_unit, k, max = (d->cr.b - d->cr.t - 10) / STACK_ROW;
    int32_t right = (hb != 0u && w16q_wnd(hb, &o) ? o.wr.l : d->cr.r) - d->cr.l - 4;
    buttons(m, &hb, 1);
    if (civ < 0 || civ > 7 || rom == NULL) return;
    m->indent = ICON_W;
    for (k = 0; k < max && k < PSNES_DLG_OPTIONS && u >= 0 && u < 128; k++) {
        uint8_t r[12];
        char name[24], home[PSNES_DLG_OPTION];
        int city, ok = 1;
        size_t len;
        if (w16q_read((vptr_t)(PA_g_units + 0x600u * (unsigned)civ + 12u * (unsigned)u), r, 12u) != 12u) break;
        city = (int8_t)r[11];
        cart_name(rom, NAME_UNIT, r[3] < 28u ? r[3] : 0, name, sizeof name);
        strcpy(home, "NONE");
        if (city >= 0 && city < 128) {
            int idx = w16q_rd16((vptr_t)(PA_g_cities + 28u * (unsigned)city + 22u), &ok) & 0xFF;
            if (ok) core_text(PA_g_cityNames + 32u * (unsigned)idx, home, 16u);
        }
        (void)snprintf(m->option[k], PSNES_DLG_OPTION, "%s%s", name, (r[0] & 0x20u) ? " (V)" : "");
        len = strlen(m->option[k]);
        (void)snprintf(m->option[k] + len, PSNES_DLG_OPTION - len, "%*s%s",
                       len < STACK_HOME ? (int)(STACK_HOME - len) : 1, "", home);
        m->icon[k] = (int16_t)(civ << 8 | r[3]);
        m->px[k] = (int16_t)(d->cr.l + right / 2);
        m->py[k] = (int16_t)(d->cr.t + 21 + STACK_ROW * k);
        m->n++;
        u = r[10] == 0xFFu ? -1 : r[10];
        if (u == g.stack_unit) break;
    }
}
#endif

int psnes_dialog_read(const uint8_t *rom, PsnesDialogModel *m)
{
#if CIV_OBSERVER
    static W16qRgn vis;
    static W16qMsgBox mb;
    W16qWnd w;
    int ok = 1, i, kind = PSNES_DLG_MENU;
    uint16_t h = 0u, act = w16q_active();
    memset(m, 0, sizeof *m);
    m->sel = -1;
    if (act != 0u && w16q_wnd(act, &w) && class_is(w.cls, "#MsgBox") && w16q_msgbox(act, &mb)) {
        h = act;
        kind = PSNES_DLG_MSGBOX;
    } else if (g.owner != 0) {
        h = g.menus == g.owner ? g.text.hwnd : 0u;
    } else if (g.notes && g.note_hwnd != 0u) {
        h = g.note_hwnd;
        kind = PSNES_DLG_NOTE;
    } else if (g.finds && g.find_hwnd != 0u) {
        h = g.find_hwnd;
        kind = PSNES_DLG_LIST;
    } else if (g.stacks && g.stack_hwnd != 0u) {
        h = g.stack_hwnd;
        kind = PSNES_DLG_STACK;
    } else if (g.news) {
        h = g.news_hwnd;
        kind = PSNES_DLG_NEWS;
    } else if (g.disc_hwnd != 0u) {
        h = g.disc_hwnd;
        kind = PSNES_DLG_NEWS;
    }
    if (h == 0u || !w16q_wnd(h, &w) || !w.shown) return 0;
    m->box = rect_of(&w.wr);
    if (w16q_wnd_vis(h, &vis) == 0)
        for (i = 0; i < vis.n && m->nvis < PSNES_DLG_VIS; i++) {
            PresentRect r = rect_of(&vis.r[i]);
            r = meet(&r, &m->box);
            if (!present_rect_empty(&r)) m->vis[m->nvis++] = r;
        }
    if (m->nvis == 0) return 0;
    m->hwnd = h;
    m->kind = kind;
    m->cols = 1;
    switch (kind) {
    case PSNES_DLG_NEWS: memcpy(m->title, g.news ? g.headline : g.disc_text, sizeof m->title); return 1;
    case PSNES_DLG_MSGBOX: read_msgbox(m, &w, &mb); return 1;
    case PSNES_DLG_NOTE: {
        uint16_t hb = child(h, ID_OK);
        memcpy(m->caption, g.note_title, sizeof m->caption);
        core_text(PA_g_messageText, m->title, sizeof m->title);
        buttons(m, &hb, 1);
        return 1;
    }
    case PSNES_DLG_LIST: read_list(m, h); return 1;
    case PSNES_DLG_STACK: read_stack(rom, m, &w); return 1;
    default: break;
    }
    memcpy(m->caption, g.text.caption, sizeof m->caption);
    memcpy(m->title, g.text.title, sizeof m->title);
    memcpy(m->option, g.text.option, sizeof m->option);
    m->n = g.text.n;
    m->cols = g.text.cols;
    m->list = g.text.list;
    m->disabled = g.text.disabled;
    m->sel = core_word(PA_g_menuSelection, &ok);
    if (!ok) m->sel = -1;
    if (g.launch == PSNES_DLG_SAY && g.launch_civ >= 1 && g.launch_civ <= 7) {
        /* the edition's launch: its black screen and its words; the core's OK stays */
        int civ = g.launch_civ, tribe, year;
        ok = 1;
        tribe = psnes_leader_of_tribe(core_word(PA_g_playerCivId + 2u * (unsigned)civ, &ok));
        year = (int16_t)core_word(PA_g_spaceshipArrivalYear + 2u * (unsigned)civ, &ok);
        if (ok && psnes_dialog_launch(rom, m, PSNES_DLG_SAY, tribe, year)) {
            /* alone on the black screen: all of it shown, at least the edition's 32 tiles wide */
            int32_t grow = PSNES_DLG_FIT + 2 * PSNES_DLG_INSET - (m->box.r - m->box.l);
            if (grow > 0) {
                m->box.l -= grow / 2;
                m->box.r += grow - grow / 2;
            }
            m->nvis = 1;
            m->vis[0] = m->box;
            m->backdrop = 1;
        }
    } else if (g.launch == PSNES_DLG_ASK) {
        /* the core's "(N% chance of success)": N in the edition's words */
        const char *t = strchr(m->title, '%');
        int pct = 0;
        if (t != NULL) {
            while (t > m->title && t[-1] >= '0' && t[-1] <= '9') t--;
            for (; *t >= '0' && *t <= '9' && pct < 1000; t++) pct = pct * 10 + (*t - '0');
            (void)psnes_dialog_launch(rom, m, PSNES_DLG_ASK, 0, pct);
        }
    }
    {
        uint16_t hb[2];
        hb[0] = child(g.text.hwnd, ID_OK);
        hb[1] = child(g.text.hwnd, ID_HELP);
        buttons(m, hb, 2);
    }
    return 1;
#else
    (void)rom;
    memset(m, 0, sizeof *m);
    m->sel = -1;
    return 0;
#endif
}

int psnes_dialog_owns(const uint8_t *rom, const HostEvent *e)
{
#if CIV_OBSERVER
    static PsnesDialogModel m;
    int hit;
    if (e->type == HOST_EV_LBUTTONUP || e->type == HOST_EV_RBUTTONUP) return g.taken[e->type == HOST_EV_RBUTTONUP];
    if (e->type != HOST_EV_LBUTTONDOWN && e->type != HOST_EV_RBUTTONDOWN) return 0;
    if (rom == NULL || !psnes_dialog_read(rom, &m) || m.kind == PSNES_DLG_NEWS) return 0;
    hit = psnes_dialog_hit(rom, &m, e->x, e->y);
    return hit != PSNES_DLG_HIT_OUT && hit != PSNES_DLG_HIT_BUTTON;
#else
    (void)rom;
    (void)e;
    return 0;
#endif
}

int psnes_dialog_filter(const uint8_t *rom, const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    static PsnesDialogModel m;
    int b, hit;
    if (e->type == HOST_EV_LBUTTONUP || e->type == HOST_EV_RBUTTONUP) {
        b = e->type == HOST_EV_RBUTTONUP;
        if (!g.taken[b]) return 0;
        g.taken[b] = 0;
        return -1;
    }
    if (e->type != HOST_EV_LBUTTONDOWN && e->type != HOST_EV_RBUTTONDOWN) return 0;
    if (rom == NULL || !psnes_dialog_read(rom, &m) || m.kind == PSNES_DLG_NEWS) return 0;
    hit = psnes_dialog_hit(rom, &m, e->x, e->y);
    if (hit == PSNES_DLG_HIT_OUT || hit == PSNES_DLG_HIT_BUTTON) return 0;
    b = e->type == HOST_EV_RBUTTONDOWN;
    g.taken[b] = 1;
    if (hit >= 0 && !b) {
        int n = 0;
        if (m.kind == PSNES_DLG_MENU) n = core_click(child(m.hwnd, ID_OPTION + (unsigned)hit), out, max);
        else if ((m.kind == PSNES_DLG_LIST || m.kind == PSNES_DLG_STACK) && max >= 3)
            n = core_click_at(m.px[hit], m.py[hit], out);
        if (n > 0) return n;
    }
    return -1;
#else
    (void)rom;
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}
