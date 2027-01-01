/*
 * test_pdos_report.c - the N scenes in play over A, the return to the map and the O14 report frame of extension D7a
 * (present/dos/pdos_scn_report.c, pdos_fx.c's return, pdos_prov.c's T1 rule; docs/verify/BRIEF-d7.md unit D7a,
 * decision 3, ruling 3; draft B 6.3, 7.5, 9.2; draft C C.9):
 *   - the return's fade-in (pdos_fx.h): no kind pending, PDOS_EXIT_NONE (no change), R:0238:1B44 from black and
 *     R:0238:1BEB from the scene's DAC to the play palette in 30 frames (R:0000:04AA's 5 steps, M5's weights, the
 *     target exactly at frame 30), the end time, abandonment (the target at once) and a second trigger;
 *   - GetCourtStyle 1160:3487's rule on the DOS GOVT file for every government and both variants;
 *   - the four portraits copied to page 2 (160 + 40n, 140) and from there by G#20; the read at use (the human player's
 *     government, advance 14h, never modern for player 0, unreadable state);
 *   - pdos_prov's T1 rule (picture 400..406, the 53 x 96 cells at 538 + 105n) and the header mapping 3 + n;
 *   - the frame from a synthetic stream through the scene engine, the shadow engine and the module: the opener's
 *     page-0 fill, the rows ready (67, 98, 25) and the N frame, the window and port fills in the background, the title
 *     drawn again unshadowed, the production column's pen texts (a unit, a truncated improvement, the stats line),
 *     the copy of the port to the window and to page 0, row 97 held during ProcessCity(city, -1), the pointer rule,
 *     the end at the window's destruction (rows back, row 25's readiness restored, the exit kind named), the steps
 *     logged, a report outside the table untouched.
 * Extension D7b (the advisors' reports, BRIEF-d7 unit D7b): the place hook the renderer registers with the replay
 * (pdos_replay_place) by call site: Science's bar, icon, rows and centred line drawn with its shadow beside, Military's
 * rule, sprites and name, the Losses page's background 4, civilization colours and the human's frame, Trade's disorder
 * colour and its row-97 hold; Intelligence's DOS background 1, the INFO buttons in R:0D12:71BF's colours (both
 * branches), the pen texts as one string in colour 7, the INFO wait (pointer shown), the nested dossier window and
 * the exit kind R:0238:1B44 after it; Attitude's citizens at R:0D12:6ED4's places (the stagger, the DOS pitch, the
 * unhappy overflow recoloured), the Windows tiles' and the portrait panel's drawing dropped, the advisor's portrait
 * from page 2 at (278, 2), unknown tiles counted; City Status untouched by the hook; the diag line's counters.
 * Extension D7c (the World reports and the historian, BRIEF-d7 unit D7c): the World Map's 4 x 4 tile rule and layout
 * (pdos_scn_world.h: the offsets from the human's capital and the y range of its units and cities, rows 0 and 49, the
 * reveal flag, the seen and on-map squares, page 2's terrain tiles, the city and unit marks, a foreign city of known
 * size 0, foreign units by visibleTo and a stale occupancy), the whole map drawn, and through the module (the state
 * read from the emulated memory, the DOS map on page 0 after the window's fill, the core's map drawing and copies
 * dropped, no fade, an unreadable state); Wonders quiet with no wonder built (the A frame, the pointer hidden, its
 * events dropped, no exit kind) and its title, frame and icon with one; Top 5's DOS background, title, row names in
 * the owner's colour at ProcessCity, citizens at R:0D12:6ED4's places, wonder icons left to right (the sixth off) and
 * frames; the Score's lines, icon and name (exit R:0238:1B44); Demographics' background 1 and best civilization; the
 * historian's rows: the mini palace R:0238:14A3 (its ground line, the slot from the core's DrawTile), the frame, row
 * 97 held; the diag line's D7c counters.
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h), the emulated memory is a table of the
 * test's own and every query is injected (PdosShadowQ, PdosReportQ): no emulation runs.  The font and the GOVT
 * picture are synthetic and hand-written; no DOS byte is held.
 * Usage: test_pdos_report <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_charmap.h"   /* extension D7c */
#include "../present/dos/pdos_clock.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_prov.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_replay.h"     /* extension D7b */
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_report.h"
#include "../present/dos/pdos_scn_world.h"   /* extension D7c */
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_tl.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define SRCCOPY 0x00CC0020u

/* the core's globals the module reads (pdos_scn_report.c) */
#define VA_HUMAN 0x12D84300u
#define VA_GOVERNMENT 0x12D83B8Au
#define VA_KNOWN_ADV 0x12D83F0Eu

/* the call sites (return addresses) of the core's report functions (core/seg003_1010.c, seg004_1018_r.c) */
#define RA_SHOW 0x101C0105u                     /* any: ShowCityStatus's caller */
#define RA_OPEN 0x101820B3u                     /* OpenReportScreenWithHeader(title, 8) in ShowCityStatus */
#define RA_OPEN_DLG 0x10180058u
#define RA_OPEN_PORT 0x1018010Du
#define RA_TITLE 0x10180234u
#define RA_PROCESS 0x1018214Du
#define RA_STATS 0x10182287u
#define RA_UNIT 0x101822F1u
#define RA_TRUNC 0x101823DAu
#define RA_IMPR 0x101823EEu
#define RA_CLOSE 0x101824BCu
#define RA_OTHER 0x10181245u                    /* OpenReportScreenWithHeader in a report outside the table */

/* the test's own far pointers */
#define ARGS 0x30000100u
#define STR_TITLE 0x31000100u
#define STR_TEXT 0x31000200u
#define STR_PEN 0x31000300u
#define PORT 0x32000100u                        /* g_reportPort: +1Ah the bitmap */

#define WND 0x0148u                             /* the report window (dialog 148) */
#define WND2 0x0149u                            /* extension D7b: the dossier's window over it */
#define PORT2 0x32000200u                       /* extension D7b: another port */
#define BMP 0x0B10u                             /* the report port's bitmap */
#define BG 8u

/* ---- the emulated memory ------------------------------------------------------------------------------- */
#define NSEG 8
static const uint16_t g_sel[NSEG] = {0x12D8u, 0x3000u, 0x3100u, 0x3200u, 0x1420u, 0x1260u,   /* extension D7b: the
                                                                                     cities, the advisor shapes, the
                                                                                     unhappy overflow */
                                     0x13E8u, 0x3300u};   /* extension D7c: the visibility, the map page */
static uint8_t g_mem[NSEG][65536];
static int g_unreadable;                        /* every read fails */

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
    if (s == NULL || g_unreadable) {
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

static void w32(uint32_t vptr, uint32_t v)
{
    w16(vptr, (uint16_t)(v & 0xFFFFu));
    w16(vptr + 2u, (uint16_t)(v >> 16));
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
    w32(ARGS + 2u * i, vptr);
}

/* the human player, its government and whether it knows advance 14h (word 1, bit 4 of its row) */
static void set_state(int human, int gov, int modern)
{
    w16(VA_HUMAN, (uint16_t)human);
    w16(VA_GOVERNMENT + 2u * (uint32_t)human, (uint16_t)gov);
    w16(VA_KNOWN_ADV + 10u * (uint32_t)human + 2u, (uint16_t)(modern ? 0x0010u : 0u));
}

/* ---- the queries ---------------------------------------------------------------------------------------- */
static int q_dc(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    (void)hdc;
    (void)kind;
    (void)key;
    return 0;
}

static int q_wnd(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (hwnd != WND && hwnd != WND2) {          /* extension D7b: the dossier's window too */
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

static uint8_t g_pic_px[160 * 60];
static PdosPic g_pic;
static int g_pic_file = -1;                     /* the GOVT file the store holds, -1: none */
static int g_pic_asked = -1;

static const PdosPic *q_pic(int file)
{
    g_pic_asked = file;
    return file == g_pic_file ? &g_pic : NULL;
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, m_read, NULL};
static const PdosReportQ g_q = {m_read, q_font, q_pic, NULL};   /* extension D7b: no table words */

/* ---- the synthetic font: A solid, B the left half, C the right half, D the left column ------------------- */
static const uint16_t GL[4] = {0xFF00u, 0xF000u, 0x0F00u, 0x8000u};
static uint8_t g_font[44];
static PdosFontSet g_set;

static void build_font(void)
{
    int g;
    int r;
    memset(g_font, 0, sizeof g_font);
    g_font[0] = 1u;                    /* one font */
    g_font[2] = 12u;                   /* its bitmap at 12 */
    g_font[4] = 'A';
    g_font[5] = 'D';
    g_font[6] = 2u;                    /* two bytes per row */
    g_font[7] = 8u;                    /* fixed width 8 */
    g_font[8] = 3u;                    /* height */
    g_font[9] = 1u;                    /* spacing */
    g_font[10] = 1u;                   /* line spacing */
    for (r = 0; r < 3; r++) {
        for (g = 0; g < 4; g++) {
            g_font[12 + r * 8 + g * 2] = (uint8_t)(GL[g] >> 8);
            g_font[12 + r * 8 + g * 2 + 1] = (uint8_t)(GL[g] & 0xFFu);
        }
    }
}

/* ---- the step log ------------------------------------------------------------------------------------- */
#define LOG_MAX 32
static struct {
    char op[24];
    char dos[16];
    uint8_t seq;
    int32_t arg;
    uint32_t frame;
} g_log[LOG_MAX];
static int g_nlog;

static void log_fn(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (g_nlog < LOG_MAX) {
        (void)snprintf(g_log[g_nlog].op, sizeof g_log[g_nlog].op, "%s", s->op);
        (void)snprintf(g_log[g_nlog].dos, sizeof g_log[g_nlog].dos, "%s", s->dos);
        g_log[g_nlog].seq = s->seq;
        g_log[g_nlog].arg = s->arg;
        g_log[g_nlog].frame = s->frame;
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
    pdos_shadow_on_event(e);
}

static void pin(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_scene_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_report_on_probe(&p);
}

static void pout(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_shadow_on_probe(&p);
    pdos_report_on_probe(&p);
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

static void ev_bitmap(uint16_t h, int w, int hh)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, g_t += 100u);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_CREATE;
    e.u.bmp.w = (int16_t)w;
    e.u.bmp.h = (int16_t)hh;
    ev(&e);
}

/* raw bits to a bitmap (SetBitmapBits: OBS_BMP_BITS of the whole bitmap) */
static void ev_bits(uint16_t h, int w, int hh)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, g_t += 100u);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_BITS;
    e.u.bmp.r.l = 0;
    e.u.bmp.r.t = 0;
    e.u.bmp.r.r = (int16_t)w;
    e.u.bmp.r.b = (int16_t)hh;
    ev(&e);
}

/* a FILLRECT of the whole window (screen) or bitmap */
static void ev_fill(uint16_t hwnd, uint16_t hbmp)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_FILLRECT;
    d.screen = (uint8_t)(hwnd != 0u);
    d.hbmp = hbmp;
    d.rect.l = 0;
    d.rect.t = 0;
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* a TEXTOUT on the port's bitmap (DrawTextAtPen's) of `text` */
static void ev_textout(const char *text)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0, g_t += 100u);
    wstr(STR_PEN, text);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_TEXTOUT;
    d.hbmp = BMP;
    d.rect.l = 400;
    d.rect.t = 51;
    d.rect.r = 420;
    d.rect.b = 60;
    d.changed = d.rect;
    d.text_vptr = STR_PEN;
    d.text_len = (uint16_t)strlen(text);
    d.text_rgb = 0x00808080u;
    e.u.draw = &d;
    ev(&e);
}

/* CopyPortToWindow: the port's bitmap to the window, the whole client */
static void ev_copy(void)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, WND, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.screen = 1u;
    d.rect.l = 0;
    d.rect.t = 0;
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    d.src_hbmp = BMP;
    d.sx = 0;
    d.sy = 0;
    d.rop = SRCCOPY;
    e.u.draw = &d;
    ev(&e);
}

static PdosSurf *shadow_surf(uint8_t kind, uint16_t key)
{
    PdosShadow *s = pdos_shadow_find(kind, key, PDOS_RS_DOS);
    return s != NULL ? pdos_shadow_surf(s) : NULL;
}

static uint8_t at_px(const PdosSurf *s, int x, int y)
{
    return s != NULL ? s->px[(size_t)y * (size_t)s->stride + (size_t)x] : 0xEEu;
}

static int count_v(const PdosSurf *s, uint8_t v, int l, int t, int r, int b)
{
    int x, y, n = 0;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            n += at_px(s, x, y) == v;
        }
    }
    return n;
}

static void setup(void)
{
    memset(g_mem, 0, sizeof g_mem);
    g_unreadable = 0;
    g_nlog = 0;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_report_set_query(&g_q);
    pdos_report_reset();
    pdos_report_set_log(log_fn, NULL);
    pdos_fx_reset();
    pdos_fx_set_log(log_fn, NULL);
    set_state(1, 2, 0);                        /* Monarchy, not modern: govt1a */
    g_pic_file = PDOS_F_GOVT1A_PIC;
}

/* ---- the return's fade-in ----------------------------------------------------------------------------- */
static void fill_dac(PdosDac *d, uint8_t a, uint8_t b)
{
    int i;
    memset(d, 0, sizeof *d);
    for (i = 0; i < 256; i++) {
        d->v[i][0] = (uint8_t)((a + i) & 63);
        d->v[i][1] = b;
        d->v[i][2] = (uint8_t)(i & 63);
    }
}

static int dac_eq(const PdosDac *a, const PdosDac *b)
{
    return memcmp(a->v, b->v, sizeof a->v) == 0;
}

static void test_fade(void)
{
    PdosDac play, scene, dac, want, black;
    PdosGrid g;
    const PdosFxReturnDiag *rd;
    uint64_t t0 = 5000000u;
    setup();
    fill_dac(&play, 0u, 63u);
    fill_dac(&scene, 20u, 10u);
    memset(&black, 0, sizeof black);
    pdos_dac_fill(&black, 0, 0, 0);
    CHECK(pdos_fade_frames(PDOS_FX_RETURN_STEPS) == 30u, "R:0000:04AA's 5 steps are 30 frames (M5)");
    CHECK(pdos_fx_exit_pending() == -1 && pdos_fx_return_active() == 0, "no kind pending after the reset");
    dac = play;
    CHECK(pdos_fx_return(&dac, &scene, t0) == -1 && dac_eq(&dac, &play), "a trigger with no kind changes nothing");
    pdos_fx_exit_set(PDOS_EXIT_NONE);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE, "NONE pending");
    CHECK(pdos_fx_return(&dac, &scene, t0) == PDOS_EXIT_NONE && dac_eq(&dac, &play) && !pdos_fx_return_active(),
          "PDOS_EXIT_NONE (O14:013B): no fade, the DAC unchanged");
    CHECK(pdos_fx_exit_pending() == -1, "the trigger took the kind");
    CHECK(logged("return", PDOS_EXIT_NONE) != 0, "logged: return, kind 0");

    /* R:0238:1B44: from black */
    pdos_fx_exit_set(PDOS_EXIT_1B44);
    CHECK(pdos_fx_return(&dac, &scene, t0) == PDOS_EXIT_1B44 && pdos_fx_return_active(), "1B44 starts the fade");
    CHECK(dac_eq(&dac, &black), "the instant of the trigger shows the start: black (the abandoned fade-out's end)");
    g.t0_us = t0;
    CHECK(pdos_fx_return_end_us() == pdos_frame_us(&g, 30u), "the end is frame 30 of the trigger's grid");
    CHECK(pdos_fx_return_run(&dac, t0) == 1 && dac_eq(&dac, &black), "frame 0: still the start");
    CHECK(pdos_fx_return_run(&dac, pdos_frame_us(&g, 1u)) == 1, "frame 1 runs");
    pdos_fade_step(&want, &black, &play, pdos_fade_weight(1u, 30u));
    CHECK(dac_eq(&dac, &want), "frame 1: weight(1, 30) from black to the play palette");
    CHECK(pdos_fx_return_run(&dac, pdos_frame_us(&g, 15u) + 10u) == 1, "frame 15 runs");
    pdos_fade_step(&want, &black, &play, pdos_fade_weight(15u, 30u));
    CHECK(dac_eq(&dac, &want) && dac.v[0][1] > 0u && dac.v[0][1] < 63u, "frame 15: half way (%u)", dac.v[0][1]);
    CHECK(pdos_fx_return_run(&dac, pdos_frame_us(&g, 29u)) == 1, "frame 29: the fade still runs");
    pdos_fade_step(&want, &black, &play, pdos_fade_weight(29u, 30u));
    CHECK(dac_eq(&dac, &want), "frame 29: weight(29, 30)");
    CHECK(pdos_fx_return_run(&dac, pdos_frame_us(&g, 30u)) == 0 && dac_eq(&dac, &play) && !pdos_fx_return_active(),
          "frame 30 (weight 65,535) gives the play palette exactly and ends the fade");
    rd = pdos_fx_return_diag();
    CHECK(rd->taken[PDOS_EXIT_NONE] == 1u && rd->taken[PDOS_EXIT_1B44] == 1u && rd->ended == 1u && rd->abandoned == 0u,
          "counted: one NONE, one 1B44, one ended");
    CHECK(logged("return", PDOS_EXIT_1B44) != 0 && logged("return_fade_end", 30) != 0, "logged: the start and the end");
    CHECK(g_log[0].seq == (uint8_t)PDOS_SEQ_FX_FADE, "the steps are C.9's TX effect (PDOS_SEQ_FX_FADE)");

    /* R:0238:1BEB alone: from the scene's DAC; abandoned at frame 10 */
    pdos_fx_exit_set(PDOS_EXIT_1BEB);
    dac = play;
    t0 += 10000000u;
    g.t0_us = t0;
    CHECK(pdos_fx_return(&dac, &scene, t0) == PDOS_EXIT_1BEB && dac_eq(&dac, &scene),
          "1BEB starts from the scene's DAC");
    (void)pdos_fx_return_run(&dac, pdos_frame_us(&g, 10u));
    pdos_fade_step(&want, &scene, &play, pdos_fade_weight(10u, 30u));
    CHECK(dac_eq(&dac, &want), "frame 10: weight(10, 30) from the scene's DAC");
    pdos_fx_return_abandon(&dac, pdos_frame_us(&g, 10u) + 1u);
    CHECK(dac_eq(&dac, &play) && !pdos_fx_return_active(), "abandoned (C.9): the play palette at once");
    CHECK(pdos_fx_return_diag()->abandoned == 1u && logged("return_fade_abandon", 10) != 0,
          "counted and logged (frame 10)");
    pdos_fx_return_abandon(&dac, t0);
    CHECK(pdos_fx_return_diag()->abandoned == 1u, "abandoning no fade does nothing");

    /* a second trigger while a fade runs ends the first at its target */
    pdos_fx_exit_set(PDOS_EXIT_1B44);
    dac = play;
    (void)pdos_fx_return(&dac, NULL, t0);
    (void)pdos_fx_return_run(&dac, pdos_frame_us(&g, 5u));
    pdos_fx_exit_set(PDOS_EXIT_1BEB);
    CHECK(pdos_fx_return(&dac, NULL, pdos_frame_us(&g, 5u)) == PDOS_EXIT_1BEB && pdos_fx_return_diag()->abandoned == 2u,
          "a new trigger abandons the running fade");
    CHECK(dac_eq(&dac, &play), "1BEB with no scene DAC starts from the DAC as it is (here the target)");
    pdos_fx_reset();
    CHECK(!pdos_fx_return_active() && pdos_fx_exit_pending() == -1 && pdos_fx_return_diag()->taken[2] == 0u,
          "the profile's reset forgets the fade and the counters");
    pdos_fx_set_log(NULL, NULL);
}

/* ---- the GOVT rule and the portraits ------------------------------------------------------------------ */
static void test_govt(void)
{
    static const int want[6][2] = {
        {PDOS_F_GOVT0A_PIC, PDOS_F_GOVT0M_PIC},       /* Anarchy */
        {PDOS_F_GOVT0A_PIC, PDOS_F_GOVT0M_PIC},       /* Despotism */
        {PDOS_F_GOVT1A_PIC, PDOS_F_GOVT1M_PIC},       /* Monarchy */
        {PDOS_F_GOVT3A_PIC, PDOS_F_GOVT3A_PIC},       /* Communism: 3 alone, no modern variant */
        {PDOS_F_GOVT2A_PIC, PDOS_F_GOVT2M_PIC},       /* Republic */
        {PDOS_F_GOVT2A_PIC, PDOS_F_GOVT2M_PIC}};      /* Democracy */
    int gov, m;
    for (gov = 0; gov < 6; gov++) {
        for (m = 0; m < 2; m++) {
            CHECK(pdos_report_govt_file(gov, m) == want[gov][m], "government %d %s: file %d (got %d)", gov,
                  m ? "modern" : "ancient", want[gov][m], pdos_report_govt_file(gov, m));
        }
    }
    CHECK(pdos_report_govt_file(6, 0) == PDOS_F_GOVT3A_PIC && pdos_report_govt_file(7, 1) == -1,
          "6 and 7 divide to 3: govt3a, and no govt3m");
    CHECK(pdos_report_govt_file(-1, 0) == PDOS_F_GOVT0A_PIC && pdos_report_govt_file(9, 0) == -1,
          "the division toward 0 (-1 -> 0); 9 -> 4: no file");
}

static void test_portraits(void)
{
    PdosMach *m;
    PdosSurf *p2;
    PdosPort dst;
    PdosSurf *p0;
    int x, y, ok = 1;
    setup();
    for (y = 0; y < 60; y++) {
        for (x = 0; x < 160; x++) {
            g_pic_px[y * 160 + x] = (uint8_t)(16 * (x / 40) + (x + y) % 16 + 1);
        }
    }
    memset(&g_pic, 0, sizeof g_pic);
    g_pic.w = 160u;
    g_pic.h = 60u;
    g_pic.px = g_pic_px;
    m = pdos_ma();
    p2 = &m->page[2];
    memset(p2->px, 0xAA, (size_t)p2->stride * (size_t)p2->h);
    CHECK(pdos_report_portraits_load(m, &g_pic) == 1, "the picture loads");
    for (y = 0; y < 60 && ok; y++) {
        for (x = 0; x < 160 && ok; x++) {
            ok = at_px(p2, 160 + x, 140 + y) == g_pic_px[y * 160 + x];
        }
    }
    CHECK(ok, "O5:1B68..1B84: (0, 0, 160 x 60) to page 2 (160, 140)");
    CHECK(at_px(p2, 159, 150) == 0xAAu && at_px(p2, 200, 139) == 0xAAu, "nothing else of page 2 changes");
    g_pic.h = 59u;
    CHECK(pdos_report_portraits_load(m, &g_pic) == 0 && pdos_report_portraits_load(m, NULL) == 0,
          "a smaller picture or none loads nothing");
    g_pic.h = 60u;
    /* OPT-GFX-EGA-05: on EGA page 1 holds the picture through its E0 table (the nibbles of each index swapped) */
    g_pic.has_e0 = 1u;
    g_pic.e0_last = 255u;
    g_pic.e0_n = 256u;
    for (x = 0; x < 256; x++) {
        g_pic.e0[x] = (uint8_t)(((x & 0xF) << 4) | ((x >> 4) & 0xF));
    }
    pdos_ega_select(1);
    memset(p2->px, 0xAA, (size_t)p2->stride * (size_t)p2->h);
    CHECK(pdos_report_portraits_load(m, &g_pic) == 1, "EGA: the picture loads");
    ok = 1;
    for (y = 0; y < 60 && ok; y++) {
        for (x = 0; x < 160 && ok; x++) {
            ok = at_px(p2, 160 + x, 140 + y) == pdos_ega_pic_px(&g_pic, g_pic_px[y * 160 + x], x, y);
        }
    }
    CHECK(ok && at_px(p2, 160, 140) == 1u && at_px(p2, 161, 140) == 0u && at_px(p2, 162, 140) == 3u &&
              at_px(p2, 159, 150) == 0xAAu,
          "EGA: O5:1B60's R:1FA1:0254 through the picture's E0 table, then G#20 to page 2 (160, 140)");
    pdos_ega_select(0);
    g_pic.has_e0 = 0u;
    (void)pdos_report_portraits_load(m, &g_pic);

    p0 = &pdos_mn()->page[0];
    pdos_port_init(&dst, p0, 1);
    memset(p0->px, 0, (size_t)p0->stride * (size_t)p0->h);
    pdos_report_portrait(m, 2, &dst, 278, 2);
    ok = 1;
    for (y = 0; y < 60 && ok; y++) {
        for (x = 0; x < 40 && ok; x++) {
            ok = at_px(p0, 278 + x, 2 + y) == g_pic_px[y * 160 + 80 + x];
        }
    }
    CHECK(ok, "advisor 2 (Foreign) from (240, 140) to (278, 2) as O14:0206..0226 copies it");
    CHECK(at_px(p0, 277, 2) == 0u && at_px(p0, 278, 62) == 0u, "40 x 60 only");
    pdos_report_portrait(m, 4, &dst, 0, 0);
    pdos_report_portrait(m, -1, &dst, 0, 0);
    CHECK(at_px(p0, 0, 0) == 0u, "no advisor 4 or -1");

    /* at use: the state read now */
    memset(p2->px, 0xAA, (size_t)p2->stride * (size_t)p2->h);
    set_state(1, 2, 0);
    g_pic_file = PDOS_F_GOVT1A_PIC;
    CHECK(pdos_report_portraits() == 1 && g_pic_asked == PDOS_F_GOVT1A_PIC && at_px(p2, 160, 140) == g_pic_px[0],
          "Monarchy, ancient: govt1a loaded");
    set_state(1, 4, 1);
    g_pic_file = PDOS_F_GOVT2M_PIC;
    CHECK(pdos_report_portraits() == 1 && g_pic_asked == PDOS_F_GOVT2M_PIC, "Republic after advance 14h: govt2m");
    set_state(0, 4, 1);
    g_pic_file = PDOS_F_GOVT2A_PIC;
    CHECK(pdos_report_portraits() == 1 && g_pic_asked == PDOS_F_GOVT2A_PIC,
          "player 0 is never modern (PlayerKnowsAdvance 1170:3196): govt2a");
    set_state(2, 3, 1);
    g_pic_file = PDOS_F_GOVT3A_PIC;
    CHECK(pdos_report_portraits() == 1 && g_pic_asked == PDOS_F_GOVT3A_PIC, "Communism, modern known: govt3a");
    set_state(2, 7, 1);
    CHECK(pdos_report_portraits() == 0, "no govt3m: nothing loaded");
    set_state(9, 2, 0);
    CHECK(pdos_report_portraits() == 0, "a human player outside 0..7: nothing");
    set_state(1, 2, 0);
    g_unreadable = 1;
    CHECK(pdos_report_portraits() == 0, "unreadable state: nothing");
    g_unreadable = 0;
    g_pic_file = -1;
    CHECK(pdos_report_portraits() == 0, "no picture in the store: nothing");
    CHECK(pdos_report_diag()->portraits == 4u && pdos_report_diag()->portrait_none == 4u,
          "counted: 4 loads, 4 without (%u, %u)", pdos_report_diag()->portraits, pdos_report_diag()->portrait_none);
}

/* ---- pdos_prov's T1 rule ---------------------------------------------------------------------------------- */
static void test_t1(void)
{
    PdosProvDos o;
    PresentRect r;
    int n;
    for (n = 0; n < 4; n++) {
        r.l = 538 + 105 * n;
        r.t = 161;
        r.r = r.l + 53;
        r.b = r.t + 96;
        memset(&o, 0xFF, sizeof o);
        CHECK(pdos_prov_t1((uint16_t)(400 + n), &r, &o) == 1 && o.how == PDOS_PROV_PAGE2 && o.x == 160 + 40 * n &&
                  o.y == 140 && o.w == 40 && o.h == 60,
              "advisor %d of picture %d: page 2 (%d, 140, 40 x 60)", n, 400 + n, 160 + 40 * n);
    }
    r.l = 538;
    r.t = 161;
    r.r = 591;
    r.b = 257;
    CHECK(pdos_prov_t1(406u, &r, &o) == 1 && pdos_prov_t1(399u, &r, &o) == 0 && pdos_prov_t1(407u, &r, &o) == 0,
          "pictures 400..406 only (the seven court styles)");
    r.l = 538 + 105 * 4;
    r.r = r.l + 53;
    CHECK(pdos_prov_t1(400u, &r, &o) == 0, "no fifth cell");
    r.l = 540;
    r.r = 593;
    CHECK(pdos_prov_t1(400u, &r, &o) == 0, "a cell off the grid");
    r.l = 538;
    r.r = 591;
    r.b = 256;
    CHECK(pdos_prov_t1(400u, &r, &o) == 0 && pdos_prov_t1(400u, NULL, &o) == 0, "another size, or none");
    CHECK(pdos_prov_t1_header(3) == 0 && pdos_prov_t1_header(6) == 3 && pdos_prov_t1_header(2) == -1 &&
              pdos_prov_t1_header(7) == -1,
          "text-box header 3 + n is advisor n (CORR 5)");
    pdos_prov_rules_clear();
    CHECK(pdos_prov_rule(PDOS_PROV_T1_PIC_LO, PDOS_PROV_T1_PIC_HI, pdos_prov_t1) == 0 &&
              pdos_prov_rule(PDOS_PROV_T1_PIC_LO, PDOS_PROV_T1_PIC_HI, pdos_prov_t1) == 0,
          "the rule registers, and registering it again adds nothing (each profile reset)");
}

/* ---- the frame ------------------------------------------------------------------------------------------ */
static void open_city_status(int ready25)
{
    pdos_scene_set_ready(25u, ready25);
    pin(OBS_P_ShowCityStatus, RA_SHOW);
    wstr(STR_TITLE, "AB");
    argp(0u, STR_TITLE);
    argw(2u, (int)BG);
    pin(OBS_P_OpenReportScreenWithHeader, RA_OPEN);
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_fill(WND, 0u);
    ev_bitmap(BMP, 512, 320);
    argp(0u, PORT);
    pin(OBS_P_GR_PortOpen, RA_OPEN_PORT);
    w16(PORT + 0x1Au, BMP);
    pout(OBS_P_GR_PortOpen, RA_OPEN_PORT);
}

static void test_frame(void)
{
    PdosSurf *p0;
    PdosSurf *ps;
    PdosSurf *ws;
    PdosPort mp;
    uint8_t tr[32];
    int16_t x_impr;
    const PdosReportDiag *d;
    setup();
    p0 = &pdos_mn()->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    pdos_mn()->dac.v[5][0] = 1u;
    pdos_ma()->dac.v[5][0] = 33u;

    pin(OBS_P_ShowCityStatus, RA_SHOW);
    CHECK(!pdos_report_shown() && !pdos_scene_wants_n(), "ShowCityStatus's entry alone shows nothing yet");
    wstr(STR_TITLE, "AB");
    argp(0u, STR_TITLE);
    argw(2u, (int)BG);
    pin(OBS_P_OpenReportScreenWithHeader, RA_OPEN);
    CHECK(pdos_report_shown() && pdos_report_pointer_hidden(),
          "the opener's entry: the report shows, the pointer hidden");
    CHECK(count_v(p0, (uint8_t)BG, 0, 0, 320, 200) == 320 * 200, "O14:001C: page 0 filled with the background (8)");
    CHECK(pdos_mn()->dac.v[5][0] == 33u, "the N machine takes the play palette (PDOS_PAL_KEEP)");
    CHECK(pdos_scene_is_ready(67u) && pdos_scene_is_ready(98u) && pdos_scene_is_ready(25u) && pdos_scene_wants_n(),
          "rows 67, 98 and 25 ready: the N frame");
    CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 98u, "row 98 on top of row 67");
    CHECK(logged("report", 67) != 0, "logged: report (row 67)");

    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    CHECK(pdos_report_wnd() == WND && pdos_scene_top()->row == 25u, "dialog 148 is the report window (row 25 over 98)");
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    ev_fill(WND, 0u);
    ws = shadow_surf(PDOS_SK_WINDOW, WND);
    CHECK(ws != NULL && ws->w == 320 && ws->h == 200 && count_v(ws, (uint8_t)BG, 0, 0, 320, 200) == 320 * 200,
          "the window's FillRect: its logical shadow (owner report) in the background");
    CHECK(count_v(p0, (uint8_t)BG, 0, 0, 320, 200) == 320 * 200, "and page 0 shows it");
    CHECK(pdos_shadow_n_attached() == NULL, "the owner's shadow is never attached to page 0");

    ev_bitmap(BMP, 512, 320);
    argp(0u, PORT);
    pin(OBS_P_GR_PortOpen, RA_OPEN_PORT);
    w16(PORT + 0x1Au, BMP);
    pout(OBS_P_GR_PortOpen, RA_OPEN_PORT);
    ev_fill(0u, BMP);
    ps = shadow_surf(PDOS_SK_BITMAP, BMP);
    CHECK(ps != NULL && ps->w == 320 && count_v(ps, (uint8_t)BG, 0, 0, 320, 200) == 320 * 200,
          "DrawReportHeader's FillRect of the port: its shadow in the background");

    /* the title: the replay's shadowed one (Windows centring, x 149, the shadow at y + 1) is drawn again */
    if (ps != NULL) {
        PdosPort pp;
        pdos_port_init(&pp, ps, 1);
        (void)pdos_text_t(&pp, (const uint8_t *)"AB", 149, 3, 0u);
        (void)pdos_text_t(&pp, (const uint8_t *)"AB", 149, 2, 15u);
    }
    argp(0u, STR_TITLE);
    argw(2u, 160);
    argw(3u, 2);
    argw(4u, 15);
    pin(OBS_P_DrawCenteredShadowedScreenText, RA_TITLE);
    pout(OBS_P_DrawCenteredShadowedScreenText, RA_TITLE);
    CHECK(at_px(ps, 151, 2) == 15u && at_px(ps, 158, 4) == 15u && at_px(ps, 160, 2) == 15u && at_px(ps, 164, 2) == BG,
          "R:0182:00B3: 'AB' centred at (160, 2) in colour 15 (x 151)");
    CHECK(at_px(ps, 149, 2) == BG && at_px(ps, 150, 3) == BG && at_px(ps, 151, 5) == BG,
          "the replay's title and its shadow are gone (no shadow, O14:003A..004E)");
    CHECK(pdos_report_diag()->titles == 1u, "one title");

    /* a row: ProcessCity(city, -1) holds row 97; the unit's name, then the pen text */
    pin(OBS_P_ProcessCity, RA_PROCESS);
    CHECK(pdos_scene_top()->row == 97u && pdos_scene_is_ready(97u) && pdos_scene_wants_n(),
          "ProcessCity(city, -1): row 97 over the report, held ready (the frame stays N)");
    pout(OBS_P_ProcessCity, RA_PROCESS);
    CHECK(!pdos_scene_is_ready(97u) && pdos_scene_top()->row == 25u, "its readiness back after it");
    wstr(STR_TEXT, "AA");
    argp(0u, STR_TEXT);
    argw(2u, 172);
    argw(3u, 32);
    argw(4u, 15);
    pin(OBS_P_DrawScreenText, RA_UNIT);
    pout(OBS_P_DrawScreenText, RA_UNIT);
    ev_textout("B");
    CHECK(at_px(ps, 190, 32) == 15u && at_px(ps, 193, 34) == 15u && at_px(ps, 194, 32) == BG,
          "the pen text at 172 + the DOS width of 'AA' (18), colour 15: 'B' at (190, 32)");
    ev_textout("A");
    CHECK(at_px(ps, 190, 40) == BG && pdos_report_diag()->other >= 1u,
          "a second pen text without a name is the engine's");

    /* an improvement: TruncateStringToLogicalWidth's original truncated by R:1F4D:04F7's rule */
    wstr(STR_TEXT, "AAAAAAAAAAAAA");
    argp(0u, STR_TEXT);
    argw(2u, 96);
    pin(OBS_P_TruncateStringToLogicalWidth, RA_TRUNC);
    wstr(STR_TEXT, "AAAAAAAAAA.");                  /* the core's truncation by Windows widths: not used */
    pout(OBS_P_TruncateStringToLogicalWidth, RA_TRUNC);
    argp(0u, STR_TEXT);
    argw(2u, 172);
    argw(3u, 40);
    pin(OBS_P_DrawScreenText, RA_IMPR);
    pout(OBS_P_DrawScreenText, RA_IMPR);
    ev_textout("D");
    memcpy(tr, "AAAAAAAAAAAAA", 14u);
    pdos_port_init(&mp, &pdos_mn()->page[1], 1);
    pdos_truncate(&mp, tr, 96);
    x_impr = (int16_t)(172 + pdos_text_width(&mp, tr));
    CHECK(x_impr > 172 && x_impr <= 172 + 96 + 9 && at_px(ps, x_impr, 40) == 15u && at_px(ps, x_impr + 1, 40) == BG,
          "the improvement: the pen at 172 + the DOS width of the truncated original (x %d)", x_impr);

    /* a production of 40h or more: the stats line's pen; DOS draws BA06 at 172 */
    argp(0u, STR_TEXT);
    argw(2u, 80);
    argw(3u, 48);
    pin(OBS_P_DrawScreenText, RA_STATS);
    pout(OBS_P_DrawScreenText, RA_STATS);
    ev_textout("C");
    CHECK(at_px(ps, 176, 48) == 15u && at_px(ps, 175, 48) == BG, "no production name: the pen text at 172");
    CHECK(pdos_report_diag()->pens == 3u, "three pen texts (%u)", pdos_report_diag()->pens);

    /* the page to the window and to page 0 */
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    ev_copy();
    CHECK(at_px(ws, 151, 2) == 15u && at_px(ws, 190, 32) == 15u && at_px(ws, 0, 199) == BG,
          "CopyPortToWindow: the port's shadow in the window's");
    CHECK(at_px(p0, 151, 2) == 15u && at_px(p0, 190, 32) == 15u && count_v(p0, 3u, 0, 0, 320, 200) == 0,
          "and on page 0");
    CHECK(pdos_report_diag()->copies == 1u && logged("report_copy", 1) != 0, "one copy, logged");

    /* the close: CloseReportScreen pops 98 and 25; the window's destruction ends the report */
    pin(OBS_P_CloseReportScreen, RA_CLOSE);
    CHECK(pdos_scene_top()->row == 67u && pdos_scene_wants_n() && pdos_report_shown(),
          "CloseReportScreen's wait: row 67 on top, still the N frame");
    ev_destroy(WND);
    CHECK(!pdos_report_shown() && !pdos_report_pointer_hidden() && pdos_report_wnd() == 0u, "the window's end ends it");
    CHECK(!pdos_scene_is_ready(67u) && !pdos_scene_is_ready(98u) && !pdos_scene_is_ready(25u) && !pdos_scene_wants_n(),
          "rows 67 and 98 not ready, row 25 back to not ready: the A frame");
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE, "City Status names its exit kind: none (O14:013B)");
    CHECK(logged("report_end", PDOS_EXIT_NONE) != 0, "logged: report_end");
    pout(OBS_P_ShowCityStatus, RA_SHOW);
    CHECK(pdos_scene_depth() == 0, "ShowCityStatus's exit pops row 67");
    d = pdos_report_diag();
    CHECK(d->opens == 1u && d->ends == 1u && d->fills_window == 1u && d->fills_port == 1u && d->city_holds == 1u,
          "counted: %u opens, %u ends, %u window fills, %u port fills, %u holds", d->opens, d->ends, d->fills_window,
          d->fills_port, d->city_holds);
    CHECK(strstr(pdos_report_diag_line(), "report opens 1 ends 1") == pdos_report_diag_line(), "the diag line");

    /* row 25 ready before the report is ready after it */
    open_city_status(1);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(25u), "a second report shows");
    pout(OBS_P_ShowCityStatus, RA_SHOW);
    CHECK(!pdos_report_shown() && pdos_scene_is_ready(25u) && !pdos_scene_is_ready(67u),
          "ShowCityStatus's exit without the window's end still ends it; row 25's readiness restored (1)");
    ev_destroy(WND);
    CHECK(pdos_report_diag()->ends == 2u, "ended once (%u)", pdos_report_diag()->ends);
}

static void test_outside(void)
{
    setup();
    pdos_scene_set_ready(98u, 0);
    wstr(STR_TITLE, "AB");
    argp(0u, STR_TITLE);
    argw(2u, (int)BG);
    pin(OBS_P_OpenReportScreenWithHeader, RA_OTHER);
    CHECK(!pdos_report_shown() && !pdos_scene_is_ready(98u) && !pdos_scene_wants_n(),
          "a report outside the table (D7b, D7c) is not shown: the A frame as before");
    CHECK(pdos_report_diag()->portraits == 1u, "but its portraits are loaded at its use");
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_fill(WND, 0u);
    CHECK(pdos_report_wnd() == 0u && pdos_report_diag()->fills_window == 0u, "its window is not the owner's");
    pin(OBS_P_CloseReportScreen, RA_CLOSE);
    ev_destroy(WND);
    CHECK(pdos_fx_exit_pending() == -1 && pdos_report_diag()->ends == 0u, "and names no exit kind");
}

/* ---- extension D7b: the advisors' reports ---------------------------------------------------------------------- */
#define RA_SC_FILL 0x1018051Au                  /* ShowScienceReport's bulb bar fill (O14:022E..0244) */
#define RA_SC_ICON 0x10180548u                  /* its icon (O14:0253..0270) */
#define RA_SC_CTEXT 0x101805CDu                 /* its centred line (O14:02D0..02F7) */
#define RA_SC_ROW 0x10180645u                   /* its advance rows (O14:02FF..032F) */
#define RA_MI_LINE 0x10180708u                  /* ShowMilitaryReport's rule (O14:03F1..0405) */
#define RA_MI_SPRITE 0x10180732u                /* its unit sprite (O14:040D..0432) */
#define RA_MI_NAME 0x1018074Du                  /* the unit's name (O14:0442..0453) */
#define RA_CA_ENTRY 0x10180000u                 /* DrawCasualtyReport's entry (its site is not read) */
#define RA_CA_CIV 0x10180B8Au                   /* DrawCasualtyReport's civilization text (O14:078F..07A2) */
#define RA_CA_FRAME 0x10180BD4u                 /* its frame of the human's losses (O14:07C3..07E0) */
#define RA_TR_COLOUR 0x10180DA8u                /* ShowTradeReport's disorder text (O14:0A7A..0A8A) */
#define RA_TR_PROC 0x10180D25u                  /* its ProcessCity(city, -1) */
#define RA_IN_PEN 0x101814EFu                   /* ShowIntelligenceAdvisor's name and relation pen (O14:0EB0..0ECE) */
#define RA_IN_POLL 0x10181646u                  /* its PollMouseClick (1018:1641) */
#define RA_IN_LABEL 0x101815FEu                 /* its DrawBeveledLabelBox (the INFO button) */
#define RA_LB_FILL 0x10308C6Eu                  /* DrawBeveledLabelBox's fill, light, dark lines, text */
#define RA_LB_LIGHT 0x10308C8Eu
#define RA_LB_DARK 0x10308CD5u
#define RA_LB_TEXT 0x10308D28u
#define RA_AT_NAME 0x10181E6Cu                  /* ShowAttitudeAdvisor's city name (its y: the row's) */
#define RA_AT_PROC 0x10181E35u                  /* its ProcessCity(city, -1) */
#define RA_PP_HAPPY 0x10308391u                 /* DrawCityPeopleRow's DrawTiles */
#define RA_PP_UNHAPPY 0x10308455u
#define RA_PT_PAL 0x10182519u                   /* DrawAdvisorPortrait's AnimatePaletteFromGrPort */
#define RA_PT_TILE 0x1018259Fu                  /* its DrawTile */
#define VA_SHAPES 0x14200128u                   /* g_advisorShapes[4] */
#define VA_CITY 0x142054FCu                     /* g_cities[], 1Ch bytes, the size at +7 */
#define VA_OVERFLOW 0x126000AEu                 /* g_unhappyOverflow */
#define H_UNHAPPY 0x0055u                       /* the citizens' tiles: page 2 (0, 0) and (12, 0), 12 x 14 */
#define H_HAPPY 0x0056u

/* the civilizations' DOS colours (PDOS_T_CIV_MAIN_COLOUR): civ 2 -> 12, civ c -> c + 1 otherwise */
static uint16_t q_u16(int table, uint32_t i)
{
    if (table != PDOS_T_CIV_MAIN_COLOUR || i > 7u) {
        return 0u;
    }
    return (uint16_t)(i == 2u ? 12u : i + 1u);
}

static const PdosReportQ g_q7 = {m_read, q_font, q_pic, q_u16};

/* a report of the table opened through the opener `probe` with the background argument bg: its port's shadow */
static PdosSurf *open_report(uint16_t probe, int bg)
{
    pin(probe, RA_SHOW);
    wstr(STR_TITLE, "AB");
    argp(0u, STR_TITLE);
    argw(2u, bg);
    pin(OBS_P_OpenReportScreenWithHeader, RA_OPEN);
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_fill(WND, 0u);
    ev_bitmap(BMP, 512, 320);
    argp(0u, PORT);
    pin(OBS_P_GR_PortOpen, RA_OPEN_PORT);
    w16(PORT + 0x1Au, BMP);
    pout(OBS_P_GR_PortOpen, RA_OPEN_PORT);
    ev_fill(0u, BMP);
    return shadow_surf(PDOS_SK_BITMAP, BMP);
}

/* a SRCCOPY BitBlt into the bitmap dst from the bitmap src (0: none) of the rectangle (l, t)..(r, b) */
static void ev_blit(uint16_t dst, uint16_t src, int l, int t, int r, int b)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.hbmp = dst;
    d.rect.l = (int16_t)l;
    d.rect.t = (int16_t)t;
    d.rect.r = (int16_t)r;
    d.rect.b = (int16_t)b;
    d.changed = d.rect;
    d.src_hbmp = src;
    d.rop = SRCCOPY;
    e.u.draw = &d;
    ev(&e);
}

/* the replay's place hook as pdos_replay.c calls it at a primitive's exit draw: the words after it in out[] */
static int place(uint32_t ra, int a0, int a1, int a2, int a3, int a4, const char *text, PdosShadow *dst,
                 int16_t *out)
{
    void *ctx = NULL;
    PdosReplayPlaceFn fn = pdos_replay_place(&ctx);
    PdosReplaySite st;
    int r;
    memset(&st, 0, sizeof st);
    st.id = (uint16_t)OBS_P_DrawScreenText;
    st.ra = ra;
    st.a[0] = (int16_t)a0;
    st.a[1] = (int16_t)a1;
    st.a[2] = (int16_t)a2;
    st.a[3] = (int16_t)a3;
    st.a[4] = (int16_t)a4;
    st.text = text;
    st.font = 1;
    st.kind = 3u;
    r = fn != NULL ? fn(&st, dst, ctx) : -1;
    memcpy(out, st.a, sizeof st.a);
    return r;
}

static int words(const int16_t *a, int a0, int a1, int a2, int a3, int a4)
{
    return a[0] == a0 && a[1] == a1 && a[2] == a2 && a[3] == a3 && a[4] == a4;
}

static PdosShadow *port_shadow(void)
{
    return pdos_shadow_find(PDOS_SK_BITMAP, BMP, PDOS_RS_DOS);
}

static void close_report(uint16_t probe)
{
    pin(OBS_P_CloseReportScreen, RA_CLOSE);
    ev_destroy(WND);
    pout(probe, RA_SHOW);
}

/* Science (row 72) and City Status: the place hook by the call site */
static void test_d7b_science(void)
{
    PdosSurf *ps;
    int16_t a[6];
    const PdosReportDiag *d;
    setup();
    pdos_report_set_query(&g_q7);
    CHECK(pdos_replay_place(NULL) != NULL, "the renderer registers its place hook at the reset");
    ps = open_report(OBS_P_ShowScienceReport, 1);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(72u) && pdos_scene_wants_n() && ps != NULL &&
              count_v(ps, 1u, 0, 0, 320, 200) == 320 * 200,
          "Science (row 72, O14:014B): the N frame in the opener's background (1, O14:0152)");
    CHECK(place(RA_SC_FILL, 10, 0x1B, 100, 0x12, 9, "", port_shadow(), a) == 1 && words(a, 10, 0x19, 100, 0x10, 9),
          "O14:022E..0244: the bulb bar's fill at y 19h, 10h high (the core's 1Bh, 12h)");
    CHECK(place(RA_SC_ICON, 0x110, 0x24, 12, 0, 0, "", port_shadow(), a) == 1 && words(a, 0x110, 0x21, 12, 0, 0),
          "O14:0253..0270: the icon at y 21h (x kept)");
    CHECK(place(RA_SC_ROW, 8, 0x30, 15, 0, 0, "", port_shadow(), a) == 1 && words(a, 8, 0x2A, 15, 0, 0),
          "O14:02FF..032F: the advance rows 6 higher (from y 2Ah)");
    CHECK(place(RA_SC_CTEXT, 160, 0x1C, 15, 0, 0, "AB", port_shadow(), a) == 0,
          "O14:02D0..02F7: the centred line drawn by the hook itself (nothing for the replay)");
    CHECK(at_px(ps, 151, 0x1A) == 15u && at_px(ps, 163, 0x1A) == 15u && at_px(ps, 159, 0x1A) == 0u &&
              at_px(ps, 164, 0x1A) == 0u && at_px(ps, 151, 0x1D) == 1u && at_px(ps, 150, 0x1A) == 1u,
          "at y 1Ah: colour 0 at x + 1 (beside), then colour 15 centred on x (not the replay's shadow below)");
    d = pdos_report_diag();
    CHECK(d->placed == 4u, "four primitives placed (%u)", d->placed);
    CHECK(place(0x10180000u, 8, 0x30, 15, 0, 0, "", port_shadow(), a) == 1 && words(a, 8, 0x30, 15, 0, 0) &&
              place(RA_SC_ROW, 8, 0x30, 15, 0, 0, "", pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS), a) == 1 &&
              words(a, 8, 0x30, 15, 0, 0) && place(RA_SC_ROW, 8, 0x30, 15, 0, 0, "", NULL, a) == 1 &&
              pdos_report_diag()->placed == 4u,
          "another call site, the window's shadow or no shadow: unchanged");
    close_report(OBS_P_ShowScienceReport);
    CHECK(!pdos_report_shown() && pdos_fx_exit_pending() == PDOS_EXIT_NONE && pdos_scene_depth() == 0,
          "its close: the exit kind none (O14:013B)");
    CHECK(place(RA_SC_ROW, 8, 0x30, 15, 0, 0, "", port_shadow(), a) == 1 && words(a, 8, 0x30, 15, 0, 0),
          "no report: unchanged");

    setup();
    pdos_report_set_query(&g_q7);
    (void)open_report(OBS_P_ShowCityStatus, 8);
    CHECK(pdos_report_shown() && place(RA_SC_ROW, 8, 0x30, 15, 0, 0, "", port_shadow(), a) == 1 &&
              words(a, 8, 0x30, 15, 0, 0) && pdos_report_diag()->placed == 0u,
          "City Status (row 67): the hook changes nothing (D7a's rendering)");
    close_report(OBS_P_ShowCityStatus);
}

/* OPT-GFX-EGA-05: a report with the program's driver EGA: DOS draws it on the port's shadow by EGRAPHIC's rules */
static void test_ega(void)
{
    PdosSurf *ps;
    int16_t a[6];
    int i, all = 1;
    setup();
    pdos_ega_select(1);                          /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    pdos_report_set_query(&g_q7);
    ps = open_report(OBS_P_ShowScienceReport, 0x22);
    CHECK(ps != NULL && ps->drv == 1u && count_v(ps, 2u, 0, 0, 320, 200) == 320 * 200,
          "EGA: the opener's background 22h on the port's shadow through E#39: its low nibble 2");
    CHECK(place(RA_SC_CTEXT, 160, 0x1C, 0x1F, 0, 0, "AB", port_shadow(), a) == 0 && at_px(ps, 151, 0x1A) == 15u &&
              at_px(ps, 159, 0x1A) == 0u,
          "EGA: the centred line in 1Fh drawn as 15 (the text's set/reset, bits 0..3), its shadow in 0");
    for (i = 0; i < 320 * 200; i++) {
        all &= ps->px[(size_t)(i / 320) * (size_t)ps->stride + (size_t)(i % 320)] < 16u;
    }
    CHECK(all, "EGA: every pixel of the shadow an EGA colour");
    close_report(OBS_P_ShowScienceReport);
    setup();
    pdos_ega_select(0);
    pdos_report_set_query(&g_q7);
    ps = open_report(OBS_P_ShowScienceReport, 0x22);
    CHECK(ps != NULL && count_v(ps, 0x22u, 0, 0, 320, 200) == 320 * 200, "VGA again: the background 22h itself");
    close_report(OBS_P_ShowScienceReport);
}

/* Military (row 68), its Losses page; Trade (row 71) */
static void test_d7b_military_trade(void)
{
    PdosSurf *ps;
    int16_t a[6];
    setup();
    pdos_report_set_query(&g_q7);
    ps = open_report(OBS_P_ShowMilitaryReport, 1);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(68u) && count_v(ps, 1u, 0, 0, 320, 200) == 320 * 200,
          "Military Status (row 68, O14:03AD): background 1 (O14:03B5)");
    CHECK(place(RA_MI_LINE, 0x1E, 50, 0x13C, 50, 9, "", port_shadow(), a) == 1 && words(a, 0x24, 50, 0x13F, 50, 9),
          "O14:03F1..0405: the rule from x 24h to 13Fh");
    CHECK(place(RA_MI_SPRITE, 2 + 0x16, 46, 7, 0, 0, "", port_shadow(), a) == 1 && words(a, 18, 47, 7, 0, 0) &&
              place(RA_MI_SPRITE, 2, 46, 7, 0, 0, "", port_shadow(), a) == 1 && words(a, 2, 47, 7, 0, 0),
          "O14:040D..0432: the unit sprites at 2 + 16 (n & 1) (the core's 2 + 22 (n & 1)), one row lower");
    CHECK(place(RA_MI_NAME, 0x30, 48, 15, 0, 0, "AA", port_shadow(), a) == 1 && words(a, 0x24, 48, 15, 0, 0),
          "O14:0442..0453: the unit's name at x 24h");
    pin(OBS_P_DrawCasualtyReport, RA_CA_ENTRY);
    ev_fill(0u, BMP);
    CHECK(count_v(ps, 4u, 0, 0, 320, 200) == 320 * 200, "the Losses page (O14:061F): background 4 (O14:0626)");
    CHECK(place(RA_CA_CIV, 0x40, 60, 0x13, 0, 0, "AA", port_shadow(), a) == 1 && words(a, 0x40, 60, 4, 0, 0) &&
              place(RA_CA_CIV, 0x40, 60, 7, 0, 0, "AA", port_shadow(), a) == 1 && words(a, 0x40, 60, 7, 0, 0),
          "O14:078F..07A2: civilization 3's colour 13h as DOS [1946h + 6] (4 here); an EGA colour stays");
    CHECK(place(RA_CA_FRAME, 0x64, 0x19, 0x12, 40, 15, "", port_shadow(), a) == 1 &&
              words(a, 0x64, 0x19, 0x13, 41, 2),
          "O14:07C3..07E0: the human's frame (player 1) in [1946h + 2], R:1D05:0A05's inclusive corners");
    close_report(OBS_P_ShowMilitaryReport);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE, "Military's exit kind none");

    setup();
    pdos_report_set_query(&g_q7);
    ps = open_report(OBS_P_ShowTradeReport, 2);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(71u) && count_v(ps, 2u, 0, 0, 320, 200) == 320 * 200,
          "Trade (row 71, O14:07F1): background 2 (O14:0839)");
    CHECK(place(RA_TR_COLOUR, 0x20, 70, 4, 0, 0, "AA", port_shadow(), a) == 1 && words(a, 0x20, 70, 10, 0, 0),
          "O14:0A7A..0A8A: a city in disorder in colour 10 (the core's 4)");
    argw(0u, 2);
    argw(1u, -1);
    pin(OBS_P_ProcessCity, RA_TR_PROC);
    CHECK(pdos_scene_top()->row == 97u && pdos_scene_wants_n(), "its ProcessCity(city, -1): row 97 held (O14:0A1D)");
    pout(OBS_P_ProcessCity, RA_TR_PROC);
    CHECK(!pdos_scene_is_ready(97u) && pdos_report_diag()->city_holds == 1u, "released after it");
    close_report(OBS_P_ShowTradeReport);
}

/* Intelligence (row 69): the background, the INFO buttons, the pens, the INFO wait and the dossier */
static void test_d7b_intelligence(void)
{
    PdosSurf *ps;
    PdosSurf *ws;
    PdosPort mp;
    int16_t a[6];
    int16_t wb;
    const PdosReportDiag *d;
    setup();
    pdos_report_set_query(&g_q7);
    ps = open_report(OBS_P_ShowIntelligenceAdvisor, 0);
    ws = shadow_surf(PDOS_SK_WINDOW, WND);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(69u) && count_v(ps, 1u, 0, 0, 320, 200) == 320 * 200 &&
              count_v(ws, 1u, 0, 0, 320, 200) == 320 * 200,
          "Intelligence (row 69, O14:0D43): DOS background 1 (O14:0D4B) where the core passes 0");
    CHECK(pdos_report_pointer_hidden() && !pdos_report_info_wait(), "the pointer hidden until the INFO wait");

    /* the INFO buttons: R:0D12:71BF's colours from the civilization's [1946h + 2 civ] */
    CHECK(place(RA_LB_FILL, 0x119, 0x14, 0x25, 0x10, 0x12, "", port_shadow(), a) == 1 &&
              words(a, 0x119, 0x14, 0x25, 0x10, 0x12),
          "a label site outside DrawBeveledLabelBox: unchanged");
    argw(6u, 0x12);
    pin(OBS_P_DrawBeveledLabelBox, RA_IN_LABEL);
    CHECK(place(RA_LB_FILL, 0x119, 0x14, 0x25, 0x10, 0x12, "", port_shadow(), a) == 1 && a[4] == 12 &&
              place(RA_LB_LIGHT, 0x119, 0x14, 0x13E, 0x14, 0x1A, "", port_shadow(), a) == 1 && a[4] == 7 &&
              place(RA_LB_DARK, 0x11A, 0x24, 0x13E, 0x24, 0x0A, "", port_shadow(), a) == 1 && a[4] == 4 &&
              place(RA_LB_TEXT, 0x12C, 0x1A, 0x12, 0, 0, "AB", port_shadow(), a) == 1 && a[2] == 4,
          "civilization 2 (12): fill 12, light 7, dark 4, text 12 ^ 8 = 4 (R:0D12:71C5..72AE)");
    pout(OBS_P_DrawBeveledLabelBox, RA_IN_LABEL);
    argw(6u, 0x13);
    pin(OBS_P_DrawBeveledLabelBox, RA_IN_LABEL);
    CHECK(place(RA_LB_FILL, 0x119, 0x2C, 0x25, 0x10, 0x13, "", port_shadow(), a) == 1 && a[4] == 4 &&
              place(RA_LB_LIGHT, 0x119, 0x2C, 0x13E, 0x2C, 0x1A, "", port_shadow(), a) == 1 && a[4] == 12 &&
              place(RA_LB_DARK, 0x11A, 0x3C, 0x13E, 0x3C, 0x0A, "", port_shadow(), a) == 1 && a[4] == 8 &&
              place(RA_LB_TEXT, 0x12C, 0x32, 0x13, 0, 0, "AB", port_shadow(), a) == 1 && a[2] == 12,
          "civilization 3 (4): fill 4, light 12, dark 8, text 12");
    pout(OBS_P_DrawBeveledLabelBox, RA_IN_LABEL);
    CHECK(pdos_report_diag()->labels == 2u, "two labels (%u)", pdos_report_diag()->labels);

    /* the name and the relation: one DOS string in colour 7 (the core's pen texts after its name) */
    CHECK(place(RA_IN_PEN, 20, 60, 15, 0, 0, "AA", port_shadow(), a) == 1 && words(a, 20, 60, 15, 0, 0),
          "O14:0EB0..0ECE: the name drawn by the replay where the core draws it");
    pdos_port_init(&mp, &pdos_mn()->page[1], 1);
    wb = pdos_text_width(&mp, (const uint8_t *)"B");
    ev_textout("B");
    ev_textout("D");
    CHECK(at_px(ps, 38, 60) == 7u && at_px(ps, 41, 62) == 7u && at_px(ps, 42, 60) == 1u &&
              at_px(ps, 38 + wb, 60) == 7u && at_px(ps, 39 + wb, 60) == 1u && pdos_report_diag()->pens == 2u,
          "its pen texts at x 20 + 18 in colour 7, the second after the first (one string)");
    (void)place(0x10180000u, 0, 0, 0, 0, 0, "", port_shadow(), a);
    ev_textout("A");
    CHECK(pdos_report_diag()->pens == 2u && at_px(ps, 39 + 2 * wb, 60) == 1u,
          "a primitive ends the pen: a later pen text is not the renderer's");

    /* the INFO wait: the pointer shown (O14:1079), the I-report/info rows' scene */
    pin(OBS_P_PollMouseClick, RA_IN_POLL);
    CHECK(pdos_report_info_wait() && !pdos_report_pointer_hidden() && pdos_report_diag()->info_waits == 1u,
          "PollMouseClick at 1018:1641: Intelligence's wait for INFO, the pointer shown");
    pin(OBS_P_PollMouseClick, RA_IN_POLL);
    CHECK(pdos_report_diag()->info_waits == 1u, "its poll loop is one wait");

    /* a dossier (O14:1164 over the report): the nested window, then the report again, then the 1B44 exit */
    wstr(STR_TITLE, "AB");
    argp(0u, STR_TITLE);
    argw(2u, 0);
    pin(OBS_P_OpenReportScreenWithHeader, 0x10181758u);
    CHECK(pdos_report_shown() && !pdos_report_info_wait() && pdos_report_pointer_hidden() &&
              pdos_report_diag()->nests == 1u,
          "the dossier's opener: nested over the report, the INFO wait over, the pointer hidden (O14:0000)");
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(WND2, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_fill(WND2, 0u);
    CHECK(pdos_report_wnd() == WND2 && count_v(shadow_surf(PDOS_SK_WINDOW, WND2), 1u, 0, 0, 320, 200) == 320 * 200,
          "the dossier's window is the report window now, in background 1 (O14:116B)");
    pin(OBS_P_CloseReportScreen, RA_CLOSE);
    ev_destroy(WND2);
    CHECK(pdos_report_shown() && pdos_report_wnd() == WND && pdos_scene_wants_n(),
          "the dossier's end: the report's own window again, still the N frame");
    pin(OBS_P_PollMouseClick, RA_IN_POLL);
    CHECK(pdos_report_info_wait() && pdos_report_diag()->info_waits == 2u, "the INFO wait again (O14:113F)");
    close_report(OBS_P_ShowIntelligenceAdvisor);
    CHECK(!pdos_report_shown() && pdos_fx_exit_pending() == PDOS_EXIT_1B44 && logged("report_end", PDOS_EXIT_1B44),
          "after a dossier the report ends with R:0238:1B44 (O14:1147..114D)");
    d = pdos_report_diag();
    CHECK(d->opens == 1u && d->ends == 1u, "one report (%u opens, %u ends)", d->opens, d->ends);

    setup();
    pdos_report_set_query(&g_q7);
    (void)open_report(OBS_P_ShowIntelligenceAdvisor, 0);
    pin(OBS_P_PollMouseClick, 0x10180000u);
    CHECK(!pdos_report_info_wait(), "a PollMouseClick elsewhere is no INFO wait");
    pin(OBS_P_PollMouseClick, RA_IN_POLL);
    close_report(OBS_P_ShowIntelligenceAdvisor);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE && !pdos_report_info_wait(),
          "without a dossier: the exit kind none (O14:1154: R:0866:25D7)");
}

/* Attitude (row 70): the citizens at their DOS places, the unhappy overflow recoloured; the advisor's portrait */
static void test_d7b_attitude(void)
{
    PdosSurf *ps;
    PdosSurf *p2;
    PdosProvDos pd;
    int x, y, ok;
    const PdosReportDiag *d;
    setup();
    pdos_report_set_query(&g_q7);
    for (y = 0; y < 60; y++) {
        for (x = 0; x < 160; x++) {
            g_pic_px[y * 160 + x] = (uint8_t)(16 * (x / 40) + (x + y) % 16 + 1);
        }
    }
    memset(&g_pic, 0, sizeof g_pic);
    g_pic.w = 160u;
    g_pic.h = 60u;
    g_pic.px = g_pic_px;
    p2 = &pdos_ma()->page[2];
    for (y = 0; y < 14; y++) {
        memset(p2->px + (size_t)y * (size_t)p2->stride, 5, 12u);           /* the unhappy tile: colour 5 */
        memset(p2->px + (size_t)y * (size_t)p2->stride + 12u, 6, 12u);     /* the happy one: 6 */
    }
    pdos_prov_reset();                               /* the entries' pool */
    memset(&pd, 0, sizeof pd);
    pd.how = PDOS_PROV_PAGE2;
    pd.w = 12;
    pd.h = 14;
    pdos_prov_note(H_UNHAPPY, &pd);
    pd.x = 12;
    pdos_prov_note(H_HAPPY, &pd);
    w16(VA_CITY + 0x1Cu * 3u + 7u, 4u);              /* city 3: size 4 */
    w16(VA_OVERFLOW, 1u);                            /* one unhappy citizen over */
    for (x = 0; x < 4; x++) {
        w16(VA_SHAPES + 2u * (uint32_t)x, (uint16_t)(0x70 + x));
    }
    ps = open_report(OBS_P_ShowAttitudeAdvisor, 9);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(70u) && count_v(ps, 9u, 0, 0, 320, 200) == 320 * 200,
          "Attitude Survey (row 70, O14:15F4): background 9 (O14:15FB)");

    /* row 1: the name's y 40, ProcessCity(3, -1), two unhappy citizens and a happy one */
    argp(0u, STR_TEXT);
    argw(2u, 10);
    argw(3u, 40);
    pin(OBS_P_DrawScreenText, RA_AT_NAME);
    pout(OBS_P_DrawScreenText, RA_AT_NAME);
    argw(0u, 3);
    argw(1u, -1);
    pin(OBS_P_ProcessCity, RA_AT_PROC);
    pout(OBS_P_ProcessCity, RA_AT_PROC);
    argw(0u, (int)H_UNHAPPY);
    argp(1u, PORT);
    argw(3u, 120);
    argw(4u, 30);
    argw(5u, 1);
    pin(OBS_P_DrawTile, RA_PP_UNHAPPY);
    CHECK(at_px(ps, 90, 37) == 12u && at_px(ps, 101, 50) == 12u && at_px(ps, 102, 37) == 9u &&
              at_px(ps, 89, 37) == 9u && at_px(ps, 90, 51) == 9u,
          "the first citizen at 50h + (x - 64h) / 2 = 90, y - 3 (R:0D12:6ED4), recoloured 5 -> 12 (one over)");
    ev_fill(0u, BMP);
    CHECK(at_px(ps, 90, 37) == 12u && pdos_report_diag()->dropped == 1u, "the Windows tile's drawing dropped");
    {
        /* DrawTileImpl's palette branch: its buffer (CreatePortBitmap, 11A8:12BC) made in the DrawTile, the port's
           rectangle copied in (11A8:12F1), the tile composed as raw bits (SetBitmapBits, 11A8:135A), copied back
           (11A8:137B); the other branch: its image bitmap (11A8:0F2C) copied to the port (11A8:114D) */
        uint32_t un = pdos_shadow_unexplained();
        ev_bitmap(0x0B20u, 24, 48);
        ev_blit(0x0B20u, BMP, 0, 0, 24, 48);
        ev_bits(0x0B20u, 24, 48);
        ev_blit(BMP, 0x0B20u, 144, 59, 168, 107);
        CHECK(pdos_shadow_unexplained() == un && pdos_report_diag()->dropped == 2u && at_px(ps, 90, 37) == 12u &&
                  pdos_shadow_find(PDOS_SK_BITMAP, 0x0B20u, PDOS_RS_DOS) == NULL,
              "the DrawTile's buffer declined (no shadow): its raw bits not followed, nothing unexplained, the copy "
              "back dropped");
        ev_bitmap(0x0B23u, 24, 48);
        ev_bits(0x0B23u, 24, 48);
        ev_blit(BMP, 0x0B23u, 144, 59, 168, 107);
        CHECK(pdos_shadow_unexplained() == un && pdos_report_diag()->dropped == 3u && at_px(ps, 90, 37) == 12u &&
                  pdos_shadow_find(PDOS_SK_BITMAP, 0x0B23u, PDOS_RS_DOS) == NULL,
              "the other branch's image bitmap declined too, its copy to the port dropped");
    }
    pout(OBS_P_DrawTile, RA_PP_UNHAPPY);
    argw(3u, 134);
    pin(OBS_P_DrawTile, RA_PP_UNHAPPY);
    pout(OBS_P_DrawTile, RA_PP_UNHAPPY);
    CHECK(at_px(ps, 97, 37) == 5u && at_px(ps, 108, 50) == 5u && at_px(ps, 96, 37) == 12u && at_px(ps, 109, 37) == 9u,
          "the second at 90 + 7 + (134 - 120 - 14) / 2 = 97 (the DOS pitch 7), not recoloured (the overflow is 1)");
    argw(0u, (int)H_HAPPY);
    argw(3u, 148);
    pin(OBS_P_DrawTile, RA_PP_HAPPY);
    pout(OBS_P_DrawTile, RA_PP_HAPPY);
    CHECK(at_px(ps, 104, 37) == 6u && at_px(ps, 115, 37) == 6u && at_px(ps, 116, 37) == 9u,
          "a happy one at 104");
    /* row 2: staggered by 4 (O14:16A5) */
    argp(0u, STR_TEXT);
    argw(2u, 10);
    argw(3u, 70);
    pin(OBS_P_DrawScreenText, RA_AT_NAME);
    pout(OBS_P_DrawScreenText, RA_AT_NAME);
    argw(0u, 3);
    argw(1u, -1);
    pin(OBS_P_ProcessCity, RA_AT_PROC);
    pout(OBS_P_ProcessCity, RA_AT_PROC);
    argw(0u, (int)H_HAPPY);
    argp(1u, PORT);
    argw(3u, 0x68 + 10);
    pin(OBS_P_DrawTile, RA_PP_HAPPY);
    pout(OBS_P_DrawTile, RA_PP_HAPPY);
    CHECK(at_px(ps, 89, 67) == 6u && at_px(ps, 88, 67) == 9u, "the second row's first at 50h + 4 + (x - 68h) / 2 = 89");
    CHECK(pdos_report_diag()->citizens == 4u, "four citizens (%u)", pdos_report_diag()->citizens);

    /* the portrait: the panel dropped, the advisor's page-2 portrait (T1) at (278, 2) */
    pin(OBS_P_AnimatePaletteFromGrPort, RA_PT_PAL);
    ev_fill(0u, BMP);
    CHECK(at_px(ps, 90, 37) == 12u && pdos_report_diag()->dropped == 4u, "DrawAdvisorPortrait's panel dropped");
    {
        uint32_t un = pdos_shadow_unexplained();
        ev_bitmap(0x0B22u, 24, 48);                  /* made outside a DrawTile: not the report's */
        ev_blit(0x0B22u, 0x0B21u, 0, 0, 24, 48);
        ev_bits(0x0B22u, 24, 48);
        CHECK(pdos_shadow_unexplained() == un && pdos_shadow_find(PDOS_SK_BITMAP, 0x0B22u, PDOS_RS_DOS) == NULL &&
                  pdos_report_diag()->dropped == 4u,
              "a bitmap made outside the report's DrawTile is not the report's");
    }
    argw(0u, 0x72);
    argp(1u, PORT);
    argw(3u, 440);
    argw(4u, 2);
    pin(OBS_P_DrawTile, RA_PT_TILE);
    ok = 1;
    for (y = 0; y < 60 && ok; y++) {
        for (x = 0; x < 40 && ok; x++) {
            ok = at_px(ps, 278 + x, 2 + y) == g_pic_px[y * 160 + 80 + x];
        }
    }
    CHECK(ok && pdos_report_diag()->drawn_portraits == 1u,
          "advisor 2's shape: page 2 (240, 140, 40 x 60) to (278, 2) (O14:0206..0226)");
    ev_fill(0u, BMP);
    CHECK(at_px(ps, 278, 2) == g_pic_px[80] && pdos_report_diag()->dropped == 5u, "the tile's own drawing dropped");
    pout(OBS_P_DrawTile, RA_PT_TILE);
    argw(0u, 0x99);
    pin(OBS_P_DrawTile, RA_PT_TILE);
    pout(OBS_P_DrawTile, RA_PT_TILE);
    argw(0u, 0x99);
    pin(OBS_P_DrawTile, 0x10180000u);
    pout(OBS_P_DrawTile, 0x10180000u);
    pin(OBS_P_DrawTile, 0x11E806D8u);                /* DrawShapeAndFlush's: inside the replay's sprite */
    pout(OBS_P_DrawTile, 0x11E806D8u);
    pin(OBS_P_DrawTile, 0x10308521u);                /* DrawImprovementIconLogical's: the replay's icon */
    pout(OBS_P_DrawTile, 0x10308521u);
    w16(PORT2 + 0x1Au, 0x0B77u);
    argp(1u, PORT2);
    pin(OBS_P_DrawTile, RA_PP_HAPPY);
    pout(OBS_P_DrawTile, RA_PP_HAPPY);
    d = pdos_report_diag();
    CHECK(d->tile_unknown == 2u && d->citizens == 4u && d->drawn_portraits == 1u,
          "an unknown shape and an unknown site drop the tile (%u); another port's tile, a replayed sprite's and "
          "icon's are not the report's",
          d->tile_unknown);
    ev_fill(0u, BMP);
    CHECK(count_v(ps, 9u, 0, 0, 320, 200) == 320 * 200, "after the tile's probe the port's fill is the frame's again");
    CHECK(strstr(pdos_report_diag_line(), " citizens 4 labels 0 dropped 5 nests 0 info_waits 0 tile_unknown 2") != NULL,
          "the diag line's D7b counters");
    close_report(OBS_P_ShowAttitudeAdvisor);
    pdos_prov_note(H_UNHAPPY, NULL);
    pdos_prov_note(H_HAPPY, NULL);
}
/* ---- end of extension D7b ---- */

/* ---- extension D7c: the World reports and the historian ------------------------------------------------------- */
#define RA_BLANK 0x11880B53u                    /* OpenBlankReportScreen's call in a report (its site is not read) */
#define RA_BLANK_DLG 0x11880036u                /* GR_DialogOpen(148, ...) in OpenBlankReportScreen 1188:0000 */
#define RA_BLANK_PORT 0x118800C6u               /* GR_PortOpen there */
#define RA_WO_TITLE 0x11880C16u                 /* ShowWondersOfTheWorld's title (O12:0946..0956) */
#define RA_WO_FRAME 0x11880D2Du                 /* its frame (O12:0891..08A9) */
#define RA_WO_ICON 0x11880D46u                  /* its icon (O12:08B1..08C8) */
#define RA_T5_TITLE 0x10800AFCu                 /* ShowTopFiveCities's title (O3:0AB4..0AC4) */
#define RA_T5_NAME 0x10800BE2u                  /* a row's name (O3:0B72..0B8E) */
#define RA_T5_PROC 0x10800BEDu                  /* the row's ProcessCity(city, -1) */
#define RA_T5_ICON 0x10800C2Au                  /* a wonder icon (O3:0BA5..0C1A) */
#define RA_T5_FRAME 0x10800C99u                 /* the row's frame (O3:0C27..0C4B) */
#define RA_SCO_ACH 0x104016C9u                  /* ShowCivilizationScore's achievements line (O20:1032..1041) */
#define RA_SCO_ICON 0x104015F6u                 /* its wonder icon (O20:0F80..0F8C) */
#define RA_SCO_NAME 0x1040161Bu                 /* its wonder name (O20:0F94..0FAC) */
#define RA_SCO_TOTAL 0x10401A8Eu                /* its total (O20:1319..1328) */
#define RA_SCO_PROC 0x1040137Bu                 /* its ProcessCity(city, -1) */
#define RA_DE_BEST 0x1188245Au                  /* DrawDemographicsRank's best civilization (O12:1B24..1B4A) */
#define RA_HI_PALACE 0x118811B8u                /* ShowHistorianReport's DrawMiniPalace call */
#define RA_HI_TILE 0x10881D84u                  /* DrawMiniPalace's DrawTile of a slot */
#define RA_HI_FRAME 0x118811D3u                 /* the historian's frame (O12:0CD5..0CE8) */
#define VA_WONDERS 0x12D8393Eu                  /* g_wonderCities[22] */
#define VA_SPACING 0x142007DCu                  /* g_scoreRowSpacing */
#define VA_REVEAL 0x12D84302u                   /* g_revealAll */
#define VA_CAPITAL 0x12D8391Eu                  /* g_capitalX[8] */
#define VA_VIS 0x13E8000Au                      /* g_tileVisibility, x * 50 + y */
#define VA_TBM 0x12D80000u                      /* g_terrainByMapColor[256] */
#define VA_SCRBUF 0x1420B394u                   /* g_lpScreenBuffer */
#define SCR 0x33000000u                         /* the test's map page */
#define VA_UNITS 0x142062FCu                    /* g_units[8][128], 12 bytes */
#define H_PAL 0x0060u                           /* a mini palace slot's tile: page 2 (0, 20), 7 x 15 */

static PdosWorldState g_ws;

/* no unit and no city in use (the emulated memory or g_ws) */
static void world_empty(uint8_t *units, uint8_t *cities)
{
    int i;
    for (i = 0; i < 8 * 128; i++) {
        units[12 * i + 3] = 0xFFu;                   /* type */
    }
    for (i = 0; i < 128; i++) {
        cities[28 * i + 6] = 0xFFu;                  /* status */
        cities[28 * i + 0xB] = 0xFFu;                /* owner */
    }
}

/* the 4 x 4 tile rule and the layout, pure (O12:0000(1)) */
static void test_d7c_world_rule(void)
{
    int16_t xo, yo;
    PdosWorldSquare q;
    int c;
    memset(&g_ws, 0, sizeof g_ws);
    world_empty(g_ws.units, g_ws.cities);
    for (c = 0; c < 8; c++) {
        g_ws.colour[c] = (uint8_t)(c + 1);
    }
    g_ws.human = 1;
    g_ws.capital_x = 70;
    g_ws.units[0x600 + 3] = 0u;                      /* the human's unit 0 at y 10, unit 1 at y 20 */
    g_ws.units[0x600 + 2] = 10u;
    g_ws.units[0x600 + 12 + 3] = 0u;
    g_ws.units[0x600 + 12 + 2] = 20u;
    g_ws.cities[6] = 0u;                             /* city 0, the human's, at (50, 30) */
    g_ws.cities[4] = 50u;
    g_ws.cities[5] = 30u;
    g_ws.cities[8] = 3u;
    g_ws.cities[0xB] = 1u;
    pdos_world_layout(&g_ws, &xo, &yo);
    CHECK(xo == -30 && yo == 5, "O12:006B..0177: x offset 28h - capital x (-30), y offset 19h - (10 + 30) / 2 (5): "
          "%d %d", xo, yo);
    g_ws.vis[5 * 50 + 10] = 2u;                      /* (5, 10) seen by civ 1 */
    g_ws.terrain[10][5] = 3;
    pdos_world_square(&g_ws, xo, yo, 5, 10, &q);
    CHECK(q.drawn && q.sx == 4 * 55 && q.sy == 4 * 15 && q.tx == 160 + 4 * 3 && q.ty == 111 + 4 && q.mark == 0u,
          "a seen square: at (4 WrapMapX(5 - 30), 4 (10 + 5)), page 2's tile (160 + 4t, 111 + 4((x + y) & 1)) "
          "(O12:02ED..0359)");
    g_ws.vis[6 * 50 + 10] = 4u;
    pdos_world_square(&g_ws, xo, yo, 6, 10, &q);
    CHECK(!q.drawn, "a square another civilization saw: not drawn");
    g_ws.vis[7 * 50 + 46] = 2u;
    pdos_world_square(&g_ws, xo, yo, 7, 46, &q);
    CHECK(!q.drawn, "a seen square off the map at y + y offset 51: not drawn (R:1AEA:1326)");
    g_ws.terrain[11][6] = 20;
    g_ws.reveal = 1;
    pdos_world_layout(&g_ws, &xo, &yo);
    pdos_world_square(&g_ws, xo, yo, 6, 11, &q);
    CHECK(xo == 0 && yo == 0 && q.drawn && q.sx == 24 && q.sy == 44 && q.tx < 0,
          "DGROUP:D806 (g_revealAll): offsets 0, every square drawn; a terrain beyond the tiles: no tile");
    g_ws.reveal = 0;
    g_ws.vis[40 * 50] = 2u;                          /* row 0 seen: the full range */
    pdos_world_layout(&g_ws, &xo, &yo);
    CHECK(xo == -30 && yo == 1, "row 0 or 49 seen: 19h - (0 + 31h) / 2 = 1 (O12:012D..0177): %d", yo);

    /* the marks */
    g_ws.vis[50 * 50 + 30] = 2u;
    g_ws.impr[30][50] = 1u;
    g_ws.occ[30][50] = 1u;
    pdos_world_square(&g_ws, xo, yo, 50, 30, &q);
    CHECK(q.drawn && q.mark == 1u && q.colour == 2u, "the human's city: 4 x 4 in [1946h + 2 owner] (O12:01EF..02A2)");
    g_ws.cities[28 + 6] = 0u;                        /* city 1, civ 2's, at (52, 30), never seen */
    g_ws.cities[28 + 4] = 52u;
    g_ws.cities[28 + 5] = 30u;
    g_ws.cities[28 + 0xB] = 2u;
    g_ws.vis[52 * 50 + 30] = 2u;
    g_ws.impr[30][52] = 1u;
    g_ws.occ[30][52] = 2u;
    pdos_world_square(&g_ws, xo, yo, 52, 30, &q);
    CHECK(q.drawn && q.mark == 0u, "a foreign city of known size 0: its terrain only (O12:01D3..01EC)");
    g_ws.cities[28 + 8] = 1u;
    pdos_world_square(&g_ws, xo, yo, 52, 30, &q);
    CHECK(q.mark == 1u && q.colour == 3u, "known: marked in its owner's colour");
    g_ws.impr[30][53] = 1u;
    g_ws.vis[53 * 50 + 30] = 2u;
    pdos_world_square(&g_ws, xo, yo, 53, 30, &q);
    CHECK(q.drawn && q.mark == 0u, "a city bit without a city: no mark (the core's check, 1188:04A6)");
    g_ws.vis[60 * 50 + 20] = 2u;
    g_ws.occ[20][60] = 8u | 3u;                      /* civ 3's units */
    g_ws.units[3 * 0x600 + 3] = 0u;
    g_ws.units[3 * 0x600 + 1] = 60u;
    g_ws.units[3 * 0x600 + 2] = 20u;
    pdos_world_square(&g_ws, xo, yo, 60, 20, &q);
    CHECK(q.drawn && q.mark == 0u, "foreign units the human never saw (+9 visibleTo): not marked (O12:0228..0264)");
    g_ws.units[3 * 0x600 + 9] = 2u;
    pdos_world_square(&g_ws, xo, yo, 60, 20, &q);
    CHECK(q.mark == 2u && q.colour == 4u, "seen: 3 x 3 in [1946h + 2 civ] with its black shadow");
    g_ws.units[3 * 0x600 + 3] = 0xFFu;
    g_ws.before[3] = 2u;
    pdos_world_square(&g_ws, xo, yo, 60, 20, &q);
    CHECK(q.mark == 2u, "a stale occupancy (no unit found): unit -1's visibleTo, as R:1AEA:1458's -1 indexes");
    g_ws.before[3] = 0u;
    pdos_world_square(&g_ws, xo, yo, 60, 20, &q);
    CHECK(q.mark == 0u, "and not marked when that byte has no human bit");
    g_ws.occ[20][60] = 8u | 1u;
    pdos_world_square(&g_ws, xo, yo, 60, 20, &q);
    CHECK(q.mark == 2u && q.colour == 2u, "the human's own units: always marked");

    /* the places of Top 5's and the Score's icons */
    CHECK(pdos_world_top5_icon_x(4, 0) == 0x30 + 32 + 8 && pdos_world_top5_icon_x(4, 1) == 0x30 + 32 + 8 + 0x13 &&
              pdos_world_top5_icon_x(30, 4) == 0x124 && pdos_world_top5_icon_x(30, 5) == -1 &&
              pdos_world_top5_icon_x(-1, 0) == 0x38,
          "Top 5's icons: 30h + clamp(8 size, 0, A0h) + 8 + 13h j, none from 125h (O3:0BA5..0C1A)");
    CHECK(pdos_world_score_icon_y(50, 12) == 48 && pdos_world_score_icon_y(50, 10) == 46 &&
              pdos_world_score_icon_y(50, 8) == 45,
          "the Score's icon: the core's line (y - offset -2, 0, 1) - 2 - 2 (O20:0EF9, 0F80..0F84)");
}

/* the whole map drawn (pure) */
static void test_d7c_world_draw(void)
{
    PdosPort *dst = pdos_mach_port(pdos_mn(), 1);
    PdosPort *p2 = pdos_mach_port(pdos_ma(), 2);
    PdosSurf *s = dst != NULL ? dst->s : NULL;
    int16_t xo, yo;
    int x, y, n;
    CHECK(dst != NULL && p2 != NULL, "the machines' ports");
    if (dst == NULL || p2 == NULL) {
        return;
    }
    for (y = 111; y < 119; y++) {
        for (x = 160; x < 224; x++) {
            p2->s->px[(size_t)y * (size_t)p2->s->stride + (size_t)x] = (uint8_t)(100 + (x - 160) / 4 + 20 * (y >= 115));
        }
    }
    pdos_fill_rect(dst, 0, 0, 320, 200, 9u);
    pdos_world_layout(&g_ws, &xo, &yo);
    n = pdos_world_draw(&g_ws, p2, dst);
    CHECK(n == 7 && at_px(s, 0, 0) == 0u && at_px(s, 319, 199) == 0u,
          "O12:002D's fill (0, 0, 320, 200, 0), then the seen squares on the map (%d)", n);
    /* (5, 10) at (220, 44): terrain 3, (5 + 10) & 1 = 1 */
    CHECK(at_px(s, 220, 4 * (10 + yo)) == 123u && at_px(s, 223, 4 * (10 + yo) + 3) == 123u &&
              at_px(s, 224, 4 * (10 + yo)) == 0u,
          "the tile copied 4 x 4 from page 2 (172, 115)");
    /* (50, 30), the human's city: x 4 * 20 */
    CHECK(at_px(s, 80, 4 * (30 + yo)) == 2u && at_px(s, 83, 4 * (30 + yo) + 3) == 2u,
          "the city's 4 x 4 in its colour over the tile");
    /* (60, 20), the human's units: x 4 * 30 */
    CHECK(at_px(s, 120, 4 * (20 + yo)) == 2u && at_px(s, 122, 4 * (20 + yo) + 2) == 2u &&
              at_px(s, 123, 4 * (20 + yo) + 3) == 0u && at_px(s, 123, 4 * (20 + yo)) == 100u,
          "the units' 3 x 3 in their colour, its shadow at (+1, +1) in 0, the tile's column 3 beside");
}

/* OPT-GFX-PC98-05: the PC-98's OVL13 1000:0000 on a port of k 2 (PC-98 pixels) */
static void test_d7c_world_draw98(void)
{
    PdosSurf s;
    PdosPort p;
    int16_t xo, yo;
    int n, y0, y1, y2;
    pdos_surf_init(&s, 640, 400, 0);
    s.k = 2u;
    pdos_port_init(&p, &s, 1);
    memset(s.px, 9, (size_t)s.stride * (size_t)s.h);
    pdos_world_layout(&g_ws, &xo, &yo);
    g_ws.terrain[30][53] = 10;                       /* ocean under the stray city bit at (53, 30) */
    n = pdos_world_draw98(&g_ws, &p);
    y0 = 8 * (10 + yo);
    y1 = 8 * (30 + yo);
    y2 = 8 * (20 + yo);
    CHECK(p.k == 2u && n == 7 && at_px(&s, 0, 0) == 0u && at_px(&s, 639, 399) == 0u,
          "1000:002D: the fill (0, 0, 640, 400, 0), then the seen squares (%d)", n);
    /* (5, 10) at (440, 8 (10 + yo)): terrain 3 */
    CHECK(at_px(&s, 440, y0) == 8u && at_px(&s, 447, y0 + 7) == 8u && at_px(&s, 448, y0) == 0u &&
              at_px(&s, 440, y0 + 8) == 0u,
          "1000:01F8..0213: land flat 8 x 8 in 8 (no tile)");
    CHECK(at_px(&s, 184, y1) == 10u && at_px(&s, 191, y1 + 7) == 10u, "ocean (terrain 10) flat in 10");
    /* (50, 30), the human's city, at x 8 * 20 */
    CHECK(at_px(&s, 160, y1) == 0u && at_px(&s, 168, y1 + 8) == 0u && at_px(&s, 167, y1 + 7) == 2u &&
              at_px(&s, 161, y1 + 1) == 2u && at_px(&s, 162, y1 + 2) == 0u && at_px(&s, 166, y1 + 6) == 0u &&
              at_px(&s, 163, y1 + 3) == 2u && at_px(&s, 165, y1 + 5) == 2u,
          "1000:028E..02D4: the city's 8 x 8 in its colour, black frames (x, y)-(x + 8, y + 8) and "
          "(x + 2, y + 2)-(x + 6, y + 6) (port choice)");
    /* (60, 20), the human's units, at x 8 * 30 */
    CHECK(at_px(&s, 241, y2 + 1) == 2u && at_px(&s, 245, y2 + 5) == 2u && at_px(&s, 246, y2 + 6) == 0u &&
              at_px(&s, 246, y2 + 2) == 0u && at_px(&s, 240, y2) == 8u && at_px(&s, 247, y2 + 7) == 8u,
          "1000:033C..036F: the units' 5 x 5 at (+1, +1) over a black 5 x 5 at (+2, +2), the land around");
    g_ws.terrain[30][53] = 0;
    pdos_surf_free(&s);
}

/* a report opened with OpenBlankReportScreen(bg): its port's shadow */
static PdosSurf *open_blank(uint16_t probe, int bg)
{
    pin(probe, RA_SHOW);
    argw(0u, bg);
    pin(OBS_P_OpenBlankReportScreen, RA_BLANK);
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_BLANK_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_BLANK_DLG);
    ev_fill(WND, 0u);
    ev_bitmap(BMP, 512, 320);
    argp(0u, PORT);
    pin(OBS_P_GR_PortOpen, RA_BLANK_PORT);
    w16(PORT + 0x1Au, BMP);
    pout(OBS_P_GR_PortOpen, RA_BLANK_PORT);
    ev_fill(0u, BMP);
    return shadow_surf(PDOS_SK_BITMAP, BMP);
}

/* the World Map through the module: the state read from the emulated memory, drawn after the window's fill */
static void test_d7c_world_report(void)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    PdosSurf *p2 = &pdos_ma()->page[2];
    uint8_t *units = seg_of(VA_UNITS) + (VA_UNITS & 0xFFFFu);
    uint8_t *cities = seg_of(VA_CITY) + (VA_CITY & 0xFFFFu);
    uint8_t *scr = seg_of(SCR);
    const PdosReportDiag *d;
    int x, y;
    setup();
    pdos_report_set_query(&g_q7);
    world_empty(units, cities);
    set_state(1, 2, 0);
    w16(VA_REVEAL, 0u);
    w16(VA_CAPITAL + 2u, 70u);
    w32(VA_SCRBUF, SCR);
    w16(VA_TBM + 2u * 0x22u, 3u);                    /* colour 22h: terrain 3; colour 0: terrain 0 */
    units[0x600 + 3] = 0u;                           /* the human's unit at (60, 20) */
    units[0x600 + 1] = 60u;
    units[0x600 + 2] = 20u;
    seg_of(VA_VIS)[(VA_VIS & 0xFFFFu) + 5u * 50u + 10u] = 2u;
    seg_of(VA_VIS)[(VA_VIS & 0xFFFFu) + 60u * 50u + 20u] = 2u;
    scr[10 * 320 + 5] = 0x22u;
    scr[20 * 320 + 160 + 60] = 8u | 1u;              /* occupancy (220, 20): the human's units */
    for (y = 111; y < 119; y++) {
        for (x = 160; x < 224; x++) {
            p2->px[(size_t)y * (size_t)p2->stride + (size_t)x] = (uint8_t)(100 + (x - 160) / 4 + 20 * (y >= 115));
        }
    }
    (void)open_blank(OBS_P_ShowWorldMap, 0);
    d = pdos_report_diag();
    /* y offset 19h - (20 + 20) / 2 = 5; x offset 28h - 70 = -30: (5, 10) at (220, 60), (60, 20) at (120, 100) */
    CHECK(pdos_report_shown() && pdos_scene_is_ready(76u) && d->world_maps == 1u && d->world_squares == 2u &&
              logged("report_world", 2),
          "World Map (row 76, O12:0000): drawn whole after the window's fill (%u maps, %u squares)", d->world_maps,
          d->world_squares);
    CHECK(at_px(p0, 220, 60) == 123u && at_px(p0, 223, 63) == 123u && at_px(p0, 120, 100) == 2u &&
              at_px(p0, 123, 103) == 0u && at_px(p0, 0, 0) == 0u && at_px(p0, 200, 60) == 0u,
          "page 0: the seen squares' tiles, the units' mark, black elsewhere");
    ev_fill(0u, BMP);
    ev_copy();
    CHECK(at_px(p0, 220, 60) == 123u && d->dropped == 3u && d->copies == 0u,
          "the core's map drawing on the port and its copies to the window dropped (%u)", d->dropped);
    pin(OBS_P_DrawTile, 0x111005B0u);                /* a tile of DrawMapTile (the port's) */
    argw(0u, 0x77);
    argp(1u, PORT);
    pout(OBS_P_DrawTile, 0x111005B0u);
    CHECK(d->tile_unknown == 0u, "DrawMapTile's tiles: no DOS form wanted, not counted");
    close_report(OBS_P_ShowWorldMap);
    CHECK(!pdos_report_shown() && pdos_fx_exit_pending() == PDOS_EXIT_NONE && !pdos_scene_is_ready(76u),
          "the end: no fade (O12:0381..0399 copies the saved screen back)");
    w16(VA_HUMAN, 9u);
    (void)open_blank(OBS_P_ShowWorldMap, 0);
    CHECK(pdos_report_diag()->world_unread == 1u && pdos_report_diag()->world_maps == 1u,
          "an unreadable state (human 9): nothing drawn, counted");
    close_report(OBS_P_ShowWorldMap);
}

/* Wonders of the World: quiet with no wonder, the places with one */
static void test_d7c_wonders(void)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    PdosSurf *ps;
    int16_t a[6];
    int w;
    setup();
    pdos_report_set_query(&g_q7);
    for (w = 0; w < 22; w++) {
        w16(VA_WONDERS + 2u * (uint32_t)w, 0xFFFFu);
    }
    memset(p0->px, 77, (size_t)p0->stride * 200u);
    (void)open_blank(OBS_P_ShowWondersOfTheWorld, 3);
    CHECK(!pdos_report_shown() && pdos_report_active() && pdos_report_wnd() == WND && pdos_report_pointer_hidden() &&
              !pdos_scene_is_ready(73u) && !pdos_scene_wants_n() && at_px(p0, 0, 0) == 77u &&
              pdos_report_diag()->quiets == 1u && logged("report_quiet", 73),
          "no wonder built: quiet (O12:080D draws nothing), the A frame stays, the pointer hidden, its window the "
          "I-report one");
    CHECK(pdos_report_diag()->fills_window == 0u && pdos_report_diag()->dropped == 2u,
          "its window's and port's fills dropped");
    ev_copy();
    CHECK(at_px(p0, 0, 0) == 77u && pdos_report_diag()->copies == 0u, "its copy dropped");
    close_report(OBS_P_ShowWondersOfTheWorld);
    CHECK(!pdos_report_active() && pdos_report_wnd() == 0u && pdos_fx_exit_pending() == -1,
          "its end names no exit kind (no N scene shown)");

    setup();
    pdos_report_set_query(&g_q7);
    for (w = 0; w < 22; w++) {
        w16(VA_WONDERS + 2u * (uint32_t)w, 0xFFFFu);
    }
    w16(VA_WONDERS + 2u * 5u, 3u);
    ps = open_blank(OBS_P_ShowWondersOfTheWorld, 3);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(73u) && ps != NULL && count_v(ps, 3u, 0, 0, 320, 200) == 320 * 200,
          "a wonder built: the N frame in background 3 (O12:092A)");
    CHECK(place(RA_WO_TITLE, 160, 12, 15, 0, 0, "AB", port_shadow(), a) == 0, "the title drawn by the hook");
    CHECK(at_px(ps, 100, 12) == 15u && at_px(ps, 100, 13) == 15u && at_px(ps, 99, 12) == 3u &&
              at_px(ps, 100, 15) == 0u,
          "R:0182:0086 at (64h, 0Ch), not centred, its shadow below in 0 (O12:0946..0956)");
    CHECK(place(RA_WO_FRAME, 8, 30, 0x12F, 0x13, 0x12, "", port_shadow(), a) == 1 &&
              words(a, 8, 32, 0x130, 0x10, 12),
          "the frame R:1D05:0A05(8, y, 12Fh, 0Fh, [1946h + 2 owner]) (O12:0891..08A9)");
    CHECK(place(RA_WO_ICON, 0x10, 33, 0x1D, 0, 0, "", port_shadow(), a) == 1 && words(a, 0x10, 35, 0x1D, 0, 0),
          "the icon at y + 3 (O12:08B1..08C8; the core's y + 1)");
    close_report(OBS_P_ShowWondersOfTheWorld);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE, "the end: no fade (O12:09D4)");
}

/* Top 5 Cities: the title, the row names in the owner's colour, the citizens, icons and frames */
static void test_d7c_top5(void)
{
    PdosSurf *ps;
    PdosSurf *p2 = &pdos_ma()->page[2];
    PdosProvDos pd;
    int16_t a[6];
    uint8_t txt[8];
    PdosPort port;
    int y, w;
    setup();
    pdos_report_set_query(&g_q7);
    for (y = 0; y < 14; y++) {
        memset(p2->px + (size_t)y * (size_t)p2->stride + 12u, 6, 12u);   /* the happy tile: colour 6 */
    }
    pdos_prov_reset();
    memset(&pd, 0, sizeof pd);
    pd.how = PDOS_PROV_PAGE2;
    pd.x = 12;
    pd.w = 12;
    pd.h = 14;
    pdos_prov_note(H_HAPPY, &pd);
    w16(VA_CITY + 0x1Cu * 3u + 7u, 4u);              /* city 3: size 4, civ 2's */
    seg_of(VA_CITY)[((VA_CITY + 0x1Cu * 3u + 0xBu) & 0xFFFFu)] = 2u;
    ps = open_blank(OBS_P_ShowTopFiveCities, 0);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(74u) && ps != NULL && count_v(ps, 3u, 0, 0, 320, 200) == 320 * 200,
          "Top 5 Cities (row 74, O3:09AC): DOS background 3 where the core passes 0 (O3:0A98)");
    CHECK(place(RA_T5_TITLE, 160, 12, 15, 0, 0, "AB", port_shadow(), a) == 0 && at_px(ps, 80, 12) == 15u &&
              at_px(ps, 79, 12) == 3u,
          "the title at (50h, 0Ch), not centred (O3:0AB4..0AC4)");
    argp(0u, STR_TEXT);
    argw(2u, 160);
    argw(3u, 35);
    pin(OBS_P_DrawCenteredScreenText, RA_T5_NAME);
    CHECK(place(RA_T5_NAME, 160, 35, 15, 0, 0, "AB", port_shadow(), a) == 0 && at_px(ps, 160, 35) == 3u,
          "a row's name waits for its city");
    pout(OBS_P_DrawCenteredScreenText, RA_T5_NAME);
    argw(0u, 3);
    argw(1u, -1);
    pin(OBS_P_ProcessCity, RA_T5_PROC);
    pdos_port_init(&port, &pdos_mn()->page[1], 1);
    port.font = 1;
    (void)pdos_fold((const uint8_t *)"AB", 2u, txt, sizeof txt);
    w = pdos_text_width(&port, txt);
    CHECK(pdos_scene_is_ready(97u) && at_px(ps, 160 - w / 2, 35) == 12u && pdos_report_diag()->names == 1u,
          "at its ProcessCity (row 97 held): centred at (A0h, y + 3) in [1946h + 2 owner] (O3:0B72..0B8E)");
    pout(OBS_P_ProcessCity, RA_T5_PROC);
    argw(0u, (int)H_HAPPY);
    argp(1u, PORT);
    argw(3u, 0x18);
    argw(4u, 67);
    pin(OBS_P_DrawTile, RA_PP_HAPPY);
    CHECK(at_px(ps, 0x30, 32 + 10) == 6u && at_px(ps, 0x30 + 11, 32 + 10 + 13) == 6u && at_px(ps, 0x30 - 1, 42) == 3u,
          "the first citizen at (30h, y + 0Ah) (O3:0BA5..0BC0: R:0D12:6ED4(city, 30h, y + 0Ah, ..., A0h))");
    pout(OBS_P_DrawTile, RA_PP_HAPPY);
    CHECK(place(RA_T5_ICON, 0x119, 44, 0x1D, 0, 0, "", port_shadow(), a) == 1 && words(a, 0x58, 44, 0x1D, 0, 0) &&
              place(RA_T5_ICON, 0x101, 44, 0x1E, 0, 0, "", port_shadow(), a) == 1 && words(a, 0x6B, 44, 0x1E, 0, 0),
          "the wonder icons left to right from 30h + 8 size + 8, 13h apart (the core's from 119h, 18h apart)");
    w16(VA_CITY + 0x1Cu * 3u + 7u, 30u);
    CHECK(place(RA_T5_ICON, 0x119 - 4 * 0x18, 44, 0x1D, 0, 0, "", port_shadow(), a) == 1 && a[0] == 0x124 &&
              place(RA_T5_ICON, 0x119 - 5 * 0x18, 44, 0x1D, 0, 0, "", port_shadow(), a) == 0,
          "size 30: from D8h; the sixth at 137h is not drawn (O3:0BFA..0BFF)");
    CHECK(place(RA_T5_FRAME, 8, 31, 0x12F, 0x1E, 0x12, "", port_shadow(), a) == 1 &&
              words(a, 8, 32, 0x130, 0x1A, 12),
          "the frame R:1D05:0A05(8, y, 12Fh, 19h, [1946h + 2 owner]) (O3:0C27..0C4B)");
    close_report(OBS_P_ShowTopFiveCities);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE && !pdos_scene_is_ready(97u), "the end: no fade (O3:0C68)");
    pdos_prov_note(H_HAPPY, NULL);
}

/* the Score's, Demographics' and the historian's places; the historian's mini palace */
static void test_d7c_score_demo_historian(void)
{
    PdosSurf *ps;
    PdosSurf *p2 = &pdos_ma()->page[2];
    PdosProvDos pd;
    int16_t a[6];
    uint8_t txt[8];
    PdosPort port;
    int y;
    setup();
    pdos_report_set_query(&g_q7);
    ps = open_report(OBS_P_ShowCivilizationScore, 3);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(75u) && ps != NULL && count_v(ps, 3u, 0, 0, 320, 200) == 320 * 200,
          "Civilization Score (row 75, O20:0CA9): background 3");
    w16(VA_SPACING, 12u);
    CHECK(place(RA_SCO_ACH, 16, 60, 15, 0, 0, "", port_shadow(), a) == 1 && words(a, 16, 58, 15, 0, 0) &&
              place(RA_SCO_ICON, 16, 76, 0x1D, 0, 0, "", port_shadow(), a) == 1 && words(a, 16, 74, 0x1D, 0, 0) &&
              place(RA_SCO_NAME, 40, 78, 14, 0, 0, "", port_shadow(), a) == 1 && words(a, 36, 76, 11, 0, 0) &&
              place(RA_SCO_TOTAL, 16, 100, 15, 0, 0, "", port_shadow(), a) == 1 && words(a, 16, 96, 15, 0, 0),
          "the achievements line 2 higher, a wonder's icon and name on DOS's line (x + 14h, colour 11), the total "
          "4 higher (O20:0EF9, 0F80..0FAC, 1053)");
    argw(0u, 3);
    argw(1u, -1);
    pin(OBS_P_ProcessCity, RA_SCO_PROC);
    CHECK(pdos_scene_is_ready(97u), "its ProcessCity holds row 97");
    pout(OBS_P_ProcessCity, RA_SCO_PROC);
    close_report(OBS_P_ShowCivilizationScore);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_1B44, "the end: R:0238:1B44 (O20:13EB)");

    setup();
    pdos_report_set_query(&g_q7);
    ps = open_blank(OBS_P_ShowDemographicsReport, 0);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(77u) && ps != NULL && count_v(ps, 1u, 0, 0, 320, 200) == 320 * 200,
          "Demographics (row 77, O12:0D6D): DOS background 1 where the core passes 0 (O12:0D80)");
    pdos_port_init(&port, &pdos_mn()->page[1], 1);
    port.font = 1;
    (void)pdos_fold((const uint8_t *)"ABC", 3u, txt, sizeof txt);
    CHECK(place(RA_DE_BEST, 200, 36, 0x12, 0, 0, "ABC", port_shadow(), a) == 1 &&
              words(a, 0x13E - pdos_text_width(&port, txt), 36, 12, 0, 0),
          "the best civilization ending at 13Eh by the DOS width, in [1946h + 2 civ] (O12:1B24..1B4A)");
    close_report(OBS_P_ShowDemographicsReport);

    setup();
    pdos_report_set_query(&g_q7);
    for (y = 0; y < 15; y++) {
        memset(p2->px + (size_t)(20 + y) * (size_t)p2->stride, 7, 7u);   /* the slot's tile: colour 7 */
    }
    pdos_prov_reset();
    memset(&pd, 0, sizeof pd);
    pd.how = PDOS_PROV_PAGE2;
    pd.y = 20;
    pd.w = 7;
    pd.h = 15;
    pdos_prov_note(H_PAL, &pd);
    ps = open_blank(OBS_P_ShowHistorianReport, 3);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(123u) && ps != NULL && count_v(ps, 3u, 0, 0, 320, 200) == 320 * 200,
          "the historian (row 123, O12:09E2): background 3");
    /* the first row, lineY 20h: DrawMiniPalace(civ, size, 160h, (20h - 4) * 16 / 10 = 44) */
    argw(0u, 2);
    argw(1u, 4);
    argw(2u, 0x160);
    argw(3u, 44);
    pin(OBS_P_DrawMiniPalace, RA_HI_PALACE);
    ev_fill(0u, BMP);
    argw(0u, (int)H_PAL);
    argp(1u, PORT);
    argw(3u, 0x160 + 3 * 14);
    argw(4u, 40);
    pin(OBS_P_DrawTile, RA_HI_TILE);
    pout(OBS_P_DrawMiniPalace, RA_HI_PALACE);
    CHECK(count_v(ps, 7u, 0x80 + 21, 32 - 14, 0x80 + 28, 32 + 1) == 7 * 15 && at_px(ps, 0x80 + 20, 20) == 3u &&
              at_px(ps, 0x80 - 5, 32) == 2u && at_px(ps, 0x80 + 0x44, 32) == 2u && at_px(ps, 0x80 - 6, 32) == 3u &&
              pdos_report_diag()->palaces == 1u && pdos_report_diag()->tile_unknown == 0u,
          "R:0238:14A3(civ, size, 80h, y - 0Dh): slot 3 at (80h + 21, y - 14) over its ground line (7Bh..C4h, y) in 2 "
          "(O12:0CAD..0CCD; R:0238:14B1..16CD)");
    CHECK(count_v(ps, 3u, 0x80 + 21, 32 + 1, 320, 200) == (320 - 0x80 - 21) * (200 - 33) &&
              pdos_report_diag()->dropped == 1u,
          "the core's ground line and its own drawing dropped");
    CHECK(place(RA_HI_FRAME, 8, 30, 0x12F, 0x11, 0x13, "", port_shadow(), a) == 1 && words(a, 8, 32, 0x130, 0x10, 4),
          "the frame R:1D05:0A05(8, y, 12Fh, 0Fh, [1946h + 2 civ]) (O12:0CD5..0CE8)");
    argw(0u, 3);
    argw(1u, -1);
    pin(OBS_P_ProcessCity, 0x11880F0Du);
    CHECK(pdos_scene_is_ready(97u), "its ProcessCity holds row 97");
    pout(OBS_P_ProcessCity, 0x11880F0Du);
    close_report(OBS_P_ShowHistorianReport);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE, "the end: no fade (O12:0D5D)");
    CHECK(strstr(pdos_report_diag_line(), " quiets 0 world_maps 0 world_squares 0 world_unread 0 palaces 1 names 0") !=
              NULL,
          "the diag line's D7c counters");
    pdos_prov_note(H_PAL, NULL);
}
/* ---- end of extension D7c ---- */

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_font();
    CHECK(pdos_font_parse(g_font, sizeof g_font, &g_set) == PDOS_D_OK, "the synthetic font parses");
    pdos_glyph_fonts(&g_set);
    test_fade();
    test_govt();
    test_portraits();
    test_t1();
    test_frame();
    test_outside();
    test_d7b_science();                 /* extension D7b */
    test_ega();                         /* OPT-GFX-EGA-05 */
    test_d7b_military_trade();
    test_d7b_intelligence();
    test_d7b_attitude();
    test_d7c_world_rule();              /* extension D7c */
    test_d7c_world_draw();
    test_d7c_world_draw98();            /* OPT-GFX-PC98-05 */
    test_d7c_world_report();
    test_d7c_wonders();
    test_d7c_top5();
    test_d7c_score_demo_historian();
    pdos_report_set_log(NULL, NULL);
    pdos_report_set_query(NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    pdos_prov_rules_clear();
    pdos_glyph_fonts(NULL);
    return pdos_check_finish("test_pdos_report");
}
