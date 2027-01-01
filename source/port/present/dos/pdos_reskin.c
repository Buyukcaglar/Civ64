/*
 * pdos_reskin.c - class R re-skins on the N canvas (pdos_reskin.h; extension D5b; design
 * docs/verify/ext-d1-draft-B.md 11.1..11.4, 6.1, 6.4).  Portable C; the w16 reads are under CIV_OBSERVER.
 * Extension D6f: the A canvas, the menu bar and the drop-downs (pdos_reskin.h).  Extension D6fS-b: the DOS bar and
 * the DOS menus in them (pdos_menu.h), the DOS highlight (ruling H2) and the click model (ruling M2).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"                           /* extension D7g: the dismissal's events */
#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_glyph.h"
#include "pdos_menu.h"                       /* extension D6fS-b */
#include "pdos_obs44.h"                      /* MODERN-44: flush's guard, the verify mode */
#include "pdos_pal.h"                        /* unit MACB1: pdos_dac_to_rgb8 */
#include "pdos_reskin.h"
#include "pdos_rdlg.h"                  /* extension D7f */
#include "pdos_scene.h"
#include "pdos_scn_leader.h"                /* extension D7k: the leader audience's boxes */
#include "pdos_scn_news.h"                  /* OPT-GFX-PC98-06: the quiz's answers */
#include "pdos_scn_report.h"                 /* extension D7g: the advisor portraits */
#include "pdos_scn_space.h"                  /* OPT-GFX-PC98-06: the spaceship's boxes */
#include "pdos_seq.h"
#include "pdos_shadow.h"
#include "pdos_shapes98.h"                   /* OPT-GFX-PC98-05 */
#include "pdos_ublink.h"                     /* extension D6fS-b: the active unit (the ORDERS menu) */
#include "pdos_ui.h"
#include "w16_obs.h"

typedef struct RBox {
    uint8_t used;
    uint32_t z;                      /* the order of the element's first set (its compose z place) */
    PdosRSpec spec;                  /* as last set (memcpy'd: the comparison includes the padding) */
    PdosMenuBox box;                 /* its layout at the surface's place, canvas coordinates */
    PdosSurf s;                      /* the element's surface */
    int16_t ex, ey;                  /* the surface's canvas position */
    uint8_t frameless;               /* the box reads the composed page 0 under it */
    uint32_t p0_gen;                 /* page 0's generation at the drawing (a frameless box redraws after) */
    /* extension D6f */
    uint8_t canvas;                  /* PDOS_CV_N, or PDOS_CV_A: laid out at the surface's (0, 0), placed by pl */
    PdosRPlace pl;                   /* the A place (memset before filled: compared whole) */
    int32_t ax, ay;                  /* the A element's canvas position (the anchor clamped) */
    uint8_t aable;                   /* a generic box of decision 1 (a #MsgBox, a MenuZ box of dialog 136 or 145):
                                        on the A canvas while the frame is A */
    uint16_t tmpl;                   /* a MenuZ box's dialog template (its scene row's), 0 none */
    /* extension D6fSd */
    uint8_t dos;                     /* its call carries DOS's place (dx, dy) (extension D7g2: the N canvas's) */
    int16_t dx, dy;
    uint8_t held;                    /* extension D7g: the held recommendation (PDOS_R_HELD_ID): not hit, no menu */
} RBox;

static RBox g_box[PDOS_R_BOXES];
static uint32_t g_z;
/* MODERN-44 (audit F5): bit i set while g_box[i] is used and frameless, the only boxes flush may draw again.  Kept at
 * each write of used or frameless: drop's and the new box's memset, draw's two assignments of frameless, the
 * reset's memset (fl_note) */
static uint32_t g_flmask;

static void fl_note(const RBox *b)
{
    uint32_t bit = 1u << (uint32_t)(b - g_box);
    g_flmask = b->used && b->frameless ? (g_flmask | bit) : (g_flmask & ~bit);
}

#define ANCHORS 8
#define MB_IDCANCEL 2                    /* IDCANCEL: a message box's Cancel button (W16qMsgBox.btn[].id) */
static struct {
    uint16_t hwnd;
    int16_t x, y;
} g_anchor[ANCHORS];

/* ---- the builder ------------------------------------------------------------------------------------- */
void pdos_r_spec_init(PdosRSpec *s, uint16_t id, int kind, int16_t x, int16_t y)
{
    memset(s, 0, sizeof *s);
    s->id = id;
    s->kind = (uint8_t)kind;
    s->font = PDOS_R_FONT;
    s->x = x;
    s->y = y;
    s->sel = -1;
}

static int nlines(const PdosRSpec *s)
{
    return s->nhdr + s->nrows;
}

/* one header line: the bytes [a, b) of t, its trailing spaces dropped */
static int put_header(PdosRSpec *s, const uint8_t *t, size_t a, size_t b)
{
    size_t n;
    int i;
    if (nlines(s) >= PDOS_R_LINES) {
        return 0;
    }
    while (b > a && t[b - 1u] == (uint8_t)' ') {
        b--;
    }
    n = b - a < (size_t)(PDOS_R_LINE - 1) ? b - a : (size_t)(PDOS_R_LINE - 1);
    /* the headers precede the rows: the rows move one line down */
    for (i = nlines(s); i > s->nhdr; i--) {
        memcpy(s->line[i], s->line[i - 1], PDOS_R_LINE);
    }
    memset(s->line[s->nhdr], 0, PDOS_R_LINE);
    memcpy(s->line[s->nhdr], t + a, n);
    s->nhdr++;
    return 1;
}

/* one line of out: the bytes [a, b) of t, its trailing spaces dropped, at most PDOS_R_LINE - 1 bytes (extension D6fSc:
 * D5b's put_header cut into a line array) */
static void put_line(uint8_t *out, const uint8_t *t, size_t a, size_t b)
{
    size_t n;
    while (b > a && t[b - 1u] == (uint8_t)' ') {
        b--;
    }
    n = b - a < (size_t)(PDOS_R_LINE - 1) ? b - a : (size_t)(PDOS_R_LINE - 1);
    memset(out, 0, PDOS_R_LINE);
    memcpy(out, t + a, n);
}

/* one source line (no line feed) wrapped by R:1F4D:0088's rule: a line ends before the word that would pass
 * lim pixels in `font`, at the last space (a word longer than the line is cut where it passes); the leading
 * spaces and '_' of each line are dropped (R:1D05:04EF would take it for an item).  Into lines[0..max); returns
 * the lines written (extension D6fSc: D5b's wrap_line with the width and the output as parameters) */
static int wrap_piece(const uint8_t *t, size_t n, int font, int32_t lim, uint8_t (*lines)[PDOS_R_LINE], int max)
{
    size_t i = 0u;
    int added = 0;
    if (max <= 0) {
        return 0;
    }
    if (n == 0u) {
        put_line(lines[0], t, 0u, 0u);          /* an empty line stays a line */
        return 1;
    }
    while (i < n && added < max) {
        size_t k;
        size_t cut = n;
        size_t space = 0u;
        int32_t w = 0;
        while (i < n && (t[i] == (uint8_t)' ' || t[i] == (uint8_t)'_')) {
            i++;
        }
        if (i >= n) {
            break;
        }
        for (k = i; k < n; k++) {
            if (t[k] == (uint8_t)' ') {
                space = k;
            }
            w += pdos_char_width(font, (int)t[k]);
            if (w > lim && k > i) {
                cut = space > i ? space : k;
                break;
            }
        }
        put_line(lines[added], t, i, cut);
        added++;
        i = cut;
    }
    return added;
}

/* one source line (no line feed) wrapped at PDOS_R_WRAP x 8 pixels in the box's font (D5b's rule) */
static int wrap_line(PdosRSpec *s, const uint8_t *t, size_t n)
{
    static uint8_t l[PDOS_R_LINES][PDOS_R_LINE];
    int c = wrap_piece(t, n, (int)s->font, (int32_t)PDOS_R_WRAP * 8, l, PDOS_R_LINES - nlines(s));
    int k;
    int added = 0;
    for (k = 0; k < c; k++) {
        added += put_header(s, l[k], 0u, strlen((const char *)l[k]));
    }
    return added;
}

int pdos_r_spec_header(PdosRSpec *s, const uint8_t *text, size_t n, int fold)
{
    uint8_t buf[512];
    size_t a = 0u;
    size_t i;
    int added = 0;
    for (i = 0u; i < n && text[i] != 0u; i++) {
    }
    n = i;
    while (a <= n) {
        size_t b = a;
        size_t m;
        while (b < n && text[b] != 0x0Au) {
            b++;
        }
        m = b;
        if (m > a && text[m - 1u] == 0x0Du) {
            m--;
        }
        if (b == n && m == a && a > 0u) {
            break;                                /* a final line feed ends the text */
        }
        if (fold) {
            size_t f = pdos_fold(text + a, m - a, buf, sizeof buf);
            added += wrap_line(s, buf, f);
        } else {
            size_t c = m - a < sizeof buf - 1u ? m - a : sizeof buf - 1u;
            memcpy(buf, text + a, c);
            added += wrap_line(s, buf, c);
        }
        a = b + 1u;
    }
    return added;
}

int pdos_r_spec_row(PdosRSpec *s, const uint8_t *text, size_t n, int fold, uint16_t ctl, const W16Rect *r,
                    int item, int disabled)
{
    uint8_t raw[PDOS_R_LINE * 2];
    uint8_t out[PDOS_R_LINE];
    size_t m = 0u;
    size_t i;
    size_t f;
    int row = s->nrows;
    if (nlines(s) >= PDOS_R_LINES || row >= PDOS_R_ROWS) {
        return -1;
    }
    for (i = 0u; i < n && text[i] != 0u && m < sizeof raw; i++) {
        if (text[i] == (uint8_t)'&') {
            if (i + 1u < n && text[i + 1u] == (uint8_t)'&') {
                raw[m++] = (uint8_t)'&';          /* "&&": the ampersand itself */
                i++;
            }
            continue;                             /* '&': the mnemonic mark, not drawn */
        }
        raw[m++] = text[i];
    }
    memset(out, 0, sizeof out);
    out[0] = (uint8_t)' ';                        /* R:1D05:04EF: an item line starts with a space */
    if (fold) {
        f = pdos_fold(raw, m, out + 1, sizeof out - 1u);
    } else {
        f = m < sizeof out - 2u ? m : sizeof out - 2u;
        memcpy(out + 1, raw, f);
    }
    out[1u + f] = 0u;
    memcpy(s->line[nlines(s)], out, PDOS_R_LINE);
    s->ctl[row] = ctl;
    if (r != NULL) {
        s->ctl_rect[row] = *r;
    }
    s->item[row] = (int16_t)item;
    if (disabled && row < 32) {
        s->disabled |= 1u << row;
    }
    s->nrows++;
    return row;
}

/* ---- extension D6fSc: DOS's line rule and the paired boxes (pdos_reskin.h) ------------------------------------ */
static int is_break(uint8_t c)
{
    return c == 0x0Au || c == 0x0Du || c == (uint8_t)'^';
}

int pdos_r_dos_wrap(const uint8_t *text, size_t n, int font, uint8_t (*lines)[PDOS_R_LINE], int max)
{
    size_t i;
    size_t a = 0u;
    int hand = 0;
    int out = 0;
    int32_t lim;
    if (text == NULL || lines == NULL || max <= 0) {
        return 0;
    }
    for (i = 0u; i < n && text[i] != 0u; i++) {
        if (text[i] == 0x0Au || text[i] == (uint8_t)'^') {
            hand = 1;                             /* DOS's own breaks: its lines are kept */
        }
    }
    n = i;
    lim = (int32_t)(hand ? PDOS_R_WRAP : PDOS_R_DOS_WRAP) * 8;
    while (a < n && out < max) {
        size_t b = a;
        size_t next;
        while (b < n && !is_break(text[b])) {
            b++;
        }
        next = b + 1u;
        if (b + 1u < n && text[b] == 0x0Du && text[b + 1u] == 0x0Au) {
            next = b + 2u;                        /* "\r\n": one break */
        } else if (b + 1u < n && text[b] == (uint8_t)'^' && text[b + 1u] == (uint8_t)' ') {
            next = b + 2u;                        /* R:1F4D:0000: the byte after '^' becomes the line feed */
        }
        out += wrap_piece(text + a, b - a, font, lim, lines + out, max - out);
        a = next;
    }
    return out;
}

int pdos_r_spec_dos_lines(PdosRSpec *s, const uint8_t *text, size_t n, int fold)
{
    static uint8_t buf[4096];
    static uint8_t l[PDOS_R_LINES][PDOS_R_LINE];
    const uint8_t *t = text;
    size_t i;
    int c;
    int k;
    int added = 0;
    if (s == NULL || text == NULL) {
        return 0;
    }
    if (fold) {
        size_t m = 0u;
        for (i = 0u; i < n && text[i] != 0u; i++) {
            const char *r = (text[i] == 0x0Au || text[i] == 0x0Du) ? NULL : pdos_fold_byte(text[i]);
            size_t len = r != NULL ? strlen(r) : 1u;
            if (m + len + 1u > sizeof buf) {
                break;
            }
            if (r != NULL) {
                memcpy(buf + m, r, len);
            } else {
                buf[m] = text[i];                 /* the breaks stay (pdos_fold makes them '?') */
            }
            m += len;
        }
        buf[m] = 0u;
        t = buf;
        n = m;
    }
    c = pdos_r_dos_wrap(t, n, (int)s->font, l, PDOS_R_LINES - nlines(s));
    for (k = 0; k < c; k++) {
        added += put_header(s, l[k], 0u, strlen((const char *)l[k]));
    }
    return added;
}

/* R:1F4D:0000(columns) as FORMATS 3.3 states it, over the n bytes of t into out (cap with its NUL): a '^' becomes a space
 * and the next byte a line feed; a line feed restarts the count; a space becomes a line feed once the count has passed
 * columns and the next byte is not a space.  The bytes written, 0 when they do not fit */
static size_t dos_breaks(const uint8_t *t, size_t n, uint8_t *out, size_t cap, int columns)
{
    size_t i;
    int count = 0;
    if (n + 1u > cap) {
        return 0u;
    }
    memcpy(out, t, n);
    out[n] = 0u;
    for (i = 0u; i < n; i++) {
        uint8_t c = out[i];
        if (c == (uint8_t)'^') {
            out[i] = (uint8_t)' ';
            if (i + 1u < n) {
                out[i + 1u] = 0x0Au;
                i++;
            }
            count = 0;
        } else if (c == 0x0Au) {
            count = 0;
        } else if (c == (uint8_t)' ' && count > columns && (i + 1u >= n || out[i + 1u] != (uint8_t)' ')) {
            out[i] = 0x0Au;
            count = 0;
        } else {
            count++;
        }
    }
    return n;
}

/* a DOS box text (R:1D05:0475's form: header lines, then the items, a line starting with ' ' or '_' an item,
 * R:1D05:04EF) into out: the header lines each ended by a line feed, the items' texts; 1, or 0 when it does not fit or a
 * header line follows the items */
static int split_box_text(const uint8_t *t, size_t n, PdosRPair *out)
{
    size_t a = 0u;
    out->nhdr = 0u;
    out->nrows = 0;
    while (a < n) {
        size_t b = a;
        while (b < n && t[b] != 0x0Au) {
            b++;
        }
        if (b > a && (t[a] == (uint8_t)' ' || t[a] == (uint8_t)'_')) {
            if (out->nrows >= PDOS_R_ROWS) {
                return 0;
            }
            put_line(out->row[out->nrows], t, a + 1u, b);
            out->nrows++;
        } else if (out->nrows == 0) {
            if ((size_t)out->nhdr + (b - a) + 2u > sizeof out->hdr) {
                return 0;
            }
            memcpy(out->hdr + out->nhdr, t + a, b - a);
            out->nhdr += (uint32_t)(b - a);
            out->hdr[out->nhdr++] = 0x0Au;
        } else if (b > a) {
            return 0;
        }
        a = b + 1u;
    }
    out->hdr[out->nhdr] = 0u;
    return out->nhdr > 0u;
}

/* the first run of digits from r: its start and *n bytes, NULL when none */
static const char *digits(const char *r, size_t *n)
{
    *n = 0u;
    while (*r != '\0' && (*r < '0' || *r > '9')) {
        r++;
    }
    while (r[*n] >= '0' && r[*n] <= '9') {
        (*n)++;
    }
    return *n > 0u ? r : NULL;
}

/* the rate menus (R:0403:35CE..366D, R:0403:36B9..3758): header string `base` up to its line feed, then per core row
 * its first number, string base + 1, its second number and string base + 2 up to its line feed */
static int pair_rates(uint32_t base, const char *const *core_row, int nrows, PdosRPair *out)
{
    uint32_t lh = 0u;
    uint32_t l1 = 0u;
    uint32_t l2 = 0u;
    const uint8_t *h = pdos_table_str(PDOS_T_BOX_RATES, base, &lh);
    const uint8_t *s1 = pdos_table_str(PDOS_T_BOX_RATES, base + 1u, &l1);
    const uint8_t *s2 = pdos_table_str(PDOS_T_BOX_RATES, base + 2u, &l2);
    uint32_t i;
    int k;
    if (h == NULL || s1 == NULL || s2 == NULL || nrows > PDOS_R_ROWS) {
        return 0;
    }
    for (i = 0u; i < lh && h[i] != 0x0Au; i++) {
    }
    if (i >= lh || i + 2u > sizeof out->hdr) {
        return 0;                                 /* the header ends at its line feed (then the first item's ' ') */
    }
    memcpy(out->hdr, h, i);
    out->hdr[i] = 0x0Au;
    out->hdr[i + 1u] = 0u;
    out->nhdr = i + 1u;
    for (i = 0u; i < l2 && s2[i] != 0x0Au; i++) {
    }
    l2 = i;                                       /* "...)" without its "\n " (the next item's start) */
    for (k = 0; k < nrows; k++) {
        size_t n0 = 0u;
        size_t n1 = 0u;
        const char *p0 = core_row[k] != NULL ? digits(core_row[k], &n0) : NULL;
        const char *p1 = p0 != NULL ? digits(p0 + n0, &n1) : NULL;
        size_t m = 0u;
        uint8_t *r = out->row[k];
        if (p1 == NULL || n0 + l1 + n1 + l2 + 1u > PDOS_R_LINE) {
            return 0;                             /* the core's two numbers fill DOS's two slots */
        }
        memset(r, 0, PDOS_R_LINE);
        memcpy(r + m, p0, n0);
        m += n0;
        memcpy(r + m, s1, l1);
        m += l1;
        memcpy(r + m, p1, n1);
        m += n1;
        memcpy(r + m, s2, l2);
    }
    out->nrows = nrows;
    return 1;
}

int pdos_r_pair_text(int pair, const char *const *core_row, int nrows, PdosRPair *out)
{
    static uint8_t buf[1024];
    const uint8_t *t = NULL;
    uint32_t len = 0u;
    if (out == NULL || core_row == NULL || nrows <= 0) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    if (pair == PDOS_R_PAIR_TAX || pair == PDOS_R_PAIR_LUX) {
        if (pair_rates(pair == PDOS_R_PAIR_TAX ? 0u : 3u, core_row, nrows, out)) {
            return 1;
        }
        memset(out, 0, sizeof *out);
        return 0;
    }
    if (pair == PDOS_R_PAIR_QUIT) {
        t = pdos_table_str(PDOS_T_BOX_QUIT, 0u, &len);   /* R:0403:38B6: copied to BA06 as it is */
    } else if (pair == PDOS_R_PAIR_REV) {
        uint32_t nl = 0u;
        const uint8_t *name = pdos_table_str(PDOS_T_BOX_REV_SECTION, 0u, &nl);
        const uint8_t *sec = NULL;
        uint32_t sl = 0u;
        char nm[16];
        if (name != NULL && nl > 0u && nl < sizeof nm) {
            memcpy(nm, name, nl);
            nm[nl] = '\0';
            if (pdos_text_section(PDOS_F_KING_TXT, nm, &sec, &sl) >= 0 && sec != NULL) {
                len = (uint32_t)dos_breaks(sec, sl, buf, sizeof buf, 80);   /* R:1F4D:044F's R:1F4D:0000(50h) */
                t = len > 0u ? buf : NULL;
            }
        }
    }
    if (t == NULL || !split_box_text(t, len, out) || out->nrows != nrows) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    return 1;
}

/* ---- extension D6fSd: the section texts and the DOS places (pdos_reskin.h) -------------------------------------- */
int pdos_r_src_file(const char *prefix)
{
    static const struct {
        const char *prefix;
        int file;
    } map[] = {{"KNG", PDOS_F_KING_TXT}, {"ERR", PDOS_F_ERROR_TXT}, {"HLP", PDOS_F_HELP_TXT},
               {"MAK", PDOS_F_PRODUCE_TXT}};
    size_t i;
    if (prefix == NULL) {
        return -1;
    }
    for (i = 0u; i < sizeof map / sizeof map[0]; i++) {
        if (strcmp(prefix, map[i].prefix) == 0) {
            return map[i].file;
        }
    }
    return -1;
}

void pdos_r_src_load(PdosRSrc *s, const char *prefix, const char *name)
{
    size_t n = 0u;
    if (s == NULL) {
        return;
    }
    memset(s, 0, sizeof *s);
    s->state = 1u;
    s->file = -1;
    if (name == NULL) {
        return;
    }
    while (n < sizeof s->name && name[n] != '\0') {
        n++;
    }
    if (n == 0u || n >= sizeof s->name) {
        return;                                   /* no name, or one too long for a DOS section name: unpaired */
    }
    memcpy(s->name, name, n);
    s->file = (int16_t)pdos_r_src_file(prefix);
}

void pdos_r_src_tokens(PdosRSrc *s, const uint8_t par[PDOS_R_SRC_TOKENS * PDOS_R_SRC_PAR])
{
    int k;
    if (s == NULL || par == NULL || s->state == 0u) {
        return;
    }
    if (s->state == 2u) {
        s->state = 0u;                            /* a second substitution without a load (ChooseCityProduction's
                                                     AppendTextResource): the text noted is not the core's any more */
        return;
    }
    for (k = 0; k < PDOS_R_SRC_TOKENS; k++) {
        const uint8_t *v = par + (size_t)k * PDOS_R_SRC_PAR;
        size_t n = 0u;
        while (n < PDOS_R_SRC_PAR - 1u && v[n] != 0u) {
            n++;
        }
        memcpy(s->par[k], v, n);
        s->par[k][n] = '\0';
    }
    s->state = 2u;
}

int pdos_r_pair_section(const PdosRSrc *s, const uint8_t *suffix, size_t nsuffix, int nrows, PdosRPair *out)
{
    static uint8_t raw[1024];
    static uint8_t buf[1280];
    static uint8_t val[PDOS_R_SRC_TOKENS][3 * PDOS_R_SRC_PAR];
    const char *vals[PDOS_TOKENS];
    char nm[1 + PDOS_R_SRC_NAME];
    const uint8_t *sec = NULL;
    uint32_t sl = 0u;
    size_t len;
    size_t i;
    int k;
    if (out == NULL) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    if (s == NULL || s->state != 2u || s->file < 0 || nrows < 0 || nrows > PDOS_R_ROWS) {
        return 0;
    }
    nm[0] = '*';                                  /* the DOS callers' form of a section name (pdos_assets.h) */
    memcpy(nm + 1, s->name, sizeof s->name);
    nm[sizeof nm - 1u] = '\0';
    if (pdos_text_section(s->file, nm, &sec, &sl) < 0 || sec == NULL || sl + 1u > sizeof raw) {
        return 0;
    }
    memcpy(raw, sec, sl);                         /* R:1F4D:01AD's buffer: the records, each followed by one space */
    raw[sl] = 0u;
    for (k = 0; k < PDOS_R_SRC_TOKENS; k++) {
        (void)pdos_fold((const uint8_t *)s->par[k], strlen(s->par[k]), val[k], sizeof val[k]);
        vals[k] = (const char *)val[k];
    }
    pdos_tokens(raw, sizeof raw, vals);           /* R:1F4D:0471: the core's values */
    len = strlen((const char *)raw);
    if (len == 0u) {
        return 0;
    }
    len = dos_breaks(raw, len, buf, sizeof buf, 80);   /* R:1F4D:044F's R:1F4D:0000(50h) */
    if (len == 0u) {
        return 0;
    }
    if (suffix != NULL && nsuffix > 0u && suffix[0] != 0u) {
        if (buf[len - 1u] != 0x0Au) {
            buf[len++] = 0x0Au;                   /* R:1F4D:0000's final line feed: the appended text on its own line */
        }
        for (i = 0u; i < nsuffix && suffix[i] != 0u; i++) {
            const char *r = (suffix[i] == 0x0Au || suffix[i] == 0x0Du) ? "\n" : pdos_fold_byte(suffix[i]);
            size_t n = strlen(r);
            if (suffix[i] == 0x0Au && i > 0u && suffix[i - 1u] == 0x0Du) {
                continue;                         /* "\r\n" one break (D6fSc's line rule) */
            }
            if (len + n + 1u > sizeof buf) {
                memset(out, 0, sizeof *out);
                return 0;
            }
            memcpy(buf + len, r, n);
            len += n;
        }
        buf[len] = 0u;
    }
    if (!split_box_text(buf, len, out) || out->nrows != nrows) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    return 1;
}

int pdos_r_section_text(const PdosRSrc *s, uint8_t *out, size_t cap)
{
    static uint8_t val[PDOS_R_SRC_TOKENS][3 * PDOS_R_SRC_PAR];
    const char *vals[PDOS_TOKENS];
    char nm[1 + PDOS_R_SRC_NAME];
    const uint8_t *sec = NULL;
    uint32_t sl = 0u;
    int recs;
    int k;
    if (out == NULL || cap == 0u) {
        return -1;
    }
    out[0] = 0u;
    if (s == NULL || s->state != 2u || s->file < 0) {
        return -1;
    }
    nm[0] = '*';                                  /* the DOS callers' form of a section name (pdos_assets.h) */
    memcpy(nm + 1, s->name, sizeof s->name);
    nm[sizeof nm - 1u] = '\0';
    recs = pdos_text_section(s->file, nm, &sec, &sl);
    if (recs < 0 || sec == NULL || (size_t)sl + 1u > cap) {
        return -1;
    }
    memcpy(out, sec, sl);                         /* R:1F4D:01AD's buffer: the records, each followed by one space */
    out[sl] = 0u;
    for (k = 0; k < PDOS_R_SRC_TOKENS; k++) {
        (void)pdos_fold((const uint8_t *)s->par[k], strlen(s->par[k]), val[k], sizeof val[k]);
        vals[k] = (const char *)val[k];
    }
    pdos_tokens(out, cap, vals);                  /* R:1F4D:0471: the core's values */
    return recs;
}

void pdos_r_dos_place(int16_t dx, int16_t dy, int32_t mcx, int32_t mcy, int32_t *ax, int32_t *ay)
{
    if (ax != NULL) {
        *ax = mcx + 2 * ((int32_t)dx - PDOS_R_MAP_X);
    }
    if (ay != NULL) {
        *ay = mcy + 2 * ((int32_t)dy - PDOS_R_MAP_Y);
    }
}

int pdos_r_glyph_missing(const uint8_t *text, size_t len, int font)
{
    const PdosFont *f = pdos_font(font);
    int lh = (int)pdos_font_line_height(font);
    int n = 0;
    size_t i;
    if (text == NULL) {
        return 0;
    }
    for (i = 0u; i < len && text[i] != 0u; i++) {
        uint8_t c = text[i];
        int w;
        int r;
        int ink = 0;
        if (c == 0x0Au || c == 0x0Du) {
            continue;                             /* the breaks */
        }
        if (f == NULL || pdos_font_advance(font, c) <= 0) {
            n++;                                  /* G#4: no advance (outside first..last, 80h or above) */
            continue;
        }
        if (c == (uint8_t)' ') {
            continue;
        }
        w = f->fixed != 0u ? (int)f->fixed : f->widths != NULL ? (int)f->widths[c - f->first] : 0;
        for (r = 0; r < lh && w > 0; r++) {
            uint16_t mask = (uint16_t)(w >= 16 ? 0xFFFFu : (0xFFFFu << (16 - w)) & 0xFFFFu);
            if ((pdos_font_row(font, (int)c, r) & mask) != 0u) {
                ink = 1;                          /* the glyph's own columns (the word's first w bits) */
                break;
            }
        }
        n += ink ? 0 : 1;
    }
    return n;
}
/* ---- end of extension D6fSd ---- */

/* ---- extension D7g: the science advisor's texts and the recommendation's flow (pdos_reskin.h) ---- */
/* SCIENCE_TEXTS DGROUP:2327, 2350, 2353, 2366, 2369, 236C, 2388, 2393, 239C, 23BE */
enum { SCI_ADVISOR = 0, SCI_STOP, SCI_BUILD, SCI_UNIT, SCI_IMPR, SCI_CHOICE, SCI_SCIENTISTS, SCI_WISE, SCI_PURSUE,
       SCI_ITEM, SCI_TEXTS };
#define ADV_RECORD 0x16u                   /* ADVANCE_NAMES: 22 bytes a record, the name first (R:0ADE:1A28..1A2E) */
#define IMPR_RECORD 0x1Eu                  /* IMPR_RECORDS: improvement k + 1 at 1Eh k, the name first (DGROUP:0BB8) */
#define IMPR_BUILDINGS 23u                 /* improvements 1..23 (R:0ADE:1AB6..1AF8 takes 0..23; record 0 is none) */
#define SCI_TEXT 512                       /* a folded core text's bytes */

/* n bytes of s appended at *o (out holds cap bytes with the NUL): 0 when they do not fit */
static int put_n(uint8_t *out, size_t cap, size_t *o, const uint8_t *src, size_t n)
{
    if (src == NULL || *o + n + 1u > cap) {
        return 0;
    }
    memcpy(out + *o, src, n);
    *o += n;
    out[*o] = 0u;
    return 1;
}

static int sci_put(uint8_t *out, size_t cap, size_t *o, int k)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table_str(PDOS_T_SCIENCE_TEXTS, (uint32_t)k, &len);
    return t != NULL && put_n(out, cap, o, t, len);
}

/* the length of string k up to its first line feed (all of it without one); -1 without DOS data */
static int sci_line(int k, const uint8_t **t)
{
    uint32_t len = 0u;
    uint32_t i;
    *t = pdos_table_str(PDOS_T_SCIENCE_TEXTS, (uint32_t)k, &len);
    if (*t == NULL) {
        return -1;
    }
    for (i = 0u; i < len && (*t)[i] != 0x0Au; i++) {
    }
    return (int)i;
}

static uint8_t lower(uint8_t c)
{
    return (uint8_t)(c >= (uint8_t)'A' && c <= (uint8_t)'Z' ? c + 32u : c);
}

/* 1 when a[0..n) equals b[0..n), ASCII case ignored when `nocase` */
static int same(const uint8_t *a, const uint8_t *b, size_t n, int nocase)
{
    size_t i;
    for (i = 0u; i < n; i++) {
        if (nocase ? lower(a[i]) != lower(b[i]) : a[i] != b[i]) {
            return 0;
        }
    }
    return 1;
}

/* 1 when t[0..n) holds w[0..wn) */
static int holds(const uint8_t *t, size_t n, const uint8_t *w, size_t wn)
{
    size_t i;
    for (i = 0u; wn > 0u && i + wn <= n; i++) {
        if (same(t + i, w, wn, 0)) {
            return 1;
        }
    }
    return 0;
}

/* in[0..n) folded into out (pdos_fold) with its '
' and '
' kept, which pdos_fold makes '?' (the stray glyph of the
 * user's report of 2026-10-17 15:46 was the core's '
'): the bytes written before the NUL */
static size_t fold_breaks(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    size_t i;
    size_t w = 0u;
    if (cap == 0u) {
        return 0u;
    }
    for (i = 0u; i < n; i++) {
        if (in[i] == 0x0Du || in[i] == 0x0Au) {
            if (w + 2u > cap) {
                break;
            }
            out[w++] = in[i];
        } else {
            size_t f = pdos_fold(in + i, 1u, out + w, cap - w);
            if (f == 0u) {
                break;
            }
            w += f;
        }
    }
    out[w] = 0u;
    return w;
}

/* the text cut after its last line feed (R:1D05:0475 counts a line at each line feed, 0569, and draws those) */
static size_t cut_last(uint8_t *t, size_t n)
{
    while (n > 0u && t[n - 1u] != 0x0Au) {
        n--;
    }
    t[n] = 0u;
    return n;
}

const uint8_t *pdos_r_dos_advance(const uint8_t *name, size_t n, size_t *dn)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table(PDOS_T_ADVANCE_NAMES, &len);
    const uint8_t *best = NULL;
    size_t bn = 0u;
    uint32_t r;
    if (t == NULL || name == NULL || n == 0u) {
        return NULL;
    }
    for (r = 0u; (r + 1u) * ADV_RECORD <= len; r++) {
        const uint8_t *d = t + r * ADV_RECORD;
        size_t k = 0u;
        while (k < ADV_RECORD && d[k] != 0u) {
            k++;
        }
        if (k == 0u) {
            continue;
        }
        if (k == n && same(d, name, n, 0)) {
            *dn = k;
            return d;                               /* the same name */
        }
        if (k + 1u < n && name[n - k - 1u] == (uint8_t)' ' && same(d, name + n - k, k, 0) && k > bn) {
            best = d;                               /* "The Monarchy" -> "Monarchy" */
            bn = k;
        }
    }
    *dn = bn;
    return best;
}

/* the core's name folded (n bytes of s) and put as its DOS advance's name, else as it is */
static int put_advance(uint8_t *out, size_t cap, size_t *o, const uint8_t *s, size_t n)
{
    size_t dn = 0u;
    const uint8_t *d = pdos_r_dos_advance(s, n, &dn);
    return d != NULL ? put_n(out, cap, o, d, dn) : put_n(out, cap, o, s, n);
}

/* 1 when the folded name is an improvement's (IMPR_RECORDS' buildings 1..23): its separator is DGROUP:2369's */
static int is_building(const uint8_t *s, size_t n)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table(PDOS_T_IMPR_RECORDS, &len);
    uint32_t r;
    for (r = 0u; t != NULL && r < IMPR_BUILDINGS && (r + 1u) * IMPR_RECORD <= len; r++) {
        const uint8_t *d = t + r * IMPR_RECORD;
        size_t k = 0u;
        while (k < IMPR_RECORD && d[k] != 0u) {
            k++;
        }
        if (k == n && same(d, s, n, 0)) {
            return 1;
        }
    }
    return 0;
}

/* extension D7g2: the sale question (pdos_reskin.h) */
static int sale_put(uint8_t *buf, size_t cap, size_t *o, const uint8_t *t, size_t n)
{
    if (t == NULL || n == 0u || *o + n + 1u > cap) {
        return 0;
    }
    memcpy(buf + *o, t, n);
    *o += n;
    buf[*o] = 0u;
    return 1;
}

int pdos_r_sale_text(const char *title, size_t tn, const char *const *core_row, int nrows, PdosRPair *out)
{
    static uint8_t buf[PDOS_R_PAIR_HDR];
    uint8_t name[PDOS_R_LINE];
    const char *e;
    const char *sp;
    const char *f = NULL;
    const char *p;
    size_t nn = 0u;
    size_t fn;
    size_t o = 0u;
    int k;
    if (out != NULL) {
        memset(out, 0, sizeof *out);
    }
    if (out == NULL || title == NULL || core_row == NULL || nrows != 2) {
        return 0;
    }
    e = title + tn;
    sp = title;
    for (k = 0; k < 6; k++) {                     /* DSTR 0520h's six words before the name */
        p = (const char *)memchr(sp, ' ', (size_t)(e - sp));
        if (p == NULL) {
            return 0;
        }
        sp = p + 1;
    }
    for (p = sp; p + 5 <= e; p++) {
        if (memcmp(p, " for ", 5u) == 0) {
            f = p;                                /* DSTR 053Ah: the last one, the name's spaces before it */
        }
    }
    if (f == NULL || f == sp) {
        return 0;
    }
    p = f + 5;
    while (p + nn < e && p[nn] >= '0' && p[nn] <= '9') {
        nn++;
    }
    if (nn == 0u || p + nn >= e || p[nn] != '$') {
        return 0;
    }
    fn = pdos_fold((const uint8_t *)sp, (size_t)(f - sp), name, sizeof name);
    for (k = 0; k < 3; k++) {                     /* R:0D12:57A5, 57CC, 580A with the name and the price between */
        uint32_t len = 0u;
        const uint8_t *t = pdos_table_str(PDOS_T_SALE_TEXTS, (uint32_t)k, &len);
        if (!sale_put(buf, sizeof buf, &o, t, len) ||
            (k == 0 && !sale_put(buf, sizeof buf, &o, name, fn)) ||
            (k == 1 && !sale_put(buf, sizeof buf, &o, (const uint8_t *)p, nn))) {
            memset(out, 0, sizeof *out);
            return 0;
        }
    }
    if (!split_box_text(buf, o, out) || out->nrows != nrows) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    return 1;
}

int pdos_r_science_text(const char *title, size_t tn, const char *const *core_row, int nrows, PdosRPair *out)
{
    static uint8_t ft[SCI_TEXT];
    size_t fn;
    size_t o = 0u;
    const uint8_t *w = NULL;
    int word = -1;
    int k;
    if (out == NULL || title == NULL || core_row == NULL || nrows <= 0 || nrows > PDOS_R_ROWS) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    fn = pdos_fold((const uint8_t *)title, tn, ft, sizeof ft);
    for (k = SCI_SCIENTISTS; k <= SCI_WISE && word < 0; k++) {
        int wn = sci_line(k, &w);
        if (wn > 0 && holds(ft, fn, w, (size_t)wn)) {
            word = k;                               /* R:0ADE:1B4D..1B68: "scientists" or "wise men" */
        }
    }
    if (word < 0 || !sci_put(out->hdr, sizeof out->hdr, &o, SCI_CHOICE) ||
        !sci_put(out->hdr, sizeof out->hdr, &o, word) || !sci_put(out->hdr, sizeof out->hdr, &o, SCI_PURSUE)) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    out->nhdr = (uint32_t)cut_last(out->hdr, o);   /* the trailing " " starts the first item (R:0ADE:1B75) */
    for (k = 0; k < nrows; k++) {
        uint8_t fr[PDOS_R_LINE];
        size_t rn = pdos_fold((const uint8_t *)(core_row[k] != NULL ? core_row[k] : ""),
                              core_row[k] != NULL ? strlen(core_row[k]) : 0u, fr, sizeof fr);
        size_t ro = 0u;
        if (rn == 0u || !put_advance(out->row[k], PDOS_R_LINE, &ro, fr, rn)) {
            memset(out, 0, sizeof *out);
            return 0;
        }
    }
    out->nrows = nrows;
    return 1;
}

int pdos_r_advice_text(const char *text, size_t n, PdosRPair *out, int *nnames)
{
    static uint8_t ft[SCI_TEXT];
    uint8_t pre[64];
    const uint8_t *t = NULL;
    const uint8_t *b1 = NULL;
    const uint8_t *s1 = NULL;
    size_t fn;
    size_t pn = 0u;
    size_t a;
    size_t e;
    size_t o = 0u;
    size_t xa;
    size_t xe;
    uint32_t len = 0u;
    uint32_t i;
    int bn;
    int sn;
    int names = 0;
    int building = 0;
    if (out == NULL || text == NULL || nnames == NULL) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    *nnames = 0;
    fn = fold_breaks((const uint8_t *)text, n, ft, sizeof ft);
    /* the core's opening: DGROUP:2327's lines after the first ("Science Advisor:"), joined by spaces */
    t = pdos_table_str(PDOS_T_SCIENCE_TEXTS, SCI_ADVISOR, &len);
    for (i = 0u; t != NULL && i < len && t[i] != 0x0Au; i++) {
    }
    if (t == NULL || i >= len || len - i - 1u >= sizeof pre) {
        return 0;
    }
    for (i++; i < len; i++) {
        pre[pn++] = t[i] == 0x0Au ? (uint8_t)' ' : t[i];
    }
    bn = sci_line(SCI_BUILD, &b1);                  /* "So we can build:" */
    sn = sci_line(SCI_STOP, &s1);                   /* "." */
    if (bn <= 0 || sn <= 0 || fn < pn || !same(ft, pre, pn, 0)) {
        return 0;
    }
    for (e = pn; e < fn && ft[e] != 0x0Du; e++) {
    }
    xa = pn;                                         /* the advance: up to " so we can build:" or "." */
    if (e < fn) {
        if (e < pn + (size_t)bn + 2u || ft[e - (size_t)bn - 1u] != (uint8_t)' ' ||
            !same(ft + e - (size_t)bn, b1, (size_t)bn, 1)) {
            return 0;
        }
        xe = e - (size_t)bn - 1u;
    } else {
        if (e < pn + (size_t)sn + 1u || !same(ft + e - (size_t)sn, s1, (size_t)sn, 0)) {
            return 0;
        }
        xe = e - (size_t)sn;
    }
    if (!sci_put(out->hdr, sizeof out->hdr, &o, SCI_ADVISOR) ||
        !put_advance(out->hdr, sizeof out->hdr, &o, ft + xa, xe - xa) ||
        !sci_put(out->hdr, sizeof out->hdr, &o, SCI_STOP)) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    a = e;
    while (a < fn) {                                 /* each "\r   - " + name (CompleteResearch's 36A9, 36B0) */
        size_t b;
        a++;
        if (a < fn && ft[a] == 0x0Au) {
            a++;
        }
        for (b = a; b < fn && ft[b] != 0x0Du; b++) {
        }
        e = b;
        while (a < e && ft[a] == (uint8_t)' ') {
            a++;
        }
        if (a < e && ft[a] == (uint8_t)'-') {
            a++;
        }
        while (a < e && ft[a] == (uint8_t)' ') {
            a++;
        }
        while (e > a && ft[e - 1u] == (uint8_t)' ') {
            e--;
        }
        if (e == a) {
            memset(out, 0, sizeof *out);
            return 0;
        }
        building |= is_building(ft + a, e - a);     /* the units first, then the improvements (R:0ADE:1A72..1AF8) */
        if ((names == 0 && !sci_put(out->hdr, sizeof out->hdr, &o, SCI_BUILD)) ||
            !put_n(out->hdr, sizeof out->hdr, &o, ft + a, e - a) ||
            !sci_put(out->hdr, sizeof out->hdr, &o, building ? SCI_IMPR : SCI_UNIT)) {
            memset(out, 0, sizeof *out);
            return 0;
        }
        names++;
        a = b;
    }
    out->nhdr = (uint32_t)cut_last(out->hdr, o);   /* the last "\n-" leaves a "-" that DOS does not draw */
    *nnames = names;
    return out->nhdr > 0u;
}

void pdos_r_advice_reset(PdosRAdvice *a)
{
    memset(a, 0, sizeof *a);
}

void pdos_r_advice_shown(PdosRAdvice *a, uint16_t dlg)
{
    a->state = PDOS_R_ADV_SHOWN;
    a->armed = 0u;
    a->dlg = dlg;
    a->shown++;
}

int pdos_r_advice_post(PdosRAdvice *a, int visible, int ready, uint16_t mz_dlg, HostEvent *out, int max)
{
    if (a->state != PDOS_R_ADV_SHOWN || !visible || !ready || mz_dlg == 0u || mz_dlg != a->dlg || out == NULL ||
        max < 2) {
        return 0;
    }
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;                   /* Return, as a Windows player dismisses dialog 136 (its OK) */
    out[0].vk = 0x0Du;
    out[0].scan = 0x1Cu;
    out[0].ch = 0x800Du;
    out[1].type = HOST_EV_KEYUP;
    out[1].vk = 0x0Du;
    out[1].scan = 0x1Cu;
    a->state = PDOS_R_ADV_POSTED;
    a->posted++;
    return 2;
}

int pdos_r_advice_closed(PdosRAdvice *a, uint16_t hwnd, int visible)
{
    if (hwnd == 0u || hwnd != a->dlg || (a->state != PDOS_R_ADV_SHOWN && a->state != PDOS_R_ADV_POSTED)) {
        return 0;
    }
    a->dlg = 0u;
    if (a->state == PDOS_R_ADV_POSTED || visible) {
        a->state = PDOS_R_ADV_HELD;                  /* DOS's picture stays under the research choice */
        a->armed = 0u;
        a->held++;
        return 1;
    }
    a->state = PDOS_R_ADV_IDLE;                      /* the Windows player's own dismissal: nothing held */
    return 0;
}

int pdos_r_advice_std_exit(PdosRAdvice *a)
{
    if (a->state != PDOS_R_ADV_HELD) {
        return 0;
    }
    if (!a->armed) {
        a->armed = 1u;                               /* the recommendation's own ShowTextDialog returned */
        return 0;
    }
    a->state = PDOS_R_ADV_IDLE;                      /* the next one (the research choice) returned: both end */
    a->armed = 0u;
    a->ended++;
    return 1;
}
/* ---- end of extension D7g ---- */

#if CIV_OBSERVER
void pdos_r_spec_msgbox(PdosRSpec *s, const W16qMsgBox *mb, const W16Rect *btn_rect, int16_t x, int16_t y)
{
    static uint8_t flow[W16Q_MB_LINES * (W16Q_MB_LINE_LEN + 1) + 1];
    size_t m = 0u;
    int i;
    int def = -1;
    pdos_r_spec_init(s, mb->hwnd, PDOS_RK_MSGBOX, x, y);
    /* extension D6fSc: the lines re-flowed into the core's text form ('\r' a kept break) for the line rule */
    for (i = 0; i < mb->nlines && i < W16Q_MB_LINES; i++) {
        size_t n = 0u;
        while (n < (size_t)W16Q_MB_LINE_LEN && mb->line[i][n] != '\0') {
            n++;
        }
        if (i > 0) {
            int keep = n == 0u || mb->line[i][0] == ' ' || mb->line[i - 1][0] == '\0';
            flow[m++] = keep ? 0x0Du : (uint8_t)' ';
        }
        memcpy(flow + m, mb->line[i], n);
        m += n;
    }
    flow[m] = 0u;
    if (m > 0u) {
        (void)pdos_r_spec_dos_lines(s, flow, m, 1);
    }
    for (i = 0; i < mb->nbtn && i < 3; i++) {
        if (mb->btn[i].id == MB_IDCANCEL) {
            continue;                         /* the user's rule of 2026-10-16: no Cancel row (Escape is the core's) */
        }
        if (i == mb->def) {
            def = s->nrows;
        }
        (void)pdos_r_spec_row(s, (const uint8_t *)mb->btn[i].label, strlen(mb->btn[i].label), 1, mb->btn[i].hwnd,
                              btn_rect != NULL ? &btn_rect[i] : NULL, -1, 0);
    }
    s->sel = (int8_t)(def >= 0 && def < s->nrows ? def : -1);
}
#endif

/* ---- the elements ------------------------------------------------------------------------------------- */
static RBox *find(uint16_t id)
{
    int i;
    for (i = 0; i < PDOS_R_BOXES; i++) {
        if (g_box[i].used && g_box[i].spec.id == id) {
            return &g_box[i];
        }
    }
    return NULL;
}

/* 11.3: v inside [0, limit - size], y keeping its parity (the framed or frameless form) */
static int16_t clamp_axis(int16_t v, int32_t size, int32_t limit, int keep_parity)
{
    int32_t c = v;
    if (c > limit - size) {
        c = limit - size;
    }
    if (c < 0) {
        c = 0;
    }
    if (keep_parity && ((c ^ (int32_t)v) & 1) != 0) {
        c += c > 0 ? -1 : 1;
    }
    return (int16_t)c;
}

/* OPT-GFX-PC98-05: the box's size in DOS pixels (its surface has k 2 on the PC-98 driver: the PC-98's menu routine at
 * its resolution) */
static int32_t bw(const RBox *b)
{
    return (int32_t)b->s.w / pdos_surf_unit(&b->s);
}

static int32_t bh(const RBox *b)
{
    return (int32_t)b->s.h / pdos_surf_unit(&b->s);
}

/* the port that draws on the element's surface in canvas coordinates */
static void elem_port(PdosPort *p, RBox *b)
{
    int32_t k = pdos_surf_unit(&b->s);
    pdos_port_init(p, &b->s, (int)k);
    p->ox = (int16_t)(-k * b->ex);                  /* OPT-GFX-PC98-05: the origin counts the surface's pixels */
    p->oy = (int16_t)(-k * b->ey);
    p->maxx = PDOS_N_W - 1;
    p->maxy = PDOS_N_H - 1;
    p->font = b->spec.font;
}

static void drop(RBox *b)
{
    pdos_compose_elem_remove(b->spec.id, b->canvas == PDOS_CV_A ? PDOS_CV_A : PDOS_CV_N);
    pdos_surf_free(&b->s);
    memset(b, 0, sizeof *b);
    fl_note(b);                                   /* MODERN-44 */
}

void pdos_r_place_xy(const PdosRPlace *pl, int32_t w2, int32_t h2, int32_t *ax, int32_t *ay)
{
    int32_t x = pl->x;
    int32_t y = pl->y;
    if (pl->centre) {
        x = pl->cx - w2 / 2;                      /* extension D7g2: the box's centre at its window's */
        y = pl->cy - h2 / 2;
    } else if (pl->bottom) {
        y = pl->y - h2;                           /* extension D7g3: the box's bottom side at y */
    }
    if (x > pl->cw - w2) {
        x = pl->cw - w2;                          /* 11.3: inside the canvas, moved left or up */
    }
    if (y > pl->ch - h2) {
        y = pl->ch - h2;
    }
    *ax = x < 0 ? 0 : x;
    *ay = y < 0 ? 0 : y;
}

/* extension D6f: the A element of b at its place (11.3: the anchor clamped inside the canvas, moved left or up;
 * scale 2; the windows above excluded, 6.2): 0, or -1 with the element dropped */
static int elem_put_a(RBox *b)
{
    PdosElem e;
    int i;
    int32_t w2 = 2 * bw(b);
    int32_t h2 = 2 * bh(b);
    pdos_r_place_xy(&b->pl, w2, h2, &b->ax, &b->ay);   /* extension D7g2: centred on its window, clamped */
    memset(&e, 0, sizeof e);
    e.id = b->spec.id;
    e.canvas = PDOS_CV_A;
    e.s = &b->s;
    e.x = b->ax;
    e.y = b->ay;
    e.k = 2u;
    e.opaque = (uint8_t)(pdos_surf_unit(&b->s) == 1);   /* OPT-GFX-PC98-05: 0 is nothing drawn (colours 16..31) */
    e.visible = 1u;
    e.nexcl = b->pl.nexcl < PDOS_EXCL_MAX ? b->pl.nexcl : PDOS_EXCL_MAX;
    for (i = 0; i < e.nexcl; i++) {
        e.excl[i] = b->pl.excl[i];
    }
    if (pdos_compose_elem_set(&e) != 0) {
        drop(b);
        return -1;
    }
    return 0;
}

/* extension D6fS-a: Choices D6f-2 (a drop-down at least its popup's size with the shadow) and D6f-6 (an A box at
 * least its Windows window's size) reversed: every box is as large as its content, as DOS draws it (the user's
 * revision item 6); the Windows popup or window is hidden by the covers (pdos_reskin.h) */

/* OPT-GFX-PC98-05: pdos_compose_n_read for a surface of k 2: the composed canvas at the PC-98's resolution
 * (pdos_compose_n_read2), the page's colours c as PDOS_P98_MAP_DAC + c when the DAC holds the same 16 colours there
 * (the play palette; the leader screen's), so a bar's recolour finds them; on a canvas of k 1 its DOS pixels as 2 x 2
 * blocks */
static void n_read2(RBox *b, PresentRect r)
{
    static uint8_t rd[PDOS_N_W * PDOS_N_H];
    const PdosDac *d = &pdos_mn()->dac;
    int32_t w = r.r - r.l;
    int32_t h = r.b - r.t;
    int32_t x;
    int32_t y;
    if (w <= 0 || h <= 0 || w > PDOS_N_W || h > PDOS_N_H || b->s.w < 2 * w || b->s.h < 2 * h) {
        return;
    }
    if (pdos_compose_n_scale() == 2) {
        pdos_compose_n_read2(r, b->spec.id, b->s.px, b->s.stride);
        if (memcmp(d->v[0], d->v[PDOS_P98_MAP_DAC], 48u) == 0) {
            for (y = 0; y < 2 * h; y++) {
                uint8_t *row = b->s.px + (size_t)y * (size_t)b->s.stride;
                for (x = 0; x < 2 * w; x++) {
                    row[x] = (uint8_t)(row[x] < 16u ? row[x] + PDOS_P98_MAP_DAC : row[x]);
                }
            }
        }
        return;
    }
    for (y = 0; y < h; y++) {
        memcpy(rd + (size_t)y * (size_t)w, b->s.px + (size_t)(2 * y) * (size_t)b->s.stride, (size_t)w);
    }
    pdos_compose_n_read(r, b->spec.id, rd, w);
    for (y = 0; y < 2 * h; y++) {
        uint8_t *row = b->s.px + (size_t)y * (size_t)b->s.stride;
        for (x = 0; x < 2 * w; x++) {
            row[x] = rd[(size_t)(y / 2) * (size_t)w + (size_t)(x / 2)];
        }
    }
}

/* the box drawn from b->spec (6.1, 11.2): 0, or -1 with the element dropped */
static int draw(RBox *b, int fresh)
{
    const uint8_t *lines[PDOS_R_LINES];
    int on_a = b->canvas == PDOS_CV_A;          /* extension D6f: the A canvas (11.3) */
    PdosMach *mn = on_a ? pdos_ma() : pdos_mn();
    PdosMach view;
    PdosMenuBox lay;
    PdosPort p;
    PdosElem e;
    PresentRect r;
    int n = nlines(&b->spec);
    int i;
    int32_t w, h;
    int16_t xl, xt, xr, xb;                       /* extension D7g: the drawing's extent (a header's frame) */
    int16_t dl, dt;
    int16_t fixd = 0;                             /* extension D7g3: the right side moved out by (fix_w) */
    int32_t kk = pdos_mn()->p98 != 0u ? 2 : 1;    /* OPT-GFX-PC98-05: the PC-98 driver: the PC-98's routine */
    PdosSurf ks;
    if (n <= 0) {
        drop(b);
        return -1;
    }
    for (i = 0; i < n; i++) {
        lines[i] = b->spec.line[i];
    }
    /* the size: the model at a place inside the canvas with y's parity (nothing is drawn); on the A canvas at the
       surface's (0, 0): framed (D6f) */
    pdos_port_init(&p, &mn->page[0], 1);
    if (kk == 2) {
        memset(&ks, 0, sizeof ks);                /* OPT-GFX-PC98-05: a port of k 2 for the measures, nothing drawn */
        ks.k = 2u;
        pdos_port_init(&p, &ks, 2);
    }
    p.font = b->spec.font;
    memset(&lay, 0, sizeof lay);
    lay.p98 = (uint8_t)(kk != 2                                            ? 0
                        : b->spec.at_place && pdos_leader_words98() != 0 ? pdos_leader_words98()
                        : b->spec.at_place && pdos_news_words98() != 0   ? pdos_news_words98()
                        : pdos_space_words98() != 0                      ? pdos_space_words98()
                                                                         : (int)PDOS_P98W_PLAY);
    lay.disabled = b->spec.disabled;
    lay.marks = b->spec.marks;
    lay.h8 = b->spec.h8;                          /* extension D7k */
    lay.help = b->spec.help;                      /* extension D7f */
    lay.header = b->spec.header;                  /* extension D7g */
    (void)pdos_menubox_layout(&lay, mn, &p, lines, n, on_a ? 0 : clamp_axis(b->spec.x, 1, PDOS_N_W, 0),
                              (int16_t)(on_a ? 0 : b->spec.at_place ? b->spec.y : (b->spec.y & 1)));
    /* the outline's right column is right + 2 (R:1D05:09FD); extension D7g: a header's frame reaches 42 left of
       and 8 above (x, y) and at least 61 rows down (pdos_menubox_extent), so the box lies at (dl, dt) inside */
    pdos_menubox_extent(&lay, &xl, &xt, &xr, &xb);
    if (on_a && b->spec.fix_w > 0) {
        /* extension D7g3: the box fix_w wide: each line wrapped by R:1F4D:0088's rule (wrap_piece) at the width the
           frame leaves (the extent's width less the widest line's), then the right side moved out to fix_w */
        static uint8_t fl[PDOS_R_LINES][PDOS_R_LINE];
        int32_t lim = (int32_t)b->spec.fix_w - ((int32_t)xr - xl - lay.w);
        int nf = 0;
        if (lim >= 8) {
            for (i = 0; i < n && nf < PDOS_R_LINES; i++) {
                nf += wrap_piece(lines[i], strlen((const char *)lines[i]), (int)b->spec.font, lim, fl + nf,
                                 PDOS_R_LINES - nf);
            }
            for (i = 0; i < nf; i++) {
                lines[i] = fl[i];
            }
            n = nf > 0 ? nf : n;
            (void)pdos_menubox_layout(&lay, mn, &p, lines, n, 0, 0);
            pdos_menubox_extent(&lay, &xl, &xt, &xr, &xb);
        }
        fixd = (int16_t)(b->spec.fix_w - (xr - xl));
        if (fixd > 0) {
            lay.right = (int16_t)(lay.right + fixd);
            lay.right98 = (int16_t)(lay.right98 + 2 * fixd);   /* OPT-GFX-PC98-05 */
            pdos_menubox_extent(&lay, &xl, &xt, &xr, &xb);
        } else {
            fixd = 0;
        }
    }
    dl = (int16_t)(lay.x - xl);
    dt = (int16_t)(lay.y - xt);
    w = (int32_t)xr - xl;
    h = (int32_t)xb - xt;
    if (!fresh && b->s.px != NULL && (b->s.w != kk * w || b->s.h != kk * h)) {
        PresentRect old;
        old.l = 0;
        old.t = 0;
        old.r = b->s.w;
        old.b = b->s.h;
        pdos_compose_elem_damage(b->spec.id, on_a ? PDOS_CV_A : PDOS_CV_N, old);
        pdos_surf_resize(&b->s, kk * w, kk * h);
    } else if (b->s.px == NULL) {
        pdos_surf_init(&b->s, kk * w, kk * h, 0);
    }
    if (b->s.px == NULL) {
        pdos_diag_note(PDOS_DIAG_NO_MEMORY);
        drop(b);
        return -1;
    }
    /* OPT-GFX-EGA-06: DOS's code draws it: the program's driver's rules; OPT-GFX-PC98-05: on the PC-98 driver a surface
       of k 2 drawn plainly in BASE.PIC's colours (PDOS_P98_MAP_DAC + c) */
    b->s.k = (uint8_t)kk;
    b->s.drv = (uint8_t)(kk == 1);
    memset(b->s.px, 0, (size_t)b->s.stride * (size_t)b->s.h);
    if (on_a) {
        b->ex = 0;                                /* laid out at the surface's (0, 0); placed by elem_put_a */
        b->ey = 0;
    } else {
        b->ex = clamp_axis((int16_t)(b->spec.x - dl), w, PDOS_N_W, 0);   /* extension D7g: the extent's left */
        b->ey = b->spec.at_place ? (int16_t)(b->spec.y - dt)                /* extension D7k */
                                 : clamp_axis((int16_t)(b->spec.y - dt), h, PDOS_N_H, 1);
        /* B2: the composed canvas under the element first, so a frameless box reads and keeps what it shows */
        r.l = b->ex;
        r.t = b->ey;
        r.r = b->ex + w;
        r.b = b->ey + h;
        if (kk == 2) {
            n_read2(b, r);                        /* OPT-GFX-PC98-05 */
        } else {
            pdos_compose_n_read(r, b->spec.id, b->s.px, b->s.stride);
        }
    }
    pdos_surf_dirty(&b->s, 0, 0, b->s.w, b->s.h);
    /* the model on a view of the machine whose screen is the element's surface: the bar colours of a frameless
     * box (G#14 at (x, y)) and every drawing land there; the art pages are read in place.  D6f: the A machine's
     * view with DGROUP:2F98 = 1 (R:01A8:0815: set on New Game and Load before any play state) */
    memcpy(&view, mn, sizeof view);
    if (on_a) {
        view.box_texture = 1u;
    }
    elem_port(&view.port[0], b);
    view.cur = &view.port[0];
    p = view.port[0];
    b->box.h8 = b->spec.h8;                       /* extension D7k: the leader audience's 8-pixel lines */
    b->box.disabled = b->spec.disabled;
    b->box.marks = b->spec.marks;
    b->box.help = b->spec.help;                   /* extension D7f */
    b->box.header = b->spec.header;               /* extension D7g */
    b->box.p98 = lay.p98;                         /* OPT-GFX-PC98-05 */
    b->box.p98_modern = (uint8_t)(kk == 2 && b->spec.header > PDOS_MENUBOX_HEADER(2) && pdos_report_modern());
    if (b->spec.header > PDOS_MENUBOX_HEADER(2)) {
        view.port[2].s = &pdos_ma()->page[2];     /* the government's portraits are the A machine's (D7a) */
    }
    (void)pdos_menubox_layout(&b->box, &view, &p, lines, n, (int16_t)(b->ex + dl), (int16_t)(b->ey + dt));
    b->box.right = (int16_t)(b->box.right + fixd);   /* extension D7g3 */
    b->box.right98 = (int16_t)(b->box.right98 + 2 * fixd);   /* OPT-GFX-PC98-05 */
    pdos_menubox_draw(&view, &p, &b->box, lines);
    if (b->spec.sel >= 0 && b->spec.sel < b->box.nitems) {
        pdos_menubox_select(&p, &b->box, b->spec.sel);
    }
    if (on_a) {
        b->frameless = 0u;
        fl_note(b);                               /* MODERN-44 */
        return elem_put_a(b);
    }
    b->frameless = (uint8_t)!b->box.framed;
    fl_note(b);                                   /* MODERN-44 */
    b->p0_gen = mn->page[0].gen;
    memset(&e, 0, sizeof e);
    e.id = b->spec.id;
    e.canvas = PDOS_CV_N;
    e.s = &b->s;
    e.x = b->ex;
    e.y = b->ey;
    e.k = 1u;
    e.opaque = (uint8_t)(pdos_surf_unit(&b->s) == 1);   /* OPT-GFX-PC98-05: the PC-98 box's own size shows */
    e.visible = 1u;
    if (pdos_compose_elem_set(&e) != 0) {
        drop(b);
        return -1;
    }
    return 0;
}

int pdos_r_set(const PdosRSpec *s)
{
    return pdos_r_set_at(s, NULL);
}

/* extension D6f: an existing element's canvas changes (the element removed from the old canvas, drawn fresh on the
 * new one), or its A place moves (the element set again) */
static int place(RBox *b, const PdosRPlace *pl)
{
    if (pl == NULL) {
        if (b->canvas != PDOS_CV_A) {
            return 0;
        }
        pdos_compose_elem_remove(b->spec.id, PDOS_CV_A);
        b->canvas = PDOS_CV_N;
        memset(&b->pl, 0, sizeof b->pl);
        return draw(b, 1);
    }
    if (b->canvas != PDOS_CV_A) {
        pdos_compose_elem_remove(b->spec.id, PDOS_CV_N);
        b->canvas = PDOS_CV_A;
        memcpy(&b->pl, pl, sizeof b->pl);
        return draw(b, 1);
    }
    if (memcmp(&b->pl, pl, sizeof b->pl) != 0) {
        memcpy(&b->pl, pl, sizeof b->pl);         /* extension D6fS-a: the size is the content's (no D6f-6) */
        return elem_put_a(b);
    }
    return 0;
}

int pdos_r_set_at(const PdosRSpec *s, const PdosRPlace *pl)
{
    RBox *b = find(s->id);
    int i;
    if (s->id == 0u) {
        return -1;
    }
    if (b != NULL) {
        PdosRSpec t;
        memcpy(&t, s, sizeof t);
        t.sel = b->spec.sel;
        if (memcmp(&t, &b->spec, sizeof t) == 0 && !(b->frameless && b->p0_gen != pdos_mn()->page[0].gen)) {
            (void)pdos_r_select(s->id, s->sel);    /* the highlight alone: R:1D05:0238's recolouring */
            return pl != NULL ? place(b, pl) : 0;
        }
        memcpy(&b->spec, s, sizeof b->spec);
        if (pl != NULL && (b->canvas != PDOS_CV_A || memcmp(&b->pl, pl, sizeof b->pl) != 0)) {
            if (b->canvas != PDOS_CV_A) {
                pdos_compose_elem_remove(b->spec.id, PDOS_CV_N);
            }
            b->canvas = PDOS_CV_A;
            memcpy(&b->pl, pl, sizeof b->pl);
        }
        return draw(b, 0);
    }
    for (i = 0; i < PDOS_R_BOXES && g_box[i].used; i++) {
    }
    if (i == PDOS_R_BOXES) {
        pdos_diag_note(PDOS_DIAG_ELEM_FULL);
        return -1;
    }
    b = &g_box[i];
    memset(b, 0, sizeof *b);
    b->used = 1u;
    fl_note(b);                                   /* MODERN-44: not frameless before its drawing */
    b->z = ++g_z;
    b->canvas = PDOS_CV_N;
    if (pl != NULL) {
        b->canvas = PDOS_CV_A;
        memcpy(&b->pl, pl, sizeof b->pl);
    }
    memcpy(&b->spec, s, sizeof b->spec);
    return draw(b, 1);
}

int pdos_r_place(uint16_t id, const PdosRPlace *pl)
{
    RBox *b = find(id);
    return b != NULL ? place(b, pl) : -1;
}

int pdos_r_canvas(uint16_t id)
{
    RBox *b = find(id);
    return b != NULL ? (b->canvas == PDOS_CV_A ? PDOS_CV_A : PDOS_CV_N) : 0;
}

int pdos_r_select(uint16_t id, int row)
{
    RBox *b = find(id);
    PdosPort p;
    if (b == NULL) {
        return 0;
    }
    if (row < -1 || row >= b->box.nitems) {
        row = -1;
    }
    if (row != b->box.sel) {
        elem_port(&p, b);
        pdos_menubox_select(&p, &b->box, row);
    }
    b->spec.sel = (int8_t)row;
    return 1;
}

void pdos_r_remove(uint16_t id)
{
    RBox *b = find(id);
    if (b != NULL) {
        drop(b);
    }
}

int pdos_r_count(void)
{
    int i;
    int n = 0;
    for (i = 0; i < PDOS_R_BOXES; i++) {
        n += g_box[i].used;
    }
    return n;
}

const PdosMenuBox *pdos_r_box(uint16_t id)
{
    RBox *b = find(id);
    return b != NULL ? &b->box : NULL;
}

const PdosRSpec *pdos_r_spec(uint16_t id)
{
    RBox *b = find(id);
    return b != NULL ? &b->spec : NULL;
}

const PdosSurf *pdos_r_surface(uint16_t id, int32_t *x, int32_t *y)
{
    RBox *b = find(id);
    if (b == NULL) {
        return NULL;
    }
    if (x != NULL) {
        *x = b->canvas == PDOS_CV_A ? b->ax : b->ex;     /* extension D6f: the A element's canvas position */
    }
    if (y != NULL) {
        *y = b->canvas == PDOS_CV_A ? b->ay : b->ey;
    }
    return &b->s;
}

/* the elements from the topmost down: their slots in order[], the count */
static int z_order(int order[PDOS_R_BOXES])
{
    int n = 0;
    int i;
    int j;
    for (i = 0; i < PDOS_R_BOXES; i++) {
        if (g_box[i].used) {
            order[n++] = i;
        }
    }
    for (i = 1; i < n; i++) {
        for (j = i; j > 0 && g_box[order[j]].z > g_box[order[j - 1]].z; j--) {
            int t = order[j];
            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    }
    return n;
}

uint16_t pdos_r_top(int *kind)
{
    int order[PDOS_R_BOXES];
    int n = z_order(order);
    if (kind != NULL) {
        *kind = n > 0 ? g_box[order[0]].spec.kind : 0;
    }
    return n > 0 ? g_box[order[0]].spec.id : 0u;
}

/* extension D6f */
static int canvas_of(const RBox *b)
{
    return b->canvas == PDOS_CV_A ? PDOS_CV_A : PDOS_CV_N;
}

uint16_t pdos_r_top_on(int canvas, int *kind)
{
    int order[PDOS_R_BOXES];
    int n = z_order(order);
    int i;
    for (i = 0; i < n; i++) {
        if (canvas_of(&g_box[order[i]]) == canvas) {
            if (kind != NULL) {
                *kind = g_box[order[i]].spec.kind;
            }
            return g_box[order[i]].spec.id;
        }
    }
    if (kind != NULL) {
        *kind = 0;
    }
    return 0u;
}

int pdos_r_hit(int frame_kind, int32_t x, int32_t y, PdosRHit *out)
{
    int order[PDOS_R_BOXES];
    int n;
    int i;
    memset(out, 0, sizeof *out);
    out->row = -1;
    out->item = -1;
    if (frame_kind != PDOS_FRAME_N && frame_kind != PDOS_FRAME_A) {
        return 0;
    }
    n = z_order(order);
    for (i = 0; i < n; i++) {
        const RBox *b = &g_box[order[i]];
        int dis = 0;
        int row;
        int32_t bx = x;
        int32_t by = y;
        if (b->held) {
            continue;                             /* extension D7g: the held recommendation is a picture */
        }
        if (frame_kind == PDOS_FRAME_A) {
            int k;
            int excluded = 0;
            /* extension D6f (11.4): an A point mapped back to the element's DOS resolution by its place and scale 2;
               a window above it (an excluded rectangle) keeps the point */
            if (canvas_of(b) != PDOS_CV_A || x < b->ax || y < b->ay || x >= b->ax + 2 * bw(b) ||
                y >= b->ay + 2 * bh(b)) {
                continue;
            }
            for (k = 0; k < b->pl.nexcl && k < PDOS_EXCL_MAX; k++) {
                const PresentRect *q = &b->pl.excl[k];
                excluded |= x >= q->l && x < q->r && y >= q->t && y < q->b;
            }
            if (excluded) {
                continue;
            }
            bx = (x - b->ax) / 2;
            by = (y - b->ay) / 2;
        } else if (canvas_of(b) != PDOS_CV_N || x < b->ex || y < b->ey || x >= b->ex + bw(b) ||
                   y >= b->ey + bh(b)) {
            continue;
        }
        out->hwnd = b->spec.id;
        row = pdos_menubox_row(&b->box, (int16_t)bx, (int16_t)by, &dis);
        if (row >= 0 && row < b->spec.nrows) {
            out->row = (int16_t)row;
            out->disabled = (uint8_t)(dis || (row < 32 && (b->spec.disabled & (1u << row)) != 0u));
            out->ctl = b->spec.ctl[row];
            out->item = b->spec.item[row];
            out->ctl_rect = b->spec.ctl_rect[row];
        }
        return 1;
    }
    return 0;
}

/* ---- extension D6f: the drop-downs' texts; extension D6fS-b: the bar and the DOS menus' texts are pdos_menu.c's ---- */
#define BAR_TITLE 15u                    /* Choice D6f-3: a generic drop-down row's accelerator in colour 15 */
#define CH_COLOUR 0x80u                  /* a byte of 80h or above sets the colour (G:0000:0F9C, pdos_glyph.h) */

/* extension D6fS-b: the drop-downs' DOS highlight is their elements' (spec.sel, pdos_r_select: ruling H2); what is kept
 * besides */
#define DROP_LEVELS 8                    /* W16Q_MENU_LEVELS */
#define REOPEN_HOLD_US 1000000u          /* the reopening's hold ends without the Options popup after 1 s (virtual) */
static struct {
    uint16_t hmenu[DROP_LEVELS];         /* the popup each level's drop-down was built from, 0 none (a new popup is a
                                            new DOS box: its highlight starts again) */
    uint8_t reopen;                      /* ruling 4: the Options popup opens again after a toggle (the adapter's
                                            keys are queued): the drop-downs are kept until it is open again; 1 while
                                            the choosing loop still runs, 2 once it has ended */
    uint64_t reopen_t;                   /* the hold's start (virtual time) */
    uint64_t now;                        /* the last event's or probe's virtual time */
    uint32_t reopens, holds_ended;       /* diagnostics */
    uint32_t log[2];                     /* diagnostics: levels 1 and 2's first H2_LOG DOS highlights as presented, 4
                                            bits each from the low end (row + 1, 0 none, 14 row 13 or below, 15 no
                                            drop-down), and their counts of changes */
    uint32_t nlog[2];
    int16_t last[2];
} g_h2;
#define H2_LOG 7

/* ---- extension D6fS-a: the covers (pdos_reskin.h; pure) ------------------------------------------------------- */
typedef struct Cover {
    uint8_t used;
    uint8_t closing;                     /* its window went or its popup closed: kept until the screen is repainted */
    uint8_t popup;                       /* a popup (key: its level, hmenu: its menu), else a window (key: its handle) */
    uint16_t key;
    uint16_t hmenu;
    W16Rect r;                           /* the cover, screen (A canvas) pixels inside the screen */
} Cover;
static Cover g_cov[PDOS_R_COVERS];
static PdosSurf g_under;                 /* the underlay: w16 indices, screen-sized */
static uint8_t g_cov_rgb[768];           /* the core palette the underlay is composed with (8-bit RGB) */
static uint32_t g_cov_rgb_gen;
static struct {
    uint8_t set;                         /* the element is set */
    PdosElem e;                          /* as last set (memset before filled: compared whole) */
} g_cel;
static struct {
    uint32_t opens, closes, releases;    /* covers opened, made closing, released */
    uint32_t kept;                       /* core presents at which a closing cover stayed (a repaint pending) */
    uint32_t full;                       /* opens refused (no free cover, no memory) */
} g_cdg;

static void cov_hold(void);

/* (x, y) under a cover other than `except` */
static int cov_under(int32_t x, int32_t y, int except)
{
    int i;
    for (i = 0; i < PDOS_R_COVERS; i++) {
        const Cover *c = &g_cov[i];
        if (i != except && c->used && x >= c->r.l && x < c->r.r && y >= c->r.t && y < c->r.b) {
            return 1;
        }
    }
    return 0;
}

/* the underlay's element: the covers' rectangles as its clip, below every A element; removed when none is left */
static void cov_elem(void)
{
    PdosElem e;
    int i;
    int n = 0;
    memset(&e, 0, sizeof e);
    for (i = 0; i < PDOS_R_COVERS && n < PDOS_CLIP_MAX; i++) {
        if (g_cov[i].used) {
            e.clip[n].l = g_cov[i].r.l;
            e.clip[n].t = g_cov[i].r.t;
            e.clip[n].r = g_cov[i].r.r;
            e.clip[n].b = g_cov[i].r.b;
            n++;
        }
    }
    if (n == 0 || g_under.px == NULL) {
        if (g_cel.set) {
            pdos_compose_elem_remove(PDOS_R_COVER_ID, PDOS_CV_A);
        }
        memset(&g_cel, 0, sizeof g_cel);
        return;
    }
    e.id = PDOS_R_COVER_ID;
    e.canvas = PDOS_CV_A;
    e.s = &g_under;
    e.x = 0;
    e.y = 0;
    e.k = 1u;                                     /* screen pixels */
    e.opaque = 1u;                                /* index 0 is the core palette's colour 0 */
    e.visible = 1u;
    e.rgb8 = g_cov_rgb;
    e.rgb_gen = g_cov_rgb_gen;
    e.nclip = n;
    if (!g_cel.set || memcmp(&g_cel.e, &e, sizeof e) != 0) {
        if (pdos_compose_elem_set_under(&e) == 0) {
            g_cel.set = 1u;
            memcpy(&g_cel.e, &e, sizeof e);
        } else {
            memset(&g_cel, 0, sizeof g_cel);
        }
    }
}

static void cov_drop_all(void)
{
    memset(g_cov, 0, sizeof g_cov);
    cov_elem();
    cov_hold();
    pdos_surf_free(&g_under);
}

int pdos_r_cover_open(int popup, uint16_t key, uint16_t hmenu, const W16Rect *r, const uint8_t *src, int32_t stride,
                      const W16Rect *src_rect, int32_t sw, int32_t sh)
{
    W16Rect c;
    int32_t x;
    int32_t y;
    int i;
    int slot = -1;
    if (r == NULL || sw < 1 || sh < 1) {
        return -1;
    }
    c.l = (int16_t)(r->l < 0 ? 0 : r->l);
    c.t = (int16_t)(r->t < 0 ? 0 : r->t);
    c.r = (int16_t)(r->r > sw ? sw : r->r);
    c.b = (int16_t)(r->b > sh ? sh : r->b);
    if (c.r <= c.l || c.b <= c.t) {
        return -1;
    }
    if (g_under.px != NULL && (g_under.w != sw || g_under.h != sh)) {
        cov_drop_all();                           /* a new screen size (F105): the old covers are meaningless */
    }
    if (g_under.px == NULL) {
        pdos_surf_init(&g_under, sw, sh, 0);
        if (g_under.px == NULL) {
            pdos_diag_note(PDOS_DIAG_NO_MEMORY);
            g_cdg.full++;
            return -1;
        }
    }
    for (i = 0; i < PDOS_R_COVERS && slot < 0; i++) {
        if (!g_cov[i].used) {
            slot = i;
        }
    }
    if (slot < 0) {
        g_cdg.full++;
        pdos_diag_note(PDOS_DIAG_ELEM_FULL);
        return -1;
    }
    /* what lay under it, where no earlier cover already keeps what lies under both */
    for (y = c.t; y < c.b; y++) {
        uint8_t *row = g_under.px + (size_t)y * (size_t)g_under.stride;
        for (x = c.l; x < c.r; x++) {
            uint8_t v = 0u;
            if (cov_under(x, y, -1)) {
                continue;
            }
            if (src != NULL && src_rect != NULL && x >= src_rect->l && x < src_rect->r && y >= src_rect->t &&
                y < src_rect->b) {
                v = src[(size_t)(y - src_rect->t) * (size_t)stride + (size_t)(x - src_rect->l)];
            }
            row[x] = v;
        }
    }
    g_cov[slot].used = 1u;
    g_cov[slot].closing = 0u;
    g_cov[slot].popup = (uint8_t)(popup != 0);
    g_cov[slot].key = key;
    g_cov[slot].hmenu = hmenu;
    g_cov[slot].r = c;
    pdos_surf_dirty(&g_under, c.l, c.t, c.r, c.b);
    g_cdg.opens++;
    cov_elem();
    return 0;
}

void pdos_r_cover_close(int popup, uint16_t key, uint16_t hmenu)
{
    int i;
    for (i = 0; i < PDOS_R_COVERS; i++) {
        Cover *c = &g_cov[i];
        if (c->used && !c->closing && c->popup == (uint8_t)(popup != 0) && c->key == key &&
            (hmenu == 0u || c->hmenu == hmenu)) {
            c->closing = 1u;
            g_cdg.closes++;
        }
    }
    cov_hold();
}

int pdos_r_cover_release(int (*pending)(const W16Rect *r))
{
    int i;
    int n = 0;
    for (i = 0; i < PDOS_R_COVERS; i++) {
        Cover *c = &g_cov[i];
        if (!c->used || !c->closing) {
            continue;
        }
        if (pending != NULL && pending(&c->r)) {
            g_cdg.kept++;                         /* the screen under it is still to be repainted */
            continue;
        }
        memset(c, 0, sizeof *c);
        g_cdg.releases++;
        n++;
    }
    if (n > 0) {
        cov_elem();
        cov_hold();
    }
    return n;
}

void pdos_r_cover_palette(const uint8_t *rgb768)
{
    if (rgb768 == NULL || memcmp(g_cov_rgb, rgb768, sizeof g_cov_rgb) == 0) {
        return;
    }
    memcpy(g_cov_rgb, rgb768, sizeof g_cov_rgb);
    g_cov_rgb_gen++;
    cov_elem();                                   /* a set element is set again: its pixels in the new colours */
}

int pdos_r_covers(PresentRect *out, int max, int closing)
{
    int i;
    int n = 0;
    for (i = 0; i < PDOS_R_COVERS && n < max; i++) {
        const Cover *c = &g_cov[i];
        if (c->used && (closing < 0 || (int)c->closing == closing)) {
            out[n].l = c->r.l;
            out[n].t = c->r.t;
            out[n].r = c->r.r;
            out[n].b = c->r.b;
            n++;
        }
    }
    return n;
}

/* the A frame holds the closing covers' rectangles (pdos_compose_hold): the DOS picture of the moment each closed (its
 * box gone) stays there until it is released, so no stage of the repainting beneath shows (an erased map square, the
 * map window's drawing in progress) */
static uint32_t g_cov_gen;                /* counts the changes of the closing covers (pdos_r_cover_gen) */

static void cov_hold(void)
{
    PresentRect r[PDOS_R_COVERS];
    int n = pdos_r_covers(r, PDOS_R_COVERS, 1);
    g_cov_gen++;
    pdos_compose_hold(r, n);
}

uint32_t pdos_r_cover_gen(void)
{
    return g_cov_gen;
}

int pdos_reskin_hidden_wnds(uint16_t *out, int max)
{
    int i;
    int n = 0;
    for (i = 0; i < PDOS_R_COVERS && n < max; i++) {
        const Cover *c = &g_cov[i];
        if (c->used && !c->closing && !c->popup && c->key != 0u) {
            out[n++] = c->key;                    /* a closing one is hidden or destroyed: its handle may be reused */
        }
    }
    return n;
}

int pdos_reskin_popup_hidden(int level)
{
    int i;
    for (i = 0; i < PDOS_R_COVERS; i++) {
        const Cover *c = &g_cov[i];
        if (c->used && !c->closing && c->popup && (int)c->key == level) {
            return 1;
        }
    }
    return 0;
}

#if CIV_OBSERVER
/* an open window cover keyed hwnd (the windows above a box that the DOS graphics hide are not excluded from it) */
static int cov_hides(uint16_t hwnd)
{
    int i;
    for (i = 0; i < PDOS_R_COVERS; i++) {
        const Cover *c = &g_cov[i];
        if (c->used && !c->closing && !c->popup && c->key == hwnd) {
            return 1;
        }
    }
    return 0;
}
#endif
/* ---- end of extension D6fS-a ---- */

/* ---- the profile's calls --------------------------------------------------------------------------------- */
#if CIV_OBSERVER
#define ID_MZ_ITEM0 500u                 /* MenuZ's RanDoMRadio items 500 + k (C.11.1) */
#define MZ_TEXT 512                      /* the MenuZ text read at the entry */
#define WM_MZ_ITEMS 21                   /* ids 500..520 */

/* one MenuZ call (1220:0156 dlg, text, x, y, colorIndex, autoSize, backdrop: argument words 0..9) */
typedef struct MzCall {
    uint16_t dlg;                        /* its dialog once known and bound to an R row, else 0 */
    uint8_t checked;                     /* the binding was looked at (the first key poll) */
    uint8_t dirty;                       /* a child changed: the box is drawn again at the flush */
    int16_t x, y;                        /* the logical position arguments (words 4, 5) */
    int8_t core_sel;                     /* the core's selection last seen at a key poll */
    int8_t sel;                          /* the highlight: the core's selection, or a view row since */
    uint16_t tmpl;                       /* extension D6f: the bound scene row's dialog template (136, 145, ...) */
    int8_t esc;                          /* extension D6f (O1): PDOS_R_ESC_* of its ShowTextDialog caller */
    int8_t open_sel;                     /* the core's selection at its first key poll (the row selected at the
                                            opening), -1 before */
    int8_t pair;                         /* extension D6fSc: PDOS_R_PAIR_* of its ShowTextDialog caller */
    uint8_t picture;                     /* extension D7g: g_messagePicture + 1 at the entry (0..6 the header;
                                            0 none: -1), PdosRSpec.header for dialogs 136 and 145 */
    char text[MZ_TEXT];                  /* the text argument (words 2..3) */
    /* extension D6fSd */
    uint8_t dos;                         /* its ShowTextDialog call carries DOS's place (dx, dy) (pdos_reskin.h) */
    int16_t dx, dy;
    uint16_t src_n;                      /* the text starts with the loaded text src (its src_n bytes), 0 none */
    PdosRSrc src;
    uint8_t sect_out;                    /* its build with the most rows (the later of equals; the items go before
                                            MenuZ returns): 0 no section, 1 paired by its section, 2 not paired */
    int8_t sect_rows;                    /* that build's rows */
    int32_t sect_hash;                   /* that section's src_hash */
    int32_t sect_miss;                   /* the paired text's bytes its font does not draw (pdos_r_glyph_missing) */
    uint8_t rows_only;                   /* extension D7i: its items only (pdos_reskin_rows_only) */
    int8_t rows_max;                     /* extension D7i: the most items a rows-only build had */
} MzCall;
static MzCall g_mz[PDOS_R_BOXES];
static uint32_t g_rows_ra;                /* extension D7i: pdos_reskin_rows_only */
static size_t (*g_rows_fn)(const char *core, size_t n, uint8_t *out, size_t cap);
static int g_nmz;
static uint32_t g_polls;                 /* pdos_seq_core()->mz_polls last seen */

/* extension D6f (O1): the ShowTextDialog calls in progress (their call-site rows, innermost last) and the call sites
 * whose Escape is proven (pdos_reskin.h PDOS_R_ESC_*), resolved at the reset */
#define STD_DEPTH 8
static struct {
    int16_t site;                        /* ObsProbe.site of the entry */
    uint8_t bound;                       /* its MenuZ call has entered */
    int16_t dx, dy;                      /* extension D6fSd: its (unused) x and y arguments (words 2, 3): DOS's place */
    uint32_t ra;                         /* extension D7g2: its return address (the sale question's, PDOS_R_SALE_RA) */
} g_std[STD_DEPTH];
static int g_nstd;
static struct {
    int16_t site;                        /* the OBS_CALLSITES row, -1 unresolved */
    int8_t kind;
    int8_t pair;                         /* extension D6fSc: the DOS text it pairs with (PDOS_R_PAIR_*) */
} g_esc_site[7];
static PdosRAdvice g_adv;                /* extension D7g: the recommendation's flow */
static int g_set_pair;                   /* extension D6fSc: the pairing of the box set_generic sets */
/* extension D6fSd: the last text the core loaded by name (LoadTextResource's entry, SubstituteTextTokens's exit) with
 * the core's text after the substitution, and the DOS place of the box set_generic sets */
#define VA_MESSAGE_TEXT 0x12D824FAu      /* g_messageText 12D8:24FA (char[1024]) */
#define VA_SUBST_PARAMS 0x13C80000u      /* g_textSubstParams 13C8:0000 (char[5][32]) */
#define VA_MAP_WINDOW_PORT 0x12B00004u   /* g_mapWindowPort 12B0:0004: +0 the map window (pmap_inview.c) */
#define SRC_TEXT 1024
static PdosRSrc g_src;
static char g_src_text[SRC_TEXT];
static size_t g_src_ntext;
static struct {
    uint8_t on;                          /* 0, 1 (the call carries DOS's place), AT_STATUS (D7g3) */
    int16_t x, y;
} g_set_dos;
/* extension D7g2: the recommendation (PDOS_R_PAIR_ADVICE) is not centred on its window: in DOS's flow it stays on the
 * screen with the research choice (D7g), which is centred; centred too it lay under the research choice, hidden
 * (deviation 5 of docs/ext-D7g2-record.md).  Extension D7g3 (the user's direction of 2026-10-18 about 23:20 UTC):
 * not D6fSd's DOS place any more but the Status window's left and bottom sides at its width (at_status) */
#define AT_STATUS 2
static int g_wl_shown;                     /* extension D7g3: windowless play shows the canvas (the Status client) */
#define VA_STATUS_WINDOW_PORT 0x12B00034u  /* g_statusWindowPort 12B0:0034: +0 the Status window (wl.c) */
static struct {
    uint16_t hwnd;                       /* D7f's box (pdos_reskin_a_place): its window, 0 none */
    uint8_t on;                          /* its MenuZ call's DOS place */
    int16_t x, y;
} g_rdlg_dos;
static int32_t g_set_src;                /* the section of the box set_generic sets (src_hash), 0 none */

/* a section name's 31-bit FNV-1a hash (presentation-diag.log's abox_src; ext_adapt computes the same) */
static int32_t src_hash(const char *name)
{
    uint32_t h = 2166136261u;
    while (*name != '\0') {
        h ^= (uint8_t)*name++;
        h *= 16777619u;
    }
    return (int32_t)(h & 0x7FFFFFFFu);
}
#endif

/* extension D7i (pdos_reskin.h): the MenuZ call returning to ra shows its items only; nothing without the observer */
void pdos_reskin_rows_only(uint32_t ra, size_t (*row)(const char *core, size_t n, uint8_t *out, size_t cap))
{
#if CIV_OBSERVER
    g_rows_ra = ra;
    g_rows_fn = row;
#else
    (void)ra;
    (void)row;
#endif
}

/* extension D6f: the menu bar's element (an A element over the bar; its own surface, C1) */
static struct {
    uint8_t on;                          /* the element is set */
    uint16_t hwnd;                       /* the bar's window */
    PdosRBar m;                          /* the model drawn (memset before filled: compared whole) */
    PdosSurf s;
    int nclip;
    PresentRect clip[PDOS_CLIP_MAX];
    int nexcl;                           /* extension D6fS-a: the popups shown over it that are not hidden */
    PresentRect excl[PDOS_EXCL_MAX];
} g_bar;

/* unit MACB1 (wl.c, PwlScene.dos): the DOS bar across DOS's whole 320 pixels, for windowless play's bar right of the
 * map window's own bar: the same titles at the same places (pdos_menu_bar_draw), in the A machine's colours (the play
 * palette) at the bar element's scale 2, its fill (colour 0) beyond DOS's 320 pixels */
static PdosSurf g_bar_full;
static uint8_t g_bar_rgb[768];
static uint32_t g_bar_rgb_gen = ~0u;

int pdos_reskin_bar_ext(int32_t fx, int32_t fy, uint32_t *xrgb)
{
    const PdosMach *a = pdos_ma();
    int32_t bx;
    int32_t by;
    uint8_t idx = 0u;
    if (!g_bar.on || a == NULL || xrgb == NULL) {
        return 0;
    }
    if (g_bar_full.px == NULL || g_bar_full.h != g_bar.s.h) {
        if (pdos_menu_bar_draw(&g_bar_full, 2 * PDOS_N_W, 2 * g_bar.s.h) != 0) {
            return 0;
        }
    }
    bx = (fx - g_bar.m.bar.l) / 2;
    by = (fy - g_bar.m.bar.t) / 2;
    if (by < 0 || by >= g_bar_full.h || bx < 0) {
        return 0;
    }
    if (bx < g_bar_full.w) {
        idx = g_bar_full.px[(size_t)by * (size_t)g_bar_full.stride + (size_t)bx];
    }
    if (a->dac.gen != g_bar_rgb_gen) {
        pdos_dac_to_rgb8(&a->dac, g_bar_rgb);
        g_bar_rgb_gen = a->dac.gen;
    }
    *xrgb = ((uint32_t)g_bar_rgb[3u * idx] << 16) | ((uint32_t)g_bar_rgb[3u * idx + 1u] << 8) | g_bar_rgb[3u * idx + 2u];
    return 1;
}

/* extension D6f: presentation-diag.log's `preskin` line (pdos_reskin_diag): counters and the last places */
static struct {
    uint32_t bar_draws, drop_sets, a_sets;
    int32_t drop[11];                    /* the last level-1 drop-down: ax, ay, popup l, t, first_item, h, nrows, x
                                            and right of its layout; its element's width and height (A pixels) */
    int32_t abox[14];                    /* the last generic box set on the A canvas: id, ax, ay, first_item, h,
                                            nrows, x, right; its element's width and height (A pixels) and its
                                            Windows window's l, t, r, b (the window the covers hide) */
    int32_t drop2[4];                    /* extension D6fS-a: the last level-2 drop-down's element: ax, ay, width,
                                            height (A pixels) */
    int32_t popup[2][4];                 /* extension D6fS-a: the last level-1 and level-2 popups the drop-downs
                                            hide: their frames with the shadow (l, t, r, b) */
    int32_t abox_pair;                   /* extension D6fSc: the last generic A box's DOS text (PDOS_R_PAIR_*: 0 the
                                            core's text by the line rule) */
    int32_t abox_d6fsd[8];               /* extension D6fSd: the last generic A box's section (src_hash of its name,
                                            0 none), DOS place (1 at DOS's place, 0 B16's anchor), DOS x and y, the map
                                            client's origin it was mapped from, the canvas's width and height (the
                                            clamp's) */
    int32_t mz_d6fsd[3];                 /* extension D6fSd: the last MenuZ box built on either canvas: its dialog, its
                                            pairing (PDOS_R_PAIR_*), its section (src_hash, 0 none) */
    int32_t mz_sect[3];                  /* extension D6fSd: the MenuZ calls ended with a box showing a noted section:
                                            paired by it, not paired; the paired texts' bytes their fonts do not draw */
    int32_t mz_seq[10];                  /* the first ten paired calls' sections (src_hash, in their order) */
    int32_t mz_fseq[4];                  /* the first four unpaired calls' sections */
    int32_t nbox[6];                     /* extension D7g2: the last generic MenuZ box built on the N canvas: its
                                            dialog, its box's x and y, the call's DOS place flag (m->dos), 1 when a
                                            renderer's anchor placed it; the boxes the N place rule placed (each
                                            dialog once in a row) */
    int32_t held[4];                     /* extension D7g2: the held recommendation's A element: x, y, width, height */
    int32_t st[5];                       /* extension D7g3: the Status rectangle the recommendation stood on, moves */
} g_dg;

static void bar_off(void)
{
    if (g_bar.on) {
        pdos_compose_elem_remove(PDOS_R_BAR_ID, PDOS_CV_A);
    }
    pdos_surf_free(&g_bar.s);
    memset(&g_bar, 0, sizeof g_bar);
}

void pdos_reskin_reset(void)
{
    int i;
    for (i = 0; i < PDOS_R_BOXES; i++) {
        if (g_box[i].used) {
            drop(&g_box[i]);                      /* its element too (pdos_compose_reset may have gone first) */
        }
    }
    memset(g_box, 0, sizeof g_box);
    g_flmask = 0u;                                /* MODERN-44 */
    memset(g_anchor, 0, sizeof g_anchor);
    g_z = 0u;
    bar_off();                                    /* extension D6f */
    g_bar_rgb_gen = ~0u;                          /* unit MACB1: the full bar's colours again */
    memset(&g_dg, 0, sizeof g_dg);
    memset(&g_h2, 0, sizeof g_h2);                /* extension D6fS-b */
    g_h2.last[0] = g_h2.last[1] = -1;
    cov_drop_all();                               /* extension D6fS-a: the covers, their underlay and element */
    memset(&g_cdg, 0, sizeof g_cdg);
    memset(g_cov_rgb, 0, sizeof g_cov_rgb);
    g_cov_rgb_gen = 0u;
#if CIV_OBSERVER
    memset(g_mz, 0, sizeof g_mz);
    g_nmz = 0;
    g_polls = 0u;
    /* extension D6f (O1): ShowTextDialog's callers whose Escape is proven (pdos_reskin.h): the tax rate (call
       11F0:3CFC), the luxuries rate (11F0:3E4A), the revolution question (11F0:3B85), the quit question (command
       115's, 1048:0278) and the key 0x171's question (Retire's, 11F0:401A) */
    memset(g_std, 0, sizeof g_std);
    g_nstd = 0;
    memset(&g_src, 0, sizeof g_src);              /* extension D6fSd: no text loaded by name yet */
    g_src.file = -1;
    g_src_ntext = 0u;
    memset(&g_set_dos, 0, sizeof g_set_dos);
    memset(&g_rdlg_dos, 0, sizeof g_rdlg_dos);
    g_set_src = 0;
    g_esc_site[0].site = (int16_t)obs_callsite(OBS_PROBES[OBS_P_ShowTextDialog].addr, 0x11F03D01u);
    g_esc_site[0].kind = PDOS_R_ESC_RATE;
    g_esc_site[0].pair = PDOS_R_PAIR_TAX;         /* extension D6fSc: R:0403:35CE's text */
    g_esc_site[1].site = (int16_t)obs_callsite(OBS_PROBES[OBS_P_ShowTextDialog].addr, 0x11F03E4Fu);
    g_esc_site[1].kind = PDOS_R_ESC_RATE;
    g_esc_site[1].pair = PDOS_R_PAIR_LUX;         /* R:0403:36B9's */
    g_esc_site[2].site = (int16_t)obs_callsite(OBS_PROBES[OBS_P_ShowTextDialog].addr, 0x11F03B8Au);
    g_esc_site[2].kind = PDOS_R_ESC_NOT1;
    g_esc_site[2].pair = PDOS_R_PAIR_REV;         /* R:0403:3547's KING.TXT section */
    g_esc_site[3].site = (int16_t)obs_callsite(OBS_PROBES[OBS_P_ShowTextDialog].addr, 0x11F0401Fu);
    g_esc_site[3].kind = PDOS_R_ESC_NOT1;
    g_esc_site[3].pair = PDOS_R_PAIR_QUIT;        /* R:0403:38B6's (DOS's Retire asks it, R:1C84:01A3) */
    g_esc_site[4].site = (int16_t)obs_callsite(OBS_PROBES[OBS_P_ShowTextDialog].addr, 0x1048027Du);
    g_esc_site[4].kind = PDOS_R_ESC_NOT1;
    g_esc_site[4].pair = PDOS_R_PAIR_QUIT;        /* R:0403:38B6's */
    /* extension D7g: CompleteResearch's research choice (call 1170:29EC) and its recommendation (1170:286F) */
    g_esc_site[5].site = (int16_t)obs_callsite(OBS_PROBES[OBS_P_ShowTextDialog].addr, 0x117029F1u);
    g_esc_site[5].kind = PDOS_R_ESC_FIRST;
    g_esc_site[5].pair = PDOS_R_PAIR_SCIENCE;
    g_esc_site[6].site = (int16_t)obs_callsite(OBS_PROBES[OBS_P_ShowTextDialog].addr, 0x11702874u);
    g_esc_site[6].kind = PDOS_R_ESC_NONE;
    g_esc_site[6].pair = PDOS_R_PAIR_ADVICE;
    pdos_r_advice_reset(&g_adv);
#endif
}

int pdos_reskin_is_elem(uint16_t hwnd)
{
    return hwnd != 0u && find(hwnd) != NULL;
}

void pdos_reskin_anchor(uint16_t hwnd, int16_t x, int16_t y)
{
    int i;
    int free_slot = -1;
    for (i = 0; i < ANCHORS; i++) {
        if (g_anchor[i].hwnd == hwnd) {
            if (x == PDOS_R_NOANCHOR) {
                g_anchor[i].hwnd = 0u;
            } else {
                g_anchor[i].x = x;
                g_anchor[i].y = y;
            }
            return;
        }
        if (g_anchor[i].hwnd == 0u && free_slot < 0) {
            free_slot = i;
        }
    }
    if (hwnd != 0u && x != PDOS_R_NOANCHOR && free_slot >= 0) {
        g_anchor[free_slot].hwnd = hwnd;
        g_anchor[free_slot].x = x;
        g_anchor[free_slot].y = y;
    }
}

#if CIV_OBSERVER
/* the anchor of hwnd's box: 1 with its position, else 0 */
static int anchor_of(uint16_t hwnd, int16_t *x, int16_t *y)
{
    int i;
    for (i = 0; i < ANCHORS; i++) {
        if (hwnd != 0u && g_anchor[i].hwnd == hwnd) {
            *x = g_anchor[i].x;
            *y = g_anchor[i].y;
            return 1;
        }
    }
    return 0;
}
#endif

const PdosMenuBox *pdos_reskin_menu(uint16_t *hwnd)
{
    return pdos_reskin_menu_on(PDOS_CV_N, hwnd);
}

const PdosMenuBox *pdos_reskin_menu_on(int canvas, uint16_t *hwnd)
{
    int kind = 0;
    uint16_t id = pdos_r_top_on(canvas, &kind);      /* extension D6f: the canvas's topmost element */
    if (hwnd != NULL) {
        *hwnd = 0u;
    }
    if (id == 0u || kind != PDOS_RK_MENU) {
        return NULL;
    }
    if (hwnd != NULL) {
        *hwnd = id;
    }
    return pdos_r_box(id);
}

int pdos_reskin_view_row(uint16_t hwnd, int row)
{
    const PdosRSpec *s = pdos_r_spec(hwnd);
#if CIV_OBSERVER
    int i;
#endif
    if (s == NULL || (s->kind != PDOS_RK_MENU && s->kind != PDOS_RK_MSGBOX && s->kind != PDOS_RK_DROP)) {
        return 0;                                 /* extension D6f: a message box's drag highlight too; extension
                                                     D6fS-b: a drop-down's DOS highlight (Up, Down, a hotkey) */
    }
#if CIV_OBSERVER
    for (i = 0; i < g_nmz; i++) {
        if (g_mz[i].dlg == hwnd) {
            g_mz[i].sel = (int8_t)row;            /* kept by a later drawing until the core's selection moves */
        }
    }
#endif
    return pdos_r_select(hwnd, row);
}

#if CIV_OBSERVER
/* extension D7k: 1 for the leader window while the leader screen shows (its MenuZ is the leader message) */
static int leader_box(uint16_t hwnd, uint16_t *tmpl)
{
    if (hwnd == 0u || hwnd != pdos_leader_wnd() || !pdos_leader_shown()) {
        return 0;
    }
    *tmpl = PDOS_R_TMPL_LEADER;
    return 1;
}

/* 1 when the window is bound to a class R scene row the re-skins draw (rows 14, 22, ...) */
static int bound_to_r(uint16_t hwnd, uint16_t *tmpl)
{
    int level;
    for (level = 0; level < pdos_scene_depth(); level++) {
        const PdosSceneRow *r = pdos_scene_at(level);
        if (r != NULL && r->cls == PDOS_R && r->renderer == PDOS_RD_RESKIN && pdos_scene_hwnd_at(level) == hwnd) {
            *tmpl = r->dlg;                       /* extension D6f: the row's dialog template */
            return 1;
        }
    }
    return 0;
}

/* ---- extension D6f: the A canvas's places, the menu bar, the drop-downs ---------------------------------- */
#define MF_GRAYED_ 0x0001u                       /* user_menu.c's MF_ bits (W16qMenuItem.flags) */
#define MF_DISABLED_ 0x0002u
#define MF_CHECKED_ 0x0008u
#define MF_POPUP_ 0x0010u
#define MF_SEPARATOR_ 0x0800u
#define TMPL_PLAIN 136u                          /* decision 1's generic MenuZ boxes: row 14's dialog 136, */
#define TMPL_HELP 145u                           /* row 22's dialog 145 (ShowTextDialog 1220:00D2) */
#define ID_HELP 102u                             /* dialog 145's Help button (resources.md DIALOG 145) */

/* the top-level window of hwnd (itself for a top-level window) */
static uint16_t top_level(uint16_t hwnd)
{
    uint16_t d = w16q_desktop();
    int guard;
    for (guard = 0; guard < 16 && hwnd != 0u; guard++) {
        W16qWnd w;
        if (!w16q_wnd(hwnd, &w)) {
            return 0u;
        }
        if (w.parent == d || w.parent == 0u) {
            return hwnd;
        }
        hwnd = w.parent;
    }
    return 0u;
}

/* extension D6fSd: the map window's client origin (screen = A canvas), 1; 0 when there is no map window shown */
static int map_client(int32_t *x, int32_t *y)
{
    int ok = 1;
    uint16_t h = w16q_rd16((vptr_t)VA_MAP_WINDOW_PORT, &ok);
    W16qWnd w;
    if (!ok || h == 0u || !w16q_wnd(h, &w) || !w.shown || (w.cls[0] != 'C' && w.cls[0] != 'c') ||
        (w.cls[1] != 'I' && w.cls[1] != 'i') || (w.cls[2] != 'V' && w.cls[2] != 'v') || w.cls[3] != '\0' ||
        w.cr.r <= w.cr.l || w.cr.b <= w.cr.t) {
        return 0;                                 /* no map window (pmap_inview.c read_map's test), or no client */
    }
    *x = w.cr.l;
    *y = w.cr.t;
    return 1;
}

/* extension D7g3: the recommendation's place (the user's direction of 2026-10-18 about 23:20 UTC): its left and bottom
 * sides on the Status window's (its window rectangle; in windowless play its client, what the canvas shows of it),
 * *fix_w (when not NULL) its width in DOS pixels (the A element is 2x: an odd width leaves one pixel), pl's canvas
 * size the screen's now; 0 when no Status window is shown (pl unchanged) */
static int at_status(PdosRPlace *pl, int16_t *fix_w)
{
    int ok = 1;
    uint16_t h = w16q_rd16((vptr_t)VA_STATUS_WINDOW_PORT, &ok);
    W16qWnd w;
    W16Rect r;
    int32_t cw = 0;
    int32_t ch = 0;
    if (!ok || h == 0u || !w16q_wnd(h, &w) || !w.shown || (w.style & 0x20000000u) != 0u ||
        w16q_screen(&cw, &ch) == NULL) {
        return 0;                                 /* none, hidden or iconic (WS_MINIMIZE) */
    }
    r = g_wl_shown ? w.cr : w.wr;
    if (r.r - r.l < 16 || r.b <= r.t) {
        return 0;
    }
    pl->x = r.l;
    pl->y = r.b;
    pl->centre = 0u;
    pl->bottom = 1u;
    pl->cw = cw;
    pl->ch = ch;
    if (fix_w != NULL) {
        *fix_w = (int16_t)((r.r - r.l) / 2);
    }
    g_dg.st[0] = r.l;
    g_dg.st[1] = r.t;
    g_dg.st[2] = r.r;
    g_dg.st[3] = r.b;
    return 1;
}

/* extension D7g3: the held recommendation (its window gone: no a_place_of) follows the Status window: a new width
 * draws it again (its lines wrapped again), a new place moves it */
static void restatus(RBox *b)
{
    PdosRPlace pl;
    int16_t fw = 0;
    memcpy(&pl, &b->pl, sizeof pl);
    if (pdos_compose_kind() != PDOS_FRAME_A || !at_status(&pl, &fw)) {
        return;
    }
    if (fw != b->spec.fix_w) {
        b->spec.fix_w = fw;
        memcpy(&b->pl, &pl, sizeof pl);
        if (draw(b, 0) != 0) {
            return;                               /* dropped */
        }
    } else if (memcmp(&pl, &b->pl, sizeof pl) != 0) {
        memcpy(&b->pl, &pl, sizeof pl);
        if (elem_put_a(b) != 0) {
            return;
        }
    } else {
        return;
    }
    g_dg.st[4]++;
    g_dg.held[0] = b->ax;
    g_dg.held[1] = b->ay;
    g_dg.held[2] = 2 * bw(b);
    g_dg.held[3] = 2 * bh(b);
}

/* 11.3: the A place of hwnd's box while the frame presented is A: its window's top-left, the canvas, the shown
 * top-level windows above its top-level window (6.2); 0 for the N canvas.  Extension D7g2: the box is centred on its
 * window (PdosRPlace.centre, pdos_r_place_xy; the user's direction of 2026-10-18 10:57); D6fSd's DOS place (dx, dy)
 * from the map window's client origin is no longer the place, its origin is kept for the diagnostics (mc[0..1], mc[2] 1
 * when the call carries DOS's x, y) */
static int a_place_of(uint16_t hwnd, PdosRPlace *pl, int dos, int16_t dx, int16_t dy, int32_t *mc)
{
    W16qWnd w;
    uint16_t top;
    uint16_t h;
    int32_t cw = 0;
    int32_t ch = 0;
    (void)dx;                                     /* extension D7g3: DOS's place no longer places on A (D7g2's */
    (void)dy;                                     /* recommendation at it is now at_status's); kept for the callers */
    memset(pl, 0, sizeof *pl);
    if (pdos_compose_kind() != PDOS_FRAME_A || !w16q_wnd(hwnd, &w) || !w.shown || w16q_screen(&cw, &ch) == NULL) {
        return 0;
    }
    pl->x = w.wr.l;
    pl->y = w.wr.t;
    pl->cw = cw;
    pl->ch = ch;
    pl->win.l = w.wr.l;                           /* the window the box replaces (diagnostics) */
    pl->win.t = w.wr.t;
    pl->win.r = w.wr.r;
    pl->win.b = w.wr.b;
    pl->centre = 1u;                              /* extension D7g2 */
    pl->cx = (w.wr.l + w.wr.r) / 2;
    pl->cy = (w.wr.t + w.wr.b) / 2;
    if (dos == AT_STATUS) {
        (void)at_status(pl, NULL);                /* extension D7g3: at the Status window (else centred) */
    }
    if (dos) {
        int32_t mx = 0;
        int32_t my = 0;
        if (map_client(&mx, &my)) {
            if (mc != NULL) {
                mc[0] = mx;
                mc[1] = my;
                mc[2] = 1;                        /* at DOS's place */
            }
        }
    }
    top = top_level(hwnd);
    for (h = w16q_wnd_first(w16q_desktop()); h != 0u && h != top; h = w16q_wnd_next(h)) {
        W16qWnd o;
        /* extension D6fS-a: a window above that the DOS graphics hide (its own DOS box is composed above) is not
           excluded */
        if (w16q_wnd(h, &o) && o.shown && o.wr.r > o.wr.l && o.wr.b > o.wr.t && !cov_hides(h)) {
            if (pl->nexcl == PDOS_EXCL_MAX) {
                pdos_diag_note(PDOS_DIAG_ELEM_FULL);   /* more windows above than an element excludes */
                break;
            }
            pl->excl[pl->nexcl].l = o.wr.l;
            pl->excl[pl->nexcl].t = o.wr.t;
            pl->excl[pl->nexcl].r = o.wr.r;
            pl->excl[pl->nexcl].b = o.wr.b;
            pl->nexcl++;
        }
    }
    return 1;
}

/* extension D7f; extension D6fSd: the box of a MenuZ call (the buy question: ShowTextDialog 1030:5CCF's (100, 80) =
   R:0D12:4E26..4E37's R:0238:0008(text, 100, 80)) at the DOS place its call carries, by the rule of the other boxes;
   the call is taken while its dialog is MenuZ's (pdos_seq_core()->mz_dlg) and kept for the window until it goes, so
   the box does not move when MenuZ returns first; a box of no MenuZ call keeps B16's anchor */
int pdos_reskin_a_place(uint16_t hwnd, PdosRPlace *pl)
{
    const PdosCore *c = pdos_seq_core();
    if (hwnd != 0u && hwnd != g_rdlg_dos.hwnd && g_nmz > 0 && c->mz_active && c->mz_dlg == hwnd) {
        const MzCall *m = &g_mz[g_nmz - 1];
        g_rdlg_dos.hwnd = hwnd;
        g_rdlg_dos.on = m->dos;
        g_rdlg_dos.x = m->dx;
        g_rdlg_dos.y = m->dy;
    }
    if (hwnd != 0u && hwnd == g_rdlg_dos.hwnd) {
        return a_place_of(hwnd, pl, g_rdlg_dos.on, g_rdlg_dos.x, g_rdlg_dos.y, NULL);
    }
    return a_place_of(hwnd, pl, 0, 0, 0, NULL);
}

/* extension D7g: a box's A place (a_place_of); extension D7g2: the whole element, its header frame included, centred
 * on its window (D7g's header offset (-42, -8) from DOS's place is moot) */
static int a_place_box(const PdosRSpec *s, PdosRPlace *pl, int dos, int16_t dx, int16_t dy, int32_t *mc)
{
    return a_place_of(s->id, pl, dos, dx, dy, mc);
}

/* the generic boxes (decision 1) on the canvas of the frame presented (the kind may have changed) */
static void place_all(void)
{
    int i;
    for (i = 0; i < PDOS_R_BOXES; i++) {
        RBox *b = &g_box[i];
        PdosRPlace pl;
        int ok;
        if (!b->used) {
            continue;
        }
        if (b->held) {
            if (b->dos == AT_STATUS && b->canvas == PDOS_CV_A) {
                restatus(b);                      /* extension D7g3: the held recommendation follows the Status window */
            }
            continue;
        }
        if (!b->aable) {
            continue;
        }
        ok = a_place_box(&b->spec, &pl, b->dos, b->dx, b->dy, NULL);   /* extension D7g */
        if (ok && b->dos == AT_STATUS && b->canvas == PDOS_CV_A) {
            PdosRPlace t;
            int16_t fw = 0;
            memset(&t, 0, sizeof t);
            if (at_status(&t, &fw) && fw != b->spec.fix_w) {
                b->spec.fix_w = fw;               /* extension D7g3: a new Status width: the box drawn again */
                g_dg.st[4]++;
                memcpy(&b->pl, &pl, sizeof b->pl);
                (void)draw(b, 0);
                continue;
            }
            if (memcmp(&b->pl, &pl, sizeof pl) != 0) {
                g_dg.st[4]++;                     /* extension D7g3: moved with the Status window */
            }
        }
        (void)place(b, ok ? &pl : NULL);
    }
}

/* the set with the generic boxes' canvas (decision 1); kept A-able */
static void set_generic(const PdosRSpec *s, uint16_t tmpl)
{
    PdosRPlace pl;
    RBox *b;
    int aable = s->kind == PDOS_RK_MSGBOX || tmpl == TMPL_PLAIN || tmpl == TMPL_HELP;
    int32_t mc[3] = {0, 0, 0};
    if (pdos_r_set_at(s, aable && a_place_box(s, &pl, g_set_dos.on, g_set_dos.x, g_set_dos.y, mc) ? &pl : NULL) !=
        0) {                                      /* extension D7g: a_place_box (D6fSd's a_place_of, the header) */
        return;
    }
    b = find(s->id);
    if (b != NULL) {
        b->aable = (uint8_t)aable;
        b->tmpl = tmpl;
        b->dos = g_set_dos.on;                    /* extension D6fSd: kept for place_all */
        b->dx = g_set_dos.x;
        b->dy = g_set_dos.y;
        if (b->canvas == PDOS_CV_A) {
            int32_t v[14];
            g_dg.a_sets++;
            v[0] = b->spec.id;
            v[1] = b->ax;
            v[2] = b->ay;
            v[3] = b->box.first_item;
            v[4] = b->box.h;
            v[5] = b->spec.nrows;
            v[6] = b->box.x;
            v[7] = b->box.right;
            v[8] = 2 * bw(b);
            v[9] = 2 * bh(b);
            v[10] = b->pl.win.l;
            v[11] = b->pl.win.t;
            v[12] = b->pl.win.r;
            v[13] = b->pl.win.b;
            memcpy(g_dg.abox, v, sizeof v);
            g_dg.abox_pair = g_set_pair;          /* extension D6fSc */
            g_dg.abox_d6fsd[0] = g_set_src;       /* extension D6fSd */
            g_dg.abox_d6fsd[1] = mc[2];
            g_dg.abox_d6fsd[2] = mc[2] ? b->dx : 0;
            g_dg.abox_d6fsd[3] = mc[2] ? b->dy : 0;
            g_dg.abox_d6fsd[4] = mc[0];
            g_dg.abox_d6fsd[5] = mc[1];
            g_dg.abox_d6fsd[6] = b->pl.cw;
            g_dg.abox_d6fsd[7] = b->pl.ch;
        }
    }
}

/* the first command of a popup (its first item that is neither a separator nor a popup), 0 none */
static int first_cmd(uint16_t popup)
{
    int i;
    for (i = 0; i < 64; i++) {
        W16qMenuItem it;
        if (!w16q_menu_item(popup, i, &it)) {
            return 0;
        }
        if ((it.flags & (MF_SEPARATOR_ | MF_POPUP_)) == 0u) {
            return it.id;
        }
    }
    return 0;
}

/* the topmost shown top-level window with a menu (the map window in play; row 121), 0 none */
static uint16_t bar_window(void)
{
    uint16_t h;
    for (h = w16q_wnd_first(w16q_desktop()); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.shown && w.menu != 0u) {
            return h;
        }
    }
    return 0u;
}

/* extension D6fS-a: the open popups that are not hidden (the system menu's): the frame and the two shadow strips of
 * each (user_menutrack.c popup_rects), an A element's exclusions; the count */
int pdos_reskin_popups_shown(PresentRect *excl, int max)
{
    W16qMenu mn;
    int n = 0;
    int i;
    if (w16q_menu_state(&mn) != 1) {
        return 0;
    }
    for (i = 1; i <= mn.depth && i < W16Q_MENU_LEVELS && n + 3 <= max; i++) {
        const W16Rect *f = &mn.lv[i].frame;
        if (pdos_reskin_popup_hidden(i)) {
            continue;
        }
        excl[n].l = f->l;
        excl[n].t = f->t;
        excl[n].r = f->r;
        excl[n].b = f->b;
        excl[n + 1].l = f->r;
        excl[n + 1].t = f->t + PDOS_R_MENU_SHADOW;
        excl[n + 1].r = f->r + PDOS_R_MENU_SHADOW;
        excl[n + 1].b = f->b + PDOS_R_MENU_SHADOW;
        excl[n + 2].l = f->l + PDOS_R_MENU_SHADOW;
        excl[n + 2].t = f->b;
        excl[n + 2].r = f->r;
        excl[n + 2].b = f->b + PDOS_R_MENU_SHADOW;
        n += 3;
    }
    return n;
}

/* the bar (11.2 P24): its model from w16q_menu_bar and w16q_menu_item, its element over the bar rectangle clipped to
 * the window's visible region; drawn again when the model changes.  Extension D6fS-b: the DOS bar (pdos_menu_bar_draw)
 * at scale 2, no title highlighted (ruling H2); the model keeps the Windows titles and the DOS menu of each */
static void bar_update(void)
{
    static PdosRBar m;
    static W16qRgn vis;
    W16Rect items[PDOS_R_BAR_TITLES];
    W16Rect bar;
    PresentRect clip[PDOS_CLIP_MAX];
    PresentRect excl[PDOS_EXCL_MAX];
    uint16_t skip[PDOS_R_COVERS];
    PdosElem e;
    uint16_t hm = 0u;
    uint16_t h = bar_window();
    int nclip = 0;
    int nexcl = 0;
    int nskip;
    int n;
    int i;
    if (h == 0u || (n = w16q_menu_bar(h, &hm, &bar, items, PDOS_R_BAR_TITLES)) <= 0) {
        bar_off();
        return;
    }
    memset(&m, 0, sizeof m);
    m.bar = bar;
    m.n = (int16_t)n;
    for (i = 0; i < n; i++) {
        W16qMenuItem it;
        m.t[i].r = items[i];
        m.t[i].menu = -1;
        if (w16q_menu_item(hm, i, &it) && (it.flags & MF_POPUP_) != 0u) {
            int dm = pdos_menu_of(first_cmd(it.id));   /* extension D6fS-b: the item map's titles */
            m.t[i].menu = (int8_t)(dm >= 0 && dm < PDOS_M_TITLES ? dm : -1);
        }
    }
    memset(clip, 0, sizeof clip);
    memset(excl, 0, sizeof excl);
    /* extension D6fS-a: the region without the windows and popups the DOS graphics hide; a popup that is not hidden
       (the system menu's) excluded */
    nskip = pdos_reskin_hidden_wnds(skip, PDOS_R_COVERS);
    nexcl = pdos_reskin_popups_shown(excl, PDOS_EXCL_MAX);
    if (w16q_wnd_vis_skip(h, skip, nskip, &vis) == 0) {
        for (i = 0; i < vis.n && i < W16_RGN_MAX; i++) {
            PresentRect c;
            c.l = vis.r[i].l > bar.l ? vis.r[i].l : bar.l;
            c.t = vis.r[i].t > bar.t ? vis.r[i].t : bar.t;
            c.r = vis.r[i].r < bar.r ? vis.r[i].r : bar.r;
            c.b = vis.r[i].b < bar.b ? vis.r[i].b : bar.b;
            if (c.r > c.l && c.b > c.t) {
                if (nclip == PDOS_CLIP_MAX) {
                    pdos_diag_note(PDOS_DIAG_ELEM_FULL);   /* the rest of the bar left to the core frame */
                    break;
                }
                clip[nclip++] = c;
            }
        }
    }
    if (!g_bar.on || g_bar.hwnd != h || memcmp(&m, &g_bar.m, sizeof m) != 0) {
        if (pdos_menu_bar_draw(&g_bar.s, (int32_t)bar.r - bar.l, (int32_t)bar.b - bar.t) != 0) {
            bar_off();                           /* extension D6fS-b: the DOS bar (no DOS data: no bar element) */
            return;
        }
        g_dg.bar_draws++;
        memcpy(&g_bar.m, &m, sizeof m);
    } else if (g_bar.nclip == nclip && memcmp(clip, g_bar.clip, sizeof clip) == 0 && g_bar.nexcl == nexcl &&
               memcmp(excl, g_bar.excl, sizeof excl) == 0) {
        return;                                  /* nothing changed */
    }
    memset(&e, 0, sizeof e);
    e.id = PDOS_R_BAR_ID;
    e.canvas = PDOS_CV_A;
    e.s = &g_bar.s;
    e.x = bar.l;
    e.y = bar.t;
    e.k = 2u;                                     /* extension D6fS-b: the DOS bar at 2x (Choice B15's scale 1
                                                     reversed) */
    e.opaque = 1u;
    e.visible = (uint8_t)(nclip > 0);            /* nclip 0 would be unclipped: a covered bar is not shown */
    e.nclip = nclip;
    for (i = 0; i < nclip; i++) {
        e.clip[i] = clip[i];
    }
    e.nexcl = nexcl;                              /* extension D6fS-a */
    for (i = 0; i < nexcl; i++) {
        e.excl[i] = excl[i];
    }
    if (pdos_compose_elem_set(&e) != 0) {
        bar_off();
        return;
    }
    g_bar.on = 1u;
    g_bar.hwnd = h;
    g_bar.nclip = nclip;
    memcpy(g_bar.clip, clip, sizeof clip);
    g_bar.nexcl = nexcl;
    memcpy(g_bar.excl, excl, sizeof excl);
}

/* a drop-down's row from a core item: the folded display text (its '&' marks kept for pdos_r_spec_row) and, after
 * a tab, a space and the accelerator in colour 15 (Choice D6f-3, the DOS ORDERS rows' key form) */
static size_t core_row_text(const W16qMenuItem *it, uint8_t *out, size_t cap)
{
    size_t tab = 0u;
    size_t n;
    while (it->raw[tab] != '\0' && it->raw[tab] != '\t') {
        tab++;
    }
    n = pdos_fold((const uint8_t *)it->raw, tab, out, cap - 1u);
    if (it->raw[tab] == '\t' && it->raw[tab + 1u] != '\0' && n + 3u < cap) {
        out[n++] = (uint8_t)' ';
        out[n++] = (uint8_t)(CH_COLOUR | BAR_TITLE);
        n += pdos_fold((const uint8_t *)it->raw + tab + 1u, strlen(it->raw + tab + 1u), out + n, cap - 1u - n);
    }
    out[n] = 0u;
    return n;
}

/* extension D6fS-b: the bar menu of the bar's window, 0 none */
static uint16_t bar_menu(void)
{
    W16Rect items[PDOS_R_BAR_TITLES];
    W16Rect bar;
    uint16_t hm = 0u;
    uint16_t h = bar_window();
    return h != 0u && w16q_menu_bar(h, &hm, &bar, items, PDOS_R_BAR_TITLES) > 0 ? hm : 0u;
}

/* extension D6fS-b: the item of hmenu (depth-first through its popups when `deep`) for cmd: a command id, or
 * PDOS_M_POPUP | c for the popup item whose popup's first command is c.  1 with the item and its position */
static int item_of(uint16_t hmenu, unsigned cmd, int deep, W16qMenuItem *out, int *pos, int depth)
{
    int i;
    for (i = 0; i < 64 && depth <= 4; i++) {
        if (!w16q_menu_item(hmenu, i, out)) {
            return 0;
        }
        if ((out->flags & MF_SEPARATOR_) != 0u) {
            continue;
        }
        if ((out->flags & MF_POPUP_) != 0u) {
            uint16_t sub = out->id;
            if ((cmd & PDOS_M_POPUP) != 0u && (unsigned)first_cmd(sub) == (cmd & ~PDOS_M_POPUP)) {
                *pos = i;
                return 1;
            }
            if (deep && item_of(sub, cmd, deep, out, pos, depth + 1)) {
                return 1;
            }
        } else if ((cmd & PDOS_M_POPUP) == 0u && (unsigned)out->id == cmd) {
            *pos = i;
            return 1;
        }
    }
    return 0;
}

#define VA_MESSAGE_PICTURE 0x14180006u          /* extension D7g: g_messagePicture (core/gen/civ_layout.h) */
static uint32_t rd_core(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

/* extension D6fS-b: what the DOS menus read (pdos_menu.h): the core's memory for the active unit of the DOS blink's
 * call (BlinkActiveUnitUntilInput's civ and unit: the DOS main loop's unit, R:1C84:0000's arguments), the '^' marks
 * from the Options popup's checked items (105 + row) and the water from the Irrigation item's state (UpdateOrdersMenu
 * enables 304 for irrigation by water, DOS's R:0403:3FD0) */
static void menu_facts(PdosMenuFacts *f)
{
    const PdosUb *u = pdos_ub();
    uint16_t hm = bar_menu();
    W16qMenuItem it;
    int pos = 0;
    int i;
    int active = u->active && u->unit >= 0 && u->unit < PDOS_UB_EOT;
    (void)pdos_menu_facts_read(f, rd_core, active ? u->civ : -1, active ? u->unit : -1);
    for (i = 0; i < 8 && hm != 0u; i++) {
        if (item_of(hm, 105u + (unsigned)i, 1, &it, &pos, 0) && (it.flags & MF_CHECKED_) != 0u) {
            f->options |= (uint8_t)(1u << i);
        }
    }
    if (hm != 0u && item_of(hm, 304u, 1, &it, &pos, 0) && (it.flags & (MF_GRAYED_ | MF_DISABLED_)) == 0u) {
        f->water = 1u;
    }
}

/* extension D6fS-b: each DOS row's Windows item in popup hm (the item map): its rectangle and position; a grayed item
 * is marked PDOS_R_CMD_GRAYED (the core cannot choose it now: the row does nothing, R:1D05:0377's disabled case);
 * a row whose command the popup does not have keeps no rectangle (as a row without a command) */
static void map_rows(PdosRSpec *s, uint16_t hm)
{
    int r;
    for (r = 0; r < s->nrows; r++) {
        W16qMenuItem it;
        int pos = 0;
        if (s->cmd[r] == PDOS_M_GAP || !item_of(hm, s->cmd[r], 0, &it, &pos, 0) || !it.has_rect) {
            continue;
        }
        s->ctl_rect[r] = it.rect;
        s->item[r] = (int16_t)pos;
        if ((it.flags & (MF_GRAYED_ | MF_DISABLED_)) != 0u) {
            s->cmd[r] = (uint16_t)(s->cmd[r] | PDOS_R_CMD_GRAYED);
        }
    }
}

/* one drop-down (11.2): popup level k of the menu loop as a DOS menu box on the A canvas.  Extension D6fS-b: a DOS
 * menu's popup (GAME, Options, ORDERS, ADVISORS, WORLD, CIVILOPEDIA) is the DOS box of pdos_menu_spec at its DOS
 * place (the bar's top-left + 2 x the DOS position); Edit, City and Help keep the core's items at the popup's place.
 * A new popup's highlight is the DOS opening's (ruling H2): row 0 (R:1D05:006F), or none for level 1 opened by the
 * mouse (the DOS box's mouse code runs before its first highlight while the button is down: the press on the bar is
 * outside the box, -1); then it moves only by pdos_r_select (the view, pdos_reskin_menu_mouse).  1 when the level is
 * the DOS box's (drawn, or no box for ORDERS without a unit), 0 when nothing was drawn */
static int drop_build(int k, const W16qMenu *ms)
{
    static PdosRSpec s;
    uint8_t buf[PDOS_R_LINE];
    PdosRPlace pl;
    uint16_t hm = ms->lv[k].hmenu;
    uint16_t id = (uint16_t)(PDOS_R_DROP_ID + (unsigned)k);
    const RBox *old = find(id);
    int menu = pdos_menu_of(first_cmd(hm));
    int fresh = g_h2.hmenu[k] != hm || old == NULL;
    int n = -1;
    int32_t cw = 0;
    int32_t ch = 0;
    int i;
    pdos_r_spec_init(&s, id, PDOS_RK_DROP, 0, 0);
    if (menu >= 0) {
        PdosMenuFacts f;
        menu_facts(&f);
        n = pdos_menu_spec(menu, &f, &s);
        if (n < 0) {
            pdos_r_spec_init(&s, id, PDOS_RK_DROP, 0, 0);   /* no DOS data: the core's items */
            menu = -1;
        } else {
            map_rows(&s, hm);
        }
    }
    if (menu < 0) {
        for (i = 0; i < ms->lv[k].n; i++) {
            W16qMenuItem it;
            int row;
            int dis;
            if (!w16q_menu_item(hm, i, &it)) {
                break;
            }
            dis = (it.flags & (MF_GRAYED_ | MF_DISABLED_ | MF_SEPARATOR_)) != 0u;
            if ((it.flags & MF_SEPARATOR_) != 0u) {
                row = pdos_r_spec_row(&s, (const uint8_t *)"", 0u, 0, 0u, &it.rect, i, 1);   /* an empty row */
                if (row >= 0) {
                    s.cmd[row] = PDOS_M_GAP;
                }
            } else {
                size_t len = core_row_text(&it, buf, sizeof buf);
                row = pdos_r_spec_row(&s, buf, len, 0, 0u, it.has_rect ? &it.rect : NULL, i, dis);
                if (row >= 0) {
                    s.cmd[row] = (it.flags & MF_POPUP_) != 0u ? (uint16_t)(PDOS_M_POPUP | (unsigned)first_cmd(it.id))
                                                              : it.id;
                }
            }
            if (row >= 0 && row < 16 && (it.flags & MF_CHECKED_) != 0u) {
                s.marks |= 1u << row;            /* OPEN OB5: the DOS mark '^' (R:1D05:0939..0951) */
            }
            if (row < 0) {
                break;
            }
        }
        n = s.nrows;
    }
    if (fresh) {
        int cur = k == 1 && ms->mouse ? -1 : 0;   /* ruling H2: the DOS box's opening (R:1D05:006F, 016A..01D9) */
        g_h2.hmenu[k] = hm;
        s.sel = (int8_t)(cur < s.nrows ? cur : -1);
    } else {
        s.sel = old->spec.sel;                    /* the DOS highlight moves only by the view and the mouse */
    }
    if (k == 2 && g_h2.reopen == 2u) {
        g_h2.reopen = 0u;                         /* ruling 4: the Options popup is open again (a later loop) */
    }
    /* extension D6fS-a: no least size (Choice D6f-2 reversed): the drop-down is as large as its content and its popup
       is hidden by its cover (drops_update) */
    memset(&pl, 0, sizeof pl);
    (void)w16q_screen(&cw, &ch);
    pl.x = ms->lv[k].frame.l;
    pl.y = ms->lv[k].frame.t;
    if (menu >= 0) {
        pl.x = (int32_t)ms->bar.l + 2 * (int32_t)s.x;   /* extension D6fS-b: the DOS place (R:1C84:00C0..07C5) */
        pl.y = (int32_t)ms->bar.t + 2 * (int32_t)s.y;
    }
    pl.cw = cw;
    pl.ch = ch;
    pl.win.l = ms->lv[k].frame.l;                 /* extension D6fS-b: the Windows popup (its top-left: on no item) */
    pl.win.t = ms->lv[k].frame.t;
    pl.win.r = ms->lv[k].frame.r;
    pl.win.b = ms->lv[k].frame.b;
    if (k == 1 || k == 2) {
        g_dg.popup[k - 1][0] = ms->lv[k].frame.l;          /* extension D6fS-a */
        g_dg.popup[k - 1][1] = ms->lv[k].frame.t;
        g_dg.popup[k - 1][2] = ms->lv[k].frame.r + PDOS_R_MENU_SHADOW;
        g_dg.popup[k - 1][3] = ms->lv[k].frame.b + PDOS_R_MENU_SHADOW;
    }
    if (n == 0 && s.nhdr == 0) {
        pdos_r_remove(id);                        /* ORDERS without a unit: no DOS box (R:1C84:01E0..01F0) */
        return 1;
    }
    if (pdos_r_set_at(&s, &pl) != 0) {
        return 0;
    }
    if (k == 1) {
        const RBox *d = find(s.id);
        g_dg.drop_sets++;
        if (d != NULL) {
            int32_t v[11];
            v[0] = d->ax;
            v[1] = d->ay;
            v[2] = pl.win.l;
            v[3] = pl.win.t;
            v[4] = d->box.first_item;
            v[5] = d->box.h;
            v[6] = d->spec.nrows;
            v[7] = d->box.x;
            v[8] = d->box.right;
            v[9] = 2 * bw(d);
            v[10] = 2 * bh(d);
            memcpy(g_dg.drop, v, sizeof v);
        }
    } else if (k == 2) {
        const RBox *d = find(s.id);
        if (d != NULL) {
            g_dg.drop2[0] = d->ax;                /* extension D6fS-a */
            g_dg.drop2[1] = d->ay;
            g_dg.drop2[2] = 2 * bw(d);
            g_dg.drop2[3] = 2 * bh(d);
        }
    }
    return 1;
}

/* the drop-downs from the menu loop's state (OBS_MENU_TRACK, OPEN, HILITE, CLOSE): one per open popup level but
 * the system menu's (W7) */
/* extension D6fS-a: the cover of popup level k (menu hmenu) whose drop-down is shown: opened with the pixels the menu
 * loop saved under it (w16q_menu_saved: the screen before the popup was drawn), once per popup; a different menu at the
 * level closes the old cover first */
static void popup_cover(int k, uint16_t hmenu, const W16Rect *frame)
{
    W16Rect sr;
    const uint8_t *px = NULL;
    int32_t sw = 0;
    int32_t sh = 0;
    int i;
    for (i = 0; i < PDOS_R_COVERS; i++) {
        const Cover *c = &g_cov[i];
        if (c->used && !c->closing && c->popup && (int)c->key == k) {
            if (c->hmenu == hmenu) {
                return;                           /* covered since it opened */
            }
            pdos_r_cover_close(1, (uint16_t)k, c->hmenu);
        }
    }
    if (w16q_screen(&sw, &sh) == NULL) {
        return;                                   /* extension D6fS-b: drops_update asks only for a DOS box's level */
    }
    pdos_r_cover_palette(w16q_system_rgb());
    if (w16q_menu_saved(k, &sr, &px) && px != NULL) {
        (void)pdos_r_cover_open(1, (uint16_t)k, hmenu, &sr, px, (int32_t)sr.r - sr.l, &sr, sw, sh);
    } else {
        W16Rect r = *frame;                       /* nothing saved (w16 then repaints the area): index 0 under it */
        r.r = (int16_t)(r.r + PDOS_R_MENU_SHADOW);
        r.b = (int16_t)(r.b + PDOS_R_MENU_SHADOW);
        (void)pdos_r_cover_open(1, (uint16_t)k, hmenu, &r, NULL, 0, NULL, sw, sh);
    }
}

static void drops_update(void)
{
    static W16qMenu ms;
    int run = w16q_menu_state(&ms);
    int hold;
    int k;
    if (g_h2.reopen && g_h2.now - g_h2.reopen_t >= REOPEN_HOLD_US) {
        g_h2.reopen = 0u;                         /* extension D6fS-b: no reopening came (ruling 4's hold ends) */
        g_h2.holds_ended++;
    }
    if (g_h2.reopen == 1u && !run) {
        g_h2.reopen = 2u;                         /* the choosing loop has ended: the next one opens the popup */
    }
    hold = g_h2.reopen != 0u;
    for (k = 1; k < W16Q_MENU_LEVELS && k < DROP_LEVELS; k++) {
        if (run && k <= ms.depth && !ms.lv[k].sys && ms.lv[k].hmenu != 0u) {
            if (drop_build(k, &ms)) {
                popup_cover(k, ms.lv[k].hmenu, &ms.lv[k].frame);     /* extension D6fS-a */
            }
        } else {
            if (!hold) {                          /* extension D6fS-b: kept while the Options popup opens again */
                pdos_r_remove((uint16_t)(PDOS_R_DROP_ID + (unsigned)k));
                g_h2.hmenu[k] = 0u;
            }
            pdos_r_cover_close(1, (uint16_t)k, 0u);   /* extension D6fS-a: closing until the screen is put back */
        }
    }
}

/* the mnemonic letter of an item, 0 none ('a'..'z') */
static uint8_t item_letter(const W16qMenuItem *it)
{
    int c;
    if (it->mnemonic < 0 || it->mnemonic >= (int)sizeof it->text) {
        return 0u;
    }
    c = (unsigned char)it->text[it->mnemonic];
    if (c >= 'A' && c <= 'Z') {
        c += 'a' - 'A';
    }
    return (uint8_t)(c >= 'a' && c <= 'z' ? c : 0);
}

/* 1 when item pos is the only item of hmenu with its letter (the w16 menu loop acts on an only match) */
static int only_letter(uint16_t hmenu, int pos, uint8_t c)
{
    int i;
    for (i = 0; i < 64; i++) {
        W16qMenuItem it;
        if (!w16q_menu_item(hmenu, i, &it)) {
            break;
        }
        if (i != pos && (it.flags & MF_SEPARATOR_) == 0u && item_letter(&it) == c) {
            return 0;
        }
    }
    return 1;
}

/* the path to command cmd inside popup hmenu (depth-first): the letters after `at`, the new count, 0 none */
static int path_in(uint16_t hmenu, int cmd, uint8_t *letters, int at, int max, int depth)
{
    int i;
    if (depth > 4 || at >= max) {
        return 0;
    }
    for (i = 0; i < 64; i++) {
        W16qMenuItem it;
        uint8_t c;
        if (!w16q_menu_item(hmenu, i, &it)) {
            break;
        }
        if ((it.flags & MF_SEPARATOR_) != 0u) {
            continue;
        }
        c = item_letter(&it);
        if ((it.flags & MF_POPUP_) != 0u) {
            int n;
            if (c == 0u || !only_letter(hmenu, i, c)) {
                continue;
            }
            letters[at] = c;
            n = path_in(it.id, cmd, letters, at + 1, max, depth + 1);
            if (n > 0) {
                return n;
            }
        } else if ((int)it.id == cmd) {
            if (c == 0u || !only_letter(hmenu, i, c) || (it.flags & (MF_GRAYED_ | MF_DISABLED_)) != 0u) {
                return 0;
            }
            letters[at] = c;
            return at + 1;
        }
    }
    return 0;
}

/* extension D6fSd: a MenuZ call's section outcome at its end (presentation-diag's preskin2) */
static void sect_commit(const MzCall *m)
{
    if (m->sect_out == 1u) {
        if (g_dg.mz_sect[0] < (int32_t)(sizeof g_dg.mz_seq / sizeof g_dg.mz_seq[0])) {
            g_dg.mz_seq[g_dg.mz_sect[0]] = m->sect_hash;
        }
        g_dg.mz_sect[0]++;
        g_dg.mz_sect[2] += m->sect_miss;
    } else if (m->sect_out == 2u) {
        if (g_dg.mz_sect[1] < (int32_t)(sizeof g_dg.mz_fseq / sizeof g_dg.mz_fseq[0])) {
            g_dg.mz_fseq[g_dg.mz_sect[1]] = m->sect_hash;
        }
        g_dg.mz_sect[1]++;
    }
}

/* extension D7g: dialog 145's Help button (control 102) shown and enabled: DGROUP:2FA0's help line */
static int help_shown(uint16_t dlg)
{
    uint16_t h;
    for (h = w16q_wnd_first(dlg); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == ID_HELP) {
            return w.shown && w.enabled;
        }
    }
    return 0;
}

/* extension D7g: a MenuZ box of dialogs 136 and 145 takes the core's g_messagePicture as its header (SCENES-PLAY 0.2's
 * shared numbering), dialog 145 the help line while its Help button is enabled (R:0ADE:1C5E); the research choice and
 * the recommendation their DOS font and their DOS place on the N canvas (on the A canvas D6fSd's rule placed them by
 * their calls' x, y, the same values; extension D7g2: the research choice centred on its Windows window, the
 * recommendation at the Status window (AT_STATUS, D7g3); pdos_reskin.h; `names` the recommendation's names, -1 unpaired: the
 * core's lines then) */
static void science_spec(const MzCall *m, PdosRSpec *s, int names)
{
    if (m->tmpl == TMPL_PLAIN || m->tmpl == TMPL_HELP) {
        s->header = m->pair == PDOS_R_PAIR_ADVICE ? 0u : m->picture;   /* DOS's 2F9E is -1 there (R:0ADE:1A18) */
        s->help = (uint8_t)(m->tmpl == TMPL_HELP && help_shown(m->dlg));
    }
    if (m->pair == PDOS_R_PAIR_SCIENCE) {
        s->x = PDOS_R_SCIENCE_X;                  /* R:0ADE:1C64..1C70: R:0238:0008(BA06, 50h, 40h) */
        s->y = PDOS_R_SCIENCE_Y;
    } else if (m->pair == PDOS_R_PAIR_ADVICE) {
        int n = names;
        size_t i;
        if (n < 0) {
            for (n = 0, i = 0u; i < sizeof m->text && m->text[i] != '\0'; i++) {
                n += m->text[i] == '\r';         /* unpaired: the core's names, one '\r' each */
            }
        }
        s->font = PDOS_R_ADVICE_FONT;             /* R:0ADE:1B08..1B0C */
        s->x = PDOS_R_ADVICE_X;                   /* R:0ADE:1B17..1B2C: R:0238:0008(BA06, 8, 0A8h - 8 n) */
        s->y = (int16_t)(PDOS_R_ADVICE_Y - 8 * n);
    }
}

/* the MenuZ box (11.2): the title segment, the item controls by id (the user's rule of 2026-10-16: no Go Back or
 * Cancel row) */
static void menu_build(MzCall *m)
{
    static PdosRSpec s;
    static W16qWnd iw[WM_MZ_ITEMS];
    uint16_t item[WM_MZ_ITEMS];
    uint16_t h;
    int16_t x = m->x;
    int16_t y = m->y;
    size_t tn = 0u;
    int k;
    int last = -1;
    static PdosRPair pt;
    const char *core_row[WM_MZ_ITEMS];
    int nrow = 0;
    int paired;
    int pairing;
    int names = -1;                               /* extension D7g: the recommendation's names (its DOS place) */
    int anch;
    memset(item, 0, sizeof item);
    anch = anchor_of(m->dlg, &x, &y);
    if (!anch && m->dos) {
        x = m->dx;                                /* extension D7g2: on the N canvas without a renderer's anchor, DOS's
                                                     place (the city screen's sale question: R:0D12:5834's
                                                     R:1D05:0018(text, 128, 80); ShowTextDialog 1030:628C's) */
        y = m->dy;
    }
    pdos_r_spec_init(&s, m->dlg, PDOS_RK_MENU, x, y);
    {
        int lf;
        if (pdos_leader_box_font(&lf)) {          /* extension D7k: the audience's port font, 8-pixel lines */
            s.font = (uint8_t)lf;
            s.h8 = 1u;
        }
        if (m->tmpl == PDOS_R_TMPL_LEADER && pdos_leader_box_place(m->dlg, &s.x, &s.y)) {
            s.at_place = 1u;                      /* extension D7k: the leader message at DOS's (36, 139) */
        }
    }
    while (tn < sizeof m->text && m->text[tn] != '\0' && m->text[tn] != '_') {
        tn++;                                     /* SplitMenuText 1220:0032: the title ends at '_' */
    }
    for (h = w16q_wnd_first(m->dlg); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (!w16q_wnd(h, &w)) {
            continue;
        }
        if (w.id >= ID_MZ_ITEM0 && w.id < ID_MZ_ITEM0 + WM_MZ_ITEMS) {
            k = (int)(w.id - ID_MZ_ITEM0);
            item[k] = h;
            iw[k] = w;
            last = k > last ? k : last;
        }
    }
    for (k = 0; k <= last; k++) {
        if (item[k] != 0u) {
            core_row[nrow++] = iw[k].text;
        }
    }
    /* extension D6fSc: a named box shows DOS's own text (its breaks, words and capitals; the core's numbers in its
       slots), any other box the core's text by DOS's line rule.  Extension D6fSd: a box showing a text the core loaded
       by name shows the DOS section of that name (before D6fSc's REV pairing, which gives the same text); the
       leader message (D7k's box) too, in the leader font */
    if (nrow == 0 && m->sect_out == 1u && m->sect_rows > 0) {
        m->dirty = 0u;                            /* extension D6fSd: its items gone before MenuZ returns (a box on the
                                                     N canvas stays until then): DOS's text kept, not the core's */
        return;
    }
    if (m->rows_only) {
        if (nrow < m->rows_max) {
            m->dirty = 0u;                        /* extension D7i: its items going: the box stays drawn whole with
                                                     its dialog, as DOS's page 0 keeps the quiz's answers
                                                     (O16:0442..04F2) */
            return;
        }
        m->rows_max = (int8_t)nrow;
    }
    paired = 0;
    pairing = PDOS_R_PAIR_NONE;
    g_set_src = 0;
    if (m->rows_only) {
        tn = 0u;                                  /* extension D7i: no header line (pdos_reskin_rows_only) */
    } else if (m->pair == PDOS_R_PAIR_SCIENCE || m->pair == PDOS_R_PAIR_ADVICE) {   /* extension D7g: the research choice,
                                                                            the recommendation */
        paired = m->pair == PDOS_R_PAIR_SCIENCE ? nrow > 0 && pdos_r_science_text(m->text, tn, core_row, nrow, &pt)
                                                : nrow == 0 && pdos_r_advice_text(m->text, tn, &pt, &names);
        pairing = paired ? m->pair : PDOS_R_PAIR_NONE;
    } else if (m->pair == PDOS_R_PAIR_SALE) {     /* extension D7g2: the sale question */
        paired = pdos_r_sale_text(m->text, tn, core_row, nrow, &pt);
        pairing = paired ? m->pair : PDOS_R_PAIR_NONE;
    } else if (m->src_n > 0u && (m->pair == PDOS_R_PAIR_NONE || m->pair == PDOS_R_PAIR_REV)) {
        size_t all = m->src_n;
        while (all < sizeof m->text && m->text[all] != '\0') {
            all++;
        }
        if (memchr(m->text + m->src_n, '_', all - m->src_n) == NULL &&
            pdos_r_pair_section(&m->src, (const uint8_t *)m->text + m->src_n, all - m->src_n, nrow, &pt)) {
            paired = 1;                           /* the core's suffix (no further items) on its own line */
            pairing = PDOS_R_PAIR_SECTION;
            g_set_src = src_hash(m->src.name);
        }
    }
    if (!paired && m->pair != PDOS_R_PAIR_NONE && m->pair != PDOS_R_PAIR_SCIENCE && m->pair != PDOS_R_PAIR_ADVICE &&
        m->pair != PDOS_R_PAIR_SALE && nrow > 0 && pdos_r_pair_text(m->pair, core_row, nrow, &pt)) {
        paired = 1;
        pairing = m->pair;
    }
    science_spec(m, &s, names);                   /* extension D7g: font, header, help line, N place */
    if (paired) {
        (void)pdos_r_spec_dos_lines(&s, pt.hdr, pt.nhdr, 0);
    } else if (tn > 0u) {
        (void)pdos_r_spec_dos_lines(&s, (const uint8_t *)m->text, tn, 1);
    }
    nrow = 0;
    for (k = 0; k <= last; k++) {
        if (item[k] != 0u) {
            static uint8_t drow[PDOS_R_LINE];
            size_t dn = 0u;
            if (m->rows_only && g_rows_fn != NULL) {
                dn = g_rows_fn(iw[k].text, strlen(iw[k].text), drow, sizeof drow);   /* extension D7i */
            }
            if (paired) {
                (void)pdos_r_spec_row(&s, pt.row[nrow], strlen((const char *)pt.row[nrow]), 0, item[k], &iw[k].wr, k,
                                      !iw[k].enabled);
            } else if (dn > 0u) {
                (void)pdos_r_spec_row(&s, drow, dn, 0, item[k], &iw[k].wr, k, !iw[k].enabled);
            } else {
                (void)pdos_r_spec_row(&s, (const uint8_t *)iw[k].text, strlen(iw[k].text), 1, item[k], &iw[k].wr,
                                      k, !iw[k].enabled);
            }
            nrow++;
        }
    }
    s.sel = m->sel;
    m->dirty = 0u;
    if (s.nrows == 0 && s.nhdr == 0) {
        pdos_r_remove(m->dlg);
        return;
    }
    /* extension D6fSd: the call's outcome (sect_commit), from its build with the most rows */
    if (m->src_n > 0u && (m->sect_out == 0u || nrow >= m->sect_rows)) {
        m->sect_rows = (int8_t)nrow;
        m->sect_hash = src_hash(m->src.name);
        m->sect_out = pairing == PDOS_R_PAIR_SECTION ? 1u : 2u;
        m->sect_miss = 0;
        if (m->sect_out == 1u) {
            m->sect_miss = pdos_r_glyph_missing(pt.hdr, (size_t)pt.nhdr, (int)s.font);
            for (k = 0; k < nrow; k++) {
                m->sect_miss += pdos_r_glyph_missing(pt.row[k], sizeof pt.row[k], (int)s.font);
            }
        }
    }
    g_set_pair = paired ? pairing : PDOS_R_PAIR_NONE;
    /* extension D6fSd; extension D7g2: the recommendation's own place; extension D7g3: at the Status window, its
       width (at_status) */
    g_set_dos.on = (uint8_t)(m->dos && m->pair == PDOS_R_PAIR_ADVICE ? AT_STATUS : m->dos);
    if (g_set_dos.on == AT_STATUS) {
        PdosRPlace sp;
        memset(&sp, 0, sizeof sp);
        (void)at_status(&sp, &s.fix_w);
    }
    g_set_dos.x = m->dx;
    g_set_dos.y = m->dy;
    if (s.header > PDOS_MENUBOX_HEADER(2)) {
        (void)pdos_report_portraits();            /* extension D7g: the government's portraits at use (D7a) */
    }
    set_generic(&s, m->tmpl);                     /* extension D6f: dialogs 136 and 145 on the A canvas in play */
    {                                             /* extension D7g2: the last generic MenuZ box on N (preskin2) */
        const RBox *nb = find(m->dlg);
        if (nb != NULL && nb->canvas == PDOS_CV_N) {
            if (!anch && m->dos && g_dg.nbox[0] != (int32_t)m->dlg) {
                g_dg.nbox[5]++;
            }
            g_dg.nbox[0] = m->dlg;
            g_dg.nbox[1] = nb->box.x;
            g_dg.nbox[2] = nb->box.y;
            g_dg.nbox[3] = m->dos;
            g_dg.nbox[4] = anch;
        }
    }
    if (s.at_place) {                             /* extension D7k: the leader message's layout (the diag line) */
        const PdosMenuBox *lb = pdos_r_box(m->dlg);
        if (lb != NULL) {
            pdos_leader_note_box(lb->x, lb->y, lb->first_item, s.nrows, lb->h, s.font);
        }
    }
    g_dg.mz_d6fsd[0] = m->dlg;                    /* extension D6fSd: on either canvas (a scene's N box too) */
    g_dg.mz_d6fsd[1] = g_set_pair;
    g_dg.mz_d6fsd[2] = g_set_src;
}

/* the message box (11.2, B4): its record at the show, its place by L(d) of its top-left (11.3) */
static void msgbox_build(uint16_t hwnd)
{
    static W16qMsgBox mb;
    static PdosRSpec s;
    W16Rect br[3];
    W16qWnd w;
    W16qWnd de;
    int16_t x = 0;
    int16_t y = 0;
    int k;
    if (!w16q_wnd(hwnd, &w) || !w16q_msgbox(hwnd, &mb)) {
        return;
    }
    memset(br, 0, sizeof br);
    for (k = 0; k < mb.nbtn && k < 3; k++) {
        W16qWnd bw;
        if (mb.btn[k].hwnd != 0u && w16q_wnd(mb.btn[k].hwnd, &bw)) {
            br[k] = bw.wr;
        }
    }
    if (w16q_wnd(w16q_desktop(), &de)) {
        int32_t dw = (int32_t)de.cr.r - de.cr.l;
        int32_t dh = (int32_t)de.cr.b - de.cr.t;
        x = (int16_t)pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, (int32_t)w.wr.l - ((int32_t)de.cr.l + (dw - 512) / 2));
        y = (int16_t)pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, (int32_t)w.wr.t - ((int32_t)de.cr.t + (dh - 320) / 2));
    }
    y = (int16_t)(y & ~1);                        /* Choice D5b-5: a message box is framed (y even) */
    (void)anchor_of(hwnd, &x, &y);
    pdos_r_spec_msgbox(&s, &mb, br, x, y);
    g_set_pair = PDOS_R_PAIR_NONE;                /* extension D6fSc */
    g_set_dos.on = 0u;                            /* extension D6fSd: a message box has no DOS place (B16) */
    g_set_src = 0;
    set_generic(&s, 0u);                          /* extension D6f: on the A canvas while the frame is A */
}

static MzCall *mz_of(uint16_t dlg)
{
    int i;
    for (i = g_nmz - 1; i >= 0; i--) {
        if (dlg != 0u && g_mz[i].dlg == dlg) {
            return &g_mz[i];
        }
    }
    return NULL;
}

/* a MenuZ key poll (pdos_seq's mz_polls moved): the innermost call's binding, then its highlight */
static void mz_poll(void)
{
    const PdosCore *c = pdos_seq_core();
    MzCall *m = g_nmz > 0 ? &g_mz[g_nmz - 1] : NULL;
    if (m == NULL || !c->mz_active || c->mz_dlg == 0u) {
        return;
    }
    if (!m->checked) {
        m->checked = 1u;
        /* 11.2: only a MenuZ of a class R row; extension D7k: or the leader message; extension D7f: not one
           pdos_rdlg shows (the buy question); extension D7i: or the rows-only call (the quiz's answers, a MenuZ in
           the N scene's own dialog) */
        m->dlg = (bound_to_r(c->mz_dlg, &m->tmpl) || leader_box(c->mz_dlg, &m->tmpl) || m->rows_only) &&
                         !pdos_rdlg_owns(c->mz_dlg)
                     ? c->mz_dlg : 0u;
        m->core_sel = -1;
        m->sel = c->mz_sel;
        m->open_sel = (int8_t)(c->mz_sel >= 0 && c->mz_sel < 127 ? c->mz_sel : -1);   /* O1 */
        m->dirty = 1u;
        if (m->dlg != 0u && m->pair == PDOS_R_PAIR_ADVICE) {
            pdos_r_advice_shown(&g_adv, m->dlg);  /* extension D7g: the dismissal is due from now */
        }
    }
    if (m->dlg == 0u || m->dlg != c->mz_dlg) {
        return;
    }
    if (c->mz_sel != m->core_sel) {
        m->core_sel = c->mz_sel;
        m->sel = c->mz_sel;                       /* the core's selection moved: the box follows */
        if (!m->dirty && !pdos_r_select(m->dlg, m->sel)) {
            m->dirty = 1u;
        }
    }
}

/* the boxes whose content changed are drawn again; a frameless box over a page 0 that changed too */
static void flush(void)
{
    int i;
    /* MODERN-44 (audit F5): no menu call and no frameless box: the loops below do nothing.  The verify mode runs them
     * and counts a used frameless box that g_flmask does not show */
#if PDOS_OBS44
    if (g_nmz == 0 && g_flmask == 0u) {
        if (!pdos_obs44_verify()) {
            return;
        }
        for (i = 0; i < PDOS_R_BOXES; i++) {
            obs_verify_note(OBS_VFY_RESKIN, g_box[i].used && g_box[i].frameless);
        }
    }
#endif
    for (i = 0; i < g_nmz; i++) {
        if (g_mz[i].dlg != 0u && g_mz[i].dirty) {
            menu_build(&g_mz[i]);
        }
    }
    for (i = 0; i < PDOS_R_BOXES; i++) {
        RBox *b = &g_box[i];
        if (b->used && b->frameless && b->p0_gen != pdos_mn()->page[0].gen) {
            (void)draw(b, 0);
        }
    }
}

/* extension D6fS-a: a window's cover from its show (pdos_reskin.h): the screen under its rectangle now, before its
 * first drawing (OBS_WND_SHOW precedes its invalidation, user_wnd.c show_sequence) */
static void wnd_cover(const W16qWnd *w)
{
    int32_t sw = 0;
    int32_t sh = 0;
    const uint8_t *scr = w16q_screen(&sw, &sh);
    W16Rect all;
    if (scr == NULL || w->hwnd == 0u) {
        return;
    }
    all.l = 0;
    all.t = 0;
    all.r = (int16_t)sw;
    all.b = (int16_t)sh;
    pdos_r_cover_palette(w16q_system_rgb());
    (void)pdos_r_cover_open(0, w->hwnd, 0u, &w->wr, scr, sw, &all, sw, sh);
}

/* extension D7g: the recommendation's box re-keyed as the held picture PDOS_R_HELD_ID (its window may be reused):
 * the same surface at the same place, no menu (PDOS_RK_BUILT), no point (pdos_r_hit), not placed again */
static void hold(RBox *b)
{
    RBox *old = find(PDOS_R_HELD_ID);
    if (old != NULL && old != b) {
        drop(old);
    }
    if (b == NULL) {
        return;
    }
    pdos_compose_elem_remove(b->spec.id, b->canvas == PDOS_CV_A ? PDOS_CV_A : PDOS_CV_N);
    b->spec.id = PDOS_R_HELD_ID;
    b->spec.kind = PDOS_RK_BUILT;
    b->held = 1u;
    b->aable = 0u;
    if (b->canvas == PDOS_CV_A) {
        (void)elem_put_a(b);
        g_dg.held[0] = b->ax;                     /* extension D7g2: the diagnostics */
        g_dg.held[1] = b->ay;
        g_dg.held[2] = 2 * bw(b);
        g_dg.held[3] = 2 * bh(b);
    } else {
        (void)draw(b, 0);
    }
}

/* extension D6fS-a: an item control (ids 500 + k) of a MenuZ box of dialog 136 or 145 destroyed: the box closes now
 * (DOS closes its box at once); its call is not drawn again.  MenuZ destroys its items before its dialog goes, which
 * otherwise left a frame of the box without its rows (the D6 gate's harness, frame 663 of the close-flash run) */
static void item_gone(uint16_t h)
{
    W16qWnd w;
    RBox *pb;
    int i;
    if (!w16q_wnd(h, &w) || w.id < ID_MZ_ITEM0 || w.id >= ID_MZ_ITEM0 + WM_MZ_ITEMS) {
        return;
    }
    pb = find(w.parent);
    if (pb == NULL || pb->spec.kind != PDOS_RK_MENU || !pb->aable) {
        return;
    }
    drop(pb);
    for (i = 0; i < g_nmz; i++) {
        if (g_mz[i].dlg == w.parent) {
            g_mz[i].dlg = 0u;
        }
    }
}

/* a child or the window of a MenuZ box changed (11.1: an event names its window or a child) */
static void menu_touch(uint16_t hwnd)
{
    W16qWnd w;
    MzCall *m = mz_of(hwnd);
    if (m == NULL && g_nmz > 0 && w16q_wnd(hwnd, &w)) {
        m = mz_of(w.parent);
    }
    if (m != NULL) {
        m->dirty = 1u;
    }
}
#endif

void pdos_reskin_on_event(const struct ObsEvent *e)
{
#if CIV_OBSERVER
    RBox *b;
    int i;
    g_h2.now = e->t_us;                           /* extension D6fS-b */
    switch (e->type) {
    case OBS_WND_SHOW: {
        W16qWnd w;
        uint16_t tmpl = 0u;
        int known = w16q_wnd(e->hwnd, &w);       /* extension D6fS-a: w read below only when known */
        if (g_h2.reopen) {
            g_h2.reopen = 0u;                     /* extension D6fS-b: a window shows, no reopening (ruling 4) */
            g_h2.holds_ended++;
            drops_update();
        }
        if (known && strcmp(w.cls, "#MsgBox") == 0) {
            wnd_cover(&w);                        /* extension D6fS-a: hidden from its show */
            msgbox_build(e->hwnd);                /* B4: at its show, kept until its destruction */
        } else {
            if (known && w.hwnd == e->hwnd && bound_to_r(e->hwnd, &tmpl) &&
                (tmpl == TMPL_PLAIN || tmpl == TMPL_HELP)) {
                wnd_cover(&w);                    /* extension D6fS-a: a MenuZ box's dialog, hidden from its show */
            }
            menu_touch(e->hwnd);
        }
        break;
    }
    case OBS_WND_HIDE:
    case OBS_WND_DESTROY:
        if (e->type == OBS_WND_DESTROY) {
            item_gone(e->hwnd);                   /* extension D6fS-a: a MenuZ box closes with its first item */
        }
        b = find(e->hwnd);
        if (pdos_r_advice_closed(&g_adv, e->hwnd, pdos_profile_visible())) {
            hold(b);                              /* extension D7g: DOS's picture stays under the research choice */
        } else if (b != NULL) {
            drop(b);                              /* the box goes with its window */
        }
        for (i = 0; i < g_nmz; i++) {
            if (g_mz[i].dlg == e->hwnd) {
                g_mz[i].dlg = 0u;                 /* not drawn again for this call */
            }
        }
        if (e->type == OBS_WND_DESTROY) {
            pdos_reskin_anchor(e->hwnd, PDOS_R_NOANCHOR, 0);
            if (e->hwnd == g_rdlg_dos.hwnd) {
                memset(&g_rdlg_dos, 0, sizeof g_rdlg_dos);   /* extension D6fSd: D7f's box went */
            }
        } else {
            menu_touch(e->hwnd);
        }
        /* extension D6fS-a: closing until the screen is repainted, the A frame held there from now (the box gone) */
        pdos_r_cover_close(0, e->hwnd, 0u);
        break;
    case OBS_WND_TEXT:
    case OBS_WND_ENABLE:
        menu_touch(e->hwnd);
        break;
    case OBS_MENU_TRACK:                          /* extension D6f: the drop-downs and the bar's highlight */
    case OBS_MENU_OPEN:
    case OBS_MENU_HILITE:
    case OBS_MENU_CLOSE:
        drops_update();
        bar_update();
        break;
    case OBS_FOCUS:
        for (i = 0; i < PDOS_R_BOXES; i++) {
            b = &g_box[i];
            if (b->used && b->spec.kind == PDOS_RK_MSGBOX) {
                int r;
                for (r = 0; r < b->spec.nrows; r++) {
                    if (b->spec.ctl[r] != 0u && b->spec.ctl[r] == e->hwnd) {
                        (void)pdos_r_select(b->spec.id, r);   /* the focused button: Return chooses it */
                    }
                }
            }
        }
        break;
    default:
        break;
    }
    flush();
#else
    (void)e;
#endif
}

void pdos_reskin_on_probe(const struct ObsProbe *p)
{
#if CIV_OBSERVER
    const PdosCore *c = pdos_seq_core();
    g_h2.now = p->t_us;                           /* extension D6fS-b */
    if (p->id == OBS_P_MenuZ && p->phase == OBS_ENTER) {
        MzCall *m;
        if (g_nmz == PDOS_R_BOXES) {
            memmove(&g_mz[0], &g_mz[1], sizeof g_mz[0] * (size_t)(PDOS_R_BOXES - 1));
            g_nmz--;                              /* the outermost call is forgotten */
        }
        m = &g_mz[g_nmz++];
        memset(m, 0, sizeof *m);
        m->x = w16q_arg16(p, 4u);
        m->y = w16q_arg16(p, 5u);
        m->sel = -1;
        m->core_sel = -1;
        m->open_sel = -1;
        m->esc = PDOS_R_ESC_NONE;
        m->pair = PDOS_R_PAIR_NONE;
        if (g_nstd > 0 && !g_std[g_nstd - 1].bound) {
            int k;
            g_std[g_nstd - 1].bound = 1u;         /* O1: ShowTextDialog's own MenuZ call (1220:012D) */
            for (k = 0; k < (int)(sizeof g_esc_site / sizeof g_esc_site[0]); k++) {
                if (g_esc_site[k].site >= 0 && g_esc_site[k].site == g_std[g_nstd - 1].site) {
                    m->esc = g_esc_site[k].kind;
                    m->pair = g_esc_site[k].pair;     /* extension D6fSc */
                }
            }
            if (g_std[g_nstd - 1].ra == PDOS_R_SALE_RA) {
                m->pair = PDOS_R_PAIR_SALE;       /* extension D7g2: the sale question (no call-site row) */
            }
            /* extension D6fSd: ShowTextDialog's x and y are DOS's place; the quit question's (0, 0) its pairing's */
            m->dx = g_std[g_nstd - 1].dx;
            m->dy = g_std[g_nstd - 1].dy;
            m->dos = (uint8_t)(m->dx != 0 || m->dy != 0);
            if (!m->dos && m->pair == PDOS_R_PAIR_QUIT) {
                m->dos = 1u;
                m->dx = PDOS_R_QUIT_X;
                m->dy = PDOS_R_QUIT_Y;
            }
        }
        (void)w16q_strn(w16q_argptr(p, 2u), m->text, (uint32_t)sizeof m->text);
        /* extension D6fSd: the text starts with the text the core loaded last (g_messageText or ShowTextDialog's copy of
           it, RunPalaceImprovement's): its source */
        if (g_src.state == 2u && g_src.file >= 0 && g_src_ntext > 0u && g_src_ntext < sizeof m->text &&
            strncmp(m->text, g_src_text, g_src_ntext) == 0) {
            m->src = g_src;
            m->src_n = (uint16_t)g_src_ntext;
        }
        {
            int16_t pic = -1;                     /* extension D7g: MenuZ 1220:0256 reads it (its header) */
            if (rd_core(VA_MESSAGE_PICTURE, &pic, 2u) == 2u && pic >= 0 && pic < PDOS_MENUBOX_HEADERS) {
                m->picture = PDOS_MENUBOX_HEADER(pic);
            }
        }
        m->rows_only = (uint8_t)(g_rows_ra != 0u && p->ra == g_rows_ra);   /* extension D7i */
        if (m->rows_only) {
            m->src_n = 0u;                        /* its items only: no section text, no header picture */
            m->picture = 0u;
        }
    } else if (p->id == OBS_P_MenuZ && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_MenuZ);
        if (g_nmz > 0) {
            g_nmz--;                              /* the box stays with its dialog (its destruction drops it) */
            sect_commit(&g_mz[g_nmz]);            /* extension D6fSd */
            if (g_mz[g_nmz].dlg != 0u && g_mz[g_nmz].tmpl == PDOS_R_TMPL_LEADER) {
                pdos_r_remove(g_mz[g_nmz].dlg);   /* extension D7k: the leader message goes at its return
                                                     (O6:2572..259A); the leader window stays */
            }
        }
    } else if (p->id == OBS_P_ShowTextDialog && p->phase == OBS_ENTER) {
        if (g_nstd == STD_DEPTH) {
            memmove(&g_std[0], &g_std[1], sizeof g_std[0] * (size_t)(STD_DEPTH - 1));
            g_nstd--;                             /* the outermost call is forgotten */
        }
        g_std[g_nstd].site = p->site;             /* extension D6f (O1) */
        g_std[g_nstd].ra = p->ra;                 /* extension D7g2 */
        g_std[g_nstd].bound = 0u;
        g_std[g_nstd].dx = w16q_arg16(p, 2u);     /* extension D6fSd: the unused x, y (1220:00D2's words 2, 3) */
        g_std[g_nstd].dy = w16q_arg16(p, 3u);
        g_nstd++;
    } else if (p->id == OBS_P_ShowTextDialog && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_ShowTextDialog);
        if (g_nstd > 0) {
            g_nstd--;
        }
        if (pdos_r_advice_std_exit(&g_adv)) {
            pdos_r_remove(PDOS_R_HELD_ID);        /* extension D7g: the research choice returned: both end */
        }
    } else if (p->id == OBS_P_LoadTextResource && p->phase == OBS_ENTER) {
        char prefix[8];
        char name[PDOS_R_SRC_NAME + 1];
        /* extension D6fSd: LoadTextResource 11D0:00E4 (prefix words 0..1, name words 2..3); LoadKingText's "KNG" */
        (void)w16q_strn(w16q_argptr(p, 0u), prefix, (uint32_t)sizeof prefix);
        (void)w16q_strn(w16q_argptr(p, 2u), name, (uint32_t)sizeof name);
        pdos_r_src_load(&g_src, prefix, name);
        g_src_ntext = 0u;
    } else if (p->id == OBS_P_SubstituteTextTokens && p->phase == OBS_EXIT) {
        static uint8_t par[PDOS_R_SRC_TOKENS * PDOS_R_SRC_PAR];
        OBS_AT_EXIT(OBS_P_SubstituteTextTokens);
        /* extension D6fSd: the core's text and token values after the substitution (11D0:022D's exit) */
        if (g_src.state == 1u) {
            memset(par, 0, sizeof par);
            (void)w16q_read((vptr_t)VA_SUBST_PARAMS, par, (uint32_t)sizeof par);
            g_src_ntext = w16q_strn((vptr_t)VA_MESSAGE_TEXT, g_src_text, (uint32_t)sizeof g_src_text);
        } else {
            g_src_ntext = 0u;
        }
        pdos_r_src_tokens(&g_src, par);
    }
    if (c->mz_polls != g_polls) {
        g_polls = c->mz_polls;
        mz_poll();
    }
    flush();
#else
    (void)p;
#endif
}

#if CIV_OBSERVER
/* extension D6fS-b: the DOS highlight of drop-down level k (1 or 2) as presented, logged when it changes */
static void h2_log(int k)
{
    const RBox *d = find((uint16_t)(PDOS_R_DROP_ID + (unsigned)k));
    int v = d == NULL ? 15 : d->spec.sel < 0 ? 0 : d->spec.sel >= 13 ? 14 : d->spec.sel + 1;
    if (v != g_h2.last[k - 1]) {
        g_h2.last[k - 1] = (int16_t)v;
        if (g_h2.nlog[k - 1] < H2_LOG) {
            g_h2.log[k - 1] |= (uint32_t)v << (4u * g_h2.nlog[k - 1]);
        }
        g_h2.nlog[k - 1]++;
    }
}
#endif

/* ---- extension D6f: the profile's and area C's calls for the A canvas -------------------------------------- */
void pdos_reskin_set_windowless(int shown)
{
#if CIV_OBSERVER
    g_wl_shown = shown != 0;                      /* extension D7g3 (pdos_profile.c: present_windowless_showing) */
#else
    (void)shown;
#endif
}

void pdos_reskin_present(void)
{
#if CIV_OBSERVER
    if (g_h2.reopen) {
        drops_update();                           /* extension D6fS-b: the hold's 1 s */
    }
    bar_update();
    place_all();
    h2_log(1);                                    /* extension D6fS-b: diagnostics */
    h2_log(2);
    /* extension D6fS-a: the covers in the core's colours, and the closing ones whose screen is repainted released */
    pdos_r_cover_palette(w16q_system_rgb());
    (void)pdos_r_cover_release(w16q_upd_pending);
#endif
}

int pdos_reskin_drops(void)
{
    int i;
    int n = 0;
    for (i = 0; i < PDOS_R_BOXES; i++) {
        n += g_box[i].used && g_box[i].spec.kind == PDOS_RK_DROP;
    }
    return n;
}

int pdos_reskin_bar_shown(uint16_t *hwnd)
{
    if (hwnd != NULL) {
        *hwnd = g_bar.on ? g_bar.hwnd : 0u;
    }
    return g_bar.on;
}

const PdosRBar *pdos_reskin_bar(int32_t *x, int32_t *y, const PdosSurf **s)
{
    if (x != NULL) {
        *x = g_bar.m.bar.l;
    }
    if (y != NULL) {
        *y = g_bar.m.bar.t;
    }
    if (s != NULL) {
        *s = &g_bar.s;
    }
    return g_bar.on ? &g_bar.m : NULL;
}

/* extension D6fS-a: a screen corner off the bar and every open popup cover (the menu loop's outside) */
static void off_menus(int16_t *mx, int16_t *my)
{
    int32_t sw = g_under.px != NULL ? g_under.w : 640;
    int32_t sh = g_under.px != NULL ? g_under.h : 480;
    int32_t cx[4];
    int32_t cy[4];
    int k;
    int i;
    cx[0] = 0;
    cy[0] = sh - 1;
    cx[1] = sw - 1;
    cy[1] = sh - 1;
    cx[2] = 0;
    cy[2] = 0;
    cx[3] = sw - 1;
    cy[3] = 0;
    for (k = 0; k < 4; k++) {
        int in = g_bar.on && cx[k] >= g_bar.m.bar.l && cx[k] < g_bar.m.bar.r && cy[k] >= g_bar.m.bar.t &&
                 cy[k] < g_bar.m.bar.b;
        for (i = 0; i < PDOS_R_COVERS && !in; i++) {
            const Cover *c = &g_cov[i];
            in = c->used && !c->closing && c->popup && cx[k] >= c->r.l && cx[k] < c->r.r && cy[k] >= c->r.t &&
                 cy[k] < c->r.b;
        }
        if (!in) {
            break;
        }
    }
    if (k == 4) {
        k = 0;
    }
    *mx = (int16_t)cx[k];
    *my = (int16_t)cy[k];
}

/* ---- extension D6fS-b: the DOS menus' mouse, Return and Space (rulings M2 and H2) ---------------------------------- */
/* the deepest drop-down element (the DOS box in its loop): its level, 0 none */
static int drop_deepest(void)
{
    int k;
    for (k = DROP_LEVELS - 1; k >= 1; k--) {
        const RBox *b = find((uint16_t)(PDOS_R_DROP_ID + (unsigned)k));
        if (b != NULL && canvas_of(b) == PDOS_CV_A) {
            return k;
        }
    }
    return 0;
}

/* the drop-down element of level k under an A point: 1 with the row (R:1D05:018A..01BF: -1 the header and the frame)
 * and its disabled bit, 0 off it */
static int drop_at(int k, int32_t x, int32_t y, int *row, int *dis)
{
    const RBox *b = find((uint16_t)(PDOS_R_DROP_ID + (unsigned)k));
    if (b == NULL || canvas_of(b) != PDOS_CV_A || x < b->ax || y < b->ay || x >= b->ax + 2 * bw(b) ||
        y >= b->ay + 2 * bh(b)) {
        return 0;
    }
    *dis = 0;
    *row = pdos_menubox_row(&b->box, (int16_t)((x - b->ax) / 2), (int16_t)((y - b->ay) / 2), dis);
    if (*row >= b->spec.nrows) {
        *row = -1;
    }
    return 1;
}

/* the DOS highlight of the deepest drop-down (a press and a move with the button held: R:1D05:016A..01C8; a disabled
 * row keeps the previous one) */
static void drop_cur(int k, int row, int dis)
{
    const RBox *b = find((uint16_t)(PDOS_R_DROP_ID + (unsigned)k));
    if (b != NULL && !(row >= 0 && dis) && b->spec.sel != row) {
        (void)pdos_r_select(b->spec.id, row);
    }
}

/* the choice of row `row` of drop-down level k (a release on it, or Return or Space with it highlighted): PDOS_R_MC_ITEM
 * with the centre of its Windows item, PDOS_R_MC_END for a row without a command (the loop ends: DOS's blank row,
 * R:1C84:01D4), PDOS_R_MC_NONE for a disabled row or a grayed item; *reopen the command of an Options row */
static int drop_choose(int k, int row, int16_t *mx, int16_t *my, int *reopen)
{
    const RBox *b = find((uint16_t)(PDOS_R_DROP_ID + (unsigned)k));
    const W16Rect *r;
    unsigned c;
    if (b == NULL || row < 0 || row >= b->spec.nrows) {
        return PDOS_R_MC_END;                     /* R:1D05:0337: cur -1 returns -1 */
    }
    if (row < 32 && (b->spec.disabled & (1u << row)) != 0u) {
        return PDOS_R_MC_NONE;                    /* R:1D05:0377: no choice */
    }
    c = b->spec.cmd[row];
    r = &b->spec.ctl_rect[row];
    if ((c & ~(unsigned)PDOS_R_CMD_GRAYED) == PDOS_M_GAP || r->r <= r->l || r->b <= r->t) {
        return PDOS_R_MC_END;
    }
    if ((c & PDOS_R_CMD_GRAYED) != 0u) {
        return PDOS_R_MC_NONE;
    }
    *mx = (int16_t)(r->l + (r->r - r->l) / 2);    /* the Windows item's centre */
    *my = (int16_t)(r->t + (r->b - r->t) / 2);
    if (reopen != NULL && c >= 105u && c <= 112u) {
        *reopen = (int)c;                         /* ruling 4: an Options row (R:1C84:013B's loop) */
    }
    return PDOS_R_MC_ITEM;
}

/* the Windows popup's top-left (its border: on no item) of drop-down level k */
static void drop_corner(int k, int16_t *mx, int16_t *my)
{
    const RBox *b = find((uint16_t)(PDOS_R_DROP_ID + (unsigned)k));
    if (b != NULL) {
        *mx = (int16_t)b->pl.win.l;
        *my = (int16_t)b->pl.win.t;
    }
}

/* 1 for a point of a hidden popup (its cover) */
static int in_cover(int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < PDOS_R_COVERS; i++) {
        const Cover *c = &g_cov[i];
        if (c->used && !c->closing && c->popup && x >= c->r.l && x < c->r.r && y >= c->r.t && y < c->r.b) {
            return 1;
        }
    }
    return 0;
}

int pdos_reskin_menu_mouse(int type, int held, int32_t x, int32_t y, int16_t *mx, int16_t *my, int *reopen)
{
    int top = drop_deepest();
    int down = type == PDOS_R_MM_PRESS || (type == PDOS_R_MM_MOVE && held);
    int row = -1;
    int dis = 0;
    int zone;
    int k;
    int loop = top > 0;                           /* the menu loop runs (its drop-downs, or its popups) */
#if CIV_OBSERVER
    W16qMenu ms;
    loop = loop || w16q_menu_state(&ms) == 1;
#endif
    if (reopen != NULL) {
        *reopen = 0;
    }
    if (top > 0 && drop_at(top, x, y, &row, &dis)) {
        drop_corner(top, mx, my);
        if (down) {
            drop_cur(top, row, dis);
            return 2;
        }
        if (type == PDOS_R_MM_RELEASE && row >= 0 && !dis) {
            int r;
            drop_cur(top, row, 0);
            r = drop_choose(top, row, mx, my, reopen);
            if (r == PDOS_R_MC_ITEM) {
                return 1;
            }
            if (r == PDOS_R_MC_END) {
                off_menus(mx, my);
                return 3;
            }
        }
        return 2;                                 /* a hover, or a release on the header, the frame or a disabled row */
    }
    if (top > 0 && down) {
        drop_cur(top, -1, 0);                     /* DOS: the pointer outside the box */
    }
    for (k = top - 1; k >= 1; k--) {
        if (drop_at(k, x, y, &row, &dis)) {
            off_menus(mx, my);                    /* outside the DOS box: a press or a release ends the loop */
            return type == PDOS_R_MM_MOVE ? 2 : 3;
        }
    }
    zone = pdos_reskin_bar_zone(x, y);
    if (zone != -1 && (loop || type == PDOS_R_MM_PRESS)) {   /* out of the loop only a press opens a menu */
        if (type == PDOS_R_MM_MOVE && !held) {
            off_menus(mx, my);                    /* H2: no title opens under a hover (the loop does nothing) */
            return 2;
        }
        if (zone >= 0) {
            int i;
            for (i = 0; i < g_bar.m.n && i < PDOS_R_BAR_TITLES; i++) {
                const W16Rect *r = &g_bar.m.t[i].r;
                if (g_bar.m.t[i].menu == zone && r->r > r->l && r->b > r->t) {
                    *mx = (int16_t)(r->l + (r->r - r->l) / 2);   /* the zone's Windows title */
                    *my = (int16_t)(r->t + (r->b - r->t) / 2);
                    return 1;
                }
            }
        }
        off_menus(mx, my);                        /* ORDERS without a unit (no box), or no such title */
        return type == PDOS_R_MM_MOVE ? 2 : 3;
    }
    /* extension D6fS-a: a point of a hidden popup outside every drop-down (the drop-down is as large as its content):
       a point off the bar and every popup, where the menu loop's press ends the loop and is eaten (user_menutrack.c
       mouse), as a press outside a DOS menu box ends it (-1, R:1D05:01A1..01B2); a move there selects nothing */
    if (in_cover(x, y)) {
        off_menus(mx, my);
        return type == PDOS_R_MM_MOVE ? 2 : 3;
    }
    return 0;
}

int pdos_reskin_orders_box(void)
{
#if CIV_OBSERVER
    PdosMenuFacts f;
    menu_facts(&f);
    return f.unit != 0u;
#else
    return 0;
#endif
}

int pdos_reskin_bar_zone(int32_t x, int32_t y)
{
    int zone;
    if (!g_bar.on || x < g_bar.m.bar.l || x >= g_bar.m.bar.r || y < g_bar.m.bar.t || y >= g_bar.m.bar.b) {
        return -1;
    }
    zone = pdos_menu_zone((x - g_bar.m.bar.l) / 2);   /* the DOS bar at 2x */
    if (zone == PDOS_M_ORDERS && !pdos_reskin_orders_box()) {
        return -2;                                /* R:1C84:01E0..01F0: no box */
    }
    return zone;
}

int pdos_reskin_menu_choice(int16_t *x, int16_t *y, int *reopen)
{
    int top = drop_deepest();
    const RBox *b = top > 0 ? find((uint16_t)(PDOS_R_DROP_ID + (unsigned)top)) : NULL;
    if (reopen != NULL) {
        *reopen = 0;
    }
    if (b == NULL) {
        return PDOS_R_MC_END;
    }
    return drop_choose(top, b->spec.sel, x, y, reopen);
}

const PdosMenuBox *pdos_reskin_drop_top(uint16_t *id)
{
    int top = drop_deepest();
    uint16_t h = top > 0 ? (uint16_t)(PDOS_R_DROP_ID + (unsigned)top) : 0u;
    if (id != NULL) {
        *id = h;
    }
    return h != 0u ? pdos_r_box(h) : NULL;
}

void pdos_reskin_reopen_hold(void)
{
    g_h2.reopen = 1u;                             /* ruling 4: kept until the Options popup opens again */
    g_h2.reopen_t = g_h2.now;
    g_h2.reopens++;
}

uint16_t pdos_reskin_row_ctl(uint16_t box, int row)
{
    const PdosRSpec *s = pdos_r_spec(box);
    return s != NULL && row >= 0 && row < s->nrows ? s->ctl[row] : 0u;
}

uint16_t pdos_reskin_help_wnd(uint16_t box)
{
#if CIV_OBSERVER
    RBox *b = find(box);
    uint16_t h;
    if (b == NULL || b->spec.kind != PDOS_RK_MENU || b->tmpl != TMPL_HELP) {
        return 0u;
    }
    for (h = w16q_wnd_first(box); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == ID_HELP) {
            return w.shown && w.enabled ? h : 0u;
        }
    }
#else
    (void)box;
#endif
    return 0u;
}

int pdos_reskin_menu_path(int cmd, uint8_t *letters, int max)
{
#if CIV_OBSERVER
    W16Rect items[PDOS_R_BAR_TITLES];
    W16Rect bar;
    uint16_t hm = 0u;
    uint16_t h = bar_window();
    int n;
    int p;
    if (h == 0u || max < 1 || (n = w16q_menu_bar(h, &hm, &bar, items, PDOS_R_BAR_TITLES)) <= 0) {
        return 0;
    }
    for (p = 0; p < n; p++) {
        W16qMenuItem it;
        uint8_t c;
        int k;
        int q;
        int first = 1;
        if (!w16q_menu_item(hm, p, &it) || (it.flags & MF_POPUP_) == 0u || (c = item_letter(&it)) == 0u) {
            continue;
        }
        for (q = 0; q < p; q++) {                 /* the loop acts on the bar's first title with the letter */
            W16qMenuItem o;
            if (w16q_menu_item(hm, q, &o) && item_letter(&o) == c) {
                first = 0;
            }
        }
        if (!first) {
            continue;
        }
        if (cmd < 100) {
            if (first_cmd(it.id) / 100 == cmd) {
                letters[0] = c;                   /* the bar menu opened only */
                return 1;
            }
            continue;
        }
        letters[0] = c;
        k = path_in(it.id, cmd, letters, 1, max, 1);
        if (k > 0) {
            return k;
        }
    }
#else
    (void)cmd;
    (void)letters;
    (void)max;
#endif
    return 0;
}

static char *diag_put(char *s, const char *end, const char *name, int32_t v)
{
    char d[12];
    int n = 0;
    uint32_t u = v < 0 ? (uint32_t)0 - (uint32_t)v : (uint32_t)v;
    if (end - s < 40) {                        /* a pair is at most 1 + 26 + 1 + 11 characters */
        return s;
    }
    *s++ = ' ';
    while (*name != '\0') {
        *s++ = *name++;
    }
    *s++ = ' ';
    if (v < 0) {
        *s++ = '-';
    }
    do {
        d[n++] = (char)('0' + (int)(u % 10u));
        u /= 10u;
    } while (u != 0u && n < (int)sizeof d);
    while (n > 0) {
        *s++ = d[--n];
    }
    return s;
}

const char *pdos_reskin_diag(void)
{
    static char line[1000];                    /* present.c's line is 1024 with its prefix (D7g: 960 -> 1000) */
    const char *end = line + sizeof line - 1;
    static const char *const dn[11] = {"drop_ax", "drop_ay", "drop_popup_l", "drop_popup_t", "drop_first",
                                       "drop_h", "drop_rows", "drop_x", "drop_right", "drop_w", "drop_hh"};
    static const char *const an[14] = {"abox_id", "abox_ax", "abox_ay", "abox_first", "abox_h", "abox_rows",
                                       "abox_x", "abox_right", "abox_w", "abox_hh", "abox_win_l", "abox_win_t",
                                       "abox_win_r", "abox_win_b"};
    char *s = line;
    const char *head = "preskin";
    int i;
    while (*head != '\0') {
        *s++ = *head++;
    }
    s = diag_put(s, end, "bar_draws", (int32_t)g_dg.bar_draws);
    s = diag_put(s, end, "drop_sets", (int32_t)g_dg.drop_sets);
    s = diag_put(s, end, "a_sets", (int32_t)g_dg.a_sets);
    s = diag_put(s, end, "bar_on", g_bar.on);
    s = diag_put(s, end, "bar_l", g_bar.m.bar.l);
    s = diag_put(s, end, "bar_t", g_bar.m.bar.t);
    s = diag_put(s, end, "bar_r", g_bar.m.bar.r);
    s = diag_put(s, end, "bar_b", g_bar.m.bar.b);
    for (i = 0; i < g_bar.m.n && i < PDOS_R_BAR_TITLES; i++) {
        s = diag_put(s, end, "title_l", g_bar.m.t[i].r.l);
        s = diag_put(s, end, "title_r", g_bar.m.t[i].r.r);
    }
    for (i = 0; i < 11; i++) {
        s = diag_put(s, end, dn[i], g_dg.drop[i]);
    }
    for (i = 0; i < 14; i++) {
        s = diag_put(s, end, an[i], g_dg.abox[i]);
    }
    s = diag_put(s, end, "abox_pair", g_dg.abox_pair);   /* extension D6fSc */
    /* extension D6fS-a: the level-2 drop-down, the covers */
    s = diag_put(s, end, "drop2_ax", g_dg.drop2[0]);
    s = diag_put(s, end, "drop2_ay", g_dg.drop2[1]);
    s = diag_put(s, end, "drop2_w", g_dg.drop2[2]);
    s = diag_put(s, end, "drop2_hh", g_dg.drop2[3]);
    for (i = 0; i < 2; i++) {
        static const char *const pn[2][4] = {{"popup_l", "popup_t", "popup_r", "popup_b"},
                                             {"popup2_l", "popup2_t", "popup2_r", "popup2_b"}};
        int j;
        for (j = 0; j < 4; j++) {
            s = diag_put(s, end, pn[i][j], g_dg.popup[i][j]);
        }
    }
    s = diag_put(s, end, "cover_opens", (int32_t)g_cdg.opens);
    s = diag_put(s, end, "cover_closes", (int32_t)g_cdg.closes);
    s = diag_put(s, end, "cover_releases", (int32_t)g_cdg.releases);
    s = diag_put(s, end, "cover_kept", (int32_t)g_cdg.kept);
    s = diag_put(s, end, "cover_full", (int32_t)g_cdg.full);
    {                                          /* extension D6fS-b: the DOS highlights and ruling 4's hold */
        const RBox *d1 = find((uint16_t)(PDOS_R_DROP_ID + 1u));
        const RBox *d2 = find((uint16_t)(PDOS_R_DROP_ID + 2u));
        s = diag_put(s, end, "h2_cur1", d1 != NULL ? d1->spec.sel : -2);
        s = diag_put(s, end, "h2_cur2", d2 != NULL ? d2->spec.sel : -2);
        s = diag_put(s, end, "reopen", g_h2.reopen);
        s = diag_put(s, end, "reopens", (int32_t)g_h2.reopens);
        s = diag_put(s, end, "holds_ended", (int32_t)g_h2.holds_ended);
        s = diag_put(s, end, "h2_log1", (int32_t)g_h2.log[0]);
        s = diag_put(s, end, "h2_n1", (int32_t)g_h2.nlog[0]);
        s = diag_put(s, end, "h2_log2", (int32_t)g_h2.log[1]);
        s = diag_put(s, end, "h2_n2", (int32_t)g_h2.nlog[1]);
    }
    {                                          /* extension D7g: the recommendation's flow (pdos_reskin_advice) */
        const PdosRAdvice *a = pdos_reskin_advice();
        s = diag_put(s, end, "adv_shown", a != NULL ? (int32_t)a->shown : -1);
        s = diag_put(s, end, "adv_posted", a != NULL ? (int32_t)a->posted : -1);
        s = diag_put(s, end, "adv_held", a != NULL ? (int32_t)a->held : -1);
        s = diag_put(s, end, "adv_ended", a != NULL ? (int32_t)a->ended : -1);
    }
    *s = '\0';
    return line;
}

/* extension D6fSd: the second calibration line (the preskin line is full) */
const char *pdos_reskin_diag2(void)
{
    static char line[1024];
    static const char *const dn[8] = {"abox_src", "abox_dos", "abox_dx", "abox_dy", "abox_mcx", "abox_mcy",
                                      "abox_cw", "abox_ch"};
    static const char *const mn[3] = {"mz_id", "mz_pair", "mz_src"};
    static const char *const sn[3] = {"mz_sect", "mz_fall", "mz_miss"};
    static const char *const qn[10] = {"mz_s0", "mz_s1", "mz_s2", "mz_s3", "mz_s4", "mz_s5", "mz_s6", "mz_s7", "mz_s8",
                                       "mz_s9"};
    static const char *const fn[4] = {"mz_f0", "mz_f1", "mz_f2", "mz_f3"};
    static const char *const nn[6] = {"nbox_id", "nbox_x", "nbox_y", "nbox_dos", "nbox_anchor", "nbox_n"};   /* D7g2 */
    static const char *const hn[4] = {"held_ax", "held_ay", "held_w", "held_h"};                            /* D7g2 */
    static const char *const tn[5] = {"st_l", "st_t", "st_r", "st_b", "st_moves"};                         /* D7g3 */
    const char *end = line + sizeof line - 1;
    const char *head = "preskin2";
    char *s = line;
    int i;
    while (*head != '\0') {
        *s++ = *head++;
    }
    s = diag_put(s, end, "abox_id", g_dg.abox[0]);
    for (i = 0; i < 8; i++) {
        s = diag_put(s, end, dn[i], g_dg.abox_d6fsd[i]);
    }
    for (i = 0; i < 3; i++) {
        s = diag_put(s, end, mn[i], g_dg.mz_d6fsd[i]);
    }
    for (i = 0; i < 3; i++) {
        s = diag_put(s, end, sn[i], g_dg.mz_sect[i]);
    }
    for (i = 0; i < 10; i++) {
        s = diag_put(s, end, qn[i], g_dg.mz_seq[i]);
    }
    for (i = 0; i < 4; i++) {
        s = diag_put(s, end, fn[i], g_dg.mz_fseq[i]);
    }
    for (i = 0; i < 6; i++) {
        s = diag_put(s, end, nn[i], g_dg.nbox[i]);
    }
    for (i = 0; i < 4; i++) {
        s = diag_put(s, end, hn[i], g_dg.held[i]);
    }
    for (i = 0; i < 5; i++) {
        s = diag_put(s, end, tn[i], g_dg.st[i]);
    }
    *s = '\0';
    return line;
}

/* ---- extension D6f: the zoom layer's z order and O1 (the orchestrator's directions of 2026-10-16) ---------------- */
int pdos_reskin_a_rects(PresentRect *out, int max)
{
    return pdos_reskin_a_rects_drop(out, NULL, max);
}

int pdos_reskin_a_rects_drop(PresentRect *out, uint8_t *drop, int max)
{
    int n = 0;
    int i;
    int k;
    for (i = 0; i < PDOS_R_BOXES && n < max; i++) {
        const RBox *b = &g_box[i];
        if (b->used && b->canvas == PDOS_CV_A && b->s.px != NULL) {
            out[n].l = b->ax;                     /* the element at 2x (elem_put_a) */
            out[n].t = b->ay;
            out[n].r = b->ax + 2 * bw(b);
            out[n].b = b->ay + 2 * bh(b);
            if (drop != NULL) {
                drop[n] = (uint8_t)(b->spec.kind == PDOS_RK_DROP);   /* extension WL2 */
            }
            n++;
        }
    }
    if (g_bar.on && g_bar.nclip > 0 && n < max) {
        out[n].l = g_bar.m.bar.l;                 /* the bar (extension D6fS-b: at scale 2, clipped to it) */
        out[n].t = g_bar.m.bar.t;
        out[n].r = g_bar.m.bar.r;
        out[n].b = g_bar.m.bar.b;
        if (drop != NULL) {
            drop[n] = 0u;
        }
        n++;
    }
    k = pdos_news_a_rects(out + n, max - n);      /* DEF-1: the A newspaper's elements */
    for (i = 0; drop != NULL && i < k; i++) {
        drop[n + i] = 0u;
    }
    n += k;
    k = pdos_rdlg_a_rects(out + n, max - n);      /* extension D7f: the entry's and the stack's elements */
    for (i = 0; drop != NULL && i < k; i++) {
        drop[n + i] = 0u;
    }
    n += k;
    return n;
}

int pdos_r_escape_item(int kind, int open_sel)
{
    if (kind == PDOS_R_ESC_RATE) {
        return open_sel >= 0 ? open_sel : -1;     /* the current rate: no change (11F0:3D01, 11F0:3E4F) */
    }
    if (kind == PDOS_R_ESC_NOT1) {
        return open_sel >= 0 && open_sel != 1 ? open_sel : 0;   /* not item 1: nothing happens */
    }
    if (kind == PDOS_R_ESC_FIRST) {
        return 0;                                 /* extension D7g: DOS's -1 is 0 (R:0ADE:1C8A..1C90) */
    }
    return -1;
}

int pdos_reskin_escape_item(uint16_t dlg)
{
#if CIV_OBSERVER
    const MzCall *m = mz_of(dlg);
    if (m == NULL || !m->checked || m->esc == PDOS_R_ESC_NONE) {
        return -1;
    }
    return pdos_r_escape_item(m->esc, m->open_sel);
#else
    (void)dlg;
    return -1;
#endif
}

/* ---- extension D7g: the recommendation's flow, observer side (pdos_reskin.h) ---- */
int pdos_reskin_advice_release(HostEvent *out, int max, uint64_t now_us)
{
#if CIV_OBSERVER
    const PdosCore *c = pdos_seq_core();
    (void)now_us;
    return pdos_r_advice_post(&g_adv, pdos_profile_visible(), c->mz_active && c->mz_ready, c->mz_dlg, out, max);
#else
    (void)out;
    (void)max;
    (void)now_us;
    return 0;
#endif
}

int pdos_reskin_advice_box(uint16_t hwnd)
{
#if CIV_OBSERVER
    return hwnd != 0u && hwnd == g_adv.dlg && (g_adv.state == PDOS_R_ADV_SHOWN || g_adv.state == PDOS_R_ADV_POSTED);
#else
    (void)hwnd;
    return 0;
#endif
}

const PdosRAdvice *pdos_reskin_advice(void)
{
#if CIV_OBSERVER
    return &g_adv;
#else
    return NULL;
#endif
}
/* ---- end of extension D7g ---- */
