/*
 * pdos_scn_news.glue.c - the DOS newspaper, New Cabinet, the discoveries and the quiz (extension D7i; pdos_scn_news.h).
 * Portable C (DESIGN.md 1).
 *
 * This is civ64's own part: the core's screens followed, their texts taken, the surfaces, sessions and shadows.  The
 * screens themselves are the program's own code recompiled from the builder's CIV.EXE: O21:0000 (on the PC-98 driver
 * the PC-98's OVL21), O5:1BA2's half, R:0ADE:1584, O16:002C, O8:16C4 and 16F7; where civ64 has a structure of its own
 * it takes the program's numbers (recomp/editions16.py; pdos_scn_news.spec.py).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_p98st.h"                    /* OPT-GFX-PC98-06: the quiz's palette */
#include "pdos_pal.h"
#include "pdos_registry.h"
#include "pdos_reskin.h"
#include "pdos_scene.h"
#include "pdos_scn_news.h"
#include "pdos_scn_report.h"
#include "pdos_shadow.h"
#include "pdos_shapes98.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_scnrc.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)
SC_NO_PROGRAM(rc_news)
SC_NO_PROGRAM(rc_cabinet)
SC_NO_PROGRAM(rc_cells)
SC_NO_PROGRAM(rc_disc)
SC_NO_PROGRAM(rc_quiz)
static const uint8_t g_icon_name[12] = {0u};
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
SC_NO_PROGRAM(rc_news98)
#endif
/*@RECOMP*/

/* ---- the core's addresses (core/gen/civ_layout.h) and its call sites (return addresses) ---------------------- */
#define VA_MESSAGE_TEXT 0x12D824FAu         /* g_messageText 12D8:24FA, char[400h] */
#define VA_CIV_ADJECTIVES 0x12D803DAu       /* g_civAdjectives 12D8:03DA, char[8][20h] */
#define VA_RESEARCH_TARGET 0x12D00062u      /* g_researchTarget 12D0:0062 */
#define VA_SUBST_PARAMS 0x13C80000u         /* g_textSubstParams 13C8:0000, char[5][20h] */
#define VA_MAP_WINDOW_PORT 0x12B00004u      /* g_mapWindowPort 12B0:0004: +0 the map window */
#define DSTR_SCIENTISTS 0x14203643u         /* CompleteResearch's words (1170:2364..2411) */
#define DSTR_WISE 0x1420364Fu
#define DSTR_SECRET 0x14203659u
#define DSTR_END 0x14203674u
#define RA_NEWS_NAME 0x1138049Bu            /* DrawCenteredScreenText(name, A0h, 0Bh, 0) */
#define RA_NEWS_TAG 0x113804E3u             /* DrawScreenText(tag, 6, 3, 0) */
#define RA_NEWS_PRICE 0x1138053Au           /* DrawScreenText(price, 110h, 1Ch, 0) */
#define RA_NEWS_DATE 0x11380565u            /* DrawScreenText(date, 8, 1Ch, 0) */
#define RA_NEWS_SLOGAN_LOAD 0x113805B2u     /* LoadTextResource(prefix, key) */
#define RA_NEWS_SLOGAN 0x113805C7u          /* DrawCenteredScreenText(slogan, A0h, 3, 0) */
#define RA_NEWS_CABINET 0x1138020Fu         /* DrawCenteredScreenText(title, A0h, 6Eh, 0) */
#define RA_NEWS_COPY 0x11380608u            /* CopyPortToWindow: the page is complete */
#define RA_DISC_NEWS 0x117026A0u                /* CompleteResearch's ShowNewspaper(-1) for a discovery (1170:269B) */
#define RA_DISC_DLG 0x11702472u             /* CompleteResearch's GR_DialogOpen(92h + di, ...) */
#define RA_QUIZ_DLG 0x11780041u             /* AskCivilizationQuizQuestion's GR_DialogOpen(95h, ...) */
#define RA_QUIZ_TITLE 0x1178010Bu           /* DrawCenteredScreenText(title, A0h, 8, 0) */
#define RA_QUIZ_PIC 0x117801EDu             /* GR_PicRead(44Ch + asked, ...) */
#define RA_QUIZ_PAGES 0x11780344u           /* DrawCenteredScreenText(pages, 3Ch, B8h, 0) */
#define RA_QUIZ_MENU 0x117805C3u            /* MenuZ(..., g_messageText, ...) */
#define PIC_ADVANCE0 0x44C                  /* GR_PicRead's picture 44Ch + advance */
#define TMPL_NEWS 148u
#define TMPL_DISC 146u                      /* 147: the advance 36h known (DISCOVR2) */
#define TMPL_QUIZ 149u
#define ROW_DISC 23u
#define ROW_DISC2 24u
#define ROW_PICTURE 25u
#define ROW_QUIZ 26u
#define ROW_NEWS 101u
#define ROW_CABINET 119u
#define NEWS_PORTRAITS 4
#define REPORT_CAPTION_FIRST 3u             /* DGROUP:2FAC = REPORT_CAPTIONS entry 3 (O5:1CC9) */
#define NEWS_EDGE_TOP (NEWS_TEAR - 1)       /* the torn edge's first row: its place less a random(2) */
#define MADE_BYTES 8192u

/* ---- the queries ------------------------------------------------------------------------------------------------ */
#if CIV_OBSERVER
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}
#else
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}
#endif

static const PdosPic *def_pic(int file)
{
    return pdos_assets_status() == PDOS_OK ? pdos_pic(file) : NULL;
}

static const uint8_t *def_tab(int table, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table(table, len) : NULL;
}

static const uint8_t *def_str(int table, uint32_t i, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_str(table, i, len) : NULL;
}

static int def_section(int file, const char *name, const uint8_t **text, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_text_section(file, name, text, len) : -1;
}

static const PdosShape *def_shape(int family, int index)
{
    return pdos_assets_status() == PDOS_OK ? pdos_shape(family, index) : NULL;
}

static PdosNewsQ g_q;

void pdos_news_set_query(const PdosNewsQ *q)
{
    PdosNewsQ d;
    d.read = def_read;
    d.pic = def_pic;
    d.tab = def_tab;
    d.str = def_str;
    d.section = def_section;
    d.shape = def_shape;
    if (q != NULL) {
        if (q->read != NULL) {
            d.read = q->read;
        }
        if (q->pic != NULL) {
            d.pic = q->pic;
        }
        if (q->tab != NULL) {
            d.tab = q->tab;
        }
        if (q->str != NULL) {
            d.str = q->str;
        }
        if (q->section != NULL) {
            d.section = q->section;
        }
        if (q->shape != NULL) {
            d.shape = q->shape;
        }
    }
    g_q = d;
}

/* ---- small helpers ---------------------------------------------------------------------------------------------- */
/* a copy of the core's text (Windows-1252, up to its NUL) folded to DOS bytes, its breaks ("\r\n", '\r', '\n') one
 * line feed each */
static size_t fold_lf(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    size_t i;
    size_t o = 0u;
    if (cap == 0u) {
        return 0u;
    }
    for (i = 0u; i < n && in[i] != 0u; i++) {
        const char *r;
        size_t k;
        if (in[i] == 0x0Du || in[i] == 0x0Au) {
            if (in[i] == 0x0Du && i + 1u < n && in[i + 1u] == 0x0Au) {
                i++;
            }
            r = "\n";
        } else {
            r = pdos_fold_byte(in[i]);
        }
        k = strlen(r);
        if (o + k + 1u > cap) {
            break;
        }
        memcpy(out + o, r, k);
        o += k;
    }
    out[o] = 0u;
    return o;
}

static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

/* a NUL-terminated string of the core at a far pointer, at most max - 1 bytes; its length */
static size_t rd_text(uint32_t vptr, uint8_t *dst, size_t max)
{
    size_t i = 0u;
    if (max == 0u) {
        return 0u;
    }
    dst[0] = 0u;
    if (vptr == 0u) {
        return 0u;
    }
    while (i + 1u < max) {
        uint8_t b = 0u;
        if (g_q.read(at(vptr, (uint32_t)i), &b, 1u) != 1u || b == 0u) {
            break;
        }
        dst[i++] = b;
    }
    dst[i] = 0u;
    return i;
}

static uint16_t rd16(uint32_t vptr, int *ok)
{
    uint8_t b[2] = {0u, 0u};
    if (g_q.read(vptr, b, 2u) != 2u) {
        *ok = 0;
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

static int16_t arg16(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    return (int16_t)rd16(at(p->arg_base, 2u * i), &ok);
}

static uint32_t arg32(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    uint32_t lo = rd16(at(p->arg_base, 2u * i), &ok);
    uint32_t hi = rd16(at(p->arg_base, 2u * i + 2u), &ok);
    return lo | (hi << 16);
}

/* a registry string (its bytes up to a NUL) into out: its length, 0 none */
static size_t reg_str(int table, uint32_t i, uint8_t *out, size_t cap)
{
    uint32_t len = 0u;
    const uint8_t *s;
    size_t n = 0u;
    if (cap == 0u) {
        return 0u;
    }
    s = g_q.str(table, i, &len);
    while (s != NULL && n < len && n + 1u < cap && s[n] != 0u) {
        out[n] = s[n];
        n++;
    }
    out[n] = 0u;
    return n;
}

static size_t put(uint8_t *out, size_t cap, size_t o, const uint8_t *s)
{
    while (s != NULL && *s != 0u && o + 1u < cap) {
        out[o++] = *s++;
    }
    out[o] = 0u;
    return o;
}

static PdosPort port_on(PdosSurf *s, uint16_t font)
{
    PdosPort p;
    pdos_port_init(&p, s, 1);
    p.font = font;
    return p;
}

/* a picture's rows at (0, 0) (R:1FA1:0254/026C to page 1, then G#20).  OPT-GFX-EGA-05: on EGA E#19 writes them
 * through the picture's E0 table */
static void blit_pic(PdosSurf *s, const PdosPic *pic)
{
    int ega;
    int32_t y;
    int32_t w;
    if (s == NULL || s->px == NULL || pic == NULL || pic->px == NULL) {
        return;
    }
    ega = pdos_surf_ega(s) != NULL;
    w = (int32_t)pic->w < s->w ? (int32_t)pic->w : s->w;
    for (y = 0; y < (int32_t)pic->h && y < s->h; y++) {
        uint8_t *row = s->px + (size_t)y * (size_t)s->stride;
        memcpy(row, pic->px + (size_t)y * pic->w, (size_t)w);
        if (ega) {
            int32_t x;
            for (x = 0; x < w; x++) {
                row[x] = pdos_ega_pic_px(pic, row[x], x, y);
            }
        }
    }
    pdos_surf_dirty(s, 0, 0, w, y);
}

/* OPT-GFX-PC98-06: the colour words of pdos_news_box on a port of k 2 (0: play's) */
static uint8_t g_box_words98;

/* ---- the program's runs -------------------------------------------------------------------------------------------- */
#define D_TEXT 0xBA06u                      /* the program's text */
#define D_TEXT_MAX 0x2000u
#define D_VGA 0xD762u
#define D_ADVANCE 0x19BEu
#define D_CELLS 0x6420u                     /* the segment of the cells' table */
#define D_ICON_NAME 0x2300u
#define S_CELLS 0x5000u                     /* where that is here */
#define HEAD_NEWS (-4)                      /* its words by their distance from bp: the newspaper's mode, */
#define DISC_TWO (-0x12)                    /* the discovery's picture and cell, */
#define DISC_CELL (-0x44)
#define QUIZ_BG_AT (-2)                     /* the quiz's ground, line, cell and the answers' line */
#define QUIZ_LINES_H 16                         /* g.y0 is the line under the two question lines, 8 each */
#define QUIZ_LINE_AT (-0x48)
#define QUIZ_CELL_AT (-0x56)
#define QUIZ_ANSWERS_AT (-0x4E)

typedef struct TextAt {                     /* civ64's text and colour for the call that returns to `at` */
    uint16_t at;
    const uint8_t *s;                       /* NULL: the program's own, or nothing where it is a text of civ64's */
    int colour;                             /* -1 the program's own */
} TextAt;
typedef struct NewsRc {
    const TextAt *t;
    int n;
    uint16_t until;                         /* a probe the run ends at */
    PdosRand *rng;                          /* the torn edge's */
    const PdosShape *edge;
    int16_t dy;
    uint8_t ink;                            /* what the PC-98's colours 0..15 begin at */
    int16_t width;
    const uint8_t *section;                 /* KING.TXT's */
    PdosMach *m, *art;                      /* the cabinet's, the discovery's */
    const PdosPic *disc, *cellpic;
    const PdosP98Pic *q98;
    const PdosNewsCell *cell;
    int two;
    int file;
    int16_t a[8];                           /* the arguments of the call the run ended with */
    int menu_x;                             /* -1 the program's own */
    int menu_y;                             /* with menu_x: the PC-98's */
} NewsRc;

static const TextAt *text_at(const NewsRc *q, uint16_t at)
{
    int i;
    for (i = 0; i < q->n; i++) {
        if (q->t[i].at == at) {
            return &q->t[i];
        }
    }
    return NULL;
}

static void set_arg(DosCpu *c, unsigned i, uint16_t v)
{
    dosc_w16(c, c->ss, (uint16_t)(c->sp + 4u + 2u * i), v);
}

static void cabinet_portrait(NewsRc *q, PdosPort *port, int i, const uint16_t a[8]);
static void disc_picture(NewsRc *q);
static void disc_palette(NewsRc *q);

static int news_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    NewsRc *q = (NewsRc *)r->user;
    const TextAt *t;
    uint16_t a[8];
    uint16_t at = c->ip;
    unsigned i;
    if (kind == DOSC_PROBE) {
        return c->ip == q->until ? DOSC_WAIT : 0;
    }
    if (kind == DOSC_INT) {                         /* the overlay manager: O8:16F7(sx, sy, w, h, cx, cy) */
        for (i = 0u; i < 6u; i++) {
            q->a[i] = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->sp + 2u * i));
        }
        return DOSC_WAIT;
    }
    if (kind != DOSC_FAR) {
        return SC_OTHER;
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = dosc_arg(c, kind, i);
    }
    t = text_at(q, at);
    switch (v) {
    case 0x1DC4005Du:                               /* random(n): the torn edge's; else none of the program's choices */
    case 0x12FF005Eu:
        c->ax = a[0];
        if (at == 0x015Au || at == 0x0166u) {
            c->ax = (uint16_t)(q->rng != NULL ? pdos_random(q->rng, (int16_t)a[0]) : 0);
        }
        break;
    case 0x00000797u:                               /* G#6(port, x, y, shape) */
        if (q->edge != NULL) {
            pdos_sprite(r->cur, (int16_t)a[1], (int16_t)((int16_t)a[2] + q->dy), q->edge);
        }
        break;
    case 0x00DC01F3u:                               /* the PC-98's, at its own pixels */
        if (q->edge != NULL) {
            int16_t x, y;
            PdosPort e = pdos_p98_at(r->cur, (int16_t)a[1], (int16_t)a[2] + 2 * (int32_t)q->dy, &x, &y);
            pdos_sprite(&e, x, y, q->edge);
        }
        break;
    case 0x018200EFu:                               /* the masthead's width: it stays, however wide */
        q->width = pdos_text_width(r->cur, t != NULL && t->s != NULL ? t->s : sc_mem(r, a[0]));
        c->ax = (uint16_t)q->width;
        dosc_ret(c, kind, 0u);
        c->ip = 0x0226u;
        return 0;
    case 0x03210124u:
        q->width = pdos_text_width(r->cur, t != NULL && t->s != NULL ? t->s : sc_mem(r, a[0]));
        c->ax = (uint16_t)(2 * q->width);
        dosc_ret(c, kind, 0u);
        c->ip = 0x022Cu;
        return 0;
    case 0x0182002Au:
    case 0x0182005Cu:
    case 0x018200B3u:
        if (t != NULL) {
            if (t->s == NULL) {
                break;
            }
            set_arg(c, 0u, sc_text(r, t->s, strlen((const char *)t->s)));
            if (t->colour >= 0) {
                set_arg(c, 3u, (uint16_t)t->colour);
            }
        }
        return SC_OTHER;
    case 0x1F4D0088u:
        if (t != NULL && t->colour >= 0) {
            set_arg(c, 3u, (uint16_t)t->colour);
        }
        return SC_OTHER;
    case 0x03210050u:                               /* the PC-98's texts and lines in the play palette's second 16 */
    case 0x03210078u:
    case 0x032100E0u:
        if (t != NULL && t->s != NULL) {
            int16_t x = sc_half(a[1]), y = sc_half(a[2]);
            uint16_t ink = (uint16_t)(a[3] + q->ink);
            r->cur->bg = (uint16_t)(r->cur->bg + q->ink);
            if (v == 0x03210050u) {
                (void)pdos_text(r->cur, t->s, x, y, ink);
            } else if (v == 0x03210078u) {
                (void)pdos_text_t(r->cur, t->s, x, y, ink);
            } else {
                pdos_text_centred(r->cur, t->s, x, y, ink);
            }
            r->cur->bg = (uint16_t)(r->cur->bg - q->ink);
        }
        break;
    case 0x032101AAu:
        pdos_p98_fill(r->cur, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint8_t)(a[4] + q->ink));
        break;
    case 0x03210008u:
        pdos_p98_fill(r->cur, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2] - (int16_t)a[0] + 1,
                      (int16_t)a[3] - (int16_t)a[1] + 1, (uint8_t)(a[4] + q->ink));
        break;
    case 0x1487009Eu:
        r->cur->bg = (uint16_t)(r->cur->bg + q->ink);
        (void)pdos_wrap_draw(r->cur, sc_mem(r, r->buf), sc_half(a[0]), sc_half(a[1]), sc_half(a[2]),
                             (uint8_t)(a[3] + q->ink));
        r->cur->bg = (uint16_t)(r->cur->bg - q->ink);
        break;
    case 0x20451E62u:                               /* strcpy, strcat: civ64's word in place of the program's */
    case 0x20451E22u:
        if (t == NULL) {
            return SC_OTHER;
        }
        if (v == 0x20451E62u) {
            *sc_mem(r, a[0]) = 0u;
        }
        if (t->s != NULL) {
            sc_cat(r, a[0], t->s, strlen((const char *)t->s));
        }
        c->ax = a[0];
        break;
    case 0x0ADE22B5u:                               /* has the civilization the advance */
        c->ax = (uint16_t)q->two;
        break;
    case 0x000007FBu:                               /* copy(from, x, y, w, h, to, x, y) */
        for (i = 0u; i < 8u; i++) {
            q->a[i] = (int16_t)a[i];
        }
        if (c->cs == SC_DOVL && at == 0x1788u) {
            return DOSC_WAIT;                       /* O8:16F7's: the cell's place */
        }
        if (c->cs == SC_DOVL) {
            cabinet_portrait(q, r->cur, sc_loc(r, -2), a);
        } else {
            disc_picture(q);
        }
        break;
    case 0x1FA1026Cu:                               /* the picture's own palette */
        disc_palette(q);
        break;
    case 0x02380008u:                               /* the text's box(text, x, y) */
        if (*sc_mem(r, a[0]) != 0u) {
            g_box_words98 = (uint8_t)(q->q98 != NULL && q->two ? PDOS_P98W_DISC2 : 0u);   /* port choice (4.16) */
            (void)pdos_news_box(q->m, r->cur, sc_mem(r, a[0]), r->cur->font, (int16_t)a[1], (int16_t)a[2], 0, NULL);
            g_box_words98 = 0u;
        }
        break;
    case 0x1F4D044Fu:                               /* the section */
        if (q->section != NULL) {
            sc_cat(r, D_TEXT, q->section, strlen((const char *)q->section));
        }
        break;
    case 0x00000BFAu:
        if (q->menu_x >= 0 && at == 0x0431u) {
            set_arg(c, 1u, (uint16_t)q->menu_x);
            set_arg(c, 2u, (uint16_t)q->menu_y);
        }
        return SC_OTHER;
    case 0x1D050018u:                               /* the answers' box(text, x, y) */
        q->a[0] = (int16_t)(q->menu_x >= 0 ? q->menu_x : (int16_t)a[1]);
        q->a[1] = (int16_t)(q->menu_x >= 0 ? (q->menu_y | 1) : (int16_t)a[2]);
        return DOSC_WAIT;
    case 0x145908C6u:                               /* the capital's name, the date, the slogan: the core's */
    case 0x194C0998u:
    case 0x02381720u:
    case 0x03581840u:
    case 0x1F4D01ADu:
    case 0x1487022Au:
    case 0x1AC308BCu:
    case 0x1AC3087Cu:
    case 0x1DC4065Fu:                               /* the palette's words, the disk, a picture to page 1 */
    case 0x01A802A4u:
    case 0x1FA10254u:
        break;
    default:
        return SC_OTHER;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static int news_open(ScRc *r, NewsRc *q, PdosMach *m, PdosPort *cur, int p98)
{
    if (!sc_begin(r, m, cur, p98, news_calls, q)) {
        return 0;
    }
    r->buf = D_TEXT;
    r->bufcap = D_TEXT_MAX;
    memcpy(sc_mem(r, D_ICON_NAME), g_icon_name, sizeof g_icon_name);    /* also where no CIV.EXE is installed */
    return 1;
}

static void news_rc(NewsRc *q)
{
    memset(q, 0, sizeof *q);
    q->menu_x = -1;
}

/* ---- the newspaper (pure) --------------------------------------------------------------------------------------- */
void pdos_news_edge(PdosPort *p, const PdosShape *edge, PdosRand *r, int16_t dy)
{
    NewsRc q;
    ScRc rc;
    int p98;
    if (p == NULL || edge == NULL || r == NULL) {
        return;
    }
    p98 = p->k == 2u;
    news_rc(&q);
    q.edge = edge;
    q.rng = r;
    q.dy = dy;
    q.until = p98 ? 0x0185u : 0x017Fu;
    if (!news_open(&rc, &q, NULL, p, p98)) {
        return;
    }
    (void)sc_go(&rc, p98 ? rc_news98 : rc_news, p98 ? SC_NOVL : SC_DOVL, p98 ? 0x014Cu : 0x0142u);
    sc_end(&rc);
}

int16_t pdos_news_draw(PdosPort *p, const PdosNews *n, const PdosShape *edge, PdosRand *r)
{
    /* the texts' calls of O21, and of the PC-98's OVL21 */
    static const uint16_t at[2][9] = {
        {0x01F2u, 0x0247u, 0x025Eu, 0x0275u, 0x030Du, 0x0324u, 0x0359u, 0x0385u, 0x03D9u},
        {0x01F8u, 0x024Du, 0x0264u, 0x027Bu, 0x02F7u, 0x030Eu, 0x0343u, 0x036Fu, 0x03C8u}};
    const uint8_t *s[9];
    TextAt t[9];
    NewsRc q;
    ScRc rc;
    int p98 = p->k == 2u;
    int i;
    s[0] = s[3] = n->name;
    s[1] = n->orn[0][0] != 0u ? n->orn[0] : NULL;
    s[2] = n->orn[1][0] != 0u ? n->orn[1] : NULL;
    s[4] = s[5] = n->tag;
    s[6] = n->price;
    s[7] = n->date;
    s[8] = n->slogan;
    for (i = 0; i < 9; i++) {
        t[i].at = at[p98][i];
        t[i].s = s[i];
        t[i].colour = -1;
    }
    news_rc(&q);
    q.t = t;
    q.n = 9;
    q.edge = edge;
    q.rng = r;
    q.ink = (uint8_t)(p98 ? PDOS_P98_MAP_DAC : 0u);     /* OPT-GFX-PC98-06: BASE.PIC's colours */
    if (!news_open(&rc, &q, NULL, p, p98)) {
        return 0;
    }
    memcpy(sc_mem(&rc, D_TEXT), n->headline, sizeof n->headline - 1u);
    sc_setloc(&rc, HEAD_NEWS, n->cabinet || edge == NULL || r == NULL ? -2 : -1);   /* -2: no torn edge */
    (void)sc_go(&rc, p98 ? rc_news98 : rc_news, p98 ? SC_NOVL : SC_DOVL, p98 ? 0x008Au : 0x0078u);
    if (p98) {
        p->bg = (uint16_t)(p->bg + q.ink);
    }
    sc_end(&rc);
    return q.width;
}

int pdos_news_box(const PdosMach *m, PdosPort *p, const uint8_t *text, int font, int16_t x, int16_t y, int textured,
                  PdosMenuBox *out)
{
    static PdosMach view;
    static uint8_t lines[8][PDOS_NEWS_LINE];
    const uint8_t *lp[8];
    PdosMenuBox b;
    PdosPort vp;
    size_t i = 0u;
    int n = 0;
    if (m == NULL || p == NULL || text == NULL) {
        return 0;
    }
    while (text[i] != 0u && n < 8) {                               /* R:1D05:0475: the lines its line feeds end */
        size_t k = 0u;
        while (text[i] != 0u && text[i] != 0x0Au && k + 1u < PDOS_NEWS_LINE) {
            lines[n][k++] = text[i++];
        }
        while (text[i] != 0u && text[i] != 0x0Au) {
            i++;
        }
        lines[n][k] = 0u;
        lp[n] = lines[n];
        n++;
        if (text[i] == 0x0Au) {
            i++;
        }
    }
    if (n == 0) {
        return 0;
    }
    memcpy(&view, m, sizeof view);                                 /* the art pages read in place (pdos_reskin's view) */
    if (textured) {
        view.box_texture = 1u;
    }
    view.port[0] = *p;
    view.port[0].font = (uint16_t)font;
    view.cur = &view.port[0];
    vp = view.port[0];
    memset(&b, 0, sizeof b);
    b.h8 = 0u;                                                     /* DGROUP:3936 taken as FFFFh, as the boxes of play */
    b.p98 = (uint8_t)(p->k != 2u        ? 0u                      /* OPT-GFX-PC98-06: OVL21 1000:03E6, play's words */
                      : g_box_words98 != 0u ? g_box_words98
                                            : PDOS_P98W_PLAY);
    (void)pdos_menubox_layout(&b, &view, &vp, lp, n, x, y);
    pdos_menubox_draw(&view, &vp, &b, lp);
    if (out != NULL) {
        *out = b;
    }
    return n;
}

static PdosNewsDiag g_d;             /* the run's counts (pdos_news_diag) */

/* OPT-GFX-PC98-06: the PC-98's advisor i of the cabinet, BASE2 181 + i (+ 4 with advance 14h; D:C342 as OVL07 21CA
 * sets it just before 2268), centred in the w x h place of DOS's portrait at (x, y); 0 without the sprite */
static int cabinet_portrait98(PdosPort *port, int i, int16_t x, int16_t y, int w, int h)
{
    const PdosShape *sh = pdos_shapes98_base2(PDOS_NEWS_CABINET98_SPRITE + 4 * (pdos_report_modern() != 0) + i);
    if (sh == NULL || sh->k != 2u) {
        return 0;
    }
    (void)pdos_sprite_clipped(port, (int16_t)(x + (w - (int)sh->w) / 2), (int16_t)(y + (h - (int)sh->h) / 2),
                              sh);                                 /* w, h in DOS units (k 2) */
    return 1;
}

/* O5:1CBB: G#20 of a portrait from page 2 */
static void cabinet_portrait(NewsRc *q, PdosPort *port, int i, const uint16_t a[8])
{
    if (q->m->p98 && cabinet_portrait98(port, i, (int16_t)a[6], (int16_t)a[7], (int16_t)a[3], (int16_t)a[4])) {
        g_d.cabinet98_portraits++;
    } else if (q->art != NULL) {
        pdos_report_portrait(q->art, i, port, (int16_t)a[6], (int16_t)a[7]);
    }
}

void pdos_news_cabinet(PdosMach *m, PdosMach *art, const uint8_t *title, const uint8_t titles[4][40])
{
    PdosPort *p0 = pdos_mach_port(m, 0);
    PdosPort port;
    TextAt t;
    NewsRc q;
    ScRc rc;
    int i;
    if (p0 == NULL) {
        return;
    }
    port = *p0;
    t.at = 0x1C5Du;
    t.s = title;
    t.colour = -1;
    news_rc(&q);
    q.t = &t;
    q.n = 1;
    q.m = m;
    q.art = art;
    if (!news_open(&rc, &q, m, &port, 0)) {
        return;
    }
    for (i = 0; i < NEWS_PORTRAITS; i++) {                          /* DGROUP:2FAC: the captions */
        uint8_t s[40];
        memcpy(s, titles[i], sizeof s);
        s[sizeof s - 1u] = 0u;
        sc_set(&rc, (uint16_t)(0x2FACu + 2u * (unsigned)i), (int16_t)sc_text(&rc, s, strlen((const char *)s)));
    }
    (void)sc_go(&rc, rc_cabinet, SC_DOVL, 0x1C21u);
    sc_end(&rc);
    pdos_surf_dirty(&m->page[0], 0, NEWS_ROWS_H, PDOS_SCR_W, PDOS_SCR_H);
}

/* ---- the discovery and the quiz (pure) ------------------------------------------------------------------------- */
int pdos_news_cell(const uint8_t *tab, uint32_t n, int adv)
{
    NewsRc q;
    ScRc rc;
    uint32_t i;
    int k = -1;
    if (tab == NULL || n == 0u) {
        return -1;
    }
    news_rc(&q);
    if (!news_open(&rc, &q, NULL, NULL, 0)) {
        return -1;
    }
    sc_set(&rc, D_CELLS, S_CELLS);
    for (i = 0u; i < ICON_CELLS; i++) {             /* a shorter table's rest: another advance */
        dosc_w8(&rc.c, S_CELLS, (uint16_t)i, i < n ? tab[i] : (uint8_t)(adv + 1));
    }
    if (sc_call(&rc, rc_cells, SC_DOVL, 0x16C4u, 1, &adv) != DOSC_LOST) {
        k = (int16_t)rc.c.ax;
    }
    sc_end(&rc);
    return k;
}

enum { PLACE_AT = 0, PLACE_DISC, PLACE_DISC2, PLACE_QUIZ };
/* the cell's picture and place on a discovery's screen or the quiz's (y its line), or centred at (x, y): the call of
 * O8:16F7 as the screen makes it, and its clip */
static int cell_place(int cell, int place, int16_t x, int16_t y, PdosNewsCell *c)
{
    NewsRc q;
    ScRc rc;
    int a[6];
    int i;
    int ok = 0;
    memset(c, 0, sizeof *c);
    if (cell < 0 || cell >= ICON_CELLS) {
        return 0;
    }
    news_rc(&q);
    if (!news_open(&rc, &q, NULL, NULL, 0)) {
        return 0;
    }
    sc_setloc(&rc, DISC_CELL, cell);                                /* R:0ADE:189C..18B5: the picture's name */
    q.until = 0x18B9u;
    (void)sc_go(&rc, rc_disc, 0x0ADEu, 0x189Cu);
    c->file = pdos_file_id((const char *)sc_mem(&rc, D_TEXT));
    if (place == PLACE_QUIZ) {
        sc_setloc(&rc, QUIZ_CELL_AT, cell);
        sc_setloc(&rc, QUIZ_LINE_AT, y);
        i = sc_go(&rc, rc_quiz, SC_DOVL, 0x0191u);
    } else {
        sc_setloc(&rc, DISC_TWO, place == PLACE_DISC2);
        i = sc_go(&rc, rc_disc, 0x0ADEu, 0x18ECu);
    }
    if (i == DOSC_WAIT) {
        for (i = 0; i < 6; i++) {
            a[i] = q.a[i];
        }
        if (place == PLACE_AT) {
            a[4] = x;
            a[5] = y;
        }
        if (sc_call(&rc, rc_cells, SC_DOVL, 0x16F7u, 6, a) == DOSC_WAIT) {
            c->sx = q.a[1];
            c->sy = q.a[2];
            c->w = q.a[3];
            c->h = q.a[4];
            c->dx = q.a[6];
            c->dy = q.a[7];
            ok = 1;
        }
    }
    sc_end(&rc);
    return ok;
}

int pdos_news_cell_rect(int cell, int16_t cx, int16_t cy, PdosNewsCell *c)
{
    return cell_place(cell, PLACE_AT, cx, cy, c);
}

void pdos_news_cell_draw(PdosPort *p, const PdosPic *pic, const PdosNewsCell *c)
{
    int32_t x, y;
    PdosSurf *s;
    int ega;
    if (p == NULL || p->s == NULL || p->s->px == NULL || pic == NULL || pic->px == NULL || c == NULL || c->w <= 0 ||
        c->h <= 0) {
        return;
    }
    s = p->s;
    ega = pdos_surf_ega(s) != NULL;
    for (y = 0; y < c->h; y++) {
        int32_t sy = c->sy + y;
        int32_t dy = p->oy + c->dy + y;
        if (sy < 0 || sy >= (int32_t)pic->h || dy < 0 || dy >= s->h) {
            continue;
        }
        for (x = 0; x < c->w; x++) {
            int32_t sx = c->sx + x;
            int32_t dx = p->ox + c->dx + x;
            if (sx >= 0 && sx < (int32_t)pic->w && dx >= 0 && dx < s->w) {
                uint8_t v = pic->px[(size_t)sy * pic->w + (size_t)sx];
                if (ega) {
                    v = pdos_ega_pic_px(pic, v, sx, sy);   /* page 1 holds the picture as E#19 wrote it */
                }
                s->px[(size_t)dy * (size_t)s->stride + (size_t)dx] = v;
            }
        }
    }
    pdos_surf_dirty(s, p->ox + c->dx, p->oy + c->dy, p->ox + c->dx + c->w, p->oy + c->dy + c->h);
}

size_t pdos_news_disc_text(const uint8_t *adj, int wise, const uint8_t *advance, const uint8_t *const w[5],
                           uint8_t *out, size_t cap)
{
    TextAt t[5];
    NewsRc q;
    ScRc rc;
    size_t n;
    int i;
    if (out == NULL || cap == 0u) {
        return 0u;
    }
    out[0] = 0u;
    t[0].at = 0x179Eu;
    t[0].s = adj;
    t[1].at = 0x17C6u;
    t[1].s = w[wise ? 1 : 0];
    t[2].at = 0x17D6u;
    t[2].s = w[2];
    t[3].at = 0x17EDu;
    t[3].s = advance;
    t[4].at = 0x1839u;
    t[4].s = w[4];
    for (i = 0; i < 5; i++) {
        t[i].colour = -1;
    }
    news_rc(&q);
    q.t = t;
    q.n = 5;
    q.two = !wise;
    if (!news_open(&rc, &q, NULL, NULL, 0)) {
        return 0u;
    }
    rc.bufcap = (uint16_t)(cap < D_TEXT_MAX ? cap : D_TEXT_MAX);
    sc_set(&rc, D_ADVANCE, -1);                                     /* the one advance with a number: not in the core's */
    (void)sc_go(&rc, rc_disc, 0x0ADEu, 0x178Cu);
    n = strlen((const char *)sc_mem(&rc, D_TEXT));
    memcpy(out, sc_mem(&rc, D_TEXT), n + 1u);
    sc_end(&rc);
    return n;
}

/* OPT-GFX-PC98-06: the cell c from the PC-98 picture q to page 0 of m (PC-98 pixels: DOS's rectangle doubled, at
 * DOS's place doubled), opaque, clipped to the page */
static void disc_cell98(PdosMach *m, const PdosP98Pic *q, const PdosNewsCell *c)
{
    PdosSurf *s = &m->page[0];
    int32_t sx = 2 * (int32_t)c->sx, sy = 2 * (int32_t)c->sy, w = 2 * (int32_t)c->w, h = 2 * (int32_t)c->h;
    int32_t dx = 2 * (int32_t)c->dx, dy = 2 * (int32_t)c->dy;
    int32_t r;
    if (q == NULL || q->px == NULL || s->px == NULL || sx < 0 || sy < 0 || dx < 0 || dy < 0) {
        return;
    }
    if (sx + w > (int32_t)PDOS_P98_WIDTH) {
        w = (int32_t)PDOS_P98_WIDTH - sx;
    }
    if (sy + h > (int32_t)PDOS_P98_HEIGHT) {
        h = (int32_t)PDOS_P98_HEIGHT - sy;
    }
    if (dx + w > s->w) {
        w = s->w - dx;
    }
    if (dy + h > s->h) {
        h = s->h - dy;
    }
    for (r = 0; r < h; r++) {
        memcpy(s->px + (size_t)(dy + r) * (size_t)s->stride + (size_t)dx,
               q->px + (size_t)(sy + r) * PDOS_P98_WIDTH + (size_t)sx, (size_t)(w > 0 ? w : 0));
    }
}

static void disc_picture(NewsRc *q)
{
    if (q->q98 != NULL) {
        (void)pdos_load_p98_pic(q->m, 0, q->q98, 1, 1);            /* 1825:1903..194B: its palette at once */
    } else {
        blit_pic(&q->m->page[0], q->disc);                         /* R:0ADE:1738, 1784: page 1, then G#20 */
    }
}

static void disc_palette(NewsRc *q)
{
    if (q->disc != NULL && q->m->vga && q->q98 == NULL) {
        pdos_dac_load_m0(&q->m->dac, q->disc);
    }
}

static void disc_cell(NewsRc *q, PdosPort *port)
{
    const PdosP98Pic *qc = q->m->p98 ? pdos_p98_pic_for(q->cellpic) : NULL;
    if (qc != NULL) {
        disc_cell98(q->m, qc, q->cell);                            /* 1825:1AF9..1B2B: page 2's cell to P */
    } else {
        pdos_news_cell_draw(port, q->cellpic, q->cell);            /* R:0ADE:1931: O8:16F7, G#20 opaque */
    }
}

int pdos_news_disc_page(PdosMach *m, const PdosPic *disc, int two, const uint8_t *text, const PdosPic *cellpic,
                        const PdosNewsCell *c)
{
    PdosPort *p0 = pdos_mach_port(m, 0);
    PdosPort port;
    NewsRc q;
    ScRc rc;
    if (p0 == NULL) {
        return 0;
    }
    port = *p0;
    port.font = 1u;
    news_rc(&q);
    q.m = m;
    q.disc = disc;
    q.q98 = m->p98 && disc != NULL ? pdos_p98_pic_for(disc) : NULL;
    q.cellpic = cellpic;
    q.cell = c;
    q.two = two != 0;
    if (news_open(&rc, &q, m, &port, 0)) {
        size_t n = text != NULL ? strlen((const char *)text) : 0u;
        q.until = 0x178Cu;
        (void)sc_go(&rc, rc_disc, 0x0ADEu, 0x1740u);               /* the screen black, the picture, its palette */
        memcpy(sc_mem(&rc, D_TEXT), text != NULL ? text : (const uint8_t *)"", n < D_TEXT_MAX ? n : D_TEXT_MAX - 1u);
        sc_setloc(&rc, DISC_TWO, q.two);
        q.until = 0u;
        if (sc_go(&rc, rc_disc, 0x0ADEu, 0x185Fu) == DOSC_WAIT && c != NULL && cellpic != NULL) {
            disc_cell(&q, &port);                                  /* the box drawn, O8:16F7's call */
        }
        sc_end(&rc);
    }
    pdos_surf_dirty(&m->page[0], 0, 0, PDOS_SCR_W, PDOS_SCR_H);
    return 1;
}

/* ---- the run ----------------------------------------------------------------------------------------------------- */
#define NEWS_ROWS 3
typedef struct NewsRun {
    uint8_t kind;                     /* PDOS_NEWS_K_* */
    uint8_t opening;                  /* the scene's dialog not created yet */
    uint8_t on_a;                     /* the newspaper on the A canvas */
    uint8_t drawn;                    /* the scene's page drawn (A surfaces or page 0) */
    uint8_t saved;                    /* page 0 saved in g_save */
    uint8_t in_menu;                  /* the quiz's MenuZ runs */
    uint8_t two;                      /* the discovery's DISCOVR2 */
    uint8_t slogan_dos;               /* the slogan is DOS's section */
    uint8_t final;                    /* the quiz's last screen (CORRECT, INCORRECT or the second question) */
    uint8_t qbg;                      /* the quiz's background ([bp-2], O16:00D5..00E4: 0FDh, 0Fh on EGA) */
    uint8_t nrows;
    uint16_t rows[NEWS_ROWS];         /* the rows made ready, and their readiness before */
    uint8_t was[NEWS_ROWS];
    uint16_t tmpl;
    uint16_t wnd;
    int16_t mode;
    int16_t y0;                       /* the quiz's line under its question ([bp-48h] at O16:0191) */
    uint32_t ordinal;                 /* the newspaper's instance (pdos_fx_start) */
    char pend[PDOS_R_SRC_NAME + 1];   /* the quiz's KING section loaded, not drawn yet ('*' + its name) */
    uint8_t made[MADE_BYTES];         /* bitmaps created while the scene runs */
    uint8_t title[PDOS_NEWS_LINE];    /* the cabinet's title */
    PdosNews n;
} NewsRun;
static NewsRun g;
static PdosSurf g_save;               /* page 0 before the scene (DOS's G#20 save, R:0ADE:0394) */
static PdosSurf g_strip, g_edge, g_box;
static PresentRect g_ar[2];           /* DEF-1: the A elements' rectangles while they are set (pdos_news_a_rects) */
static int g_nar;
static int g_mark;                    /* the scene window's shadow context */
static int16_t g_player = -1;         /* CompleteResearch's player */
static void (*g_log)(void *ctx, const struct PdosLogStep *s);
static void *g_log_ctx;
static PdosTl g_tl;
static PdosTlSession g_tls;
static PdosDac g_target;
static char g_line[512];

static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    memset(&s, 0, sizeof s);
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_FX_FADE;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

void pdos_news_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
    pdos_tl_set_log(&g_tl, fn, ctx);
}

static const char *dos_of(int kind)
{
    switch (kind) {
    case PDOS_NEWS_K_NEWS:
        return "O21:0000";
    case PDOS_NEWS_K_CABINET:
        return "O5:1BA2";
    case PDOS_NEWS_K_DISC:
        return "R:0ADE:1584";
    case PDOS_NEWS_K_QUIZ:
        return "O16:002C";
    default:
        return "-";
    }
}

static void note_drawn(void)
{
    pdos_surf_dirty(&pdos_mn()->page[0], 0, 0, PDOS_SCR_W, PDOS_SCR_H);
    pdos_compose_note_n_drawn();
}

static void save_page0(void)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    if (g_save.px == NULL) {
        pdos_surf_init(&g_save, PDOS_SCR_W, PDOS_SCR_H, 0);
    }
    if (g_save.px != NULL && p0->px != NULL && g_save.stride == p0->stride && g_save.h == p0->h) {
        memcpy(g_save.px, p0->px, (size_t)p0->stride * (size_t)p0->h);
        g.saved = 1u;
    }
}

static void restore_page0(void)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    if (g.saved && g_save.px != NULL && p0->px != NULL) {
        memcpy(p0->px, g_save.px, (size_t)p0->stride * (size_t)p0->h);
        note_drawn();
    }
    g.saved = 0u;
}

static void rows_on(const uint16_t *rows, int n)
{
    int i;
    for (i = 0; i < n && g.nrows < NEWS_ROWS; i++) {
        g.rows[g.nrows] = rows[i];
        g.was[g.nrows] = (uint8_t)pdos_scene_is_ready(rows[i]);
        pdos_scene_set_ready(rows[i], 1);
        g.nrows++;
    }
}

static void rows_off(void)
{
    while (g.nrows > 0u) {
        g.nrows--;
        pdos_scene_set_ready(g.rows[g.nrows], g.was[g.nrows]);
    }
}

static void elems_remove(void)
{
    pdos_compose_elem_remove(PDOS_NEWS_STRIP_ID, PDOS_CV_A);
    pdos_compose_elem_remove(PDOS_NEWS_EDGE_ID, PDOS_CV_A);
    pdos_compose_elem_remove(PDOS_NEWS_BOX_ID, PDOS_CV_A);
    g_nar = 0;
}

/* an N scene from now (page 0 saved first): a running return fade completes (C.9) */
static void n_begin(uint64_t t_us)
{
    if (pdos_fx_return_active()) {
        pdos_fx_return_abandon(&pdos_ma()->dac, t_us);
    }
    save_page0();
}

static void end(uint64_t t_us)
{
    int exit_kind = PDOS_EXIT_NONE;
    if (g.kind == PDOS_NEWS_K_NONE) {
        return;
    }
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_abandon(&g_tl, t_us);               /* the core left: the DAC stays where the fade was */
    }
    if (g.kind == PDOS_NEWS_K_QUIZ && g.final) {
        exit_kind = PDOS_EXIT_1B44;                  /* O16:0021: R:0238:1B44 after the questions */
    }
    if (g.kind != PDOS_NEWS_K_NEWS || !g.on_a) {
        pdos_fx_exit_set(exit_kind);                 /* O21:0417, R:0ADE:03BF (O5:1D10): the screen back, no fade */
    }
    restore_page0();
    rows_off();
    elems_remove();
    if (g.wnd != 0u) {
        pdos_reskin_anchor(g.wnd, PDOS_R_NOANCHOR, 0);
    }
    g_d.ends++;
    log_step("news_end", dos_of(g.kind), exit_kind, t_us);
    memset(&g, 0, sizeof g);
}

/* the stack below the newspaper's rows (101, 119, 25 and the R rows skipped): its top row shows an N scene */
static int n_below(void)
{
    int level;
    for (level = pdos_scene_depth() - 1; level >= 0; level--) {
        const PdosSceneRow *r = pdos_scene_at(level);
        if (r == NULL || r->cls == PDOS_R || r->row == ROW_NEWS || r->row == ROW_CABINET || r->row == ROW_PICTURE) {
            continue;
        }
        return r->cls == PDOS_N && pdos_scene_is_ready(r->row);
    }
    return 0;
}

static int disc_dos(int16_t player, uint8_t *out, size_t cap);

/* ShowNewspaper's entry: the headline is in g_messageText (DGROUP:BA06's counterpart), the mode its argument; a
 * discovery's headline is DOS's sentence (R:0ADE:1584 builds DGROUP:BA06 at 178C..1834 for both of its branches, the
 * newspaper's O21(-1) too) */
static void news_begin(const ObsProbe *p)
{
    static uint8_t raw[PDOS_NEWS_TEXT];
    if (g.kind != PDOS_NEWS_K_NONE) {
        end(p->t_us);                                /* a scene without its end (a lost window): forgotten */
    }
    g.mode = arg16(p, 0u);
    g.kind = (uint8_t)(g.mode == -2 ? PDOS_NEWS_K_CABINET : PDOS_NEWS_K_NEWS);
    g.tmpl = TMPL_NEWS;
    g.opening = 1u;
    g.n.cabinet = (uint8_t)(g.mode == -2);
    (void)rd_text(VA_MESSAGE_TEXT, raw, sizeof raw);
    if (g.kind == PDOS_NEWS_K_NEWS && p->ra == RA_DISC_NEWS && disc_dos(g_player, g.n.headline, sizeof g.n.headline)) {
        g_d.dos_texts++;
    } else {
        (void)fold_lf(raw, sizeof raw, g.n.headline, sizeof g.n.headline);
    }
    (void)reg_str(PDOS_T_NEWS_ORNAMENT, 0u, g.n.orn[0], sizeof g.n.orn[0]);
    (void)reg_str(PDOS_T_NEWS_ORNAMENT, 1u, g.n.orn[1], sizeof g.n.orn[1]);
    if (g.kind == PDOS_NEWS_K_CABINET) {
        static const uint16_t rows[2] = {ROW_CABINET, ROW_PICTURE};
        n_begin(p->t_us);
        (void)pdos_report_portraits();               /* O5:1AF6: the GOVT portraits of the government now (page 2) */
        pdos_dac_copy_range(&pdos_mn()->dac, &pdos_ma()->dac, 0, 255);   /* PDOS_PAL_KEEP: the play palette */
        rows_on(rows, 2);
        g_d.cabinets++;
    } else {
        g.ordinal = pdos_fx_start("newspaper");      /* B11: the torn edge's own generator */
        g.on_a = (uint8_t)!n_below();
        if (!g.on_a) {
            static const uint16_t rows[2] = {ROW_NEWS, ROW_PICTURE};
            n_begin(p->t_us);
            rows_on(rows, 2);                        /* over an N scene: page 0, its palette kept (DOS's) */
        }
        g_d.news++;
    }
    log_step("news", dos_of(g.kind), g.kind == PDOS_NEWS_K_CABINET ? (int32_t)ROW_CABINET : (int32_t)ROW_NEWS,
             p->t_us);
}

static void core_text(const ObsProbe *p, uint8_t *dst, size_t cap)
{
    static uint8_t raw[PDOS_NEWS_TEXT];
    (void)rd_text(arg32(p, 0u), raw, sizeof raw);
    (void)fold_lf(raw, sizeof raw, dst, cap);
}

/* KING.TXT's section `name` ('*' first) with the core's tokens (R:1F4D:0471) and R:1F4D:0000(80) (R:1F4D:044F) into
 * buf; 1, or 0 when the DOS file has no such section */
static int king_section(const char *name, uint8_t *buf, size_t cap)
{
    const uint8_t *sec = NULL;
    uint32_t sl = 0u;
    size_t k;
    char par[PDOS_TOKENS][PDOS_R_SRC_PAR];
    const char *vals[PDOS_TOKENS];
    int i;
    if (cap == 0u || g_q.section(PDOS_F_KING_TXT, name, &sec, &sl) < 0 || sec == NULL) {
        return 0;
    }
    for (k = 0u; k < sl && k + 1u < cap && sec[k] != 0u; k++) {
        buf[k] = sec[k];
    }
    buf[k] = 0u;
    for (i = 0; i < PDOS_TOKENS; i++) {
        uint8_t raw[PDOS_R_SRC_PAR];
        uint8_t fold[PDOS_R_SRC_PAR];
        (void)rd_text(VA_SUBST_PARAMS + (uint32_t)i * PDOS_R_SRC_PAR, raw, sizeof raw);
        (void)pdos_fold(raw, strlen((const char *)raw), fold, sizeof fold);
        memcpy(par[i], fold, sizeof par[i]);
        par[i][sizeof par[i] - 1u] = '\0';
        vals[i] = par[i];
    }
    pdos_tokens(buf, cap, vals);
    pdos_wrap_prepare(buf, cap, KING_COLUMNS);
    return 1;
}

/* the slogan: KING.TXT's section of the core's name (D6fSd's pairing by name; O21:0391..03C2 reads "*NEWS" and a
 * letter); without it the core's text, taken at its DrawCenteredScreenText */
static void news_slogan_load(const ObsProbe *p)
{
    char prefix[8];
    char nm[2 + PDOS_R_SRC_NAME];
    static uint8_t buf[PDOS_NEWS_TEXT];
    size_t k;
    (void)rd_text(arg32(p, 0u), (uint8_t *)prefix, sizeof prefix);
    nm[0] = '*';
    (void)rd_text(arg32(p, 2u), (uint8_t *)nm + 1, sizeof nm - 1u);
    if (pdos_r_src_file(prefix) != PDOS_F_KING_TXT || !king_section(nm, buf, sizeof buf)) {
        return;
    }
    for (k = 0u; buf[k] != 0u && buf[k] != 0x0Au && k + 1u < sizeof g.n.slogan; k++) {
        g.n.slogan[k] = buf[k];                      /* one line (DOS's slogans are one record) */
    }
    while (k > 0u && g.n.slogan[k - 1u] == ' ') {
        k--;                                         /* the record's joining space */
    }
    g.n.slogan[k] = 0u;
    g.slogan_dos = 1u;
    g_d.dos_texts++;
}

/* the press box "Press any key to continue." of R:1D05:0018 at (80, 128) (O21:03E8..03F7) on p (DOS coordinates);
 * framed (an even y) and textured, through the A machine's art pages */
static int news_press(PdosPort *p, int16_t x, int16_t y)
{
    uint8_t press[64];
    if (reg_str(PDOS_T_NEWS_PRESS, 0u, press, sizeof press) == 0u) {
        g_d.unread++;
        return 0;
    }
    return pdos_news_box(pdos_ma(), p, press, 1, x, y, 1, NULL);
}

/* s as w x h DOS pixels of k surface pixels each (k 2: the PC-98 driver's set open, OPT-GFX-PC98-06), made again
 * when its size differs; 1, or 0 without memory */
static int surf_fit(PdosSurf *s, int32_t w, int32_t h, uint8_t k)
{
    if (s->px != NULL && (s->w != (int32_t)k * w || s->h != (int32_t)k * h || pdos_surf_unit(s) != (int32_t)k)) {
        pdos_surf_free(s);
    }
    if (s->px == NULL) {
        pdos_surf_init(s, (int32_t)k * w, (int32_t)k * h, 0);
        s->drv = (uint8_t)(k == 1u);   /* OPT-GFX-EGA-06: DOS's code draws it: the program's driver's rules */
        s->k = k;                      /* OPT-GFX-PC98-06: on k 2 the PC-98 program's colours (16..31) as they are */
    }
    return s->px != NULL;
}

/* the newspaper on the A canvas: the strip, its torn edge and the box drawn into their surfaces (DOS resolution;
 * OPT-GFX-PC98-06: at the PC-98's on its driver, as the play screen's column) */
static void news_draw_a(void)
{
    PdosPort p;
    PdosRand r;
    PdosMenuBox b;
    uint8_t press[64];
    uint8_t unit = (uint8_t)(pdos_shapes98_store() != NULL ? 2u : 1u);
    if (!surf_fit(&g_strip, PDOS_NEWS_W, NEWS_ROWS_H, unit) ||
        !surf_fit(&g_edge, PDOS_NEWS_W, PDOS_NEWS_EDGE_H, unit)) {
        g_d.unread++;
        return;
    }
    p = port_on(&g_strip, 4u);
    (void)pdos_news_draw(&p, &g.n, NULL, NULL);      /* the strip; its torn edge is its own element (transparent) */
    pdos_surf_dirty(&g_strip, 0, 0, g_strip.w, g_strip.h);
    memset(g_edge.px, 0, (size_t)g_edge.stride * (size_t)g_edge.h);
    p = port_on(&g_edge, 1u);
    pdos_fx_rand(&r, "newspaper", g.ordinal);
    pdos_news_edge(&p, g_q.shape(PDOS_SH_NEWS, 0), &r, (int16_t)-NEWS_EDGE_TOP);
    pdos_surf_dirty(&g_edge, 0, 0, g_edge.w, g_edge.h);
    /* the box: its size from the layout at (0, 0), then drawn into its own surface (framed at an even y) */
    if (reg_str(PDOS_T_NEWS_PRESS, 0u, press, sizeof press) > 0u) {
        int16_t xl = 0, xt = 0, xr = 0, xb = 0;
        PdosPort tmp = port_on(unit == 2u ? &g_strip : &pdos_ma()->page[1], 1u);   /* the layout's port (its k) */
        const uint8_t *lp[1];
        size_t k = strlen((const char *)press);
        if (k > 0u && press[k - 1u] == 0x0Au) {
            press[k - 1u] = 0u;
        }
        lp[0] = press;
        memset(&b, 0, sizeof b);
        b.p98 = (uint8_t)(unit == 2u ? PDOS_P98W_PLAY : 0u);      /* as pdos_news_box lays it out */
        (void)pdos_menubox_layout(&b, pdos_ma(), &tmp, lp, 1, 0, 0);
        pdos_menubox_extent(&b, &xl, &xt, &xr, &xb);
        if (xr > xl && xb > xt) {
            if (surf_fit(&g_box, xr - xl, xb - xt, unit)) {
                memset(g_box.px, 0, (size_t)g_box.stride * (size_t)g_box.h);
                p = port_on(&g_box, 1u);
                (void)news_press(&p, (int16_t)-xl, (int16_t)-xt);
                pdos_surf_dirty(&g_box, 0, 0, g_box.w, g_box.h);
            }
        }
    }
    g_d.news_a++;
}

#if CIV_OBSERVER
static int32_t clamp_axis(int32_t v, int32_t size, int32_t canvas)
{
    if (v + size > canvas) {
        v = canvas - size;                           /* B 11.3: moved left or up */
    }
    return v < 0 ? 0 : v;
}

static void elem_put(uint16_t id, PdosSurf *s, int32_t x, int32_t y, int opaque)
{
    PdosElem e;
    memset(&e, 0, sizeof e);
    e.id = id;
    e.canvas = PDOS_CV_A;
    e.s = s;
    e.x = x;
    e.y = y;
    e.k = 2u;
    e.opaque = (uint8_t)(opaque != 0);
    e.visible = 1u;
    e.rgb8 = NULL;                                   /* the play palette (the A canvas's) */
    (void)pdos_compose_elem_set(&e);
}

/* D6fSd's map client (pdos_reskin.c): the map window's client origin (screen = A canvas), 1; 0 none */
static int map_client(int32_t *x, int32_t *y)
{
    int ok = 1;
    uint16_t h = w16q_rd16((vptr_t)VA_MAP_WINDOW_PORT, &ok);
    W16qWnd w;
    if (!ok || h == 0u || !w16q_wnd(h, &w) || strcmp(w.cls, "CIV") != 0 || !w.shown || w.cr.r <= w.cr.l ||
        w.cr.b <= w.cr.t) {
        return 0;
    }
    *x = w.cr.l;
    *y = w.cr.t;
    return 1;
}

/* the window's cover from its show (D6fS-a, pdos_reskin.h): the screen under it now; pdos_reskin closes it at the
 * window's hide or destruction and releases it once the screen beneath is repainted */
static void news_cover(uint16_t hwnd)
{
    int32_t sw = 0, sh = 0;
    const uint8_t *scr = w16q_screen(&sw, &sh);
    W16qWnd w;
    W16Rect all;
    if (scr == NULL || hwnd == 0u || !w16q_wnd(hwnd, &w)) {
        return;
    }
    all.l = 0;
    all.t = 0;
    all.r = (int16_t)sw;
    all.b = (int16_t)sh;
    pdos_r_cover_palette(w16q_system_rgb());
    (void)pdos_r_cover_open(0, hwnd, 0u, &w.wr, scr, sw, &all, sw, sh);
}

/* the A elements with DOS's (0, 0) at canvas (ox, oy), and their rectangles (DEF-1) */
static void place(int32_t ox, int32_t oy)
{
    elem_put(PDOS_NEWS_STRIP_ID, &g_strip, ox, oy, 1);
    elem_put(PDOS_NEWS_EDGE_ID, &g_edge, ox, oy + 2 * NEWS_EDGE_TOP, 0);
    g_ar[0].l = ox;                                  /* the strip with its torn edge */
    g_ar[0].t = oy;
    g_ar[0].r = ox + 2 * PDOS_NEWS_W;
    g_ar[0].b = oy + 2 * (NEWS_EDGE_TOP + PDOS_NEWS_EDGE_H);
    g_nar = 1;
    if (g_box.px != NULL) {
        /* OPT-GFX-PC98-06: the PC-98 box's own size shows (0 is nothing drawn, colours 16..31) */
        elem_put(PDOS_NEWS_BOX_ID, &g_box, ox + 2 * NEWS_BOX_X, oy + 2 * NEWS_BOX_Y,
                 pdos_surf_unit(&g_box) == 1);
        g_ar[1].l = ox + 2 * NEWS_BOX_X;
        g_ar[1].t = oy + 2 * NEWS_BOX_Y;
        g_ar[1].r = g_ar[1].l + 2 * g_box.w / pdos_surf_unit(&g_box);
        g_ar[1].b = g_ar[1].t + 2 * g_box.h / pdos_surf_unit(&g_box);
        g_nar = 2;
    }
}

#endif

void pdos_news_test_place(int32_t ox, int32_t oy)
{
#if CIV_OBSERVER
    if (g.kind == PDOS_NEWS_K_NEWS && g.on_a && g.drawn) {
        place(ox, oy);
    }
#else
    (void)ox;
    (void)oy;
#endif
}

/* the A elements at their places (each core present while the A newspaper shows) */
void pdos_news_present(void)
{
#if CIV_OBSERVER
    int32_t cw = 0, ch = 0;
    int32_t ox = 0, oy = 0, mx = 0, my = 0;
    W16qWnd w;
    if (g.kind != PDOS_NEWS_K_NEWS || !g.on_a || !g.drawn || g.wnd == 0u) {
        return;
    }
    if (w16q_screen(&cw, &ch) == NULL || !w16q_wnd(g.wnd, &w) || !w.shown) {
        return;
    }
    if (map_client(&mx, &my)) {
        pdos_r_dos_place(0, 0, mx, my, &ox, &oy);    /* D6fSd: DOS's (0, 0) from the DOS map view's origin (80, 8) */
    } else {
        ox = w.wr.l;                                  /* B16: the Windows window's top-left */
        oy = w.wr.t;
    }
    ox = clamp_axis(ox, 2 * PDOS_NEWS_W, cw);
    oy = clamp_axis(oy, 2 * (NEWS_EDGE_TOP + PDOS_NEWS_EDGE_H), ch);
    place(ox, oy);
#endif
}

int pdos_news_a_rects(PresentRect *out, int max)
{
    int i;
    for (i = 0; i < g_nar && i < max; i++) {
        out[i] = g_ar[i];
    }
    return i;
}

/* the newspaper's page complete (its CopyPortToWindow): drawn on the A canvas, or on page 0 over an N scene */
static void news_show(uint64_t t_us)
{
    PdosPort p;
    if (g.drawn) {
        return;
    }
    if (!g.slogan_dos) {
        g_d.core_texts++;                            /* no DOS section: the core's slogan */
    }
    g.drawn = 1u;
    if (g.kind == PDOS_NEWS_K_NEWS && g.on_a) {
        news_draw_a();
        pdos_news_present();
    } else {
        PdosRand r;
        p = port_on(&pdos_mn()->page[0], 4u);
        pdos_fx_rand(&r, "newspaper", g.ordinal);
        (void)pdos_news_draw(&p, &g.n, g_q.shape(PDOS_SH_NEWS, 0), &r);
        if (g.kind == PDOS_NEWS_K_CABINET) {
            uint8_t titles[NEWS_PORTRAITS][40];
            int i;
            for (i = 0; i < NEWS_PORTRAITS; i++) {
                (void)reg_str(PDOS_T_REPORT_CAPTIONS, REPORT_CAPTION_FIRST + (uint32_t)i, titles[i], sizeof titles[i]);
            }
            pdos_news_cabinet(pdos_mn(), pdos_ma(), g.title, (const uint8_t (*)[40])titles);
        } else {
            p.font = 1u;
            (void)news_press(&p, NEWS_BOX_X, NEWS_BOX_Y);   /* O21:03F7 */
        }
        note_drawn();
    }
    log_step("news_shown", dos_of(g.kind), (int32_t)g.on_a, t_us);
}

/* ---- the discovery ------------------------------------------------------------------------------------------- */
enum { DP_START = 0, DP_DONE };

/* R:0ADE:197C..1991 on the timeline: the fade to the discovery palette, then its end */
static int disc_prog(PdosTl *tl)
{
    switch (tl->pc) {
    case DP_START:
        tl->pc = DP_DONE;                            /* the fade logs its step ("fade", R:0ADE:198C, 30) */
        pdos_tl_fade(tl, &g_target, DISC_STEPS, "R:0ADE:198C");   /* R:0000:04AA(1Eh, C5BE): 180 frames */
        pdos_tl_tail(tl);
        return 1;
    default:
        g_d.disc_fades++;
        pdos_tl_step(tl, "disc_faded", "R:0ADE:1991", 0);
        return 0;
    }
}

/* the core's message (adjective + " scientists" or " wise men" + its middle + the advance + its end) split: the
 * advance's name and which word; 1, or 0 when the message has another form */
static int disc_parse(const uint8_t *msg, size_t n, const uint8_t *adj, uint8_t *name, size_t cap, int *wise)
{
    uint8_t w1[48], w2[48], mid[64], tail[16];
    size_t la = strlen((const char *)adj), l1, l2, lm, lt, o, k;
    (void)rd_text(DSTR_SCIENTISTS, w1, sizeof w1);
    (void)rd_text(DSTR_WISE, w2, sizeof w2);
    (void)rd_text(DSTR_SECRET, mid, sizeof mid);
    (void)rd_text(DSTR_END, tail, sizeof tail);
    l1 = strlen((const char *)w1);
    l2 = strlen((const char *)w2);
    lm = strlen((const char *)mid);
    lt = strlen((const char *)tail);
    if (la == 0u || l1 == 0u || l2 == 0u || lm == 0u || n < la || memcmp(msg, adj, la) != 0) {
        return 0;
    }
    o = la;
    if (n >= o + l1 && memcmp(msg + o, w1, l1) == 0) {
        *wise = 0;
        o += l1;
    } else if (n >= o + l2 && memcmp(msg + o, w2, l2) == 0) {
        *wise = 1;
        o += l2;
    } else {
        return 0;
    }
    if (n < o + lm + lt || memcmp(msg + o, mid, lm) != 0 || memcmp(msg + n - lt, tail, lt) != 0) {
        return 0;
    }
    o += lm;
    for (k = 0u; o + k < n - lt && k + 1u < cap; k++) {
        name[k] = msg[o + k];
    }
    name[k] = 0u;
    return k > 0u;
}

/* the DOS sentence for the core's message: DOS's words, the core's adjective and advance (DOS's spelling); else the
 * core's text by D6fSc's line rule */
/* DOS's sentence (R:0ADE:178C..1834) from the core's message: 1, or 0 when the message has another form */
static int disc_dos(int16_t player, uint8_t *out, size_t cap)
{
    static uint8_t msg[PDOS_NEWS_TEXT];
    uint8_t adj[40], fadj[64], name[96], fname[128];
    uint8_t w[5][40];
    const uint8_t *wp[5];
    size_t n, dn = 0u;
    const uint8_t *dname;
    int wise = 0;
    int i;
    n = rd_text(VA_MESSAGE_TEXT, msg, sizeof msg);
    adj[0] = 0u;
    if (player >= 0 && player <= 7) {
        (void)rd_text(VA_CIV_ADJECTIVES + 32u * (uint32_t)player, adj, sizeof adj);
    }
    for (i = 0; i < 5; i++) {
        (void)reg_str(PDOS_T_DISCOVERY_TEXTS, (uint32_t)i, w[i], sizeof w[i]);
        wp[i] = w[i];
    }
    if (w[0][0] != 0u && w[1][0] != 0u && w[2][0] != 0u && disc_parse(msg, n, adj, name, sizeof name, &wise)) {
        (void)pdos_fold(adj, strlen((const char *)adj), fadj, sizeof fadj);
        (void)pdos_fold(name, strlen((const char *)name), fname, sizeof fname);
        dname = pdos_r_dos_advance(fname, strlen((const char *)fname), &dn);
        if (dname != NULL && dn > 0u && dn < sizeof fname) {
            memmove(fname, dname, dn);
            fname[dn] = 0u;
        }
        (void)pdos_news_disc_text(fadj, wise, fname, wp, out, cap);
        return 1;
    }
    return 0;
}

static void disc_text(int16_t player, uint8_t *out, size_t cap)
{
    static uint8_t msg[PDOS_NEWS_TEXT];
    static uint8_t fmsg[PDOS_NEWS_TEXT];
    static uint8_t lines[16][PDOS_R_LINE];
    size_t n;
    int i;
    if (disc_dos(player, out, cap)) {
        g_d.dos_texts++;
        return;
    }
    n = rd_text(VA_MESSAGE_TEXT, msg, sizeof msg);
    {
        int nl;
        size_t o = 0u;
        (void)pdos_fold(msg, n, fmsg, sizeof fmsg);
        nl = pdos_r_dos_wrap(fmsg, strlen((const char *)fmsg), 6, lines, 16);
        out[0] = 0u;
        for (i = 0; i < nl; i++) {
            o = put(out, cap, o, lines[i]);
            o = put(out, cap, o, (const uint8_t *)"\n");
        }
        g_d.core_texts++;
    }
}

/* CompleteResearch's GR_DialogOpen(92h + di, ...) entry: the message and g_researchTarget are set; DOS's screen at
 * once (R:0ADE:1738..1931), then the fade on the timeline */
static void disc_begin(const ObsProbe *p)
{
    static const uint16_t rows[2] = {ROW_DISC, ROW_DISC2};
    static uint8_t text[PDOS_NEWS_TEXT];
    const PdosPic *disc;
    const PdosPic *cellpic = NULL;
    PdosNewsCell c;
    uint32_t tl = 0u;
    const uint8_t *tab;
    int ok = 1;
    int16_t adv;
    int cell;
    if (g.kind != PDOS_NEWS_K_NONE) {
        end(p->t_us);
    }
    g.kind = PDOS_NEWS_K_DISC;
    g.tmpl = (uint16_t)arg16(p, 0u);
    g.two = (uint8_t)(g.tmpl == TMPL_DISC + 1u);
    g.opening = 1u;
    n_begin(p->t_us);
    disc = g_q.pic(g.two ? PDOS_F_DISCOVR2_PIC : PDOS_F_DISCOVR1_PIC);
    if (disc == NULL) {
        g_d.pic_missing++;
    }
    disc_text(g_player, text, sizeof text);
    adv = (int16_t)rd16(VA_RESEARCH_TARGET, &ok);
    tab = g_q.tab(PDOS_T_ICONPG_ADVANCE, &tl);
    cell = ok ? pdos_news_cell(tab, tl, adv) : -1;
    memset(&c, 0, sizeof c);
    if (cell_place(cell, g.two ? PLACE_DISC2 : PLACE_DISC, 0, 0, &c)) {
        cellpic = g_q.pic(c.file);
    }
    if (cellpic != NULL) {
        g_d.cells++;
    } else {
        g_d.cell_none++;
    }
    (void)pdos_news_disc_page(pdos_mn(), disc, g.two, text, cellpic, cellpic != NULL ? &c : NULL);
    note_drawn();
    rows_on(rows, 2);
    g.drawn = 1u;
    g_d.discs++;
    log_step("news", dos_of(g.kind), (int32_t)(g.two ? ROW_DISC2 : ROW_DISC), p->t_us);
    if (!pdos_mn()->vga) {
        g_d.disc_ega++;                              /* R:0ADE:1939..193E: on EGA straight to the key wait (1994) */
        return;
    }
    /* R:0ADE:1964..198C: discovr<n>.pal and iconpg1.pal, the fade's target (entries 0..84 the discovr palette's) */
    pdos_recipe_discovery(&g_target, g_q.pic(PDOS_F_ICONPG1_PAL),
                          g_q.pic(g.two ? PDOS_F_DISCOVR2_PAL : PDOS_F_DISCOVR1_PAL));
    pdos_tl_start(&g_tl, PDOS_SEQ_FX_FADE, p->t_us);
}

/* ---- the quiz -------------------------------------------------------------------------------------------------- */
/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.15): the quiz on the PC-98 driver's machine */
static int quiz98(void)
{
    return pdos_mn()->p98 != 0u;
}

int pdos_news_words98(void)
{
    return g.kind == PDOS_NEWS_K_QUIZ && g.in_menu && quiz98() ? (int)PDOS_P98W_QUIZ : 0;
}

/* a part of O16:002C on p: from `from` to the probe `until`, with civ64's texts and KING.TXT's section */
static void quiz_run(PdosPort *p, uint16_t from, uint16_t until, const TextAt *t, int n, const uint8_t *section)
{
    NewsRc q;
    ScRc rc;
    news_rc(&q);
    q.t = t;
    q.n = n;
    q.until = until;
    q.section = section;
    if (!news_open(&rc, &q, pdos_mn(), p, 0)) {
        return;
    }
    rc.bufcap = PDOS_NEWS_TEXT;
    sc_setloc(&rc, QUIZ_BG_AT, g.qbg);
    (void)sc_go(&rc, rc_quiz, SC_DOVL, from);
    if (until == 0x0191u) {
        g.y0 = (int16_t)sc_loc(&rc, QUIZ_LINE_AT);
    }
    sc_end(&rc);
}

/* O16:00D5..00F8: the ground's colour by the driver (on the PC-98's its own, OVL16 1000:0125), the screen in it */
static void quiz_ground(PdosPort *p)
{
    NewsRc q;
    ScRc rc;
    news_rc(&q);
    q.until = 0x0100u;
    if (!news_open(&rc, &q, pdos_mn(), p, 0)) {
        return;
    }
    sc_set(&rc, D_VGA, pdos_mn()->vga != 0);
    rc.c.ax = (uint16_t)QUIZ98_GROUND;
    (void)sc_go(&rc, rc_quiz, SC_DOVL, quiz98() ? 0x00E4u : 0x00D5u);
    g.qbg = (uint8_t)sc_loc(&rc, QUIZ_BG_AT);
    sc_end(&rc);
}

/* O16:026E..0442: the answers' place, the ground filled there */
static void quiz_answers(PdosPort *p, int16_t *x, int16_t *y)
{
    NewsRc q;
    ScRc rc;
    news_rc(&q);
    if (quiz98()) {
        q.menu_x = QUIZ98_MENU_X / 2;
        q.menu_y = g.y0 - QUIZ_LINES_H + (QUIZ98_LINE_H + QUIZ98_MENU_DY) / 2;
    }
    if (!news_open(&rc, &q, pdos_mn(), p, 0)) {
        return;
    }
    sc_setloc(&rc, QUIZ_BG_AT, g.qbg);
    sc_setloc(&rc, QUIZ_LINE_AT, g.y0);
    q.until = 0x0288u;
    (void)sc_go(&rc, rc_quiz, SC_DOVL, 0x026Eu);
    (void)sc_go(&rc, rc_quiz, SC_DOVL, 0x0416u);
    *x = q.a[0];
    *y = q.a[1];
    sc_end(&rc);
}

static void quiz_begin(const ObsProbe *p)
{
    static const uint16_t rows[1] = {ROW_QUIZ};
    static const TextAt none = {0x018Au, NULL, -1};
    PdosPort p0;
    uint8_t iface[48];
    if (g.kind != PDOS_NEWS_K_NONE) {
        end(p->t_us);
    }
    g.kind = PDOS_NEWS_K_QUIZ;
    g.tmpl = TMPL_QUIZ;
    g.opening = 1u;
    n_begin(p->t_us);
    p0 = port_on(&pdos_mn()->page[0], 1u);
    quiz_ground(&p0);
    quiz_run(&p0, 0x0173u, 0x0191u, &none, 1, NULL);              /* the line with no question yet (no text drawn) */
    pdos_dac_copy_range(&pdos_mn()->dac, &pdos_ma()->dac, 0, 255);
    if (quiz98()) {
        const PdosP98Pic *q = pdos_p98_pic("ICONPG1.PIC");       /* OVL16 1000:00EC..00F0: its palette */
        if (q != NULL) {
            pdos_p98_dac(&pdos_mn()->dac, q);
        }
    } else if (pdos_mn()->vga) {                            /* R:1DC4:0484: on EGA R:1DC4:047D returns at once */
        memset(iface, 0, sizeof iface);
        pdos_iface_save(iface, g_q.pic(PDOS_F_SP256_PAL));         /* DGROUP:6B34 (O5:16CA..16F3) */
        pdos_recipe_pedia(&pdos_mn()->dac, g_q.pic(PDOS_F_ICONPG1_PAL), iface);   /* O16:0104: R:1DC4:047D */
    }
    note_drawn();
    rows_on(rows, 1);
    g.drawn = 1u;
    g_d.quizzes++;
    log_step("news", dos_of(g.kind), (int32_t)ROW_QUIZ, p->t_us);
}

/* a core text at the place of the quiz's title, or of its pages */
static void quiz_centred(const ObsProbe *p, int pages)
{
    static uint8_t t[PDOS_NEWS_TEXT];
    PdosPort p0 = port_on(&pdos_mn()->page[0], 1u);
    TextAt ta = {(uint16_t)(pages ? 0x026Bu : 0x0120u), t, quiz98() ? (pages ? QUIZ98_PAGES : QUIZ98_TITLE) : -1};
    p0.bg = g.qbg;
    core_text(p, t, sizeof t);
    quiz_run(&p0, pages ? 0x0257u : 0x010Cu, ta.at, &ta, 1, NULL);
    note_drawn();
}

/* the KING section loaded (QUIZ, QUIZ2: O16:0123..0185 with the two question lines; CORRECT, INCORRECT: O16:045A..0497,
 * 04B5..04F2) drawn at the core's next drawing call */
static void quiz_flush(void)
{
    static uint8_t buf[PDOS_NEWS_TEXT];
    static uint8_t raw[PDOS_NEWS_TEXT];
    PdosPort p0;
    TextAt ta[3];
    int question;
    int correct;
    if (g.pend[0] == '\0') {
        return;
    }
    question = strcmp(g.pend, "*QUIZ") == 0 || strcmp(g.pend, "*QUIZ2") == 0;
    correct = strcmp(g.pend, "*CORRECT") == 0;
    if (!question && !correct && strcmp(g.pend, "*INCORRECT") != 0) {
        g.pend[0] = '\0';
        return;
    }
    p0 = port_on(&pdos_mn()->page[0], 1u);
    p0.bg = g.qbg;
    if (!question || strcmp(g.pend, "*QUIZ2") == 0) {
        g.final = 1u;                                /* an answer, or the second question (O16:0000: the last) */
    }
    if (king_section(g.pend, buf, sizeof buf)) {
        g_d.dos_texts++;
    } else {
        (void)rd_text(VA_MESSAGE_TEXT, raw, sizeof raw);   /* LoadKingText's text: the core's, by its breaks */
        (void)fold_lf(raw, sizeof raw, buf, sizeof buf);
        g_d.core_texts++;
    }
    g_d.quiz_texts++;
    if (question) {
        uint8_t l[2][64];
        (void)reg_str(PDOS_T_QUIZ_TEXTS, 0u, l[0], sizeof l[0]);
        (void)reg_str(PDOS_T_QUIZ_TEXTS, 1u, l[1], sizeof l[1]);
        ta[0].at = 0x0154u;
        ta[0].s = NULL;
        ta[0].colour = quiz98() ? QUIZ98_QUESTION : -1;
        ta[1].at = 0x0170u;
        ta[1].s = l[0];
        ta[2].at = 0x018Au;
        ta[2].s = l[1];
        ta[1].colour = ta[2].colour = quiz98() ? QUIZ98_TITLE : -1;
        quiz_run(&p0, 0x0123u, 0x0191u, ta, 3, buf);
    } else {
        ta[0].at = correct ? 0x049Cu : 0x04F7u;
        ta[0].s = NULL;
        ta[0].colour = quiz98() ? (correct ? QUIZ98_CORRECT : QUIZ98_TITLE) : -1;
        quiz_run(&p0, correct ? 0x045Au : 0x04B5u, ta[0].at, ta, 1, buf);
    }
    note_drawn();
    g.pend[0] = '\0';
}

static void quiz_cell(const ObsProbe *p)
{
    PdosNewsCell c;
    PdosPort p0 = port_on(&pdos_mn()->page[0], 1u);
    uint32_t tl = 0u;
    const uint8_t *tab = g_q.tab(PDOS_T_ICONPG_ADVANCE, &tl);
    const PdosPic *pic = NULL;
    int cell = pdos_news_cell(tab, tl, arg16(p, 0u) - PIC_ADVANCE0);
    int ok = cell_place(cell, PLACE_QUIZ, 0, g.y0, &c);
    if (ok && quiz98()) {                            /* its question is one line: the picture higher, and lower in height */
        c.h = (int16_t)(c.h > QUIZ98_CELL_H / 2 ? QUIZ98_CELL_H / 2 : c.h);
        c.dy = (int16_t)(g.y0 - QUIZ_LINES_H + (QUIZ98_LINE_H + QUIZ98_CELL_DY) / 2 - c.h / 2);
    }
    if (ok) {
        pic = g_q.pic(c.file);
    }
    if (pic == NULL) {
        g_d.cell_none++;
        return;
    }
    pdos_news_cell_draw(&p0, pic, &c);               /* O16:01CE: O8:16F7 */
    g_d.cells++;
    note_drawn();
}

/* the quiz's answers: the core's MenuZ box (pdos_reskin on the N canvas) at DOS's place, over DOS's fill */
static void quiz_menu(void)
{
    PdosPort p0 = port_on(&pdos_mn()->page[0], 1u);
    int16_t x = 0, y = 0;
    quiz_answers(&p0, &x, &y);                       /* O16:042C: the ground under them */
    note_drawn();
    g.in_menu = 1u;
    if (g.wnd != 0u) {                               /* the core's MenuZ runs in the quiz's own dialog (1178:05BE) */
        pdos_reskin_anchor(g.wnd, x, y);             /* O16:0434..0442: frameless */
    }
}

/* the quiz's rows (pdos_reskin_rows_only): "<advance> and <advance>" in DOS's spelling; 0 to keep the core's */
static size_t quiz_row(const char *core, size_t n, uint8_t *out, size_t cap)
{
    static const uint8_t and_w[] = " and ";
    uint8_t f[PDOS_R_LINE * 2];
    size_t fn = pdos_fold((const uint8_t *)core, n, f, sizeof f);
    size_t i;
    for (i = 0u; i + 5u <= fn; i++) {
        if (memcmp(f + i, and_w, 5u) == 0) {
            size_t d1 = 0u, d2 = 0u, o = 0u;
            size_t s1 = 0u;
            const uint8_t *a1;
            const uint8_t *a2;
            while (s1 < i && f[s1] == ' ') {
                s1++;                                /* the core's leading spaces */
            }
            a1 = pdos_r_dos_advance(f + s1, i - s1, &d1);
            a2 = pdos_r_dos_advance(f + i + 5u, fn - i - 5u, &d2);
            if (a1 == NULL || a2 == NULL || d1 + d2 + 6u > cap) {
                return 0u;
            }
            memcpy(out + o, a1, d1);
            o += d1;
            memcpy(out + o, and_w, 5u);
            o += 5u;
            memcpy(out + o, a2, d2);
            o += d2;
            out[o] = 0u;
            return o;
        }
    }
    return 0u;
}

/* ---- the profile's calls ----------------------------------------------------------------------------------------- */
void pdos_news_reset(void)
{
    if (g_q.read == NULL) {
        pdos_news_set_query(NULL);
    }
    memset(&g, 0, sizeof g);
    memset(&g_d, 0, sizeof g_d);
    g_nar = 0;
    g_player = -1;
    pdos_tl_session_init(&g_tls);
    g_tls.fade_measured = 1u;                        /* M4: in play the session's first fade is long past */
    pdos_tl_bind(&g_tl, disc_prog, pdos_mn(), &g_tls, NULL);
    pdos_tl_set_log(&g_tl, g_log, g_log_ctx);
    pdos_reskin_rows_only(RA_QUIZ_MENU, quiz_row);
}

void pdos_news_on_event(const ObsEvent *e)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, e->t_us);
    }
    if (g.kind == PDOS_NEWS_K_NONE) {
        return;
    }
    switch (e->type) {
    case OBS_DLG_CREATE:
        if (g.opening && e->hwnd != 0u && e->u.create.tmpl == g.tmpl) {
            g.wnd = e->hwnd;                         /* the scene's window */
            g.opening = 0u;
        }
        break;
    case OBS_WND_CREATE:
        if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                            /* a recycled handle: the scene's window is gone */
        }
        break;
#if CIV_OBSERVER
    case OBS_WND_SHOW:
        if (e->hwnd != 0u && e->hwnd == g.wnd && g.kind == PDOS_NEWS_K_NEWS && g.on_a) {
            news_cover(e->hwnd);                     /* the Windows newspaper hidden from its show */
        }
        break;
#endif
    case OBS_WND_HIDE:
        if (e->hwnd != 0u && e->hwnd == g.wnd && g.on_a) {
            elems_remove();                          /* O21:0417: the screen back at once */
            g.drawn = 0u;
        }
        break;
    case OBS_WND_DESTROY:
        if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                            /* GR_DialogClose: the key took */
        }
        break;
    case OBS_BITMAP:
        if (e->u.bmp.op == OBS_BMP_CREATE) {
            g.made[e->u.bmp.hbmp >> 3] = (uint8_t)(g.made[e->u.bmp.hbmp >> 3] | (1u << (e->u.bmp.hbmp & 7u)));
        } else if (e->u.bmp.op == OBS_BMP_DELETE) {
            g.made[e->u.bmp.hbmp >> 3] = (uint8_t)(g.made[e->u.bmp.hbmp >> 3] & ~(1u << (e->u.bmp.hbmp & 7u)));
        }
        break;
    default:
        break;
    }
}

static void probe_news(const ObsProbe *p)
{
    switch (p->id) {
    case OBS_P_DrawCenteredScreenText:
        if (p->ra == RA_NEWS_NAME) {
            core_text(p, g.n.name, sizeof g.n.name);
        } else if (p->ra == RA_NEWS_SLOGAN && !g.slogan_dos) {
            core_text(p, g.n.slogan, sizeof g.n.slogan);
        } else if (p->ra == RA_NEWS_CABINET) {
            core_text(p, g.title, sizeof g.title);
        }
        break;
    case OBS_P_DrawScreenText:
        if (p->ra == RA_NEWS_TAG) {
            core_text(p, g.n.tag, sizeof g.n.tag);
        } else if (p->ra == RA_NEWS_PRICE) {
            core_text(p, g.n.price, sizeof g.n.price);
        } else if (p->ra == RA_NEWS_DATE) {
            core_text(p, g.n.date, sizeof g.n.date);
        }
        break;
    case OBS_P_LoadTextResource:
        if (p->ra == RA_NEWS_SLOGAN_LOAD) {
            news_slogan_load(p);
        }
        break;
    case OBS_P_CopyPortToWindow:
        if (p->ra == RA_NEWS_COPY) {
            news_show(p->t_us);
        }
        break;
    default:
        break;
    }
}

static void probe_quiz(const ObsProbe *p)
{
    switch (p->id) {
    case OBS_P_LoadTextResource: {
        char prefix[8];
        quiz_flush();
        (void)rd_text(arg32(p, 0u), (uint8_t *)prefix, sizeof prefix);
        if (pdos_r_src_file(prefix) == PDOS_F_KING_TXT) {
            g.pend[0] = '*';
            (void)rd_text(arg32(p, 2u), (uint8_t *)g.pend + 1, sizeof g.pend - 1u);
        }
        break;
    }
    case OBS_P_DrawCenteredScreenText:
        quiz_flush();
        if (p->ra == RA_QUIZ_TITLE) {
            quiz_centred(p, 0);
        } else if (p->ra == RA_QUIZ_PAGES) {
            quiz_centred(p, 1);
        }
        break;
    case OBS_P_GR_PicRead:
        quiz_flush();
        if (p->ra == RA_QUIZ_PIC) {
            quiz_cell(p);
        }
        break;
    case OBS_P_MenuZ:
        quiz_flush();
        if (p->ra == RA_QUIZ_MENU) {
            quiz_menu();
        }
        break;
    case OBS_P_TextBoxSetup:
    case OBS_P_CopyPortToWindow:
    case OBS_P_WaitForKeyOrClick:
        quiz_flush();
        break;
    default:
        break;
    }
}

void pdos_news_on_probe(const ObsProbe *p)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, p->t_us);
    }
    if (p->phase == OBS_ENTER) {
        switch (p->id) {
        case OBS_P_ShowNewspaper:
            news_begin(p);
            return;
        case OBS_P_CompleteResearch:
            g_player = arg16(p, 0u);                 /* CompleteResearch(player, sourceCiv) */
            return;
        case OBS_P_GR_DialogOpen:
            if (p->ra == RA_DISC_DLG) {
                disc_begin(p);
                return;
            }
            if (p->ra == RA_QUIZ_DLG) {
                quiz_begin(p);
                return;
            }
            break;
        default:
            break;
        }
        if (g.kind == PDOS_NEWS_K_NEWS || g.kind == PDOS_NEWS_K_CABINET) {
            probe_news(p);
        } else if (g.kind == PDOS_NEWS_K_QUIZ) {
            probe_quiz(p);
        }
        return;
    }
    if (p->phase != OBS_EXIT) {
        return;
    }
    switch (p->id) {
    case OBS_P_GR_DialogOpen:
        OBS_AT_EXIT(OBS_P_GR_DialogOpen);
        if (p->ra == RA_DISC_DLG || p->ra == RA_QUIZ_DLG) {
            g.opening = 0u;                          /* its window is known (or never comes) */
        }
        break;
    case OBS_P_MenuZ:
        OBS_AT_EXIT(OBS_P_MenuZ);
        if (g.kind == PDOS_NEWS_K_QUIZ && p->ra == RA_QUIZ_MENU) {
            g.in_menu = 0u;                          /* O16:044D: the pointer hidden again */
        }
        break;
    case OBS_P_ShowNewspaper:
        OBS_AT_EXIT(OBS_P_ShowNewspaper);
        if (g.kind == PDOS_NEWS_K_NEWS || g.kind == PDOS_NEWS_K_CABINET) {
            end(p->t_us);                            /* the window already gone */
        }
        break;
    case OBS_P_AskCivilizationQuizQuestion:
        OBS_AT_EXIT(OBS_P_AskCivilizationQuizQuestion);
        if (g.kind == PDOS_NEWS_K_QUIZ) {
            end(p->t_us);
        }
        break;
    case OBS_P_CompleteResearch:
        OBS_AT_EXIT(OBS_P_CompleteResearch);
        g_player = -1;
        break;
    default:
        break;
    }
}

void pdos_news_advance(uint64_t now_us)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, now_us);
    }
}

int pdos_news_kind(void)
{
    return g.kind;
}

int pdos_news_on_a(void)
{
    return g.kind == PDOS_NEWS_K_NEWS && g.on_a;
}

int pdos_news_waits(void)
{
    return g.kind != PDOS_NEWS_K_NONE && !g.on_a && !g.in_menu && g.wnd != 0u;
}

uint16_t pdos_news_wnd(void)
{
    return g.kind != PDOS_NEWS_K_NONE ? g.wnd : 0u;
}

int pdos_news_pointer_hidden(void)
{
    switch (g.kind) {
    case PDOS_NEWS_K_NEWS:                           /* O21:0018 .. 041C */
    case PDOS_NEWS_K_DISC:                           /* R:0ADE:1584 .. 19A7 (shown after the wait) */
        return 1;
    case PDOS_NEWS_K_QUIZ:
        return !g.in_menu;                           /* O16:0411 shows it for the answers only, O16:044D hides it */
    default:
        return 0;                                    /* New Cabinet: shown for its wait (O5:1D01..1D08) */
    }
}

int pdos_news_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res,
                    void **sctx)
{
    int32_t w = pdos_shadow_logical_size(dev_w);
    int32_t h = pdos_shadow_logical_size(dev_h);
    if (rule_set != PDOS_RS_DOS || g.kind == PDOS_NEWS_K_NONE || key == 0u) {
        return 0;
    }
    if (kind == PDOS_SK_WINDOW && key == g.wnd) {
        *sctx = &g_mark;
        res->res = PDOS_RES_LOGICAL;
        res->w = w < 1 ? 1 : w;
        res->h = h < 1 ? 1 : h;
        return 1;
    }
    if (kind == PDOS_SK_BITMAP && (g.made[key >> 3] & (uint8_t)(1u << (key & 7u))) != 0u) {
        g_d.declined++;                              /* a bitmap the scene made: page 0 holds DOS's screen */
        return -1;
    }
    return 0;
}

int pdos_news_owns(PdosShadow *s)
{
    return s != NULL && pdos_shadow_ctx(s) == (void *)&g_mark;
}

void pdos_news_absorb(void)
{
    g_d.absorbed++;
}

const PdosNewsDiag *pdos_news_diag(void)
{
    return &g_d;
}

static size_t line_field(size_t a, const char *name, uint32_t v)
{
    char digits[10];
    size_t n = 0u;
    if (a + 1u < sizeof g_line) {
        g_line[a++] = ' ';
    }
    while (*name != '\0' && a + 1u < sizeof g_line) {
        g_line[a++] = *name++;
    }
    if (a + 1u < sizeof g_line) {
        g_line[a++] = ' ';
    }
    do {
        digits[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < sizeof digits);
    while (n > 0u && a + 1u < sizeof g_line) {
        g_line[a++] = digits[--n];
    }
    g_line[a] = '\0';
    return a;
}

const char *pdos_news_diag_line(void)
{
    size_t a = 4u;
    memcpy(g_line, "news", 5u);
    a = line_field(a, "news", g_d.news);
    a = line_field(a, "news_a", g_d.news_a);
    a = line_field(a, "cabinets", g_d.cabinets);
    a = line_field(a, "cabinet98_portraits", g_d.cabinet98_portraits);
    a = line_field(a, "discs", g_d.discs);
    a = line_field(a, "disc_fades", g_d.disc_fades);
    a = line_field(a, "disc_ega", g_d.disc_ega);
    a = line_field(a, "quizzes", g_d.quizzes);
    a = line_field(a, "quiz_texts", g_d.quiz_texts);
    a = line_field(a, "dos_texts", g_d.dos_texts);
    a = line_field(a, "core_texts", g_d.core_texts);
    a = line_field(a, "cells", g_d.cells);
    a = line_field(a, "cell_none", g_d.cell_none);
    a = line_field(a, "pic_missing", g_d.pic_missing);
    a = line_field(a, "ends", g_d.ends);
    a = line_field(a, "absorbed", g_d.absorbed);
    a = line_field(a, "declined", g_d.declined);
    (void)line_field(a, "unread", g_d.unread);
    return g_line;
}
