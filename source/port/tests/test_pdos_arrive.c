/*
 * test_pdos_arrive.c - the DOS spaceship arrival of extension D7l2 (present/dos/pdos_scn_arrive.c and its run glue in
 * pdos_scn_space.c; docs/verify/BRIEF-d7.md decision 7 and the orchestrator's D7l2 ruling; docs/dos/SCENES-PLAY.md
 * 7.16; DOS-PROFILE.md row 130):
 *   - the listing's drawing, pure: the text (the section, the five tokens, the length, O2:0ECA's cleared first byte),
 *     the set-up (page 0 in ECh, PLANET1 with its palette on page 1 and its two moves), the pan steps (the band, the
 *     chunk at (160, 184) and (160, 183), PLANET2's cuts at (135, 51) in turn, page 0's bands, the ship's dot), the
 *     rest and its chunks (O2:137E..142D, the last one not drawn), SPACEST shown (O2:1233..128F), the end's fill, the
 *     six slots;
 *   - an arrival from a synthetic stream through the scene and shadow engines and the module: the human's ship (the
 *     set-up at GR_DialogOpen's return: rows 130 and 25 ready, the N frame, the pointer hidden; the pan over the
 *     core's 153 steps (TC), each step's columns spread over its 200 ms and never past them; the rest at the first
 *     loop's end; the fade to black, SPACEST and the six slots (TX); the rest's chunks and the dot at the core's
 *     captions (TC), DOS's key wait after the last; the end: the slots stopped, page 0 black, the rows back, the exit
 *     kind 1B44; the core's drawing on the arrival's window absorbed, nothing unexplained, the replay's sites not
 *     drawn there; no generator call), another civilization's (the *SPACE2 text, the sad palace with its fade at
 *     OpenPalaceView(1), row 104 ready, the palace window claimed, no slots), an arrival whose dialog does not open,
 *     a missing picture.
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h), the emulated memory is a table of the
 * test's own and every query is injected (PdosShadowQ, PdosSpaceQ, PdosPalaceQ): no emulation runs.  The pictures,
 * the texts and the font are synthetic and hand-written; no DOS byte is held.
 * Usage: test_pdos_arrive <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_prov.h"
#include "../present/dos/pdos_rand.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_replay.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_arrive.h"
#include "../present/dos/pdos_scn_palace.h"
#include "../present/dos/pdos_scn_space.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_tl.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the core's globals the module reads (pdos_scn_space.c, pdos_scn_palace.c; core/gen/civ_layout.h) */
#define VA_SHIP_FLAGS 0x12D000B6u               /* g_spaceshipFlags */
#define VA_HUMAN 0x12D84300u                    /* g_humanPlayer */
#define VA_SUBST 0x13C80000u                    /* g_textSubstParams[5][32] */
#define VA_LEVEL 0x135000DCu                    /* g_palaceSectionLevel[12] */
#define VA_VARIANT 0x135000C4u                  /* g_palaceSectionVariant[12] */

/* the call sites (return addresses) of ShowSpaceshipArrival 11D8:0000's calls (core/seg060_11D8.c) */
#define RA_ANY 0x10301234u                      /* the arrival's caller */
#define RA_ARR_DLG 0x11D80097u                  /* GR_DialogOpen 11D8:0092 */
#define RA_ARR_PICCOPY 0x11D802F4u              /* CopyPortToWindow of the picture, 11D8:02EF */
#define RA_ARR_CAPTION 0x11D804B5u              /* a caption's CopyPortToWindow, 11D8:04B0 */
#define RA_ARR_STEP 0x11D8051Cu                 /* the step's CopyPortToWindow, 11D8:0517 */
#define RA_ARR_PANEND 0x11D8054Bu               /* SetGameCursor 11D8:0546 */
#define RA_ARR_SOUND 0x11D805ADu                /* PlaySoundEffect(1, 1) 11D8:05A8 */
#define RA_ARR_LANDCOPY 0x11D8067Du             /* CopyPortToWindow of the landing picture, 11D8:0678 */
#define RA_ARR_DLGCLOSE 0x11D806B1u             /* GR_DialogClose 11D8:06AC (another civilization's ship) */
#define RA_ARR_PALACE 0x11D806BBu               /* OpenPalaceView(1) 11D8:06B6 */
#define RA_ARR_POLL 0x11D807E0u                 /* PollMouseClick 11D8:07DB */
#define RA_ARR_WAIT 0x11D80821u                 /* WaitForKeyOrClick 11D8:081C */
#define RA_ARR_ENDCLOSE 0x11D80862u             /* GR_DialogClose 11D8:085D (the human's ship) */
#define RA_PALACE_DLG 0x115809B9u               /* OpenPalaceView's GR_DialogOpen 1158:09B4 */
#define RA_PALACE_CLOSE 0x115809D1u             /* ClosePalaceView's GR_DialogClose (a site of the test's) */
#define RA_OTHER 0x11D80999u                    /* another call site */
#define RA_ARR_PIC1 0x11D800FBu                 /* LoadPictureToPortBitmap(0x15B3) 11D8:00F6 */
#define RA_ARR_CAPPORT 0x11D80363u              /* GR_PortOpen(the caption port) 11D8:035E */

#define ARGS 0x30000100u                        /* the test's own far pointer */
#define AWND 0x0248u                            /* the arrival's window (dialog 148) */
#define PWND 0x0249u                            /* the palace window */
#define CBMP 0x0B40u                            /* a port bitmap of the core's (never shadowed) */
#define ABMP 0x0B41u                            /* the arrival's picture port's bitmap */
#define CAPBMP 0x0B42u                          /* the arrival's caption port's bitmap */
#define XBMP 0x0B43u                            /* a bitmap made elsewhere during the arrival */

#define W 320
#define H 200
#define BG 0xECu
#define STEP_US 200000u                         /* 12 ticks */
#define POLL_US 83333u                          /* 5 ticks */

/* ---- the emulated memory ------------------------------------------------------------------------------- */
#define NSEG 5
static const uint16_t g_sel[NSEG] = {0x12D0u, 0x12D8u, 0x13C8u, 0x1350u, 0x3000u};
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

/* ---- the synthetic pictures, texts and tables ------------------------------------------------------------ */
static uint8_t g_p1_px[W * H], g_p2_px[W * H], g_st_px[W * H], g_sad_px[W * H], g_spr_px[W * H];
static PdosPic g_p1, g_p2, g_st, g_sad, g_spr;
static int g_no_pic;
static char g_asked[16];

static uint8_t p1v(int x, int y)
{
    return (uint8_t)(16 + (x * 7 + y * 3) % 200);
}

static uint8_t p2v(int x, int y)
{
    return (uint8_t)(((x + y) % 5 == 0) ? 0 : 100 + (x + 2 * y) % 100);
}

static uint8_t stv(int x, int y)
{
    return (uint8_t)(50 + (x * 5 + y * 11) % 150);
}

static uint8_t sadv(int x, int y)
{
    return (uint8_t)(30 + (x + y * 13) % 180);
}

static uint8_t sprv(int x, int y)
{
    return (uint8_t)((x * 3 + y * 5) & 0xFF);       /* SPRITES.PIC's stand-in (OPT-GFX-EGA-06) */
}

static void pic_init(PdosPic *p, uint8_t *px, uint8_t (*v)(int, int), int pal)
{
    int x, y, k;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            px[y * W + x] = v(x, y);
        }
    }
    memset(p, 0, sizeof *p);
    p->w = W;
    p->h = H;
    p->px = px;
    p->has_m0 = 1u;
    p->m0_first = 0u;
    p->m0_last = 255u;
    for (k = 0; k < 768; k++) {
        p->m0[k] = (uint8_t)((k * pal + 1) % 61);
    }
}

static void build_pics(void)
{
    pic_init(&g_p1, g_p1_px, p1v, 3);
    pic_init(&g_p2, g_p2_px, p2v, 5);
    pic_init(&g_st, g_st_px, stv, 7);
    pic_init(&g_sad, g_sad_px, sadv, 11);
    pic_init(&g_spr, g_spr_px, sprv, 13);
}

/* the sections: chunk 0 (never drawn: O2:0ECA), 14 more for the pan's columns 22..308, four for the rest and a last
 * one without '^' (not drawn: O2:13B1); "$US" is the core's token string 0 */
static const char *const PAN_H[15] = {"XX", "$US", "AB", "BA", "AC", "CA", "AD", "DA", "BC", "CB", "BD", "DB", "CD",
                                      "DC", "AA"};
static const char *const REST_H[4] = {"BB", "CC", "DD", "AB"};
static char g_txt_h[160];
static char g_txt_o[160];

static void build_texts(void)
{
    int i;
    g_txt_h[0] = '\0';
    for (i = 0; i < 15; i++) {
        strcat(g_txt_h, PAN_H[i]);
        strcat(g_txt_h, "^");
    }
    for (i = 0; i < 4; i++) {
        strcat(g_txt_h, REST_H[i]);
        strcat(g_txt_h, "^");
    }
    strcat(g_txt_h, "BA ");
    /* another civilization's: a single rest chunk */
    g_txt_o[0] = '\0';
    for (i = 0; i < 15; i++) {
        strcat(g_txt_o, "DD^");
    }
    strcat(g_txt_o, "CC^AB ");
}

static const PdosPic *q_pic(int file)
{
    if (g_no_pic) {
        return NULL;
    }
    switch (file) {
    case PDOS_F_PLANET1_PIC:
        return &g_p1;
    case PDOS_F_PLANET2_PIC:
        return &g_p2;
    case PDOS_F_SPACEST_PIC:
        return &g_st;
    case PDOS_F_SAD_PIC:
        return &g_sad;
    case PDOS_F_SPRITES_PIC:
        return &g_spr;
    default:
        return NULL;
    }
}

static uint16_t q_u16(int table, uint32_t i)
{
    (void)table;
    (void)i;
    return 0u;
}

static uint8_t q_u8(int table, uint32_t i)
{
    (void)table;
    (void)i;
    return 0u;
}

static const uint8_t *q_str(int table, uint32_t i, uint32_t *len)
{
    (void)i;
    if (table == PDOS_T_SPACE_SECTION) {
        *len = 6u;
        return (const uint8_t *)"*SPACE";
    }
    if (table == PDOS_T_SPACE2_SECTION) {
        *len = 7u;
        return (const uint8_t *)"*SPACE2";
    }
    return NULL;
}

static int q_text(int file, const char *name, const uint8_t **t, uint32_t *len)
{
    (void)snprintf(g_asked, sizeof g_asked, "%s", name);
    if (file == PDOS_F_KING_TXT && strcmp(name, "*SPACE") == 0) {
        *t = (const uint8_t *)g_txt_h;
        *len = (uint32_t)strlen(g_txt_h);
        return 20;
    }
    if (file == PDOS_F_KING_TXT && strcmp(name, "*SPACE2") == 0) {
        *t = (const uint8_t *)g_txt_o;
        *len = (uint32_t)strlen(g_txt_o);
        return 17;
    }
    *t = NULL;
    *len = 0u;
    return -1;
}

static uint16_t q_ret_ax(void)
{
    return 0u;
}

static const PdosSpaceQ g_xq = {m_read, q_pic, q_u16, q_u8, q_str, q_text};
static const PdosPalaceQ g_pq = {m_read, q_ret_ax, q_pic, q_u16, q_u8, q_str};

/* ---- the shadow engine's queries ------------------------------------------------------------------------ */
static int q_dc(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    (void)hdc;
    (void)kind;
    (void)key;
    return 0;
}

static int q_wnd(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (hwnd != AWND && hwnd != PWND) {
        return 0;
    }
    *w = 512;
    *h = 320;
    return 1;
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, m_read, NULL};

/* ---- the synthetic font: seven fonts, 'A'..'D' each a solid 8 x 3 block ---------------------------------- */
static uint8_t g_font[24 + 4 * 8];
static PdosFontSet g_set;

static void build_font(void)
{
    int g, r, n;
    memset(g_font, 0, sizeof g_font);
    g_font[0] = 7u;
    for (n = 1; n <= 7; n++) {
        g_font[2 * n] = 24u;
    }
    g_font[16] = 'A';
    g_font[17] = 'D';
    g_font[18] = 2u;
    g_font[19] = 8u;
    g_font[20] = 3u;
    g_font[21] = 0u;
    g_font[22] = 1u;
    for (r = 0; r < 3; r++) {
        for (g = 0; g < 4; g++) {
            g_font[24 + r * 8 + g * 2] = 0xFFu;
        }
    }
}

/* ---- the step log ------------------------------------------------------------------------------------- */
#define LOG_MAX 160
static struct {
    char op[24];
    char dos[16];
    int32_t arg;
} g_log[LOG_MAX];
static int g_nlog;

static void log_fn(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (g_nlog < LOG_MAX) {
        (void)snprintf(g_log[g_nlog].op, sizeof g_log[g_nlog].op, "%s", s->op);
        (void)snprintf(g_log[g_nlog].dos, sizeof g_log[g_nlog].dos, "%s", s->dos != NULL ? s->dos : "");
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

static int count_logged(const char *op)
{
    int i, n = 0;
    for (i = 0; i < g_nlog && i < LOG_MAX; i++) {
        n += strcmp(g_log[i].op, op) == 0;
    }
    return n;
}

/* ---- events and probes: pdos_profile.c's order ---------------------------------------------------------- */
static uint64_t g_t;

static void ev(ObsEvent *e)
{
    pdos_scene_on_event(e);
    pdos_space_on_event(e);
    pdos_shadow_on_event(e);
}

static void pin_at(uint16_t id, uint32_t ra, uint64_t t)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t = t);
    p.arg_base = ARGS;
    pdos_scene_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_space_on_probe(&p);
}

static void pout_at(uint16_t id, uint32_t ra, uint64_t t)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t = t);
    p.arg_base = ARGS;
    pdos_shadow_on_probe(&p);
    pdos_space_on_probe(&p);
    pdos_scene_on_probe(&p);
}

static void ev_dlg(uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e = pdos_mkevent(OBS_WND_CREATE, hwnd, g_t += 10u);
    ev(&e);
    e = pdos_mkevent(OBS_DLG_CREATE, hwnd, g_t += 10u);
    e.u.create.tmpl = tmpl;
    ev(&e);
}

static void ev_destroy(uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(OBS_WND_DESTROY, hwnd, g_t += 10u);
    ev(&e);
}

/* a FILLRECT of the whole window */
static void ev_fill(uint16_t hwnd)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, g_t += 10u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_FILLRECT;
    d.screen = 1u;
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* a SRCCOPY BITBLT from a bitmap of the core's to the window */
static void ev_blt(uint16_t hwnd, uint16_t src_bmp)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, g_t += 10u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.screen = 1u;
    d.src_hbmp = src_bmp;
    d.rop = 0x00CC0020u;
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* a bitmap made (OBS_BMP_CREATE) or deleted */
static void ev_bmp(uint16_t hbmp, uint16_t op)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0u, g_t += 10u);
    e.u.bmp.hbmp = hbmp;
    e.u.bmp.op = op;
    e.u.bmp.w = 640;
    e.u.bmp.h = 400;
    ev(&e);
}

/* ---- pixels ------------------------------------------------------------------------------------------------ */
static uint8_t at_px(const PdosSurf *s, int x, int y)
{
    return s->px[(size_t)y * (size_t)s->stride + (size_t)x];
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

/* the ship's dot after pan step k (O2:104E..106F): -1 when step k draws none on the screen */
static int dot_x(int k)
{
    int d = PDOS_ARRIVE_DOT_X0, j, x = -1;
    for (j = 0; j <= k; j++) {
        if (j & 1) {
            d++;
            x = d - j;
        } else {
            x = -1;
        }
        d++;
    }
    return x;
}

/* step s's columns at dt after its copy (TC): floor(320 s / 153) + min(n, floor(dt n / 200 ms) + 1) */
static int cols_at(int s, uint64_t dt)
{
    int from = 320 * s / 153, to = 320 * (s + 1) / 153, n = to - from;
    int j = dt >= STEP_US ? n : (int)(dt * (uint64_t)n / STEP_US) + 1;
    return from + (j < n ? j : n);
}

static void setup(void)
{
    int i;
    memset(g_mem, 0, sizeof g_mem);
    g_no_pic = 0;
    g_nlog = 0;
    g_asked[0] = '\0';
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_prov_rules_clear();
    pdos_replay_set_place(NULL, NULL);
    pdos_palace_set_query(&g_pq);
    pdos_space_set_query(&g_xq);
    pdos_space_reset();
    pdos_space_set_log(log_fn, NULL);
    pdos_fx_reset();
    pdos_fx_set_log(log_fn, NULL);
    for (i = 0; i < PDOS_PALACE_SECTIONS; i++) {
        w16(VA_LEVEL + 2u * (uint32_t)i, 0xFFFFu);  /* nothing built: the sad palace is SAD.PIC alone */
        w16(VA_VARIANT + 2u * (uint32_t)i, 0u);
    }
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
        pdos_mn()->dac.v[i][0] = 1u;
    }
    memset(pdos_mn()->page[0].px, 3, (size_t)pdos_mn()->page[0].stride * (size_t)pdos_mn()->page[0].h);
    g_t = 1000000u;
}

/* ---- the listing's drawing (pure) ------------------------------------------------------------------------ */
static void test_text(void)
{
    PdosArrive a;
    const char *vals[PDOS_TOKENS] = {"CD", "B", NULL, NULL, NULL};
    const char *sec = "XX^$US^AB$THEM ";
    memset(&a, 0x55, sizeof a);
    pdos_arrive_text(&a, (const uint8_t *)sec, (uint32_t)strlen(sec), vals);
    CHECK(a.len == 10 && a.text[0] == 0u && memcmp(a.text + 1, "X^CD^ABB ", 10) == 0 && a.pos == -1,
          "the text: the section with $US and $THEM replaced (R:1F4D:0471), its length 10 taken (O2:0EAE), then its "
          "first byte cleared (O2:0ECA)");
    CHECK(a.text[11] == 0u && a.text[sizeof a.text - 1] == 0u, "zero beyond the text (the replacements' tail too)");
    pdos_arrive_text(&a, NULL, 0u, vals);
    CHECK(a.len == 0 && a.text[0] == 0u, "no section: an empty text");
    CHECK(pdos_arrive_slots[0].slot == 1u && pdos_arrive_slots[0].rate == 15u && pdos_arrive_slots[0].lo == 0x10u &&
              pdos_arrive_slots[0].hi == 0x1Fu && pdos_arrive_slots[1].rate == 100u &&
              pdos_arrive_slots[1].lo == 0x20u && pdos_arrive_slots[1].hi == 0x22u &&
              pdos_arrive_slots[2].rate == 42u && pdos_arrive_slots[3].rate == 300u &&
              pdos_arrive_slots[3].lo == 0x29u && pdos_arrive_slots[4].rate == 60u &&
              pdos_arrive_slots[5].slot == 6u && pdos_arrive_slots[5].rate == 37u &&
              pdos_arrive_slots[5].lo == 0x36u && pdos_arrive_slots[5].hi == 0x3Fu,
          "the six slots of O2:12A1..1329 (1: 15 10h..1Fh, 2: 100 20h..22h, 3: 42 23h..28h, 4: 300 29h..2Fh, "
          "5: 60 30h..35h, 6: 37 36h..3Fh)");
}

static void test_pan(void)
{
    PdosMach *m;
    PdosSurf *p0, *p1;
    PdosArrive a;
    const char *vals[PDOS_TOKENS] = {"CD", NULL, NULL, NULL, NULL};
    int x, y, k, bad, i;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    p1 = &m->page[1];
    memset(p1->px, 4, (size_t)p1->stride * (size_t)p1->h);
    CHECK(pdos_arrive_begin(&a, m, &g_p1, &g_p2) == 1 && a.k == 0 && a.shape == -1 && a.dot == -10,
          "the set-up (O2:0BD7..0EAA): its locals");
    CHECK(count_v(p0, BG, 0, 0, W, H) == W * H, "page 0 filled in ECh (O2:0C72..0D4F)");
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            bad += at_px(p1, x, y) != (y < 176 ? p1v(x, y + 24) : p1v(x, y - 176 + 56));
        }
    }
    CHECK(bad == 0, "page 1: PLANET1, then (0, 24, 320, 176) to (0, 0) and (0, 32, 320, 24) to (0, 176) in turn "
                    "(O2:0C9B..0CE1)");
    CHECK(m->dac.v[200][1] == g_p1.m0[601] && m->dac.v[3][0] == g_p1.m0[9], "PLANET1's palette in the DAC");
    pdos_arrive_text(&a, (const uint8_t *)g_txt_h, (uint32_t)strlen(g_txt_h), vals);
    CHECK(pdos_arrive_step(&a, m) == 1 && a.k == 1 && a.shape == 0 && a.start == 0 && a.chunks == 0u,
          "step 0: the first chunk (empty: O2:0ECA) taken, PLANET2's cut 0");
    bad = 0;
    for (y = 0; y < 49; y++) {
        for (x = 0; x < 49; x++) {
            uint8_t v = p2v(1 + x, 1 + y);
            bad += at_px(p1, 135 + x, 51 + y) != (v != 0u ? v : p1v(135 + x, 51 + y + 24));
        }
    }
    CHECK(bad == 0, "PLANET2's cut 0 (1, 1, 49, 49) at (135, 51) on page 1, colour 0 transparent (O2:0F37..0F4D)");
    CHECK(count_v(p1, BG, 0, 176, W, H) == W * 24 && count_v(p0, BG, 0, 0, W, H) == W * H,
          "step 0: the band (0, 176, 320, 24) in ECh, page 0's bands in ECh");
    for (k = 1; k <= 22; k++) {
        (void)pdos_arrive_step(&a, m);
    }
    CHECK(a.k == 23 && a.shape == 22 && a.chunks == 1u && at_px(p1, 152, 183) == 0x3Cu &&
              at_px(p1, 167, 185) == 0x3Cu && at_px(p1, 160, 186) == 0x38u && at_px(p1, 151, 184) != 0x3Cu &&
              at_px(p1, 168, 184) != 0x3Cu,
          "step 22: the next chunk (\"$US\" as \"CD\") centred at (160, 184) in 38h and (160, 183) in 3Ch on page 1");
    CHECK(at_px(p0, 160, 39) == 0x3Cu && at_px(p0, 160, 42) == 0x38u,
          "the band (0, 176, 320, 24) of page 1 at (0, 32) on page 0 (O2:0FC4..0FE7)");
    bad = 0;
    for (y = 0; y < 132; y++) {
        for (x = 0; x < 22; x++) {
            bad += at_px(p0, 320 - 22 + x, 56 + y) != at_px(p1, x, 44 + y);
        }
        bad += at_px(p0, 320 - 23, 56 + y) != BG;
    }
    CHECK(bad == 0, "step 22: page 1 (0, 44, 22, 132) at (298, 56), the rest of the scene in ECh (O2:0FEA..1044)");
    CHECK(dot_x(21) == 1 && at_px(p0, 1, 92) == BG, "the dot of step 21 at (1, 92) is gone after step 22 (even)");
    (void)pdos_arrive_step(&a, m);
    CHECK(at_px(p0, dot_x(23), 92) == 15u && dot_x(23) == 2,
          "step 23 (odd): the ship's dot at ([bp-242h] + 1 - k, 92) = (2, 92) in 15 (O2:1047..106C)");
    for (i = a.k; i < PDOS_ARRIVE_COLS; i++) {
        (void)pdos_arrive_step(&a, m);
    }
    CHECK(pdos_arrive_step(&a, m) == 0 && a.k == 320 && a.steps == 320u && a.chunks == 14u,
          "320 columns, 14 chunks drawn (the first one empty), no step after them");
    CHECK(at_px(p0, 200, 100) == p1v(199, 112) && at_px(p0, 0, 100) == BG && at_px(p0, dot_x(319), 92) == 15u &&
              dot_x(319) == 150,
          "after the pan: page 1's world shifted one column into page 0, column 0 in ECh, the dot at (150, 92)");
    pdos_arrive_rest(&a);
    CHECK(a.len == 15 && memcmp(a.text, "BB^CC^DD^AB^BA ", 15) == 0 && a.text[15] == 0u && a.pos == -1,
          "the rest (O2:11BE..11DC): the text after the last chunk taken, its length");
    CHECK(pdos_arrive_next(&a) == 1 && a.start == 0 && a.text[2] == 0u, "the rest's first chunk (O2:137E..13AF)");
    pdos_arrive_chunk(&a, m);
    CHECK(at_px(p0, 152, 4) == 15u && at_px(p0, 167, 6) == 15u && at_px(p0, 160, 7) == 11u &&
              at_px(p0, 280, 32) == 15u && at_px(p0, 10, 10) == at_px(p1, 10, 10) && a.chunks == 15u,
          "its drawing: page 1 (0, 0, 320, 32) to page 0, the chunk at (160, 5) in 11 and (160, 4) in 15, the dot "
          "(280, 32) in 15 (O2:13BE..142D)");
    pdos_arrive_dot(m, 0);
    CHECK(at_px(p0, 280, 32) == 0u, "the dot off (O2:143C..1450)");
    CHECK(pdos_arrive_next(&a) && pdos_arrive_next(&a) && pdos_arrive_next(&a) && !pdos_arrive_next(&a),
          "three more chunks; the last (no '^' after it) is not drawn: the key wait follows (O2:13B1..13BB)");
    pdos_arrive_page1(m, &g_st);
    pdos_arrive_show(m, &g_st);
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            bad += at_px(p0, x, y) != stv(x, y);
        }
    }
    CHECK(bad == 0 && m->dac.v[100][2] == g_st.m0[302], "SPACEST into page 1, shown with its palette (O2:1233..128F)");
    pdos_arrive_clear(m, NULL);
    CHECK(count_v(p0, 0u, 0, 0, W, H) == W * H, "the end: page 0 black (O2:1500..1513)");
    CHECK(pdos_arrive_begin(&a, m, NULL, &g_p2) == 0 && count_v(p0, BG, 0, 0, W, H) == W * H,
          "without PLANET1: 0, page 0 in ECh");
}

/* ---- an arrival from a synthetic stream ---------------------------------------------------------------- */
/* ShowSpaceshipArrival(civ) to the first loop's end; returns the time after it */
static uint64_t arrive_to_rest(int civ, uint64_t t)
{
    int s;
    argw(0, civ);
    pin_at(OBS_P_ShowSpaceshipArrival, RA_ANY, t);
    pin_at(OBS_P_GR_DialogOpen, RA_ARR_DLG, t + 100u);
    ev_dlg(AWND, 148u);
    pout_at(OBS_P_GR_DialogOpen, RA_ARR_DLG, t + 300u);
    ev_fill(AWND);                              /* FillRectLogical 11D8:00C9 */
    pin_at(OBS_P_CopyPortToWindow, RA_ARR_PICCOPY, t + 500000u);
    ev_blt(AWND, CBMP);
    t += 1000000u;
    for (s = 0; s < 153; s++) {
        uint64_t ts = t + (uint64_t)s * STEP_US;
        if (s % 17 == 0) {
            pin_at(OBS_P_CopyPortToWindow, RA_ARR_CAPTION, ts - 100u);   /* a caption (11D8:04B0) */
            ev_blt(AWND, CBMP);
        }
        pin_at(OBS_P_CopyPortToWindow, RA_ARR_STEP, ts);
        ev_blt(AWND, CBMP);
        pdos_space_advance(ts + 100000u);
    }
    t += 153u * STEP_US;
    pin_at(OBS_P_SetGameCursor, RA_ARR_PANEND, t);
    return t;
}

static void test_human(void)
{
    PdosMach *m;
    PdosSurf *p0;
    PdosShadow *as;
    PdosReplayPlaceFn place;
    void *pctx = NULL;
    PdosReplaySite st;
    uint32_t calls;
    uint64_t t, tp, ts;
    int s, n, x, y, bad;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    w16(VA_HUMAN, 1u);
    wstr(VA_SUBST, "CD");                       /* the core's token string 0 ($US) */
    wstr(VA_SUBST + 32u, "ZZZ");
    calls = pdos_rand_calls();
    argw(0, 1);
    pin_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t);
    CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 130u && !pdos_scene_wants_n() &&
              !pdos_space_arrive_shown() && !pdos_space_pointer_hidden(),
          "ShowSpaceshipArrival entered: row 130 on top, not ready (the A frame until the dialog opens)");
    pin_at(OBS_P_GR_DialogOpen, RA_ARR_DLG, g_t + 100u);
    ev_dlg(AWND, 148u);
    pout_at(OBS_P_GR_DialogOpen, RA_ARR_DLG, g_t + 100u);
    CHECK(pdos_space_arrive_shown() && pdos_space_arrive_wnd() == AWND && pdos_scene_is_ready(130u) &&
              pdos_scene_is_ready(25u) && pdos_scene_wants_n() && pdos_space_pointer_hidden() &&
              pdos_space_diag()->arrivals == 1u && logged("arrive", 1) != 0,
          "its GR_DialogOpen returned (11D8:0097): the DOS arrival shows (O2:0BD7): rows 130 and 25 ready, the N "
          "frame, the pointer hidden (R:0238:073B); logged arrive (civ 1)");
    CHECK(count_v(p0, BG, 0, 0, W, H) == W * H && m->dac.v[77][1] == g_p1.m0[232] && pdos_ma()->dac.v[77][0] == 33u,
          "page 0 in ECh, PLANET1's palette over the play palette (the play palette itself untouched)");
    ev_fill(AWND);
    ev_blt(AWND, CBMP);
    as = pdos_shadow_find(PDOS_SK_WINDOW, AWND, PDOS_RS_DOS);
    CHECK(as != NULL && pdos_shadow_res(as) == PDOS_RES_LOGICAL && pdos_shadow_unexplained() == 0u &&
              pdos_space_diag()->arrive_absorbed == 2u && count_v(p0, BG, 0, 0, W, H) == W * H,
          "the core's fill and copy on the arrival's window absorbed (owner \"space\", logical): nothing unexplained");
    place = pdos_replay_place(&pctx);
    memset(&st, 0, sizeof st);
    st.id = OBS_P_FillRectLogical;
    st.ra = 0x11D800CEu;
    CHECK(place != NULL && as != NULL && place(&st, as, pctx) == 0, "a replay site on the arrival's window: not drawn");
    pin_at(OBS_P_LoadPictureToPortBitmap, RA_ARR_PIC1, g_t + 10u);
    ev_bmp(ABMP, OBS_BMP_CREATE);
    pout_at(OBS_P_LoadPictureToPortBitmap, RA_ARR_PIC1, g_t + 10u);
    pin_at(OBS_P_GR_PortOpen, RA_ARR_CAPPORT, g_t + 10u);
    ev_bmp(CAPBMP, OBS_BMP_CREATE);
    pout_at(OBS_P_GR_PortOpen, RA_ARR_CAPPORT, g_t + 10u);
    ev_bmp(XBMP, OBS_BMP_CREATE);
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, ABMP, PDOS_RS_DOS, 1) == NULL &&
              pdos_shadow_get(PDOS_SK_BITMAP, CAPBMP, PDOS_RS_DOS, 1) == NULL &&
              pdos_shadow_get(PDOS_SK_BITMAP, XBMP, PDOS_RS_DOS, 1) != NULL && pdos_space_diag()->arrive_bitmaps == 2u,
          "the bitmaps made in the arrival's LoadPictureToPortBitmap (11D8:00F6) and GR_PortOpen (11D8:035E) declined "
          "(no shadow: the picture and the caption strip are not followed); another bitmap is the engine's");
    t = g_t + 1000000u;
    wstr(VA_SUBST, "CD");
    for (s = 0; s < 153; s++) {
        ts = t + (uint64_t)s * STEP_US;
        if (s % 17 == 0) {
            pin_at(OBS_P_CopyPortToWindow, RA_ARR_CAPTION, ts - 100u);
            ev_blt(AWND, CBMP);
        }
        pin_at(OBS_P_CopyPortToWindow, RA_ARR_STEP, ts);
        if (s == 0) {
            CHECK(pdos_space_diag()->pan_steps == 1u && logged("arrive_pan", 0) != 0 && strcmp(g_asked, "*SPACE") == 0,
                  "the core's first step (11D8:0517): the text from KING.TXT's *SPACE (the human's ship), the pan's "
                  "first column (O2:10D7)");
        }
        if (s == 10) {
            CHECK(pdos_space_diag()->pan_steps == (uint32_t)cols_at(10, 0u) && cols_at(10, 0u) == 21,
                  "step 10's copy: the previous steps' columns and its first (21)");
            pdos_space_advance(ts + 100000u);
            n = (int)pdos_space_diag()->pan_steps;
            pdos_space_advance(ts + 150000u);
            CHECK(n == 22 && pdos_space_diag()->pan_steps == 23u,
                  "its three columns spread over its 200 ms (22 at 100 ms, 23 at 150 ms)");
            pdos_space_advance(ts + 199000u);
            CHECK(pdos_space_diag()->pan_steps == 23u && at_px(p0, 160, 39) == 0x3Cu,
                  "never past the step's columns; the chunk \"$US\" (the core's \"CD\") on the band");
        }
        ev_blt(AWND, CBMP);
        pdos_space_advance(ts + 100000u);
    }
    t += 153u * STEP_US;
    CHECK(pdos_space_diag()->core_steps == 153u && pdos_space_diag()->pan_steps < 320u,
          "153 core steps (11D8:03B3)");
    pin_at(OBS_P_SetGameCursor, RA_ARR_PANEND, t);
    CHECK(pdos_space_diag()->pan_steps == 320u && pdos_space_diag()->chunks == 14u && logged("arrive_rest", 320) &&
              at_px(p0, 200, 100) == p1v(199, 112) && at_px(p0, 150, 92) == 15u,
          "the first loop's end (11D8:0546): the remaining columns at once, the rest taken (O2:119F)");
    CHECK(pdos_shadow_unexplained() == 0u, "the captions' and steps' copies absorbed");

    /* the human's ship: SPACEST after the fade (TX) */
    tp = t + 50000u;
    pin_at(OBS_P_PlaySoundEffect, RA_ARR_SOUND, tp);
    CHECK(logged("arrive_spacest", 0) != 0 && logged("fade", PDOS_ARRIVE_FADE_STEPS) != 0 &&
              at_px(p0, 200, 100) == p1v(199, 112),
          "PlaySoundEffect(1) (11D8:05A8): SPACEST into page 1, the fade to black (5 steps) starts (O2:11FF..122B)");
    ev_fill(AWND);
    pin_at(OBS_P_CopyPortToWindow, RA_ARR_LANDCOPY, tp + 1000u);
    ev_blt(AWND, CBMP);
    pin_at(OBS_P_PollMouseClick, RA_ARR_POLL, tp + 10000u);
    pdos_space_advance(tp + 200000u);
    CHECK(count_logged("arrive_shown") == 0 && m->dac.v[77][1] < g_p1.m0[232] && at_px(p0, 200, 100) == p1v(199, 112),
          "200 ms on: the DAC fading, the pan still on page 0, no chunk yet");
    pdos_space_advance(tp + 500000u);
    bad = 0;
    for (y = 32; y < H; y++) {
        for (x = 0; x < W; x++) {
            if (!(x == 280 && y == 32)) {
                bad += at_px(p0, x, y) != stv(x, y);
            }
        }
    }
    CHECK(logged("arrive_shown", 0) != 0 && bad == 0 && m->dac.v[200][0] == g_st.m0[600] &&
              m->dac.v[5][2] == g_st.m0[17] && count_logged("cycle_setup") == 6 && count_logged("cycle_start") == 6,
          "after the fade (30 frames): page 0 black, SPACEST's palette, page 1 to page 0, the six slots set up and "
          "started (O2:1233..134C)");
    CHECK(logged("arrive_chunk", 0) != 0 && at_px(p0, 152, 4) == 15u && at_px(p0, 160, 7) == 11u &&
              at_px(p0, 280, 32) == 15u && at_px(p0, 10, 10) == stv(10, 10),
          "the core's first caption already passed: the rest's first chunk with the dot (O2:13BE..142D)");
    for (n = 1; n < 200; n++) {
        pin_at(OBS_P_PollMouseClick, RA_ARR_POLL, tp + 10000u + (uint64_t)n * POLL_US);
        if (n == 20) {
            CHECK(at_px(p0, 280, 32) == 0u, "the 20th step of the 40: the dot off (O2:143C)");
        }
        if (n == 40) {
            CHECK(logged("arrive_chunk", 1) != 0 && at_px(p0, 280, 32) == 15u, "the 40th: the next chunk, the dot on");
        }
    }
    CHECK(count_logged("arrive_chunk") == 4 && logged("arrive_wait", 4) != 0 && at_px(p0, 280, 32) == 0u &&
              pdos_space_diag()->chunks == 18u && pdos_space_diag()->polls == 200u,
          "four chunks of the rest, then DOS's key wait (O2:146C) at the fifth (no '^' after it), the dot off");
    pin_at(OBS_P_WaitForKeyOrClick, RA_ARR_WAIT, g_t + 1000u);
    CHECK(count_logged("arrive_wait") == 1 && pdos_space_arrive_wnd() == AWND,
          "the core's WaitForKeyOrClick (11D8:081C): DOS waits already; the I-wait window is the arrival's");
    pin_at(OBS_P_GR_DialogClose, RA_ARR_ENDCLOSE, g_t + 1000000u);
    ev_destroy(AWND);
    pout_at(OBS_P_GR_DialogClose, RA_ARR_ENDCLOSE, g_t + 100u);
    CHECK(pdos_space_arrive_shown() && pdos_space_arrive_wnd() == 0u, "its window gone: the arrival still shows");
    pout_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t + 100u);
    CHECK(!pdos_space_arrive_shown() && !pdos_space_pointer_hidden() && !pdos_scene_is_ready(130u) &&
              !pdos_scene_is_ready(25u) && count_logged("cycle_stop") == 6 && logged("arrive_end", PDOS_EXIT_1B44) &&
              pdos_fx_exit_pending() == PDOS_EXIT_1B44 && count_v(p0, 0u, 0, 0, W, H) == W * H &&
              pdos_space_diag()->arrive_ends == 1u,
          "ShowSpaceshipArrival returned: the slots stopped (O2:1480..149B), page 0 black (O2:1500..1513), rows 130 "
          "and 25 as before, the exit kind R:0238:1B44 (R:0238:0792)");
    n = g_nlog;
    pdos_space_advance(g_t + 1000000u);
    CHECK(g_nlog == n && pdos_shadow_unexplained() == 0u && pdos_rand_calls() == calls,
          "nothing runs after the end; nothing unexplained; no generator call (P0: no random number)");
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, ABMP, PDOS_RS_DOS, 1) != NULL,
          "after the arrival its bitmaps are no longer declined (asked again at the next pdos_shadow_get)");
    CHECK(strstr(pdos_space_diag_line(), " arrivals 1 arrive_ends 1 pan_steps 320 core_steps 153 chunks 18 "
                                         "polls 200 ") != NULL &&
              strstr(pdos_space_diag_line(), " arrive_bitmaps 2") != NULL,
          "the diag line: \"%s\"", pdos_space_diag_line());
}

static void test_other(void)
{
    PdosMach *m;
    PdosSurf *p0;
    uint64_t t, tp;
    int n, x, y, bad;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    w16(VA_HUMAN, 1u);
    t = arrive_to_rest(2, g_t);
    CHECK(strcmp(g_asked, "*SPACE2") == 0 && pdos_space_diag()->pan_steps == 320u,
          "another civilization's ship (civ 2, not DGROUP:D7EE's): KING.TXT's *SPACE2 (O2:0E68)");
    pin_at(OBS_P_GR_DialogClose, RA_ARR_DLGCLOSE, t + 1000u);
    ev_destroy(AWND);
    pout_at(OBS_P_GR_DialogClose, RA_ARR_DLGCLOSE, g_t + 100u);
    CHECK(pdos_space_arrive_shown() && pdos_scene_wants_n() && pdos_scene_top()->row == 130u &&
              at_px(p0, 200, 100) == p1v(199, 112),
          "its window closed (11D8:06AC): row 130 on top, ready; the pan stays");
    tp = g_t + 1000u;
    pin_at(OBS_P_OpenPalaceView, RA_ARR_PALACE, tp);
    pin_at(OBS_P_GR_DialogOpen, RA_PALACE_DLG, tp + 100u);
    ev_dlg(PWND, 148u);
    pout_at(OBS_P_GR_DialogOpen, RA_PALACE_DLG, tp + 200u);
    ev_fill(PWND);
    ev_blt(PWND, CBMP);
    ev_bmp(ABMP, OBS_BMP_CREATE);               /* the palace port's bitmap (OpenPalaceView's GR_PortOpen) */
    pout_at(OBS_P_OpenPalaceView, RA_ARR_PALACE, tp + 300u);
    CHECK(pdos_scene_is_ready(104u) && pdos_scene_is_ready(25u) && pdos_scene_wants_n() &&
              pdos_space_arrive_wnd() == PWND && logged("arrive_sad", 1) != 0 && pdos_shadow_unexplained() == 0u &&
              pdos_space_diag()->arrive_absorbed >= 3u &&
              pdos_shadow_get(PDOS_SK_BITMAP, ABMP, PDOS_RS_DOS, 1) == NULL,
          "OpenPalaceView(1) (11D8:06B6): the sad palace O17:07EC(1) composed and its fade started (O2:1356); row 104 "
          "and the palace window's row 25 ready, the palace window claimed (its drawing absorbed), the palace port's "
          "bitmap declined");
    ev_bmp(ABMP, OBS_BMP_DELETE);
    ev_bmp(ABMP, OBS_BMP_CREATE);
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, ABMP, PDOS_RS_DOS, 1) != NULL,
          "the handle deleted and made again outside the arrival's port opens: the engine's");
    pin_at(OBS_P_PollMouseClick, RA_ARR_POLL, tp + 400u);
    pdos_space_advance(tp + 500000u);
    bad = 0;
    for (y = 32; y < H; y++) {
        for (x = 0; x < W; x++) {
            if (!(x == 280 && y == 32)) {
                bad += at_px(p0, x, y) != sadv(x, y);
            }
        }
    }
    CHECK(logged("arrive_shown", 0) != 0 && bad == 0 && m->dac.v[200][0] == g_sad.m0[600] &&
              count_logged("cycle_setup") == 0,
          "after its fade: SAD.PIC's palace on page 0 with SAD's palette (O17:0CD4..0CE0, O2:1376); no slots");
    CHECK(logged("arrive_chunk", 0) != 0 && at_px(p0, 152, 4) == 15u && at_px(p0, 280, 32) == 15u,
          "the rest's chunk over the palace");
    for (n = 1; n < 80; n++) {
        pin_at(OBS_P_PollMouseClick, RA_ARR_POLL, tp + 400u + (uint64_t)n * POLL_US);
    }
    CHECK(count_logged("arrive_chunk") == 1 && logged("arrive_wait", 1) != 0 && pdos_space_arrive_wnd() == PWND,
          "one chunk (\"CC\"), then the key wait; the I-wait window is the palace window");
    pin_at(OBS_P_GR_DialogClose, RA_PALACE_CLOSE, g_t + 1000000u);
    ev_destroy(PWND);
    pout_at(OBS_P_GR_DialogClose, RA_PALACE_CLOSE, g_t + 100u);
    pout_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t + 100u);
    CHECK(!pdos_space_arrive_shown() && !pdos_scene_is_ready(104u) && !pdos_scene_is_ready(130u) &&
              logged("arrive_end", PDOS_EXIT_1B44) != 0 && pdos_fx_exit_pending() == PDOS_EXIT_1B44 &&
              pdos_scene_depth() == 0,
          "ClosePalaceView and the return: the rows back (104 included), the exit kind R:0238:1B44");
}

static void test_edges(void)
{
    PdosMach *m;
    setup();
    m = pdos_mn();
    argw(0, 1);
    pin_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t);
    pin_at(OBS_P_GR_DialogOpen, RA_ARR_DLG, g_t + 100u);
    pout_at(OBS_P_GR_DialogOpen, RA_ARR_DLG, g_t + 100u);
    pout_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t + 100u);
    CHECK(!pdos_space_arrive_shown() && pdos_space_diag()->arrivals == 0u && count_logged("arrive_end") == 0 &&
              pdos_fx_exit_pending() == -1 && at_px(&m->page[0], 5, 5) == 3u,
          "a dialog that does not open (11D8:0097 returns non-zero): nothing shown, no exit kind");
    setup();
    m = pdos_mn();
    g_no_pic = 1;
    (void)arrive_to_rest(1, g_t);
    CHECK(pdos_space_arrive_shown() && pdos_space_diag()->arrive_missing >= 1u && pdos_space_diag()->pan_steps == 320u,
          "without the pictures: counted (arrive_missing), the pan's steps still run");
    pout_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t + 100u);
    CHECK(!pdos_space_arrive_shown() && count_v(&m->page[0], 0u, 0, 0, W, H) == W * H, "its end");
    g_no_pic = 0;
}

/* ---- OPT-GFX-EGA-06: the arrival on the EGA driver --------------------------------------------------- */
static uint8_t e0_of(uint8_t c)
{
    return (uint8_t)((c * 29u + 7u) & 0xFFu);
}

/* PLANET1, PLANET2 and SPACEST with E0 tables (on 1) or without (on 0); SAD and SPRITES never have one here */
static void ega_tables(int on)
{
    PdosPic *pics[3] = {&g_p1, &g_p2, &g_st};
    int i, c;
    for (i = 0; i < 3; i++) {
        pics[i]->has_e0 = (uint8_t)on;
        pics[i]->e0_first = 0u;
        pics[i]->e0_last = 255u;
        pics[i]->e0_n = on ? 256u : 0u;
        for (c = 0; c < 256; c++) {
            pics[i]->e0[c] = on ? e0_of((uint8_t)c) : 0u;
        }
    }
}

/* the EGA colour E#19 writes for index v at (x, y): the pair's high nibble at even x + y (EGA-DRIVER.md 4.1) */
static uint8_t ega_px(const PdosPic *pic, uint8_t v, int x, int y)
{
    uint8_t e;
    if (!pic->has_e0) {
        return (uint8_t)(v & 15u);
    }
    e = pic->e0[v];
    return ((x + y) & 1) == 0 ? (uint8_t)(e >> 4) : (uint8_t)(e & 15u);
}

/* page 1 after the set-up's two moves: each pixel the colour E#19 wrote at the row it came from */
static uint8_t planet1_moved(int x, int y)
{
    int sy = y < 176 ? y + 24 : y - 176 + 56;
    return ega_px(&g_p1, p1v(x, sy), x, sy);
}

static void test_ega(void)
{
    PdosMach *m;
    PdosSurf *p0, *p1, *p3;
    PdosArrive a;
    PdosDac dac;
    const char *vals[PDOS_TOKENS] = {"CD", NULL, NULL, NULL, NULL};
    uint64_t t, tp;
    int x, y, bad, i;
    ega_tables(1);
    setup();
    pdos_ega_select(1);                              /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    m = pdos_mn();
    p0 = &m->page[0];
    p1 = &m->page[1];
    p3 = &m->page[3];
    memset(p3->px, 9, (size_t)p3->stride * (size_t)p3->h);
    dac = m->dac;
    CHECK(pdos_arrive_begin(&a, m, &g_p1, &g_p2) == 1 && a.ega == 1u && a.bg == 0u && a.page == 0,
          "EGA: the set-up's background 0 (O2:0C6C), the page word 0");
    CHECK(count_v(p0, 0u, 0, 0, W, H) == W * H && count_v(p3, 0u, 0, 0, W, H) == W * H &&
              memcmp(&dac.v, &m->dac.v, sizeof dac.v) == 0,
          "EGA: page 0 in 0, page 3 filled 0 (O2:0CF5..0D0F), the DAC left (E#28 ignores PLANET1's M0)");
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            bad += at_px(p1, x, y) != planet1_moved(x, y);
        }
    }
    CHECK(bad == 0, "EGA: page 1 PLANET1 through its E0 table where E#19 wrote it, then the two moves (%d)", bad);
    pdos_arrive_text(&a, (const uint8_t *)g_txt_h, (uint32_t)strlen(g_txt_h), vals);
    CHECK(pdos_arrive_step(&a, m) == 1 && a.page == 3 && m->shown == 3u,
          "EGA: step 0's screen part on page 3 (O2:0F55..0F6C), page 3 shown (G#31, O2:10A1)");
    bad = 0;
    for (y = 0; y < 49; y++) {
        for (x = 0; x < 49; x++) {
            uint8_t e = ega_px(&g_p2, p2v(1 + x, 1 + y), 1 + x, 1 + y);
            bad += at_px(p1, 135 + x, 51 + y) != (e != 0u ? e : planet1_moved(135 + x, 51 + y));
        }
    }
    CHECK(bad == 0, "EGA: PLANET2's cut 0 as page 1 held it (its E0 table at (1, 1)), EGA 0 transparent (%d)", bad);
    bad = 0;
    for (y = 0; y < 24; y++) {
        for (x = 0; x < W; x++) {
            bad += at_px(p3, x, 32 + y) != at_px(p1, x, 176 + y);
        }
    }
    CHECK(bad == 0 && count_v(p0, 0u, 0, 0, W, H) == W * H, "EGA: the band copied to page 3; page 0 untouched");
    CHECK(pdos_arrive_step(&a, m) == 1 && a.page == 0 && m->shown == 0u, "EGA: step 1 on page 0, shown");
    while (a.k < 23) {
        (void)pdos_arrive_step(&a, m);
    }
    CHECK(a.page == 3 && at_px(p1, 152, 183) == 15u && at_px(p1, 160, 186) == 7u && at_px(p3, 160, 39) == 15u &&
              at_px(p3, 160, 42) == 7u,
          "EGA: step 22 (on page 3): the chunk at (160, 184) in 7 (O2:118F) and (160, 183) in 15 (O2:0F00)");
    (void)pdos_arrive_step(&a, m);
    CHECK(a.page == 0 && m->shown == 0u && at_px(p0, dot_x(23), 92) == 15u && at_px(p3, dot_x(23), 92) != 15u,
          "EGA: step 23 (odd) on page 0 with the ship's dot; page 3 without it");
    for (i = a.k; i < PDOS_ARRIVE_COLS; i++) {
        (void)pdos_arrive_step(&a, m);
    }
    CHECK(a.k == 320 && a.page == 0 && m->shown == 0u && at_px(p0, 0, 0) == 0u,
          "EGA: after 320 columns the last (319, odd) on page 0, shown");
    m->shown = 3u;
    pdos_arrive_page0(&a, m);
    CHECK(a.page == 0 && m->shown == 0u, "O2:11AB..11B6: the page word 0, ShowPage(0) shows page 0");
    dac = m->dac;
    (void)pdos_arrive_page1(m, &g_st);
    pdos_arrive_show(m, &g_st);
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            bad += at_px(p0, x, y) != ega_px(&g_st, stv(x, y), x, y);
        }
    }
    CHECK(bad == 0 && memcmp(&dac.v, &m->dac.v, sizeof dac.v) == 0,
          "EGA: SPACEST through its E0 table on page 0, the DAC left (O2:124E: no M0)");
    pdos_arrive_clear(m, &g_spr);
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            bad += at_px(p3, x, y) != (sprv(x, y) & 15u);
        }
    }
    CHECK(bad == 0 && count_v(p0, 0u, 0, 0, W, H) == W * H,
          "EGA: the end: SPRITES.PIC back in page 3 (no E0: its low nibbles, O2:14C6..14E7), page 0 black");

    /* the human's arrival from the stream: no fade, no slots */
    setup();
    pdos_ega_select(1);
    m = pdos_mn();
    p0 = &m->page[0];
    p1 = &m->page[1];
    p3 = &m->page[3];
    dac = m->dac;
    w16(VA_HUMAN, 1u);
    wstr(VA_SUBST, "CD");
    t = arrive_to_rest(1, g_t);
    CHECK(pdos_space_diag()->pan_steps == 320u && m->shown == 0u &&
              at_px(p0, 200, 100) == planet1_moved(199, 100 - 56 + 44),
          "EGA: the pan to its end, page 0 shown (O2:11B6), page 1's world on it");
    tp = t + 50000u;
    pin_at(OBS_P_PlaySoundEffect, RA_ARR_SOUND, tp);
    pin_at(OBS_P_PollMouseClick, RA_ARR_POLL, tp + 10000u);
    pdos_space_advance(tp + 20000u);
    bad = 0;
    for (y = 32; y < H; y++) {
        for (x = 0; x < W; x++) {
            if (!(x == 280 && y == 32)) {
                bad += at_px(p0, x, y) != ega_px(&g_st, stv(x, y), x, y);
            }
        }
    }
    CHECK(logged("arrive_shown", 0) != 0 && count_logged("fade") == 0 && bad == 0 &&
              memcmp(&dac.v, &m->dac.v, sizeof dac.v) == 0,
          "EGA: SPACEST at once, no fade (O2:121B), the DAC left (%d)", bad);
    CHECK(count_logged("cycle_setup") == 0 && count_logged("cycle_start") == 0 && pdos_space_diag()->ega_slots == 1u,
          "EGA: no slots set up or started (O2:1297 jumps to O2:137E)");
    pout_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t + 100u);
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            bad += at_px(p3, x, y) != (sprv(x, y) & 15u);
        }
    }
    CHECK(!pdos_space_arrive_shown() && count_logged("cycle_stop") == 0 && bad == 0 &&
              count_v(p0, 0u, 0, 0, W, H) == W * H && pdos_fx_exit_pending() == PDOS_EXIT_1B44,
          "EGA: the end: no slots stopped (O2:1479), SPRITES.PIC in page 3, page 0 black, R:0238:1B44");

    /* another civilization's: the sad palace without its fade */
    setup();
    pdos_ega_select(1);
    m = pdos_mn();
    p0 = &m->page[0];
    dac = m->dac;
    w16(VA_HUMAN, 1u);
    t = arrive_to_rest(2, g_t);
    pin_at(OBS_P_GR_DialogClose, RA_ARR_DLGCLOSE, t + 1000u);
    ev_destroy(AWND);
    pout_at(OBS_P_GR_DialogClose, RA_ARR_DLGCLOSE, g_t + 100u);
    tp = g_t + 1000u;
    pin_at(OBS_P_OpenPalaceView, RA_ARR_PALACE, tp);
    pin_at(OBS_P_GR_DialogOpen, RA_PALACE_DLG, tp + 100u);
    ev_dlg(PWND, 148u);
    pout_at(OBS_P_GR_DialogOpen, RA_PALACE_DLG, tp + 200u);
    pout_at(OBS_P_OpenPalaceView, RA_ARR_PALACE, tp + 300u);
    pin_at(OBS_P_PollMouseClick, RA_ARR_POLL, tp + 400u);
    pdos_space_advance(tp + 20000u);
    bad = 0;
    for (y = 32; y < H; y++) {
        for (x = 0; x < W; x++) {
            if (!(x == 280 && y == 32)) {
                bad += at_px(p0, x, y) != (sadv(x, y) & 15u);
            }
        }
    }
    CHECK(logged("arrive_sad", 1) != 0 && logged("arrive_shown", 0) != 0 && count_logged("fade") == 0 && bad == 0 &&
              memcmp(&dac.v, &m->dac.v, sizeof dac.v) == 0,
          "EGA: the sad palace at once (O17:0CA2: no fade), SAD.PIC's low nibbles, the DAC left (%d)", bad);
    pin_at(OBS_P_GR_DialogClose, RA_PALACE_CLOSE, g_t + 1000000u);
    ev_destroy(PWND);
    pout_at(OBS_P_GR_DialogClose, RA_PALACE_CLOSE, g_t + 100u);
    pout_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t + 100u);
    CHECK(!pdos_space_arrive_shown() && count_v(p0, 0u, 0, 0, W, H) == W * H &&
              pdos_fx_exit_pending() == PDOS_EXIT_1B44,
          "EGA: its end: page 0 black, R:0238:1B44");
    ega_tables(0);
}

/* ---- OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.18): the arrival on the PC-98 driver's machine: DOS's EGA
 * arrival on the module's own EGA machine, its shown page doubled onto page 0 (640 x 400), its colours in the DAC's
 * 0..15; another civilization's ship: the PC-98's palace (none without the PC-98 files: counted) ---------------- */
/* page 0 of the PC-98 machine (k 2) against the DOS pixels f(x, y) for rows y0.. (each DOS pixel a 2 x 2 block) */
static int p98_bad(const PdosSurf *p0, int y0, int which)
{
    int x, y, bad = 0;
    for (y = y0; y < H; y++) {
        for (x = 0; x < W; x++) {
            uint8_t v;
            if (x == 280 && y == 32) {
                continue;                           /* the rest's dot */
            }
            v = which == 0 ? ega_px(&g_st, stv(x, y), x, y) : planet1_moved(x, y);
            bad += at_px(p0, 2 * x, 2 * y) != v || at_px(p0, 2 * x + 1, 2 * y + 1) != v;
        }
    }
    return bad;
}

static void test_p98(void)
{
    static PdosMach ref;
    PdosMach *m;
    PdosSurf *p0;
    uint64_t t, tp;
    int i, bad;
    ega_tables(1);
    pdos_mach_init(&ref);
    pdos_ega_mode(&ref, 1);
    pdos_ega_root_map(&ref);

    setup();
    m = pdos_mn();
    pdos_mach_set_p98(m, 1);
    pdos_ega_select(1);                              /* as pdos_profile.c: the PC-98 driver's machines not on VGA */
    p0 = &m->page[0];
    w16(VA_HUMAN, 1u);
    wstr(VA_SUBST, "CD");
    t = arrive_to_rest(1, g_t);
    bad = 0;
    for (i = 0; i < 16; i++) {
        bad += memcmp(m->dac.v[i], ref.dac.v[i], 3u) != 0;
    }
    CHECK(pdos_space_diag()->pan_steps == 320u && p0->w == 2 * W && bad == 0 &&
              at_px(p0, 400, 200) == planet1_moved(199, 100 - 56 + 44) &&
              at_px(p0, 401, 201) == planet1_moved(199, 100 - 56 + 44),
          "PC-98: DOS's EGA pan on the module's machine, its page doubled on page 0, the EGA colours in 0..15");
    tp = t + 50000u;
    pin_at(OBS_P_PlaySoundEffect, RA_ARR_SOUND, tp);
    pin_at(OBS_P_PollMouseClick, RA_ARR_POLL, tp + 10000u);
    pdos_space_advance(tp + 20000u);
    bad = p98_bad(p0, 32, 0);
    CHECK(logged("arrive_shown", 0) != 0 && count_logged("fade") == 0 && bad == 0,
          "PC-98: DOS's EGA SPACEST at once, doubled (no PC-98 picture: port choice) (%d)", bad);
    pout_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t + 100u);
    CHECK(!pdos_space_arrive_shown() && count_v(p0, 0u, 0, 0, 2 * W, 2 * H) == 4 * W * H &&
              logged("arrive_end", PDOS_EXIT_NONE) != 0,
          "PC-98: the end: page 0 (640 x 400) black, the play palette at once (OVL04 08D2's end)");

    /* another civilization's: the PC-98's palace (without CBACK.PIC: counted, page 0 as composed) */
    setup();
    m = pdos_mn();
    pdos_mach_set_p98(m, 1);
    pdos_ega_select(1);                              /* as pdos_profile.c: the PC-98 driver's machines not on VGA */
    p0 = &m->page[0];
    w16(VA_HUMAN, 1u);
    t = arrive_to_rest(2, g_t);
    pin_at(OBS_P_GR_DialogClose, RA_ARR_DLGCLOSE, t + 1000u);
    ev_destroy(AWND);
    pout_at(OBS_P_GR_DialogClose, RA_ARR_DLGCLOSE, g_t + 100u);
    tp = g_t + 1000u;
    pin_at(OBS_P_OpenPalaceView, RA_ARR_PALACE, tp);
    pin_at(OBS_P_GR_DialogOpen, RA_PALACE_DLG, tp + 100u);
    ev_dlg(PWND, 148u);
    pout_at(OBS_P_GR_DialogOpen, RA_PALACE_DLG, tp + 200u);
    pout_at(OBS_P_OpenPalaceView, RA_ARR_PALACE, tp + 300u);
    pin_at(OBS_P_PollMouseClick, RA_ARR_POLL, tp + 400u);
    pdos_space_advance(tp + 20000u);
    CHECK(logged("arrive_sad", 1) != 0 && logged("arrive_shown", 0) != 0 && count_logged("fade") == 0 &&
              pdos_space_diag()->chunks > 0u,
          "PC-98: another civilization's ship: the PC-98's palace path on the N machine, the rest's captions there");
    pin_at(OBS_P_GR_DialogClose, RA_PALACE_CLOSE, g_t + 1000000u);
    ev_destroy(PWND);
    pout_at(OBS_P_GR_DialogClose, RA_PALACE_CLOSE, g_t + 100u);
    pout_at(OBS_P_ShowSpaceshipArrival, RA_ANY, g_t + 100u);
    CHECK(!pdos_space_arrive_shown() && count_v(p0, 0u, 0, 0, 2 * W, 2 * H) == 4 * W * H &&
              logged("arrive_end", PDOS_EXIT_NONE) != 0,
          "PC-98: its end: page 0 black, the play palette at once");
    pdos_mach_set_p98(m, 0);
    pdos_mach_free(&ref);
    ega_tables(0);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_font();
    build_pics();
    build_texts();
    CHECK(pdos_font_parse(g_font, sizeof g_font, &g_set) == PDOS_D_OK && g_set.count == 7,
          "the synthetic font set parses (seven fonts)");
    pdos_glyph_fonts(&g_set);
    test_text();
    test_pan();
    test_human();
    test_other();
    test_edges();
    test_ega();                         /* OPT-GFX-EGA-06 */
    test_p98();                         /* OPT-GFX-PC98-06 */
    pdos_space_set_log(NULL, NULL);
    pdos_space_set_query(NULL);
    pdos_palace_set_query(NULL);
    pdos_fx_set_log(NULL, NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    pdos_prov_rules_clear();
    pdos_replay_set_place(NULL, NULL);
    pdos_glyph_fonts(NULL);
    return pdos_check_finish("test_pdos_arrive");
}
