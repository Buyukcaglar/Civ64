/*
 * pdos_scn_fame.glue.c - the DOS Hall of Fame screen (extension D5f; pdos_scn_fame.h; SCENES 7.5, SCENES-PLAY 7.17;
 * DOS-PROFILE rows 7 and 105).  The DOS program's O3:00D7(slot) on page 0 of the N machine from FAME_TEXT,
 * FAME_RANKS and FAME_POP and the core's Hall of Fame entries.  Portable C (DESIGN.md 1).
 *
 * This is civ64's own part: the view, the core's entries put where the program keeps its own, the program's calls turned
 * into civ64's drawing.  The lines, their places and colours are the programs' own code, recompiled from the builder's
 * CIV.EXE of the DOS and the PC-98 edition (recomp/editions16.py; pdos_scn_fame.spec.py names the routines).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_assets.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_glyph.h"
#include "pdos_mach.h"
#include "pdos_registry.h"
#include "pdos_scn_fame.h"
#include "pdos_tl.h"
#include "pdos_ui.h"                           /* OPT-GFX-PC98-06: the colour words */
#include "w16_obs.h"

#include "../../recomp/editions/pdos_own.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)      /* without the edition nothing is drawn */
static int rc_fame(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_lib(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
static int rc_fame98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef _MSC_VER
#pragma optimize("", off)               /* cl /O2 is slow on the large generated functions */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif

#define DLG_FAME 148u                /* ShowHallOfFame's GR_DialogOpen(94h) (1080:012F) */

typedef struct Fame {
    uint8_t shown;                   /* between ShowHallOfFame's entry and its exit */
    uint8_t title;                   /* from the title (row 7) */
    int16_t slot;
    uint16_t wnd;                    /* ShowHallOfFame's dialog 148 */
    PdosFameEntry e[PDOS_FAME_ENTRIES];
} Fame;

static Fame g;
static PdosFameQ g_q;
static PdosFameSlotQ g_sq;
static PdosLogFn g_log;
static void *g_log_ctx;

void pdos_fame_set_query(PdosFameQ q)
{
    g_q = q;
}

void pdos_fame_set_slot_query(PdosFameSlotQ q)
{
    g_sq = q;
}

int16_t pdos_fame_arg_slot(const ObsProbe *p)
{
    if (g_sq != NULL) {
        return g_sq(p);
    }
#if CIV_OBSERVER
    return w16q_arg16(p, 0u);                                     /* 1080:06E2's argument (SI) */
#else
    (void)p;
    return -1;
#endif
}

void pdos_fame_set_log(PdosLogFn fn, void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
}

void pdos_fame_reset(void)
{
    memset(&g, 0, sizeof g);
    g.slot = -1;
}

/* a step line of the Hall of Fame (a probe step, frame 0) */
static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;                /* R:01A8:0008 (the title branch) or the end game: no timeline */
    s.frame = 0u;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

/* ---- the core's entries ----------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static int16_t le16(const uint8_t *b)
{
    return (int16_t)(uint16_t)((uint16_t)b[0] | (uint16_t)((uint16_t)b[1] << 8));
}

/* a name field: its bytes to the first NUL, at most the DOS record's 16 (R:1DC4:0500 copies 16 bytes) */
static void name16(uint8_t *dst, const uint8_t *src, size_t field)
{
    size_t n = 0u;
    while (n < PDOS_FAME_NAME && n < field && src[n] != 0u) {
        dst[n] = src[n];
        n++;
    }
    dst[n] = 0u;
}

static int def_query(PdosFameEntry out[PDOS_FAME_ENTRIES])
{
    uint8_t rec[PDOS_FAME_ENTRIES * PDOS_FAME_REC];
    int i;
    if (w16q_read((vptr_t)PDOS_FAME_VA, rec, (uint32_t)sizeof rec) != (uint32_t)sizeof rec) {
        return 0;
    }
    for (i = 0; i < PDOS_FAME_ENTRIES; i++) {
        const uint8_t *r = rec + (size_t)i * PDOS_FAME_REC;
        out[i].score = le16(r + 0x00);
        out[i].difficulty = le16(r + 0x02);
        out[i].year = le16(r + 0x06);
        out[i].population = le16(r + 0x0C);
        name16(out[i].leader, r + 0x0E, 32u);
        name16(out[i].civ, r + 0x2E, 32u);
    }
    return 1;
}
#endif

static int read_core(void)
{
    memset(g.e, 0, sizeof g.e);
    if (g_q != NULL) {
        return g_q(g.e);
    }
#if CIV_OBSERVER
    return def_query(g.e);
#else
    return 0;
#endif
}

/* ---- the program -------------------------------------------------------------------------------------------------- */
#define DS PDOS_RC_DS
#define SEG_FAME 0x2772u                    /* the program's segment of its entries ([63FCh]) */
#define OF_FAME 0x37D2u                     /* and their place: 2Eh bytes each */
#define SEG_FAME98 0x5000u
#define OF_FAME98 0x5C32u
#define SZ_FAME 0x2Eu
#define TEXTS 0x33BEu                       /* FAME_TEXT's strings, one behind the other */
#define RANK_PTRS 0x33A2u                   /* the words that point to the ranks' names, here put at RANK_AT */
#define RANK_AT 0xF800u
#define BUF 0xBA06u                         /* the program's text */
#define DS98 0x3000u

typedef struct Draw {
    PdosPort *p;
    const PdosFameEntry *e;                 /* the entries, by the program's own counter */
    uint8_t *buf;                           /* one line is asked for: into buf, and nothing drawn */
    size_t cap, n;
    int line, rank;                         /* which, and its rank */
    int texts;                              /* the lines of this entry so far */
    int row;                                /* the PC-98's: the entry they are of */
} Draw;
static uint8_t *g_mem;

static int ranked(const PdosFameEntry *e)
{
    return e->difficulty >= 0 && e->difficulty < 5;
}

static int fame_hook(DosCpu *c, int kind, uint32_t v)
{
    Draw *d = (Draw *)c->ctx;
    PdosPort *p = d->p;
    uint16_t a[7];
    const uint8_t *s;
    unsigned i;
    for (i = 0u; i < 7u; i++) {
        a[i] = dosc_arg(c, kind, i);
    }
    s = own_ds(c, a[0]);
    switch (v) {
    case 0x00000BFAu:                       /* (port, x, y, w, h, colour) */
        pdos_fill_rect(p, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], a[5]);
        break;
    case 0x0182000Au:
        pdos_line(p, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], a[4]);
        break;
    case 0x018200B3u:
        if (*s != 0u) {
            pdos_text_centred(p, s, (int16_t)a[1], (int16_t)a[2], a[3]);
        }
        break;
    case 0x0182005Cu:
        if (d->buf == NULL) {
            (void)pdos_text_t(p, s, (int16_t)a[1], (int16_t)a[2], a[3]);
        } else if (d->texts++ == d->line) {
            d->n = strlen((const char *)s);
            d->n = d->n < d->cap ? d->n : d->cap - 1u;
            memcpy(d->buf, s, d->n);
            d->buf[d->n] = 0u;
            return DOSC_WAIT;
        } else if (d->e->score <= 0) {
            return DOSC_WAIT;               /* an empty entry has one line */
        }
        break;
    case 0x018200EFu:                       /* the text's width; DOS's comparison follows */
        if (p == NULL) {
            c->ax = 0u;
        } else if (p->k == 2u) {            /* OPT-GFX-PC98-06: OVL05 1000:040F's comparison instead */
            c->ax = 2 * pdos_text_width(p, s) + FAME98_X >= FAME98_W ? 0x7000u : 0u;
        } else {
            c->ax = (uint16_t)pdos_text_width(p, s);
        }
        break;
    case 0x00000784u:                       /* G#3 (port, x, y, w, h, old, new) */
        pdos_recolour(p, (int16_t)a[1], (int16_t)a[2], a[3], a[4], (uint8_t)a[5], (uint8_t)a[6]);
        break;
    case 0x1DC40500u: {                     /* a name (far pointer, to, 16): ended within its room */
        uint8_t *to = own_ds(c, a[2]);
        memcpy(to, c->mem + dosc_lin(a[1], a[0]), a[3]);
        to[a[3]] = 0u;
        break;
    }
    case 0x20451F6Au:
        if (c->ip == 0x0237u && d->buf != NULL) {       /* the rank: the caller's */
            dosc_w16(c, c->ss, (uint16_t)(c->sp + 4u), (uint16_t)d->rank);
        }
        return own_sub(c, rc_lib, v);
    case 0x20451E22u:
        if (c->ip == 0x02ACu && !ranked(&d->e[(int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 8u))])) {
            if (d->line == 0) {
                pdos_diag_note(PDOS_DIAG_TABLE);        /* DOS indexes past the table */
            }
            break;
        }
        return own_sub(c, rc_lib, v);
    default:
        return own_sub(c, rc_lib, v);
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* string i of a table at DGROUP:off; the offset behind it */
static uint16_t put_str(DosCpu *c, uint16_t off, int table, uint32_t i)
{
    uint32_t len = 0u;
    const uint8_t *s = pdos_table_str(table, i, &len);
    len = s != NULL && len < 64u ? len : 0u;
    if (len != 0u) {
        own_put(c, off, s, len);
    }
    *own_ds(c, (uint16_t)(off + len)) = 0u;
    return (uint16_t)(off + len + 1u);
}

static void put_entry(uint8_t *r, const PdosFameEntry *e, int names)
{
    const int16_t w[4] = {e->score, e->difficulty, e->year, e->population};
    static const uint8_t at[4] = {0u, 2u, 6u, 0x0Cu};
    int k;
    memset(r, 0, SZ_FAME);
    for (k = 0; k < 4; k++) {
        r[at[k]] = (uint8_t)((uint16_t)w[k] & 0xFFu);
        r[at[k] + 1] = (uint8_t)((uint16_t)w[k] >> 8);
    }
    for (k = 0; names && k < PDOS_FAME_NAME && e->leader[k] != 0u; k++) {
        r[0x0E + k] = e->leader[k];
    }
    for (k = 0; names && k < PDOS_FAME_NAME && e->civ[k] != 0u; k++) {
        r[0x1E + k] = e->civ[k];
    }
}

static void fame_fill(DosCpu *c, Draw *d, PdosPort *p, const PdosFameEntry *e, int n)
{
    uint16_t o = TEXTS;
    uint32_t i;
    memset(d, 0, sizeof *d);
    d->p = p;
    d->e = e;
    own_cpu(c, &g_mem, DS, 0, fame_hook, d);
    for (i = 0u; i < (uint32_t)PDOS_FT_COUNT; i++) {
        o = put_str(c, o, PDOS_T_FAME_TEXT, i);
    }
    o = RANK_AT;
    for (i = 0u; i < 5u; i++) {
        own_w(c, RANK_PTRS + 2u * i, o);
        o = put_str(c, o, PDOS_T_FAME_RANKS, i);
    }
    o = 0x2FD2u;
    for (i = 0u; i < 3u; i++) {
        o = put_str(c, o, PDOS_T_FAME_POP, i);
    }
    own_w(c, 0x63FCu, (int)SEG_FAME);
    for (i = 0u; (int)i < n; i++) {
        put_entry(c->mem + SEG_FAME * 16u + OF_FAME + SZ_FAME * i, &e[i], 1);
    }
}

size_t pdos_fame_line(const PdosPort *p, const PdosFameEntry *e, int rank, int line, uint8_t *buf, size_t cap)
{
    DosCpu c;
    Draw d;
    PdosPort q;
    if (buf == NULL || cap == 0u) {
        return 0u;
    }
    buf[0] = 0u;
    if (e == NULL || line < 0 || line > 2) {
        return 0u;
    }
    if (p != NULL) {
        q = *p;
    }
    fame_fill(&c, &d, p != NULL ? &q : NULL, e, 1);
    d.buf = buf;
    d.cap = cap;
    d.line = line;
    d.rank = rank;
    own_fw(&c, 6, -1);
    own_fw(&c, -6, 0);
    own_fw(&c, -8, 0);                      /* entry 0 */
    (void)own_at(&c, rc_fame, OWN_OVL, 0x01D1u);
    return d.n;
}

void pdos_fame_draw(PdosPort *p, const PdosFameEntry e[PDOS_FAME_ENTRIES], int slot)
{
    DosCpu c;
    Draw d;
    if (p == NULL || e == NULL) {
        return;
    }
    fame_fill(&c, &d, p, e, PDOS_FAME_ENTRIES);
    dosc_push(&c, (uint16_t)slot);          /* O3:00D7(slot), to its "Clear" button, which is left out (P18) */
    dosc_enter(&c, OWN_OVL, 0x00D7u, 1);
    (void)rc_fame(&c);
}

/* OPT-GFX-PC98-06: DrawText 1321:0078 at PC-98 pixel (x, y) */
static void text98(PdosPort *p, const uint8_t *s, int32_t x, int32_t y, uint16_t colour)
{
    int16_t qx;
    int16_t qy;
    PdosPort q = pdos_p98_at(p, x, y, &qx, &qy);
    (void)pdos_text_t(&q, s, qx, qy, colour);
}

/* OVL05 1000:00EA: its texts are DOS's (the core's entries), so what it puts together is passed by */
static int fame98_hook(DosCpu *c, int kind, uint32_t v)
{
    Draw *d = (Draw *)c->ctx;
    uint8_t buf[PDOS_FAME_TEXT];
    int16_t a[7];
    unsigned i;
    for (i = 0u; i < 7u; i++) {
        a[i] = (int16_t)dosc_arg(c, kind, i);
    }
    switch (v) {
    case 0x1AC301A0u:                       /* the stack for a routine's locals */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    case 0x032101AAu:                       /* (x, y, w, h, colour) */
        pdos_p98_fill(d->p, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        break;
    case 0x03210008u:
        pdos_p98_line(d->p, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        break;
    case 0x032100E0u: {                     /* the two headings */
        uint32_t len = 0u;
        const uint8_t *s = pdos_table_str(PDOS_T_FAME_TEXT, d->texts++ == 0 ? PDOS_FT_TITLE : PDOS_FT_HEADING, &len);
        if (s != NULL) {
            len = len < sizeof buf ? len : (uint32_t)sizeof buf - 1u;
            memcpy(buf, s, len);
            buf[len] = 0u;
            pdos_text_centred(d->p, buf, (int16_t)(a[1] / 2), (int16_t)(a[2] / 2), (uint16_t)a[3]);
        }
        break;
    }
    case 0x03210078u: {                     /* an entry's next line */
        int row = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 8u));
        if (row != d->row) {
            d->row = row;
            d->line = 0;
        }
        (void)pdos_fame_line(d->p, &d->e[row], row + 1, d->line++, buf, sizeof buf);
        text98(d->p, buf, a[1], a[2], (uint16_t)a[3]);
        break;
    }
    case 0x03581ED0u:                       /* (port, x, y, w, h, old, new) */
        pdos_p98_recolour(d->p, a[1], a[2], a[3], a[4], (uint8_t)a[5], (uint8_t)a[6]);
        break;
    case 0x03210124u:                       /* the width: none, the line's end is found above */
        c->ax = 0u;
        break;
    default:                                /* its texts */
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static uint8_t *g_mem98;                    /* (its lines are made on the other) */

void pdos_fame_draw98(PdosPort *p, const PdosFameEntry e[PDOS_FAME_ENTRIES], int slot, int title)
{
    DosCpu c;
    Draw d;
    int set = title ? (int)PDOS_P98W_TITLE : (int)PDOS_P98W_PLAY;
    int i;
    if (p == NULL || e == NULL) {
        return;
    }
    memset(&d, 0, sizeof d);
    d.p = p;
    d.e = e;
    d.row = -1;
    own_cpu(&c, &g_mem98, DS98, 0, fame98_hook, &d);
    own_w(&c, 0xC330u, pdos_menubox_p98_word(set, 0));
    own_w(&c, 0xBBF0u, pdos_menubox_p98_word(set, 2));
    own_w(&c, 0x74BAu, (int)SEG_FAME98);
    for (i = 0; i < PDOS_FAME_ENTRIES; i++) {
        put_entry(c.mem + SEG_FAME98 * 16u + OF_FAME98 + SZ_FAME * (unsigned)i, &e[i], 0);
    }
    dosc_push(&c, (uint16_t)slot);
    dosc_enter(&c, OWN_OVL98, 0x00EAu, 1);
    (void)rc_fame98(&c);
}

/* ---- the view ----------------------------------------------------------------------------------------------- */
void pdos_fame_open(int16_t slot, int title, uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    if (g.shown) {
        pdos_diag_note(PDOS_DIAG_SEQ);                            /* a second entry before the exit */
    }
    g.shown = 1u;
    g.title = (uint8_t)(title != 0);
    g.slot = slot;
    g.wnd = 0u;
    if (!read_core()) {
        memset(g.e, 0, sizeof g.e);                               /* unread: five empty rows */
        pdos_diag_note(PDOS_DIAG_SEQ);
    }
    if (m->cur->k == 2u) {
        pdos_fame_draw98(m->cur, g.e, slot, title);               /* OPT-GFX-PC98-06: the PC-98 driver's page 0 */
    } else {
        pdos_fame_draw(m->cur, g.e, slot);
    }
    pdos_compose_note_n_drawn();
    log_step("fame", "O3:00D7", slot, t_us);
}

void pdos_fame_close(uint64_t t_us)
{
    if (!g.shown) {
        return;
    }
    g.shown = 0u;
    g.title = 0u;
    g.wnd = 0u;
    log_step("fame_end", "O3:050B", g.slot, t_us);
}

void pdos_fame_on_event(const ObsEvent *e)
{
    if (e->type == OBS_DLG_CREATE && g.shown && g.wnd == 0u && e->hwnd != 0u && e->u.create.tmpl == DLG_FAME) {
        g.wnd = e->hwnd;                                          /* ShowHallOfFame's GR_DialogOpen (1080:0132) */
    } else if ((e->type == OBS_WND_DESTROY || e->type == OBS_WND_CREATE) && e->hwnd != 0u && e->hwnd == g.wnd) {
        g.wnd = 0u;
    }
}

int pdos_fame_shown(void)
{
    return g.shown;
}

int pdos_fame_slot(void)
{
    return g.slot;
}

int pdos_fame_title(void)
{
    return g.shown && g.title;
}

uint16_t pdos_fame_wnd(void)
{
    return g.shown ? g.wnd : 0u;
}

int pdos_fame_pointer_hidden(void)
{
    return g.shown && g.title;
}

const PdosFameEntry *pdos_fame_entries(void)
{
    return g.e;
}
