/*
 * pdos_glyph.glue.c - the DOS text engine and the root's text helpers on civ64's surfaces (pdos_glyph.h; extension D4a).
 * This is civ64's own part: the fonts, the pixels, the EGA's rules, the PC-98's half positions.  The engine G#21 and the
 * helpers of R:0182 and R:1F4D are recompiled from the builder's own MGRAPHIC.EXE and CIV.EXE (recomp/editions16.py;
 * pdos_glyph.spec.py names the routines).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_assets.h"
#include "pdos_glyph.h"
#include "../../recomp/editions/pdos_rc.h"

#ifdef CIV_NO_EDITION
/* without the DOS edition nothing of its profile is ever drawn: the routines end at once */
static int rc_engine(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_text(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static const uint8_t rc_token_names[31] = {0};
static const uint8_t rc_token_table[10] = {0};
#endif
/*@RECOMP*/
static const PdosFontSet *g_fs;       /* NULL: the store's fonts */

void pdos_glyph_fonts(const PdosFontSet *s)
{
    g_fs = s;
}

static const PdosFont *fnt(int n)
{
    return g_fs != NULL ? pdos_fontset_font(g_fs, n) : pdos_font(n);
}

int16_t pdos_char_width(int font, int ch)
{
    return g_fs != NULL ? pdos_fontset_advance(g_fs, font, ch) : pdos_font_advance(font, ch);
}

int16_t pdos_line_height(int font)
{
    return (int16_t)(g_fs != NULL ? pdos_fontset_line_height(g_fs, font) : pdos_font_line_height(font));
}

/* ---- G#21 through G#43 G:0000:11F0 ---------------------------------------------------------------- */
/* the engine's segment: its state (060Ch..), the font, the port, the string, which it cuts at the right edge */
#define GLY_FONTS 0x0630u               /* the count, then the fonts' offsets from here */
#define GLY_FONT 0x1000u                /* the one font of a run: its bitmap */
#define GLY_FONT_MAX 0x5E00u
#define GLY_STACK 0x7F00u
#define GLY_PORT 0x7F80u
#define GLY_TEXT 0x8000u
#define GLY_TEXT_MAX 0x7FF0u
#define GLY_X 0x0616u                   /* the character's x, with the origin */
#define GLY_Y 0x0618u
#define GLY_STYLE 0x060Eu
#define GLY_ROW 320u                    /* the driver's row */

typedef struct TextRun {
    PdosPort *p;
    int32_t ox;
    int32_t y;
    int op;
    int ega;
    PresentRect bb;
} TextRun;

static int engine_hook(DosCpu *c, int kind, uint32_t v)
{
    TextRun *q = (TextRun *)c->ctx;
    (void)v;
    if (kind == DOSC_PLOT) {
        int fg = c->port != 0xAAu || c->cf != 0u;       /* opaque text: the glyph's bit is still in the carry */
        uint32_t x = dosc_r16(c, PDOS_RC_GLY, GLY_X);
        uint32_t at = (v - x) & 0xFFFFu;
        if (q->ega && !fg && (q->p->style & 0xFFu) == 0u) {
            return 0;
        }
        pdos_put(q->p, (int32_t)(int16_t)(uint16_t)(x - (uint32_t)q->ox) + (int32_t)(at % GLY_ROW),
                 q->y + (int32_t)(at / GLY_ROW), (uint8_t)c->data, c->port == 0xAAu && !q->ega ? PDOS_OP_STORE : q->op,
                 &q->bb);
        return 0;
    }
    if (kind == DOSC_PROBE) {                           /* before the first character: the clip is done */
        q->y = (int16_t)dosc_r16(c, PDOS_RC_GLY, GLY_Y);
        c->di = 0u;                                     /* the address counts from the first row, whatever its number */
        if (q->ega) {                                   /* OPT-GFX-EGA-03, EGA-DRIVER 4.5: every character covers its
                                                           spacing, any style but 0 is opaque: engine_hook chooses */
            dosc_w8(c, PDOS_RC_GLY, GLY_STYLE, 1u);
        }
        return 0;
    }
    return DOSC_WAIT;
}

/* the font's header, widths and bitmap as the driver has them, from the set the PdosFont lies in */
static void engine_font(DosCpu *c, const PdosFont *f, int n)
{
    const PdosFontSet *set = (const PdosFontSet *)(const void *)((const char *)(f - n) - offsetof(PdosFontSet, font));
    uint8_t *m = c->mem + dosc_lin(PDOS_RC_GLY, GLY_FONT);
    uint32_t want = f->stride * ((uint32_t)f->height + f->extra) + 1u;      /* a row's word may borrow the next byte */
    uint32_t have = set->size > f->bitmap ? set->size - f->bitmap : 0u;
    want = want < GLY_FONT_MAX ? want : GLY_FONT_MAX;
    have = have < want ? have : want;
    memcpy(m, set->data + f->bitmap, have);
    memset(m + have, 0, want - have);
    memcpy(m - 8, set->data + f->bitmap - 8u, 8u);
    if (f->widths != NULL) {
        memcpy(m - 8 - f->k, f->widths, f->k);
    }
    dosc_w16(c, PDOS_RC_GLY, GLY_FONTS, 1u);
    dosc_w16(c, PDOS_RC_GLY, GLY_FONTS + 2u, GLY_FONT - GLY_FONTS);
}

int16_t pdos_draw_text(PdosPort *p, int16_t x, int16_t y, const uint8_t *s)
{
    DosCpu c;
    TextRun q;
    size_t len;
    const PdosFont *f = NULL;
    q.p = p;
    q.ox = p->k == 2u ? 0 : p->ox;                      /* a k = 2 port has no DOS origin */
    if (s != NULL && s[0] != 0u && p->font >= 1u) {
        f = fnt((int)p->font);
    }
    if (f == NULL) {
        return (int16_t)(x - q.ox);
    }
    memset(&q.bb, 0, sizeof q.bb);
    q.y = 0;
    q.op = pdos_colour_op(p->colour);
    q.ega = pdos_surf_ega(p->s) != NULL;
    pdos_rc_cpu(&c, NULL, engine_hook, &q);
    dosc_w16(&c, PDOS_RC_MG, 0x1988u, PDOS_RC_GLY);
    engine_font(&c, f, (int)p->font);
    len = strlen((const char *)s);
    len = len < GLY_TEXT_MAX ? len : GLY_TEXT_MAX;
    memcpy(c.mem + dosc_lin(PDOS_RC_GLY, GLY_TEXT), s, len);
    dosc_w16(&c, PDOS_RC_GLY, (uint16_t)(GLY_TEXT + len), 0u);
    c.ds = c.ss = PDOS_RC_GLY;
    c.sp = GLY_STACK;
    dosc_w16(&c, c.ss, GLY_PORT, 0u);
    dosc_w16(&c, c.ss, GLY_PORT + 2u, (uint16_t)q.ox);
    dosc_w16(&c, c.ss, GLY_PORT + 4u, 0u);              /* the rows' origin is pdos_put's affair */
    dosc_w16(&c, c.ss, GLY_PORT + 6u, (uint16_t)p->maxx);
    dosc_w16(&c, c.ss, GLY_PORT + 8u, (uint16_t)p->maxy);
    dosc_w16(&c, c.ss, GLY_PORT + 10u, p->style);
    dosc_w16(&c, c.ss, GLY_PORT + 12u, p->colour);
    dosc_w16(&c, c.ss, GLY_PORT + 14u, p->bg);
    dosc_w16(&c, c.ss, GLY_PORT + 16u, 1u);
    c.bp = GLY_PORT;
    c.bx = GLY_TEXT;
    c.cx = (uint16_t)x;
    c.dx = (uint16_t)y;
    dosc_enter(&c, PDOS_RC_MG, 0x11F0u, 1);
    if (rc_engine(&c) != DOSC_DONE) {
        return (int16_t)(x - q.ox);
    }
    p->colour = (uint16_t)dosc_r16(&c, c.ss, GLY_PORT + 12u);
    if (!present_rect_empty(&q.bb)) {
        pdos_surf_dirty(p->s, q.bb.l, q.bb.t, q.bb.r, q.bb.b);
    }
    return (int16_t)c.ax;
}

/* ---- the helpers' runs ------------------------------------------------------------------------------ */
#define TXT_PORT_PTR 0x00AAu            /* DGROUP: the current port */
#define TXT_WIDE 0x6B8Cu                /* the double-width flag */
#define TXT_PORT 0x0200u
#define TXT_GIVEN 0x0100u               /* stands for the caller's string, which no helper reads */
#define TXT_VALUE 0x0110u               /* + t: stands for the value of token t */
#define TXT_STACK 0x6000u
#define TXT_TAIL 0x7000u                /* R:1F4D:0471's copy of the text behind a token */
#define TXT_BUF 0xBA06u                 /* DGROUP: the text buffer */
#define TXT_MAX 0x4000u
#define TXT_NAMES 0x3018u
#define TXT_TABLE 0x30AEu               /* five names, then five values */
#define TXT_NEWLINE 0x2FEEu

typedef struct HelpRun {
    PdosPort *p;
    const uint8_t *s;
    size_t cap;
    size_t len;                         /* the buffer's length, kept while nothing has written its end */
    uint32_t guard;
    const char *const *values;
    uint16_t name;                      /* the token looked for */
    uint16_t local;                     /* the routine's own copy of the tail */
    int prepare;
} HelpRun;

static char *txt(DosCpu *c, uint16_t off)
{
    return (char *)c->mem + dosc_lin(PDOS_RC_TXT, off);
}

static int help_hook(DosCpu *c, int kind, uint32_t v)
{
    HelpRun *q = (HelpRun *)c->ctx;
    uint16_t a = dosc_arg(c, DOSC_FAR, 0u);
    uint16_t b = dosc_arg(c, DOSC_FAR, 1u);
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;
    }
    switch (v) {
    case 0x00000802u: {                                 /* G#21(port, x, y, text) */
        uint16_t s = dosc_arg(c, DOSC_FAR, 3u);
        q->p->style = (uint16_t)dosc_r16(c, c->ds, TXT_PORT + 10u);
        q->p->colour = (uint16_t)dosc_r16(c, c->ds, TXT_PORT + 12u);
        c->ax = (uint16_t)pdos_draw_text(q->p, (int16_t)b, (int16_t)dosc_arg(c, DOSC_FAR, 2u),
                                         s == TXT_GIVEN ? q->s : (const uint8_t *)txt(c, s));
        dosc_w16(c, c->ds, TXT_PORT + 12u, q->p->colour);
        break;
    }
    case 0x0000078Bu:                                   /* G#4(font, character) */
        c->ax = (uint16_t)pdos_char_width((int)a, (int)(b & 0xFFu));
        break;
    case 0x000007C3u:                                   /* G#12(font) */
        c->ax = (uint16_t)pdos_line_height((int)a);
        break;
    case 0x20451E94u:                                   /* strlen */
        if (a == TXT_BUF) {
            if (*txt(c, (uint16_t)(TXT_BUF + q->len)) != 0 ||
                (q->len != 0u && *txt(c, (uint16_t)(TXT_BUF + q->len - 1u)) == 0)) {
                q->len = strlen(txt(c, TXT_BUF));
            }
            c->ax = (uint16_t)q->len;
            if (!q->prepare && ++q->guard > (1u << 20)) {     /* a font of height 0 would go on for ever */
                pdos_diag_note(PDOS_DIAG_LOOP_CAP);
                c->ax = 0u;
            }
        } else {
            c->ax = (uint16_t)strlen(txt(c, a));
        }
        break;
    case 0x20451E22u: {                                 /* strcat(to, from) */
        size_t n = strlen(txt(c, a));
        const char *from = txt(c, b);
        size_t k;
        if (b == TXT_NEWLINE) {
            from = "\n";
        } else if (b >= TXT_VALUE && b < TXT_VALUE + PDOS_TOKENS) {
            from = q->values != NULL && q->values[b - TXT_VALUE] != NULL ? q->values[b - TXT_VALUE] : "";
        } else if (b >= q->local) {
            from = txt(c, (uint16_t)(TXT_TAIL + (b - q->local)));
        }
        k = strlen(from);
        if (n + k < q->cap) {
            memmove(txt(c, a) + n, from, k + 1u);
        }
        c->ax = a;
        break;
    }
    case 0x20451E62u:                                   /* strcpy(the local copy, the text from a token on) */
        q->local = a;
        memcpy(txt(c, TXT_TAIL), txt(c, b), strlen(txt(c, b)) + 1u);
        c->ax = a;
        break;
    case 0x204529ACu: {                                 /* strstr(text, name) */
        const char *at = strstr(txt(c, a), txt(c, b));
        if (q->name != b) {
            q->name = b;
            q->guard = 0u;
        }
        c->ax = 0u;
        if (at != NULL && q->guard++ < 256u) {
            unsigned t = 0u;
            const char *val;
            while (t + 1u < PDOS_TOKENS && dosc_r16(c, c->ds, (uint16_t)(TXT_TABLE + 2u * t)) != b) {
                t++;
            }
            val = q->values != NULL && q->values[t] != NULL ? q->values[t] : "";
            if (strlen(txt(c, a)) - strlen(txt(c, b)) + strlen(val) + 1u <= q->cap) {      /* the caller's buffer is finite */
                c->ax = (uint16_t)(a + (uint16_t)(at - txt(c, a)));
            }
        }
        break;
    }
    default:
        return DOSC_WAIT;
    }
    dosc_ret(c, DOSC_FAR, 0u);
    return 0;
}

static void help_cpu(DosCpu *c, HelpRun *q, PdosPort *p)
{
    memset(q, 0, sizeof *q);
    q->p = p;
    q->cap = TXT_MAX;
    pdos_rc_cpu(c, NULL, help_hook, q);
    c->ds = c->es = c->ss = PDOS_RC_TXT;
    c->sp = TXT_STACK;
    dosc_w16(c, c->ds, TXT_PORT_PTR, TXT_PORT);
    dosc_w16(c, c->ds, TXT_WIDE, 0u);
    dosc_w16(c, c->ds, TXT_PORT + 10u, p != NULL ? p->style : 0u);
    dosc_w16(c, c->ds, TXT_PORT + 12u, p != NULL ? p->colour : 0u);
    dosc_w16(c, c->ds, TXT_PORT + 16u, p != NULL ? p->font : 0u);
}

/* the string into the program's buffer, a 0 before it and three behind */
static void help_buffer(DosCpu *c, HelpRun *q, const uint8_t *s)
{
    char *m = txt(c, TXT_BUF);
    q->len = strlen((const char *)s);
    q->len = q->len < TXT_MAX ? q->len : TXT_MAX;
    memset(m - 3, 0, 3u);
    memcpy(m, s, q->len);
    memset(m + q->len, 0, 3u);
}

static int help_go(DosCpu *c, uint16_t seg, uint16_t off)
{
    HelpRun *q = (HelpRun *)c->ctx;
    int r;
    dosc_enter(c, seg, off, 1);
    r = rc_text(c);
    if (r == DOSC_DONE && q->p != NULL) {
        q->p->style = (uint16_t)dosc_r16(c, PDOS_RC_TXT, TXT_PORT + 10u);
        q->p->colour = (uint16_t)dosc_r16(c, PDOS_RC_TXT, TXT_PORT + 12u);
    }
    return r;
}

/* R:0182's text routines: (text, x, y, colour) */
static int16_t help_text(uint16_t off, PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour, int reads)
{
    DosCpu c;
    HelpRun q;
    help_cpu(&c, &q, p);
    q.s = s;
    if (reads) {
        help_buffer(&c, &q, s);
    }
    dosc_push(&c, colour);
    dosc_push(&c, (uint16_t)y);
    dosc_push(&c, (uint16_t)x);
    dosc_push(&c, reads ? TXT_BUF : TXT_GIVEN);
    return help_go(&c, 0x0182u, off) == DOSC_DONE ? (int16_t)c.ax : x;
}

/* ---- R:0182 ----------------------------------------------------------------------------------- */
int16_t pdos_text(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour)
{
    return help_text(0x002Au, p, s, x, y, colour, 0);
}

int16_t pdos_text_t(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour)
{
    return help_text(0x005Cu, p, s, x, y, colour, 0);
}

void pdos_text_shadow(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour)
{
    (void)help_text(0x0086u, p, s, x, y, colour, 0);
}

int16_t pdos_text_width(const PdosPort *p, const uint8_t *s)
{
    DosCpu c;
    HelpRun q;
    help_cpu(&c, &q, NULL);
    dosc_w16(&c, c.ds, TXT_PORT + 16u, p->font);
    help_buffer(&c, &q, s);
    dosc_push(&c, TXT_BUF);
    return help_go(&c, 0x0182u, 0x00EFu) == DOSC_DONE ? (int16_t)c.ax : 0;
}

/* OPT-GFX-PC98-03 */
void pdos_text98_centred(PdosPort *p, const uint8_t *s, int32_t cx, int32_t y, uint16_t colour)
{
    PdosPort q = *p;
    int32_t x = cx - (int32_t)pdos_text_width(p, s);  /* W / 2 = DOS's width */
    int32_t hx = x >= 0 ? x / 2 : -((-x + 1) / 2);      /* floor */
    int32_t hy = y >= 0 ? y / 2 : -((-y + 1) / 2);
    q.ox = (int16_t)(q.ox + (x - 2 * hx));              /* a k = 2 port's origin counts PC-98 pixels */
    q.oy = (int16_t)(q.oy + (y - 2 * hy));
    (void)pdos_text_t(&q, s, (int16_t)hx, (int16_t)hy, colour);
    p->colour = q.colour;
    p->style = q.style;
}

void pdos_text_centred(PdosPort *p, const uint8_t *s, int16_t cx, int16_t y, uint16_t colour)
{
    (void)help_text(0x00B3u, p, s, cx, y, colour, 1);
}

/* ---- R:1F4D ----------------------------------------------------------------------------------- */
void pdos_truncate(const PdosPort *p, uint8_t *s, int16_t maxw)
{
    DosCpu c;
    HelpRun q;
    size_t n = strlen((const char *)s);
    if (n == 0u || n > TXT_MAX) {
        return;
    }
    if (maxw < 0) {                                     /* even an empty text is too wide: the program would not end */
        s[0] = 0u;
        return;
    }
    help_cpu(&c, &q, NULL);
    q.prepare = 1;
    dosc_w16(&c, c.ds, TXT_PORT + 16u, p->font);
    help_buffer(&c, &q, s);
    dosc_push(&c, (uint16_t)maxw);
    dosc_push(&c, TXT_BUF);
    if (help_go(&c, 0x1F4Du, 0x04F7u) == DOSC_DONE) {
        memcpy(s, txt(&c, TXT_BUF), n);                 /* never longer, its end within the old text */
    }
}

void pdos_wrap_prepare(uint8_t *buf, size_t cap, int16_t columns)
{
    DosCpu c;
    HelpRun q;
    size_t n;
    if (cap == 0u) {
        return;
    }
    help_cpu(&c, &q, NULL);
    q.prepare = 1;
    q.cap = cap;
    help_buffer(&c, &q, buf);
    dosc_push(&c, (uint16_t)columns);
    if (help_go(&c, 0x1F4Du, 0x0000u) != DOSC_DONE) {
        return;
    }
    n = strlen(txt(&c, TXT_BUF));
    n = n < cap ? n : cap - 1u;
    memcpy(buf, txt(&c, TXT_BUF), n);
    buf[n] = 0u;
}

int16_t pdos_wrap_draw(PdosPort *p, uint8_t *buf, int16_t columns, int16_t x, int16_t y,
                       uint16_t colour)
{
    DosCpu c;
    HelpRun q;
    help_cpu(&c, &q, p);
    help_buffer(&c, &q, buf);
    dosc_push(&c, colour);
    dosc_push(&c, (uint16_t)y);
    dosc_push(&c, (uint16_t)x);
    dosc_push(&c, (uint16_t)columns);
    return help_go(&c, 0x1F4Du, 0x0088u) == DOSC_DONE ? (int16_t)c.ax : y;
}

/* R:1F4D:0471; the token names are the program's own (DGROUP:30AE..; FORMATS 3.3) */
void pdos_tokens(uint8_t *buf, size_t cap, const char *const values[PDOS_TOKENS])
{
    DosCpu c;
    HelpRun q;
    size_t n = strlen((const char *)buf);
    uint16_t t;
    if (n >= TXT_MAX) {
        return;
    }
    help_cpu(&c, &q, NULL);
    q.cap = cap < TXT_MAX ? cap : TXT_MAX;
    q.values = values;
    help_buffer(&c, &q, buf);
    memcpy(txt(&c, TXT_NAMES), rc_token_names, sizeof rc_token_names);
    memcpy(txt(&c, TXT_TABLE), rc_token_table, sizeof rc_token_table);
    for (t = 0u; t < PDOS_TOKENS; t++) {
        dosc_w16(&c, c.ds, (uint16_t)(TXT_TABLE + 2u * (PDOS_TOKENS + t)), (uint16_t)(TXT_VALUE + t));
    }
    if (help_go(&c, 0x1F4Du, 0x0471u) == DOSC_DONE) {
        memcpy(buf, txt(&c, TXT_BUF), strlen(txt(&c, TXT_BUF)) + 1u);
    }
}
