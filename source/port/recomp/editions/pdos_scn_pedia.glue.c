/*
 * pdos_scn_pedia.glue.c - the DOS Civilopedia (pdos_scn_pedia.h; extension D7h).  Portable C.
 *
 * This is civ64's own part: the scene's session, the core's state read through the query, the pairing with the core's
 * lists, the programs' words filled from both, the programs' calls (pictures, cells, sprites, fills, texts) turned into
 * civ64's drawing.  What the index lists and where, what a click means, what a page shows, where and in which colours,
 * and the details' lines are the programs' own code, recompiled from the builder's copies: overlay 8 of the DOS CIV.EXE
 * (O8) and overlay 10 of the PC-98's (OVL10; recomp/editions16.py, pdos_scn_pedia.spec.py).
 *
 * The programs have a memory of their own, made at the first use: the drawing they call may run other recompiled
 * routines.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_p98st.h"
#include "pdos_pal.h"
#include "pdos_rdlg.h"
#include "pdos_registry.h"
#include "pdos_scene.h"
#include "pdos_scn_pedia.h"
#include "pdos_shadow.h"
#include "pdos_shapes.h"
#include "pdos_shapes98.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_rc.h"

/* without an edition its routines end at once and its tables are empty */
#define NO_PROGRAM(name)        \
    static int name(DosCpu *c)  \
    {                           \
        (void)c;                \
        return DOSC_LOST;       \
    }
#ifdef CIV_NO_DOS
static const uint8_t g_texts[1] = {0u};
NO_PROGRAM(rc_pedia)
NO_PROGRAM(rc_pedia_icon)
#endif
#ifdef CIV_NO_PC98
static const uint8_t g_texts98[1] = {0u};
NO_PROGRAM(rc_pedia98)
NO_PROGRAM(rc_pedia98r)
#endif
#ifdef _MSC_VER
#pragma optimize("", off)                   /* long functions: cl /O2 is slow on them */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif

/* the scene rows (DOS-PROFILE.md 1.2, 1.3, 1.5) */
#define ROW_ENTRY_DLG 11u                   /* dialog 130 of ShowCivilopediaEntry (GR_DialogOpen 1020:0045) */
#define ROW_SECTION 79u                     /* ShowCivilopediaSection 1068:0295 (rows 80..84 name its sections) */
#define ROW_ENTRY 99u                       /* ShowCivilopediaEntry 1020:0000 */
#define TMPL_PEDIA 130u                     /* the list's dialog (RunListBoxDialog 1098:1909) and the entry's */
#define ID_LIST 103u                        /* RunListBoxDialog's LISTBOX (CreateWindow 1098:1AB5) */
#define ID_OK 101u                          /* dialog 130's OK (65h, BS_DEFPUSHBUTTON; Exit is 102) */

/* the core's call sites and globals (claude/src; core/gen/civ_layout.h) */
#define RA_PROD_HELP 0x11701C69u            /* ShowCivilopediaEntry at 1170:1C64: the production list's help */
#define RA_PAGE_B 0x10681B4Eu               /* ShowPediaEntry's CopyPortToWindow of page B, 1068:1B49 */
#define VA_OPTIONS 0x12D00064u              /* g_gameOptions (u16) */
#define OPT_TEXT 0x40u                      /* its Civilopedia text bit (DOS DGROUP:19C0 bit 40h, O8:0846) */
#define VA_HUMAN 0x12D84300u                /* g_humanPlayer */
#define VA_ADV_SOURCE 0x12D836B0u           /* g_advanceSource[8][72] (int8) */
#define ADV_SOURCE_STRIDE 72u
#define VA_PLURAL 0x12D802DAu               /* g_civPluralNames[8][32] */
#define PLURAL_STRIDE 32u
#define VA_SECTION_IDS 0x12880000u          /* g_pediaSectionIds[5] */
#define VA_SECTION_ENDS 0x1288000Au         /* g_pediaSectionEnds[5] */
#define VA_ENTRY_COUNT 0x12880014u          /* g_pediaEntryCount */
#define VA_ITEMS_COPY 0x14205222u           /* g_pediaItemsCopy: a far pointer to the original list's far strings */
#define VA_PEDIA_PORT 0x142051DCu           /* g_pediaPort (a GrPort) */
#define OF_PORT_BITMAP 0x1Au                /* a GrPort's graf hBitmap (pdos_shadow.h, D6a) */
#define EFFECT "border"                     /* B 9.3: the ornamental border's tile choice (R:0866:260E) */
#define VA_KNOWN_ADV 0x12D83F0Eu            /* g_civKnownAdvances[8][5] (words) */

/* the DOS records (FORMATS 6; OFFSETS.md ADVANCE_NAMES, IMPR_RECORDS, UNIT_RECORDS, TERRAIN_RECORDS, TERRAIN_RULES): their
 * sizes, their names' room, their numbers, and the offsets of the advance each needs */
#define ADV_SIZE 0x16
#define ADV_NAME 0x14
#define ADV_P1 0x14
#define ADV_P2 0x15
#define ADV_COUNT 72
#define IMPR_SIZE 0x1E                      /* item 1 is the first */
#define IMPR_NAME 0x18
#define IMPR_REQ 0x1C
#define IMPR_LAST 45
#define UNIT_SIZE 0x22
#define UNIT_NAME 0x10
#define UNIT_REQ 0x20
#define UNIT_COUNT 28
#define TERR_SIZE 0x13
#define TERR_NAME 0x0C
#define TERR_RECORDS 24
#define RULE_SIZE 0x0C
/* those strings of PEDIA_TEXTS (DGROUP:3C8E..3FA2, 72 consecutive) that the glue names */
enum { T_FIRST = 0, T_LAST = 5, T_STAR = 20, T_TWO = 21 };
#define IX_FONT 1                           /* the play port's font (inferred) */

/* ---- the queries ------------------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

static int def_lb_count(uint16_t lb)
{
    return w16q_lb_count(lb);
}

static int def_lb_item(uint16_t lb, int i, char *buf, int max)
{
    return w16q_lb_item(lb, i, buf, max);
}

static uint16_t def_active(void)
{
    return w16q_active();
}

static int def_a_size(int32_t *w, int32_t *h)      /* extension D7h2 */
{
    return w16q_screen(w, h) != NULL;
}

/* the window's class is `name` (upper case; Win16 class names compare without case) */
static int cls_is(const W16qWnd *w, const char *name)
{
    size_t i;
    for (i = 0; name[i] != '\0'; i++) {
        char c = w->cls[i];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        if (c != name[i]) {
            return 0;
        }
    }
    return w->cls[i] == '\0';
}

static uint16_t def_list_box(uint16_t dlg)
{
    uint16_t h;
    int n = 0;
    if (dlg == 0u) {
        return 0u;
    }
    for (h = w16q_wnd_first(dlg); h != 0u && n < 64; h = w16q_wnd_next(h), n++) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == ID_LIST && cls_is(&w, "LISTBOX")) {
            return h;
        }
    }
    return 0u;
}

static int def_focus_ok(uint16_t dlg)
{
    W16qWnd w;
    uint16_t h = w16q_focus();
    return dlg != 0u && h != 0u && w16q_wnd(h, &w) && w.parent == dlg && w.id == ID_OK && cls_is(&w, "BUTTON");
}
#else
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static int def_a_size(int32_t *w, int32_t *h)      /* extension D7h2 */
{
    (void)w;
    (void)h;
    return 0;
}

static int def_lb_count(uint16_t lb)
{
    (void)lb;
    return -1;
}

static int def_lb_item(uint16_t lb, int i, char *buf, int max)
{
    (void)lb;
    (void)i;
    if (buf != NULL && max > 0) {
        buf[0] = '\0';
    }
    return -1;
}

static uint16_t def_active(void)
{
    return 0u;
}

static uint16_t def_list_box(uint16_t dlg)
{
    (void)dlg;
    return 0u;
}

static int def_focus_ok(uint16_t dlg)
{
    (void)dlg;
    return 0;
}
#endif

static const PdosPic *def_pic(int file)
{
    return pdos_assets_status() == PDOS_OK ? pdos_pic(file) : NULL;
}

static const uint8_t *def_tab(int table, uint32_t *len)
{
    *len = 0u;
    return pdos_assets_status() == PDOS_OK ? pdos_table(table, len) : NULL;
}

static const uint8_t *def_str(int table, uint32_t i, uint32_t *len)
{
    *len = 0u;
    return pdos_assets_status() == PDOS_OK ? pdos_table_str(table, i, len) : NULL;
}

static int def_section(int file, const char *name, const uint8_t **text, uint32_t *len)
{
    if (pdos_assets_status() != PDOS_OK) {
        return -1;
    }
    return pdos_text_section(file, name, text, len);
}

static const PdosShape *def_shape(int family, int index)
{
    return pdos_shape(family, index);
}

static PdosPediaQ g_q = {def_read,     def_pic,     def_tab,    def_str,      def_section, def_shape,
                         def_lb_count, def_lb_item, def_active, def_list_box, def_focus_ok, def_a_size};

void pdos_pedia_set_query(const PdosPediaQ *q)
{
    g_q.read = def_read;
    g_q.pic = def_pic;
    g_q.tab = def_tab;
    g_q.str = def_str;
    g_q.section = def_section;
    g_q.shape = def_shape;
    g_q.lb_count = def_lb_count;
    g_q.lb_item = def_lb_item;
    g_q.active = def_active;
    g_q.list_box = def_list_box;
    g_q.focus_ok = def_focus_ok;
    g_q.a_size = def_a_size;
    if (q == NULL) {
        return;
    }
    if (q->read != NULL) {
        g_q.read = q->read;
    }
    if (q->pic != NULL) {
        g_q.pic = q->pic;
    }
    if (q->tab != NULL) {
        g_q.tab = q->tab;
    }
    if (q->str != NULL) {
        g_q.str = q->str;
    }
    if (q->section != NULL) {
        g_q.section = q->section;
    }
    if (q->shape != NULL) {
        g_q.shape = q->shape;
    }
    if (q->lb_count != NULL) {
        g_q.lb_count = q->lb_count;
    }
    if (q->lb_item != NULL) {
        g_q.lb_item = q->lb_item;
    }
    if (q->a_size != NULL) {
        g_q.a_size = q->a_size;
    }
    if (q->active != NULL) {
        g_q.active = q->active;
    }
    if (q->list_box != NULL) {
        g_q.list_box = q->list_box;
    }
    if (q->focus_ok != NULL) {
        g_q.focus_ok = q->focus_ok;
    }
}

/* ---- state ------------------------------------------------------------------------------------------------------- */
static struct {
    uint8_t section;                        /* in ShowCivilopediaSection */
    int8_t sec_cat;                         /* its DOS category (-1 the complete index) */
    uint8_t index;                          /* the index drawn (row 79 ready) */
    int16_t start;                          /* O8:0000's [bp-4] */
    uint8_t entry;                          /* in ShowCivilopediaEntry */
    uint8_t nopic;                          /* its call from the production list's help (DGROUP:3C62) */
    uint8_t below_n;                        /* the N frame presented at its entry */
    uint8_t hold_n;                         /* extension D7h3: rows 11 and 99 ready from the entry on */
    uint8_t drew;                           /* an entry page drawn in it (the snapshot to restore) */
    uint8_t in_page;                        /* in ShowPediaEntry (its port's bitmap claimed) */
    uint8_t page;                           /* an entry page shown (ShowPediaEntry's span) */
    uint8_t b_drawn;                        /* its page B drawn */
    uint8_t turn;                           /* a terrain's page A over the core's single wait */
    uint8_t ready79, ready11, ready99;      /* the rows' readiness before (restored at the end) */
    uint8_t rows79, rows_entry;             /* set by this module */
    uint16_t list_dlg;                      /* the section's dialog 130 */
    uint16_t entry_dlg;                     /* ShowCivilopediaEntry's dialog 130 */
    uint16_t bmp;                           /* the pedia port's bitmap, 0 none */
    PdosPediaIdx ix;
    PdosPediaPage pg;
} g;
static PdosPediaDiag g_d;
static PdosPediaData g_data;
static uint8_t g_body[PDOS_PEDIA_BODY];
static PdosPediaLine g_lines[PDOS_PEDIA_LINES];
static uint8_t g_snap[4u * PDOS_PAGE_BYTES];          /* OPT-GFX-PC98-05: room for the PC-98 driver's page */
static PdosDac g_snap_dac;
/* extension D7h2: the entry page's covers (PDOS_PEDIA_COVER_N_ID / _A_ID) */
static struct {
    PdosSurf n;                                      /* the page, 320 x 200 */
    PdosSurf a;                                      /* the A canvas at 1x: the page centred, index 0 around it */
    uint8_t rgb[768];                                /* the page's palette for the A element */
    uint32_t gen;
    uint8_t on;
} g_cov;
static char g_line[512];
static void (*g_log)(void *ctx, const struct PdosLogStep *s);
static void *g_log_ctx;
static uint8_t g_mark;                      /* the claimed shadows' context */

static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;        /* no timeline of its own (TS): a probe step, as the leader's */
    s.frame = 0u;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

/* ---- reads ------------------------------------------------------------------------------------------------------- */
static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static uint8_t rd8(uint32_t vptr, int *ok)
{
    uint8_t b = 0u;
    if (g_q.read(vptr, &b, 1u) != 1u) {
        *ok = 0;
        return 0u;
    }
    return b;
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

static uint32_t rd32(uint32_t vptr, int *ok)
{
    uint32_t lo = rd16(vptr, ok);
    uint32_t hi = rd16(at(vptr, 2u), ok);
    return lo | (hi << 16);
}

static int16_t arg16(const ObsProbe *p, unsigned i, int *ok)
{
    return (int16_t)rd16(at(p->arg_base, 2u * i), ok);
}

/* a zero-ended string of the emulation into buf (cap bytes, cut): 1, or 0 unread */
static int rd_str(uint32_t vptr, char *buf, size_t cap)
{
    uint32_t n = g_q.read(vptr, buf, (uint32_t)(cap - 1u));
    if (n == 0u) {
        buf[0] = '\0';
        return 0;
    }
    buf[n] = '\0';
    return 1;
}

/* ---- strings ----------------------------------------------------------------------------------------------------- */
static size_t cat_s(uint8_t *dst, size_t at_, size_t cap, const uint8_t *s)
{
    if (s == NULL) {
        return at_;
    }
    while (*s != 0u && at_ + 1u < cap) {
        dst[at_++] = *s++;
    }
    dst[at_] = 0u;
    return at_;
}

/* R:2045:1F6A(v, buf, 10): the decimal digits of a signed 16-bit value */
static size_t cat_i(uint8_t *dst, size_t at_, size_t cap, int v)
{
    uint8_t digits[8];
    int n = 0;
    int32_t u = (int32_t)(int16_t)v;
    if (u < 0) {
        if (at_ + 1u < cap) {
            dst[at_++] = (uint8_t)'-';
        }
        u = -u;
    }
    do {
        digits[n++] = (uint8_t)('0' + (int)(u % 10));
        u /= 10;
    } while (u != 0 && n < (int)sizeof digits);
    while (n > 0 && at_ + 1u < cap) {
        dst[at_++] = digits[--n];
    }
    dst[at_] = 0u;
    return at_;
}

static const uint8_t *txt(const PdosPediaData *d, int i)
{
    return (d != NULL && i >= 0 && i < PDOS_PEDIA_TEXTS) ? d->text[i] : NULL;
}

int pdos_pedia_stricmp(const uint8_t *a, const uint8_t *b)
{
    for (;; a++, b++) {
        int ca = *a;
        int cb = *b;
        if (ca >= 'A' && ca <= 'Z') {
            ca += 'a' - 'A';                         /* R:2045:2909..2923: A..Z folded to a..z */
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb += 'a' - 'A';
        }
        if (ca != cb) {
            return ca - cb;
        }
        if (ca == 0) {
            return 0;
        }
    }
}

/* R:2045:298A: a..z upper-cased */
static void upper(uint8_t *s)
{
    for (; *s != 0u; s++) {
        if (*s >= 'a' && *s <= 'z') {
            *s = (uint8_t)(*s - ('a' - 'A'));
        }
    }
}

/* ---- the data ---------------------------------------------------------------------------------------------------- */
static const uint8_t *record(const PdosPediaData *d, int cat, int item, size_t *name_max)
{
    switch (cat) {
    case 0:
        if (d->adv != NULL && item >= 0 && item < ADV_COUNT && (uint32_t)(item + 1) * ADV_SIZE <= d->adv_len) {
            *name_max = ADV_NAME;
            return d->adv + (size_t)item * ADV_SIZE;
        }
        break;
    case 1:
        if (d->impr != NULL && item >= 1 && item <= IMPR_LAST && (uint32_t)item * IMPR_SIZE <= d->impr_len) {
            *name_max = IMPR_NAME;
            return d->impr + (size_t)(item - 1) * IMPR_SIZE;
        }
        break;
    case 2:
        if (d->unit != NULL && item >= 0 && item < UNIT_COUNT && (uint32_t)(item + 1) * UNIT_SIZE <= d->unit_len) {
            *name_max = UNIT_NAME;
            return d->unit + (size_t)item * UNIT_SIZE;
        }
        break;
    case 3:
        if (d->terr != NULL && item >= 0 && item < TERR_RECORDS && (uint32_t)(item + 1) * TERR_SIZE <= d->terr_len) {
            *name_max = TERR_NAME;
            return d->terr + (size_t)item * TERR_SIZE;
        }
        break;
    default:
        break;
    }
    return NULL;
}

int pdos_pedia_name(const PdosPediaData *d, int cat, int item, uint8_t *out, size_t cap)
{
    const uint8_t *r;
    size_t max = 0u;
    size_t n = 0u;
    if (cap == 0u) {
        return 0;
    }
    out[0] = 0u;
    if (d == NULL) {
        return 0;
    }
    if (cat == 4) {
        const uint8_t *s = item >= 0 && item < PDOS_PEDIA_CONCEPTS ? d->concept[item] : NULL;
        if (s == NULL) {
            return 0;
        }
        (void)cat_s(out, 0u, cap, s);
        return 1;
    }
    r = record(d, cat, item, &max);
    if (r == NULL) {
        return 0;                                    /* DGROUP:04C4 for advance -1: the empty string */
    }
    while (n < max && r[n] != 0u && n + 1u < cap) {
        out[n] = r[n];
        n++;
    }
    out[n] = 0u;
    return 1;
}

static void port0(PdosMach *m, PdosPort *p)
{
    const PdosPort *mp = pdos_mach_port(m, 0);
    if (mp != NULL) {
        *p = *mp;
    } else {
        pdos_port_init(p, &m->page[0], 1);
    }
}

typedef struct Lines {
    PdosPediaLine *out;
    int max, n;
} Lines;

static PdosPediaLine *add(Lines *l, int kind, int x, int y, int colour, int arg)
{
    PdosPediaLine *e;
    if (l->n >= l->max) {
        return NULL;
    }
    e = &l->out[l->n++];
    memset(e, 0, sizeof *e);
    e->kind = (uint8_t)kind;
    e->x = (int16_t)x;
    e->y = (int16_t)y;
    e->colour = (uint8_t)colour;
    e->arg = (int16_t)arg;
    return e;
}

static void add_text(Lines *l, int kind, int x, int y, int colour, const uint8_t *s)
{
    PdosPediaLine *e = add(l, kind, x, y, colour, 0);
    if (e != NULL) {
        (void)cat_s(e->text, 0u, sizeof e->text, s);
    }
}

/* a rectangle of a picture (as R:1FA1:0254 wrote it to page 1 from row 0) onto port p at (dx, dy): G#20 (opaque) or,
 * transparent, a G#2 cut drawn by G#32 (colour 0 not drawn); clipped to the picture and the surface.
 * OPT-GFX-EGA-05: on EGA page 1 holds the picture through its E0 table, and EGA colour 0 is transparent */
static void copy_pic(PdosPort *p, const PdosPic *pic, int sx, int sy, int w, int h, int dx, int dy, int transparent)
{
    PdosSurf *s = p->s;
    int r, c;
    int ega;
    if (pic == NULL || pic->px == NULL || s == NULL || w <= 0 || h <= 0) {
        return;
    }
    ega = pdos_surf_ega(s) != NULL;
    dx += p->ox;
    dy += p->oy;
    for (r = 0; r < h; r++) {
        int py = sy + r;
        int ty = dy + r;
        if (py < 0 || py >= (int)pic->h || ty < 0 || ty >= s->h) {
            continue;
        }
        for (c = 0; c < w; c++) {
            int px = sx + c;
            int tx = dx + c;
            uint8_t v;
            if (px < 0 || px >= (int)pic->w || tx < 0 || tx >= s->w) {
                continue;
            }
            v = pic->px[(size_t)py * pic->w + (size_t)px];
            if (ega) {
                v = pdos_ega_pic_px(pic, v, px, py);
            }
            if (!transparent || v != 0u) {
                s->px[(size_t)ty * (size_t)s->stride + (size_t)tx] = v;
            }
        }
    }
    pdos_surf_dirty(s, dx < 0 ? 0 : dx, dy < 0 ? 0 : dy, dx + w, dy + h);
}

/* 1000:19FA's CopyRect 10DC:0255: the cell of the 640 x 400 picture at PC-98 pixel (c->dx, c->dy) of p */
static void copy98(PdosPort *p, const PdosP98Pic *pic, const PdosPediaCell *c)
{
    PdosSurf *s = p->s;
    int r, k;
    if (s == NULL || s->px == NULL || pic->px == NULL || c->w <= 0 || c->h <= 0) {
        return;
    }
    for (r = 0; r < c->h; r++) {
        int sy = c->sy + r;
        int ty = p->oy + c->dy + r;
        if (sy < 0 || sy >= (int)PDOS_P98_HEIGHT || ty < 0 || ty >= s->h) {
            continue;
        }
        for (k = 0; k < c->w; k++) {
            int sx = c->sx + k;
            int tx = p->ox + c->dx + k;
            if (sx < 0 || sx >= (int)PDOS_P98_WIDTH || tx < 0 || tx >= s->w) {
                continue;
            }
            s->px[(size_t)ty * (size_t)s->stride + (size_t)tx] = pic->px[(size_t)sy * PDOS_P98_WIDTH + (size_t)sx];
        }
    }
    pdos_surf_dirty(s, p->ox + c->dx, p->oy + c->dy, p->ox + c->dx + c->w, p->oy + c->dy + c->h);
}

/* the section `key` of BLURB<cat>.TXT into g_body (R:1F4D:01AD; empty when absent): 1 found */
static int body(int cat, const uint8_t *key)
{
    static const int files[PDOS_PEDIA_CATS] = {PDOS_F_BLURB0_TXT, PDOS_F_BLURB1_TXT, PDOS_F_BLURB2_TXT,
                                               PDOS_F_BLURB3_TXT, PDOS_F_BLURB4_TXT};
    const uint8_t *t = NULL;
    uint32_t len = 0u;
    g_body[0] = 0u;                                  /* O8:0833, 08AC */
    if (cat < 0 || cat >= PDOS_PEDIA_CATS || g_q.section(files[cat], (const char *)key, &t, &len) < 0 ||
        t == NULL) {
        return 0;
    }
    if (len >= sizeof g_body) {
        len = (uint32_t)(sizeof g_body - 1u);
    }
    memcpy(g_body, t, len);
    g_body[len] = 0u;
    return 1;
}

/* ---- the programs' machine ---------------------------------------------------------------------------------------- */
#define DS PDOS_RC_DS
#define DS98 0x5000u                        /* the PC-98's DGROUP (any free segment) */
#define OVL 0x2374u                         /* editions16.py: the overlays' segments */
#define OVL98 0x1E00u
#define BP 0xFC00u                          /* the frame of a run that starts inside a routine; stack and DGROUP are one */
#define SP 0xFB00u
#define SEG_ITEM 0xA000u                    /* the segments behind DGROUP:641A..6420 (the PC-98's 74F0..74F6) */
#define SEG_CAT 0xB000u
#define SEG_SOURCE 0xC000u
#define SEG_CELL 0xD000u
#define PORT_0 0xF000u                      /* the port record the glue keeps in DGROUP; its font */
#define PORT_FONT (PORT_0 + 0x10u)
#define PAGE_1 0xF020u
#define HEAP 0xE800u                        /* room for the concepts' names and a civilization's */
#define HEAP_STEP 0x20u
#define H_CUT 0x7FFFu                       /* a handle: the improvement's cut; else 1 + a shape of D4CE */
#define NAME_ROOM 23                        /* the longest name the programs' frames hold */

/* DOS's DGROUP */
#define G_PORT 0x00AAu
#define G_TERR 0x0282u
#define G_RULES 0x044Au
#define G_ADV 0x04DAu
#define G_IMPR 0x0BB8u                      /* item 1's */
#define G_UNIT 0x112Au
#define G_CIVS 0x1992u                      /* the civilizations' names */
#define G_OPTIONS 0x19C0u
#define G_PAGE1 0x19D4u
#define G_PAGE2 0x19E8u
#define G_MOUSE 0x1A3Cu
#define G_NOPIC 0x3C62u
#define G_CONCEPTS 0x3C64u
#define G_TEXTS 0x3C8Eu
#define G_ITEMS 0x641Au
#define G_CATS 0x641Cu
#define G_SOURCES 0x641Eu
#define G_CELLS 0x6420u
#define G_MORE 0x6808u
#define G_TEXT 0xBA06u                      /* the text buffer */
#define G_VGA 0xD762u
#define G_SHAPES 0xD4CEu
#define G_HUMAN 0xD7EEu
#define G_BUTTON 0xDB3Au
#define G_CX 0xDB3Cu
#define G_CY 0xDB3Eu
#define G_MODE 0xE17Cu
#define OF_ITEMS 0x1C80u
#define OF_CATS 0x36FCu
#define OF_SOURCES 0x1D48u
/* O8:0066's locals (its arguments: the first entry, the category) */
#define ARG_0 (BP + 6u)
#define ARG_1 (BP + 8u)
#define X_COUNT (BP - 0x58u)
#define X_ENTRY (BP - 0x56u)
#define X_ROW (BP - 0x50u)                  /* or y */
#define X_COL (BP - 0x4Eu)                  /* or x */
#define X_NAME (BP - 0x32u)
#define X_WIDTH (BP - 0x1Au)
/* O8:062A's (its arguments: the item, the category) */
#define P_CENTRE (BP - 0x32u)
#define P_KEY (BP - 0x2Cu)
#define P_Y (BP - 0x0Cu)
#define P_GROUND (BP - 2u)

/* the PC-98's DGROUP */
#define Q_PAGE1 0x1ACCu
#define Q_MOUSE 0x1B0Eu
#define Q_PORT 0x1BE6u
#define Q_CONCEPTS 0x3C6Cu
#define Q_TEXTS 0x3C78u
#define Q_CELLS 0x74F6u
#define Q_MORE 0x7912u
#define Q_C_NAME 0x7BE2u
#define Q_TEXT 0xA3EAu                      /* the text buffer */
#define Q_C_TEXT 0xBBF0u
#define Q_C_GROUND 0xC330u
#define Q_BUTTON 0xC332u
#define Q_CX 0xC334u
#define Q_CY 0xC336u
#define Q_PICTURES 0xC6D2u
/* OVL10 1000:007C's locals */
#define Y_COUNT (BP - 0x64u)
#define Y_ENTRY (BP - 0x62u)
#define Y_ROW (BP - 0x5Cu)
#define Y_COL (BP - 0x5Au)
#define Y_WIDTH (BP - 0x1Cu)
#define Y_NAME (BP - 0x1Au)
/* 1000:0628's */
#define R_CENTRE (BP - 0x54u)
#define R_Y (BP - 0x2Cu)
#define R_NAME (BP - 0x26u)

enum {
    M_RULE = 0,                             /* ends at the first probe, copy or cut and keeps its numbers */
    M_LABEL,                                /* ends at the first centred text, past the probes */
    M_AT,                                   /* a click's place */
    M_HIT,                                  /* a click's meaning */
    M_SORT,                                 /* the index's entries into ix */
    M_DRAW,                                 /* draws the index */
    M_PAGE,                                 /* draws a page */
    M_LINES                                 /* the details' lines into `lines` */
};
typedef struct Run {
    DosCpu c;
    int mode;
    PdosMach *m;
    PdosPort p;
    const PdosPediaData *d;
    int cat, item;
    PdosRand *rng;
    const uint8_t *iface;
    PdosPediaIdx *ix;
    Lines *lines;
    uint16_t at;                            /* the probe or the call (its offset) that ended a rule's run */
    int16_t v[8];                           /* what it found */
    char name[16];                          /* the picture's or the sprite file's name */
    uint8_t cell_none;
    int8_t found;                           /* the text's section: 1 there */
    uint8_t ground;                         /* the last fill's colour */
    int16_t cut[4];
} Run;
static uint8_t *g_mem;

static int hook_dos(DosCpu *c, int kind, uint32_t value);
static int hook_98(DosCpu *c, int kind, uint32_t value);

static uint16_t get(const Run *r, uint16_t off)
{
    return (uint16_t)dosc_r16(&r->c, r->c.ds, off);
}

static void put(Run *r, uint16_t off, int v)
{
    dosc_w16(&r->c, r->c.ds, off, (uint16_t)v);
}

static uint8_t *mem_at(const Run *r, uint16_t off)
{
    return r->c.mem + dosc_lin(r->c.ds, off);
}

/* a string into the machine, at most `room` characters of it */
static void put_str(Run *r, uint16_t off, const uint8_t *s, size_t room)
{
    size_t n = 0u;
    while (s != NULL && s[n] != 0u && n < room) {
        n++;
    }
    if (n > 0u) {
        memmove(mem_at(r, off), s, n);
    }
    *mem_at(r, (uint16_t)(off + n)) = 0u;
}

static int run_init(Run *r, int mode, PdosMach *m, const PdosPediaData *d, int cat, int item, int p98)
{
    memset(r, 0, sizeof *r);
    pdos_rc_cpu(&r->c, NULL, p98 ? hook_98 : hook_dos, r);
    if (g_mem == NULL) {
        g_mem = (uint8_t *)host_alloc(DOSC_MEM);
        if (g_mem == NULL) {
            return 0;
        }
        memset(g_mem, 0, DOSC_MEM);
    }
    r->c.mem = g_mem;
    r->mode = mode;
    r->m = m;
    r->d = d;
    r->cat = cat;
    r->item = item;
    r->c.ds = r->c.es = r->c.ss = p98 ? DS98 : DS;
    r->c.bp = BP;
    r->c.sp = SP;
    memset(mem_at(r, 0u), 0, 0x10000u);
    put(r, ARG_0, item);
    put(r, ARG_1, cat);
    return 1;
}

/* the records as far as there are any: one that is not there has no name and needs no advance */
static void records(Run *r, uint16_t off, const uint8_t *from, uint32_t len, int size, int n, int need, int bytes)
{
    int i;
    for (i = 0; i < n; i++) {
        uint16_t o = (uint16_t)(off + i * size);
        if (from != NULL && (uint32_t)((i + 1) * size) <= len) {
            memcpy(mem_at(r, o), from + (size_t)i * (size_t)size, (size_t)size);
        } else {
            memset(mem_at(r, (uint16_t)(o + need)), 0xFF, (size_t)bytes);
        }
    }
}

/* a run on O8 with the data's words */
static int run_dos(Run *r, int mode, PdosMach *m, const PdosPediaData *d, int cat, int item)
{
    int i;
    if (!run_init(r, mode, m, d, cat, item, 0)) {
        return 0;
    }
    memcpy(mem_at(r, G_TEXTS), g_texts, sizeof g_texts);
    put(r, G_PORT, PORT_0);
    put(r, G_PAGE1, PAGE_1);
    put(r, G_ITEMS, SEG_ITEM);
    put(r, G_CATS, SEG_CAT);
    put(r, G_SOURCES, SEG_SOURCE);
    put(r, G_CELLS, SEG_CELL);
    put(r, G_MODE, 3);                               /* the screen's mode is the page's already */
    put(r, G_VGA, m != NULL && m->vga);
    if (d != NULL) {
        records(r, G_ADV, d->adv, d->adv_len, ADV_SIZE, ADV_COUNT, ADV_P1, 2);
        records(r, G_IMPR, d->impr, d->impr_len, IMPR_SIZE, IMPR_LAST, IMPR_REQ, 2);
        records(r, G_UNIT, d->unit, d->unit_len, UNIT_SIZE, UNIT_COUNT, UNIT_REQ, 2);
        records(r, G_TERR, d->terr, d->terr_len, TERR_SIZE, TERR_RECORDS, 0, 0);
        records(r, G_RULES, d->rules, d->rules_len, RULE_SIZE, 12, 0, 0);
        for (i = 0; i < PDOS_PEDIA_CONCEPTS; i++) {
            uint16_t o = (uint16_t)(HEAP + HEAP_STEP * (unsigned)i);
            put_str(r, o, d->concept[i], NAME_ROOM);
            put(r, (uint16_t)(G_CONCEPTS + 2 * i), o);
        }
    }
    return 1;
}

/* the item's cell of each picture table */
static void cells(Run *r)
{
    static const int tabs[3] = {PDOS_T_ICONPG_ADVANCE, PDOS_T_ICONPG_UNIT, PDOS_T_ICONPG_TERRAIN};
    static const uint32_t at_[4] = {0u, 0x44u, 0x61u, 0x61u + 12u};     /* the three tables in their segment */
    int i;
    if (r->cat == 1 || r->cat < 0 || r->cat > 3) {
        return;
    }
    i = r->cat == 0 ? 0 : r->cat - 1;
    {
        uint32_t len = 0u;
        uint32_t room = i == 0 ? (uint32_t)ADV_COUNT : at_[i + 1] - at_[i];
        const uint8_t *t = g_q.tab(tabs[i], &len);
        uint8_t *to = r->c.mem + dosc_lin(SEG_CELL, (uint16_t)at_[i]);
        memset(to, (uint8_t)(r->item ^ 0x55), room);     /* another item's */
        if (t != NULL) {
            memcpy(to, t, len < room ? len : room);
        }
    }
}

static int run_98(Run *r, int mode, PdosMach *m, const PdosPediaData *d, int cat, int item)
{
    if (!run_init(r, mode, m, d, cat, item, 1)) {
        return 0;
    }
    memcpy(mem_at(r, Q_TEXTS), g_texts98, sizeof g_texts98);
    put(r, Q_PORT, PORT_0);
    put(r, Q_PAGE1, PAGE_1);
    put(r, Q_CELLS, SEG_CELL);
    put(r, Q_PICTURES, 1);
    return 1;
}

/* goes on at ip; `call`: a far call with its arguments pushed before.  1: not lost (no edition) */
static int go(Run *r, uint16_t ip, int call)
{
    int p98 = r->c.ds == DS98;
    if (call) {
        dosc_enter(&r->c, p98 ? OVL98 : OVL, ip, 1);
    } else {
        r->c.cs = p98 ? OVL98 : OVL;
        r->c.ip = ip;
    }
    return (p98 ? rc_pedia98(&r->c) : rc_pedia(&r->c)) != DOSC_LOST;
}

/* the port of page 0 for a run that draws */
static void drawing(Run *r, int font)
{
    port0(r->m, &r->p);
    put(r, PORT_FONT, font);
}

/* ---- the calls --------------------------------------------------------------------------------------------------- */
/* the index in PEDIA_TEXTS of the string at off, -1 when it is none of them (a picture's or palette's name neither) */
static int text_index(const Run *r, uint16_t off)
{
    uint16_t o;
    int i = 0;
    size_t n;
    const char *s = (const char *)mem_at(r, off);
    if (off < G_TEXTS || off >= G_TEXTS + sizeof g_texts) {
        return -1;
    }
    n = strlen(s);
    if (n > 8u && s[n - 4u] == '.') {
        return -1;
    }
    for (o = G_TEXTS; o < off; o++) {
        i += g_texts[o - G_TEXTS] == 0u;
    }
    return i < PDOS_PEDIA_TEXTS ? i : -1;
}

/* the string at off: of PEDIA_TEXTS the data's own, else the machine's */
static const uint8_t *str_at(const Run *r, uint16_t off)
{
    int i = r->d != NULL ? text_index(r, off) : -1;
    if (i < 0) {
        return mem_at(r, off);
    }
    if (r->d->text[i] != NULL) {
        return r->d->text[i];
    }
    return (const uint8_t *)(i == T_LAST ? "\xFF" : i == T_STAR ? "*" : i == T_TWO ? "2" : "");
}

/* a file's name, in capitals */
static void name_up(const Run *r, uint16_t off, char out[16])
{
    size_t n = 0u;
    const uint8_t *s = mem_at(r, off);
    memset(out, 0, 16u);
    while (n < 15u && s[n] != 0u) {
        out[n] = (char)s[n];
        n++;
    }
    upper((uint8_t *)out);
}

/* the room of a string: in the text buffer, or in a routine's frame */
static size_t room_at(uint16_t off, size_t frame)
{
    return off >= SP - 0x100u ? frame : (size_t)PDOS_PEDIA_BODY - 1u;
}

static int found(Run *r, int at_, const int16_t *v, int n)
{
    memcpy(r->v, v, (size_t)n * sizeof *v);
    r->at = (uint16_t)at_;
    return DOSC_WAIT;
}

static int hook_dos(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    int drawn = r->mode == M_DRAW || r->mode == M_PAGE;
    int16_t a[8];
    char name[16];
    int i;
    if (kind == DOSC_PROBE) {
        uint16_t at_ = (uint16_t)value;
        switch (at_) {
        case 0x0738u:                                /* the item's cell */
        case 0x09ECu:
        case 0x0AC0u:
            r->cell_none = (uint8_t)(c->ax == 0xFFFFu);
            return 0;
        case 0x0150u:                                /* the index's frame is drawn, its sort begins */
        case 0x039Eu:
            i = r->mode == M_DRAW;
            break;
        case 0x0402u:
            i = r->mode == M_SORT;
            break;
        case 0x045Eu:
            i = r->mode == M_AT;
            break;
        case 0x05D2u:
        case 0x0624u:
            i = r->mode == M_HIT;
            break;
        case 0x089Cu:                                /* no page A: the page's frame is done */
            i = r->mode == M_PAGE && r->lines == NULL;
            break;
        case 0x08E4u:
        case 0x1655u:
            i = r->mode == M_PAGE || r->mode == M_LINES;
            break;
        default:
            i = r->mode == M_RULE;
            break;
        }
        r->at = at_;
        return i;
    }
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;
    }
    for (i = 0; i < 8; i++) {
        a[i] = (int16_t)dosc_arg(c, kind, (unsigned)i);
    }
    if (drawn) {
        r->p.font = get(r, PORT_FONT);
    }
    switch (value) {
    case 0x20451E62u:                                /* strcpy, strcat */
        put_str(r, (uint16_t)a[0], str_at(r, (uint16_t)a[1]), room_at((uint16_t)a[0], NAME_ROOM));
        break;
    case 0x20451E22u: {
        uint16_t o = (uint16_t)a[0];
        size_t n = strlen((const char *)mem_at(r, o));
        size_t room = room_at(o, NAME_ROOM + 8u);
        put_str(r, (uint16_t)(o + n), str_at(r, (uint16_t)a[1]), room > n ? room - n : 0u);
        break;
    }
    case 0x204528F0u:                                /* stricmp */
        c->ax = (uint16_t)pdos_pedia_stricmp(str_at(r, (uint16_t)a[0]), str_at(r, (uint16_t)a[1]));
        break;
    case 0x2045298Au:                                /* strupr */
        upper(mem_at(r, (uint16_t)a[0]));
        c->ax = (uint16_t)a[0];
        break;
    case 0x20451F6Au: {                              /* itoa, base 10 */
        uint8_t s[8];
        (void)cat_i(s, 0u, sizeof s, a[0]);
        put_str(r, (uint16_t)a[1], s, sizeof s);
        c->ax = (uint16_t)a[1];
        break;
    }
    case 0x20452098u:                                /* no key waits */
        c->ax = 0u;
        break;
    case 0x00000BFAu:
        if (drawn) {
            pdos_fill_rect(&r->p, a[1], a[2], a[3], a[4], (uint8_t)a[5]);
        }
        break;
    case 0x01820000u + 0x5Cu:                        /* a text */
        if (r->mode == M_LINES) {
            add_text(r->lines, PDOS_PL_TEXT, a[1], a[2], a[3], str_at(r, (uint16_t)a[0]));
        } else if (drawn) {
            (void)pdos_text_t(&r->p, str_at(r, (uint16_t)a[0]), a[1], a[2], (uint8_t)a[3]);
        }
        break;
    case 0x018200B3u:                                /* a centred one */
        if (r->mode == M_LABEL) {
            r->v[0] = (int16_t)text_index(r, (uint16_t)a[0]);
            return DOSC_WAIT;
        }
        if (r->mode == M_LINES) {
            add_text(r->lines, PDOS_PL_CENTRED, a[1], a[2], a[3], str_at(r, (uint16_t)a[0]));
        } else if (drawn) {
            pdos_text_centred(&r->p, str_at(r, (uint16_t)a[0]), a[1], a[2], (uint8_t)a[3]);
        }
        break;
    case 0x1F4D04F7u:                                /* a name cut to the index's column */
        if (r->mode == M_SORT) {
            PdosPediaIdx *ix = r->ix;
            if (ix->n >= PDOS_PEDIA_PAGE) {
                return DOSC_WAIT;
            }
            ix->x[ix->n] = (int16_t)get(r, (uint16_t)(c->bp + X_COL - BP));
            ix->y[ix->n] = (int16_t)get(r, (uint16_t)(c->bp + X_ROW - BP));
            (void)cat_s(ix->name[ix->n], 0u, PDOS_PEDIA_NAME, mem_at(r, (uint16_t)a[0]));
            ix->n++;
        } else if (drawn) {
            pdos_truncate(&r->p, mem_at(r, (uint16_t)a[0]), a[1]);
        }
        break;
    case 0x0866260Eu:
        if (drawn) {
            pdos_border(r->m, &r->p, r->rng);
        }
        break;
    case 0x1DC40698u:                                /* a colour of the palette: the page's grey */
        if (r->mode == M_PAGE && a[0] == 253) {
            pdos_recipe_grey253(&r->m->dac, a[1]);
        }
        break;
    case 0x1DC4047Du:                                /* a picture's palette (on EGA none) */
        if (r->mode == M_PAGE && r->m->vga) {
            name_up(r, (uint16_t)a[0], name);
            pdos_recipe_pedia(&r->m->dac, g_q.pic(pdos_file_id(name)), r->iface);
        }
        break;
    case 0x1FA10288u:                                /* the terrain's */
        if (r->mode == M_PAGE) {
            name_up(r, (uint16_t)a[0], name);
            pdos_recipe_terrain_page(&r->m->dac, g_q.pic(pdos_file_id(name)));
        }
        break;
    case 0x1FA10254u:                                /* a picture onto page 1; the name's buffer is empty then */
        name_up(r, (uint16_t)a[1], r->name);
        *mem_at(r, (uint16_t)a[1]) = 0u;
        break;
    case 0x000007FBu:                                /* the cell's copy */
        if (r->mode == M_RULE) {
            return found(r, 0x07FB, a, 8);
        }
        if (r->mode == M_PAGE) {
            const PdosPic *pic;
            if (r->cell_none) {                      /* no cell: no picture (DOS copies from elsewhere) */
                g_d.cell_none++;
                break;
            }
            pic = g_q.pic(pdos_file_id(r->name));
            if (pic == NULL) {
                g_d.pic_missing++;
                break;
            }
            copy_pic(&r->p, pic, a[1], a[2], a[3], a[4], a[6], a[7], 0);
        }
        break;
    case 0x0000077Du:                                /* the improvement's cell cut from it */
        if (r->mode == M_RULE) {
            return found(r, 0x077D, a, 5);
        }
        memcpy(r->cut, a + 1, sizeof r->cut);
        c->ax = H_CUT;
        break;
    case 0x0000084Du:
        if (r->mode != M_PAGE) {
            break;
        }
        if (a[3] == (int16_t)H_CUT) {
            const PdosPic *pic = g_q.pic(pdos_file_id(r->name));
            if (pic == NULL) {
                g_d.pic_missing++;
                break;
            }
            copy_pic(&r->p, pic, r->cut[0], r->cut[1], r->cut[2], r->cut[3], a[1], a[2], 1);
        } else {
            const PdosShape *sh = g_q.shape(PDOS_SH_ICON, a[3] - 1);
            if (sh != NULL) {
                (void)pdos_sprite_clipped(&r->p, a[1], a[2], sh);
            }
        }
        break;
    case 0x1DC4009Au:                                /* a unit's shape and an improvement's icon in the details */
        if (r->mode == M_LINES) {
            (void)add(r->lines, PDOS_PL_SHAPE, a[1], a[2], 0, a[0]);
        }
        break;
    case 0x0D127045u:
        if (r->mode == M_LINES) {
            (void)add(r->lines, PDOS_PL_BICON, a[1], a[2], 0, a[0]);
        }
        break;
    case 0x1F4D01ADu: {                              /* the text's section */
        if (r->mode != M_PAGE) {
            return DOSC_WAIT;
        }
        r->found = (int8_t)body(r->cat, mem_at(r, (uint16_t)a[1]));
        if (r->lines == NULL) {                      /* the page's frame is done: whether it has a page A */
            return DOSC_WAIT;
        }
        c->ax = 0u;
        break;
    }
    case 0x1F4D0088u:                                /* the text: columns, x, y, colour */
        if (r->mode == M_PAGE) {
            c->ax = (uint16_t)pdos_wrap_draw(&r->p, g_body, a[0], a[1], a[2], (uint8_t)a[3]);
        }
        break;
    case 0x14590918u:                                /* the page's wait */
        return DOSC_WAIT;
    case 0x01A802A4u:                                /* the picture mode is there */
        c->ax = 1u;
        break;
    default:                                         /* the pointer, the saved palette, the page's own calls */
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* a routine of the PC-98's root inside a call of OVL10, on the same words */
static void nested98(const DosCpu *c, uint16_t seg, uint16_t off)
{
    DosCpu n = *c;
    n.sp = (uint16_t)(c->sp - 0x40u);
    dosc_enter(&n, seg, off, 1);
    (void)rc_pedia98r(&n);
}

static int hook_98(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    int drawn = r->mode == M_DRAW || r->mode == M_PAGE;
    int16_t a[8];
    char name[16];
    int i;
    if (kind == DOSC_PROBE) {
        uint16_t at_ = (uint16_t)value;
        switch (at_) {
        case 0x0704u:                                /* the item's cell */
        case 0x0AB2u:
        case 0x0BF8u:
            r->cell_none = (uint8_t)(c->ax == 0xFFFFu);
            return 0;
        case 0x044Fu:
            i = r->mode == M_AT;
            break;
        case 0x05BCu:
        case 0x05CAu:
        case 0x0617u:
            i = r->mode == M_HIT;
            break;
        case 0x015Cu:
        case 0x03ACu:
            i = r->mode == M_DRAW;
            break;
        default:
            i = r->mode == M_RULE;
            break;
        }
        r->at = at_;
        return i;
    }
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;
    }
    if (value == 0x1AC301A0u) {                      /* the stack for a routine's locals */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    }
    for (i = 0; i < 8; i++) {
        a[i] = (int16_t)dosc_arg(c, kind, (unsigned)i);
    }
    if (drawn) {
        r->p.font = get(r, PORT_FONT);
    }
    switch (value) {
    case 0x1AC308BCu:                                /* strcpy: a file's name, or the item's */
        if ((uint16_t)a[1] >= Q_TEXTS && (uint16_t)a[1] < Q_TEXTS + sizeof g_texts98) {
            put_str(r, (uint16_t)a[0], mem_at(r, (uint16_t)a[1]), NAME_ROOM);
        } else {
            uint8_t nm[PDOS_PEDIA_NAME];
            (void)pdos_pedia_name(r->d, r->cat, r->item, nm, sizeof nm);
            put_str(r, (uint16_t)a[0], nm, sizeof nm);
        }
        break;
    case 0x032101AAu:
        r->ground = (uint8_t)a[4];
        if (drawn) {
            pdos_p98_fill(&r->p, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        }
        break;
    case 0x03210078u:                                /* a text: one of the index's words, or an entry */
    case 0x032100E0u: {
        const uint8_t *s = mem_at(r, (uint16_t)a[0]);
        if (!drawn) {
            break;
        }
        if ((uint16_t)a[0] >= Q_TEXTS && (uint16_t)a[0] < Q_TEXTS + sizeof g_texts98) {
            uint16_t o;
            if (r->mode == M_PAGE) {                 /* the label: DOS's words */
                i = pdos_pedia_label(r->cat, r->item);
            } else {                                 /* the index's are DOS's first ones, in their order */
                for (i = 0, o = Q_TEXTS; o < (uint16_t)a[0]; o++) {
                    i += g_texts98[o - Q_TEXTS] == 0u;
                }
            }
            s = txt(r->d, i);
        }
        if (s == NULL) {
            break;
        }
        if (value == 0x03210078u) {
            (void)pdos_text_t(&r->p, s, (int16_t)(a[1] / 2), (int16_t)(a[2] / 2), (uint8_t)a[3]);
        } else {
            pdos_text_centred(&r->p, s, (int16_t)(a[1] / 2), (int16_t)(a[2] / 2), (uint8_t)a[3]);
        }
        break;
    }
    case 0x054C2D4Au:                                /* the border, the play colours: the root's */
        nested98(c, 0x054Cu, 0x2D4Au);
        break;
    case 0x03581E78u: {
        const PdosP98Pic *base = pdos_p98_pic("BASE.PIC");
        nested98(c, 0x0358u, 0x1E78u);
        if (base != NULL) {
            pdos_p98_dac(&r->m->dac, base);
        } else {
            pdos_dac_copy_range(&r->m->dac, &pdos_ma()->dac, 0, 255);    /* the play palette (the A machine's) */
        }
        break;
    }
    case 0x124309B8u:                                /* (the border's frames) */
        if (drawn) {
            pdos_p98_frame(&r->p, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        }
        break;
    case 0x12FF0474u:                                /* a picture's palette */
        if (r->mode == M_PAGE) {
            const PdosP98Pic *q;
            name_up(r, (uint16_t)a[0], name);
            q = pdos_p98_pic(name);
            if (q != NULL) {
                pdos_p98_dac(&r->m->dac, q);
            } else {
                g_d.pic_missing++;
            }
        }
        break;
    case 0x1A1B0322u:                                /* a picture onto page 1 */
        name_up(r, (uint16_t)a[1], r->name);
        break;
    case 0x00DC0255u:                                /* the cell's copy */
        if (r->mode == M_RULE) {
            return found(r, 0x0255, a, 8);
        }
        if (r->mode == M_PAGE) {
            const PdosP98Pic *pic;
            PdosPediaCell k;
            if (r->cell_none) {
                g_d.cell_none++;
                break;
            }
            pic = pdos_p98_pic(r->name);
            if (pic == NULL) {
                g_d.pic_missing++;
                break;
            }
            memset(&k, 0, sizeof k);
            k.sx = a[1];
            k.sy = a[2];
            k.w = a[3];
            k.h = a[4];
            k.dx = a[6];
            k.dy = a[7];
            copy98(&r->p, pic, &k);
        }
        break;
    case 0x08252508u:                                /* the human player knows the advance */
        c->ax = (uint16_t)(r->d != NULL && r->d->combustion != 0u);
        break;
    case 0x1A1B037Cu:                                /* a sprite file */
        name_up(r, (uint16_t)a[2], r->name);
        break;
    case 0x1A1B0392u:                                /* a sprite's handle */
        c->ax = (uint16_t)a[0];
        break;
    case 0x00DC0772u:
        if (r->mode == M_PAGE) {
            uint32_t len = 0u;
            const uint8_t *f = pdos_p98_file(r->name, &len);
            PdosP98Spc spc;
            if (f == NULL || pdos_p98_spc_open(f, len, &spc) != PDOS_D_OK) {
                g_d.pic_missing++;
                break;
            }
            pdos_p98_sprite(r->p.s, &spc, (uint16_t)a[3], r->p.ox + a[1], r->p.oy + a[2]);
        }
        break;
    case 0x1487009Eu:                                /* the text: columns, x, y, colour */
        if (r->mode == M_PAGE) {
            c->ax = (uint16_t)(2 * pdos_wrap_draw(&r->p, g_body, a[0] / 2, (int16_t)(a[1] / 2), (int16_t)(a[2] / 2),
                                                  (uint8_t)a[3]));
        }
        break;
    default:                                         /* the pointer, the screen's mode, no key */
        c->ax = 0u;
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* ---- the index --------------------------------------------------------------------------------------------------- */
/* O8:0066's sort from entry `start` */
void pdos_pedia_index_build(const PdosPediaData *d, int cat, int start, PdosPediaIdx *out)
{
    Run r;
    int k;
    memset(out, 0, sizeof *out);
    out->cat = (int8_t)cat;
    out->start = (int16_t)start;
    if (!run_dos(&r, M_SORT, NULL, d, cat, start)) {
        return;
    }
    r.ix = out;
    dosc_push(&r.c, (uint16_t)cat);
    dosc_push(&r.c, (uint16_t)start);
    if (!go(&r, 0x0066u, 1) || r.at != 0x0402u) {
        return;
    }
    out->width = (int16_t)get(&r, (uint16_t)(r.c.bp + X_WIDTH - BP));
    out->count = (int16_t)get(&r, (uint16_t)(r.c.bp + X_COUNT - BP));
    out->more = (uint8_t)(get(&r, G_MORE) != 0u);
    for (k = 0; k < out->n; k++) {
        out->item[k] = (int16_t)dosc_r16(&r.c, SEG_ITEM, (uint16_t)(OF_ITEMS + 2 * k));
        out->icat[k] = (int8_t)dosc_r16(&r.c, SEG_CAT, (uint16_t)(OF_CATS + 2 * k));
    }
}

/* the same entries (port choice: the PC-98's order is a table's of its Japanese names) at OVL10's places */
void pdos_pedia_index_build98(const PdosPediaData *d, int cat, int start, PdosPediaIdx *out)
{
    Run r;
    int k;
    pdos_pedia_index_build(d, cat, start, out);
    out->p98 = 1u;
    if (!run_98(&r, M_RULE, NULL, d, cat, 0) || !go(&r, 0x015Cu, 0)) {
        out->n = 0;
        out->more = 0u;
        return;
    }
    out->width = (int16_t)(get(&r, Y_WIDTH) / 2u);
    for (k = 0; k < out->n; k++) {
        out->x[k] = (int16_t)(get(&r, Y_COL) / 2u);
        out->y[k] = (int16_t)(get(&r, Y_ROW) / 2u);
        if (!go(&r, 0x03ACu, 0) || r.at == 0x03EBu) {    /* the page is full */
            k++;
            break;
        }
    }
    out->more = (uint8_t)(get(&r, Q_MORE) != 0u);
    if (k < out->n) {
        memset(&out->item[k], 0, (size_t)(out->n - k) * sizeof out->item[0]);
        memset(&out->icat[k], 0, (size_t)(out->n - k) * sizeof out->icat[0]);
        memset(&out->x[k], 0, (size_t)(out->n - k) * sizeof out->x[0]);
        memset(&out->y[k], 0, (size_t)(out->n - k) * sizeof out->y[0]);
        memset(out->name[k], 0, (size_t)(out->n - k) * sizeof out->name[0]);
        out->n = (int16_t)k;
    }
    if (out->more) {
        out->count = (int16_t)(start + out->n);
    }
}

static int32_t near_screen(int32_t v)
{
    return v < -8000 ? -8000 : v > 8000 ? 8000 : v;
}

/* the mouse's words for a click, the page's n entries and its columns' width: the run from a click's place on */
static int click(Run *r, int mode, int width, int p98, int n, int right, int32_t x, int32_t y)
{
    int w = width > 0 ? width : 1;
    x = near_screen(x);
    y = near_screen(y);
    if (p98) {
        if (!run_98(r, mode, NULL, NULL, 0, 0)) {
            return 0;
        }
        put(r, Y_COUNT, n);
        put(r, Y_WIDTH, 2 * w);
        put(r, Q_MOUSE, 1);
        put(r, Q_BUTTON, right ? 2 : 1);
        put(r, Q_CX, 2 * x);
        put(r, Q_CY, 2 * y);
        return go(r, mode == M_AT ? 0x040Fu : 0x03EBu, 0);
    }
    if (!run_dos(r, mode, NULL, NULL, 0, 0)) {
        return 0;
    }
    put(r, X_COUNT, n);
    put(r, X_WIDTH, w);
    put(r, G_MOUSE, 1);
    put(r, G_BUTTON, right ? 2 : 1);
    put(r, G_CX, x);
    put(r, G_CY, y);
    return go(r, mode == M_AT ? 0x0426u : 0x0402u, 0);
}

int pdos_pedia_index_at(int width, int32_t x, int32_t y, int *col, int *row)
{
    Run r;
    if (!click(&r, M_AT, width, 0, 0, 0, x, y)) {
        *col = 0;
        *row = -1;
        return -1;
    }
    *col = (int16_t)get(&r, X_COL);
    *row = (int16_t)get(&r, X_ROW);
    return (int16_t)get(&r, X_ENTRY);
}

int pdos_pedia_index_hit(const PdosPediaIdx *ix, int right, int32_t x, int32_t y, int *k)
{
    Run r;
    int e;
    *k = -1;
    if (!click(&r, M_HIT, ix->width, ix->p98, ix->n, right, x, y)) {
        return PDOS_PEDIA_HIT_EXIT;                  /* no edition: nothing to stay for */
    }
    if (r.at == (ix->p98 ? 0x05CAu : 0x05D2u)) {     /* an entry */
        e = (int16_t)get(&r, ix->p98 ? Y_ENTRY : X_ENTRY);
        if (e < 0) {                                 /* left of the first column: DOS reads before its table */
            return PDOS_PEDIA_HIT_NONE;
        }
        *k = e;
        return PDOS_PEDIA_HIT_ENTRY;
    }
    switch ((int16_t)r.c.ax) {
    case -1:
        return PDOS_PEDIA_HIT_MORE;
    case -2:
        return PDOS_PEDIA_HIT_EXIT;
    default:
        return PDOS_PEDIA_HIT_NONE;                  /* the index drawn again */
    }
}

int pdos_pedia_index_next(const PdosPediaIdx *ix)
{
    /* the next after the last drawn (OVL10 1000:03D2); DOS adds a page's 78 */
    return ix->more ? ix->start + (ix->p98 ? ix->n : IX_PAGE) : 0;
}

void pdos_pedia_index_draw(PdosMach *m, const PdosPediaData *d, const PdosPediaIdx *ix)
{
    Run r;
    int p98 = ix->p98 != 0u;
    int k;
    if (!(p98 ? run_98(&r, M_DRAW, m, d, ix->cat, 0) : run_dos(&r, M_DRAW, m, d, ix->cat, 0))) {
        return;
    }
    drawing(&r, IX_FONT);
    dosc_push(&r.c, (uint16_t)ix->cat);
    dosc_push(&r.c, 0u);
    if (!go(&r, p98 ? 0x007Cu : 0x0066u, 1)) {
        return;
    }
    for (k = 0; k < ix->n && k < PDOS_PEDIA_PAGE; k++) {
        r.c.bp = BP;
        r.c.sp = SP;
        if (p98) {
            uint8_t s[PDOS_PEDIA_NAME];
            memcpy(s, ix->name[k], sizeof s);
            r.p.font = IX_FONT;
            pdos_truncate(&r.p, s, ix->width);       /* (DOS's cut: the PC-98's names fit) */
            put_str(&r, Y_NAME, s, NAME_ROOM);
            put(&r, Y_COL, 2 * ix->x[k]);
            put(&r, Y_ROW, 2 * ix->y[k]);
            (void)go(&r, 0x0397u, 0);
        } else {
            put_str(&r, X_NAME, ix->name[k], NAME_ROOM);
            put(&r, X_WIDTH, ix->width);
            put(&r, X_COL, ix->x[k]);
            put(&r, X_ROW, ix->y[k]);
            (void)go(&r, 0x036Au, 0);
        }
    }
}

/* ---- decision 10's pairing --------------------------------------------------------------------------------------- */
int pdos_pedia_from_core(int category, int index, int *cat, int *item)
{
    if (category < 1 || category > PDOS_PEDIA_CATS) {
        return 0;
    }
    *cat = category - 1;                             /* ShowCivilopediaEntry 1020:0092..00C3: kind + 1 */
    *item = index + (*cat == 1 ? 1 : 0);             /* the improvements' index - 1 */
    return 1;
}

int pdos_pedia_core_pos(int cat, int item, const int16_t ids[5], const int16_t ends[5], int count)
{
    int index = item - (cat == 1 ? 1 : 0);
    int di;
    if (cat < 0 || cat >= PDOS_PEDIA_CATS || index < 0) {
        return -1;
    }
    for (di = 0; di < 5; di++) {
        int base = di > 0 ? ends[di - 1] : 0;
        if (di > 0 && base >= count) {
            break;                                   /* no section after the list's end */
        }
        if (ids[di] == cat + 1) {
            int p = base + index;                    /* OnCivilopediaListSelect 1068:05C3..05F6 inverted */
            return p < ends[di] && p < count ? p : -1;
        }
    }
    return -1;
}

/* ---- the entry's rules ------------------------------------------------------------------------------------------- */
int pdos_pedia_cell(const uint8_t *tab, uint32_t n, int item)
{
    Run r;
    uint8_t *to;
    if (tab == NULL || !run_dos(&r, M_RULE, NULL, NULL, 0, 0)) {
        return -1;
    }
    to = r.c.mem + dosc_lin(SEG_CELL, 0u);
    memset(to, (uint8_t)(item ^ 0x55), ADV_COUNT);   /* another item's */
    memcpy(to, tab, n < ADV_COUNT ? n : ADV_COUNT);
    dosc_push(&r.c, (uint16_t)item);
    return go(&r, 0x16C4u, 1) ? (int)(int16_t)r.c.ax : -1;
}

/* the copy's numbers a run ended with */
static void cell_of(const Run *r, PdosPediaCell *c)
{
    c->sx = r->v[1];
    c->sy = r->v[2];
    c->w = r->v[3];
    c->h = r->v[4];
    c->dx = r->v[6];
    c->dy = r->v[7];
}

void pdos_pedia_copy_rect(int16_t sx, int16_t sy, int16_t w, int16_t h, int16_t cx, int16_t cy, PdosPediaCell *c)
{
    Run r;
    if (!run_dos(&r, M_RULE, NULL, NULL, 0, 0)) {
        return;
    }
    dosc_push(&r.c, (uint16_t)cy);
    dosc_push(&r.c, (uint16_t)cx);
    dosc_push(&r.c, (uint16_t)h);
    dosc_push(&r.c, (uint16_t)w);
    dosc_push(&r.c, (uint16_t)sy);
    dosc_push(&r.c, (uint16_t)sx);
    (void)go(&r, 0x16F7u, 1);
    cell_of(&r, c);
}

/* the cell's picture and copy, as the page's code makes them behind the table's search */
static int cell_run(int cat, int cell, int p98, PdosPediaCell *c)
{
    static const uint16_t from[2][4] = {{0x0738u, 0u, 0x09ECu, 0x0AC0u}, {0x0704u, 0u, 0x0AB2u, 0x0BF8u}};
    static char names[24][16];                       /* c->name98 stays the caller's: a place for each picture */
    Run r;
    int i;
    memset(c, 0, sizeof *c);
    if (cell < 0 || cell >= ADV_COUNT || cat < 0 || cat > 3 || from[p98][cat] == 0u ||
        !(p98 ? run_98(&r, M_RULE, NULL, NULL, cat, 0) : run_dos(&r, M_RULE, NULL, NULL, cat, 0))) {
        return 0;
    }
    r.c.ax = (uint16_t)cell;
    if (!go(&r, from[p98][cat], 0) || r.at != (p98 ? 0x0255u : 0x07FBu)) {
        return 0;
    }
    i = pdos_file_id(r.name);        /* (the two programs' pictures have the same names) */
    if (i < 0) {
        return 0;
    }
    cell_of(&r, c);
    if (!p98) {
        c->file = i;
        return 1;
    }
    for (i = 0; i < 24; i++) {
        if (names[i][0] == '\0') {
            memcpy(names[i], r.name, sizeof names[i]);
        }
        if (strcmp(names[i], r.name) == 0) {
            c->name98 = names[i];
            return 1;
        }
    }
    return 0;
}

int pdos_pedia_cell_rect98(int cat, int cell, PdosPediaCell *c)
{
    return cell_run(cat, cell, 1, c);
}

int pdos_pedia_cell_rect(int cat, int cell, PdosPediaCell *c)
{
    return cell_run(cat, cell, 0, c);
}

int pdos_pedia_impr_cell(int item, int16_t *sx, int16_t *sy)
{
    Run r;
    if (!run_dos(&r, M_RULE, NULL, NULL, 1, item) || !go(&r, 0x0904u, 0) || r.at != 0x077Du) {
        return 0;
    }
    *sx = r.v[1];
    *sy = r.v[2];
    return 1;
}

static int hook_icon(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    int i;
    (void)value;
    for (i = 0; i < 8; i++) {
        r->v[i] = (int16_t)dosc_arg(c, kind, (unsigned)i);
    }
    r->at = 0x07FBu;
    return DOSC_WAIT;
}

/* R:0D12:7045: the icon's rectangle on page 2, its size behind it in v; 0: none */
static int icon(int n, int x, int y, Run *r)
{
    if (n < 1 || !run_init(r, M_RULE, NULL, NULL, 0, 0, 0)) {
        return 0;
    }
    r->c.hook = hook_icon;
    dosc_push(&r->c, (uint16_t)y);
    dosc_push(&r->c, (uint16_t)x);
    dosc_push(&r->c, (uint16_t)n);
    dosc_enter(&r->c, 0x0D12u, 0x7045u, 1);
    return rc_pedia_icon(&r->c) != DOSC_LOST && r->at == 0x07FBu;
}

int pdos_pedia_bicon_rect(int n, int16_t *sx, int16_t *sy)
{
    Run r;
    if (!icon(n, 0, 0, &r)) {
        return 0;
    }
    *sx = r.v[1];
    *sy = r.v[2];
    return 1;
}

int16_t pdos_pedia_centre(int cat, int item, int nopic)
{
    Run r;
    if (!run_dos(&r, M_RULE, NULL, NULL, cat, item)) {
        return PDOS_SCR_W / 2;
    }
    put(&r, G_NOPIC, nopic != 0);
    return go(&r, 0x06CCu, 0) ? (int16_t)get(&r, P_CENTRE) : PDOS_SCR_W / 2;
}

int pdos_pedia_label(int cat, int item)
{
    Run r;
    if (!run_dos(&r, M_LABEL, NULL, NULL, cat, item)) {
        return -1;
    }
    r.v[0] = -1;
    put(&r, G_NOPIC, 1);                             /* past the pictures to the first text */
    return go(&r, 0x06FAu, 0) ? r.v[0] : -1;
}

/* ---- the details (O8:0BB5..1655) --------------------------------------------------------------------------------- */
int pdos_pedia_details(const PdosPediaData *d, int cat, int item, int16_t y, int16_t cx, uint8_t bg,
                       PdosPediaLine *out, int max)
{
    Run r;
    Lines l;
    size_t room = 0u;
    l.out = out;
    l.max = max;
    l.n = 0;
    if (d == NULL || out == NULL || max <= 0 || cat < 0 || cat > 3 ||
        (cat != 0 && record(d, cat, item, &room) == NULL) ||
        (cat == 3 && (d->rules == NULL || (uint32_t)(item + 1) * RULE_SIZE > d->rules_len)) ||
        !run_dos(&r, M_LINES, NULL, d, cat, item)) {
        return 0;
    }
    r.lines = &l;
    put(&r, G_HUMAN, d->human);                      /* the human player's source of the advance */
    dosc_w8(&r.c, SEG_SOURCE, (uint16_t)(OF_SOURCES + ADV_COUNT * d->human + item), (uint8_t)d->source);
    put_str(&r, (uint16_t)(HEAP + HEAP_STEP * PDOS_PEDIA_CONCEPTS), d->source_name, HEAP_STEP - 1u);
    put(&r, (uint16_t)(G_CIVS + 2 * d->source), HEAP + HEAP_STEP * PDOS_PEDIA_CONCEPTS);
    put(&r, P_Y, y);
    put(&r, P_CENTRE, cx);
    put(&r, P_GROUND, bg);
    r.c.ax = (uint16_t)cat;
    (void)go(&r, 0x1636u, 0);
    return l.n;
}

uint8_t pdos_pedia_colour98(int cat, uint8_t colour)
{
    if (colour == C_BRIGHT) {
        return (uint8_t)(cat == 0 ? C98_UNITS : C98_BRIGHT);
    }
    if (colour == C_SOURCE) {
        return (uint8_t)C98_SOURCE;
    }
    if (colour == 0u && cat == 2) {
        return 11u;                                  /* 0 is the unit's white ground; port choice: black */
    }
    return colour;
}

/* ---- drawing ----------------------------------------------------------------------------------------------------- */
/* the name's section: "*" and the name in capitals */
static void key_of(const PdosPediaData *d, PdosPediaPage *pg)
{
    uint8_t name[PDOS_PEDIA_NAME];
    size_t n;
    (void)pdos_pedia_name(d, pg->cat, pg->item, name, sizeof name);
    upper(name);
    n = cat_s(pg->key, 0u, sizeof pg->key, txt(d, T_STAR) != NULL ? txt(d, T_STAR) : (const uint8_t *)"*");
    (void)cat_s(pg->key, n, sizeof pg->key, name);
}

void pdos_pedia_page_base(PdosMach *m, const PdosPediaData *d, int cat, int item, int nopic, int option,
                          const uint8_t iface[48], PdosRand *rng, PdosPediaPage *pg)
{
    Run r;
    int i;
    int p98 = m->p98 != 0u && cat >= 0 && cat < PDOS_PEDIA_CATS;   /* OPT-GFX-PC98-05 */
    memset(pg, 0, sizeof *pg);
    pg->cat = (int8_t)cat;
    pg->item = (int16_t)item;
    pg->nopic = (uint8_t)(nopic != 0 && !p98);       /* (OVL10 1000:0661: the pictures always) */
    pg->option = (uint8_t)(option != 0);
    pg->p98 = (uint8_t)p98;
    key_of(d, pg);
    if (p98) {
        if (!run_98(&r, M_PAGE, m, d, cat, item)) {
            return;
        }
        drawing(&r, FONT_TEXT);
        cells(&r);
        dosc_push(&r.c, (uint16_t)cat);
        dosc_push(&r.c, (uint16_t)item);
        if (!go(&r, 0x0628u, 1)) {
            return;
        }
        pg->bg = (uint8_t)get(&r, Q_C_GROUND);
        pg->text_c = (uint8_t)get(&r, Q_C_TEXT);
        pg->text_y = (int16_t)(get(&r, (uint16_t)(r.c.bp + R_Y - BP)) / 2u);
        pg->cx = (int16_t)(get(&r, (uint16_t)(r.c.bp + R_CENTRE - BP)) / 2u);
        pg->has_a = (uint8_t)(option && body(cat, pg->key));     /* port choice: a terrain's too, which OVL10 passes by */
        return;
    }
    if (!run_dos(&r, M_PAGE, m, d, cat, item)) {
        return;
    }
    drawing(&r, FONT_TEXT);
    cells(&r);
    r.rng = rng;
    r.iface = iface;
    for (i = 0; i < 0x200; i++) {
        put(&r, (uint16_t)(G_SHAPES + 2 * i), i + 1);
    }
    put(&r, G_VGA, m->vga);
    put(&r, G_NOPIC, pg->nopic);
    dosc_w8(&r.c, DS, G_OPTIONS, (uint8_t)(option ? OPT_TEXT : 0u));
    dosc_push(&r.c, (uint16_t)cat);
    dosc_push(&r.c, (uint16_t)item);
    if (!go(&r, 0x062Au, 1)) {
        return;
    }
    g_d.nopic += pg->nopic;
    pg->bg = (uint8_t)get(&r, (uint16_t)(r.c.bp + P_GROUND - BP));
    pg->text_c = (uint8_t)TEXT_C;
    pg->text_y = (int16_t)get(&r, (uint16_t)(r.c.bp + P_Y - BP));
    pg->cx = (int16_t)get(&r, (uint16_t)(r.c.bp + P_CENTRE - BP));
    pg->has_a = (uint8_t)(r.found != 0);
}

int pdos_pedia_page_a(PdosMach *m, const PdosPediaPage *pg)
{
    Run r;
    if (!pg->has_a || !body(pg->cat, pg->key)) {
        return 0;
    }
    if (pg->p98) {
        if (!run_98(&r, M_PAGE, m, NULL, pg->cat, pg->item)) {
            return 0;
        }
        drawing(&r, FONT_TEXT);
        put(&r, Q_C_TEXT, pg->text_c);
        put(&r, R_Y, 2 * pg->text_y);
        return go(&r, 0x08C2u, 0);
    }
    if (!run_dos(&r, M_PAGE, m, NULL, pg->cat, pg->item)) {
        return 0;
    }
    drawing(&r, FONT_TEXT);
    return go(&r, 0x0860u, 0);
}

static void draw_line(PdosMach *m, PdosPort *p, const PdosPediaLine *l)
{
    switch (l->kind) {
    case PDOS_PL_TEXT:
        (void)pdos_text_t(p, l->text, l->x, l->y, l->colour);
        break;
    case PDOS_PL_CENTRED:
        pdos_text_centred(p, l->text, l->x, l->y, l->colour);
        break;
    case PDOS_PL_SHAPE: {
        const PdosShape *sh = g_q.shape(PDOS_SH_ICON, l->arg);   /* R:1DC4:009A: G#32 of D4CE[arg] */
        if (sh != NULL) {
            (void)pdos_sprite_clipped(p, l->x, l->y, sh);
        }
        break;
    }
    case PDOS_PL_BICON: {
        PdosPort *p2 = pdos_mach_port(m, 2);
        Run r;
        if (m->p98 != 0u) {
            const PdosShape *b = pdos_shapes98_building(l->arg);   /* OPT-GFX-PC98-05: OVL10 1000:10E1, OVL01:693E */
            if (b != NULL) {
                (void)pdos_sprite_clipped(p, l->x, l->y, b);
            }
            break;
        }
        /* G#20 from page 2, which does not clip: the port keeps the copy inside the screen */
        if (p2 != NULL && icon(l->arg, l->x, l->y, &r) && r.v[6] >= 0 && r.v[7] >= 0 && r.v[6] + r.v[3] <= PDOS_SCR_W &&
            r.v[7] + r.v[4] <= PDOS_SCR_H) {
            pdos_copy_rect(p2, r.v[1], r.v[2], (uint16_t)r.v[3], (uint16_t)r.v[4], p, r.v[6], r.v[7]);
        }
        break;
    }
    default:
        break;
    }
}

void pdos_pedia_page_b(PdosMach *m, const PdosPediaData *d, const PdosPediaPage *pg)
{
    Run r;
    Lines none;
    PdosPort p;
    int16_t y = pg->text_y;
    int16_t cx = pg->cx;
    uint8_t bg = pg->bg;
    int n;
    int i;
    if (pg->p98) {
        if (!run_98(&r, M_PAGE, m, d, pg->cat, pg->item)) {
            return;
        }
        drawing(&r, FONT_TEXT);
        if (pg->cat == 0) {                          /* an advance's: a page of its own in the play palette */
            uint8_t name[PDOS_PEDIA_NAME];
            (void)pdos_pedia_name(d, 0, pg->item, name, sizeof name);
            put_str(&r, R_NAME, name, NAME_ROOM);
            if (!go(&r, 0x0DA0u, 0)) {
                return;
            }
            bg = r.ground;
            cx = (int16_t)(get(&r, R_CENTRE) / 2u);
        } else {
            uint8_t key[PDOS_PEDIA_NAME + 4];
            size_t k = cat_s(key, 0u, sizeof key, pg->key);
            (void)cat_s(key, k, sizeof key, txt(d, T_TWO) != NULL ? txt(d, T_TWO) : (const uint8_t *)"2");
            (void)body(pg->cat, key);
            put(&r, Q_C_GROUND, pg->bg);
            put(&r, Q_C_TEXT, pg->text_c);
            put(&r, R_Y, 2 * pg->text_y);
            if (!go(&r, 0x093Au, 0)) {
                return;
            }
            y = (int16_t)((int16_t)get(&r, R_Y) / 2);
        }
    } else {
        if (!run_dos(&r, M_PAGE, m, d, pg->cat, pg->item)) {
            return;
        }
        drawing(&r, FONT_TEXT);
        none.out = NULL;
        none.max = none.n = 0;
        r.lines = &none;                             /* past the text's section */
        g_body[0] = 0u;
        put(&r, P_GROUND, pg->bg);
        put(&r, P_Y, pg->text_y);
        put_str(&r, P_KEY, pg->key, NAME_ROOM + 8u);
        if (!go(&r, pg->has_a ? 0x087Du : 0x089Cu, 0)) {
            return;
        }
        y = (int16_t)get(&r, P_Y);
    }
    port0(m, &p);
    p.font = FONT_TEXT;
    n = pdos_pedia_details(d, pg->cat, pg->item, y, cx, bg, g_lines, PDOS_PEDIA_LINES);
    for (i = 0; i < n; i++) {
        if (pg->p98) {
            g_lines[i].colour = pdos_pedia_colour98(pg->cat, g_lines[i].colour);
        }
        draw_line(m, &p, &g_lines[i]);
    }
}

/* ---- the run's data ---------------------------------------------------------------------------------------------- */
int pdos_pedia_data(PdosPediaData *d, int item)
{
    uint32_t len = 0u;
    uint32_t i;
    int ok = 1;
    memset(d, 0, sizeof *d);
    d->adv = g_q.tab(PDOS_T_ADVANCE_NAMES, &d->adv_len);
    d->impr = g_q.tab(PDOS_T_IMPR_RECORDS, &d->impr_len);
    d->unit = g_q.tab(PDOS_T_UNIT_RECORDS, &d->unit_len);
    d->terr = g_q.tab(PDOS_T_TERRAIN_RECORDS, &d->terr_len);
    d->rules = g_q.tab(PDOS_T_TERRAIN_RULES, &d->rules_len);
    for (i = 0u; i < PDOS_PEDIA_CONCEPTS; i++) {
        d->concept[i] = g_q.str(PDOS_T_PEDIA_CONCEPTS, i, &len);
    }
    for (i = 0u; i < PDOS_PEDIA_TEXTS; i++) {
        d->text[i] = g_q.str(PDOS_T_PEDIA_TEXTS, i, &len);
    }
    d->human = (int16_t)rd16(VA_HUMAN, &ok);         /* DOS DGROUP:D7EE */
    d->source = -1;
    if (ok && d->human >= 0 && d->human < 8 && item >= 0 && item < ADV_COUNT) {
        d->source = (int8_t)rd8(at(VA_ADV_SOURCE, ADV_SOURCE_STRIDE * (uint32_t)d->human + (uint32_t)item), &ok);
        if (ok && d->source >= 1 && d->source < 8) {
            char raw[PLURAL_STRIDE + 1u];
            if (rd_str(at(VA_PLURAL, PLURAL_STRIDE * (uint32_t)d->source), raw, sizeof raw)) {
                (void)pdos_fold((const uint8_t *)raw, strlen(raw), d->source_name, sizeof d->source_name);   /* B13 */
            }
        }
    }
    if (!ok) {
        d->human = 0;
        d->source = -1;
        g_d.unread++;
    }
    if (d->human > 0 && d->human < 8) {              /* OPT-GFX-PC98-05: 1825:2508(human, 25h), civilization 0 none */
        int ok2 = 1;
        uint16_t w = rd16(VA_KNOWN_ADV + 10u * (uint32_t)d->human + 2u * (ADV_COMBUSTION / 16), &ok2);
        d->combustion = (uint8_t)(ok2 && ((w >> (ADV_COMBUSTION % 16)) & 1u) != 0u);
    }
    return d->adv != NULL && d->impr != NULL && d->unit != NULL && d->terr != NULL && d->rules != NULL;
}

/* ---- the run ----------------------------------------------------------------------------------------------------- */
static void rows79(int on)
{
    if (on && !g.rows79) {
        g.ready79 = (uint8_t)pdos_scene_is_ready(ROW_SECTION);
        pdos_scene_set_ready(ROW_SECTION, 1);
        g.rows79 = 1u;
    } else if (!on && g.rows79) {
        pdos_scene_set_ready(ROW_SECTION, g.ready79);
        g.rows79 = 0u;
    }
}

static void rows_entry(int on)
{
    if (on && !g.rows_entry) {
        g.ready11 = (uint8_t)pdos_scene_is_ready(ROW_ENTRY_DLG);
        g.ready99 = (uint8_t)pdos_scene_is_ready(ROW_ENTRY);
        pdos_scene_set_ready(ROW_ENTRY_DLG, 1);
        pdos_scene_set_ready(ROW_ENTRY, 1);
        g.rows_entry = 1u;
    } else if (!on && g.rows_entry) {
        pdos_scene_set_ready(ROW_ENTRY_DLG, g.ready11);
        pdos_scene_set_ready(ROW_ENTRY, g.ready99);
        g.rows_entry = 0u;
    }
}

/* the index of the section (O8:0066 from O8:0000), in the play palette (O8:0000's saved palette) */
static void index_show(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    (void)pdos_pedia_data(&g_data, -1);
    if (m->p98 != 0u) {
        pdos_pedia_index_build98(&g_data, g.sec_cat, g.start, &g.ix);   /* OPT-GFX-PC98-05 */
    } else {
        pdos_pedia_index_build(&g_data, g.sec_cat, g.start, &g.ix);
    }
    pdos_dac_copy_range(&m->dac, &pdos_ma()->dac, 0, 255);
    pdos_pedia_index_draw(m, &g_data, &g.ix);
    pdos_compose_note_n_drawn();
    g.index = 1u;
    g_d.indexes++;
    log_step("pedia_index", "O8:0066", g.sec_cat, t_us);
}

static void section_begin(const ObsProbe *p)
{
    int ok = 1;
    int16_t s = arg16(p, 0u, &ok);                   /* ShowCivilopediaSection(section) */
    if (!ok || s < 0 || s > PDOS_PEDIA_CATS) {
        g_d.unread++;
        return;
    }
    memset(&g.ix, 0, sizeof g.ix);
    g.section = 1u;
    g.sec_cat = (int8_t)(s - 1);                     /* 1048:0386: the menu's section, 0 the complete index */
    g.start = 0;                                     /* O8:0010 */
    g.list_dlg = 0u;
    rows79(1);
    index_show(p->t_us);
}

static void section_end(uint64_t t_us)
{
    if (!g.section) {
        return;
    }
    rows79(0);
    pdos_fx_exit_set(PDOS_EXIT_1B44);                /* O8:0053: R:0238:1B44 */
    g_d.ends++;
    log_step("pedia_end", "O8:0053", (int32_t)PDOS_EXIT_1B44, t_us);
    g.section = 0u;
    g.index = 0u;
    g.list_dlg = 0u;
}

/* ---- extension D7h2: the entry page above every box ---------------------------------------------------------------
 * DOS's entry page is the whole screen (O8:062A); the boxes of the screen it was called from (the production list on
 * the city screen, the research choice on the map) are elements above page 0 and stayed drawn over it.  The page is
 * set as an element above all of them on both canvases at each of its draws; the boxes stay as they are under it and
 * show again, unchanged, when the covers go at the entry's end. */
/* the screen (320 x 200 DOS pixels of src) at DOS pixel (x, y) of dst; OPT-GFX-PC98-05: each surface at its own k */
static void cover_copy(PdosSurf *dst, int32_t x, int32_t y, const PdosSurf *src)
{
    if (x >= 0 && y >= 0) {
        (void)pdos_surf_copy_units(dst, x, y, src, 0, 0, PDOS_SCR_W, PDOS_SCR_H);
    }
    pdos_surf_dirty(dst, 0, 0, dst->w, dst->h);
}

/* OPT-GFX-PC98-05: page 0 holds the DOS screen at its machine's k (640 x 400 on the PC-98 driver) */
static int page_ok(const PdosSurf *p0)
{
    int32_t k = pdos_surf_unit(p0);
    return p0->px != NULL && p0->w == k * PDOS_SCR_W && p0->h == k * PDOS_SCR_H &&
           (size_t)p0->stride * (size_t)p0->h <= sizeof g_snap;
}

static void cover_elem(uint16_t id, int canvas, PdosSurf *s, int32_t x, int32_t y, int k, const uint8_t *rgb8)
{
    PdosElem e;
    memset(&e, 0, sizeof e);
    e.id = id;
    e.canvas = (uint8_t)canvas;
    e.s = s;
    e.x = x;
    e.y = y;
    e.k = (uint8_t)k;
    e.opaque = 1u;
    e.visible = 1u;
    e.rgb8 = rgb8;
    e.rgb_gen = g_cov.gen;
    (void)pdos_compose_elem_set(&e);                 /* a new id goes above every element of its canvas */
}

static void cover_put(void)
{
    PdosMach *m = pdos_mn();
    int32_t cw = 0, ch = 0, sw, sh;
    int32_t k = pdos_surf_unit(&m->page[0]);
    if (!g.entry || !page_ok(&m->page[0])) {
        return;
    }
    if (g_cov.n.px == NULL) {
        pdos_surf_init(&g_cov.n, m->page[0].w, m->page[0].h, 0);
    } else if (g_cov.n.w != m->page[0].w || g_cov.n.h != m->page[0].h) {
        pdos_surf_resize(&g_cov.n, m->page[0].w, m->page[0].h);
    }
    g_cov.n.k = (uint8_t)k;                          /* OPT-GFX-PC98-05: the page's size and k */
    cover_copy(&g_cov.n, 0, 0, &m->page[0]);
    cover_elem(PDOS_PEDIA_COVER_N_ID, PDOS_CV_N, &g_cov.n, 0, 0, 1, NULL);
    if (g_q.a_size != NULL && g_q.a_size(&cw, &ch) && cw > 0 && ch > 0) {
        sw = (cw + 1) / 2 > PDOS_SCR_W ? (cw + 1) / 2 : PDOS_SCR_W;
        sh = (ch + 1) / 2 > PDOS_SCR_H ? (ch + 1) / 2 : PDOS_SCR_H;
        if (g_cov.a.px == NULL) {
            pdos_surf_init(&g_cov.a, k * sw, k * sh, 0);
        } else if (g_cov.a.w != k * sw || g_cov.a.h != k * sh) {
            pdos_surf_resize(&g_cov.a, k * sw, k * sh);
        }
        g_cov.a.k = (uint8_t)k;                      /* OPT-GFX-PC98-05: the page's resolution */
        memset(g_cov.a.px, 0, (size_t)g_cov.a.stride * (size_t)g_cov.a.h);
        cover_copy(&g_cov.a, (sw - PDOS_SCR_W) / 2, (sh - PDOS_SCR_H) / 2, &m->page[0]);
        pdos_dac_to_rgb8(&m->dac, g_cov.rgb);
        g_cov.gen++;
        cover_elem(PDOS_PEDIA_COVER_A_ID, PDOS_CV_A, &g_cov.a, (cw - 2 * sw) / 2, (ch - 2 * sh) / 2, 2, g_cov.rgb);
    }
    if (!g_cov.on) {
        g_d.covers++;
    }
    g_cov.on = 1u;
}

static void cover_drop(void)
{
    if (g_cov.on) {
        pdos_compose_elem_remove(PDOS_PEDIA_COVER_N_ID, PDOS_CV_N);
        pdos_compose_elem_remove(PDOS_PEDIA_COVER_A_ID, PDOS_CV_A);
        pdos_compose_note_n_drawn();
    }
    g_cov.on = 0u;
}

/* extension D7h3 (D7h2's finding 1): the scene below ShowCivilopediaEntry is an N screen when the topmost non-R row
   under its rows 99 and 11 is an N row and ready and no Windows window is over it (pdos_compose_kind's item 2 for
   that row).  The entry's rows are then ready from the entry on, not only from its page's drawing: the N frame
   continues (page 0 as it is, the boxes over it) until the page draws, so the core's presents between the entry
   and ShowPediaEntry show no A frame (the Windows-form screen below for one present, e.g. the city dialog under the
   production list's help).  Below an A screen (the research choice over the play canvas) nothing changes. */
static int n_below_entry(void)
{
    int level;
    if (pdos_compose_wover() != 0) {
        return 0;
    }
    for (level = pdos_scene_depth() - 1; level >= 0; level--) {
        const PdosSceneRow *r = pdos_scene_at(level);
        if (r == NULL || r->cls == PDOS_R || r->row == ROW_ENTRY || r->row == ROW_ENTRY_DLG) {
            continue;
        }
        return r->cls == PDOS_N && pdos_scene_is_ready(r->row);
    }
    return 0;
}

static void entry_begin(const ObsProbe *p)
{
    PdosMach *m = pdos_mn();
    g.entry = 1u;
    g.entry_dlg = 0u;
    g.nopic = (uint8_t)(p->ra == RA_PROD_HELP);      /* R:0ADE:14A6 sets DGROUP:3C62 for O8:062A's call at 14C8 */
    g.below_n = (uint8_t)(pdos_compose_kind() == PDOS_FRAME_N);
    g.drew = 0u;
    g.hold_n = (uint8_t)n_below_entry();
    if (g.hold_n) {
        rows_entry(1);                               /* extension D7h3: the N frame held until the page */
        g_d.holds++;
    }
    if (page_ok(&m->page[0])) {
        memcpy(g_snap, m->page[0].px, (size_t)m->page[0].stride * (size_t)m->page[0].h);
        g_snap_dac = m->dac;
    }
}

static void entry_end(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    int kind;
    if (!g.entry) {
        return;
    }
    cover_drop();                                    /* extension D7h2: the boxes under the page show again */
    if (g.drew && page_ok(&m->page[0])) {
        /* O8:1691..16B4: DOS fills (8, 8, 304, 184) and restores the saved palette, its caller redraws the screen
           (R:0866:25D7 after the production help, R:0238:1B44 after the others): the N page as it was */
        memcpy(m->page[0].px, g_snap, (size_t)m->page[0].stride * (size_t)m->page[0].h);
        pdos_surf_dirty(&m->page[0], 0, 0, m->page[0].w, m->page[0].h);
        pdos_dac_copy_range(&m->dac, &g_snap_dac, 0, 255);
        pdos_compose_note_n_drawn();
        g_d.restores++;
    }
    rows_entry(0);
    kind = g.below_n ? PDOS_EXIT_NONE : PDOS_EXIT_1B44;
    if (g.drew) {
        pdos_fx_exit_set(kind);
    }
    g_d.ends++;
    log_step("pedia_end", g.below_n ? "R:0866:25D7" : "R:0238:1B44", kind, t_us);
    g.entry = 0u;
    g.entry_dlg = 0u;
    g.hold_n = 0u;
    g.page = 0u;
    g.in_page = 0u;
    g.turn = 0u;
    g.drew = 0u;
}

static void page_begin(const ObsProbe *p)
{
    PdosMach *m = pdos_mn();
    int ok = 1;
    int16_t category = arg16(p, 4u, &ok);            /* ShowPediaEntry(window, rect, category, index, title) */
    int16_t index = arg16(p, 5u, &ok);
    int cat = 0;
    int item = 0;
    uint16_t opt;
    uint8_t iface[48];
    PdosRand r;
    g.in_page = 1u;
    g.bmp = 0u;
    if (!ok || !pdos_pedia_from_core(category, index, &cat, &item) || (!g.section && !g.entry)) {
        g_d.unread++;
        return;
    }
    opt = rd16(VA_OPTIONS, &ok);
    if (!ok) {
        opt = 0u;
        g_d.unread++;
    }
    (void)pdos_pedia_data(&g_data, cat == 0 ? item : -1);
    if (g.entry && !g.below_n) {
        pdos_dac_copy_range(&m->dac, &pdos_ma()->dac, 0, 255);   /* the screen's palette below: the play palette */
    }
    memset(iface, 0, sizeof iface);
    pdos_iface_save(iface, g_q.pic(PDOS_F_SP256_PAL));   /* DGROUP:6B34 (O5:16CA..16F3) */
    pdos_fx_rand(&r, EFFECT, pdos_fx_start(EFFECT));
    pdos_pedia_page_base(m, &g_data, cat, item, g.entry && g.nopic, (opt & OPT_TEXT) != 0u, iface, &r, &g.pg);
    g.turn = 0u;
    if (pdos_pedia_page_a(m, &g.pg)) {
        g.b_drawn = 0u;
        g.turn = (uint8_t)(cat == 3);               /* the core waits once (RunPediaModalLoop 1068:1259), DOS twice */
        g_d.pages_a++;
    } else {
        pdos_pedia_page_b(m, &g_data, &g.pg);
        g.b_drawn = 1u;
        g_d.pages_b++;
        if ((opt & OPT_TEXT) != 0u && cat != 3) {
            g_d.skip_a++;                            /* no "*NAME": the core's page A wait without DOS's */
        }
    }
    g.page = 1u;
    if (g.entry) {
        g.drew = 1u;
        rows_entry(1);
        cover_put();                                 /* extension D7h2: above every box */
    }
    pdos_compose_note_n_drawn();
    g_d.pages++;
    log_step("pedia_page", "O8:062A", 100 * cat + (g.b_drawn ? 1 : 0), p->t_us);
}

static void page_b_now(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    if (g_cov.on && g_cov.n.px != NULL && page_ok(&m->page[0])) {
        cover_copy(&m->page[0], 0, 0, &g_cov.n);    /* extension D7h2: page A under page B, whatever drew below */
    }
    (void)pdos_pedia_data(&g_data, g.pg.cat == 0 ? g.pg.item : -1);
    pdos_pedia_page_b(m, &g_data, &g.pg);
    cover_put();                                     /* extension D7h2 */
    g.b_drawn = 1u;
    g_d.pages_b++;
    pdos_compose_note_n_drawn();
    log_step("pedia_page", "O8:087D", 100 * g.pg.cat + 1, t_us);
}

static void page_end(uint64_t t_us)
{
    int was = g.page;
    g.page = 0u;
    g.in_page = 0u;
    g.turn = 0u;
    g.b_drawn = 0u;
    g.bmp = 0u;
    if (was && g.section && !g.entry) {
        index_show(t_us);                            /* O8:0000 -> O8:0066 again with the same start */
    }
}

void pdos_pedia_turn(uint64_t t_us)
{
    if (!g.page || !g.turn) {
        return;
    }
    g.turn = 0u;
    g_d.turns++;
    page_b_now(t_us);                                /* O8:0878 .. 087D: DOS's page B after its page A's key */
}

void pdos_pedia_on_probe(const ObsProbe *p)
{
    if (p->phase == OBS_ENTER) {
        switch (p->id) {
        case OBS_P_ShowCivilopediaSection:
            if (g.section) {
                section_end(p->t_us);                /* a section without its exit: forget it */
            }
            section_begin(p);
            break;
        case OBS_P_ShowCivilopediaEntry:
            if (g.entry) {
                entry_end(p->t_us);
            }
            entry_begin(p);
            break;
        case OBS_P_ShowPediaEntry:
            page_begin(p);
            break;
        case OBS_P_CopyPortToWindow:
            if (p->ra == RA_PAGE_B && g.page && !g.b_drawn && !g.turn) {
                page_b_now(p->t_us);                 /* the core's page B copied (1068:1B49) */
            }
            break;
        default:
            break;
        }
        return;
    }
    if (p->phase == OBS_EXIT) {
        switch (p->id) {
        case OBS_P_ShowPediaEntry:
            OBS_AT_EXIT(OBS_P_ShowPediaEntry);
            page_end(p->t_us);
            break;
        case OBS_P_ShowCivilopediaEntry:
            OBS_AT_EXIT(OBS_P_ShowCivilopediaEntry);
            entry_end(p->t_us);
            break;
        case OBS_P_ShowCivilopediaSection:
            OBS_AT_EXIT(OBS_P_ShowCivilopediaSection);
            section_end(p->t_us);
            break;
        default:
            break;
        }
    }
}

void pdos_pedia_on_event(const ObsEvent *e)
{
    switch (e->type) {
    case OBS_DLG_CREATE:
        if (e->hwnd != 0u && e->u.create.tmpl == TMPL_PEDIA) {
            if (g.entry) {
                g.entry_dlg = e->hwnd;               /* GR_DialogOpen(82h, ...) 1020:0045 */
            } else if (g.section) {
                g.list_dlg = e->hwnd;                /* RunListBoxDialog(82h, ...) at 1068:0544 */
            }
        }
        break;
    case OBS_WND_DESTROY:
        if (e->hwnd != 0u && e->hwnd == g.list_dlg) {
            g.list_dlg = 0u;
        }
        if (e->hwnd != 0u && e->hwnd == g.entry_dlg) {
            g.entry_dlg = 0u;
        }
        break;
    default:
        break;
    }
}

int pdos_pedia_state(uint16_t *dlg)
{
    uint16_t d = g.entry ? g.entry_dlg : g.list_dlg;
    if (dlg != NULL) {
        *dlg = d;
    }
    if (g.page) {
        return g.turn ? PDOS_PEDIA_S_TURN : PDOS_PEDIA_S_PAGE;
    }
    if (g.entry) {
        return PDOS_PEDIA_S_WAIT;                      /* ShowCivilopediaEntry before its page (GR_DialogOpen) */
    }
    if (g.index && g.section) {
        if (g.list_dlg != 0u && g_q.active() == g.list_dlg) {
            return PDOS_PEDIA_S_INDEX;
        }
        return PDOS_PEDIA_S_WAIT;
    }
    return PDOS_PEDIA_S_OFF;
}

int pdos_pedia_shown(void)
{
    return g.page || g.entry || (g.index && g.section);
}

int pdos_pedia_pointer_hidden(void)
{
    return g.page && !g.b_drawn;                     /* O8:063F .. O8:165E: page A's wait shows no pointer */
}

int pdos_pedia_list(uint16_t *dlg, uint16_t *lb)
{
    uint16_t b;
    if (!g.section || g.list_dlg == 0u) {
        return 0;
    }
    b = g_q.list_box(g.list_dlg);
    if (b == 0u) {
        return 0;
    }
    *dlg = g.list_dlg;
    *lb = b;
    return 1;
}

/* the core's list item of index entry k (decision 10's pairing): its position in g_pediaItemsCopy, whose text names
 * the list box's first equal item; -1 none */
static int pick_item(int k)
{
    int16_t ids[5];
    int16_t ends[5];
    int16_t count;
    int ok = 1;
    int i;
    int pos;
    int n;
    uint32_t copy;
    uint32_t sp;
    uint16_t dlg = 0u;
    uint16_t lb = 0u;
    char want[64];
    char have[64];
    if (k < 0 || k >= g.ix.n) {
        return -1;
    }
    for (i = 0; i < 5; i++) {
        ids[i] = (int16_t)rd16(at(VA_SECTION_IDS, 2u * (uint32_t)i), &ok);
        ends[i] = (int16_t)rd16(at(VA_SECTION_ENDS, 2u * (uint32_t)i), &ok);
    }
    count = (int16_t)rd16(VA_ENTRY_COUNT, &ok);
    if (!ok) {
        g_d.unread++;
        return -1;
    }
    pos = pdos_pedia_core_pos(g.ix.icat[k], g.ix.item[k], ids, ends, count);
    if (pos < 0) {
        return -1;
    }
    copy = rd32(VA_ITEMS_COPY, &ok);
    sp = ok && copy != 0u ? rd32(at(copy, 4u * (uint32_t)pos), &ok) : 0u;
    if (!ok || sp == 0u || !rd_str(sp, want, sizeof want) || !pdos_pedia_list(&dlg, &lb)) {
        if (!ok) {
            g_d.unread++;
        }
        return -1;
    }
    n = g_q.lb_count(lb);
    for (i = 0; i < n; i++) {
        if (g_q.lb_item(lb, i, have, (int)sizeof have) >= 0 && strcmp(have, want) == 0) {
            return i;                                /* OnCivilopediaListSelect 1068:05B8: the first equal text */
        }
    }
    return -1;
}

void pdos_pedia_decide(int kind, unsigned vk, int right, int32_t x, int32_t y, uint64_t t_us, PdosRdIn *out)
{
    int k = -1;
    int hit;
    (void)vk;
    memset(out, 0, sizeof *out);
    if (g.page) {
        /* the page's wait (R:1459:0918: any key or mouse button; O8:0878 and O8:16A0) */
        if (kind == 2) {
            return;                                  /* a release: the press decided */
        }
        if (g.turn) {
            pdos_pedia_turn(t_us);                   /* a terrain's page A: DOS's page B, the core still waits */
            return;
        }
        out->dlg = g.entry ? g.entry_dlg : g.list_dlg;
        /* RunPediaModalLoop's continue: WM_CHAR 0Dh (1068:27AB) or command 65h.  Return, and Space while its OK has
           the focus (BN_CLICKED), are that continue in the core already: passed, as the Windows graphics take them;
           every other key and button Return */
        if (kind == 0 && ((vk & 0xFFu) == 0x0Du || ((vk & 0xFFu) == 0x20u && g_q.focus_ok(out->dlg)))) {
            out->act = (uint8_t)PDOS_RDV_PASS;
            g_d.passes++;
            return;
        }
        out->act = (uint8_t)PDOS_RDV_RETURN;
        return;
    }
    if (!g.section || !g.index || g.entry || g.list_dlg == 0u) {
        return;
    }
    out->dlg = g.list_dlg;
    if (kind == 0) {
        hit = PDOS_PEDIA_HIT_EXIT;                   /* O8:0474..048F: any key, row -1, column 2 */
    } else if (kind == 1) {
        hit = pdos_pedia_index_hit(&g.ix, right, x, y, &k);
    } else {
        return;                                      /* a release: the press decided */
    }
    switch (hit) {
    case PDOS_PEDIA_HIT_ENTRY: {
        int item = pick_item(k);
        if (item >= 0) {
            out->act = (uint8_t)PDOS_RDV_PICK;       /* O8:05EB..0603: O8:062A(item, category) */
            out->k = (int16_t)item;
            g_d.picks++;
            log_step("pedia_pick", "O8:0603", item, t_us);
        } else {
            g_d.pick_none++;
        }
        break;
    }
    case PDOS_PEDIA_HIT_MORE:
        g.start = (int16_t)pdos_pedia_index_next(&g.ix);   /* O8:0025..0037 */
        g_d.mores++;
        index_show(t_us);
        break;
    case PDOS_PEDIA_HIT_EXIT:
        out->act = (uint8_t)PDOS_RDV_ESCAPE;         /* O8:003C..0040: -2 ends the index (the dialog's cancel, FCE) */
        g_d.exits++;
        break;
    default:
        break;                                       /* O8:05C8: the index drawn again, nothing changes */
    }
}

/* the bitmap of the pedia port now (g_pediaPort +1Ah), 0 when unreadable */
static uint16_t port_bitmap(void)
{
    int ok = 1;
    uint16_t h = rd16(at(VA_PEDIA_PORT, OF_PORT_BITMAP), &ok);
    return ok ? h : 0u;
}

/* dialog 130 of the section or the entry, or one of its controls */
static int own_window(uint16_t key)
{
    uint16_t a = g.section ? g.list_dlg : 0u;
    uint16_t b = g.entry ? g.entry_dlg : 0u;
    if (key == 0u) {
        return 0;
    }
    if (key == a || key == b) {
        return 1;
    }
#if CIV_OBSERVER
    {
        W16qWnd w;
        if (w16q_wnd(key, &w) && w.parent != 0u && (w.parent == a || w.parent == b)) {
            return 1;
        }
    }
#endif
    return 0;
}

int pdos_pedia_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res)
{
    if (rule_set != PDOS_RS_DOS || key == 0u || (!g.section && !g.entry)) {
        return 0;                                    /* only while the Civilopedia runs */
    }
    if (kind == PDOS_SK_WINDOW && own_window(key)) {
        int32_t w = pdos_shadow_logical_size(dev_w);
        int32_t h = pdos_shadow_logical_size(dev_h);
        res->res = PDOS_RES_LOGICAL;
        res->w = w < 1 ? 1 : w;
        res->h = h < 1 ? 1 : h;
        return 1;
    }
    if (kind == PDOS_SK_BITMAP && g.in_page && (key == g.bmp || key == port_bitmap())) {
        g.bmp = key;                                 /* the pedia port's bitmap (GR_PortOpen 1068:070B) */
        res->res = PDOS_RES_MAP;
        res->w = dev_w < 1 ? 1 : dev_w;
        res->h = dev_h < 1 ? 1 : dev_h;
        return 1;
    }
    return 0;
}

void pdos_pedia_absorb(void)
{
    g_d.absorbed++;
}

void *pdos_pedia_mark(void)
{
    return &g_mark;
}

int pdos_pedia_owns(PdosShadow *s)
{
    return s != NULL && pdos_shadow_ctx(s) == (void *)&g_mark;
}

void pdos_pedia_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
}

void pdos_pedia_reset(void)
{
    if (g_q.read == NULL) {
        pdos_pedia_set_query(NULL);
    }
    memset(&g, 0, sizeof g);
    memset(&g_d, 0, sizeof g_d);
    memset(&g_data, 0, sizeof g_data);
    host_free(g_mem);                                /* the programs' machine: made again at the next run */
    g_mem = NULL;
    if (g_cov.on) {                                  /* extension D7h2: no element left on a freed surface */
        pdos_compose_elem_remove(PDOS_PEDIA_COVER_N_ID, PDOS_CV_N);
        pdos_compose_elem_remove(PDOS_PEDIA_COVER_A_ID, PDOS_CV_A);
    }
    pdos_surf_free(&g_cov.n);
    pdos_surf_free(&g_cov.a);
    memset(&g_cov, 0, sizeof g_cov);
}

const PdosPediaDiag *pdos_pedia_diag(void)
{
    return &g_d;
}

static size_t line_field(size_t pos, const char *name, uint32_t v)
{
    char digits[10];
    size_t n = 0u;
    if (pos + 1u < sizeof g_line) {
        g_line[pos++] = ' ';
    }
    while (*name != '\0' && pos + 1u < sizeof g_line) {
        g_line[pos++] = *name++;
    }
    if (pos + 1u < sizeof g_line) {
        g_line[pos++] = ' ';
    }
    do {
        digits[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < sizeof digits);
    while (n > 0u && pos + 1u < sizeof g_line) {
        g_line[pos++] = digits[--n];
    }
    g_line[pos] = '\0';
    return pos;
}

const char *pdos_pedia_diag_line(void)
{
    size_t pos;
    memcpy(g_line, "pedia", 6u);
    pos = 5u;
    pos = line_field(pos, "indexes", g_d.indexes);
    pos = line_field(pos, "pages", g_d.pages);
    pos = line_field(pos, "pages_a", g_d.pages_a);
    pos = line_field(pos, "pages_b", g_d.pages_b);
    pos = line_field(pos, "turns", g_d.turns);
    pos = line_field(pos, "picks", g_d.picks);
    pos = line_field(pos, "pick_none", g_d.pick_none);
    pos = line_field(pos, "mores", g_d.mores);
    pos = line_field(pos, "exits", g_d.exits);
    pos = line_field(pos, "passes", g_d.passes);
    pos = line_field(pos, "nopic", g_d.nopic);
    pos = line_field(pos, "cell_none", g_d.cell_none);
    pos = line_field(pos, "pic_missing", g_d.pic_missing);
    pos = line_field(pos, "skip_a", g_d.skip_a);
    pos = line_field(pos, "restores", g_d.restores);
    pos = line_field(pos, "ends", g_d.ends);
    pos = line_field(pos, "absorbed", g_d.absorbed);
    pos = line_field(pos, "unread", g_d.unread);
    pos = line_field(pos, "covers", g_d.covers);    /* extension D7h2 */
    (void)line_field(pos, "holds", g_d.holds);      /* extension D7h3 */
    return g_line;
}
