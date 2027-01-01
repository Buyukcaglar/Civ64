/*
 * test_pdos_news.c - the DOS newspaper, New Cabinet, the discoveries and the quiz of extension D7i
 * (present/dos/pdos_scn_news.c; docs/verify/BRIEF-d7.md unit D7i, decisions 5 and 6; SCENES-PLAY 7.7, 7.10, 7.11, 7.15):
 *   - the newspaper O21:0000: the fills and rules, the masthead centred in font 5 with DOS's ornaments beside a name
 *     narrower than 200 pixels and none beside a wider one, the tag twice, the price and date, the slogan, the
 *     masthead's width returned; the torn edge (16 shapes at 20 k, 100 - random(2)): the same per seed, 16 draws of
 *     the presentation's generator each, other instances other edges, none with the mode -2;
 *   - the box of R:1D05:0018: its layout (right x + W + 8, bottom y + lines h + 6), framed at an even y with its
 *     outline, frameless at an odd y;
 *   - OPT-GFX-PC98-06, the PC-98's OVL21 on a port of k 2: the strip's fills and one-pixel lines at PC-98 pixels in
 *     BASE.PIC's colours (16 + c), the text at DOS's places doubled, the ornaments below C8h PC-98 pixels (none beside
 *     a masthead DOS would decorate), the torn edge (16 sprites at (40 k, 200 - random(2)), 16 draws), the box in
 *     play's colour words at (160, 256);
 *   - New Cabinet's bottom half O5:1C38..1D01: the fill, the title, the four portraits from page 2 (160 + 40 i, 140) at
 *     (20 + 80 i, 118), the titles without their last character at (80 i + 40, 180 / 186);
 *   - the ICONPG cell: O8:16C4's first match (sign-extended), O8:16F7's rectangle (the DOS places (119, 62) and
 *     (119, 53), the clip at 319, the narrowing at the left edge), no cell; the discovery sentence from DOS's words and
 *     the core's names; pdos_recipe_discovery (entries 0..84 the discovr palette's); the discovery page (the picture,
 *     its palette at once, the cell);
 *   - through the module with synthetic probes and events (pdos_profile.c's order, the scene and shadow engines and
 *     the shadow owner "report"): the A newspaper (nothing on page 0, no row ready, the window claimed and its drawing
 *     absorbed, a bitmap made in the scene declined, the DOS slogan, the end at the window's destruction); the
 *     newspaper over an N scene (rows 101 and 25 ready, page 0 drawn, restored at the end); New Cabinet (rows 119 and
 *     25, the play palette, the pointer shown); the discovery (rows 23 and 24, the picture and its palette at once,
 *     DOS's sentence, the cell, the 30-step fade on the timeline to the recipe, the steps logged); the quiz (the
 *     0FDh screen and R:1DC4:047D's palette, the title, the KING section in colour 12 and the question lines at Y0,
 *     the cell at (58, Y0 + 64), the pages, the answers' fill and the pointer shown for them, CORRECT in colour 9
 *     over its fill, the exit kind R:0238:1B44; a first question without CORRECT: no exit fade).
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h), the emulated memory is a table of the
 * test's own and every query is injected (PdosNewsQ, PdosShadowQ, PdosReportQ): no emulation runs.  The fonts, the
 * pictures, the shape, the tables and the texts are synthetic and hand-written; no DOS byte is held.
 * Usage: test_pdos_news <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_rand.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_reskin.h"            /* DEF-1: pdos_reskin_a_rects */
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_news.h"
#include "../present/dos/pdos_scn_report.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_shapes98.h"
#include "../present/dos/pdos_tl.h"
#include "../present/dos/pdos_ui.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the core's globals and call sites the module reads (pdos_scn_news.c) */
#define VA_MESSAGE_TEXT 0x12D824FAu
#define VA_CIV_ADJECTIVES 0x12D803DAu
#define VA_RESEARCH_TARGET 0x12D00062u
#define DSTR_SCIENTISTS 0x14203643u
#define DSTR_WISE 0x1420364Fu
#define DSTR_SECRET 0x14203659u
#define DSTR_END 0x14203674u
#define RA_ANY 0x10001000u
#define RA_NEWS_DLG 0x11380026u
#define RA_NEWS_NAME 0x1138049Bu
#define RA_NEWS_TAG 0x113804E3u
#define RA_NEWS_PRICE 0x1138053Au
#define RA_NEWS_DATE 0x11380565u
#define RA_NEWS_SLOGAN_LOAD 0x113805B2u
#define RA_NEWS_CABINET 0x1138020Fu
#define RA_NEWS_COPY 0x11380608u
#define RA_CABINET 0x10E83363u
#define RA_DISC_DLG 0x11702472u
#define RA_DISC_NEWS 0x117026A0u
#define RA_QUIZ_DLG 0x11780041u
#define RA_QUIZ_TITLE 0x1178010Bu
#define RA_QUIZ_PIC 0x117801EDu
#define RA_QUIZ_PAGES 0x11780344u
#define RA_QUIZ_MENU 0x117805C3u
#define RA_SHOW_CITY 0x101C0105u

#define ARGS 0x30000100u
#define STR1 0x31000100u
#define STR2 0x31000200u
#define WND 0x0148u                             /* the newspaper's window (dialog 148) */
#define WND2 0x0149u                            /* the discovery's (146) */
#define WND3 0x014Au                            /* the quiz's (149) */
#define BMP 0x0B10u                             /* a bitmap the scene makes */
#define BMP_OLD 0x0B20u                         /* one made before the scene */

/* ---- the emulated memory ------------------------------------------------------------------------------- */
#define NSEG 6
static const uint16_t g_sel[NSEG] = {0x12D8u, 0x12D0u, 0x13C8u, 0x1420u, 0x3000u, 0x3100u};
static uint8_t g_mem[NSEG][65536];

static uint8_t *seg_of(uint32_t vptr)
{
    int i;
    for (i = 0; i < NSEG; i++) {
        if (g_sel[i] == (uint16_t)(vptr >> 16)) {
            return g_mem[i];
        }
    }
    return NULL;
}

static uint32_t m_read(uint32_t vptr, void *dst, uint32_t n)
{
    uint8_t *s = seg_of(vptr);
    uint32_t i;
    if (s == NULL) {
        return 0u;
    }
    for (i = 0u; i < n; i++) {
        ((uint8_t *)dst)[i] = s[(vptr + i) & 0xFFFFu];
    }
    return n;
}

static void w16(uint32_t vptr, uint16_t v)
{
    uint8_t *s = seg_of(vptr);
    s[vptr & 0xFFFFu] = (uint8_t)(v & 0xFFu);
    s[(vptr + 1u) & 0xFFFFu] = (uint8_t)(v >> 8);
}

static void wstr(uint32_t vptr, const char *t)
{
    uint8_t *s = seg_of(vptr);
    size_t i;
    for (i = 0u; i <= strlen(t); i++) {
        s[(vptr + i) & 0xFFFFu] = (uint8_t)t[i];
    }
}

static void argw(unsigned i, int v)
{
    w16(ARGS + 2u * i, (uint16_t)(int16_t)v);
}

static void argp(unsigned i, uint32_t vptr)
{
    w16(ARGS + 2u * i, (uint16_t)(vptr & 0xFFFFu));
    w16(ARGS + 2u * i + 2u, (uint16_t)(vptr >> 16));
}

/* ---- the synthetic data -------------------------------------------------------------------------------- */
static uint8_t g_shape_px[20 * 9];
static const PdosShape g_shape = {20u, 9u, g_shape_px, 1u};
static uint8_t g_shape98_px[42 * 20];                  /* OPT-GFX-PC98-06: a PC-98 sprite of 41 x 20 (k 2) */
static const PdosShape g_shape98 = {21u, 10u, g_shape98_px, 2u};
static uint8_t g_disc_px[320 * 200];
static uint8_t g_icon2_px[320 * 200];
static PdosPic g_disc1, g_disc2, g_icon2, g_iconpal, g_discpal, g_sp256pal;
static uint8_t g_tab[72];

static void pal_pic(PdosPic *p, int r, int gr, int b, int step)
{
    int i;
    memset(p, 0, sizeof *p);
    p->has_m0 = 1u;
    p->m0_first = 0u;
    p->m0_last = 255u;
    for (i = 0; i < 256; i++) {
        p->m0[3 * i] = (uint8_t)((r + step * i) & 63);
        p->m0[3 * i + 1] = (uint8_t)gr;
        p->m0[3 * i + 2] = (uint8_t)b;
    }
}

static void build_data(void)
{
    int i;
    memset(g_shape_px, 7, sizeof g_shape_px);
    memset(g_shape98_px, 23, sizeof g_shape98_px);
    memset(g_disc_px, 40, sizeof g_disc_px);
    memset(g_icon2_px, 52, sizeof g_icon2_px);
    pal_pic(&g_disc1, 3, 4, 5, 0);
    g_disc1.w = 320u;
    g_disc1.h = 200u;
    g_disc1.px = g_disc_px;
    g_disc2 = g_disc1;
    pal_pic(&g_icon2, 0, 0, 0, 0);
    g_icon2.w = 320u;
    g_icon2.h = 200u;
    g_icon2.px = g_icon2_px;
    pal_pic(&g_iconpal, 1, 2, 3, 1);
    pal_pic(&g_discpal, 9, 9, 9, 0);
    pal_pic(&g_sp256pal, 20, 21, 22, 0);
    for (i = 0; i < 72; i++) {
        g_tab[i] = (uint8_t)(i + 10);
    }
    g_tab[0] = 0xFFu;                            /* advance -1 at cell 0 (sign-extended) */
    g_tab[13] = 5u;                              /* advance 5: cells 13 and 20, the first counts */
    g_tab[20] = 5u;
}

static const PdosPic *q_pic(int file)
{
    if (file == PDOS_F_DISCOVR1_PIC) {
        return &g_disc1;
    }
    if (file == PDOS_F_DISCOVR2_PIC) {
        return &g_disc2;
    }
    if (file == PDOS_F_ICONPG1_PIC + 1) {
        return &g_icon2;
    }
    if (file == PDOS_F_ICONPG1_PAL) {
        return &g_iconpal;
    }
    if (file == PDOS_F_DISCOVR1_PAL || file == PDOS_F_DISCOVR2_PAL) {
        return &g_discpal;
    }
    if (file == PDOS_F_SP256_PAL) {
        return &g_sp256pal;
    }
    return NULL;
}

static const uint8_t *q_tab(int table, uint32_t *len)
{
    if (table == PDOS_T_ICONPG_ADVANCE) {
        *len = 72u;
        return g_tab;
    }
    *len = 0u;
    return NULL;
}

static const char *const ORN[2] = {",-.", ",-."};
static const char *const PRESS[1] = {"AB\n"};
static const char *const DISC[5] = {" SC", " WM", "\nDT\nOF ", " ", "!\n"};
static const char *const QUIZL[2] = {"QQ", "RR"};
static const char *const CAPS[7] = {"X", "X", "X", "AB:", "CD:", "EF:", "GH:"};

static const uint8_t *q_str(int table, uint32_t i, uint32_t *len)
{
    const char *s = NULL;
    if (table == PDOS_T_NEWS_ORNAMENT && i < 2u) {
        s = ORN[i];
    } else if (table == PDOS_T_NEWS_PRESS && i < 1u) {
        s = PRESS[i];
    } else if (table == PDOS_T_DISCOVERY_TEXTS && i < 5u) {
        s = DISC[i];
    } else if (table == PDOS_T_QUIZ_TEXTS && i < 2u) {
        s = QUIZL[i];
    } else if (table == PDOS_T_REPORT_CAPTIONS && i < 7u) {
        s = CAPS[i];
    }
    *len = s != NULL ? (uint32_t)strlen(s) : 0u;
    return (const uint8_t *)s;
}

static const char *const SECT[][2] = {
    {"*QUIZ", "AB^ CD "}, {"*QUIZ2", "AB "}, {"*CORRECT", "CC "}, {"*INCORRECT", "II "}, {"*NEWSB", "SLOGAN "},
};

static int q_section(int file, const char *name, const uint8_t **text, uint32_t *len)
{
    size_t i;
    if (file != PDOS_F_KING_TXT) {
        return -1;
    }
    for (i = 0u; i < sizeof SECT / sizeof SECT[0]; i++) {
        if (strcmp(name, SECT[i][0]) == 0) {
            *text = (const uint8_t *)SECT[i][1];
            *len = (uint32_t)strlen(SECT[i][1]);
            return 1;
        }
    }
    return -1;
}

static const PdosShape *q_shape(int family, int index)
{
    return family == PDOS_SH_NEWS && index == 0 ? &g_shape : NULL;
}

static const PdosNewsQ g_nq = {m_read, q_pic, q_tab, q_str, q_section, q_shape};

static int q_dc(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    (void)hdc;
    (void)kind;
    (void)key;
    return 0;
}

static int q_wnd(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (hwnd != WND && hwnd != WND2 && hwnd != WND3) {
        return 0;
    }
    *w = 512;
    *h = 320;
    return 1;
}

static int q_font(uint32_t ra)
{
    (void)ra;
    return 1;
}

static const PdosPic *q_nopic(int file)
{
    (void)file;
    return NULL;
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, m_read, NULL};
static const PdosReportQ g_rq = {m_read, q_font, q_nopic, NULL};

/* ---- the synthetic fonts: six equal fonts, codes 20h..5Ah, every glyph but the space a solid 8 x 3 block -------- */
#define F_FIRST 0x20
#define F_LAST 0x5A
#define F_K (F_LAST - F_FIRST + 1)
#define F_P 22
static uint8_t g_font[F_P + 4 * 2 * F_K];   /* height 3 + extra 1 rows (the last one empty) */
static PdosFontSet g_set;

static void build_font(void)
{
    int i, r;
    memset(g_font, 0, sizeof g_font);
    g_font[0] = 6u;                    /* six fonts */
    for (i = 0; i < 6; i++) {
        g_font[2 + 2 * i] = (uint8_t)F_P;   /* all at the same bitmap */
    }
    g_font[F_P - 8] = (uint8_t)F_FIRST;
    g_font[F_P - 7] = (uint8_t)F_LAST;
    g_font[F_P - 6] = 2u;              /* two bytes per row */
    g_font[F_P - 5] = 8u;              /* fixed width 8 */
    g_font[F_P - 4] = 3u;              /* height */
    g_font[F_P - 3] = 1u;              /* spacing */
    g_font[F_P - 2] = 1u;              /* line spacing */
    for (r = 0; r < 3; r++) {
        for (i = 1; i < F_K; i++) {    /* glyph 0 (the space) empty */
            g_font[F_P + r * 2 * F_K + 2 * i] = 0xFFu;
        }
    }
}

/* ---- the step log ------------------------------------------------------------------------------------- */
#define LOG_MAX 64
static struct {
    char op[24];
    int32_t arg;
} g_log[LOG_MAX];
static int g_nlog;

static void log_fn(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (g_nlog < LOG_MAX) {
        (void)snprintf(g_log[g_nlog].op, sizeof g_log[g_nlog].op, "%s", s->op);
        g_log[g_nlog].arg = s->arg;
    }
    g_nlog++;
}

static int logged(const char *op, int32_t arg)
{
    int i;
    for (i = 0; i < g_nlog && i < LOG_MAX; i++) {
        if (strcmp(g_log[i].op, op) == 0 && g_log[i].arg == arg) {
            return i + 1;
        }
    }
    return 0;
}

/* ---- events and probes: pdos_profile.c's order ---------------------------------------------------------- */
static uint64_t g_t;

static void ev(ObsEvent *e)
{
    pdos_scene_on_event(e);
    pdos_report_on_event(e);
    pdos_news_on_event(e);
    pdos_shadow_on_event(e);
}

static void pin(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_scene_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_report_on_probe(&p);
    pdos_news_on_probe(&p);
}

static void pout(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_shadow_on_probe(&p);
    pdos_report_on_probe(&p);
    pdos_news_on_probe(&p);
    pdos_scene_on_probe(&p);
}

static void ev_dlg(uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e = pdos_mkevent(OBS_WND_CREATE, hwnd, g_t += 100u);
    ev(&e);
    e = pdos_mkevent(OBS_DLG_CREATE, hwnd, g_t += 100u);
    e.u.create.tmpl = tmpl;
    ev(&e);
}

static void ev_destroy(uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(OBS_WND_DESTROY, hwnd, g_t += 100u);
    ev(&e);
}

static void ev_bitmap(uint16_t h)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, g_t += 100u);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_CREATE;
    e.u.bmp.w = 512;
    e.u.bmp.h = 320;
    ev(&e);
}

/* a FILLRECT of the whole window */
static void ev_fill(uint16_t hwnd)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_FILLRECT;
    d.screen = 1u;
    d.rect.l = 0;
    d.rect.t = 0;
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* a core text probe: its far pointer as the first argument */
static void text_probe(uint16_t id, uint32_t ra, const char *t)
{
    wstr(STR1, t);
    argp(0u, STR1);
    pin(id, ra);
}

/* LoadTextResource(prefix, name) */
static void load_text(uint32_t ra, const char *prefix, const char *name)
{
    wstr(STR1, prefix);
    wstr(STR2, name);
    argp(0u, STR1);
    argp(2u, STR2);
    pin(OBS_P_LoadTextResource, ra);
}

static uint8_t px(const PdosSurf *s, int x, int y)
{
    return s->px[(size_t)y * (size_t)s->stride + (size_t)x];
}

static void setup(void)
{
    memset(g_mem, 0, sizeof g_mem);
    g_nlog = 0;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_report_set_query(&g_rq);
    pdos_report_reset();
    pdos_fx_reset();
    pdos_news_set_query(&g_nq);
    pdos_news_reset();
    pdos_news_set_log(log_fn, NULL);
}

/* ---- the newspaper (pure) ------------------------------------------------------------------------------- */
static void set_news(PdosNews *n, const char *name)
{
    memset(n, 0, sizeof *n);
    (void)snprintf((char *)n->headline, sizeof n->headline, "AB\nCD");
    (void)snprintf((char *)n->name, sizeof n->name, "%s", name);
    (void)snprintf((char *)n->tag, sizeof n->tag, "T");
    (void)snprintf((char *)n->price, sizeof n->price, "P");
    (void)snprintf((char *)n->date, sizeof n->date, "D");
    (void)snprintf((char *)n->slogan, sizeof n->slogan, "SLOGAN");
    (void)snprintf((char *)n->orn[0], sizeof n->orn[0], ",-.");
    (void)snprintf((char *)n->orn[1], sizeof n->orn[1], ",-.");
}

static void test_draw(void)
{
    PdosSurf s, s2;
    PdosPort p;
    PdosRand r;
    PdosNews n;
    int16_t w;
    int k, ok = 1, differ = 0;
    uint32_t calls;
    pdos_surf_init(&s, 320, 110, 0);
    pdos_surf_init(&s2, 320, 110, 0);
    set_news(&n, "AB");
    pdos_port_init(&p, &s, 1);
    pdos_fx_rand(&r, "newspaper", 0u);
    calls = pdos_rand_calls();
    w = pdos_news_draw(&p, &n, &g_shape, &r);
    CHECK(pdos_rand_calls() - calls == 16u, "the torn edge: 16 draws of the presentation's generator (%u)",
          (unsigned)(pdos_rand_calls() - calls));
    CHECK(w == 18, "the masthead's width in font 5 returned (%d)", w);
    CHECK(px(&s, 0, 0) == 15u && px(&s, 100, 60) == 15u && px(&s, 0, 1) == 15u && px(&s, 319, 1) == 15u,
          "O21:008C: the strip filled 15; the top rule from x 1 to 318");
    CHECK(px(&s, 5, 1) == 0u && px(&s, 5, 35) == 0u && px(&s, 1, 20) == 0u && px(&s, 318, 20) == 0u &&
          px(&s, 5, 97) == 0u, "O21:00AD..013A: the rules in colour 0");
    CHECK(px(&s, 9, 12) == 0u && px(&s, 269, 12) == 0u, "the ornaments at (8, 11) and (268, 11) (a name below 200)");
    CHECK(px(&s, 152, 12) == 0u && px(&s, 150, 12) == 15u, "the masthead centred at (160, 11)");
    CHECK(px(&s, 7, 4) == 0u && px(&s, 273, 4) == 0u, "the tag at (6, 3) and (272, 3)");
    CHECK(px(&s, 273, 29) == 0u && px(&s, 9, 29) == 0u, "the price at (272, 28), the date at (8, 28)");
    CHECK(px(&s, 134, 4) == 0u && px(&s, 132, 4) == 15u, "the slogan centred at (160, 3)");
    CHECK(px(&s, 17, 41) == 0u && px(&s, 17, 45) == 0u, "the headline from (16, 40), its line feed kept");
    for (k = 0; k < 16; k++) {
        int top = px(&s, 20 * k + 1, 99) == 7u;
        int low = px(&s, 20 * k + 1, 108) == 7u;
        ok &= (top != low) && px(&s, 20 * k + 1, 104) == 7u;
    }
    CHECK(ok, "the 16 shapes at (20 k, 99 or 100)");
    pdos_port_init(&p, &s2, 1);
    pdos_fx_rand(&r, "newspaper", 0u);
    (void)pdos_news_draw(&p, &n, &g_shape, &r);
    CHECK(memcmp(s.px, s2.px, (size_t)s.stride * (size_t)s.h) == 0, "the same instance: the same torn edge");
    for (k = 1; k < 4; k++) {
        memset(s2.px, 0, (size_t)s2.stride * (size_t)s2.h);
        pdos_port_init(&p, &s2, 1);
        pdos_fx_rand(&r, "newspaper", (uint32_t)k);
        (void)pdos_news_draw(&p, &n, &g_shape, &r);
        differ |= memcmp(s.px, s2.px, (size_t)s.stride * (size_t)s.h) != 0;
    }
    CHECK(differ, "other instances: other torn edges");
    memset(s.px, 0, (size_t)s.stride * (size_t)s.h);
    n.cabinet = 1u;
    pdos_port_init(&p, &s, 1);
    calls = pdos_rand_calls();
    (void)pdos_news_draw(&p, &n, &g_shape, &r);
    CHECK(pdos_rand_calls() == calls && px(&s, 1, 108) == 0u && px(&s, 1, 99) == 15u, "mode -2: no torn edge");
    set_news(&n, "AAAAAAAAAAAAAAAAAAAAAAA");
    memset(s.px, 0, (size_t)s.stride * (size_t)s.h);
    pdos_port_init(&p, &s, 1);
    w = pdos_news_draw(&p, &n, NULL, NULL);
    CHECK(w == 207 && px(&s, 9, 12) == 15u, "a masthead of 207 pixels: no ornaments");
    pdos_surf_free(&s);
    pdos_surf_free(&s2);
}

/* OPT-GFX-PC98-06: OVL21 1000:0000 on a port of k 2 (a 640-pixel strip, colours 16 + c) */
static uint8_t q98(const PdosSurf *s, int x, int y)
{
    return px(s, 2 * x, 2 * y) == px(s, 2 * x + 1, 2 * y + 1) ? px(s, 2 * x, 2 * y) : 0xFFu;
}

static void test_draw98(void)
{
    PdosSurf s;
    PdosPort p;
    PdosRand r;
    PdosNews n;
    PdosMenuBox b;
    int16_t w;
    int k, ok = 1;
    uint32_t calls;
    pdos_surf_init(&s, 640, 400, 0);
    s.k = 2u;
    set_news(&n, "AB");
    pdos_port_init(&p, &s, 1);
    CHECK(p.k == 2u, "a surface of k 2 gives a port of k 2");
    pdos_fx_rand(&r, "newspaper", 0u);
    calls = pdos_rand_calls();
    w = pdos_news_draw(&p, &n, &g_shape98, &r);
    CHECK(pdos_rand_calls() - calls == 16u && w == 18, "PC-98: 16 draws for the edge, the masthead's width (%d)", w);
    CHECK(px(&s, 0, 0) == 31u && px(&s, 639, 1) == 31u && px(&s, 639, 150) == 31u && px(&s, 8, 10) == 31u,
          "1000:009A: the strip 640 x 200 in BASE's 15 (31)");
    CHECK(px(&s, 1, 1) == 16u && px(&s, 638, 1) == 16u && px(&s, 5, 2) == 31u && px(&s, 5, 0) == 31u,
          "1000:00BB: the top line (1, 1)-(638, 1), one pixel");
    CHECK(px(&s, 0, 70) == 16u && px(&s, 639, 70) == 16u && px(&s, 5, 71) == 31u && px(&s, 5, 69) == 31u,
          "1000:00FA: the line at y 70, one pixel");
    CHECK(px(&s, 1, 40) == 16u && px(&s, 638, 40) == 16u && px(&s, 2, 40) == 31u && px(&s, 637, 40) == 31u &&
          px(&s, 0, 40) == 31u, "1000:010F, 012A: the sides at x 1 and 638, one pixel");
    CHECK(px(&s, 0, 194) == 16u && px(&s, 639, 194) == 16u && px(&s, 5, 195) == 31u && px(&s, 5, 193) == 31u,
          "1000:0144: the line at y 194, one pixel");
    CHECK(q98(&s, 9, 12) == 16u && q98(&s, 269, 12) == 16u, "the ornaments at (16, 22) and (536, 22) (36 < C8h)");
    CHECK(q98(&s, 152, 12) == 16u && q98(&s, 150, 12) == 31u, "the masthead centred at (320, 22)");
    CHECK(q98(&s, 7, 4) == 16u && q98(&s, 273, 4) == 16u, "the tag at (12, 6) and (544, 6)");
    CHECK(q98(&s, 273, 29) == 16u && q98(&s, 9, 29) == 16u, "the price at (544, 56), the date at (16, 56)");
    CHECK(q98(&s, 134, 4) == 16u && q98(&s, 132, 4) == 31u, "the slogan centred at (320, 6)");
    CHECK(q98(&s, 17, 41) == 16u && q98(&s, 17, 45) == 16u, "the headline from (32, 80), its line feed kept");
    for (k = 0; k < 16; k++) {
        int top = px(&s, 40 * k + 5, 199) == 23u;
        int low = px(&s, 40 * k + 5, 219) == 23u;
        ok &= (top != low) && px(&s, 40 * k + 5, 210) == 23u && (k == 15 || px(&s, 40 * k + 40, 210) == 23u);
    }
    CHECK(ok, "the 16 sprites (41 x 20) at (40 k, 199 or 200)");
    set_news(&n, "AAAAAAAAAAAA");
    memset(s.px, 0, (size_t)s.stride * (size_t)s.h);
    pdos_port_init(&p, &s, 1);
    w = pdos_news_draw(&p, &n, NULL, NULL);
    CHECK(w == 108 && q98(&s, 9, 12) == 31u && px(&s, 1, 210) == 0u,
          "a masthead of 108 DOS pixels (216 PC-98): no ornaments (DOS has them); no edge without its sprite");
    memset(s.px, 0, (size_t)s.stride * (size_t)s.h);
    pdos_port_init(&p, &s, 1);
    (void)pdos_news_box(pdos_ma(), &p, (const uint8_t *)"AB\n", 1, 80, 128, 1, &b);
    CHECK(b.p98 == PDOS_P98W_PLAY && b.x98 == 160 && b.y98 == 256 && px(&s, 160, 256) == 17u &&
          px(&s, 162, 258) == 18u, "1000:03E6: the box at (160, 256) in play's words (outline 1, field 2)");
    pdos_surf_free(&s);
}

static void test_box(void)
{
    PdosSurf s;
    PdosPort p;
    PdosMenuBox b;
    int n;
    pdos_compose_reset();
    pdos_surf_init(&s, 320, 200, 0);
    memset(s.px, 9, (size_t)s.stride * (size_t)s.h);
    pdos_port_init(&p, &s, 1);
    n = pdos_news_box(pdos_ma(), &p, (const uint8_t *)"AB\n", 1, 80, 128, 1, &b);
    CHECK(n == 1 && b.framed && b.right == 106 && b.bottom == 138, "R:1D05:0018 at (80, 128): framed, right %d bottom %d",
          b.right, b.bottom);
    CHECK(px(&s, 80, 128) == 0u, "the framed box's outline");
    n = pdos_news_box(pdos_ma(), &p, (const uint8_t *)"AB\nCD\n", 6, 96, 1, 0, &b);
    CHECK(n == 2 && !b.framed && b.nlines == 2 && px(&s, 96, 1) == 9u, "at an odd y: frameless, two lines, no frame");
    pdos_surf_free(&s);
}

static void test_cabinet(void)
{
    static const uint8_t titles[4][40] = {"AB:", "CD:", "EF:", "GH:"};
    PdosSurf *p0;
    PdosSurf *p2;
    int x, y;
    pdos_compose_reset();
    p0 = &pdos_mn()->page[0];
    p2 = &pdos_ma()->page[2];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    for (y = 140; y < 200; y++) {
        for (x = 160; x < 320; x++) {
            p2->px[(size_t)y * (size_t)p2->stride + (size_t)x] = (uint8_t)(20 + (x - 160) / 40);
        }
    }
    pdos_news_cabinet(pdos_mn(), pdos_ma(), (const uint8_t *)"NC", titles);
    CHECK(px(p0, 5, 99) == 3u && px(p0, 5, 100) == 15u && px(p0, 0, 199) == 15u, "O5:1C38: rows 100..199 filled 15");
    CHECK(px(p0, 152, 103) == 0u && px(p0, 150, 103) == 15u, "the title centred at (160, 102)");
    CHECK(px(p0, 25, 123) == 20u && px(p0, 105, 123) == 21u && px(p0, 185, 123) == 22u && px(p0, 265, 123) == 23u &&
          px(p0, 59, 177) == 20u && px(p0, 60, 123) == 15u, "the portraits of page 2 (160 + 40 i, 140) at (20 + 80 i, 118)");
    CHECK(px(p0, 32, 181) == 0u && px(p0, 30, 181) == 15u && px(p0, 112, 187) == 0u && px(p0, 110, 187) == 15u &&
          px(p0, 112, 181) == 15u, "the titles without their colon at (80 i + 40, 180) and (.., 186) for odd i");
}

static void test_cell_text(void)
{
    static const uint8_t *const w[5] = {(const uint8_t *)" SC", (const uint8_t *)" WM", (const uint8_t *)"\nDT\nOF ",
                                        (const uint8_t *)" ", (const uint8_t *)"!\n"};
    PdosNewsCell c;
    PdosDac d;
    uint8_t out[64];
    PdosMach *m;
    int ok = 1, i;
    CHECK(pdos_news_cell(g_tab, 72u, 5) == 13 && pdos_news_cell(g_tab, 72u, -1) == 0 &&
          pdos_news_cell(g_tab, 72u, 99) == -1 && pdos_news_cell(NULL, 72u, 5) == -1,
          "O8:16C4: the first match, sign-extended; none");
    CHECK(pdos_news_cell_rect(13, 174, 96, &c) && c.file == PDOS_F_ICONPG1_PIC + 1 && c.sx == 112 && c.sy == 70 &&
          c.w == 110 && c.h == 68 && c.dx == 119 && c.dy == 62, "cell 13 at (174, 96): ICONPG2 (112, 70) to (119, 62)");
    CHECK(pdos_news_cell_rect(13, 174, 87, &c) && c.dy == 53, "at (174, 87): (119, 53)");
    CHECK(pdos_news_cell_rect(2, 174, 96, &c) && c.sx == 223 && c.w == 96, "O8:16F7: clipped at x 319");
    CHECK(pdos_news_cell_rect(0, 30, 96, &c) && c.sx == 26 && c.w == 60 && c.dx == 0, "narrowed at the left edge");
    CHECK(!pdos_news_cell_rect(-1, 174, 96, &c) && !pdos_news_cell_rect(72, 174, 96, &c), "no cell");
    (void)pdos_news_disc_text((const uint8_t *)"RO", 0, (const uint8_t *)"WR", w, out, sizeof out);
    CHECK(strcmp((const char *)out, "RO SC\nDT\nOF WR!\n") == 0, "R:0ADE:178C..1849: the scientists' sentence");
    (void)pdos_news_disc_text((const uint8_t *)"RO", 1, (const uint8_t *)"WR", w, out, sizeof out);
    CHECK(strcmp((const char *)out, "RO WM\nDT\nOF WR!\n") == 0, "the wise men's");
    pdos_recipe_discovery(&d, &g_iconpal, &g_discpal);
    for (i = 0; i < 256; i++) {
        const PdosPic *src = i < 85 ? &g_discpal : &g_iconpal;
        ok &= d.v[i][0] == src->m0[3 * i] && d.v[i][1] == src->m0[3 * i + 1] && d.v[i][2] == src->m0[3 * i + 2];
    }
    CHECK(ok, "the discovery recipe: entries 0..84 the discovr palette's, the others ICONPG1.PAL's");
    pdos_compose_reset();
    m = pdos_mn();
    (void)pdos_news_cell_rect(13, 174, 96, &c);
    (void)pdos_news_disc_page(m, &g_disc1, 0, out, &g_icon2, &c);
    CHECK(px(&m->page[0], 5, 150) == 40u && px(&m->page[0], 120, 63) == 52u && px(&m->page[0], 228, 129) == 52u &&
          px(&m->page[0], 229, 63) == 40u && px(&m->page[0], 120, 130) == 40u, "the picture, the cell at (119, 62)");
    CHECK(m->dac.v[7][0] == 3u && m->dac.v[7][1] == 4u, "the picture's palette at once");
}

/* ---- through the module ---------------------------------------------------------------------------------- */
static void news_texts(void)
{
    text_probe(OBS_P_DrawCenteredScreenText, RA_NEWS_NAME, "AB");
    text_probe(OBS_P_DrawScreenText, RA_NEWS_TAG, "T");
    text_probe(OBS_P_DrawScreenText, RA_NEWS_PRICE, "P");
    text_probe(OBS_P_DrawScreenText, RA_NEWS_DATE, "D");
    load_text(RA_NEWS_SLOGAN_LOAD, "KNG", "NEWSB");
}

/* DEF-1: the drawn A newspaper's rectangles (the strip with its torn edge, the box) while its elements are set, also
 * among pdos_reskin_a_rects' (the windowless canvas's floats, the zoom layer's covers) */
static PresentRect g_ar[4];

static void news_a_rects(void)
{
#if CIV_OBSERVER
    PresentRect r[16];
    int n;
    int i;
    int found = 0;
    CHECK(pdos_news_a_rects(g_ar, 4) == 0, "DEF-1: drawn, not yet placed: no rectangle");
    pdos_news_test_place(10, 20);
    n = pdos_news_a_rects(g_ar, 4);
    CHECK(n == 2 && g_ar[0].l == 10 && g_ar[0].t == 20 && g_ar[0].r == 10 + 640 && g_ar[0].b == 20 + 220,
          "DEF-1: the strip with its torn edge: 640 x 220 at (10, 20) (%d: %d %d %d %d)", n, (int)g_ar[0].l,
          (int)g_ar[0].t, (int)g_ar[0].r, (int)g_ar[0].b);
    CHECK(n == 2 && g_ar[1].l == 10 + 160 && g_ar[1].t == 20 + 256 && g_ar[1].r > g_ar[1].l && g_ar[1].b > g_ar[1].t &&
          (g_ar[1].r - g_ar[1].l) % 2 == 0 && (g_ar[1].b - g_ar[1].t) % 2 == 0,
          "DEF-1: the box at DOS (80, 128), its size at 2x: (%d, %d) to (%d, %d)", (int)g_ar[1].l, (int)g_ar[1].t,
          (int)g_ar[1].r, (int)g_ar[1].b);
    CHECK(pdos_compose_elem_count(PDOS_CV_A) == 3, "DEF-1: three A elements set");
    n = pdos_reskin_a_rects(r, 16);
    for (i = 0; i < n; i++) {
        found += memcmp(&r[i], &g_ar[0], sizeof r[i]) == 0 || memcmp(&r[i], &g_ar[1], sizeof r[i]) == 0;
    }
    CHECK(found == 2, "DEF-1: both among pdos_reskin_a_rects' (%d of %d)", found, n);
    CHECK(pdos_news_a_rects(g_ar, 1) == 1, "DEF-1: at most max");
#endif
}

static void test_news_a(void)
{
    PdosSurf *p0;
    PdosShadowRes res;
    void *sctx = NULL;
    const PdosNewsDiag *d = pdos_news_diag();
    setup();
    p0 = &pdos_mn()->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    ev_bitmap(BMP_OLD);
    wstr(VA_MESSAGE_TEXT, "AB\rCD");
    argw(0u, -1);
    pin(OBS_P_ShowNewspaper, RA_ANY);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NEWS && pdos_news_on_a() && pdos_news_pointer_hidden(),
          "ShowNewspaper(-1) over the A frame: on the A canvas, the pointer hidden");
    CHECK(!pdos_scene_is_ready(101u) && !pdos_scene_is_ready(25u) && !pdos_scene_wants_n(), "no row ready: the A frame");
    CHECK(logged("news", 101) != 0, "logged: news (row 101)");
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_NEWS_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_NEWS_DLG);
    ev_bitmap(BMP);
    memset(&res, 0, sizeof res);
    CHECK(pdos_news_claim(PDOS_SK_WINDOW, WND, 512, 320, PDOS_RS_DOS, &res, &sctx) == 1 && res.res == PDOS_RES_LOGICAL &&
          res.w == 320 && res.h == 200, "its window claimed, logical 320 x 200");
    CHECK(pdos_news_claim(PDOS_SK_BITMAP, BMP, 512, 320, PDOS_RS_DOS, &res, &sctx) == -1 &&
          pdos_news_claim(PDOS_SK_BITMAP, BMP_OLD, 512, 320, PDOS_RS_DOS, &res, &sctx) == 0 &&
          pdos_news_claim(PDOS_SK_WINDOW, WND, 512, 320, PDOS_RS_WIN, &res, &sctx) == 0,
          "a bitmap made in the scene declined, an older one not; the Windows rule set not");
    ev_fill(WND);
    CHECK(d->absorbed >= 1u && pdos_shadow_n_attached() == NULL, "the window's drawing absorbed (the owner \"report\")");
    news_texts();
    pin(OBS_P_CopyPortToWindow, RA_NEWS_COPY);
    CHECK(d->news == 1u && d->news_a == 1u && d->dos_texts == 1u, "the A newspaper drawn, the slogan DOS's section");
    CHECK(px(p0, 100, 60) == 3u, "page 0 untouched over A");
    news_a_rects();
    ev_destroy(WND);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NONE && d->ends == 1u && !pdos_news_pointer_hidden() &&
          pdos_fx_exit_pending() == -1, "the end at the window's destruction, no exit kind named (over A)");
    CHECK(pdos_news_a_rects(g_ar, 4) == 0 && pdos_compose_elem_count(PDOS_CV_A) == 0,
          "DEF-1: the end: no A element, no rectangle");
    pout(OBS_P_ShowNewspaper, RA_ANY);
    CHECK(d->ends == 1u, "ShowNewspaper's exit: no second end");
}

static void test_news_n(void)
{
    PdosSurf *p0;
    const PdosNewsDiag *d = pdos_news_diag();
    setup();
    p0 = &pdos_mn()->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    pin(OBS_P_ShowCityStatus, RA_SHOW_CITY);
    pdos_scene_set_ready(67u, 1);
    wstr(VA_MESSAGE_TEXT, "AB");
    argw(0u, -1);
    pin(OBS_P_ShowNewspaper, RA_ANY);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NEWS && !pdos_news_on_a() && pdos_scene_is_ready(101u) &&
          pdos_scene_is_ready(25u) && pdos_scene_wants_n(), "over an N scene: page 0, rows 101 and 25 ready");
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_NEWS_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_NEWS_DLG);
    news_texts();
    pin(OBS_P_CopyPortToWindow, RA_NEWS_COPY);
    CHECK(px(p0, 100, 60) == 15u && px(p0, 5, 97) == 0u && px(p0, 80, 128) == 0u && px(p0, 5, 150) == 3u,
          "page 0: the strip, its rules, the box at (80, 128); the screen below kept");
    CHECK(d->news_a == 0u && d->news == 1u, "not on the A canvas");
    ev_destroy(WND);
    CHECK(px(p0, 100, 60) == 3u && !pdos_scene_is_ready(101u) && !pdos_scene_is_ready(25u) &&
          pdos_scene_is_ready(67u), "the end: page 0 restored, the rows back");
}

static void test_cabinet_module(void)
{
    PdosSurf *p0;
    const PdosNewsDiag *d = pdos_news_diag();
    setup();
    p0 = &pdos_mn()->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    pdos_ma()->dac.v[5][0] = 33u;
    pdos_mn()->dac.v[5][0] = 1u;
    wstr(VA_MESSAGE_TEXT, "AB");
    argw(0u, -2);
    pin(OBS_P_ShowNewspaper, RA_CABINET);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_CABINET && pdos_scene_is_ready(119u) && pdos_scene_is_ready(25u) &&
          !pdos_news_pointer_hidden() && pdos_mn()->dac.v[5][0] == 33u,
          "ShowNewspaper(-2): rows 119 and 25 ready, the play palette, the pointer shown");
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_NEWS_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_NEWS_DLG);
    text_probe(OBS_P_DrawCenteredScreenText, RA_NEWS_CABINET, "NC");
    news_texts();
    pin(OBS_P_CopyPortToWindow, RA_NEWS_COPY);
    CHECK(px(p0, 100, 60) == 15u && px(p0, 1, 108) == 15u && px(p0, 152, 103) == 0u && px(p0, 32, 181) == 0u &&
          d->cabinets == 1u, "the newspaper without its edge, the title, the titles");
    pout(OBS_P_ShowNewspaper, RA_CABINET);
    CHECK(px(p0, 100, 60) == 3u && !pdos_scene_is_ready(119u) && pdos_news_kind() == PDOS_NEWS_K_NONE,
          "ShowNewspaper's exit ends it: page 0 restored");
}

static void test_discovery(void)
{
    PdosSurf *p0;
    const PdosNewsDiag *d = pdos_news_diag();
    PdosDac target;
    setup();
    p0 = &pdos_mn()->page[0];
    wstr(VA_CIV_ADJECTIVES + 32u, "RO");
    wstr(DSTR_SCIENTISTS, " XS");
    wstr(DSTR_WISE, " XW");
    wstr(DSTR_SECRET, "\rXD\rXO ");
    wstr(DSTR_END, "!");
    wstr(VA_MESSAGE_TEXT, "RO XW\rXD\rXO WR!");
    w16(VA_RESEARCH_TARGET, 5u);
    argw(0u, 1);
    pin(OBS_P_CompleteResearch, RA_ANY);
    argw(0u, 146);
    pin(OBS_P_GR_DialogOpen, RA_DISC_DLG);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_DISC && pdos_scene_is_ready(23u) && pdos_scene_is_ready(24u) &&
          pdos_news_pointer_hidden(), "the discovery's dialog: rows 23 and 24 ready, the pointer hidden");
    CHECK(px(p0, 5, 150) == 40u && px(p0, 120, 63) == 52u && pdos_mn()->dac.v[7][0] == 3u,
          "the picture with its palette at once, the cell of the research target at (119, 62)");
    CHECK(d->discs == 1u && d->dos_texts == 1u && d->cells == 1u && d->core_texts == 0u,
          "DOS's sentence (the core's names), the cell");
    CHECK(px(p0, 102, 7) != 40u, "the box's first line at (101, 6) over the picture");
    CHECK(logged("news", 23) != 0 && logged("fade", 30) != 0, "logged: news (row 23), the fade (30 steps)");
    ev_dlg(WND2, 146u);
    pout(OBS_P_GR_DialogOpen, RA_DISC_DLG);
    pdos_news_advance(g_t + 10000000u);
    pdos_recipe_discovery(&target, &g_iconpal, &g_discpal);
    CHECK(d->disc_fades == 1u && logged("disc_faded", 0) != 0 &&
          memcmp(pdos_mn()->dac.v, target.v, sizeof target.v) == 0, "180 frames later: the recipe reached");
    ev_destroy(WND2);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NONE && !pdos_scene_is_ready(23u) && !pdos_scene_is_ready(24u) &&
          pdos_fx_exit_pending() == PDOS_EXIT_NONE, "the end: the rows back, no exit fade");
    pout(OBS_P_CompleteResearch, RA_ANY);
    /* a message of another form: the core's text by the line rule */
    wstr(VA_MESSAGE_TEXT, "SOMETHING ELSE");
    argw(0u, 1);
    pin(OBS_P_CompleteResearch, RA_ANY);
    argw(0u, 147);
    pin(OBS_P_GR_DialogOpen, RA_DISC_DLG);
    CHECK(d->core_texts == 1u && d->discs == 2u, "another message: the core's text");
    ev_dlg(WND2, 147u);
    ev_destroy(WND2);
}

/* a discovery's newspaper (CompleteResearch's ShowNewspaper(-1), R:0ADE:1584's other branch): DOS's sentence as its
 * headline (the same DGROUP:BA06 text as the discovery's) */
static void test_news_disc(void)
{
    const PdosNewsDiag *d = pdos_news_diag();
    setup();
    wstr(VA_CIV_ADJECTIVES + 32u, "RO");
    wstr(DSTR_SCIENTISTS, " XS");
    wstr(DSTR_WISE, " XW");
    wstr(DSTR_SECRET, "\rXD\rXO ");
    wstr(DSTR_END, "!");
    wstr(VA_MESSAGE_TEXT, "RO XW\rXD\rXO WR!");
    argw(0u, 1);
    pin(OBS_P_CompleteResearch, RA_ANY);
    argw(0u, -1);
    pin(OBS_P_ShowNewspaper, RA_DISC_NEWS);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NEWS && d->dos_texts == 1u && d->core_texts == 0u,
          "a discovery's newspaper: DOS's sentence as its headline");
    pout(OBS_P_ShowNewspaper, RA_DISC_NEWS);
    pout(OBS_P_CompleteResearch, RA_ANY);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NONE && d->ends == 1u, "its end at ShowNewspaper's exit");
}

static void test_quiz(void)
{
    PdosSurf *p0;
    PdosSurf scratch;
    PdosPort sp;
    uint8_t buf[64];
    const char *vals[PDOS_TOKENS] = {NULL, NULL, NULL, NULL, NULL};
    int16_t y0;
    int x, y, all = 1;
    const PdosNewsDiag *d = pdos_news_diag();
    setup();
    p0 = &pdos_mn()->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    argw(0u, 149);
    pin(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    pin(OBS_P_GR_DialogOpen, RA_QUIZ_DLG);
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            all &= px(p0, x, y) == PDOS_QUIZ_BG;
        }
    }
    CHECK(all && pdos_scene_is_ready(26u) && pdos_news_pointer_hidden(), "the quiz: page 0 filled 0FDh, row 26 ready");
    CHECK(pdos_mn()->dac.v[3][0] == 20u && pdos_mn()->dac.v[45][0] == 51u && pdos_mn()->dac.v[45][1] == 39u &&
          pdos_mn()->dac.v[100][0] == 37u, "R:1DC4:047D: ICONPG1.PAL, the interface colours, entry 45");
    ev_dlg(WND3, 149u);
    pout(OBS_P_GR_DialogOpen, RA_QUIZ_DLG);
    text_probe(OBS_P_DrawCenteredScreenText, RA_QUIZ_TITLE, "QZ");
    CHECK(px(p0, 152, 9) == 0u && px(p0, 150, 9) == PDOS_QUIZ_BG, "the title centred at (160, 8)");
    load_text(RA_ANY, "KNG", "QUIZ");
    pin(OBS_P_TextBoxSetup, RA_ANY);
    memcpy(buf, "AB^ CD ", 8u);
    pdos_tokens(buf, sizeof buf, vals);
    pdos_wrap_prepare(buf, sizeof buf, 80);
    pdos_surf_init(&scratch, 320, 200, 0);
    pdos_port_init(&sp, &scratch, 1);
    y0 = (int16_t)(pdos_wrap_draw(&sp, buf, 99, 48, 24, 12u) + 8);
    pdos_surf_free(&scratch);
    CHECK(px(p0, 49, 25) == 12u && px(p0, 49, 29) == 12u, "QUIZ at (48, 24) in colour 12, its '^' break kept");
    CHECK(px(p0, 25, y0 + 1) == 0u && px(p0, 25, y0 + 9) == 0u, "the two question lines at (24, Y0 %d), (24, Y0 + 8)",
          y0);
    argw(0u, 0x44C + 5);
    pin(OBS_P_GR_PicRead, RA_QUIZ_PIC);
    CHECK(px(p0, 4, y0 + 31) == 52u && px(p0, 2, y0 + 31) == PDOS_QUIZ_BG, "the cell centred at (58, Y0 + 64)");
    text_probe(OBS_P_DrawCenteredScreenText, RA_QUIZ_PAGES, "PG");
    CHECK(px(p0, 54, 185) == 0u, "the pages centred at (62, 184)");
    p0->px[(size_t)(y0 + 33) * (size_t)p0->stride + 101u] = 1u;
    pin(OBS_P_MenuZ, RA_QUIZ_MENU);
    CHECK(px(p0, 101, y0 + 33) == PDOS_QUIZ_BG && !pdos_news_pointer_hidden(),
          "the answers: the fill (100, Y0 + 32, 32, 64), the pointer shown");
    pout(OBS_P_MenuZ, RA_QUIZ_MENU);
    CHECK(pdos_news_pointer_hidden(), "after the answer: hidden again");
    load_text(RA_ANY, "KNG", "CORRECT");
    pin(OBS_P_CopyPortToWindow, RA_ANY);
    CHECK(px(p0, 49, 25) == 9u && px(p0, 49, 29) == PDOS_QUIZ_BG, "CORRECT in colour 9 over its fill");
    pout(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NONE && pdos_fx_exit_pending() == PDOS_EXIT_1B44 && px(p0, 5, 5) == 3u &&
          !pdos_scene_is_ready(26u), "the end: the exit kind R:0238:1B44, page 0 restored, row 26 back");
    CHECK(d->quizzes == 1u && d->quiz_texts == 2u && d->dos_texts == 2u && d->cells == 1u, "the quiz's counters");
    /* a first question answered wrongly: DOS asks again without a fade between */
    pdos_fx_exit_set(PDOS_EXIT_NONE);
    pin(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    pin(OBS_P_GR_DialogOpen, RA_QUIZ_DLG);
    load_text(RA_ANY, "KNG", "QUIZ");
    pin(OBS_P_TextBoxSetup, RA_ANY);
    pout(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE, "a first question without CORRECT: no exit fade");
}

/* ---- OPT-GFX-EGA-05: the discovery and the quiz with the program's driver EGA ------------------------------ */
/* E0 tables for the synthetic pictures: DISCOVR's 40 dithers 9 (x + y even) and 10, ICONPG2's 52 dithers 3 and 12 */
static void ega_tables(int on)
{
    PdosPic *pics[3] = {&g_disc1, &g_disc2, &g_icon2};
    int i;
    for (i = 0; i < 3; i++) {
        pics[i]->has_e0 = (uint8_t)on;
        pics[i]->e0_first = 0u;
        pics[i]->e0_last = 255u;
        pics[i]->e0_n = on ? 256u : 0u;
        memset(pics[i]->e0, 0, sizeof pics[i]->e0);
    }
    g_disc1.e0[40] = 0x9Au;
    g_disc2.e0[40] = 0x9Au;
    g_icon2.e0[52] = 0x3Cu;
}

static void test_ega(void)
{
    PdosSurf *p0;
    PdosSurf scratch;
    PdosPort sp;
    PdosDac dac;
    uint8_t buf[64];
    const char *vals[PDOS_TOKENS] = {NULL, NULL, NULL, NULL, NULL};
    const PdosNewsDiag *d = pdos_news_diag();
    int16_t y0;
    int x, y, all = 1;
    ega_tables(1);
    setup();
    pdos_ega_select(1);                              /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    p0 = &pdos_mn()->page[0];
    dac = pdos_mn()->dac;
    wstr(VA_CIV_ADJECTIVES + 32u, "RO");
    wstr(DSTR_SCIENTISTS, " XS");
    wstr(DSTR_WISE, " XW");
    wstr(DSTR_SECRET, "\rXD\rXO ");
    wstr(DSTR_END, "!");
    wstr(VA_MESSAGE_TEXT, "RO XW\rXD\rXO WR!");
    w16(VA_RESEARCH_TARGET, 5u);
    argw(0u, 1);
    pin(OBS_P_CompleteResearch, RA_ANY);
    argw(0u, 146);
    pin(OBS_P_GR_DialogOpen, RA_DISC_DLG);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_DISC && px(p0, 5, 150) == 10u && px(p0, 6, 150) == 9u,
          "EGA discovery: DISCOVR1.PIC through its E0 table (x + y even the high nibble)");
    CHECK(px(p0, 120, 63) == 3u && px(p0, 121, 63) == 12u && px(p0, 228, 129) == 3u,
          "EGA discovery: the cell as page 1 holds it, its phase by the picture's (113, 71), not the screen's");
    CHECK(memcmp(pdos_mn()->dac.v, dac.v, sizeof dac.v) == 0 && d->disc_ega == 1u && logged("fade", 30) == 0,
          "EGA discovery: no M0 (R:0ADE:1764), no palette and no fade (R:0ADE:1939 to 1994)");
    ev_dlg(WND2, 146u);
    pout(OBS_P_GR_DialogOpen, RA_DISC_DLG);
    pdos_news_advance(g_t + 10000000u);
    CHECK(d->disc_fades == 0u && logged("disc_faded", 0) == 0 && memcmp(pdos_mn()->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA discovery: ten seconds on, no fade ended and the DAC unchanged");
    ev_destroy(WND2);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NONE && pdos_fx_exit_pending() == PDOS_EXIT_NONE,
          "EGA discovery: the end as on VGA");
    pout(OBS_P_CompleteResearch, RA_ANY);

    /* the quiz: background 15 (O16:00E1) for the page and every later fill; R:1DC4:047D does nothing */
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    argw(0u, 149);
    pin(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    pin(OBS_P_GR_DialogOpen, RA_QUIZ_DLG);
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            all &= px(p0, x, y) == PDOS_QUIZ_BG_EGA;
        }
    }
    CHECK(all && memcmp(pdos_mn()->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA quiz: page 0 filled 15 (O16:00E1), no ICONPG1.PAL (R:1DC4:0484)");
    ev_dlg(WND3, 149u);
    pout(OBS_P_GR_DialogOpen, RA_QUIZ_DLG);
    text_probe(OBS_P_DrawCenteredScreenText, RA_QUIZ_TITLE, "QZ");
    CHECK(px(p0, 152, 9) == 0u && px(p0, 150, 9) == PDOS_QUIZ_BG_EGA, "EGA quiz: the title over 15");
    load_text(RA_ANY, "KNG", "QUIZ");
    pin(OBS_P_TextBoxSetup, RA_ANY);
    memcpy(buf, "AB^ CD ", 8u);
    pdos_tokens(buf, sizeof buf, vals);
    pdos_wrap_prepare(buf, sizeof buf, 80);
    pdos_surf_init(&scratch, 320, 200, 0);
    pdos_port_init(&sp, &scratch, 1);
    y0 = (int16_t)(pdos_wrap_draw(&sp, buf, 99, 48, 24, 12u) + 8);
    pdos_surf_free(&scratch);
    argw(0u, 0x44C + 5);
    pin(OBS_P_GR_PicRead, RA_QUIZ_PIC);
    CHECK(px(p0, 4, y0 + 31) == 3u && px(p0, 5, y0 + 31) == 12u && px(p0, 2, y0 + 31) == PDOS_QUIZ_BG_EGA,
          "EGA quiz: the cell at (3, Y0 + 30) through ICONPG2's E0 table");
    p0->px[(size_t)(y0 + 33) * (size_t)p0->stride + 101u] = 1u;
    pin(OBS_P_MenuZ, RA_QUIZ_MENU);
    CHECK(px(p0, 101, y0 + 33) == PDOS_QUIZ_BG_EGA, "EGA quiz: the answers' fill (O16:042C) in 15");
    pout(OBS_P_MenuZ, RA_QUIZ_MENU);
    load_text(RA_ANY, "KNG", "CORRECT");
    pin(OBS_P_CopyPortToWindow, RA_ANY);
    CHECK(px(p0, 49, 25) == 9u && px(p0, 49, 29) == PDOS_QUIZ_BG_EGA, "EGA quiz: CORRECT over its fill in 15");
    pout(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NONE && pdos_fx_exit_pending() == PDOS_EXIT_1B44 &&
              memcmp(pdos_mn()->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA quiz: the end, the exit kind R:0238:1B44, the DAC unchanged throughout");
    pdos_fx_exit_set(PDOS_EXIT_NONE);

    /* VGA again: the quiz's 0FDh */
    pdos_ega_select(0);
    pin(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    pin(OBS_P_GR_DialogOpen, RA_QUIZ_DLG);
    CHECK(px(p0, 160, 100) == PDOS_QUIZ_BG && !pdos_ega_active(), "VGA again: the quiz filled 0FDh");
    pout(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    pdos_fx_exit_set(PDOS_EXIT_NONE);
    ega_tables(0);
}

/* ---- OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.15): the quiz on the PC-98 driver's machine ------------ */
static uint8_t px98(const PdosSurf *s, int x, int y)
{
    return px(s, 2 * x, 2 * y);
}

static void test_quiz98(void)
{
    PdosSurf *p0;
    PdosSurf scratch;
    PdosPort sp;
    uint8_t buf[64];
    const char *vals[PDOS_TOKENS] = {NULL, NULL, NULL, NULL, NULL};
    int16_t y0;
    int x, y, all = 1;
    setup();
    pdos_mach_set_p98(pdos_mn(), 1);
    p0 = &pdos_mn()->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    CHECK(pdos_news_words98() == 0, "PC-98 quiz: no quiz words outside the quiz");
    argw(0u, 149);
    pin(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    pin(OBS_P_GR_DialogOpen, RA_QUIZ_DLG);
    for (y = 0; y < 400; y++) {
        for (x = 0; x < 640; x++) {
            all &= px(p0, x, y) == PDOS_QUIZ_BG98;
        }
    }
    CHECK(all && p0->w == 640, "PC-98 quiz: page 0 (640 x 400) filled 0 (OVL16 1000:0125, [C330])");
    ev_dlg(WND3, 149u);
    pout(OBS_P_GR_DialogOpen, RA_QUIZ_DLG);
    text_probe(OBS_P_DrawCenteredScreenText, RA_QUIZ_TITLE, "QZ");
    CHECK(px98(p0, 152, 9) == 12u && px98(p0, 150, 9) == PDOS_QUIZ_BG98, "PC-98 quiz: the title in 12 ([7BE2])");
    load_text(RA_ANY, "KNG", "QUIZ");
    pin(OBS_P_TextBoxSetup, RA_ANY);
    memcpy(buf, "AB^ CD ", 8u);
    pdos_tokens(buf, sizeof buf, vals);
    pdos_wrap_prepare(buf, sizeof buf, 80);
    pdos_surf_init(&scratch, 320, 200, 0);
    pdos_port_init(&sp, &scratch, 1);
    y0 = (int16_t)(pdos_wrap_draw(&sp, buf, 99, 48, 24, 12u) + 8);
    pdos_surf_free(&scratch);
    argw(0u, 0x44C + 5);
    pin(OBS_P_GR_PicRead, RA_QUIZ_PIC);
    p0->px[(size_t)(2 * (y0 + 33)) * (size_t)p0->stride + 2u * 121u] = 1u;
    p0->px[(size_t)(2 * (y0 + 33)) * (size_t)p0->stride + 2u * 101u] = 1u;
    p0->px[(size_t)(2 * (y0 + 28)) * (size_t)p0->stride + 2u * 121u] = 1u;
    p0->px[(size_t)(2 * (y0 + 92)) * (size_t)p0->stride + 2u * 121u] = 1u;
    pin(OBS_P_MenuZ, RA_QUIZ_MENU);
    CHECK(px98(p0, 121, y0 + 28) == PDOS_QUIZ_BG98 && px98(p0, 121, y0 + 92) == 1u,
          "PC-98 quiz: the answers' fill from the question's line + 38h, 80h high (OVL16 1000:01A6, 029C, 04D8)");
    CHECK(px98(p0, 121, y0 + 33) == PDOS_QUIZ_BG98 && px98(p0, 101, y0 + 33) == 1u &&
              pdos_news_words98() == (int)PDOS_P98W_QUIZ,
          "PC-98 quiz: the answers' fill at x F0h PC-98 pixels (OVL16 1000:04E8), not DOS's 64h; the quiz's words");
    pout(OBS_P_MenuZ, RA_QUIZ_MENU);
    CHECK(pdos_news_words98() == 0, "PC-98 quiz: the words end with the answers");
    load_text(RA_ANY, "KNG", "CORRECT");
    pin(OBS_P_CopyPortToWindow, RA_ANY);
    CHECK(px98(p0, 49, 25) == 10u && px98(p0, 49, 29) == PDOS_QUIZ_BG98,
          "PC-98 quiz: CORRECT in 10 ([9CF2], OVL16 1000:054D) over its fill in 0");
    pout(OBS_P_AskCivilizationQuizQuestion, RA_ANY);
    CHECK(pdos_news_kind() == PDOS_NEWS_K_NONE && pdos_fx_exit_pending() == PDOS_EXIT_1B44, "PC-98 quiz: the end");
    pdos_fx_exit_set(PDOS_EXIT_NONE);
    CHECK(pdos_menubox_p98_word(PDOS_P98W_QUIZ, 0) == PDOS_P98_MAP_DAC + 0u &&
              pdos_menubox_p98_word(PDOS_P98W_QUIZ, 1) == PDOS_P98_MAP_DAC + 12u &&
              pdos_menubox_p98_word(PDOS_P98W_QUIZ, 2) == PDOS_P98_MAP_DAC + 15u &&
              pdos_menubox_p98_word(PDOS_P98W_QUIZ, 3) == PDOS_P98_MAP_DAC + 10u,
          "PC-98 quiz: the colour words 0, 12, 15, 10 (OVL16 1000:00F8..010A)");
    pdos_mach_set_p98(pdos_mn(), 0);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_font();
    build_data();
    CHECK(pdos_font_parse(g_font, sizeof g_font, &g_set) == PDOS_D_OK, "the synthetic fonts parse");
    pdos_glyph_fonts(&g_set);
    test_draw();
    test_draw98();
    test_box();
    test_cabinet();
    test_cell_text();
    test_news_a();
    test_news_n();
    test_cabinet_module();
    test_discovery();
    test_news_disc();
    test_quiz();
    test_quiz98();                      /* OPT-GFX-PC98-06 */
    test_ega();
    pdos_news_set_log(NULL, NULL);
    pdos_news_set_query(NULL);
    pdos_report_set_query(NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    pdos_glyph_fonts(NULL);
    return pdos_check_finish("test_pdos_news");
}
