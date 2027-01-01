/*
 * pdos_ui.glue.c - the DOS program's drawing helpers above the driver (pdos_ui.h; extension D4a).  This is civ64's own
 * part: the surfaces, the header's texts, the box's extent, page 2's art.  The boxes, the border and the menu routine are
 * recompiled from the builder's own CIV.EXE, and the PC-98's from its CIV.EXE (recomp/editions16.py; pdos_ui.spec.py
 * names the routines).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_assets.h"
#include "pdos_ega.h"
#include "pdos_glyph.h"
#include "pdos_shapes98.h"                           /* OPT-GFX-PC98-05 */
#include "pdos_ui.h"
#include "../../recomp/editions/pdos_rc.h"

/* without an edition its routines end at once: no box, and the PC-98's words are 0 */
#ifdef CIV_NO_DOS
static int rc_ui(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef CIV_NO_PC98
static int rc_ui98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_title(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_play(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_setup(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_file(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_court(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_court2(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_palace(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_quiz(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_w98_space(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
/*@RECOMP*/
/* ---- the runs: ss = ds = the program's DGROUP, the words the routines read filled for each call ---------------- */
#define UI_STACK 0x6400u
#define UI_PORT 0x0200u                 /* stands for the current port */
#define UI_PAGE2 0x0300u                /* page 2's */
#define UI_TEXT 0xE000u                 /* the lines, each with its line feed */
#define UI_TEXT_MAX 0x1FF0u
#define UI_TITLE 0x3000u                /* the PC-98's: the header's title */
#define UI_ICON 1u                      /* + n: stands for the report icon n */
#define UI_TABLE_LINES 32               /* the lines' table meets the count of the lines there */

/* the words of the two programs' DGROUPs that the menu routine shares with its caller */
typedef struct UiAt {
    uint16_t port, page2, vga, text_box, header, help, h8, nlines, table, h, w, right, first, nitems, keys, hdr;
    uint16_t disabled, marks, start, draw, ok, ok2, flash, mx, my, button, titles, helpline;
} UiAt;
static const UiAt AT_DOS = {0x00AAu, 0x19E8u, 0xD762u, 0x2F98u, 0x2F9Eu, 0x2FA0u, 0x3936u, 0x658Eu, 0x654Eu, 0x2FA4u,
                            0xD4C8u, 0xDE0Eu, 0xB1ECu, 0xD208u, 0xDC4Au, 0x654Cu, 0xB276u, 0xD7F2u, 0x2F9Au, 0xD2E2u,
                            0x8066u, 0xD206u, 0x2F9Cu, 0xDB3Cu, 0xDB3Eu, 0xDB3Au, 0x2FA6u, 0x2FBDu};
static const UiAt AT_98 = {0x1BE6u, 0u, 0u, 0x261Cu, 0x2622u, 0x2624u, 0x38C6u, 0x7688u, 0x7648u, 0x2628u,
                           0xBEB6u, 0xC626u, 0x9D0Cu, 0xBBECu, 0xC452u, 0x7646u, 0x9DA4u, 0xBFB4u, 0x261Eu, 0xBCD0u,
                           0x8BE4u, 0xBBEAu, 0x2620u, 0xC334u, 0xC336u, 0xC332u, 0x262Au, 0x2641u};
enum { W98_BOX, W98_BAR, W98_TEXT, W98_FRAME };
static const uint16_t AT_W98[4] = {0xC330u, 0x7BE2u, 0xBBF0u, 0x9CF2u};
#define W98_HELP_DX (0x66 - 2 * 0x4A)   /* port choice: the help line's English words start further left */

typedef struct UiRun {
    PdosMach *m;
    PdosPort *p;
    const PdosMach *from;               /* the layout: where the bar's colour is read */
    PdosRand *rng;
    const UiAt *at;
    const PdosMenuBox *b;
    const uint8_t *const *lines;
    const uint8_t *title;               /* NULL: none */
    uint16_t len;                       /* of the lines' text */
    uint16_t line32;                    /* the table's entry that meets the count */
    int count;
    int widths;
    int draw;                           /* the boxes' probes: go on */
    int hit;
} UiRun;

static uint8_t *ui_mem(DosCpu *c, uint16_t off)
{
    return c->mem + dosc_lin(PDOS_RC_UI, off);
}

static uint16_t ui_get(DosCpu *c, uint16_t off)
{
    return (uint16_t)dosc_r16(c, PDOS_RC_UI, off);
}

static void ui_set(DosCpu *c, uint16_t off, int v)
{
    dosc_w16(c, PDOS_RC_UI, off, (uint16_t)v);
}

static void port_in(DosCpu *c, const PdosPort *p)
{
    ui_set(c, UI_PORT + 12u, p->colour);
    ui_set(c, UI_PORT + 14u, p->bg);
    ui_set(c, UI_PORT + 16u, p->font);
}

static void port_out(DosCpu *c, PdosPort *p)
{
    p->colour = ui_get(c, UI_PORT + 12u);
    p->bg = ui_get(c, UI_PORT + 14u);
    p->font = ui_get(c, UI_PORT + 16u);
}

/* DOS's text routine R:0182:005C (the PC-98's 1321:0078) with its top-left at PC-98 pixel (px, py) */
static void text98(PdosPort *p, const uint8_t *s, int32_t px, int32_t py, uint16_t c)
{
    int16_t x;
    int16_t y;
    PdosPort q = pdos_p98_at(p, px, py, &x, &y);
    (void)pdos_text_t(&q, s, x, y, c);
    p->colour = q.colour;
    p->style = q.style;
}

/* the string at s; an empty line that the routine has marked stays empty: the mark has no byte of its own */
static const uint8_t *line_text(const UiRun *q, DosCpu *c, uint16_t s)
{
    int i;
    for (i = 0; q->lines != NULL && *ui_mem(c, s) == 0x5Eu && i < q->b->nlines && i < UI_TABLE_LINES; i++) {
        if (ui_get(c, (uint16_t)(q->at->table + 2 * i)) == (uint16_t)(s - UI_TEXT) && q->lines[i][0] == 0u) {
            return (const uint8_t *)"";
        }
    }
    return ui_mem(c, s);
}

static int lines_to(DosCpu *c, unsigned n)
{
    const uint8_t *t = ui_mem(c, UI_TEXT);
    unsigned i;
    int k = 0;
    for (i = 0u; i < n; i++) {
        k += t[i] == (uint8_t)'\n';
    }
    return k;
}

/* what both programs' menu routines meet between the lines: 1 when it was one of these places */
static void table_probe(DosCpu *c, const UiRun *q, int before)
{
    if (q->b->nlines >= UI_TABLE_LINES) {
        ui_set(c, q->at->nlines, before ? q->line32 : q->b->nlines);
    }
}

static int ui_hook(DosCpu *c, int kind, uint32_t v)
{
    UiRun *q = (UiRun *)c->ctx;
    PdosPort *p = q->p;
    uint16_t a[8];
    unsigned i;
    if (kind == DOSC_PROBE) {
        switch (c->ip) {
        case 0x01C5u:                                   /* a disabled item: the caller's affair */
            q->hit = 1;
            dosc_w16(c, c->ss, (uint16_t)(c->bp - 2u), (uint16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 4u)));
            return 0;
        case 0x03DEu:                                   /* the hotkey is found */
            q->hit = 1;
            return 0;
        case 0x0238u:                                   /* the item is known: nothing to draw on, no more to do */
            return p != NULL ? 0 : DOSC_WAIT;
        case 0x05E4u:                                   /* measured */
            return q->draw || ((dosc_r16(c, c->ss, (uint16_t)(c->bp + 10u)) & 1u) == 0u && q->title != NULL)
                   ? 0 : DOSC_WAIT;
        case 0x0661u:                                   /* and the header's title */
            if (q->draw) {
                ui_set(c, q->at->right, q->b->right);
            }
            return q->draw ? 0 : DOSC_WAIT;
        case 0x0799u:                                   /* behind the help line */
            return q->lines != NULL ? 0 : DOSC_WAIT;
        case 0x0920u:
            table_probe(c, q, 1);
            return 0;
        case 0x08FDu:
            table_probe(c, q, 0);
            return 0;
        default:
            return DOSC_WAIT;
        }
    }
    if (kind == DOSC_INT) {                             /* rows of height 0: no lines */
        c->ax = 0u;
        c->ip = (uint16_t)(c->ip + 2u);
        return 0;
    }
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = dosc_arg(c, kind, i);
    }
    switch (v) {
    case 0x0182000Au:                                   /* line(x1, y1, x2, y2, colour) */
        if (q->widths != 2 || q->title != NULL) {       /* no title, no rule */
            pdos_line(p, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], a[4]);
        }
        break;
    case 0x01820148u:                                   /* the fill, both corners in it */
        pdos_fill_rect(p, (int16_t)a[0], (int16_t)a[1], (int16_t)(a[2] - a[0] + 1), (int16_t)(a[3] - a[1] + 1), a[4]);
        break;
    case 0x0182005Cu:                                   /* text(s, x, y, colour) */
        port_out(c, p);
        (void)pdos_text_t(p, line_text(q, c, a[0]), (int16_t)a[1], (int16_t)a[2], a[3]);
        port_in(c, p);
        break;
    case 0x018200EFu:
        q->widths++;
        c->ax = (uint16_t)pdos_text_width(p, ui_mem(c, a[0]));
        break;
    case 0x00000784u:                                   /* recolour(port, x, y, w, h, from, to) */
        pdos_recolour(p, (int16_t)a[1], (int16_t)a[2], a[3], a[4], (uint8_t)a[5], (uint8_t)a[6]);
        break;
    case 0x0000078Bu:
        c->ax = (uint16_t)pdos_char_width((int)a[0], (int)(a[1] & 0xFFu));
        break;
    case 0x000007C3u:
        c->ax = (uint16_t)pdos_line_height((int)a[0]);
        break;
    case 0x000007D1u:                                   /* the screen's pixel */
        c->ax = pdos_get(&q->from->port[0], (int16_t)a[1], (int16_t)a[2]);
        break;
    case 0x000007FBu:                                   /* copy(from, x, y, w, h, to, x, y) */
        pdos_copy_rect(&q->m->port[2], (int16_t)a[1], (int16_t)a[2], a[3], a[4], p, (int16_t)a[6], (int16_t)a[7]);
        break;
    case 0x00000BFAu:                                   /* fill(port, x, y, w, h, colour) */
        pdos_fill_rect(p, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], a[5]);
        break;
    case 0x0000084Du:                                   /* the report's icon */
        pdos_sprite(p, (int16_t)a[1], (int16_t)a[2], pdos_shape(PDOS_SH_REPORT, (int)a[3] - (int)UI_ICON));
        break;
    case 0x1DC4005Du:
        c->ax = (uint16_t)pdos_random(q->rng, (int16_t)a[0]);
        break;
    case 0x01A80268u:                                   /* the pointer off */
        break;
    case 0x20451E94u:                                   /* strlen of the lines */
        c->ax = q->len;
        if (c->ip == 0x0543u && q->count >= UI_TABLE_LINES) {    /* in the loop: the count that the table meets */
            ui_set(c, q->at->nlines, lines_to(c, dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x56u))));
        }
        break;
    case 0x20451E62u: {                                 /* strcpy of the header's caption: the whole title */
        size_t n = q->title != NULL ? strlen((const char *)q->title) : 0u;
        memcpy(ui_mem(c, a[0]), q->title != NULL ? (const void *)q->title : (const void *)"", n + 1u);
        c->ax = a[0];
        break;
    }
    case 0x20451E22u:                                   /* and " report" behind it, which it has */
        c->ax = a[0];
        break;
    default:
        return DOSC_WAIT;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* the PC-98's, at PC-98 pixels; its colour words are in the memory as they are drawn */
static int ui98_hook(DosCpu *c, int kind, uint32_t v)
{
    UiRun *q = (UiRun *)c->ctx;
    PdosPort *p = q->p;
    uint16_t a[7];
    unsigned i;
    if (kind == DOSC_PROBE) {
        switch (c->ip) {
        case 0x0140u:                                   /* a disabled item */
            q->hit = 1;
            dosc_w16(c, c->ss, (uint16_t)(c->bp - 2u), (uint16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 4u)));
            return 0;
        case 0x01B3u:
            return p != NULL ? 0 : DOSC_WAIT;
        case 0x0406u:                                   /* port choice: DOS's item rule whatever the rows' height */
            if (q->b->h8) {
                ui_set(c, q->at->h, 16);
            }
            return 0;
        case 0x049Bu:                                   /* port choice: DOS's characters from 80h on, of one byte */
            c->si--;
            dosc_w16(c, c->ss, (uint16_t)(c->bp - 0x54u),
                     (uint16_t)(dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x54u)) - 0x12u +
                                2u * (unsigned)pdos_char_width(p->font, *ui_mem(c, c->bx))));
            return 0;
        case 0x04F4u:
            ui_set(c, q->at->nlines, q->count++);
            return 0;
        case 0x047Fu:
        case 0x0508u:
            ui_set(c, q->at->nlines, q->count);
            return 0;
        case 0x0576u:
            return q->draw || ((dosc_r16(c, c->ss, (uint16_t)(c->bp + 10u)) & 2u) == 0u && q->title != NULL)
                   ? 0 : DOSC_WAIT;
        case 0x061Du:
            if (q->draw) {
                ui_set(c, q->at->right, q->b->right98);
            }
            return q->draw ? 0 : DOSC_WAIT;
        case 0x07BCu:
            table_probe(c, q, 1);
            return 0;
        case 0x08E6u:
            table_probe(c, q, 0);
            return 0;
        default:
            return DOSC_WAIT;
        }
    }
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;
    }
    if (v == 0x1AC301A0u) {                             /* room on the stack for ax bytes */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    }
    for (i = 0u; i < 7u; i++) {
        a[i] = dosc_arg(c, kind, i);
    }
    switch (v) {
    case 0x03210008u: {                                 /* line, all of them level or upright */
        int32_t w = (int16_t)a[2] - (int16_t)a[0];
        int32_t h = (int16_t)a[3] - (int16_t)a[1];
        int rule = q->widths == 2;
        if (!rule || q->title != NULL) {
            pdos_p98_fill(p, (int16_t)a[0], (int16_t)a[1], w + 1, h + 1,
                          (uint8_t)(rule ? PDOS_P98_MAP_DAC + a[4] : a[4]));
        }
        break;
    }
    case 0x032101F8u:                                   /* the fill, both corners in it */
        pdos_p98_fill(p, (int16_t)a[0], (int16_t)a[1], (int16_t)(a[2] - a[0] + 1), (int16_t)(a[3] - a[1] + 1), (uint8_t)a[4]);
        break;
    case 0x03210078u:
        port_out(c, p);
        text98(p, line_text(q, c, a[0]), (int16_t)a[1] + (a[0] == q->at->helpline ? W98_HELP_DX : 0), (int16_t)a[2], a[3]);
        port_in(c, p);
        break;
    case 0x03210124u:
        q->widths++;
        c->ax = (uint16_t)(2 * pdos_text_width(p, ui_mem(c, a[0])));
        break;
    case 0x03581ED0u:
        pdos_p98_recolour(p, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (uint8_t)a[5], (uint8_t)a[6]);
        break;
    case 0x00DC01E5u:
        c->ax = (uint16_t)(2 * pdos_char_width((int)a[0], (int)(a[1] & 0xFFu)));
        break;
    case 0x00DC021Du:
        c->ax = (uint16_t)(2 * pdos_line_height((int)a[0]));
        break;
    case 0x00DC02B0u: {                                 /* the advisor: BASE2 B5h on, 4 further the modern ones */
        int n = q->b->header - 1;
        const PdosShape *sh = n >= 3 ? pdos_shapes98_base2(0xB5 + 4 * (q->b->p98_modern != 0u) + n - 3) : NULL;
        if (sh != NULL) {
            int16_t x;
            int16_t y;
            PdosPort at = pdos_p98_at(p, (int16_t)a[1], (int16_t)a[2], &x, &y);
            (void)pdos_sprite_clipped(&at, x, y, sh);
        }
        break;
    }
    case 0x0000041Cu:
        break;
    default:
        return DOSC_WAIT;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void ui_cpu(DosCpu *c, UiRun *q, PdosMach *m, PdosPort *p, const PdosMenuBox *b)
{
    int p98 = b != NULL && b->p98 != 0u;
    memset(q, 0, sizeof *q);
    q->m = m;
    q->from = m;
    q->p = p;
    q->b = b;
    q->at = p98 ? &AT_98 : &AT_DOS;
    pdos_rc_cpu(c, NULL, p98 ? ui98_hook : ui_hook, q);
    c->ds = c->es = c->ss = PDOS_RC_UI;
    c->sp = UI_STACK;
    ui_set(c, q->at->port, UI_PORT);
    if (!p98) {
        ui_set(c, q->at->page2, UI_PAGE2);
        ui_set(c, q->at->vga, m != NULL ? (int)m->vga : 1);
        ui_set(c, q->at->text_box, m != NULL ? (int)m->box_texture : 0);
    }
    if (p != NULL) {
        port_in(c, p);
    }
}

static int ui_go(DosCpu *c, uint16_t seg, uint16_t off)
{
    UiRun *q = (UiRun *)c->ctx;
    int r;
    dosc_enter(c, seg, off, 1);
    r = q->at == &AT_98 ? rc_ui98(c) : rc_ui(c);
    if (q->p != NULL && r != DOSC_LOST) {
        port_out(c, q->p);
    }
    return r;
}

static void push_words(DosCpu *c, int n, const int *v)       /* the last argument first */
{
    while (n > 0) {
        dosc_push(c, (uint16_t)v[--n]);
    }
}

/* ---- the boxes ------------------------------------------------------------------------------------------------- */
int16_t pdos_clamp16(int16_t v, int16_t lo, int16_t hi)
{
    DosCpu c;
    UiRun q;
    const int a[3] = {v, lo, hi};
    ui_cpu(&c, &q, NULL, NULL, NULL);
    push_words(&c, 3, a);
    return ui_go(&c, 0x1DC4u, 0x007Cu) == DOSC_DONE ? (int16_t)c.ax : lo;
}

static void ui_box(PdosMach *m, PdosPort *p, uint16_t seg, uint16_t off, int n, const int *a)
{
    DosCpu c;
    UiRun q;
    ui_cpu(&c, &q, m, p, NULL);
    push_words(&c, n, a);
    (void)ui_go(&c, seg, off);
}

void pdos_outline(PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c)
{
    const int a[5] = {x, y, w, h, c};
    ui_box(NULL, p, 0x1D05u, 0x0A05u, 5, a);
}

void pdos_bevel(PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c1, uint16_t c2)
{
    const int a[6] = {x, y, w, h, c1, c2};
    ui_box(NULL, p, 0x1D05u, 0x0A66u, 6, a);
}

void pdos_texture(PdosMach *m, PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h)
{
    const int a[4] = {x, y, w, h};
    ui_box(m, p, 0x1DC4u, 0x03CEu, 4, a);
}

void pdos_panel(PdosMach *m, PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h)
{
    const int a[4] = {x, y, w, h};
    ui_box(m, p, 0x0238u, 0x1BB2u, 4, a);
}

void pdos_box(PdosMach *m, PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c)
{
    const int a[5] = {x, y, w, h, c};
    ui_box(m, p, 0x1D05u, 0x096Cu, 5, a);
}

void pdos_border(PdosMach *m, PdosPort *p, PdosRand *rng)
{
    DosCpu c;
    UiRun q;
    ui_cpu(&c, &q, m, p, NULL);
    q.rng = rng;
    (void)ui_go(&c, 0x0866u, 0x260Eu);
}

/* ---- OPT-GFX-PC98-05: the PC-98's colour words (pdos_ui.h; docs/pc98-graphics-record.md 4.8) ---- */
static void words98(DosCpu *c, int (*run)(DosCpu *), uint16_t seg, uint16_t off)
{
    dosc_enter(c, seg, off, 1);
    (void)run(c);
}

/* the words of `set` as the scenes' code leaves them, play's before it: 1, or 0 without the PC-98 edition */
static int p98_words(int set, uint8_t w[4])
{
    static uint8_t done[PDOS_P98W_LAST + 1][5];
    unsigned i;
    if (set < (int)PDOS_P98W_TITLE || set > (int)PDOS_P98W_LAST) {
        return 0;
    }
    if (done[set][4] == 0u) {
        DosCpu c;
        pdos_rc_cpu(&c, NULL, ui98_hook, NULL);
        c.ds = c.es = c.ss = PDOS_RC_UI;
        c.sp = UI_STACK;
        c.bp = (uint16_t)(UI_STACK - 0x10u);
        c.sp = (uint16_t)(UI_STACK - 0x40u);
        dosc_enter(&c, 0x0358u, 0x1EB0u, 1);
        if (rc_w98_play(&c) != DOSC_STOP) {
            return 0;
        }
        if (set == (int)PDOS_P98W_TITLE) {
            words98(&c, rc_w98_title, 0u, 0x02D7u);
        } else if (set == (int)PDOS_P98W_SETUP) {
            words98(&c, rc_w98_setup, 0x1E00u, 0x002Du);
        } else if (set == (int)PDOS_P98W_FILE) {
            words98(&c, rc_w98_file, 0x1E00u, 0x066Cu);
        } else if (set >= (int)PDOS_P98W_COURT(0) && set <= (int)PDOS_P98W_COURT(7)) {
            dosc_w16(&c, c.ss, (uint16_t)(c.bp - 0x12u), (uint16_t)(set - (int)PDOS_P98W_COURT(0)));
            words98(&c, rc_w98_court, 0x1E00u, 0x26D5u);
            words98(&c, rc_w98_court2, 0x1E00u, 0x1A07u);
        } else if (set == (int)PDOS_P98W_PALACE) {
            words98(&c, rc_w98_palace, 0x1E00u, 0x00D7u);
        } else if (set == (int)PDOS_P98W_QUIZ) {
            words98(&c, rc_w98_quiz, 0x1E00u, 0x00F8u);
        } else if (set == (int)PDOS_P98W_SPACE) {
            words98(&c, rc_w98_space, 0x1E00u, 0x0F8Eu);
        }
        for (i = 0u; i < 4u; i++) {
            done[set][i] = (uint8_t)ui_get(&c, AT_W98[i]);
        }
        if (set == (int)PDOS_P98W_DISC2) {
            done[set][W98_TEXT] = 11u;                  /* port choice: DISCOVR2's text in 11 (black) */
        }
        done[set][4] = 1u;
    }
    memcpy(w, done[set], 4u);
    return 1;
}

uint8_t pdos_menubox_p98_word(int set, int w)
{
    uint8_t t[4];
    return w >= 0 && w <= 3 && p98_words(set, t) ? (uint8_t)(PDOS_P98_MAP_DAC + t[w]) : 0u;
}

static void set_words98(DosCpu *c, int set)
{
    uint8_t t[4];
    unsigned i;
    if (!p98_words(set, t)) {
        memset(t, 0, sizeof t);
    }
    for (i = 0u; i < 4u; i++) {
        ui_set(c, AT_W98[i], PDOS_P98_MAP_DAC + t[i]);
    }
    ui_set(c, AT_98.hdr, PDOS_P98_MAP_DAC);             /* [7646], never written: 0 */
    ui_set(c, 0x1B0Eu, 0);                              /* no pointer to take off */
    ui_set(c, 0xC702u, 0);
    ui_set(c, AT_98.text_box, 0);
}

static int16_t half_down(int32_t v)
{
    return (int16_t)(v >= 0 ? v / 2 : -((1 - v) / 2));
}

static int16_t half_up(int32_t v)
{
    return (int16_t)-half_down(-v);
}

/* 2243:0914 at PC-98 pixels */
void pdos_p98_box(PdosPort *p, int set, int32_t x, int32_t y, int32_t w, int32_t h)
{
    DosCpu c;
    UiRun q;
    PdosMenuBox b;
    const int a[5] = {(int)x, (int)y, (int)w, (int)h, pdos_menubox_p98_word(set, W98_BOX)};
    memset(&b, 0, sizeof b);
    b.p98 = 1u;
    ui_cpu(&c, &q, NULL, p, &b);
    set_words98(&c, set);
    push_words(&c, 5, a);
    (void)ui_go(&c, 0x1243u, 0x0914u);
}

/* ---- extension D7g: the header variant (R:1D05:0613..0758; pdos_ui.h) ---- */
#define MB_HDR_MIN_H 0x3D                            /* R:1D05:066F: the header box's height clamp 3Dh..3E7h */
#define MB_HDR_MAX_H 0x3E7
#define MB_HDR_ICONS 3                               /* headers 0..2: DGROUP:2FB4 and the icons DF62[n] */
static const uint8_t *const *g_hdr_caps;             /* the tests' texts, NULL: the registry's */
static const uint8_t *g_hdr_suffix;

void pdos_menubox_set_header_texts(const uint8_t *const *caps, const uint8_t *suffix)
{
    g_hdr_caps = caps;
    g_hdr_suffix = suffix;
}

/* s (len bytes) appended to out at *o, cut at cap - 1 */
static void hdr_cat(uint8_t *out, size_t cap, size_t *o, const uint8_t *s, uint32_t len)
{
    uint32_t k;
    for (k = 0u; k < len && s[k] != 0u && *o + 1u < cap; k++) {
        out[(*o)++] = s[k];
    }
    out[*o] = 0u;
}

int pdos_menubox_header_title(int n, uint8_t *out, size_t cap)
{
    const uint8_t *s;
    uint32_t len = 0u;
    size_t o = 0u;
    if (out == NULL || cap == 0u) {
        return -1;
    }
    out[0] = 0u;
    if (n < 0 || n >= PDOS_MENUBOX_HEADERS) {
        return -1;
    }
    if (g_hdr_caps != NULL) {
        s = g_hdr_caps[n];
        len = s != NULL ? (uint32_t)strlen((const char *)s) : 0u;
    } else {
        s = pdos_assets_status() == PDOS_OK ? pdos_table_str(PDOS_T_REPORT_CAPTIONS, (uint32_t)n, &len) : NULL;
    }
    if (s == NULL) {
        return -1;                                   /* PDOS_DIAG_TABLE noted: no title */
    }
    hdr_cat(out, cap, &o, s, len);                   /* R:1D05:0613..0621: strcpy([bp-50h], [2FA6 + 2n]) */
    if (n < MB_HDR_ICONS) {                          /* R:1D05:0629..063D: n <= 2, strcat(" report:") */
        if (g_hdr_caps != NULL) {
            s = g_hdr_suffix;
            len = s != NULL ? (uint32_t)strlen((const char *)s) : 0u;
        } else {
            s = pdos_table_str(PDOS_T_REPORT_SUFFIX, 0u, &len);
        }
        if (s != NULL) {
            hdr_cat(out, cap, &o, s, len);
        }
    }
    return (int)o;
}

int pdos_menubox_has_header(const PdosMenuBox *b)
{
    return b != NULL && b->header >= 1u && b->header <= PDOS_MENUBOX_HEADERS && b->framed;
}

void pdos_menubox_extent(const PdosMenuBox *b, int16_t *l, int16_t *t, int16_t *r, int16_t *bt)
{
    int16_t bb = (int16_t)(b->bottom + 3);
    if (b->p98) {
        /* OPT-GFX-PC98-05: the outline's right column and bottom row are right98 + 2, bottom98 + 2 (2243:09B8) */
        int32_t l98 = b->x98;
        int32_t t98 = b->y98;
        int32_t b98 = b->bottom98 + 3;
        if (pdos_menubox_has_header(b)) {
            int32_t fh = pdos_clamp16((int16_t)(b->bottom98 - b->y98 + 8), MB_HDR_MIN_H, MB_HDR_MAX_H);
            l98 = b->x98 - PDOS_MENUBOX_HDR_DX;
            t98 = b->y98 - 2 * PDOS_MENUBOX_HDR_DY;
            /* only y - 16 doubled: the frame's bottom row y98 - 16 + fh + 2 is bottom98 - 6 or lower, under the last
               line's glyphs (their rows end by y98 + 5 + n h98 - 3, FontLineHeight's extra row doubled) */
            b98 = t98 + fh + 3;
        }
        *l = half_down(l98);
        *t = half_down(t98);
        *r = half_up(b->right98 + 3);
        *bt = half_up(b98);
        return;
    }
    *l = b->x;
    *t = b->y;
    *r = (int16_t)(b->right + 3);
    if (pdos_menubox_has_header(b)) {
        int16_t fh = pdos_clamp16((int16_t)(b->bottom - b->y + 8), MB_HDR_MIN_H, MB_HDR_MAX_H);
        *l = (int16_t)(b->x - PDOS_MENUBOX_HDR_DX);
        *t = (int16_t)(b->y - PDOS_MENUBOX_HDR_DY);
        if (*t + fh + 3 > bb) {
            bb = (int16_t)(*t + fh + 3);             /* the outline's bottom row is y - 8 + fh + 2 (R:1D05:09FD) */
        }
    }
    *bt = bb;
}

/* ---- end of extension D7g ---- */

static const uint8_t *g_help_text;                   /* the tests' text, NULL: the registry's */

static int help_text(uint8_t t[32])
{
    uint32_t len = g_help_text != NULL ? (uint32_t)strlen((const char *)g_help_text) : 0u;
    const uint8_t *s = g_help_text != NULL ? g_help_text
                       : (pdos_assets_status() == PDOS_OK ? pdos_table_str(PDOS_T_HELP_AVAILABLE, 0u, &len) : NULL);
    if (s == NULL) {
        return 0;                                    /* PDOS_DIAG_TABLE noted: no help line */
    }
    if (len > 31u) {
        len = 31u;
    }
    memcpy(t, s, len);
    t[len] = 0u;
    return 1;
}

/* ---- the menu box model (pdos_ui.h) --------------------------------------------------------------------------- */
/* the lines into the machine, a line feed before and behind each; the table of their starts */
static void put_lines(DosCpu *c, UiRun *q, const uint8_t *const *lines, int n, int table)
{
    uint16_t o = 0u;
    int i;
    *ui_mem(c, UI_TEXT - 1u) = (uint8_t)'\n';
    q->count = n;
    for (i = 0; i < n; i++) {
        size_t k = strlen((const char *)lines[i]);
        size_t room = UI_TEXT_MAX - o > 2u ? UI_TEXT_MAX - o - 2u : 0u;
        if (table) {
            if (i == UI_TABLE_LINES) {
                q->line32 = o;
            } else {
                ui_set(c, (uint16_t)(q->at->table + 2 * i), o);
            }
        }
        k = k < room ? k : room;
        memcpy(ui_mem(c, (uint16_t)(UI_TEXT + o)), lines[i], k);
        o = (uint16_t)(o + k);
        if (o < UI_TEXT_MAX) {
            *ui_mem(c, (uint16_t)(UI_TEXT + o++)) = (uint8_t)'\n';
        }
    }
    *ui_mem(c, (uint16_t)(UI_TEXT + o)) = 0u;
    if (table) {
        if (n == UI_TABLE_LINES) {
            q->line32 = o;
        } else {
            ui_set(c, (uint16_t)(q->at->table + 2 * n), o);
        }
    }
    q->len = o;
}

/* the words of a box before its routine runs: the header (with its title in t), the help line, the items' bits */
static void put_box(DosCpu *c, UiRun *q, const PdosMenuBox *b, uint8_t t[PDOS_MENUBOX_TITLE], int help)
{
    const UiAt *at = q->at;
    int n = b->header >= 1u && b->header <= PDOS_MENUBOX_HEADERS ? b->header - 1 : -1;
    q->title = n >= 0 && pdos_menubox_header_title(n, t, PDOS_MENUBOX_TITLE) >= 0 ? t : NULL;
    ui_set(c, at->header, n);
    ui_set(c, at->help, help);
    ui_set(c, at->disabled, (int)(b->disabled & 0xFFFFu));
    ui_set(c, at->marks, (int)(b->marks & 0xFFFFu));
    ui_set(c, at->draw, 1);
    ui_set(c, at->ok, 0);
    ui_set(c, at->ok2, 0);
    if (b->p98) {
        set_words98(c, (int)b->p98);
        *ui_mem(c, UI_TITLE) = 0u;
        if (q->title != NULL) {
            memcpy(ui_mem(c, UI_TITLE), t, strlen((const char *)t) + 1u);
        }
        if (n >= 0) {
            ui_set(c, (uint16_t)(at->titles + 2 * n), UI_TITLE);
            if (n < MB_HDR_ICONS) {
                *ui_mem(c, (uint16_t)(at->titles + 2u * PDOS_MENUBOX_HEADERS)) = 0u;     /* the suffix: in the title */
            }
        }
    } else if (n >= 0 && n < MB_HDR_ICONS) {
        ui_set(c, (uint16_t)(0xDF62u + 2 * n), (int)UI_ICON + n);
    }
}

static void layout_out(DosCpu *c, const UiRun *q, PdosMenuBox *b)
{
    int i;
    b->nlines = (int16_t)ui_get(c, q->at->nlines);
    b->first_item = (int16_t)ui_get(c, q->at->first);
    b->nitems = (int16_t)ui_get(c, q->at->nitems);
    memcpy(b->key, ui_mem(c, q->at->keys), sizeof b->key);
    for (i = 0; i < PDOS_MENUBOX_KEYS; i++) {           /* a line of one character has no key, not its line feed */
        b->key[i] = b->key[i] == (uint8_t)'\n' ? 0u : b->key[i];
    }
}

int pdos_menubox_layout(PdosMenuBox *b, const PdosMach *m, const PdosPort *p, const uint8_t *const *lines,
                        int n, int16_t x, int16_t y)
{
    DosCpu c;
    UiRun q;
    PdosPort at = *p;
    PdosMenuBox in = *b;
    uint8_t t[PDOS_MENUBOX_TITLE];
    uint8_t w98[4];
    uint16_t outer;
    int a[4];
    memset(b, 0, sizeof *b);
    b->h8 = in.h8;
    b->disabled = in.disabled;
    b->marks = in.marks;
    b->help = in.help;
    b->header = in.header;
    b->p98_modern = in.p98_modern;
    b->x = x;
    b->y = y;
    b->sel = -1;
    b->first_item = -1;
    b->font = (uint8_t)p->font;
    memset(b->key, PDOS_MENUBOX_NOKEY, sizeof b->key);
    ui_cpu(&c, &q, NULL, &at, b);
    q.from = m;
    ui_set(&c, q.at->vga, (int)m->vga);
    put_lines(&c, &q, lines, n, 0);
    put_box(&c, &q, b, t, b->help);
    if (q.title == NULL) {
        ui_set(&c, q.at->header, -1);
    }
    ui_set(&c, q.at->h8, b->h8 ? 0 : -1);
    ui_set(&c, q.at->start, -1);
    ui_set(&c, 0x1A3Cu, 0);
    a[0] = (int)UI_TEXT;
    a[1] = x;
    a[2] = y;
    a[3] = 0;
    push_words(&c, 4, a);
    if (ui_go(&c, 0x1D05u, 0x0031u) != DOSC_WAIT) {
        return 0;
    }
    outer = (uint16_t)dosc_r16(&c, c.ss, c.bp);
    b->bar = (uint8_t)dosc_r16(&c, c.ss, (uint16_t)(outer - 0x0Cu));
    b->bar2 = (int16_t)dosc_r16(&c, c.ss, (uint16_t)(outer - 0x0Eu));
    b->hdr = (uint8_t)ui_get(&c, q.at->hdr);
    b->h = (int16_t)ui_get(&c, q.at->h);
    b->w = (int16_t)ui_get(&c, q.at->w);
    b->right = (int16_t)ui_get(&c, q.at->right);
    b->bottom = (int16_t)dosc_r16(&c, c.ss, (uint16_t)(c.bp - 0x52u));
    layout_out(&c, &q, b);
    b->framed = (uint8_t)((y & 1) == 0);
    if (b->framed && q.title != NULL) {
        b->title_w = (int16_t)dosc_r16(&c, c.ss, (uint16_t)(c.bp - 0x58u));
    }
    if (p->k != 2u || p->s == NULL || p->s->k != 2u || b->h <= 0 || !p98_words((int)in.p98, w98)) {
        return b->nitems;
    }
    /* OPT-GFX-PC98-05: 2243:0048, 03A2 in PC-98 pixels */
    b->p98 = in.p98;
    b->x98 = (int16_t)(2 * x);
    b->y98 = (int16_t)(2 * y);
    ui_cpu(&c, &q, NULL, &at, b);
    put_lines(&c, &q, lines, n, 0);
    q.count = 0;
    put_box(&c, &q, b, t, b->help);
    if (q.title == NULL) {
        ui_set(&c, q.at->header, -1);
    }
    ui_set(&c, q.at->h8, -1);
    ui_set(&c, q.at->start, -1);
    a[1] = b->x98;
    a[2] = b->y98;
    push_words(&c, 4, a);
    if (ui_go(&c, 0x1243u, 0x0048u) != DOSC_WAIT) {
        b->p98 = 0u;
        return b->nitems;
    }
    b->h98 = (int16_t)ui_get(&c, q.at->h);
    b->h = (int16_t)((b->h98 + 1) / 2);
    b->w98 = (int16_t)ui_get(&c, q.at->w);
    b->right98 = (int16_t)ui_get(&c, q.at->right);
    b->bottom98 = (int16_t)dosc_r16(&c, c.ss, (uint16_t)(c.bp - 0x52u));
    layout_out(&c, &q, b);
    b->framed = (uint8_t)((b->y98 & 2) == 0);
    b->title_w = 0;
    if (b->framed && q.title != NULL) {
        b->title_w = (int16_t)((int16_t)dosc_r16(&c, c.ss, (uint16_t)(c.bp - 0x58u)) / 2);
    }
    b->right = half_up(b->right98);
    b->bottom = half_up(b->bottom98);
    return b->nitems;
}

/* the frame of the drawing routine as its measuring part leaves it */
static void draw_frame(DosCpu *c, const PdosMenuBox *b, uint16_t locals)
{
    const int a[4] = {(int)UI_TEXT, b->p98 ? b->x98 : b->x, b->p98 ? b->y98 : b->y, -1};
    push_words(c, 4, a);
    dosc_push(c, DOSC_END_CS);
    dosc_push(c, DOSC_END_IP);
    dosc_push(c, 0u);
    c->bp = c->sp;
    c->sp = (uint16_t)(c->sp - locals);
    dosc_push(c, 0u);
    dosc_push(c, 0u);
    dosc_w16(c, c->ss, (uint16_t)(c->bp - 0x52u), (uint16_t)(b->p98 ? b->bottom98 : b->bottom));
}

static void draw_words(DosCpu *c, const UiRun *q, const PdosMenuBox *b)
{
    ui_set(c, q->at->nlines, b->nlines);
    ui_set(c, q->at->h, b->p98 ? b->h98 : b->h);
    ui_set(c, q->at->right, b->p98 ? b->right98 : b->right);
    if (!b->p98) {
        ui_set(c, q->at->hdr, b->hdr);
    }
}

void pdos_menubox_draw(PdosMach *m, PdosPort *p, const PdosMenuBox *b, const uint8_t *const *lines)
{
    DosCpu c;
    UiRun q;
    uint8_t t[PDOS_MENUBOX_TITLE];
    uint8_t ht[32];
    int help = b->help && help_text(ht);
    ui_cpu(&c, &q, m, p, b);
    q.lines = lines;
    q.draw = 1;
    put_lines(&c, &q, lines, b->nlines > 0 ? b->nlines : 0, 1);
    put_box(&c, &q, b, t, help);
    if (help) {
        memcpy(ui_mem(&c, q.at->helpline), ht, strlen((const char *)ht) + 1u);
    }
    draw_words(&c, &q, b);
    draw_frame(&c, b, b->p98 ? 0x72u : 0x5Cu);
    /* entered behind the measuring: draw_frame has put the return address where dosc_enter would */
    c.cs = b->p98 ? 0x1243u : 0x1D05u;
    c.ip = b->p98 ? 0x0576u : 0x05E4u;
    if ((b->p98 ? rc_ui98(&c) : rc_ui(&c)) != DOSC_LOST) {
        port_out(&c, p);
    }
}

/* ---- extension D7f: the help line (R:1D05:075B..0796) ---- */
void pdos_menubox_set_help_text(const uint8_t *text)
{
    g_help_text = text;
}

/* the same routine for a box without frame and lines */
void pdos_menubox_help_line(PdosPort *p, const PdosMenuBox *b)
{
    PdosMenuBox only;
    memset(&only, 0, sizeof only);
    only.y = 1;
    only.help = 1u;
    only.right = b->right;
    only.bottom = b->bottom;
    only.h = 8;
    pdos_menubox_draw(NULL, p, &only, NULL);
}
/* ---- end of extension D7f ---- */

/* the frame of R:1D05:0031 (the PC-98's 2243:0048) in the middle of its loop: item `sel` lit, `item` chosen */
static void loop_cpu(DosCpu *c, UiRun *q, PdosMach *m, PdosPort *p, const PdosMenuBox *b, int sel, int item)
{
    const int a[4] = {(int)UI_TEXT, b->p98 ? b->x98 : b->x, b->p98 ? b->y98 : b->y, 0};
    ui_cpu(c, q, m, p, b);
    draw_words(c, q, b);
    ui_set(c, q->at->w, b->p98 ? b->w98 : b->w);
    ui_set(c, q->at->first, b->first_item);
    ui_set(c, q->at->nitems, b->nitems);
    ui_set(c, q->at->ok, b->ok_form);
    ui_set(c, q->at->ok2, 0);
    ui_set(c, q->at->disabled, (int)(b->disabled & 0xFFFFu));
    if (b->p98) {
        set_words98(c, (int)b->p98);
    }
    push_words(c, 4, a);
    dosc_push(c, DOSC_END_CS);
    dosc_push(c, DOSC_END_IP);
    dosc_push(c, 0u);
    c->bp = c->sp;
    c->sp = (uint16_t)(c->sp - 0x14u);
    dosc_w16(c, c->ss, (uint16_t)(c->bp - 2u), (uint16_t)sel);
    dosc_w16(c, c->ss, (uint16_t)(c->bp - 4u), (uint16_t)item);
    if (!b->p98) {
        dosc_w16(c, c->ss, (uint16_t)(c->bp - 0x0Cu), b->bar);
        dosc_w16(c, c->ss, (uint16_t)(c->bp - 0x0Eu), (uint16_t)b->bar2);
        dosc_w16(c, c->ss, (uint16_t)(c->bp - 0x10u), (uint16_t)b->h);
    }
}

static int loop_go(DosCpu *c, const PdosMenuBox *b, uint16_t dos, uint16_t p98)
{
    c->cs = b->p98 ? 0x1243u : 0x1D05u;
    c->ip = b->p98 ? p98 : dos;
    return b->p98 ? rc_ui98(c) : rc_ui(c);
}

void pdos_menubox_select(PdosPort *p, PdosMenuBox *b, int item)
{
    DosCpu c;
    UiRun q;
    if (item == b->sel) {
        return;
    }
    loop_cpu(&c, &q, NULL, p, b, b->sel >= 0 ? b->sel : -1, item >= 0 ? item : -1);
    (void)loop_go(&c, b, 0x0238u, 0x01B3u);
    b->sel = (int8_t)item;
}

void pdos_menubox_confirm(PdosMach *m, PdosPort *p, const PdosMenuBox *b, int item, int help)
{
    DosCpu c;
    UiRun q;
    if (item < 0) {
        return;
    }
    loop_cpu(&c, &q, m, p, b, item, item);
    ui_set(&c, q.at->flash, help);
    (void)loop_go(&c, b, 0x0340u, 0x0251u);
}

int pdos_menubox_row(const PdosMenuBox *b, int16_t mx, int16_t my, int *disabled)
{
    DosCpu c;
    UiRun q;
    int item = -1;
    if (disabled != NULL) {
        *disabled = 0;
    }
    if (b->h <= 0) {
        return -1;
    }
    loop_cpu(&c, &q, NULL, NULL, b, -1, -1);
    ui_set(&c, q.at->mx, b->p98 ? 2 * mx + 1 : mx);         /* the PC-98's: the point at its DOS pixel's centre */
    ui_set(&c, q.at->my, b->p98 ? 2 * my + 1 : my);
    ui_set(&c, q.at->button, 1);
    if (loop_go(&c, b, 0x018Au, 0x0105u) == DOSC_WAIT) {
        item = (int16_t)dosc_r16(&c, c.ss, (uint16_t)(c.bp - 4u));
    }
    if (item >= 0 && disabled != NULL && item < 16) {
        *disabled = q.hit;
    }
    return item;
}

int pdos_menubox_hotkey(const PdosMenuBox *b, int from, int key)
{
    DosCpu c;
    UiRun q;
    PdosMenuBox dos = *b;
    from = from < -1 ? -1 : from;
    if (from >= PDOS_MENUBOX_KEYS) {
        return -1;
    }
    dos.p98 = 0u;                                       /* one search for both */
    loop_cpu(&c, &q, NULL, NULL, &dos, from, from);
    memcpy(ui_mem(&c, q.at->keys), b->key, sizeof b->key);
    dosc_w16(&c, c.ss, (uint16_t)(c.bp - 6u), (uint16_t)key);
    (void)loop_go(&c, &dos, 0x03FDu, 0u);
    return q.hit ? (int16_t)dosc_r16(&c, c.ss, (uint16_t)(c.bp - 4u)) : -1;
}

void pdos_page2_art(PdosMach *m, const uint8_t *px)
{
    int32_t r;
    for (r = PDOS_PAGE2_ART_Y; r < PDOS_PAGE2_ART_Y + PDOS_PAGE2_ART_H; r++) {
        memcpy(m->page[2].px + (size_t)r * PDOS_SCR_W + PDOS_PAGE2_ART_X,
               px + (size_t)r * PDOS_SCR_W + PDOS_PAGE2_ART_X, PDOS_PAGE2_ART_W);
    }
    pdos_surf_dirty(&m->page[2], 0, 0, PDOS_SCR_W, PDOS_SCR_H);
}

int pdos_page2_from_store(PdosMach *m)
{
    const PdosPic *pic;
    if (pdos_assets_status() != PDOS_OK) {
        return 0;
    }
    pic = pdos_pic(PDOS_F_SP299_PIC);
    if (pic == NULL || pic->px == NULL || pic->w != PDOS_SCR_W || pic->h != PDOS_SCR_H) {
        return 0;
    }
    if (m->vga == 0u) {
        /* OPT-GFX-EGA-03: as R:01A8:054E..0576 leave it on EGA, SP299's rows through its E0 table (E#19); the
         * machine's table is kept, so this preload changes no later row or sprite */
        PdosEgaTable keep = m->ega_table;
        int32_t r;
        pdos_ega_chunks(m, pic);
        for (r = PDOS_PAGE2_ART_Y; r < PDOS_PAGE2_ART_Y + PDOS_PAGE2_ART_H; r++) {
            pdos_write_row(&m->page[2], PDOS_PAGE2_ART_X, (int16_t)r, pic->px + (size_t)r * PDOS_SCR_W +
                           PDOS_PAGE2_ART_X, PDOS_PAGE2_ART_W);
        }
        m->ega_table = keep;
        return 1;
    }
    pdos_page2_art(m, pic->px);
    return 1;
}
