/*
 * pdos_rdlg.c - the class R dialogs of extension D7f (pdos_rdlg.h; docs/ext-D7f-record.md).  The pure parts first
 * (the production rows, the list window and pick, the entry's field, the stack popup, the buy text), then the observer
 * side (CIV_OBSERVER): the dialogs found at their creation, their DOS elements built from the core's control tree and
 * state, area C's decisions and the translations' acts.  What a box holds and how it is drawn is the program's own
 * routines, run with the words they read filled here (recomp/editions/pdos_rc.h).  Portable C (prompt 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_rdlg.h"
#include "pdos_adapt.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_pend.h"
#include "pdos_registry.h"
#include "pdos_reskin.h"
#include "pdos_scene.h"
#include "pdos_scn_custom.h"
#include "pdos_scn_pedia.h"                  /* extension D7h: the Civilopedia's list */
#include "pdos_seq.h"
#include "pdos_shapes.h"
#include "pdos_shapes98.h"                       /* OPT-GFX-PC98-05 */
#include "pdos_ui.h"
#include "../../platform/w16/host.h"
#include "../../recomp/editions/pdos_rc.h"
#if CIV_OBSERVER
#include "observe.h"
#include "w16_obs.h"
#endif

/* ---- the queries ---------------------------------------------------------------------------------------------- */
static const uint8_t *def_str(int table, uint32_t i, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_str(table, i, len) : NULL;
}

static const uint8_t *def_tab(int table, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table(table, len) : NULL;
}

static const PdosShape *def_shape(int family, int index)
{
    return pdos_assets_status() == PDOS_OK ? pdos_shape(family, index) : NULL;
}

static PdosRdQ g_q = {def_str, def_tab, def_shape};

void pdos_rdlg_set_query(const PdosRdQ *q)
{
    g_q.str = (q != NULL && q->str != NULL) ? q->str : def_str;
    g_q.tab = (q != NULL && q->tab != NULL) ? q->tab : def_tab;
    g_q.shape = (q != NULL && q->shape != NULL) ? q->shape : def_shape;
}

/* ---- the program's side: its DGROUP words and the calls it makes ------------------------------------------------- */
#define DS PDOS_RC_DS                     /* (also the stack's: a routine names its locals through ds) */
#define CS_ENTRY 0x2374u                  /* the overlays' places */
#define CS_NOTE98 0x1E00u
#define BP 0xFE00u                        /* the frame of a run that starts inside a routine */
#define SP_IN (BP - 0x180u)
#define D_PORTP 0x00AAu
#define D_PORTP98 0x1BE6u
#define D_PORT 0x6A00u                    /* the port's record: +0Eh background, +10h font */
#define D_TYPES 0x112Au                   /* a unit type's name, 22h bytes each */
#define D_TYPES98 0x11D6u
#define D_OPTIONS 0x19C0u
#define D_OPTIONS98 0x1AA4u
#define D_HELP 0x2FA0u
#define D_CARET 0x68CCu
#define D_CELL_W 0x68CEu
#define D_CELL_X 0x68D0u
#define D_CITY_STATUS 0x70F2u
#define D_UNITS 0x81D4u                   /* +0 flags, +3 type, +0Ah next, +0Bh home: as the core's */
#define D_UNITS98 0x0CE0u                 /* in the segment [7494] */
#define D_UNITSEG98 0x7494u
#define D_ADVICE 0xB220u
#define D_ADVICE98 0x9D54u
#define D_TEXT 0xBA06u
#define D_TEXT98 0xA3EAu
#define D_HUMAN 0xD7EEu
#define D_MOUSE_X 0xDB3Cu
#define D_MOUSE_Y 0xDB3Eu
#define TEXT_ROOM 0x4000u                 /* a text's bytes, below the stack */
#define UNIT_BYTES 12u
#ifdef CIV_NO_DOS
#define NO_RC(name)                                                                                                  \
    static int name(DosCpu *c)                                                                                       \
    {                                                                                                                \
        (void)c;                                                                                                     \
        return DOSC_LOST;                                                                                            \
    }
NO_RC(rc_entry)
NO_RC(rc_stack)
NO_RC(rc_prod)
NO_RC(rc_buy)
NO_RC(rc_note)
NO_RC(rc_wrap)
#undef NO_RC
#endif
#ifdef CIV_NO_PC98
static int rc_stack98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_note98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
/*@RECOMP*/

/* One run of the program.  What a hook has to draw goes to p (NULL: nothing is drawn); what it has to tell stays here. */
typedef struct Run {
    uint8_t *mem;
    PdosPort *p;
    PdosMach *m;
    int pc98;
    int x, y, w, h, c, line;             /* the box: place, size, colour, outline */
    /* the entry */
    const PdosRdField *f;
    const uint8_t *prompt;
    int nth;                             /* the recolouring wanted, 0 or 1 */
    /* the stack */
    PdosRdUnit *u;                       /* the units: written when `read` */
    int n, max, read, civ;
    int texts;                           /* the lines drawn for the last unit */
    PdosRdUnitFn unit;
    /* the texts */
    const char *num[2];                  /* the buy question's numbers */
    int nnum;
    const uint8_t *city;                 /* the city's name */
    int measure;                         /* a note: its box only */
    int lines;                           /* a note's lines: given, or counted */
    uint32_t steps;
    const uint8_t *title;
    uint8_t *text;
    int boxed;                           /* the menu box was reached */
} Run;

static uint32_t get16(const Run *q, uint32_t off)
{
    return (uint32_t)q->mem[DS * 16u + off] | ((uint32_t)q->mem[DS * 16u + off + 1u] << 8);
}

static void put16(Run *q, uint32_t off, int v)
{
    q->mem[DS * 16u + off] = (uint8_t)v;
    q->mem[DS * 16u + off + 1u] = (uint8_t)((unsigned)v >> 8);
}

static void run_open(Run *q)
{
    memset(q, 0, sizeof *q);
    q->mem = (uint8_t *)host_alloc(DOSC_MEM);
    put16(q, D_PORTP, D_PORT);
    put16(q, D_PORTP98, D_PORT);
}

static void run_close(Run *q)
{
    host_free(q->mem);
    q->mem = NULL;
}

/* the program's texts a routine copies, from the tables */
static const uint8_t *text_at(uint16_t off, int pc98, uint32_t *len)
{
    static const struct {
        uint16_t off;
        uint8_t pc98, i;
        int table;
    } t[] = {
        {0x2224u, 0u, 0u, PDOS_T_STACK_VETERAN}, {0x1F06u, 1u, 0u, PDOS_T_STACK_VETERAN},
        {0x222Au, 0u, 0u, PDOS_T_PROD_TEXTS}, {0x2242u, 0u, 1u, PDOS_T_PROD_TEXTS},
        {0x266Eu, 0u, 0u, PDOS_T_BUY_TEXTS}, {0x2680u, 0u, 1u, PDOS_T_BUY_TEXTS},
        {0x2684u, 0u, 2u, PDOS_T_BUY_TEXTS}, {0x2691u, 0u, 3u, PDOS_T_BUY_TEXTS},
        {0x2693u, 0u, 4u, PDOS_T_BUY_TEXTS}, {0x26A3u, 0u, 5u, PDOS_T_BUY_TEXTS},
    };
    size_t i;
    for (i = 0u; i < sizeof t / sizeof t[0]; i++) {
        if (t[i].off == off && t[i].pc98 == (uint8_t)pc98) {
            return g_q.str(t[i].table, t[i].i, len);
        }
    }
    return NULL;
}

/* src (n bytes at most, to its NUL) at `at` of the program's DGROUP, terminated */
static void put_text(Run *q, uint32_t at, const uint8_t *src, size_t n)
{
    uint8_t *d = q->mem + DS * 16u;
    size_t i = 0u;
    while (i < n && src[i] != 0u && at + 1u < SP_IN - 0x100u) {
        d[at++] = src[i++];
    }
    d[at] = 0u;
}

static void hook_strcpy(Run *q, DosCpu *c, int cat)
{
    uint8_t *d = q->mem + DS * 16u;
    uint32_t at = dosc_arg(c, DOSC_FAR, 0);
    uint16_t src = dosc_arg(c, DOSC_FAR, 1);
    uint32_t len = 0u;
    const uint8_t *s = text_at(src, q->pc98, &len);
    while (cat && d[at] != 0u && at < SP_IN - 0x100u) {
        at++;
    }
    if (s == NULL) {
        s = d + src;
        len = TEXT_ROOM < 0x10000u - src ? TEXT_ROOM : 0x10000u - src;
    }
    put_text(q, at, s, len);
    c->ax = dosc_arg(c, DOSC_FAR, 0);
}

static void copy_cut(uint8_t *dst, size_t cap, const uint8_t *s)
{
    size_t n = 0u;
    while (s[n] != 0u && n + 1u < cap) {
        dst[n] = s[n];
        n++;
    }
    dst[n] = 0u;
}

static void unit_name_hook(Run *q, int home, uint8_t *dst, size_t cap);

/* a line of the stack: a unit's name, then its home city */
static void stack_text(Run *q, const uint8_t *t, int x, int y, int colour)
{
    int i = q->n - 1;
    if (i < 0 || i >= q->max) {
        return;
    }
    if (q->read) {
        copy_cut(q->texts == 0 ? q->u[i].name : q->u[i].home, sizeof q->u[i].name, t);
    } else {
        (void)pdos_text_t(q->p, t, (int16_t)x, (int16_t)y, (uint16_t)colour);
    }
    q->texts++;
}

static int run_hook(DosCpu *c, int kind, uint32_t value)
{
    Run *q = (Run *)c->ctx;
    int a[7];
    int i;
    const uint8_t *s;
    if (kind == DOSC_PROBE) {
        if (q->f != NULL && c->ip == 0x0414u) {
            dosc_w16(c, c->ss, (uint16_t)(c->sp + 8u), (uint16_t)q->f->n);     /* the field's cells: civ64's */
        } else if (q->f != NULL) {
            put16(q, D_CARET, q->f->caret - q->f->first);
        }
        return 0;
    }
    if (kind != DOSC_FAR && kind != DOSC_NEAR) {
        return DOSC_WAIT;
    }
    kind = DOSC_FAR;                      /* (a near call comes behind its push cs) */
    for (i = 0; i < 7; i++) {
        a[i] = (int16_t)dosc_arg(c, kind, (unsigned)i);
    }
    s = q->mem + DS * 16u + (uint16_t)a[0];
    switch (value) {
    /* --- drawing --- */
    case 0x00000BFAu:
        q->x = a[1];
        q->y = a[2];
        q->w = a[3];
        q->h = a[4];
        q->c = a[5];
        if (q->p != NULL) {
            pdos_fill_rect(q->p, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (uint8_t)a[5]);
        }
        break;
    case 0x032101AAu:                     /* the PC-98's, a surface of k 2 in DOS pixels */
        pdos_fill_rect(q->p, (int16_t)(a[0] / 2), (int16_t)(a[1] / 2), (int16_t)(a[2] / 2), (int16_t)(a[3] / 2),
                       (uint8_t)(PDOS_P98_MAP_DAC + (unsigned)a[4]));
        break;
    case 0x1D050A05u:
        q->line = a[4];
        if (q->p != NULL) {
            pdos_outline(q->p, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint16_t)a[4]);
        }
        break;
    case 0x124309B8u:
        pdos_p98_frame(q->p, a[0], a[1], a[2], a[3], (uint8_t)(PDOS_P98_MAP_DAC + (unsigned)a[4]));
        break;
    case 0x1D05096Cu:
        q->x = a[0];
        q->y = a[1];
        q->w = a[2];
        q->h = a[3];
        if (q->measure) {
            return DOSC_WAIT;
        }
        if (q->p != NULL) {
            pdos_box(q->m, q->p, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint16_t)a[4]);
        }
        break;
    case 0x12430914u:
        pdos_p98_box(q->p, (int)PDOS_P98W_PLAY, a[0], a[1], a[2], a[3]);
        break;
    case 0x00000784u:                     /* the cursor: on, then off */
        if (q->nth-- == 0) {
            pdos_recolour(q->p, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3], (uint16_t)a[4], (uint8_t)a[5],
                          (uint8_t)a[6]);
            return DOSC_WAIT;
        }
        break;
    case 0x0182005Cu:
        if (q->u != NULL) {
            stack_text(q, s, a[1], a[2], a[3]);
        } else if (q->f != NULL) {
            if (q->prompt != NULL) {
                (void)pdos_text_t(q->p, q->prompt, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
            }
        } else {
            q->lines++;                   /* a line of a text counted */
        }
        break;
    case 0x03210078u:
        stack_text(q, s, a[1] / 2, a[2] / 2, (int)PDOS_P98_MAP_DAC + a[3]);
        break;
    case 0x0182002Au:                     /* a cell's byte, opaque */
        q->p->style = 1u;
        q->p->bg = (uint8_t)get16(q, D_PORT + 0x0Eu);
        (void)pdos_text(q->p, s, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        break;
    case 0x018200B3u:
    case 0x032100E0u:                     /* a note's title */
        if (q->measure) {
            return DOSC_WAIT;
        }
        q->p->font = (uint16_t)get16(q, D_PORT + 0x10u);
        if (q->title != NULL) {
            pdos_text_centred(q->p, q->title, (int16_t)(q->pc98 ? a[1] / 2 : a[1]), (int16_t)(q->pc98 ? a[2] / 2 : a[2]),
                              (uint16_t)(q->pc98 ? (int)PDOS_P98_MAP_DAC + a[3] : a[3]));
        }
        break;
    case 0x1F4D0088u:
    case 0x1487009Eu:                     /* its text */
        if (q->text != NULL) {
            int k = q->pc98 ? 2 : 1;
            (void)pdos_wrap_draw(q->p, q->text, (int16_t)(a[0] / k), (int16_t)(a[1] / k), (int16_t)(a[2] / k),
                                 (uint16_t)(q->pc98 ? (int)PDOS_P98_MAP_DAC + a[3] : a[3]));
        }
        break;
    case 0x1AEA0FB3u:
    case 0x10160F12u: {                   /* a unit: the next of the stack */
        int k = q->pc98 ? 2 : 1;
        if (q->n >= q->max) {
            return DOSC_WAIT;
        }
        if (q->read) {
            q->u[q->n].id = (int16_t)a[1];
        } else if (q->unit != NULL) {
            q->unit(q->p, q->civ, q->u[q->n].id, (int16_t)(a[2] / k), (int16_t)(a[3] / k));
        } else if (q->civ >= 0 && q->civ < 8 && q->u[q->n].type < 28u) {
            const PdosShape *sh = g_q.shape(PDOS_SH_ICON, 64 + 32 * q->civ + (int)q->u[q->n].type);
            if (sh != NULL) {
                (void)pdos_sprite_clipped(q->p, (int16_t)(a[2] / k), (int16_t)(a[3] / k), sh);
            }
        }
        q->n++;
        q->texts = 0;
        break;
    }
    /* --- texts and numbers --- */
    case 0x20451E62u:
    case 0x1AC308BCu:
        hook_strcpy(q, c, 0);
        break;
    case 0x20451E22u:
    case 0x1AC3087Cu:
        hook_strcpy(q, c, 1);
        break;
    case 0x20451E94u:
        c->ax = (uint16_t)strlen((const char *)s);
        break;
    case 0x20451F6Au:                     /* a number of the buy question: the core's digits */
        put_text(q, (uint16_t)a[1], (const uint8_t *)q->num[q->nnum > 0], strlen(q->num[q->nnum > 0]));
        q->nnum++;
        c->ax = (uint16_t)a[1];
        break;
    case 0x145908C6u:
    case 0x194C0998u: {                   /* a city's name behind the text */
        uint32_t at = q->pc98 ? D_TEXT98 : D_TEXT;
        uint8_t name[sizeof q->u->home];
        at += (uint32_t)strlen((const char *)q->mem + DS * 16u + at);
        if (q->u != NULL) {
            unit_name_hook(q, a[0], name, sizeof name);
            put_text(q, at, name, sizeof name);
        } else if (q->f != NULL) {
            int k = q->f->cells - q->f->first;
            put_text(q, at, q->f->cell + q->f->first, (size_t)(k < 0 ? 0 : k < q->f->n ? k : q->f->n));
        } else if (q->city != NULL) {
            put_text(q, at, q->city, TEXT_ROOM);
        }
        break;
    }
    case 0x0000078Bu:
        if (q->f == NULL && ++q->steps >= (1u << 20)) {
            q->lines++;
            return DOSC_WAIT;             /* a word wider than the lines: the program would go on for ever */
        }
        c->ax = (uint16_t)pdos_char_width(a[0], (int)(uint8_t)a[1]);
        break;
    case 0x000007C3u:
        c->ax = 0u;                       /* (only counted: no line comes to the screen's end) */
        break;
    case 0x1F4D01ADu:
    case 0x1487022Au:
        c->ax = (uint16_t)q->lines;
        break;
    case 0x02380008u:                     /* the menu box */
        q->x = a[1];
        q->y = a[2];
        q->boxed = 1;
        return DOSC_WAIT;
    /* --- the machine --- */
    case 0x01820134u:
    case 0x01A80250u:
    case 0x01A80268u:
    case 0x08661089u:
    case 0x086625B6u:
    case 0x1F4D0471u:
    case 0x0000041Cu:
    case 0x054C134Cu:
    case 0x054C2C9Eu:
    case 0x148704ACu:
        break;
    case 0x1AC301A0u:                     /* the PC-98's stack check */
        dosc_ret(c, kind, 0);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    default:
        return DOSC_WAIT;
    }
    dosc_ret(c, kind, 0);
    return 0;
}

/* rc from cs:ip: a routine with its arguments, or (inside) one of its parts with its frame at BP */
static void run_at(Run *q, int (*rc)(DosCpu *), uint16_t cs, uint16_t ip, int inside, int a0, int a1)
{
    DosCpu c;
    memset(&c, 0, sizeof c);
    c.mem = q->mem;
    c.hook = run_hook;
    c.ctx = q;
    c.ds = c.es = c.ss = DS;
    c.sp = (uint16_t)(inside ? SP_IN : PDOS_RC_SP);
    if (inside) {
        c.bp = BP;
        put16(q, BP + 6u, a0);
        put16(q, BP + 8u, a1);
        c.cs = cs;
        c.ip = ip;
    } else {
        dosc_push(&c, 0u);
        dosc_push(&c, (uint16_t)a1);
        dosc_push(&c, (uint16_t)a0);
        dosc_enter(&c, cs, ip, 1);
    }
    (void)rc(&c);
}

/* ---- the production menu (R:0ADE:0421) ---------------------------------------------------------------------------- */
/* whether the program pages its menu of 1 + n entries for civilization civ's city with that status */
static int prod_paged(int n, int civ, int human, int status)
{
    Run q;
    int paged;
    run_open(&q);
    put16(&q, BP - 0x0Au, 1 + n);
    put16(&q, D_HUMAN, human);
    q.mem[DS * 16u + D_CITY_STATUS] = (uint8_t)status;
    run_at(&q, rc_prod, 0x0ADEu, 0x08DDu, 1, civ, 0);
    paged = get16(&q, BP - 0x13Au) != 0u;
    run_close(&q);
    return paged;
}

int pdos_rd_prod_pages(int n, int nopage)
{
    return prod_paged(n, 0, nopage != 0, 0);
}

/* its menu box: the font (the play font 1 before it), the place, the help line */
static int prod_menu(int n, int paged, Run *q)
{
    int font;
    run_open(q);
    put16(q, D_PORT + 0x10u, 1);
    put16(q, BP - 0x0Au, 1 + n);
    put16(q, BP - 0x13Au, paged != 0);
    run_at(q, rc_prod, 0x0ADEu, 0x1438u, 1, 0, 0);
    font = (int)get16(q, D_PORT + 0x10u);
    q->h = (int)get16(q, D_HELP);
    run_close(q);
    return font;
}

int pdos_rd_prod_font(int n, int paged)
{
    Run q;
    return prod_menu(n, paged, &q);
}

int pdos_rd_prod_rows(int n, int nunits, int page, int16_t *items, int max)
{
    int a = 0;
    int b = n;
    int r = 0;
    int i;
    if (items == NULL || max < 1 || n < 0) {
        return 0;
    }
    if (nunits < 0) {
        nunits = 0;
    }
    if (nunits > n) {
        nunits = n;
    }
    if (page == 1) {
        b = nunits;                                             /* the units, then the other page's row */
    } else if (page == 2) {
        a = nunits;                                             /* the units skipped */
    }
    for (i = a; i < b && r < (page != 0 ? max - 1 : max); i++) {
        items[r++] = (int16_t)i;
    }
    if (page != 0) {
        items[r++] = PDOS_RL_MORE;
    }
    return r;
}

/* ---- Find City's window ------------------------------------------------------------------------------------------- */
int pdos_rd_window(int n, int rows, int first, int bar)
{
    int maxf;
    if (rows < 1) {
        rows = 1;
    }
    maxf = n - rows > 0 ? n - rows : 0;
    if (bar < first) {
        first = bar;
    }
    if (bar >= first + rows) {
        first = bar - rows + 1;
    }
    if (first > maxf) {
        first = maxf;
    }
    return first < 0 ? 0 : first;
}

/* ---- the list box pick ---------------------------------------------------------------------------------------------- */
#define VK_PRIOR_ 0x21u
#define VK_NEXT_ 0x22u
#define VK_END_ 0x23u
#define VK_HOME_ 0x24u
#define SCAN_PRIOR 0x149u                  /* the extended keys' scan codes (set 1, | 100h) */
#define SCAN_NEXT 0x151u
#define SCAN_END 0x14Fu
#define SCAN_HOME 0x147u
/* a step: a key (its press and release, 2 events) or a click (move, press, release: 3), the events counted in *used */
static int step_key(PdosRdStep *out, int n, int *used, uint16_t vk, uint16_t scan)
{
    memset(&out[n], 0, sizeof out[n]);
    out[n].vk = vk;
    out[n].scan = scan;
    *used += 2;
    return n + 1;
}

static int step_click(PdosRdStep *out, int n, int *used, int16_t x, int16_t y)
{
    memset(&out[n], 0, sizeof out[n]);
    out[n].click = 1u;
    out[n].x = x;
    out[n].y = y;
    *used += 3;
    return n + 1;
}

/* user_listbox.c ensure_visible and clamp_top (one column): the first shown item once item i is selected */
static int lb_top_for(const PdosRdLb *lb, int i, int top)
{
    int maxt = lb->n - lb->rows > 0 ? lb->n - lb->rows : 0;
    if (i >= top && i < top + lb->rows) {
        return top;                                              /* shown: no scroll */
    }
    top = i < top ? i : i - lb->rows + 1;
    if (top > maxt) {
        top = maxt;
    }
    return top < 0 ? 0 : top;
}

/* the middle of the shown row r (0: the first shown) */
static int lb_click(const PdosRdLb *lb, PdosRdStep *out, int n, int *used, int r)
{
    int16_t x = (int16_t)((lb->l + lb->r) / 2);
    int16_t y = (int16_t)(lb->t + r * lb->item_h + lb->item_h / 2);
    return step_click(out, n, used, x, y);
}

/* ---- extension D7h: the multicolumn list box (user_listbox.c vis_cols, max_top, clamp_top, ensure_visible, keydown,
 * item_rect) ---- */
static int mc_vis(const PdosRdLb *lb)
{
    int c = (lb->r - lb->l) / lb->colw;
    return c > 0 ? c : 1;
}

static int mc_clamp(const PdosRdLb *lb, int top)
{
    int cols = (lb->n + lb->rows - 1) / lb->rows;
    int first = cols - mc_vis(lb);
    int maxt = first > 0 ? first * lb->rows : 0;
    top -= top % lb->rows;
    if (top > maxt) {
        top = maxt;
    }
    return top < 0 ? 0 : top;
}

static int mc_shown(const PdosRdLb *lb, int i, int top)
{
    return i >= top && i < top + mc_vis(lb) * lb->rows;
}

static int mc_top_for(const PdosRdLb *lb, int i, int top)
{
    int col = i / lb->rows;
    if (mc_shown(lb, i, top)) {
        return top;
    }
    top = i < top ? col * lb->rows : (col - mc_vis(lb) + 1) * lb->rows;
    return mc_clamp(lb, top);
}

static int mc_click(const PdosRdLb *lb, PdosRdStep *out, int n, int *used, int i, int top)
{
    int col = i / lb->rows - top / lb->rows;
    int16_t x = (int16_t)(lb->l + col * lb->colw + lb->colw / 2);
    int16_t y = (int16_t)(lb->t + (i % lb->rows) * lb->item_h + lb->item_h / 2);
    return step_click(out, n, used, x, y);
}

static int mc_pick(const PdosRdLb *lb, int k, PdosRdStep *out, int room, int16_t *psel, int16_t *ptop)
{
    int sel = lb->sel;
    int top = mc_clamp(lb, lb->top);
    int focus = lb->focus != 0u;
    int page = lb->rows * mc_vis(lb);
    int n = 0;
    int used = 0;
    int guard;
    if (sel == k) {
        *psel = (int16_t)sel;
        *ptop = (int16_t)top;
        return 0;
    }
    for (guard = 0; guard < PDOS_RD_STEPS && sel != k; guard++) {
        int i;
        if (mc_shown(lb, k, top)) {
            if (used + 3 > room) {
                break;
            }
            n = mc_click(lb, out, n, &used, k, top);         /* WM_LBUTTONDOWN: the focus, item k selected */
            sel = k;
            break;
        }
        if (!focus) {
            int last = top + page - 1 < lb->n - 1 ? top + page - 1 : lb->n - 1;
            if (used + 3 > room) {
                break;
            }
            i = k < top ? top : last;
            n = mc_click(lb, out, n, &used, i, top);         /* the shown item nearest k: the focus */
            sel = i;
            focus = 1;
            continue;
        }
        if (used + 2 > room) {
            break;
        }
        if (sel < 0 || mc_shown(lb, k, mc_clamp(lb, 0))) {
            n = step_key(out, n, &used, VK_HOME_, SCAN_HOME);  /* keydown: without a selection every key selects 0 */
            i = 0;
        } else if (mc_shown(lb, k, mc_top_for(lb, lb->n - 1, top))) {
            n = step_key(out, n, &used, VK_END_, SCAN_END);
            i = lb->n - 1;
        } else if (k > sel) {
            n = step_key(out, n, &used, VK_NEXT_, SCAN_NEXT);
            i = sel + page;
        } else {
            n = step_key(out, n, &used, VK_PRIOR_, SCAN_PRIOR);
            i = sel - page;
        }
        if (i < 0) {
            i = 0;
        }
        if (i > lb->n - 1) {
            i = lb->n - 1;
        }
        sel = i;
        top = mc_top_for(lb, i, top);
    }
    if (n == 0) {
        return -1;
    }
    *psel = (int16_t)sel;
    *ptop = (int16_t)top;
    return n;
}
/* ---- end of extension D7h ---- */

int pdos_rd_lb_pick(const PdosRdLb *lb, int k, PdosRdStep *out, int room, int16_t *psel, int16_t *ptop)
{
    int sel;
    int top;
    int focus;
    int n = 0;
    int used = 0;
    int guard;
    if (lb == NULL || lb->n <= 0 || lb->rows < 1 || lb->item_h < 1 || k < 0 || k >= lb->n) {
        return -1;
    }
    if (lb->colw > 0) {
        return mc_pick(lb, k, out, room, psel, ptop);      /* extension D7h */
    }
    sel = lb->sel;
    top = lb->top;
    focus = lb->focus != 0u;
    if (sel == k) {
        *psel = (int16_t)sel;
        *ptop = (int16_t)top;
        return 0;
    }
    for (guard = 0; guard < PDOS_RD_STEPS && sel != k; guard++) {
        int i;
        if (k >= top && k < top + lb->rows) {
            if (used + 3 > room) {
                break;
            }
            n = lb_click(lb, out, n, &used, k - top);            /* WM_LBUTTONDOWN: the focus, item k selected */
            sel = k;
            break;
        }
        if (!focus) {
            if (used + 3 > room) {
                break;
            }
            i = k < top ? top : (top + lb->rows - 1 < lb->n - 1 ? top + lb->rows - 1 : lb->n - 1);
            n = lb_click(lb, out, n, &used, i - top);            /* the shown row nearest k: the focus */
            sel = i;
            focus = 1;
            continue;
        }
        if (used + 2 > room) {
            break;
        }
        if (sel < 0 || k < lb->rows) {
            n = step_key(out, n, &used, VK_HOME_, SCAN_HOME);    /* keydown: without a selection every key selects 0 */
            i = 0;
        } else if (k >= lb->n - lb->rows) {
            n = step_key(out, n, &used, VK_END_, SCAN_END);
            i = lb->n - 1;
        } else if (k > sel) {
            n = step_key(out, n, &used, VK_NEXT_, SCAN_NEXT);
            i = sel + (lb->rows > 1 ? lb->rows - 1 : 1);
        } else {
            n = step_key(out, n, &used, VK_PRIOR_, SCAN_PRIOR);
            i = sel - (lb->rows > 1 ? lb->rows - 1 : 1);
        }
        if (i < 0) {
            i = 0;
        }
        if (i > lb->n - 1) {
            i = lb->n - 1;
        }
        sel = i;
        top = lb_top_for(lb, i, top);
    }
    if (n == 0) {
        return -1;
    }
    *psel = (int16_t)sel;
    *ptop = (int16_t)top;
    return n;
}

/* ---- the text entry ---------------------------------------------------------------------------------------------- */
void pdos_rd_field_layout(PdosRdField *f, const char *text, int caret, int limit)
{
    size_t len = strlen(text);
    size_t i;
    int n = 0;
    int cc = -1;
    int cap = E_MAX;
    for (i = 0u; i < len; i++) {
        const char *fb = pdos_fold_byte((uint8_t)text[i]);
        if ((int)i == caret) {
            cc = n;
        }
        while (*fb != '\0' && n < PDOS_RL_CELLS) {
            f->cell[n++] = (uint8_t)*fb++;
        }
    }
    if (cc < 0) {
        cc = n;                                                  /* the caret after the text */
    }
    if (limit > 0 && limit < cap) {
        cap = limit;
    }
    if (n + 1 > cap) {
        cap = n + 1 > PDOS_RL_FIELD_ROOM ? PDOS_RL_FIELD_ROOM : n + 1;
    }
    if (cap < 1) {
        cap = 1;
    }
    f->cells = (int16_t)n;
    f->caret = (int16_t)cc;
    f->n = (int16_t)cap;
    if (cc < f->first) {
        f->first = (int16_t)cc;
    }
    if (cc >= f->first + cap) {
        f->first = (int16_t)(cc - cap + 1);
    }
    if (f->first > n + 1 - cap) {
        f->first = (int16_t)(n + 1 - cap > 0 ? n + 1 - cap : 0);
    }
}

void pdos_rd_entry_draw(PdosPort *p, const PdosRdField *f, const uint8_t *prompt, int16_t *cx, int16_t *cw)
{
    Run q;
    run_open(&q);
    q.p = p;
    q.f = f;
    q.prompt = prompt;
    put16(&q, D_PORT + 0x10u, p->font);
    run_at(&q, rc_entry, CS_ENTRY, 0x0000u, 0, 0, 0);            /* up to the first look at the keyboard */
    *cx = (int16_t)get16(&q, D_CELL_X);
    *cw = (int16_t)get16(&q, D_CELL_W);
    run_close(&q);
}

/* ---- the unit stack popup ------------------------------------------------------------------------------------------ */
/* the box of n units */
static void stack_box(int n, Run *q)
{
    run_open(q);
    q->measure = 1;
    put16(q, BP - 0x28u, n);
    run_at(q, rc_stack, 0x0866u, 0x1FD3u, 1, 0, 0);
    run_close(q);
}

int16_t pdos_rd_stack_top(int n)
{
    Run q;
    stack_box(n, &q);
    return (int16_t)q.y;
}

static int mouse(int32_t v)               /* within the program's words */
{
    return (int)(v < -16000 ? -16000 : v > 16000 ? 16000 : v);
}

int pdos_rd_stack_row(int n, int32_t x, int32_t y)
{
    Run q;
    int row;
    int top;
    if (n <= 0) {
        return -1;
    }
    top = pdos_rd_stack_top(n);
    run_open(&q);
    put16(&q, BP - 0x1Eu, -1);
    put16(&q, BP - 0x28u, n);
    put16(&q, BP - 0x22u, top);
    put16(&q, D_MOUSE_X, mouse(x));
    put16(&q, D_MOUSE_Y, mouse(y));
    run_at(&q, rc_stack, 0x0866u, 0x21C6u, 1, 0, 0);
    row = (int16_t)get16(&q, BP - 0x1Eu);
    run_close(&q);
    return row >= 0 && row < n ? row : -1;
}

/* unit i's record in the program's words (its civilization's the first) */
static uint8_t *unit_at(Run *q, int i)
{
    return q->pc98 ? q->mem + PDOS_RC_SCRATCH * 16u + D_UNITS98 + UNIT_BYTES * (uint32_t)i
                   : q->mem + DS * 16u + D_UNITS + UNIT_BYTES * (uint32_t)i;
}

static void stack_run(Run *q, int unit)
{
    put16(q, D_UNITSEG98, (int)PDOS_RC_SCRATCH);
    if (q->pc98) {
        run_at(q, rc_stack98, 0x054Cu, 0x257Au, 0, 0, unit);
    } else {
        run_at(q, rc_stack, 0x0866u, 0x1F69u, 0, 0, unit);
    }
}

void pdos_rd_stack_draw(PdosPort *p, PdosMach *m, int civ, const PdosRdUnit *u, int n, PdosRdUnitFn unit)
{
    Run q;
    PdosRdUnit w[PDOS_RL_STACK_MAX];
    int i;
    if (n <= 0) {
        return;
    }
    n = n < PDOS_RL_STACK_MAX ? n : PDOS_RL_STACK_MAX;
    memcpy(w, u, (size_t)n * sizeof w[0]);
    run_open(&q);
    q.pc98 = p->k == 2u && p->s != NULL && p->s->k == 2u;      /* OPT-GFX-PC98-05: a surface of k 2: the PC-98's */
    q.p = p;
    q.m = m;
    q.civ = civ;
    q.unit = unit;
    q.u = w;
    q.max = n;
    for (i = 0; i < n; i++) {                                  /* a ring of its own, each unit a type of its own */
        uint8_t *r = unit_at(&q, i);
        r[3] = (uint8_t)i;
        r[0x0A] = (uint8_t)(i + 1 < n ? i + 1 : 0xFF);
        put_text(&q, q.pc98 ? D_TYPES98 + 0x24u * (uint32_t)i : D_TYPES + 0x22u * (uint32_t)i, w[i].name,
                 sizeof w[i].name);
    }
    stack_run(&q, 0);
    run_close(&q);
}

/* ---- the buy question --------------------------------------------------------------------------------------------- */
/* the digits after the last '$' of s[0..n) into d (cap): 1, or 0 for none */
static int dollars(const char *s, size_t n, char *d, size_t cap)
{
    size_t i = n;
    size_t k = 0u;
    while (i > 0u && s[i - 1u] != '$') {
        i--;
    }
    if (i == 0u || cap == 0u) {
        return 0;
    }
    while (i < n && s[i] >= '0' && s[i] <= '9' && k + 1u < cap) {
        d[k++] = s[i++];
    }
    d[k] = '\0';
    return k > 0u && i == n;
}

int pdos_rd_buy_parts(const char *text, char *name, size_t ncap, char *cost, size_t ccap, char *gold, size_t gcap,
                      int *disorder)
{
    const char *l0 = text;
    const char *l1;
    const char *l2;
    const char *e0;
    const char *e1;
    const char *colon = NULL;
    const char *sp;
    const char *p;
    size_t k;
    if (text == NULL || name == NULL || cost == NULL || gold == NULL || disorder == NULL || ncap == 0u) {
        return 0;
    }
    e0 = strchr(l0, '\r');
    if (e0 == NULL) {
        return 0;
    }
    l1 = e0 + 1;
    e1 = strchr(l1, '\r');
    if (e1 == NULL) {
        return 0;
    }
    l2 = e1 + 1;
    /* line 0: "<words> <name>: $<cost>" (1030:5B63..5BE5): the name runs from after the last space before ": $" */
    for (p = l0; p + 2 < e0; p++) {
        if (p[0] == ':' && p[1] == ' ' && p[2] == '$') {
            colon = p;
        }
    }
    if (colon == NULL || !dollars(l0, (size_t)(e0 - l0), cost, ccap) || !dollars(l1, (size_t)(e1 - l1), gold, gcap)) {
        return 0;
    }
    /* the core's own words before the name: three */
    sp = l0;
    for (k = 0u; k < 3u; k++) {
        const char *q = strchr(sp, ' ');
        if (q == NULL || q >= colon) {
            return 0;
        }
        sp = q + 1;
    }
    k = (size_t)(colon - sp);
    if (k == 0u || k + 1u > ncap) {
        return 0;
    }
    memcpy(name, sp, k);
    name[k] = '\0';
    /* line 2: the core's MenuZ items (1030:5C9E) or the disorder line (1030:5C60) */
    if (l2[0] == '_') {
        *disorder = 0;
    } else if (l2[0] != '\0' && l2[0] != '\r') {
        *disorder = 1;
    } else {
        return 0;
    }
    return 1;
}

/* ---- extension D7g2: the notes (O4:02D3, O4:03AA) ---------------------------------------------------------------- */
int pdos_rd_note_form(uint32_t ra, int custom_phase)
{
    if (custom_phase != PDOS_CU_NONE) {
        return PDOS_RL_NOTE_NONE;                 /* D5e's help screen's (pdos_scn_custom.h) */
    }
    return ra == PDOS_RL_NOTE_RA_ADVICE ? PDOS_RL_NOTE_ADVICE : ra == PDOS_RL_NOTE_RA_ERROR ? PDOS_RL_NOTE_ERROR
                                                                                           : PDOS_RL_NOTE_NONE;
}

void pdos_rd_note_draw(PdosPort *p, int form, int n, const uint8_t *title, uint8_t *text);

/* the note of a form with n lines: on q->p, or (measure) its box only */
static void note_run(Run *q, int form, int n)
{
    int err = form == PDOS_RL_NOTE_ERROR;
    q->lines = n > 0 ? n : 0;
    put16(q, q->pc98 ? D_OPTIONS98 : D_OPTIONS, -1);           /* the advice wanted, none shown yet */
    put16(q, q->pc98 ? D_ADVICE98 : D_ADVICE, -1);
    if (q->pc98) {
        run_at(q, rc_note98, CS_NOTE98, err ? 0x0454u : 0x0374u, 0, 0, 0);
    } else {
        run_at(q, rc_note, CS_ENTRY, err ? 0x03AAu : 0x02D3u, 0, 0, 0);
    }
}

static void note_box(int form, int n, Run *q)
{
    run_open(q);
    q->measure = 1;
    note_run(q, form, n);
    run_close(q);
}

void pdos_rd_note_colours(int form, uint8_t *fill, uint8_t *outline)
{
    Run q;
    note_box(form, 0, &q);
    if (fill != NULL) {
        *fill = (uint8_t)q.c;
    }
    if (outline != NULL) {
        *outline = (uint8_t)q.line;
    }
}

int16_t pdos_rd_note_h(int n)
{
    Run q;
    note_box(PDOS_RL_NOTE_ADVICE, n, &q);
    return (int16_t)q.h;
}

int pdos_rd_note_lines(const uint8_t *buf, int font, int16_t columns)
{
    Run q;
    int lines;
    if (buf == NULL) {
        return 0;
    }
    run_open(&q);
    put16(&q, D_PORT + 0x10u, font);
    put_text(&q, D_TEXT, buf, TEXT_ROOM);
    run_at(&q, rc_wrap, 0x1F4Du, 0x0088u, 0, columns, 0);
    lines = q.lines;
    run_close(&q);
    return lines;
}

void pdos_rd_note_draw(PdosPort *p, int form, int n, const uint8_t *title, uint8_t *text)
{
    Run q;
    uint16_t font = p->font;
    run_open(&q);
    q.p = p;
    q.pc98 = p->k == 2u && p->s != NULL && p->s->k == 2u;      /* OPT-GFX-PC98-06: a surface of k 2: OVL06's */
    q.title = title;
    q.text = text;
    note_run(&q, form, n);
    run_close(&q);
    p->font = font;
}

/* ---- the unit drawing hook --------------------------------------------------------------------------------------- */
static void (*g_unit_fn)(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip);

void pdos_rdlg_set_unit(void (*fn)(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip))
{
    g_unit_fn = fn;
}

#if CIV_OBSERVER
/* ================================================================================================================== */
/* ---- the observer side ------------------------------------------------------------------------------------------- */
#define TMPL_FIND 131u
#define TMPL_PLAIN 136u                   /* ShowTextDialog's MenuZ dialog (the buy question) */
#define TMPL_ENTRY 137u
#define TMPL_PROD 140u
#define TMPL_STACK 141u
#define TMPL_NOTE 135u                    /* extension D7g2: ShowTextNoteDialog's dialog (10E0:03C2) */
#define ID_OK 101u
#define ID_FIND_LB 103u                   /* resources.md DIALOG 131 */
#define ID_FIND_PROMPT 106u
#define ID_EDIT 103u                      /* DIALOG 137 */
#define ID_HELP 103u                      /* DIALOG 140 */
#define ID_PROD_LB 104u
#define ROW_FIND 12u                      /* DOS-PROFILE rows */
#define ROW_ENTRY 15u
#define ROW_PROD 17u
#define ROW_STACK 18u
#define ROW_NOTE 13u                      /* extension D7g2: row 13's dialog 135 (the forms of rows 117, 118) */
#define VA_MESSAGE_TEXT 0x12D824FAu       /* extension D7g2: g_messageText 12D8:24FA (char[1024]) */
#define VA_SUBST_PARAMS 0x13C80000u       /* g_textSubstParams 13C8:0000 (char[5][32]) */
#define NOTE_TEXT 1024                    /* a note's text with its NUL (R:1F4D:01AD's 256-byte lines, tokens) */
#define VA_FONT16 0x142054A4u             /* g_civFonts[16] (1420:5484 + 32): the lists' WM_SETFONT (1170:0696) */
#define VA_CITIES 0x142054FCu             /* g_cities[128]: 28 bytes; status +6, name index +16h */
#define VA_UNITS 0x142062FCu              /* g_units[8][128]: 12 bytes; flags +0, type +3, next +0Ah, home +0Bh */
#define VA_NAMES 0x12D804DAu              /* g_cityNames[256][32] */
#define VA_HUMAN 0x12D84300u              /* g_humanPlayer */
#define VA_STACK_ROWS 0x13B8000Au         /* g_unitStackDlgMaxRows */
#define RA_STACK_LOOP 0x11C0334Fu         /* DrawUnitStackList from ShowUnitStackDialog's list loop (a wake) */
#define CITY_REC 28u
#define UNIT_REC 12u
#define UNIT_TYPE_REC 0x22u               /* DOS DGROUP:112A + 22h type: the name at +0 */
#define SLOTS 4
#define TEXT_MAX 128

typedef struct Slot {
    uint8_t kind;                         /* PdosRdKind; 0 free */
    uint8_t shown;                        /* the dialog shown (its element set or to be set) */
    uint8_t built;                        /* the element set */
    uint8_t dirty;                        /* to be built again */
    uint8_t canvas;                       /* the element's canvas (PDOS_CV_N, PDOS_CV_A) */
    uint8_t gone;                         /* the buy box closed with its first item (DOS closes at once) */
    uint16_t dlg;                         /* the dialog: the element's id */
    uint16_t lb, edit, help, ok;          /* its controls */
    uint32_t serial;
    /* the menu boxes (PROD, FIND, BUY) */
    int16_t bar;                          /* the DOS bar: the row (FIND: the core item), -1 none */
    int16_t first;                        /* FIND: the first item shown */
    int16_t rows;                         /* the box's rows */
    int16_t n;                            /* the core's items (PROD, FIND) */
    int16_t nunits;                       /* PROD: the units among them */
    int8_t page;                          /* PROD: 0, 1, 2 */
    int16_t civ, city;                    /* PROD: ChooseCityProduction's arguments */
    int16_t item[PDOS_RL_ROWS];           /* each row's core item, PDOS_RL_MORE */
    uint8_t disorder;                     /* BUY: the disorder line, no rows */
    /* the entry */
    PdosRdField f;
    PdosBlink blink;
    uint8_t cur_on;
    int16_t cur_x, cur_w;
    /* the stack */
    int16_t unit0;
    int16_t nu;
    PdosRdUnit u[PDOS_RL_STACK_MAX];
    /* the own element (ENTRY, STACK) */
    PdosSurf s;
    int16_t ox, oy;                       /* the DOS point of the surface's (0, 0) */
    int32_t ax, ay;                       /* A: its place */
    PdosRPlace pl;
    PdosElem last;                        /* the element last set (own_put sets it again only on a change) */
    /* extension D7g2: the note */
    uint8_t form;                         /* PDOS_RL_NOTE_ADVICE, PDOS_RL_NOTE_ERROR */
    uint8_t noted;                        /* counted in the diagnostics */
} Slot;

/* string i of a registered table into dst up to its first line feed (terminated): the length; empty when missing */
static size_t dline(int table, uint32_t i, uint8_t *dst, size_t cap)
{
    uint32_t len = 0u;
    const uint8_t *s = g_q.str(table, i, &len);
    size_t n = 0u;
    if (cap == 0u) {
        return 0u;
    }
    dst[0] = 0u;
    if (s == NULL) {
        return 0u;
    }
    while (n < len && n + 1u < cap && s[n] != 0x0Au && s[n] != 0u) {
        dst[n] = s[n];
        n++;
    }
    dst[n] = 0u;
    return n;
}

static size_t cat(uint8_t *dst, size_t cap, const uint8_t *s)     /* strcat, cut at cap - 1 */
{
    size_t n = strlen((const char *)dst);
    while (*s != 0u && n + 1u < cap) {
        dst[n++] = *s++;
    }
    dst[n] = 0u;
    return n;
}

static Slot g_slot[SLOTS];
static uint32_t g_serial;
static struct {
    uint32_t creates, shows, builds, on_a, empty, keys, presses, choices, picks, escapes, refused, pages, wakes;
    uint32_t notes, note_paired;          /* extension D7g2 */
    uint32_t note_a[6];                   /* extension D7g2: the last note's A place: x, y, width, height and its
                                             window's centre x, y (A pixels) */
} g_d;
static struct {
    int16_t civ, city;                    /* ChooseCityProduction's arguments */
} g_prod;
static struct {
    uint8_t pending;                      /* ShowTextDialog of the buy question entered: its MenuZ dialog follows */
    char name[48];
    char cost[12];
    char gold[12];
    uint8_t disorder;
} g_buy;
static struct {
    int16_t civ, first;                   /* DrawUnitStackList's arguments */
    int16_t row;                          /* the last wake's row (STACK_WOKEN), -1 none */
} g_stk;
static struct {
    uint16_t lb;
    int16_t sel, top;
    uint8_t valid;
} g_pick;
/* extension D7g2: ShowTextNoteDialog's call (its form until its dialog 135 is created), then the note's text: the
   section the core loads (LoadTextResource's entry) and, at TextBoxSetup's entry, its tokens and text */
static struct {
    uint8_t form;                         /* the next dialog 135's note form, 0 none */
    uint16_t dlg;                         /* the note's dialog while its text is read, 0 none */
    PdosRSrc src;
    uint8_t core[NOTE_TEXT];              /* g_messageText at TextBoxSetup's entry */
    uint32_t ncore;
    uint8_t text[NOTE_TEXT];              /* the text drawn (pdos_wrap_draw's buffer) */
} g_note;
static uint32_t g_note_ra;                /* ShowTextNoteDialog's last return address */

static Slot *find(uint16_t dlg)
{
    int i;
    for (i = 0; i < SLOTS; i++) {
        if (g_slot[i].kind != PDOS_RL_NONE && g_slot[i].dlg == dlg && dlg != 0u) {
            return &g_slot[i];
        }
    }
    return NULL;
}

static int is_box(const Slot *s)
{
    return s->kind == PDOS_RL_PROD || s->kind == PDOS_RL_FIND || s->kind == PDOS_RL_BUY;
}

static uint16_t row_of(int kind)
{
    return (uint16_t)(kind == PDOS_RL_FIND ? ROW_FIND : kind == PDOS_RL_ENTRY ? ROW_ENTRY
                      : kind == PDOS_RL_PROD ? ROW_PROD : kind == PDOS_RL_STACK ? ROW_STACK
                      : kind == PDOS_RL_NOTE ? ROW_NOTE : 0u);
}

static void free_slot(Slot *s)
{
    if (is_box(s)) {
        pdos_r_remove(s->dlg);
    } else if (s->built) {
        pdos_compose_elem_remove(s->dlg, s->canvas == PDOS_CV_A ? PDOS_CV_A : PDOS_CV_N);
    }
    pdos_surf_free(&s->s);
    if (row_of(s->kind) != 0u) {
        pdos_scene_set_ready(row_of(s->kind), 0);
    }
    if (g_pick.lb != 0u && (g_pick.lb == s->lb)) {
        memset(&g_pick, 0, sizeof g_pick);
    }
    if (s->kind == PDOS_RL_NOTE && g_note.dlg == s->dlg) {
        g_note.dlg = 0u;                          /* extension D7g2: the note's text read no more */
    }
    memset(s, 0, sizeof *s);
}

static Slot *new_slot(int kind, uint16_t dlg)
{
    int i;
    Slot *s = find(dlg);
    if (s != NULL) {
        free_slot(s);
    }
    for (i = 0; i < SLOTS; i++) {
        if (g_slot[i].kind == PDOS_RL_NONE) {
            s = &g_slot[i];
            memset(s, 0, sizeof *s);
            s->kind = (uint8_t)kind;
            s->dlg = dlg;
            s->serial = ++g_serial;
            s->bar = 0;                                     /* H2: row 0 at the opening ([2F9A] -1) */
            s->civ = -1;
            s->city = -1;
            return s;
        }
    }
    pdos_diag_note(PDOS_DIAG_ELEM_FULL);
    return NULL;
}

/* the child of dlg with that id (0: none) */
static uint16_t child(uint16_t dlg, uint16_t id)
{
    uint16_t h;
    int guard = 0;
    for (h = w16q_wnd_first(dlg); h != 0u && guard < 64; h = w16q_wnd_next(h), guard++) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) {
            return h;
        }
    }
    return 0u;
}

static uint32_t rd(uint32_t va, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)va, dst, n);
}

/* the core's name of city c (g_cityNames[nameIndex]) folded to DOS bytes (R:1459:08C6's copy); DOS's word for
 * none (DGROUP:2913) */
static void city_name(int c, uint8_t *dst, size_t cap)
{
    uint8_t idx = 0u;
    char raw[33];
    dst[0] = 0u;
    if (c < 0 || c > 127) {
        (void)dline(PDOS_T_CITY_NONE, 0u, dst, cap);
        return;
    }
    memset(raw, 0, sizeof raw);
    if (rd(VA_CITIES + CITY_REC * (uint32_t)c + 0x16u, &idx, 1u) != 1u ||
        rd(VA_NAMES + 32u * (uint32_t)idx, raw, 32u) != 32u) {
        return;
    }
    raw[32] = '\0';
    (void)pdos_fold((const uint8_t *)raw, strlen(raw), dst, cap);
}

/* the home city of the stack's last unit: the core's, or the one given */
static void unit_name_hook(Run *q, int home, uint8_t *dst, size_t cap)
{
    dst[0] = 0u;
    if (q->read) {
        city_name(home, dst, cap);
        return;
    }
    (void)home;
    if (q->n > 0) {
        copy_cut(dst, cap, q->u[q->n - 1].home);
    }
}

/* line i of the text a run has made (without its line feed, cut to a box's line): 0 behind the last */
static int text_line(const Run *q, int i, uint8_t *dst, size_t cap)
{
    const uint8_t *s = q->mem + DS * 16u + D_TEXT;
    size_t n = 0u;
    while (i > 0 && *s != 0u) {
        i -= *s++ == 0x0Au;
    }
    if (*s == 0u) {
        return 0;
    }
    while (s[n] != 0u && s[n] != 0x0Au && n + 1u < cap) {
        dst[n] = s[n];
        n++;
    }
    dst[n] = 0u;
    return 1;
}

/* the canvas the elements go to: the frame presented */
static int want_canvas(void)
{
    return pdos_compose_kind() == PDOS_FRAME_N ? PDOS_CV_N : PDOS_CV_A;
}

/* a header line of DOS's text as DOS draws it: no wrap (R:0238:0008 -> R:1D05:0018 -> 0031 never wraps), before every
 * row.  The shared line rule (pdos_r_spec_dos_lines, unit D6fSc) with the line's own line feed, DOS's break: a
 * hand-broken text, its line kept as it is */
static void hdr_raw(PdosRSpec *sp, const uint8_t *t)
{
    uint8_t b[PDOS_R_LINE + 1];
    size_t n = strlen((const char *)t);
    if (n > (size_t)(PDOS_R_LINE - 1)) {
        n = (size_t)(PDOS_R_LINE - 1);
    }
    memcpy(b, t, n);
    b[n] = 0x0Au;                                        /* the line's line feed (a final one adds no line) */
    (void)pdos_r_spec_dos_lines(sp, b, n + 1u, 0);
}

/* the R element of a menu box on its canvas (11.3) */
static void box_set(Slot *s, PdosRSpec *sp)
{
    PdosRPlace pl;
    int a;
    memset(&pl, 0, sizeof pl);
    a = want_canvas() == PDOS_CV_A && pdos_reskin_a_place(s->dlg, &pl);
    /* pdos_r_set_at keeps an existing box's A place without one: pdos_r_place(NULL) moves it back to N */
    if (pdos_r_set_at(sp, a ? &pl : NULL) == 0 && (a || pdos_r_place(s->dlg, NULL) == 0)) {
        s->built = 1u;
        s->canvas = (uint8_t)pdos_r_canvas(s->dlg);
    } else {
        s->built = 0u;
    }
}

/* the core's list items: count, and item i's text (folded) */
static int lb_text(uint16_t lb, int i, uint8_t *dst, size_t cap)
{
    char raw[TEXT_MAX];
    int n = w16q_lb_item(lb, i, raw, (int)sizeof raw);
    dst[0] = 0u;
    if (n < 0) {
        return 0;
    }
    (void)pdos_fold((const uint8_t *)raw, strlen(raw), dst, cap);
    return 1;
}

/* the production menu (R:0ADE:0421) */
static void prod_build(Slot *s)
{
    PdosRSpec sp;
    uint8_t line[PDOS_R_LINE];
    uint8_t name[40];
    uint8_t adm[16];
    uint8_t more[16];
    int n = w16q_lb_count(s->lb);
    int human = -1;
    int st = 0;
    Run q;
    int paged;
    int r;
    if (n < 0) {
        n = 0;
    }
    s->n = (int16_t)n;
    /* the units first (ChooseCityProduction's order, as R:0ADE:0488..05F4): the items with DOS's ", ADM:" */
    (void)dline(PDOS_T_PROD_TEXTS, 2u, adm, sizeof adm);
    s->nunits = 0;
    for (r = 0; r < n && adm[0] != 0u; r++) {
        uint8_t t[TEXT_MAX];
        if (!lb_text(s->lb, r, t, sizeof t) || strstr((const char *)t, (const char *)adm) == NULL) {
            break;
        }
        s->nunits++;
    }
    if (s->civ >= 0 && s->city >= 0 && s->city < 128) {
        int ok = 1;
        uint8_t b = 0u;
        human = (int)(int16_t)w16q_rd16((vptr_t)VA_HUMAN, &ok);
        (void)rd(VA_CITIES + CITY_REC * (uint32_t)s->city + 6u, &b, 1u);
        st = b;
        human = ok ? human : -1;
    }
    paged = human == s->civ && prod_paged(n, s->civ, human, st);
    if (!paged) {
        s->page = 0;
    } else if (s->page == 0) {
        s->page = 1;                                     /* page 1 first */
    }
    s->rows = (int16_t)pdos_rd_prod_rows(n, s->nunits, s->page, s->item, PDOS_RL_ROWS);
    r = prod_menu(n, paged, &q);
    pdos_r_spec_init(&sp, s->dlg, PDOS_RK_BUILT, (int16_t)q.x, (int16_t)q.y);
    sp.font = (uint8_t)r;
    sp.help = (uint8_t)q.h;
    /* the header's line, the program's */
    city_name(s->city, name, sizeof name);
    run_open(&q);
    q.city = name;
    run_at(&q, rc_prod, 0x0ADEu, 0x045Du, 1, 0, 0);
    line[0] = 0u;
    (void)text_line(&q, 0, line, sizeof line);
    run_close(&q);
    hdr_raw(&sp, line);
    (void)dline(PDOS_T_PROD_MORE, s->page == 2 ? 1u : 0u, more, sizeof more);
    for (r = 0; r < s->rows; r++) {
        if (s->item[r] == PDOS_RL_MORE) {
            (void)pdos_r_spec_row(&sp, more, strlen((const char *)more), 0, 0u, NULL, PDOS_RL_MORE, 0);
        } else {
            uint8_t t[TEXT_MAX];
            (void)lb_text(s->lb, s->item[r], t, sizeof t);
            (void)pdos_r_spec_row(&sp, t, strlen((const char *)t), 0, 0u, NULL, s->item[r], 0);
        }
    }
    if (sp.nrows > 0 && s->bar >= sp.nrows) {
        s->bar = (int16_t)(sp.nrows - 1);
    }
    sp.sel = (int8_t)(sp.nrows > 0 ? s->bar : -1);       /* a box built before its list is filled keeps the bar */
    box_set(s, &sp);
}

/* the lines a box laid out in `font` at y holds (R:1D05:057D's clamp) */
static int box_lines(int font, int y)
{
    int h = pdos_line_height(font);
    h -= h == LINE_TALL;
    return h > 0 ? (LINES_END - y) / h : 0;
}

/* Find City (P16): the core's prompt as the header, the window of the core's items around the bar */
static void find_build(Slot *s)
{
    PdosRSpec sp;
    W16qWnd w;
    int n = w16q_lb_count(s->lb);
    int fit;
    int r;
    int on_a = want_canvas() == PDOS_CV_A;
    if (n < 0) {
        n = 0;
    }
    s->n = (int16_t)n;
    pdos_r_spec_init(&sp, s->dlg, PDOS_RK_BUILT, PDOS_RL_FIND_X, PDOS_RL_FIND_Y);
    sp.font = PDOS_RL_FIND_FONT;
    if (w16q_wnd(child(s->dlg, ID_FIND_PROMPT), &w)) {
        /* the core's text by the shared line rule (D6fSc: wrapped at PDOS_R_DOS_WRAP columns) */
        (void)pdos_r_spec_dos_lines(&sp, (const uint8_t *)w.text, strlen(w.text), 1);
    }
    fit = box_lines(PDOS_RL_FIND_FONT, on_a ? 0 : PDOS_RL_FIND_Y) - sp.nhdr;
    if (fit > PDOS_RL_ROWS) {
        fit = PDOS_RL_ROWS;
    }
    if (fit > PDOS_R_LINES - sp.nhdr) {
        fit = PDOS_R_LINES - sp.nhdr;
    }
    if (fit < 1) {
        fit = 1;
    }
    if (n > 0 && s->bar >= n) {
        s->bar = (int16_t)(n - 1);                       /* the dialog shows before its list is filled: the bar kept */
    }
    s->first = (int16_t)pdos_rd_window(n, fit, s->first, s->bar < 0 ? 0 : s->bar);
    s->rows = 0;
    for (r = 0; r < fit && s->first + r < n; r++) {
        uint8_t t[TEXT_MAX];
        (void)lb_text(s->lb, s->first + r, t, sizeof t);
        s->item[r] = (int16_t)(s->first + r);
        (void)pdos_r_spec_row(&sp, t, strlen((const char *)t), 0, 0u, NULL, s->first + r, 0);
        s->rows++;
    }
    sp.sel = (int8_t)(n > 0 && s->bar >= 0 ? s->bar - s->first : -1);
    box_set(s, &sp);
}

/* the buy question (R:0D12:4CDF..4E37): the program's text with the core's name and numbers */
static void buy_build(Slot *s)
{
    /* the rows' items in the core's list */
    static const int16_t core_item[2] = {1, 0};
    Run q;
    PdosRSpec sp;
    uint8_t line[PDOS_R_LINE];
    uint8_t name[PDOS_R_LINE];
    int i;
    int r = 0;
    run_open(&q);
    (void)pdos_fold((const uint8_t *)g_buy.name, strlen(g_buy.name), name, sizeof name);
    put_text(&q, D_TYPES, name, sizeof name);                  /* the city builds the first type */
    q.num[0] = g_buy.cost;
    q.num[1] = g_buy.gold;
    q.mem[DS * 16u + D_CITY_STATUS] = (uint8_t)(g_buy.disorder ? DISORDER : 0);   /* (a cost of 0: affordable) */
    run_at(&q, rc_buy, 0x0D12u, 0x4CDFu, 1, 0, 0);
    pdos_r_spec_init(&sp, s->dlg, PDOS_RK_BUILT, (int16_t)q.x, (int16_t)q.y);
    sp.font = (uint8_t)BUY_FONT;
    for (i = 0; text_line(&q, i, line, sizeof line); i++) {
        if (line[0] != (uint8_t)ROW_A && line[0] != (uint8_t)ROW_B) {
            hdr_raw(&sp, line);
        } else if (r < 2) {
            (void)pdos_r_spec_row(&sp, line + 1, strlen((const char *)line) - 1u, 0, 0u, NULL, core_item[r], 0);
            s->item[r] = core_item[r];
            r++;
        }
    }
    run_close(&q);
    s->rows = (int16_t)r;
    if (g_buy.disorder) {
        s->bar = -1;
    } else if (s->bar >= r) {
        s->bar = (int16_t)(r - 1);
    }
    sp.sel = (int8_t)s->bar;
    box_set(s, &sp);
}

/* ---- the own elements (the entry, the stack) ------------------------------------------------------------------ */
static PdosMach *mach_of(int canvas)
{
    return canvas == PDOS_CV_A ? pdos_ma() : pdos_mn();
}

static void own_port(PdosPort *p, Slot *s, int font)
{
    int32_t k = pdos_surf_unit(&s->s);
    pdos_port_init(p, &s->s, (int)k);
    p->ox = (int16_t)(-k * s->ox);                  /* OPT-GFX-PC98-05: the origin counts the surface's pixels */
    p->oy = (int16_t)(-k * s->oy);
    p->maxx = PDOS_N_W - 1;
    p->maxy = PDOS_N_H - 1;
    p->font = (uint16_t)font;
}

/* the element of s's surface on its canvas: 0, or -1 */
static int own_put(Slot *s)
{
    PdosElem e;
    PdosRPlace pl;
    int a;
    int i;
    memset(&pl, 0, sizeof pl);
    a = want_canvas() == PDOS_CV_A && pdos_reskin_a_place(s->dlg, &pl);   /* extension D7g2: the notes too */
    if (s->built && s->canvas != (uint8_t)(a ? PDOS_CV_A : PDOS_CV_N)) {
        pdos_compose_elem_remove(s->dlg, s->canvas == PDOS_CV_A ? PDOS_CV_A : PDOS_CV_N);
    }
    memset(&e, 0, sizeof e);
    e.id = s->dlg;
    e.s = &s->s;
    e.opaque = (uint8_t)(pdos_surf_unit(&s->s) == 1);   /* OPT-GFX-PC98-05: 0 is nothing drawn (colours 16..31) */
    e.visible = 1u;
    if (a) {
        int32_t w2 = 2 * s->s.w / pdos_surf_unit(&s->s);
        int32_t h2 = 2 * s->s.h / pdos_surf_unit(&s->s);
        s->pl = pl;
        pdos_r_place_xy(&pl, w2, h2, &s->ax, &s->ay);     /* extension D7g2: centred on its window, clamped */
        if (s->kind == PDOS_RL_NOTE) {
            g_d.note_a[0] = (uint32_t)s->ax;            /* extension D7g2: the diagnostics */
            g_d.note_a[1] = (uint32_t)s->ay;
            g_d.note_a[2] = (uint32_t)w2;
            g_d.note_a[3] = (uint32_t)h2;
            g_d.note_a[4] = (uint32_t)pl.cx;
            g_d.note_a[5] = (uint32_t)pl.cy;
        }
        if (s->ax < 0) {
            s->ax = 0;
        }
        if (s->ay < 0) {
            s->ay = 0;
        }
        e.canvas = PDOS_CV_A;
        e.x = s->ax;
        e.y = s->ay;
        e.k = 2u;
        e.nexcl = pl.nexcl < PDOS_EXCL_MAX ? pl.nexcl : PDOS_EXCL_MAX;
        for (i = 0; i < e.nexcl; i++) {
            e.excl[i] = pl.excl[i];
        }
    } else {
        e.canvas = PDOS_CV_N;
        e.x = s->ox;
        e.y = s->oy;
        e.k = 1u;
    }
    if (s->built && memcmp(&e, &s->last, sizeof e) == 0) {
        return 0;                                         /* unchanged: its surface's own damage is composed */
    }
    if (pdos_compose_elem_set(&e) != 0) {
        s->built = 0u;
        return -1;
    }
    memcpy(&s->last, &e, sizeof e);                       /* the bytes memcmp compares, padding included */
    s->built = 1u;
    s->canvas = e.canvas;
    if (!a) {
        pdos_compose_note_n_drawn();
    }
    return 0;
}

/* a surface of w x h at the DOS point (x, y), cleared; OPT-GFX-PC98-05: k 2 (2 w x 2 h, drawn plainly) for a box the
 * PC-98's routine draws */
static int own_surface(Slot *s, int16_t x, int16_t y, int32_t w, int32_t h, int k)
{
    w *= k;
    h *= k;
    if (s->s.px == NULL || s->s.w != w || s->s.h != h || s->ox != x || s->oy != y) {
        memset(&s->last, 0, sizeof s->last);              /* another size or place: the element set again */
    }
    if (s->s.px != NULL && (s->s.w != w || s->s.h != h)) {
        PresentRect old = {0, 0, 0, 0};
        old.r = s->s.w;
        old.b = s->s.h;
        if (s->built) {
            pdos_compose_elem_damage(s->dlg, s->canvas == PDOS_CV_A ? PDOS_CV_A : PDOS_CV_N, old);
        }
        pdos_surf_resize(&s->s, w, h);
    } else if (s->s.px == NULL) {
        pdos_surf_init(&s->s, w, h, 0);
    }
    if (s->s.px == NULL) {
        pdos_diag_note(PDOS_DIAG_NO_MEMORY);
        return -1;
    }
    s->s.k = (uint8_t)k;
    s->s.drv = (uint8_t)(k == 1);   /* OPT-GFX-EGA-06: DOS's code draws it: the program's driver's rules */
    memset(s->s.px, 0, (size_t)s->s.stride * (size_t)s->s.h);
    pdos_surf_dirty(&s->s, 0, 0, w, h);
    s->ox = x;
    s->oy = y;
    return 0;
}

/* the cursor cell recoloured (on) or back: the program's two calls in turn */
static void entry_cursor(Slot *s, int on)
{
    PdosPort p;
    Run q;
    on = on != 0;
    if (on == (int)s->cur_on || s->s.px == NULL || s->cur_w <= 0) {
        return;
    }
    own_port(&p, s, PDOS_RL_ENTRY_FONT);
    run_open(&q);
    q.p = &p;
    q.nth = !on;
    put16(&q, D_CELL_X, s->cur_x);
    put16(&q, D_CELL_W, s->cur_w);
    run_at(&q, rc_entry, CS_ENTRY, 0x04B9u, 1, 0, E_FIELD_Y);
    run_close(&q);
    s->cur_on = (uint8_t)on;
}

static void entry_build(Slot *s, uint64_t t_us)
{
    W16qEdit ed;
    PdosPort p;
    uint8_t prompt[32];
    if (!w16q_edit(s->edit, &ed)) {
        return;
    }
    ed.text[sizeof ed.text - 1u] = '\0';
    pdos_rd_field_layout(&s->f, ed.text, (int)ed.caret, (int)ed.limit);
    if (own_surface(s, E_X, E_X, E_W + 1, E_H + 1, 1) != 0) {
        return;
    }
    own_port(&p, s, PDOS_RL_ENTRY_FONT);
    (void)dline(PDOS_T_CITY_NAME_PROMPT, 0u, prompt, sizeof prompt);
    pdos_rd_entry_draw(&p, &s->f, prompt[0] != 0u ? prompt : NULL, &s->cur_x, &s->cur_w);
    s->cur_on = 0u;
    pdos_blink_restart(&s->blink, t_us);                  /* a key, a caret move, the first draw: shown */
    entry_cursor(s, ed.focus && pdos_blink_on(&s->blink, t_us));
    (void)own_put(s);
}

/* the stack's units from DrawUnitStackList's arguments: the program's ring and lines over the core's records */
static void stack_read(Slot *s)
{
    Run q;
    int u = g_stk.first;
    int civ = g_stk.civ;
    int i;
    uint32_t tlen = 0u;
    const uint8_t *types;
    s->nu = 0;
    if (civ < 0 || civ > 7 || u < 0 || u > 127) {
        return;
    }
    run_open(&q);
    if (rd(VA_UNITS + 128u * (uint32_t)civ * UNIT_REC, unit_at(&q, 0), 128u * UNIT_REC) != 128u * UNIT_REC) {
        run_close(&q);
        return;
    }
    for (i = 0; i < 128; i++) {
        uint8_t *r = unit_at(&q, i);
        if (r[0x0A] > 127u) {
            r[0x0A] = 0xFFu;                      /* no unit: the ring's end */
        }
    }
    types = g_q.tab(PDOS_T_UNIT_RECORDS, &tlen);
    if (types != NULL) {
        memcpy(q.mem + DS * 16u + D_TYPES, types, tlen < 28u * UNIT_TYPE_REC ? tlen : 28u * UNIT_TYPE_REC);
    }
    memset(s->u, 0, sizeof s->u);
    q.u = s->u;
    q.max = PDOS_RL_STACK_MAX;
    q.read = 1;
    stack_run(&q, u);
    for (i = 0; i < q.n; i++) {
        const uint8_t *r = unit_at(&q, s->u[i].id);
        s->u[i].type = r[3];
        s->u[i].veteran = (uint8_t)((r[0] & VETERAN) != 0);
    }
    s->nu = (int16_t)q.n;
    run_close(&q);
    s->civ = (int16_t)civ;
    s->unit0 = g_stk.first;
}


static Slot *g_draw_slot;                                 /* the stack being drawn (the unit hook's surface) */

static void unit_hook(PdosPort *p, int civ, int unit, int16_t x, int16_t y)
{
    PresentRect c = {0, 0, 0, 0};
    Slot *s = g_draw_slot;
    if (s == NULL || g_unit_fn == NULL) {
        return;
    }
    c.r = s->s.w;
    c.b = s->s.h;
    /* DOS pixels of the surface (OPT-GFX-PC98-05: the hook's pen takes them on a surface of k 2 too) */
    g_unit_fn(civ, unit, &s->s, (int32_t)x + p->ox / pdos_surf_unit(&s->s), (int32_t)y + p->oy / pdos_surf_unit(&s->s),
              &c);
}

static void stack_build(Slot *s)
{
    PdosPort p;
    Run q;
    stack_read(s);
    if (s->nu <= 0) {
        return;
    }
    stack_box(s->nu, &q);
    if (own_surface(s, (int16_t)q.x, (int16_t)q.y, q.w + 3, q.h + 3, pdos_mn()->p98 != 0u ? 2 : 1) != 0) {
        return;
    }
    own_port(&p, s, 1);                                   /* the play font 1 (draft B 10.1) */
    g_draw_slot = s;
    pdos_rd_stack_draw(&p, mach_of(want_canvas()), s->civ, s->u, s->nu, g_unit_fn != NULL ? unit_hook : NULL);
    g_draw_slot = NULL;
    (void)own_put(s);
}

/* extension D7g2: the note's text: DOS's section of the name the core loaded (R:1F4D:01AD's records, R:1F4D:0471's
   tokens from the core's values), else the core's text (folded, its line ends kept as breaks) with as many records
   as R:1F4D:0088 draws lines of it; 0 when neither is known yet */
static int note_text(int *n, int *paired)
{
    int recs = pdos_r_section_text(&g_note.src, g_note.text, sizeof g_note.text);
    *paired = recs >= 0;
    if (recs >= 0) {
        *n = recs;
        return 1;
    }
    if (g_note.ncore > 0u) {
        size_t len = 0u;
        uint32_t i;
        for (i = 0u; i < g_note.ncore && g_note.core[i] != 0u; i++) {
            const char *r = g_note.core[i] == 0x0Du || g_note.core[i] == 0x0Au ? "\n" : pdos_fold_byte(g_note.core[i]);
            size_t k = strlen(r);
            if (g_note.core[i] == 0x0Au && i > 0u && g_note.core[i - 1u] == 0x0Du) {
                continue;                         /* "\r\n" one break */
            }
            if (len + k + 1u > sizeof g_note.text) {
                break;
            }
            memcpy(g_note.text + len, r, k);
            len += k;
        }
        g_note.text[len] = 0u;
        *n = pdos_rd_note_lines(g_note.text, NOTE_FONT, NOTE_COLS);
        return 1;
    }
    return 0;
}

static void note_build(Slot *s)
{
    PdosPort p;
    Run q;
    uint8_t title[40];
    int n = 0;
    int paired = 0;
    if (s->dlg != g_note.dlg || !note_text(&n, &paired)) {
        return;                                   /* the text not read yet: drawn at TextBoxSetup's entry */
    }
    note_box(s->form, n, &q);
    if (own_surface(s, (int16_t)q.x, (int16_t)q.y, q.w + 1, q.h + 1,
                    pdos_mn()->p98 != 0u ? 2 : 1) != 0) {             /* OPT-GFX-PC98-06: OVL06's at its pixels */
        return;
    }
    (void)dline(PDOS_T_NOTE_TITLE, 0u, title, sizeof title);
    own_port(&p, s, 1);
    pdos_rd_note_draw(&p, s->form, n, title[0] != 0u ? title : NULL, g_note.text);
    if (own_put(s) != 0 || s->noted) {
        return;
    }
    s->noted = 1u;
    g_d.notes++;
    g_d.note_paired += (uint32_t)paired;
}

/* the dialog's controls, found when they exist (a control created after the dialog's creation event, or by the
 * caller's CreateWindow: RunListBoxDialog's LISTBOX 103, 1098:1AB5) */
static void controls(Slot *s)
{
    if (s->kind == PDOS_RL_PROD) {
        s->lb = s->lb != 0u ? s->lb : child(s->dlg, ID_PROD_LB);
        s->help = s->help != 0u ? s->help : child(s->dlg, ID_HELP);
    } else if (s->kind == PDOS_RL_FIND) {
        s->lb = s->lb != 0u ? s->lb : child(s->dlg, ID_FIND_LB);
    } else if (s->kind == PDOS_RL_ENTRY) {
        s->edit = s->edit != 0u ? s->edit : child(s->dlg, ID_EDIT);
    }
    s->ok = s->ok != 0u ? s->ok : child(s->dlg, ID_OK);
}

static void build(Slot *s, uint64_t t_us)
{
    s->dirty = 0u;
    if (!s->shown || s->gone) {
        return;
    }
    controls(s);
    switch (s->kind) {
    case PDOS_RL_PROD:
        prod_build(s);
        break;
    case PDOS_RL_FIND:
        find_build(s);
        break;
    case PDOS_RL_BUY:
        buy_build(s);
        break;
    case PDOS_RL_ENTRY:
        entry_build(s, t_us);
        break;
    case PDOS_RL_STACK:
        stack_build(s);
        break;
    case PDOS_RL_NOTE:
        note_build(s);                            /* extension D7g2 */
        break;
    default:
        break;
    }
    if (s->built) {
        g_d.builds++;
        g_d.on_a += s->canvas == PDOS_CV_A;
        g_d.empty += is_box(s) && s->kind != PDOS_RL_BUY && s->rows == 0;
    }
    if (s->built && row_of(s->kind) != 0u) {
        pdos_scene_set_ready(row_of(s->kind), 1);         /* the DOS form shown (7.10) */
    }
}

static void flush(uint64_t t_us)
{
    int i;
    for (i = 0; i < SLOTS; i++) {
        if (g_slot[i].kind != PDOS_RL_NONE && g_slot[i].dirty) {
            build(&g_slot[i], t_us);
        }
    }
}

/* D6fS-a's cover of a dialog the DOS graphics replace: the screen under it at its show (pdos_reskin.c wnd_cover) */
static void cover(uint16_t dlg)
{
    W16qWnd w;
    int32_t sw = 0;
    int32_t sh = 0;
    const uint8_t *scr = w16q_screen(&sw, &sh);
    W16Rect all;
    if (scr == NULL || !w16q_wnd(dlg, &w)) {
        return;
    }
    all.l = 0;
    all.t = 0;
    all.r = (int16_t)sw;
    all.b = (int16_t)sh;
    pdos_r_cover_palette(w16q_system_rgb());
    (void)pdos_r_cover_open(0, dlg, 0u, &w.wr, scr, sw, &all, sw, sh);
}

/* the slot whose dialog owns hwnd (itself or a control of it) */
static Slot *slot_of(uint16_t hwnd)
{
    W16qWnd w;
    Slot *s = find(hwnd);
    if (s != NULL) {
        return s;
    }
    if (hwnd != 0u && w16q_wnd(hwnd, &w)) {
        return find(w.parent);
    }
    return NULL;
}

void pdos_rdlg_on_event(const struct ObsEvent *e)
{
    Slot *s;
    switch (e->type) {
    case OBS_DLG_CREATE: {
        uint16_t t = e->u.create.tmpl;
        int kind = t == TMPL_FIND ? PDOS_RL_FIND : t == TMPL_ENTRY ? PDOS_RL_ENTRY : t == TMPL_PROD ? PDOS_RL_PROD
                   : t == TMPL_STACK ? PDOS_RL_STACK : (t == TMPL_PLAIN && g_buy.pending) ? PDOS_RL_BUY
                   : (t == TMPL_NOTE && g_note.form != PDOS_RL_NOTE_NONE) ? PDOS_RL_NOTE : PDOS_RL_NONE;
        if (t == TMPL_NOTE) {
            g_note.form = PDOS_RL_NOTE_NONE;      /* extension D7g2: this call's dialog (ShowHelpNote's stays) */
        }
        if (kind == PDOS_RL_NONE) {
            break;
        }
        s = new_slot(kind, e->hwnd);
        if (s == NULL) {
            break;
        }
        g_d.creates++;
        if (kind == PDOS_RL_BUY) {
            g_buy.pending = 0u;
            s->disorder = g_buy.disorder;
        } else if (kind == PDOS_RL_PROD) {
            s->civ = g_prod.civ;
            s->city = g_prod.city;
        } else if (kind == PDOS_RL_NOTE) {
            s->form = (uint8_t)pdos_rd_note_form(g_note_ra, PDOS_CU_NONE);   /* extension D7g2: its call's */
            g_note.dlg = e->hwnd;
            memset(&g_note.src, 0, sizeof g_note.src);
            g_note.src.file = -1;
            g_note.ncore = 0u;
        } else if (kind == PDOS_RL_STACK) {
            g_stk.row = -1;
            g_stk.civ = -1;                               /* its own DrawUnitStackList call names them */
            g_stk.first = -1;
        }
        controls(s);
        break;
    }
    case OBS_WND_SHOW:
        s = find(e->hwnd);
        if (s != NULL && !s->shown) {
            g_d.shows++;
            s->shown = 1u;
            s->dirty = 1u;
            if (s->kind != PDOS_RL_BUY) {
                cover(s->dlg);                            /* D6fS-a: hidden from its show (136's: pdos_reskin's) */
            }
        }
        break;
    case OBS_WND_HIDE:
    case OBS_WND_DESTROY:
        s = find(e->hwnd);
        if (s != NULL) {
            free_slot(s);                                 /* the box goes with its window; pdos_reskin closes the cover */
            break;
        }
        if (e->type == OBS_WND_DESTROY && (s = slot_of(e->hwnd)) != NULL && s->kind == PDOS_RL_BUY && !s->gone) {
            pdos_r_remove(s->dlg);                        /* D6fS-a: the MenuZ box closes with its first item */
            s->built = 0u;
            s->gone = 1u;
        }
        break;
    case OBS_LB:
    case OBS_EDIT:
    case OBS_WND_TEXT:
    case OBS_WND_ENABLE:
    case OBS_FOCUS:
        s = slot_of(e->hwnd);
        if (s != NULL && s->shown && (e->type != OBS_LB || s->kind == PDOS_RL_PROD || s->kind == PDOS_RL_FIND)) {
            /* the list's own selection and top are the core's (H2: the bar is the DOS view's) */
            if (!(e->type == OBS_LB && (e->u.lb.op == OBS_LB_SELECT || e->u.lb.op == OBS_LB_TOP))) {
                s->dirty = 1u;
            }
        }
        if (e->type == OBS_FOCUS) {
            int i;
            for (i = 0; i < SLOTS; i++) {
                if (g_slot[i].kind == PDOS_RL_ENTRY && g_slot[i].shown) {
                    g_slot[i].dirty = 1u;                 /* the cursor follows the EDIT's focus */
                }
            }
        }
        break;
    default:
        break;
    }
    flush(e->t_us);
}

void pdos_rdlg_on_probe(const struct ObsProbe *p)
{
    if (p->phase != OBS_ENTER) {
        return;
    }
    if (p->id == OBS_P_TextBoxSetup) {
        Slot *s = g_note.dlg != 0u ? find(g_note.dlg) : NULL;
        if (s != NULL && g_note.ncore == 0u) {
            static uint8_t par[PDOS_R_SRC_TOKENS * PDOS_R_SRC_PAR];
            /* extension D7g2: TextBoxSetup 10E0:0497 after LoadTextResource 10E0:03E1 and SubstituteTextTokens
               10E0:03E9: the note's tokens (g_textSubstParams) and the core's text (g_messageText) */
            memset(par, 0, sizeof par);
            (void)w16q_read((vptr_t)VA_SUBST_PARAMS, par, (uint32_t)sizeof par);
            pdos_r_src_tokens(&g_note.src, par);
            g_note.ncore = w16q_strn((vptr_t)VA_MESSAGE_TEXT, (char *)g_note.core, (uint32_t)sizeof g_note.core);
            s->dirty = 1u;
            flush(p->t_us);
        }
        return;
    }
    if (p->id == OBS_P_ShowTextNoteDialog) {
        g_note.form = (uint8_t)pdos_rd_note_form(p->ra, pdos_custom_phase());   /* extension D7g2: the next dialog 135
                                                                                       a note, or not */
        g_note_ra = p->ra;
        return;
    }
    if (p->id == OBS_P_LoadTextResource) {
        if (g_note.dlg != 0u && find(g_note.dlg) != NULL && g_note.src.state == 0u) {
            char prefix[8];
            char name[PDOS_R_SRC_NAME + 1];
            /* extension D7g2: the note's section (11D0:00E4: prefix words 0..1, name words 2..3) */
            (void)w16q_strn(w16q_argptr(p, 0u), prefix, (uint32_t)sizeof prefix);
            (void)w16q_strn(w16q_argptr(p, 2u), name, (uint32_t)sizeof name);
            pdos_r_src_load(&g_note.src, prefix, name);
        }
        return;
    }
    if (p->id == OBS_P_ChooseCityProduction) {
        g_prod.civ = w16q_arg16(p, 0u);
        g_prod.city = w16q_arg16(p, 1u);
    } else if (p->id == OBS_P_ShowTextDialog) {
        char text[256];
        memset(&g_buy, 0, sizeof g_buy);
        if (p->ra == PDOS_RL_BUY_RA) {
            int dis = 0;
            (void)w16q_strn(w16q_argptr(p, 0u), text, (uint32_t)sizeof text);
            if (pdos_rd_buy_parts(text, g_buy.name, sizeof g_buy.name, g_buy.cost, sizeof g_buy.cost, g_buy.gold,
                                  sizeof g_buy.gold, &dis)) {
                g_buy.pending = 1u;                       /* its MenuZ dialog is this module's (else the generic box) */
                g_buy.disorder = (uint8_t)dis;
            }
        }
    } else if (p->id == OBS_P_DrawUnitStackList) {
        int i;
        g_stk.civ = w16q_arg16(p, 0u);
        g_stk.first = w16q_arg16(p, 1u);
        if (p->ra == RA_STACK_LOOP) {
            g_stk.row = w16q_arg16(p, 2u);                /* a wake from the list loop (STACK_WOKEN) */
            g_d.wakes++;
        }
        for (i = 0; i < SLOTS; i++) {
            if (g_slot[i].kind == PDOS_RL_STACK && g_slot[i].shown) {
                g_slot[i].dirty = 1u;                     /* drawn again with its units (R:0866:2259: 1FE2 again) */
            }
        }
        flush(p->t_us);
    }
}

void pdos_rdlg_reset(void)
{
    int i;
    for (i = 0; i < SLOTS; i++) {
        pdos_surf_free(&g_slot[i].s);
    }
    memset(g_slot, 0, sizeof g_slot);
    memset(&g_prod, 0, sizeof g_prod);
    memset(&g_buy, 0, sizeof g_buy);
    memset(&g_stk, 0, sizeof g_stk);
    memset(&g_pick, 0, sizeof g_pick);
    memset(&g_d, 0, sizeof g_d);
    memset(&g_note, 0, sizeof g_note);            /* extension D7g2 */
    g_note.src.file = -1;
    g_note_ra = 0u;
    g_prod.civ = -1;
    g_prod.city = -1;
    g_stk.row = -1;
    g_serial = 0u;
}

void pdos_rdlg_present(void)
{
    int i;
    int want = want_canvas();
    for (i = 0; i < SLOTS; i++) {
        Slot *s = &g_slot[i];
        if (s->kind == PDOS_RL_NONE || !s->shown || s->gone) {
            continue;
        }
        if (s->dirty || !s->built) {
            build(s, w16q_now_us());
            continue;
        }
        if (is_box(s)) {
            PdosRPlace pl;
            int a;
            memset(&pl, 0, sizeof pl);
            a = want == PDOS_CV_A && pdos_reskin_a_place(s->dlg, &pl);
            if (pdos_r_place(s->dlg, a ? &pl : NULL) == 0) {
                s->canvas = (uint8_t)pdos_r_canvas(s->dlg);
            }
        } else {
            (void)own_put(s);                             /* the canvas and the A place follow the frame */
        }
    }
}

int pdos_rdlg_owns(uint16_t dlg)
{
    return find(dlg) != NULL;
}

void pdos_rdlg_advance(uint64_t t_us)
{
    int i;
    for (i = 0; i < SLOTS; i++) {
        Slot *s = &g_slot[i];
        if (s->kind == PDOS_RL_ENTRY && s->built && s->s.px != NULL) {
            int on = w16q_focus() == s->edit && pdos_blink_on(&s->blink, t_us);
            if (on != (int)s->cur_on) {
                PresentRect r = {0, 0, 0, 0};
                entry_cursor(s, on);
                r.r = s->s.w;
                r.b = s->s.h;
                pdos_compose_elem_damage(s->dlg, s->canvas == PDOS_CV_A ? PDOS_CV_A : PDOS_CV_N, r);
                if (s->canvas == PDOS_CV_N) {
                    pdos_compose_note_n_drawn();
                }
            }
        }
    }
}

int pdos_rdlg_a_rects(PresentRect *out, int max)
{
    int n = 0;
    int i;
    for (i = 0; i < SLOTS && n < max; i++) {
        const Slot *s = &g_slot[i];
        if (s->kind != PDOS_RL_NONE && !is_box(s) && s->built && s->canvas == PDOS_CV_A && s->s.px != NULL) {
            out[n].l = s->ax;
            out[n].t = s->ay;
            out[n].r = s->ax + 2 * s->s.w / pdos_surf_unit(&s->s);
            out[n].b = s->ay + 2 * s->s.h / pdos_surf_unit(&s->s);
            n++;
        }
    }
    return n;
}

/* ---- area C ------------------------------------------------------------------------------------------------------- */
/* the topmost element on a canvas: the active dialog's, else the topmost R element when it is one of these */
static Slot *top_slot(int canvas)
{
    uint16_t act = w16q_active();
    int kind = 0;
    uint16_t id;
    int i;
    for (i = 0; i < SLOTS; i++) {
        Slot *s = &g_slot[i];
        if (s->kind != PDOS_RL_NONE && s->shown && s->built && !s->gone && s->canvas == (uint8_t)canvas &&
            s->dlg == act) {
            return s;
        }
    }
    id = pdos_r_top_on(canvas, &kind);
    if (id != 0u && kind == PDOS_RK_BUILT) {
        Slot *s = find(id);
        if (s != NULL && s->shown && s->built && !s->gone) {
            return s;
        }
    }
    return NULL;
}

static int ready_of(const Slot *s)
{
    W16qWnd w;
    const PdosCore *c = pdos_seq_core();
    if (s->kind == PDOS_RL_BUY) {
        return c->mz_active && c->mz_ready && c->mz_dlg == s->dlg;
    }
    if (s->kind == PDOS_RL_ENTRY) {
        return s->edit != 0u && w16q_focus() == s->edit;
    }
    return w16q_wnd(s->dlg, &w) && w.shown && w.enabled && w16q_active() == s->dlg;
}

int pdos_rdlg_top(int canvas, uint16_t *dlg, int *ready)
{
    Slot *s = top_slot(canvas);
    if (dlg != NULL) {
        *dlg = s != NULL ? s->dlg : 0u;
    }
    if (ready != NULL) {
        *ready = s != NULL && ready_of(s);
    }
    return s != NULL ? s->kind : PDOS_RL_NONE;
}

/* the bar moved to `bar` (a view action): the highlight drawn again, FIND's window following it */
static void bar_to(Slot *s, int bar)
{
    if (bar == s->bar) {
        return;
    }
    s->bar = (int16_t)bar;
    if (s->kind == PDOS_RL_FIND) {
        int first = pdos_rd_window(s->n, s->rows > 0 ? s->rows : 1, s->first, bar < 0 ? 0 : bar);
        if (first != s->first || bar < 0) {
            s->first = (int16_t)first;
            find_build(s);
            return;
        }
        (void)pdos_r_select(s->dlg, bar - s->first);
        return;
    }
    (void)pdos_r_select(s->dlg, bar);
}

/* the box's row r chosen (help: DOS's help flag DGROUP:2F9C) */
static void choose_row(Slot *s, int r, int help, PdosRdIn *out)
{
    out->dlg = s->dlg;
    if (s->kind == PDOS_RL_BUY) {
        if (s->rows == 0) {
            out->act = PDOS_RDV_RETURN;                   /* the disorder note: any choice ends it */
        } else {
            out->act = PDOS_RDV_MZ;
            out->k = (int16_t)(r >= 0 && r < s->rows ? s->item[r] : 0);   /* -1: not bought (R:0D12:4E32), "No" */
        }
        return;
    }
    if (r < 0) {
        out->act = PDOS_RDV_ESCAPE;                       /* R:1D05:0340..0346: -1 (the current production; Cancel) */
        g_d.escapes++;
        return;
    }
    if (s->kind == PDOS_RL_FIND) {
        int k = s->first + r;
        if (k >= 0 && k < s->n) {
            out->act = PDOS_RDV_PICK;
            out->k = (int16_t)k;
        }
        return;
    }
    if (r >= s->rows) {
        return;
    }
    if (s->item[r] == PDOS_RL_MORE) {
        s->page = (int8_t)(s->page == 1 ? 2 : 1);        /* R:0ADE:1474..1489: the other page, the bar at row 0 */
        g_d.pages++;
        s->bar = 0;
        prod_build(s);
        return;
    }
    out->act = (uint8_t)(help ? PDOS_RDV_HELP : PDOS_RDV_PICK);   /* R:0ADE:1495..14E0: O8:062A, then the menu again */
    out->k = s->item[r];
}

/* the next row from `from` + 1 whose hotkey matches c on its low 5 bits (R:1D05:03FD..03E0); FIND: every core item */
static int hotkey(const Slot *s, int from, int c)
{
    if (s->kind == PDOS_RL_FIND) {
        int k;
        for (k = from + 1; k < s->n; k++) {
            uint8_t t[TEXT_MAX];
            if (lb_text(s->lb, k, t, sizeof t) && t[0] != 0u && ((t[0] ^ (unsigned)c) & (unsigned)KEY_BITS) == 0u) {
                return k;
            }
        }
        return -1;
    }
    {
        const PdosMenuBox *b = pdos_r_box(s->dlg);
        return b != NULL ? pdos_menubox_hotkey(b, from, c) : -1;
    }
}

#define VK_RETURN_ 0x0Du
#define VK_ESCAPE_ 0x1Bu
#define VK_SPACE_ 0x20u
#define VK_UP_ 0x26u
#define VK_DOWN_ 0x28u
#define VK_H_ 0x48u

void pdos_rdlg_key(int canvas, unsigned vk, unsigned ch, int alt, PdosRdIn *out)
{
    Slot *s = top_slot(canvas);
    int c = (ch & 0x8000u) != 0u ? (int)(ch & 0xFFu) : 0;
    memset(out, 0, sizeof *out);
    if (s == NULL) {
        return;
    }
    g_d.keys++;
    out->dlg = s->dlg;
    if (s->kind == PDOS_RL_STACK || (s->kind == PDOS_RL_BUY && s->rows == 0)) {
        out->act = PDOS_RDV_RETURN;                       /* R:0866:2104..210D: any key ends the popup */
        return;
    }
    if (!is_box(s)) {
        return;
    }
    if (alt) {
        if (vk == VK_H_) {
            choose_row(s, s->kind == PDOS_RL_FIND ? s->bar - s->first : s->bar, 1, out);   /* R:1D05:0386 */
        }
        return;
    }
    switch (vk) {
    case VK_UP_:
        if (s->bar > 0) {
            bar_to(s, s->bar - 1);                        /* R:1D05:0368..0374: no wrap */
        }
        return;
    case VK_DOWN_:
        if (s->bar < (s->kind == PDOS_RL_FIND ? s->n : s->rows) - 1) {
            bar_to(s, s->bar + 1);                        /* R:1D05:020B..0214 */
        }
        return;
    case VK_RETURN_:
    case VK_SPACE_:
        choose_row(s, s->kind == PDOS_RL_FIND ? s->bar - s->first : s->bar, 0, out);   /* R:1D05:0377 */
        return;
    case VK_ESCAPE_:
        choose_row(s, -1, 0, out);                        /* R:1D05:0392: -1 */
        return;
    default:
        break;
    }
    if (c != 0) {
        int k = hotkey(s, s->bar, c);
        if (k >= 0) {
            bar_to(s, k);                                 /* R:1D05:01C8: selected, not chosen */
        }
    }
}

int pdos_rdlg_hit(int frame, uint16_t dlg, int32_t x, int32_t y, int *row, int *item)
{
    Slot *s = find(dlg);
    *row = -1;
    *item = -1;
    if (s == NULL || !s->built) {
        return 0;
    }
    if (is_box(s)) {
        PdosRHit hit;
        if (!pdos_r_hit(frame, x, y, &hit) || hit.hwnd != dlg || hit.row < 0) {
            return 0;
        }
        *row = hit.row;
        *item = hit.item;
        return 1;
    }
    if (s->kind == PDOS_RL_STACK) {
        int32_t dx = x;
        int32_t dy = y;
        if (frame == PDOS_FRAME_A) {
            if (s->canvas != PDOS_CV_A) {
                return 0;
            }
            dx = (x - s->ax) / 2 + s->ox;                 /* the A point at 2x back to DOS pixels (11.4) */
            dy = (y - s->ay) / 2 + s->oy;
        } else if (s->canvas != PDOS_CV_N) {
            return 0;
        }
        *row = pdos_rd_stack_row(s->nu, dx, dy);
        *item = *row;
        return *row >= 0;
    }
    return 0;
}

int pdos_rdlg_view_row(uint16_t dlg, int row)
{
    Slot *s = find(dlg);
    if (s == NULL || !is_box(s)) {
        return 0;
    }
    if (row >= s->rows) {
        row = -1;
    }
    bar_to(s, s->kind == PDOS_RL_FIND && row >= 0 ? s->first + row : row);
    return 1;
}

void pdos_rdlg_press(int frame, int right, int32_t x, int32_t y, PdosRdIn *out)
{
    Slot *s = top_slot(frame == PDOS_FRAME_A ? PDOS_CV_A : PDOS_CV_N);
    int row = -1;
    int item = -1;
    memset(out, 0, sizeof *out);
    if (s == NULL) {
        return;
    }
    g_d.presses++;
    out->dlg = s->dlg;
    (void)pdos_rdlg_hit(frame, s->dlg, x, y, &row, &item);
    if (s->kind == PDOS_RL_STACK) {
        int ok = 1;
        int max = (int)(int16_t)w16q_rd16((vptr_t)VA_STACK_ROWS, &ok);
        if (right || row < 0) {
            out->act = PDOS_RDV_RETURN;                   /* R:0866:21BC..21FC: another button, or outside: the end */
        } else if (!ok || row >= max) {
            pdos_diag_note(PDOS_DIAG_ADAPT);              /* a DOS row the core's list does not show */
        } else {
            out->act = (uint8_t)(s->nu == 1 ? PDOS_RDV_STACK1 : PDOS_RDV_STACK);
            out->k = (int16_t)row;
            g_stk.row = -1;                               /* the wake to come */
        }
        return;
    }
    if (s->kind == PDOS_RL_BUY && s->rows == 0) {
        out->act = PDOS_RDV_RETURN;
        return;
    }
    if (is_box(s)) {
        (void)pdos_rdlg_view_row(s->dlg, row);            /* R:1D05:018A..0233: the row under the pointer, or none */
        out->act = PDOS_RDV_DRAG;
    }
}

void pdos_rdlg_choose(uint16_t dlg, int row, int right, PdosRdIn *out)
{
    Slot *s = find(dlg);
    memset(out, 0, sizeof *out);
    if (s == NULL || !is_box(s)) {
        return;
    }
    if (row >= s->rows) {
        row = -1;
    }
    if (row >= 0) {
        (void)pdos_rdlg_view_row(dlg, row);
    }
    g_d.choices++;
    choose_row(s, row, right, out);
}

/* the active list's slot (PROD, FIND) */
static Slot *list_slot(void)
{
    uint16_t act = w16q_active();
    int i;
    for (i = 0; i < SLOTS; i++) {
        Slot *s = &g_slot[i];
        if ((s->kind == PDOS_RL_PROD || s->kind == PDOS_RL_FIND) && s->dlg == act) {
            controls(s);
            return s->lb != 0u ? s : NULL;
        }
    }
    return NULL;
}

/* extension D7h: the list box a pick works on: the active list's slot's, else the Civilopedia's list (dialog 130 of
 * RunListBoxDialog, pdos_scn_pedia.h) while its dialog is active; *colw its column width (0: one column) */
static uint16_t pick_lb(int *colw)
{
    Slot *s = list_slot();
    uint16_t dlg = 0u;
    uint16_t lb = 0u;
    W16qWnd w;
    *colw = 0;
    if (s != NULL) {
        return s->lb;
    }
    if (pdos_pedia_list(&dlg, &lb) && dlg == w16q_active() && w16q_wnd(lb, &w)) {
        *colw = (int)(w.wr.r - w.wr.l) / 3;            /* 1098:1AB5..1AFF: three columns of a third of the width */
        return lb;
    }
    return 0u;
}

int pdos_rdlg_lb_pick(int k, PdosRdStep *out, int room)
{
    int colw = 0;
    uint16_t h = pick_lb(&colw);
    PdosRdLb lb;
    W16qWnd w;
    W16qFont f;
    int ok = 1;
    uint16_t font;
    int n;
    int16_t psel = -1;
    int16_t ptop = -1;
    if (h == 0u || !w16q_wnd(h, &w) || !w.shown) {
        g_d.refused++;
        return -1;
    }
    font = w16q_rd16((vptr_t)VA_FONT16, &ok);
    if (!ok || !w16q_font(font, &f) || f.height <= 0) {
        g_d.refused++;
        return -1;
    }
    memset(&lb, 0, sizeof lb);
    lb.n = (int16_t)w16q_lb_count(h);
    lb.sel = (int16_t)w16q_lb_sel(h);
    lb.top = (int16_t)w16q_lb_top(h);
    lb.item_h = f.height;
    lb.l = w.cr.l;
    lb.t = w.cr.t;
    lb.r = w.cr.r;
    lb.b = w.cr.b;
    lb.rows = (int16_t)((w.cr.b - w.cr.t) / f.height);
    if (lb.rows < 1) {
        lb.rows = 1;
    }
    lb.focus = (uint8_t)(w16q_focus() == h);
    lb.colw = (int16_t)colw;
    n = pdos_rd_lb_pick(&lb, k, out, room, &psel, &ptop);
    g_d.picks += n >= 0;
    g_d.refused += n < 0;
    if (n >= 0) {
        g_pick.lb = h;
        g_pick.sel = psel;
        g_pick.top = ptop;
        g_pick.valid = 1u;
    }
    return n;
}

int pdos_rdlg_help_point(int16_t *x, int16_t *y)
{
    Slot *s = list_slot();
    W16qWnd w;
    if (s == NULL || s->kind != PDOS_RL_PROD || !w16q_wnd(s->help, &w) || !w.shown || !w.enabled) {
        return 0;
    }
    *x = (int16_t)((w.wr.l + w.wr.r) / 2);
    *y = (int16_t)((w.wr.t + w.wr.b) / 2);
    return 1;
}

int pdos_rdlg_stack_point(int row, int16_t *x, int16_t *y)
{
    W16qWnd d;
    W16qWnd ok;
    int i;
    int32_t right;
    for (i = 0; i < SLOTS; i++) {
        Slot *s = &g_slot[i];
        if (s->kind != PDOS_RL_STACK || !w16q_wnd(s->dlg, &d) || !d.shown) {
            continue;
        }
        /* UnitStackDialogSubclassProc 11C0:3702: WM_LBUTTONUP in the client left of OK - 4: (y - 5) / 33 + 2 */
        right = (w16q_wnd(s->ok, &ok) ? ok.wr.l : d.cr.r) - d.cr.l - 4;
        if (right < 2 || d.cr.t + 21 + 33 * row >= d.cr.b) {
            return 0;
        }
        *x = (int16_t)(d.cr.l + right / 2);
        *y = (int16_t)(d.cr.t + 21 + 33 * row);           /* draft C C.12.8 I-stack: 5 + 33 r + 16 */
        return 1;
    }
    return 0;
}

void pdos_rdlg_pend_state(struct PdosPendState *st)
{
    int colw = 0;
    uint16_t h = pick_lb(&colw);                          /* extension D7h: the Civilopedia's list too */
    st->known |= (1u << PDOS_PR_LB_SEL) | (1u << PDOS_PR_LB_DONE) | (1u << PDOS_PR_STACK_WOKEN);
    st->lb_sel = -1;
    st->lb_done = 0u;
    st->lb_open = (uint8_t)(h != 0u);
    if (h != 0u) {
        int sel = w16q_lb_sel(h);
        int top = w16q_lb_top(h);
        st->lb_sel = (int16_t)sel;
        st->lb_done = (uint8_t)(g_pick.valid && g_pick.lb == h && sel == g_pick.sel && top == g_pick.top);
    }
    st->stack_row = g_stk.row;
}

static char g_line[384];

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

const char *pdos_rdlg_diag_line(void)
{
    size_t pos;
    memcpy(g_line, "rdlg", 5u);
    pos = 4u;
    pos = line_field(pos, "creates", g_d.creates);
    pos = line_field(pos, "shows", g_d.shows);
    pos = line_field(pos, "builds", g_d.builds);
    pos = line_field(pos, "on_a", g_d.on_a);
    pos = line_field(pos, "empty", g_d.empty);
    pos = line_field(pos, "keys", g_d.keys);
    pos = line_field(pos, "presses", g_d.presses);
    pos = line_field(pos, "choices", g_d.choices);
    pos = line_field(pos, "picks", g_d.picks);
    pos = line_field(pos, "escapes", g_d.escapes);
    pos = line_field(pos, "refused", g_d.refused);
    pos = line_field(pos, "pages", g_d.pages);
    pos = line_field(pos, "wakes", g_d.wakes);
    pos = line_field(pos, "notes", g_d.notes);            /* extension D7g2 */
    pos = line_field(pos, "note_paired", g_d.note_paired);
    {
        static const char *const an[6] = {"note_ax", "note_ay", "note_w", "note_h", "note_cx", "note_cy"};
        int i;
        for (i = 0; i < 6; i++) {
            pos = line_field(pos, an[i], g_d.note_a[i]);
        }
    }
    return g_line;
}

#else /* CIV_OBSERVER 0: no dialog is read; the profile's calls do nothing */

/* the home city of the stack's last unit: the core's, or the one given */
static void unit_name_hook(Run *q, int home, uint8_t *dst, size_t cap)
{
    dst[0] = 0u;
    (void)home;
    if (q->n > 0) {
        copy_cut(dst, cap, q->u[q->n - 1].home);
    }
}


const char *pdos_rdlg_diag_line(void)
{
    return "rdlg";
}

void pdos_rdlg_reset(void)
{
}

void pdos_rdlg_on_event(const struct ObsEvent *e)
{
    (void)e;
}

void pdos_rdlg_on_probe(const struct ObsProbe *p)
{
    (void)p;
}

void pdos_rdlg_present(void)
{
}

int pdos_rdlg_owns(uint16_t dlg)
{
    (void)dlg;
    return 0;
}

void pdos_rdlg_advance(uint64_t t_us)
{
    (void)t_us;
}

int pdos_rdlg_a_rects(PresentRect *out, int max)
{
    (void)out;
    (void)max;
    return 0;
}

int pdos_rdlg_top(int canvas, uint16_t *dlg, int *ready)
{
    (void)canvas;
    if (dlg != NULL) {
        *dlg = 0u;
    }
    if (ready != NULL) {
        *ready = 0;
    }
    return PDOS_RL_NONE;
}

void pdos_rdlg_key(int canvas, unsigned vk, unsigned ch, int alt, PdosRdIn *out)
{
    (void)canvas;
    (void)vk;
    (void)ch;
    (void)alt;
    memset(out, 0, sizeof *out);
}

void pdos_rdlg_press(int frame, int right, int32_t x, int32_t y, PdosRdIn *out)
{
    (void)frame;
    (void)right;
    (void)x;
    (void)y;
    memset(out, 0, sizeof *out);
}

void pdos_rdlg_choose(uint16_t dlg, int row, int right, PdosRdIn *out)
{
    (void)dlg;
    (void)row;
    (void)right;
    memset(out, 0, sizeof *out);
}

int pdos_rdlg_hit(int frame, uint16_t dlg, int32_t x, int32_t y, int *row, int *item)
{
    (void)frame;
    (void)dlg;
    (void)x;
    (void)y;
    *row = -1;
    *item = -1;
    return 0;
}

int pdos_rdlg_view_row(uint16_t dlg, int row)
{
    (void)dlg;
    (void)row;
    return 0;
}

int pdos_rdlg_lb_pick(int k, PdosRdStep *out, int room)
{
    (void)k;
    (void)out;
    (void)room;
    return -1;
}

int pdos_rdlg_help_point(int16_t *x, int16_t *y)
{
    (void)x;
    (void)y;
    return 0;
}

int pdos_rdlg_stack_point(int row, int16_t *x, int16_t *y)
{
    (void)row;
    (void)x;
    (void)y;
    return 0;
}

void pdos_rdlg_pend_state(struct PdosPendState *st)
{
    (void)st;
}

#endif /* CIV_OBSERVER */
