/*
 * pdos_scn_end.glue.c - the end of the game: the power graph's polylines, the rating ladder and the replay's map, bar and
 * territory (pdos_scn_end.h; extension D7m); the conqueror ending and the conquered leader (extension D7n).
 * Portable C.
 *
 * This is civ64's own part: the core's state read through a function, the pictures' rows and cuts, the machine's words
 * filled, the programs' calls turned into civ64's drawing.  The scales, places, colours, orders and rules are the
 * programs' own code, recompiled from the builder's CIV.EXE of the DOS and the PC-98 edition (recomp/editions16.py;
 * pdos_scn_end.spec.py names the routines and where the runs begin and end).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_charmap.h"
#include "pdos_draw.h"
#include "pdos_ega.h"                          /* OPT-GFX-EGA-06 */
#include "pdos_glyph.h"
#include "pdos_pal.h"                          /* extension D7n */
#include "pdos_scn_end.h"
#include "pdos_scn_leader.h"                   /* extension D7n: the portraits */
#include "pdos_ui.h"

#include "../../recomp/editions/pdos_own.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)      /* without the edition nothing is drawn */
static int rc_graph(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_rating(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_replay(DosCpu *c)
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
static const uint8_t g_trophy98[14] = {0u};
static int rc_graph98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_rating98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_replay98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_lib98(DosCpu *c)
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

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_GAME_TURN 0x12D842FEu            /* g_gameTurn */
#define VA_ALIVE 0x12D842F8u                /* g_aliveCivsMask */
#define VA_AI 0x12D83B9Au                   /* g_numAiOpponents */
#define VA_POWER 0x12D83200u                /* g_powerHistory[150][8] */
#define VA_FAME_NAMES 0x12A00000u           /* g_fameRankNames[20], 25 bytes each */
#define VA_FAME_HEADS 0x12A001F4u           /* g_fameHeadingTexts[4], 25 bytes each */
#define SZ_FAME 25u
#define VA_EXCEEDS 0x1420158Bu              /* DSTR(158Bh) at 1080:085A */
#define VA_BANG 0x1420159Au                 /* DSTR(159Ah) at 1080:089E */
#define VA_TERRAIN_BY_COLOR 0x12D80000u     /* g_terrainByMapColor[256] (int) */
#define VA_SCREEN_BUFFER 0x1420B394u        /* g_lpScreenBuffer: the 320-wide map page */
#define VA_CITY_OWNER 0x139000A0u           /* g_replayCityOwner[128] */
#define VA_CITY_Y 0x139001A0u               /* g_replayCityY[128] */
#define VA_CITY_X 0x139002A0u               /* g_replayCityX[128] */

static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static int rd16s(PdosEndRead read, uint32_t vptr, int16_t *v)
{
    uint8_t b[2];
    if (read(vptr, b, 2u) != 2u) {
        return 0;
    }
    *v = (int16_t)(uint16_t)(b[0] | (b[1] << 8));
    return 1;
}

/* a NUL-terminated string of at most max - 1 bytes */
static int rd_str(PdosEndRead read, uint32_t vptr, char *dst, uint32_t max)
{
    uint32_t i;
    dst[0] = '\0';
    for (i = 0u; i + 1u < max; i++) {
        uint8_t c = 0u;
        if (read(at(vptr, i), &c, 1u) != 1u) {
            dst[i] = '\0';
            return 0;
        }
        dst[i] = (char)c;
        if (c == 0u) {
            return 1;
        }
    }
    dst[max - 1u] = '\0';
    return 1;
}

/* n bytes of the map page row y from column 0: the offset wraps within the segment (11E8:0DF3: no carry) */
static int page_row(PdosEndRead read, uint32_t scr, int y, uint8_t *dst, uint32_t n)
{
    uint32_t o = (scr + (uint32_t)y * 320u) & 0xFFFFu;
    uint32_t n1 = o + n > 0x10000u ? 0x10000u - o : n;
    if (read((scr & 0xFFFF0000u) | o, dst, n1) != n1) {
        return 0;
    }
    return n1 == n || read(scr & 0xFFFF0000u, dst + n1, n - n1) == n - n1;
}

static size_t put(char *dst, size_t at_, size_t cap, const char *s)
{
    while (*s != '\0' && at_ + 1u < cap) {
        dst[at_++] = *s++;
    }
    dst[at_] = '\0';
    return at_;
}

static size_t put_int(char *dst, size_t at_, size_t cap, int v)
{
    char d[8];
    int n = 0;
    unsigned u = (unsigned)(v < 0 ? -v : v);
    if (v < 0 && at_ + 1u < cap) {
        dst[at_++] = '-';
    }
    do {
        d[n++] = (char)('0' + (int)(u % 10u));
        u /= 10u;
    } while (u != 0u && n < (int)sizeof d);
    while (n > 0 && at_ + 1u < cap) {
        dst[at_++] = d[--n];
    }
    dst[at_] = '\0';
    return at_;
}

/* ---- the machine ------------------------------------------------------------------------------------------------- */
#define DS PDOS_RC_DS
#define DS98 0x3000u
#define PORT(i) (0xFD00u + 0x40u * (unsigned)(i))       /* the ports' records: the screen, pages 1 and 2 */
#define FONT 0x10u                          /* a port's font word */
#define SEG_POWER 0x5000u                   /* the segments the program's words point at */
#define SEG_CITIES 0x5200u
#define SEG_TROPHIES 0x5400u
#define SEG_POWER98 0x262Du
#define TROPHIES 0x37C4u                    /* the places of the trophies in their segment */
#define BUF 0xBA06u                         /* the programs' text */
#define BUF98 0xA3EAu
#define DIGITS 0xF900u                      /* the glue's numbers as text */

enum { ASK_NONE = 0, ASK_SAMPLES, ASK_SHOWN, ASK_MAX, ASK_RANK, ASK_COPY, ASK_TEXT };
typedef struct End {
    int ask;                                /* one answer is wanted: the run ends with it */
    int out;
    PdosMach *m;
    PdosPort *p;                            /* the screen */
    int n;
    /* the rating */
    PdosRand *rng;
    const PdosRatingText *t;
    /* the replay */
    const PdosReplayMap *map;
    /* the conqueror */
    const PdosConqPics *pp;
    const char *line[2];
    int lines;
    int16_t x, y;
    int16_t cut[3][4];                      /* G#2's rectangles: the body, the upper and the lower mouth */
    int cuts;
    int16_t a[8];                           /* the copy asked for */
    const PdosP98Spc *slam2;
    const PdosP98Pic *slam1;
} End;
static uint8_t *g_mem;

static void begin(DosCpu *c, End *e, int p98, DosHook hook)
{
    unsigned i;
    memset(e, 0, sizeof *e);
    own_cpu(c, &g_mem, p98 ? DS98 : DS, 0, hook, e);
    c->ss = c->ds;                          /* as in the programs: a local's address is one of the data segment */
    memset(c->mem + (size_t)c->ss * 16u + OWN_BP - OWN_LOW, 0, OWN_LOW + 0x40u);
    for (i = 0u; i < 3u; i++) {
        own_w(c, PORT(i) + FONT, 0);
    }
    if (p98) {
        own_w(c, 0x1BE6u, (int)PORT(0));
        own_w(c, 0x1ACCu, (int)PORT(2));
        own_w(c, 0xBEF0u, 0);
    } else {
        own_w(c, 0x00AAu, (int)PORT(0));
        own_w(c, 0x19D4u, (int)PORT(1));
        own_w(c, 0x19E8u, (int)PORT(2));
    }
}

static PdosPort *port_of(const End *e, uint16_t off)
{
    return off == PORT(0) ? e->p : pdos_mach_port(e->m, off == PORT(1) ? 1 : 2);
}

static void args(const DosCpu *c, int16_t a[8])
{
    unsigned i;
    for (i = 0u; i < 8u; i++) {
        a[i] = own_arg(c, i);
    }
}

/* the C library's strings in the programs' text buffer */
static void cat(DosCpu *c, uint16_t to, const char *s, size_t max)
{
    uint8_t *d = own_ds(c, to);
    size_t o = strlen((const char *)d);
    size_t n = strlen(s);
    n = n < max ? n : max;
    memcpy(d + o, s, n);
    d[o + n] = 0u;
}

/* the calls of the DOS driver and library that only draw: 1 when v was one of them */
static int drawn(End *e, DosCpu *c, uint32_t v, const int16_t a[8])
{
    switch (v) {
    case 0x00000BFAu:                       /* (port, x, y, w, h, colour) */
        pdos_fill_rect(e->p, a[1], a[2], a[3], a[4], (uint16_t)a[5]);
        break;
    case 0x0182000Au:
        pdos_line(e->p, a[0], a[1], a[2], a[3], (uint16_t)a[4]);
        break;
    case 0x00000784u:                       /* G#3 (port, x, y, w, h, old, new) */
        pdos_recolour(e->p, a[1], a[2], (uint16_t)a[3], (uint16_t)a[4], (uint8_t)a[5], (uint8_t)a[6]);
        break;
    case 0x000007FBu:                       /* G#20 (port, x, y, w, h, port, x, y) */
        if (port_of(e, (uint16_t)a[0]) != NULL) {
            pdos_copy_rect(port_of(e, (uint16_t)a[0]), a[1], a[2], (uint16_t)a[3], (uint16_t)a[4], port_of(e, (uint16_t)a[5]),
                           a[6], a[7]);
        }
        break;
    default:
        return 0;
    }
    (void)c;
    return 1;
}

/* the same of the PC-98's, and its room for a routine's locals */
static int drawn98(End *e, DosCpu *c, uint32_t v, const int16_t a[8])
{
    switch (v) {
    case 0x032101AAu:                       /* (x, y, w, h, colour) */
        pdos_p98_fill(e->p, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        break;
    case 0x03210008u:
        pdos_p98_line(e->p, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        break;
    case 0x124309B8u:
        pdos_p98_frame(e->p, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        break;
    case 0x12430A20u:
        pdos_p98_bevel(e->p, a[0], a[1], a[2], a[3], (uint8_t)a[4], (uint8_t)a[5]);
        break;
    case 0x03581ED0u:                       /* (port, x, y, w, h, old, new) */
        pdos_p98_recolour(e->p, a[1], a[2], a[3], a[4], (uint8_t)a[5], (uint8_t)a[6]);
        break;
    case 0x00DC0255u:                       /* (port, x, y, w, h, port, x, y) */
        pdos_copy_rect(port_of(e, (uint16_t)a[0]), (int16_t)(a[1] / 2), (int16_t)(a[2] / 2), (uint16_t)(a[3] / 2),
                       (uint16_t)(a[4] / 2), port_of(e, (uint16_t)a[5]), (int16_t)(a[6] / 2), (int16_t)(a[7] / 2));
        break;
    default:
        return 0;
    }
    (void)c;
    return 1;
}

static int locals98(DosCpu *c)
{
    dosc_ret(c, DOSC_FAR, 0u);
    c->sp = (uint16_t)(c->sp - c->ax);
    return 0;
}

/* ---- the power graph ------------------------------------------------------------------------------------------- */
static int graph_hook(DosCpu *c, int kind, uint32_t v)
{
    End *e = (End *)c->ctx;
    int16_t a[8];
    if (kind == DOSC_PROBE) {
        v &= 0xFFFFu;
        if (v == 0x06A9u && e->ask == ASK_SAMPLES) {
            e->out = (int16_t)c->ax;
            return DOSC_WAIT;
        }
        if (e->ask == ASK_SHOWN) {          /* 06EF: shown, 06CF: not */
            e->out = v == 0x06EFu;
            return DOSC_WAIT;
        }
        return 0;
    }
    args(c, a);
    if (v == 0x1D050A05u) {                 /* the frame: on with the scale */
        dosc_ret(c, kind, 0u);
        c->ip = 0x068Eu;
        return 0;
    }
    if (e->p != NULL && drawn(e, c, v, a)) {
        e->n++;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void graph_fill(DosCpu *c, const PdosGraphState *st)
{
    unsigned i;
    own_w(c, 0x81D2u, 4 * st->samples);
    own_w(c, 0x6B8Au, st->alive);
    own_w(c, 0xD2F4u, st->ai);
    own_w(c, 0x6436u, (int)SEG_POWER);
    for (i = 0u; i < 9u; i++) {
        own_w(c, 0x1946u + 2u * i, st->colour[i]);
    }
    memcpy(c->mem + SEG_POWER * 16u, st->power, sizeof st->power);
}

int pdos_graph_read(PdosGraphState *st, PdosEndRead read, uint16_t (*colour)(int civ))
{
    DosCpu vm86;
    End e;
    int16_t s;
    uint32_t n;
    int c;
    memset(st, 0, sizeof *st);
    if (read == NULL || !rd16s(read, VA_GAME_TURN, &st->turn) || !rd16s(read, VA_ALIVE, &s) ||
        !rd16s(read, VA_AI, &st->ai)) {
        return 0;
    }
    st->alive = (uint16_t)s;
    begin(&vm86, &e, 0, graph_hook);                 /* O12:0698..06A7 */
    e.ask = ASK_SAMPLES;
    own_w(&vm86, 0x81D2u, st->turn);
    (void)own_at(&vm86, rc_graph, OWN_OVL, 0x0698u);
    s = (int16_t)e.out;
    st->samples = (int16_t)(s < 0 ? 0 : (s > PDOS_GRAPH_SAMPLES ? PDOS_GRAPH_SAMPLES : s));
    n = 8u * (uint32_t)(st->samples + 1);
    if (read(VA_POWER, st->power, n) != n) {
        return 0;
    }
    for (c = 0; c < 8; c++) {
        st->colour[c] = colour != NULL ? (uint8_t)(colour(c) & 0xFFu) : (uint8_t)15u;
    }
    st->colour[8] = 15u;
    return 1;
}

int pdos_graph_shown(const PdosGraphState *st, int civ)
{
    DosCpu c;
    End e;
    begin(&c, &e, 0, graph_hook);
    e.ask = ASK_SHOWN;
    own_w(&c, 0x6B8Au, st->alive);
    own_w(&c, 0xD2F4u, st->ai);
    own_fw(&c, -2, civ);
    (void)own_at(&c, rc_graph, OWN_OVL, 0x06D8u);
    return e.out;
}

uint16_t pdos_graph_max(const PdosGraphState *st)
{
    DosCpu c;
    End e;
    begin(&c, &e, 0, graph_hook);
    graph_fill(&c, st);
    (void)own_at(&c, rc_graph, OWN_OVL, 0x05A1u);   /* its start, then O12:068E (graph_hook) to 071B */
    return (uint16_t)own_fr(&c, -6);
}

static int graph98_hook(DosCpu *c, int kind, uint32_t v)
{
    End *e = (End *)c->ctx;
    int16_t a[8];
    args(c, a);
    e->n += drawn98(e, c, v, a);
    dosc_ret(c, kind, 0u);
    return 0;
}

int pdos_graph_lines(const PdosGraphState *st, PdosPort *p)
{
    uint16_t mx = pdos_graph_max(st);
    DosCpu c;
    End e;
    unsigned i;
    if (p->k == 2u) {                               /* OPT-GFX-PC98-06: OVL13 1000:077E..0862 (the PC-98 driver's) */
        begin(&c, &e, 1, graph98_hook);
        own_w(&c, 0x9CF0u, 4 * st->samples);
        own_w(&c, 0x7C60u, st->alive);
        own_w(&c, 0xBCE2u, st->ai);
        for (i = 0u; i < 9u; i++) {
            own_w(&c, 0x1A2Au + 2u * i, st->colour[i]);
        }
        memcpy(c.mem + SEG_POWER98 * 16u, st->power, sizeof st->power);
    } else {
        begin(&c, &e, 0, graph_hook);
        graph_fill(&c, st);
    }
    e.p = p;
    own_fw(&c, -6, mx);
    (void)(p->k == 2u ? own_at(&c, rc_graph98, OWN_OVL98, 0x077Eu) : own_at(&c, rc_graph, OWN_OVL, 0x0733u));
    return e.n;
}

/* ---- the rating ladder ----------------------------------------------------------------------------------------- */
/* the core's text of a place among the program's (20 names, then the four headings) */
static const char *fame_text(const End *e, uint16_t off)
{
    unsigned i = off / SZ_FAME;
    return i < 20u ? e->t->names[i] : (i < 24u ? e->t->head[i - 20u] : "");
}

/* R:0182:00B3 of the core's text, folded, at DOS's place */
static void centred(PdosPort *p, const char *raw, int16_t x, int16_t y, uint16_t colour)
{
    uint8_t txt[PDOS_REPLAY_TEXT];
    (void)pdos_fold((const uint8_t *)raw, strlen(raw), txt, sizeof txt);
    pdos_text_centred(p, txt, x, y, colour);
}

static int rating_hook(DosCpu *c, int kind, uint32_t v)
{
    End *e = (End *)c->ctx;
    int p98 = c->ds == DS98;
    int16_t a[8];
    if (kind == DOSC_PROBE) {                       /* O3:06BA: the rank is known */
        return e->ask == ASK_RANK;
    }
    if (v == 0x1AC301A0u) {
        return locals98(c);
    }
    args(c, a);
    e->p->font = (uint16_t)own_r(c, PORT(0) + FONT);
    if (!(p98 ? drawn98(e, c, v, a) : drawn(e, c, v, a))) {
        switch (v) {
        case 0x0866260Eu:
            pdos_border(e->m, e->p, e->rng);
            break;
        case 0x1DC403CEu:                           /* (x, y, w, h) */
            pdos_texture(e->m, e->p, a[0], a[1], a[2], a[3]);
            break;
        case 0x1D050A66u:
            pdos_bevel(e->p, a[0], a[1], a[2], a[3], (uint8_t)a[4], (uint8_t)a[5]);
            break;
        case 0x12FF0450u:                           /* the PC-98's flat texture, its three frames */
        case 0x054C2D4Au:
            return own_sub(c, rc_lib98, v);
        case 0x1DC40500u:                           /* (far text, to, 32) */
        case 0x12FF04B4u:
            *own_ds(c, (uint16_t)a[2]) = 0u;
            cat(c, (uint16_t)a[2], fame_text(e, (uint16_t)a[0]), (size_t)a[3] - 1u);
            break;
        case 0x20451F6Au:                           /* itoa */
        case 0x1AC308EEu:
            (void)put_int((char *)own_ds(c, DIGITS), 0u, 8u, a[0]);
            c->ax = DIGITS;
            break;
        case 0x20451E22u:                           /* strcat: the number, "% exceeds even", the last sign */
        case 0x1AC3087Cu:
            cat(c, (uint16_t)a[0], (uint16_t)a[1] == DIGITS ? (const char *)own_ds(c, DIGITS) :
                (uint16_t)a[1] == (p98 ? 0x32C0u : 0x3473u) ? e->t->exceeds : e->t->bang, PDOS_RATING_TEXT);
            break;
        case 0x018200B3u:
            centred(e->p, (const char *)own_ds(c, (uint16_t)a[0]), a[1], a[2], (uint16_t)a[3]);
            break;
        case 0x032100E0u:
            centred(e->p, (const char *)own_ds(c, (uint16_t)a[0]), (int16_t)(a[1] / 2), (int16_t)(a[2] / 2), (uint16_t)a[3]);
            break;
        default:                                    /* the pointer, the music, the pointer's page */
            break;
        }
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

int16_t pdos_rating_rank(int16_t fallback, int16_t score, int16_t difficulty, int16_t *pct)
{
    DosCpu c;
    End e;
    int16_t rank;
    begin(&c, &e, 0, rating_hook);
    e.ask = ASK_RANK;
    own_w(&c, 0x6B86u, difficulty);
    own_fw(&c, 6, fallback);
    own_fw(&c, 8, score);
    if (own_at(&c, rc_rating, OWN_OVL, 0x0663u) == DOSC_LOST) {
        own_fw(&c, 6, -1);
    }
    if (pct != NULL) {
        *pct = (int16_t)own_fr(&c, -2);
    }
    rank = (int16_t)own_fr(&c, 6);
    return rank < 0 ? (int16_t)-1 : rank;           /* O3:06AC: no screen */
}

int pdos_rating_read(PdosRatingText *t, PdosEndRead read)
{
    char buf[SZ_FAME + 1u];
    int i, ok = 1;
    memset(t, 0, sizeof *t);
    if (read == NULL) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        ok &= rd_str(read, VA_FAME_HEADS + SZ_FAME * (uint32_t)i, buf, sizeof buf);
        (void)put(t->head[i], 0u, sizeof t->head[i], buf);
    }
    for (i = 0; i < 20; i++) {
        ok &= rd_str(read, VA_FAME_NAMES + SZ_FAME * (uint32_t)i, buf, sizeof buf);
        (void)put(t->names[i], 0u, sizeof t->names[i], buf);
    }
    ok &= rd_str(read, VA_EXCEEDS, t->exceeds, sizeof t->exceeds);
    ok &= rd_str(read, VA_BANG, t->bang, sizeof t->bang);
    return ok;
}

void pdos_rating_draw(PdosMach *src, PdosPort *dst, PdosRand *rng, const PdosRatingText *t, int16_t rank,
                      int16_t score, int16_t pct)
{
    DosCpu c;
    End e;
    PdosPort p;
    int p98;
    if (src == NULL || dst == NULL || t == NULL || rank < 0) {
        return;
    }
    p = *dst;
    p98 = p.k == 2u;                                /* OPT-GFX-PC98-06: a port of k 2 is the PC-98 driver's page 0 */
    begin(&c, &e, p98, rating_hook);
    e.m = src;
    e.p = &p;
    e.rng = rng;
    e.t = t;
    own_w(&c, PORT(0) + FONT, p.font);
    own_fw(&c, 6, rank);
    own_fw(&c, 8, score);
    own_fw(&c, -2, pct);
    (void)(p98 ? own_at(&c, rc_rating98, OWN_OVL98, 0x07CBu) : own_at(&c, rc_rating, OWN_OVL, 0x06AFu));
}

/* ---- the replay ------------------------------------------------------------------------------------------------ */
int pdos_replay_map_read(PdosReplayMap *m, PdosEndRead read)
{
    uint8_t tbm[512];
    uint8_t row[PDOS_REPLAY_COLS];
    uint8_t b[4];
    uint32_t scr;
    int x, y;
    memset(m, 0, sizeof *m);
    if (read == NULL || read(VA_TERRAIN_BY_COLOR, tbm, sizeof tbm) != sizeof tbm ||
        read(VA_SCREEN_BUFFER, b, 4u) != 4u) {
        return 0;
    }
    scr = (uint32_t)(b[0] | (b[1] << 8)) | ((uint32_t)(b[2] | (b[3] << 8)) << 16);
    for (y = 0; y < PDOS_REPLAY_ROWS; y++) {
        if (!page_row(read, scr, y, row, PDOS_REPLAY_COLS)) {
            return 0;
        }
        for (x = 0; x < PDOS_REPLAY_COLS; x++) {      /* GetTerrainType 1110:16C0: g_terrainByMapColor[pixel (x, y)] */
            m->water[y][x] = (uint8_t)((tbm[2 * row[x]] | (tbm[2 * row[x] + 1] << 8)) == OCEAN);
        }
        if (!page_row(read, scr, y + 50, m->body[y], PDOS_REPLAY_COLS)) {   /* GetBodyId: pixel (x, y + 50) */
            return 0;
        }
    }
    return 1;
}

int pdos_replay_cities_read(PdosReplayCities *c, PdosEndRead read)
{
    uint8_t b[3][2 * PDOS_REPLAY_CITIES];
    int i;
    memset(c, 0, sizeof *c);
    if (read == NULL || read(VA_CITY_OWNER, b[0], sizeof b[0]) != sizeof b[0] ||
        read(VA_CITY_Y, b[1], sizeof b[1]) != sizeof b[1] || read(VA_CITY_X, b[2], sizeof b[2]) != sizeof b[2]) {
        return 0;
    }
    for (i = 0; i < PDOS_REPLAY_CITIES; i++) {
        c->owner[i] = (int16_t)(uint16_t)(b[0][2 * i] | (b[0][2 * i + 1] << 8));
        c->y[i] = (int16_t)(uint16_t)(b[1][2 * i] | (b[1][2 * i + 1] << 8));
        c->x[i] = (int16_t)(uint16_t)(b[2][2 * i] | (b[2][2 * i + 1] << 8));
    }
    return 1;
}

static int body_at(const PdosReplayMap *m, int16_t x, int16_t y)
{
    return (x >= 0 && x < PDOS_REPLAY_COLS && y >= 0 && y < PDOS_REPLAY_ROWS) ? (int)m->body[y][x] : -1;
}

static int replay_hook(DosCpu *c, int kind, uint32_t v)
{
    End *e = (End *)c->ctx;
    int16_t a[8];
    if (v == 0x1DC40208u || v == 0x1DC40289u || v == 0x1DC4007Cu || v == 0x20452AC2u) {     /* the distance, the limits */
        return own_sub(c, rc_lib, v);
    }
    args(c, a);
    if (drawn(e, c, v, a)) {
        e->n++;
    } else if (v == 0x1AEA134Au) {                  /* the terrain: water or not */
        int water = a[0] >= 0 && a[0] < PDOS_REPLAY_COLS && a[1] >= 0 && a[1] < PDOS_REPLAY_ROWS && e->map->water[a[1]][a[0]];
        c->ax = (uint16_t)(water ? OCEAN : OCEAN + 1);
        e->out += !water;
    } else if (v == 0x1AEA1942u) {
        c->ax = (uint16_t)body_at(e->map, a[0], a[1]);
    } else if (v == 0x1F4D04F7u) {                  /* the bar's text cut to its width */
        pdos_truncate(e->p, own_ds(c, (uint16_t)a[0]), a[1]);
    } else if (v == 0x0182005Cu) {
        (void)pdos_text_t(e->p, own_ds(c, (uint16_t)a[0]), a[1], a[2], (uint16_t)a[3]);
    } else if (v == 0x03210078u) {                  /* OPT-GFX-PC98-06: at a PC-98 pixel, DOS's numbers undoubled */
        int16_t x;
        int16_t y;
        PdosPort q = pdos_p98_at(e->p, a[1], a[2], &x, &y);
        (void)pdos_text_t(&q, own_ds(c, (uint16_t)a[0]), x, y, (uint16_t)a[3]);
    } else {
        (void)drawn98(e, c, v, a);
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

int pdos_replay_map_draw(const PdosReplayMap *m, PdosPort *p)
{
    DosCpu c;
    End e;
    begin(&c, &e, 0, replay_hook);
    e.map = m;
    e.p = p;
    (void)own_at(&c, rc_replay, OWN_OVL, 0x0113u);
    return e.out;                                   /* the land */
}

int pdos_replay_event(const uint8_t *log, int n, int at_, PdosReplayEvent *ev)
{
    int extra;
    memset(ev, 0, sizeof *ev);
    if (log == NULL || at_ < 0 || at_ + 2 > n) {
        return -1;
    }
    ev->type = (uint8_t)(log[at_] >> 4);            /* 1180:0546..0555 */
    ev->turn = (uint16_t)(((log[at_] & 0xFu) << 8) | log[at_ + 1]);
    switch (ev->type) {                             /* 1180:05DF..0DAB: the bytes each case reads */
    case 1:
    case 9:
        extra = 4;
        break;
    case 2:
    case 3:
        extra = 1;
        break;
    case 5:
    case 6:
    case 8:
    case 0xA:
    case 0xD:
        extra = 2;
        break;
    case 0xB:
        extra = 3;
        break;
    case 0xC:
        extra = 4;
        break;
    default:
        extra = 0;
        break;
    }
    if ((ev->type == 1u || ev->type == 9u) && at_ + 6 <= n) {
        ev->civ = log[at_ + 2];
        ev->name = log[at_ + 3];
        ev->x = log[at_ + 4];
        ev->y = log[at_ + 5];
    }
    return at_ + 2 + extra;
}

int16_t pdos_replay_dist(int16_t x1, int16_t x2, int16_t y1, int16_t y2)
{
    DosCpu c;
    End e;
    begin(&c, &e, 0, replay_hook);
    dosc_push(&c, (uint16_t)y2);
    dosc_push(&c, (uint16_t)y1);
    dosc_push(&c, (uint16_t)x2);
    dosc_push(&c, (uint16_t)x1);
    dosc_enter(&c, 0x1DC4u, 0x0289u, 1);
    return rc_lib(&c) == DOSC_DONE ? (int16_t)c.ax : (int16_t)0;
}

static void cities_fill(DosCpu *c, const PdosReplayCities *ci)
{
    unsigned i;
    own_w(c, 0x6422u, (int)SEG_CITIES);
    own_w(c, 0x680Au, 0);                           /* the replay's mode: one that draws */
    for (i = 0u; i < (unsigned)PDOS_REPLAY_CITIES; i++) {
        int o = ci->owner[i];
        dosc_w16(c, SEG_CITIES, (uint16_t)(2u * i), (uint16_t)(o < -1 || o > 7 ? 8 : o));   /* 8: a colour of its own */
        dosc_w16(c, SEG_CITIES, (uint16_t)(0x100u + 2u * i), (uint16_t)ci->x[i]);
        dosc_w16(c, SEG_CITIES, (uint16_t)(0x200u + 2u * i), (uint16_t)ci->y[i]);
    }
}

int pdos_replay_nearest(const PdosReplayCities *c, int16_t x, int16_t y, int16_t *dist)
{
    DosCpu vm86;
    End e;
    begin(&vm86, &e, 0, replay_hook);
    cities_fill(&vm86, c);
    memset(vm86.mem + (size_t)vm86.ss * 16u + OWN_BP - 2u * OWN_LOW, 0xFF, OWN_LOW);  /* no city: the slot it never wrote, -1 */
    dosc_push(&vm86, (uint16_t)y);
    dosc_push(&vm86, (uint16_t)x);
    dosc_enter(&vm86, OWN_OVL, 0x0A64u, 1);
    if (rc_replay(&vm86) != DOSC_DONE) {
        vm86.ax = 0xFFFFu;
    }
    if (dist != NULL) {
        *dist = (int16_t)own_r(&vm86, 0x6812u);
    }
    return (int16_t)vm86.ax;
}

int pdos_replay_territory(const PdosReplayMap *m, const PdosReplayCities *c, const uint8_t colour[8], int16_t x,
                          int16_t y, PdosPort *p)
{
    DosCpu vm86;
    End e;
    unsigned i;
    begin(&vm86, &e, 0, replay_hook);
    e.map = m;
    e.p = p;
    cities_fill(&vm86, c);
    for (i = 0u; i < 9u; i++) {
        own_w(&vm86, 0x1946u + 2u * i, i < 8u ? colour[i] : 15);
    }
    dosc_push(&vm86, (uint16_t)y);
    dosc_push(&vm86, (uint16_t)x);
    dosc_enter(&vm86, OWN_OVL, 0x0AC8u, 1);
    (void)rc_replay(&vm86);
    return e.n;
}

void pdos_replay_bar(PdosPort *p, const char *text, int upper)
{
    char raw[PDOS_REPLAY_TEXT];
    uint8_t txt[PDOS_REPLAY_TEXT];
    size_t i;
    PdosPort q;
    DosCpu c;
    End e;
    if (p == NULL || text == NULL) {
        return;
    }
    (void)put(raw, 0u, sizeof raw, text);
    for (i = 0u; upper && raw[i] != '\0'; i++) {
        if (raw[i] >= 'a' && raw[i] <= 'z') {
            raw[i] = (char)(raw[i] - 'a' + 'A');    /* O9:08B3..08C0: R:2045:298A for the human's events */
        }
    }
    (void)pdos_fold((const uint8_t *)raw, strlen(raw), txt, sizeof txt);
    q = *p;
    begin(&c, &e, 0, replay_hook);
    e.p = &q;
    own_put(&c, BUF, txt, strlen((const char *)txt) + 1u);
    if (q.k != 2u) {
        (void)own_at(&c, rc_replay, OWN_OVL, 0x0935u);      /* cut, the bar, the text */
        return;
    }
    pdos_truncate(&q, txt, BAR_W);              /* OPT-GFX-PC98-06: OVL11 1000:0A09, cut in DOS's pixels */
    begin(&c, &e, 1, replay_hook);
    e.p = &q;
    own_put(&c, BUF98, txt, strlen((const char *)txt) + 1u);
    (void)own_at(&c, rc_replay98, OWN_OVL98, 0x0A09u);
}

int pdos_replay_menu_same(const char *core, const uint8_t *dos, uint32_t dos_len)
{
    size_t ci = 0u;
    uint32_t di = 0u;
    int line = 0;
    if (core == NULL || dos == NULL) {
        return 0;
    }
    while (di < dos_len && dos[di] != 0u) {
        if (line > 0) {
            if (dos[di] != (uint8_t)' ') {
                return 0;                           /* an item line starts with its space (R:1D05:04EF) */
            }
            di++;
        }
        while (di < dos_len && dos[di] != 0u && dos[di] != 0x0Au) {
            if (core[ci] == '\0' || core[ci] == '_' || (uint8_t)core[ci] != dos[di]) {
                return 0;
            }
            ci++;
            di++;
        }
        if (di < dos_len && dos[di] == 0x0Au) {
            di++;
        }
        if (core[ci] == '_') {
            ci++;
        } else if (core[ci] != '\0') {
            return 0;
        }
        line++;
    }
    return line > 0 && core[ci] == '\0';
}

/* ---- extension D7n: the conqueror ending O9:0DDE and the conquered leader O9:0F79 -------------------------------- */
int pdos_conq_pics_ok(const PdosConqPics *pp)
{
    return pp != NULL && pp->king != NULL && pp->king->px != NULL && pp->king->w == PDOS_SCR_W &&
           pp->king->h == PDOS_SCR_H && pp->slam1 != NULL && pp->slam1->px != NULL && pp->slam1->w == PDOS_SCR_W &&
           pp->slam1->h == PDOS_SCR_H && pp->slam2 != NULL && pp->slam2->px != NULL && pp->slam2->w > 0u &&
           pp->slam2->w <= PDOS_SCR_W && pp->slam2->h > 0u && pp->slam2->h <= PDOS_SCR_H - CONQ_STRIP_Y &&
           pp->king_pal != NULL && pp->slam1_pal != NULL;
}

/* R:1FA1:0254 / 01A2(page, x, y, name, 0): a picture's rows at (x, y), each `w` pixels (OPEN P27: the 198th byte of
 * an odd width is not drawn), clipped to the page.  OPT-GFX-EGA-06: on EGA E#19 writes them through the picture's
 * E0 table at the page's coordinates (SLAG2 and the other pictures without one: the low nibble) */
static void rows_at(PdosSurf *dst, const PdosPic *pic, int32_t x, int32_t y)
{
    int32_t r, w, c;
    int ega = pdos_surf_ega(dst) != NULL;
    if (pic == NULL || pic->px == NULL || x < 0 || x >= dst->w) {
        return;
    }
    w = (int32_t)pic->w;
    if (x + w > dst->w) {
        w = dst->w - x;
    }
    for (r = 0; r < (int32_t)pic->h && y + r < dst->h; r++) {
        if (y + r >= 0) {
            uint8_t *row = dst->px + (size_t)(y + r) * (size_t)dst->stride + (size_t)x;
            const uint8_t *src = pic->px + (size_t)r * pic->w;
            if (ega) {
                for (c = 0; c < w; c++) {
                    row[c] = pdos_ega_pic_px(pic, src[c], x + c, y + r);
                }
            } else {
                memcpy(row, src, (size_t)w);
            }
        }
    }
    pdos_surf_dirty(dst, x, y < 0 ? 0 : y, x + w, y + (int32_t)pic->h);
}

/* G#32 of a rectangle of a picture (the sprite G#2 cut from it): colour 0 transparent, clipped to the surface.
 * OPT-GFX-EGA-06: on EGA the cut holds page 1's EGA colours (the picture at (0, 0), O9:0FF5, through its E0 table) */
static void cut_sprite(PdosSurf *dst, int32_t x, int32_t y, const PdosPic *pic, const int16_t r[4])
{
    int32_t row, c;
    int ega = pdos_surf_ega(dst) != NULL;
    if (pic == NULL || pic->px == NULL) {
        return;
    }
    for (row = 0; row < r[3]; row++) {
        int32_t dy = y + row;
        int32_t py = r[1] + row;
        if (dy < 0 || dy >= dst->h || py < 0 || py >= (int32_t)pic->h) {
            continue;
        }
        for (c = 0; c < r[2]; c++) {
            int32_t dx = x + c;
            int32_t px = r[0] + c;
            uint8_t v;
            if (dx < 0 || dx >= dst->w || px < 0 || px >= (int32_t)pic->w) {
                continue;
            }
            v = pic->px[(size_t)py * pic->w + (size_t)px];
            if (ega) {
                v = pdos_ega_pic_px(pic, v, px, py);
            }
            if (v != 0u) {
                dst->px[(size_t)dy * (size_t)dst->stride + (size_t)dx] = v;
            }
        }
    }
    pdos_surf_dirty(dst, x < 0 ? 0 : x, y < 0 ? 0 : y, x + r[2], y + r[3]);
}

static int conq_hook(DosCpu *c, int kind, uint32_t v)
{
    End *e = (End *)c->ctx;
    int16_t a[8];
    if (kind == DOSC_PROBE) {                       /* O9:11A5: the mouths' place, worked out by the caller */
        dosc_w16(c, c->ss, (uint16_t)(c->bp - 0x28u), (uint16_t)e->x);
        dosc_w16(c, c->ss, (uint16_t)(c->bp - 0x2Cu), (uint16_t)e->y);
        return 0;
    }
    args(c, a);
    switch (v) {
    case 0x0000077Du:                               /* G#2 (page, x, y, w, h): its handle, 1.. */
        if (e->cuts < 3) {
            memcpy(e->cut[e->cuts], a + 1, sizeof e->cut[0]);
            e->cuts++;
        }
        c->ax = (uint16_t)e->cuts;
        break;
    case 0x000007FBu:
        if (e->ask == ASK_TEXT) {                   /* behind the lines: the strip */
            return DOSC_WAIT;
        }
        if (c->ip == 0x1152u || c->ip == 0x1349u) { /* a trophy */
            int k = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x2Au));
            if (e->ask == ASK_COPY) {
                memcpy(e->a, a, sizeof e->a);
                return DOSC_WAIT;
            }
            if (k < 0 || k >= PDOS_LEADER_PORTRAITS) {
                break;                              /* a portrait beyond 13 has no cell */
            }
            e->n++;
        }
        (void)drawn(e, c, v, a);
        break;
    case 0x0000084Du:                               /* G#32 (port, x, y, handle) */
        if (a[3] >= 1 && a[3] <= 3) {
            cut_sprite(e->p->s, a[1], a[2], e->pp->king, e->cut[a[3] - 1]);
        }
        break;
    case 0x1FA10254u:                               /* (page, name): SLAM1, whole */
        rows_at(&e->m->page[1], e->pp->slam1, 0, 0);
        break;
    case 0x1FA101A2u:                               /* (page, x, y, name, 0): SLAM2 */
        rows_at(&e->m->page[1], e->pp->slam2, a[1], a[2]);
        break;
    case 0x018200B3u: {                             /* the two lines, each with its shadow first */
        const char *s = e->line[(e->lines++ / 2) & 1];
        if (s != NULL) {
            centred(e->p, s, a[1], a[2], (uint16_t)a[3]);
        }
        break;
    }
    default:
        (void)drawn(e, c, v, a);
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* the machine with the trophies cq (or none) */
static void conq_begin(DosCpu *c, End *e, PdosMach *m, const PdosConqPics *pp, const PdosConq *cq)
{
    unsigned i;
    begin(c, e, 0, conq_hook);
    e->m = m;
    e->p = m != NULL ? pdos_mach_port(m, 0) : NULL;
    e->pp = pp;
    own_w(c, 0xD762u, m != NULL && m->vga);
    own_w(c, 0x642Cu, (int)SEG_TROPHIES);
    own_w(c, 0x642Eu, (int)SEG_TROPHIES);           /* the faces' places: the caller's, see conq_hook */
    own_w(c, 0x6430u, (int)SEG_TROPHIES);
    for (i = 0u; i < (unsigned)PDOS_CONQ_SLOTS; i++) {
        dosc_w8(c, SEG_TROPHIES, (uint16_t)(TROPHIES + i), cq != NULL ? (uint8_t)cq->slot[i] : 0xFFu);
    }
    *own_ds(c, 0xB1D4u) = cq != NULL ? (uint8_t)cq->count : 0u;
    if (pp != NULL) {                               /* O9:0FFD..1051: the head and the mouths */
        (void)own_at(c, rc_replay, OWN_OVL, 0x0FFDu);
    }
}

static void conq_out(const DosCpu *c, PdosConq *cq)
{
    unsigned i;
    for (i = 0u; i < (unsigned)PDOS_CONQ_SLOTS; i++) {
        cq->slot[i] = (int8_t)dosc_r8(c, SEG_TROPHIES, (uint16_t)(TROPHIES + i));
    }
    cq->count = (int8_t)*own_ds(c, 0xB1D4u);
}

void pdos_conq_reset(PdosConq *c)
{
    DosCpu vm86;
    End e;
    conq_begin(&vm86, &e, NULL, NULL, NULL);
    (void)own_at(&vm86, rc_replay, OWN_OVL, 0x0DF4u);
    conq_out(&vm86, c);
}

int pdos_conq_add(PdosConq *c, int portrait)
{
    DosCpu vm86;
    End e;
    conq_begin(&vm86, &e, NULL, NULL, c);
    own_fw(&vm86, -0x32, portrait);
    (void)own_at(&vm86, rc_replay, OWN_OVL, 0x1254u);
    conq_out(&vm86, c);
    return own_fr(&vm86, -0x26);
}

/* the copy the program makes of portrait k's trophy at place i */
static void conq_copy(int i, int k, int16_t a[8])
{
    DosCpu c;
    End e;
    conq_begin(&c, &e, NULL, NULL, NULL);
    e.ask = ASK_COPY;
    dosc_w8(&c, SEG_TROPHIES, (uint16_t)(TROPHIES + (unsigned)i), (uint8_t)k);
    own_fw(&c, -0x2E, i);
    (void)own_at(&c, rc_replay, OWN_OVL, 0x10DBu);
    memcpy(a, e.a, sizeof e.a);
}

void pdos_conq_cell(int k, int16_t r[4])
{
    int16_t a[8];
    conq_copy(0, k, a);
    memcpy(r, a + 1, 4u * sizeof r[0]);
}

void pdos_conq_place(int i, int16_t *x, int16_t *y)
{
    int16_t a[8];
    conq_copy(i, 0, a);
    *x = a[6];
    *y = a[7];
}

void pdos_conq_slam1(PdosMach *m, const PdosConqPics *pp)
{
    DosCpu c;
    End e;
    conq_begin(&c, &e, m, pp, NULL);
    (void)own_at(&c, rc_replay, OWN_OVL, 0x1059u);          /* to 1069 */
}

int pdos_conq_show(PdosMach *m, const PdosConqPics *pp, const PdosConq *c, int16_t x, int16_t y)
{
    DosCpu vm86;
    End e;
    conq_begin(&vm86, &e, m, pp, c);
    e.x = x;
    e.y = y;
    own_fw(&vm86, -0x12, 1);                                 /* the cuts' handles */
    own_fw(&vm86, -0x36, 2);
    (void)own_at(&vm86, rc_replay, OWN_OVL, 0x1081u);        /* to 11D3 */
    return e.n;
}

void pdos_conq_palette(PdosDac *out, const PdosConqPics *pp)
{
    pdos_recipe_king(out, pp->slam1_pal, pp->king_pal);     /* O9:1208..1242 */
}

int pdos_conq_rebuild(PdosMach *m, const PdosConqPics *pp, const PdosConq *c)
{
    DosCpu vm86;
    End e;
    conq_begin(&vm86, &e, m, pp, c);
    (void)own_at(&vm86, rc_replay, OWN_OVL, 0x12A3u);        /* to 1358 */
    return e.n;
}

/* the lines of a leader (O9:13E3 to 1490) or the last ones with their panel (0E5B to 0F35) */
static void conq_text(PdosMach *m, const char *line1, const char *line2, uint16_t from)
{
    PdosPort p = *pdos_mach_port(m, 0);
    DosCpu c;
    End e;
    conq_begin(&c, &e, m, NULL, NULL);
    e.ask = ASK_TEXT;
    p.font = CONQ_FONT;                                     /* O9:0E33 */
    e.p = &p;
    e.line[0] = line1;
    e.line[1] = line2;
    (void)own_at(&c, rc_replay, OWN_OVL, from);
}

void pdos_conq_lines(PdosMach *m, const char *line1, const char *line2)
{
    conq_text(m, line1, line2, 0x13E3u);
}

void pdos_conq_final(PdosMach *m, const char *line1, const char *line2)
{
    conq_text(m, line1, line2, 0x0E5Bu);
}

void pdos_conq_strip(PdosMach *m, const PdosConqPics *pp, int16_t x, int16_t y)
{
    DosCpu c;
    End e;
    conq_begin(&c, &e, m, pp, NULL);
    own_fw(&c, -0x28, x);
    own_fw(&c, -0x2C, y);
    own_fw(&c, -0x30, 3);
    (void)own_at(&c, rc_replay, OWN_OVL, 0x1490u);          /* to 14CE */
}

void pdos_conq_page1_shown(PdosMach *m)
{
    DosCpu c;
    End e;
    conq_begin(&c, &e, m, NULL, NULL);
    (void)own_at(&c, rc_replay, OWN_OVL, 0x1520u);          /* to 1540 */
}

/* ---- OPT-GFX-PC98-06: the PC-98's conqueror ending and conquered leader, OVL11 1000:0FAE and 1160 ---- */
#define PAL98 0xBEF6u                       /* the program's palette */

static int conq98_hook(DosCpu *c, int kind, uint32_t v)
{
    End *e = (End *)c->ctx;
    int16_t a[8];
    args(c, a);
    switch (v) {
    case 0x00DC0255u:
        if (e->ask == ASK_TEXT) {                   /* behind the part wanted */
            return DOSC_WAIT;
        }
        (void)drawn98(e, c, v, a);
        break;
    case 0x1A1B0392u:                               /* sprite a[0] of the sheet: its handle, 1.. */
        c->ax = (uint16_t)(a[0] + 1);
        break;
    case 0x00DC02B0u:                               /* (port, x, y, handle) */
        if (a[3] > 0) {
            pdos_p98_sprite(&e->m->page[PDOS_CONQ98_PAGE], e->slam2, (uint32_t)(a[3] - 1), a[1], a[2]);
            e->n++;
        }
        break;
    case 0x1A1B0302u:                               /* (page, name, palette, ..): SLAM1 */
        e->n = e->slam1 != NULL && pdos_load_p98_pic(e->m, PDOS_CONQ98_PAGE, e->slam1, 1, 0);
        if (!e->n) {
            return DOSC_WAIT;
        }
        own_put(c, PAL98, e->slam1->rgb4, sizeof e->slam1->rgb4);
        break;
    case 0x032100E0u: {                             /* the two lines, each with its shadow first */
        const char *s = e->line[(e->lines++ / 2) & 1];
        int16_t x;
        int16_t y;
        PdosPort q = pdos_p98_at(e->p, a[1], a[2], &x, &y);
        if (s != NULL) {
            centred(&q, s, x, y, (uint16_t)a[3]);
        }
        break;
    }
    default:
        (void)drawn98(e, c, v, a);
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void conq98_begin(DosCpu *c, End *e, PdosMach *m)
{
    begin(c, e, 1, conq98_hook);
    e->m = m;
    e->p = m != NULL ? pdos_mach_port(m, 0) : NULL;
    own_w(c, 0x40C6u, 0);                           /* SLAM1 is not loaded */
    own_put(c, 0x40C8u, g_trophy98, sizeof g_trophy98);
}

int pdos_conq98_sprite(int portrait)
{
    DosCpu c;
    End e;
    if (portrait < 0 || portrait >= PDOS_LEADER_PORTRAITS) {
        return -1;
    }
    conq98_begin(&c, &e, NULL);
    (void)own_at(&c, rc_replay98, OWN_OVL98, 0x1234u);      /* to 1285: the sprites by portrait */
    return own_fr(&c, -0x52 + 2 * portrait) - 1;
}

int pdos_conq98_x(int victim)
{
    return victim >= 0 && victim < 7 ? (int16_t)(uint16_t)(g_trophy98[2 * victim] | (g_trophy98[2 * victim + 1] << 8)) : -1;
}

int pdos_conq98_slam1(PdosMach *m, const PdosP98Pic *slam1, uint8_t pal[16][3])
{
    DosCpu c;
    End e;
    conq98_begin(&c, &e, m);
    e.ask = ASK_TEXT;                                       /* the copy to the screen is pdos_conq98_bg's */
    e.slam1 = slam1;
    (void)own_at(&c, rc_replay98, OWN_OVL98, 0x11A0u);      /* to 11D8: the picture, its last colour white */
    if (!e.n) {
        return 0;
    }
    memcpy(pal, own_ds(&c, PAL98), 48u);
    return 1;
}

void pdos_conq98_bg(PdosMach *m)
{
    DosCpu c;
    End e;
    conq98_begin(&c, &e, m);
    (void)own_at(&c, rc_replay98, OWN_OVL98, 0x11D8u);      /* to 11F8 */
}

void pdos_conq98_lines(PdosMach *m, const char *line1, const char *line2, int final)
{
    PdosPort p = *pdos_mach_port(m, 0);
    DosCpu c;
    End e;
    conq98_begin(&c, &e, m);
    e.ask = ASK_TEXT;
    p.font = CONQ98_FONT;                                   /* 1000:1002 */
    e.p = &p;
    e.line[0] = line1;
    e.line[1] = line2;
    (void)own_at(&c, rc_replay98, OWN_OVL98, final ? 0x102Au : 0x1356u);
}

int pdos_conq98_strip(PdosMach *m, const PdosP98Spc *slam2, int portrait, int victim)
{
    DosCpu c;
    End e;
    conq98_begin(&c, &e, m);
    if (slam2 != NULL && portrait >= 0 && portrait < PDOS_LEADER_PORTRAITS && victim >= 0 && victim < 7) {
        e.slam2 = slam2;
        (void)own_at(&c, rc_replay98, OWN_OVL98, 0x1234u);
        own_fw(&c, -0x14, portrait);
        c.si = (uint16_t)(2 * victim);
    } else {
        own_fw(&c, -0x52, 0);                               /* no sprite */
        own_fw(&c, -0x14, 0);
    }
    (void)own_at(&c, rc_replay98, OWN_OVL98, 0x1498u);      /* to 14DA: the strip to page 2, the trophy on it */
    return e.n;
}
/* ---- end of extension D7n ---- */
