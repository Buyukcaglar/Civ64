/*
 * test_pdos_space.c - the DOS spaceship screen of extension D7l (present/dos/pdos_scn_space.c, pdos_prov.c's T18
 * rule; docs/verify/BRIEF-d7.md unit D7l, decisions 3 and 7, ruling 4; docs/dos/SCENES-PLAY.md 7.16):
 *   - the listing's rules: the part records' rectangles and masses through the registry's table (DGROUP:4BD0, 26-byte
 *     records: mass at +16, x, y, w, h at +18..+25), the core's 24-pixel grid to DOS's 16-pixel grid (1070:052D..0559
 *     and O18:038F..03A7), a part's size in cells, the star point L(d) = floor((10 d + 9) / 16), the star colours by
 *     class (O18:0C49), the civilization colour (DGROUP:1946), the five cycling slots (O18:00D0..0140), DOS's launch
 *     actions (O18:0B6C..0B83);
 *   - the drawing helpers: a part's G#32 (colour 0 transparent, clipped), an unconnected part's frame
 *     (O18:0480..04A6), the LAUNCH label (O18:0AA8..0AD2);
 *   - pdos_prov's T18 rule (picture 5581's device cuts -> the DOCKER.PIC records);
 *   - a screen from a synthetic stream through the scene and shadow engines and the module: the open (rows 102, 78,
 *     25 ready, the N frame, page 0 black, DOCKER's palette over the play palette, the five slots set up and started on
 *     their own timeline, the cycling), the window and port claimed at the logical resolution, a part's and the mass
 *     shape's DrawTile drawn at DOS's grid (its bitmap declined, its copy into the port dropped), the place hook (the
 *     civ colour, the frame at DOS's grid, another site chained), the stars at the copies (the class colours, the old
 *     ones put back to 0, a star over a part not drawn), the port copied to the window and page 0, the Launch button
 *     (the label, the wait, the button's erase dropped), the end (rows back, the slots stopped, the exit kind 1B44), a
 *     timed showing (no wait), the opener's row 78, a ProcessCity row held, an unreadable state;
 *   - extension D7l2: DOS's star frame O18:0C49 (pdos_space_stars_step: the erase, the classes' steps, the count's
 *     parity, the wrap with a new row from the effect's generator, a star over a drawn pixel not drawn) and DOS's
 *     motion where the core's stars stand (the wait before the launch every 4 frames, a timed showing every 2 after
 *     the launch, none in the core's own launched wait; drawn on the port's and the window's shadows and page 0; the
 *     core's next star frame puts the moved stars back; the generator of effect "space_stars", never the core's);
 *   - OPT-GFX-PC98-06: the PC-98's screen (D:4B5C, D:1A2A, the one-pixel stars, frames, lines and LAUNCH, the
 *     shadows of k 2 copied pixel for pixel, the end without a fade, the boxes' words).
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h), the emulated memory is a table of the
 * test's own and every query is injected (PdosShadowQ, PdosSpaceQ): no emulation runs.  The picture, tables, texts
 * and the font are synthetic and hand-written; no DOS byte is held.
 * Usage: test_pdos_space <gamedata> <outdir>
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
#include "../present/dos/pdos_p98st.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_prov.h"
#include "../present/dos/pdos_rand.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_replay.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_space.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_shapes98.h"
#include "../present/dos/pdos_tl.h"
#include "../present/dos/pdos_ui.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the core's globals the module reads (pdos_scn_space.c; claude/src) */
#define VA_PORT 0x129000D2u                     /* g_spaceshipPort */
#define VA_PORT_BMP 0x129000ECu                 /* + 1Ah: its bitmap */
#define VA_STAR_Y 0x1290013Eu
#define VA_STAR_X 0x12900166u
#define VA_PART_TILES 0x14205246u
#define VA_SHIP_FLAGS 0x12D000B6u               /* extension D7l2: g_spaceshipFlags (the launched bits) */

/* the call sites (return addresses) of the core's spaceship functions (claude/src seg 1070) */
#define RA_ANY 0x10301234u                      /* a caller (ProcessCity's, World > Spaceships') */
#define RA_OPEN_DLG 0x1070004Cu
#define RA_OPEN_PORT 0x107000CCu
#define RA_BAR 0x10700413u
#define RA_PART 0x1070055Eu
#define RA_FRAME 0x1070068Au
#define RA_MASS 0x10700716u
#define RA_PANEL 0x1070075Cu
#define RA_LINE1 0x10700770u                    /* OPT-GFX-PC98-06 */
#define RA_LINE2 0x10700786u
#define RA_COPY1 0x10700DC2u
#define RA_COPY2 0x10700E8Du
#define RA_OTHER 0x10700999u                    /* another call site */

/* the test's own far pointer */
#define ARGS 0x30000100u

#define WND 0x0148u                             /* the spaceship window (dialog 148) */
#define BMP 0x0B10u                             /* the port's bitmap */
#define TBMP 0x0B30u                            /* a bitmap a DrawTile makes */
#define BTN 0x0160u                             /* the core's Launch button */
#define TILE0 0x0700u                           /* g_spaceshipPartTiles[k] = TILE0 + k */

#define W 320
#define H 200

/* ---- the emulated memory ------------------------------------------------------------------------------- */
#define NSEG 4
static const uint16_t g_sel[NSEG] = {0x1290u, 0x1420u, 0x3000u, 0x12D0u};
static uint8_t g_mem[NSEG][65536];
static int g_unreadable;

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

static void argw(unsigned i, int v)
{
    w16(ARGS + 2u * i, (uint16_t)(int16_t)v);
}

static void argp(unsigned i, uint32_t vptr)
{
    w16(ARGS + 2u * i, (uint16_t)(vptr & 0xFFFFu));
    w16(ARGS + 2u * i + 2u, (uint16_t)(vptr >> 16));
}

/* ---- the synthetic picture and tables ------------------------------------------------------------------ */
static uint8_t g_docker_px[W * H];
static PdosPic g_docker;
static int g_no_pic;

static uint8_t docker_v(int x, int y)
{
    return (uint8_t)(((x + y) % 7 == 0) ? 0 : 16 + (x * 3 + y * 5) % 200);
}

/* the records: synthetic rectangles (not DOS's) with the grid's sizes, synthetic masses */
static uint8_t g_parts[PDOS_SPACE_PARTS * PDOS_SPACE_REC];
static const int16_t RX[PDOS_SPACE_PARTS] = {4, 30, 60, 90, 140, 170, 210, 250, 4, 60};
static const int16_t RY[PDOS_SPACE_PARTS] = {2, 2, 2, 2, 2, 2, 2, 2, 60, 60};
static const int16_t MASS[PDOS_SPACE_PARTS] = {3, 5, 7, 9, 11, 13, 15, 17, 19, 21};

static void put16(uint8_t *b, int16_t v)
{
    b[0] = (uint8_t)((uint16_t)v & 0xFFu);
    b[1] = (uint8_t)((uint16_t)v >> 8);
}

static void build_pics(void)
{
    int x, y, k;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            g_docker_px[y * W + x] = docker_v(x, y);
        }
    }
    memset(&g_docker, 0, sizeof g_docker);
    g_docker.w = W;
    g_docker.h = H;
    g_docker.px = g_docker_px;
    g_docker.has_m0 = 1u;
    g_docker.m0_first = 0u;
    g_docker.m0_last = 255u;
    for (k = 0; k < 768; k++) {
        g_docker.m0[k] = (uint8_t)(k % 61);
    }
    memset(g_parts, 0, sizeof g_parts);
    for (k = 0; k < PDOS_SPACE_PARTS; k++) {
        int w, h;
        uint8_t *r = g_parts + k * PDOS_SPACE_REC;
        pdos_space_part_cells(k, &w, &h);
        r[0] = (uint8_t)('a' + k);
        put16(r + 16, MASS[k]);
        put16(r + 18, RX[k]);
        put16(r + 20, RY[k]);
        put16(r + 22, (int16_t)(16 * w));
        put16(r + 24, (int16_t)(16 * h));
    }
}

static const PdosPic *q_pic(int file)
{
    return (file == PDOS_F_DOCKER_PIC && !g_no_pic) ? &g_docker : NULL;
}

static uint16_t q_u16(int table, uint32_t i)
{
    return (table == PDOS_T_CIV_MAIN_COLOUR && i < 8u) ? (uint16_t)(100u + i) : 0u;
}

static uint8_t q_u8(int table, uint32_t i)
{
    return (table == PDOS_T_SPACE_PARTS && i < sizeof g_parts) ? g_parts[i] : 0u;
}

static const uint8_t *q_str(int table, uint32_t i, uint32_t *len)
{
    (void)i;
    if (table == PDOS_T_SPACE_LAUNCH) {
        *len = 2u;
        return (const uint8_t *)"AB";
    }
    return NULL;
}

static int q_text(int file, const char *name, const uint8_t **t, uint32_t *len)
{
    (void)file;
    (void)name;
    *t = NULL;
    *len = 0u;
    return -1;
}

static const PdosSpaceQ g_xq = {m_read, q_pic, q_u16, q_u8, q_str, q_text};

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
    if (hwnd != WND) {
        return 0;
    }
    *w = 512;
    *h = 320;
    return 1;
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, m_read, NULL};

/* ---- the synthetic font: '0'..'D', every glyph a solid 8 x 3 block --------------------------------------- */
#define F_FIRST 0x30
#define F_LAST 0x44
#define F_N (F_LAST - F_FIRST + 1)
static uint8_t g_font[12 + 4 * F_N * 2];
static PdosFontSet g_set;

static void build_font(void)
{
    int g;
    int r;
    memset(g_font, 0, sizeof g_font);
    g_font[0] = 1u;
    g_font[2] = 12u;
    g_font[4] = F_FIRST;
    g_font[5] = F_LAST;
    g_font[6] = 2u;
    g_font[7] = 8u;
    g_font[8] = 3u;
    g_font[9] = 1u;
    g_font[10] = 1u;
    for (r = 0; r < 3; r++) {
        for (g = 0; g < F_N; g++) {
            g_font[12 + r * F_N * 2 + g * 2] = 0xFFu;
            g_font[12 + r * F_N * 2 + g * 2 + 1] = 0x00u;
        }
    }
}

/* ---- the step log ------------------------------------------------------------------------------------- */
#define LOG_MAX 96
static struct {
    char op[24];
    char dos[16];
    uint8_t seq;
    int32_t arg;
} g_log[LOG_MAX];
static int g_nlog;

static void log_fn(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (g_nlog < LOG_MAX) {
        (void)snprintf(g_log[g_nlog].op, sizeof g_log[g_nlog].op, "%s", s->op);
        (void)snprintf(g_log[g_nlog].dos, sizeof g_log[g_nlog].dos, "%s", s->dos != NULL ? s->dos : "");
        g_log[g_nlog].seq = s->seq;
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

static void pin(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_scene_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_space_on_probe(&p);
}

static void pout(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_shadow_on_probe(&p);
    pdos_space_on_probe(&p);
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

static void ev_child(uint16_t hwnd, uint16_t parent, uint16_t id)
{
    ObsEvent e = pdos_mkevent(OBS_WND_CREATE, hwnd, g_t += 100u);
    e.u.create.parent = parent;
    e.u.create.id = id;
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

static void ev_delete(uint16_t h)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, g_t += 100u);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_DELETE;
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
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* a pixel of the core's (SetPortPixelIndex) on a bitmap */
static void ev_pixel(uint16_t hbmp, int x, int y)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0u, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_SETPIXEL;
    d.hbmp = hbmp;
    d.x = (int16_t)x;
    d.y = (int16_t)y;
    d.rect.l = (int16_t)x;
    d.rect.t = (int16_t)y;
    d.rect.r = (int16_t)(x + 1);
    d.rect.b = (int16_t)(y + 1);
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* a SRCCOPY BITBLT: bitmap to bitmap (dst_wnd 0) or bitmap to the window */
static void ev_blt(uint16_t dst_wnd, uint16_t dst_bmp, uint16_t src_bmp, int w, int hh)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, dst_wnd, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.screen = (uint8_t)(dst_wnd != 0u);
    d.hbmp = dst_bmp;
    d.src_hbmp = src_bmp;
    d.rop = 0x00CC0020u;
    d.rect.r = (int16_t)w;
    d.rect.b = (int16_t)hh;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* ---- pixels ------------------------------------------------------------------------------------------------ */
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

static PdosSurf g_surf;
static uint8_t g_surf_px[W * H];

static PdosPort test_port(uint8_t bg)
{
    PdosPort p;
    memset(g_surf_px, bg, sizeof g_surf_px);
    memset(&g_surf, 0, sizeof g_surf);
    g_surf.w = W;
    g_surf.h = H;
    g_surf.stride = W;
    g_surf.px = g_surf_px;
    pdos_port_init(&p, &g_surf, 1);
    return p;
}

/* record k's rectangle drawn at (x, y) over bg: the number of pixels that differ from G#32's */
static int shape_bad(const PdosSurf *s, int k, int x, int y, uint8_t bg)
{
    int16_t r[4];
    int c, rr, bad = 0;
    if (!pdos_space_part_rect(k, r)) {
        return -1;
    }
    for (rr = 0; rr < r[3]; rr++) {
        for (c = 0; c < r[2]; c++) {
            uint8_t v = docker_v(r[0] + c, r[1] + rr);
            if (x + c < 0 || x + c >= W || y + rr < 0 || y + rr >= H) {
                continue;
            }
            bad += at_px(s, x + c, y + rr) != (v != 0u ? v : bg);
        }
    }
    return bad;
}

static void setup(void)
{
    memset(g_mem, 0, sizeof g_mem);
    g_unreadable = 0;
    g_no_pic = 0;
    g_nlog = 0;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_prov_rules_clear();
    pdos_replay_set_place(NULL, NULL);
    pdos_space_set_query(&g_xq);
    pdos_space_reset();
    pdos_space_set_log(log_fn, NULL);
    pdos_fx_reset();
    pdos_fx_set_log(log_fn, NULL);
}

/* ---- the listing's rules ------------------------------------------------------------------------------- */
static void test_rules(void)
{
    int16_t r[4];
    int col, row, w, h, i, bad;
    int16_t x, y;
    setup();
    CHECK(pdos_space_part_rect(3, r) && r[0] == RX[3] && r[1] == RY[3] && r[2] == 32 && r[3] == 16,
          "record 3's rectangle from DGROUP:4BE2 + 26 * 3 (x, y, w, h)");
    CHECK(pdos_space_part_rect(9, r) && r[0] == RX[9] && r[2] == 32 && r[3] == 32 &&
              pdos_space_part_mass(9) == MASS[9] && pdos_space_part_mass(0) == MASS[0],
          "record 9's rectangle and the masses at + 16");
    CHECK(!pdos_space_part_rect(10, r) && !pdos_space_part_rect(-1, r) && pdos_space_part_mass(10) == 0,
          "no record outside 0..9");
    CHECK(pdos_space_cell(24 * 3 - 24, 24 * 2 + 20, &col, &row) == 1 && col == 3 && row == 2 &&
              pdos_space_cell(0, 20, &col, &row) == 1 && col == 1 && row == 0,
          "the core's (24 col - 24, 24 row + 20) gives the cell");
    CHECK(pdos_space_cell(25, 20, &col, &row) == 0 && pdos_space_cell(-30, 20, &col, &row) == 0,
          "a position off the grid is not exact");
    pdos_space_cell_xy(3, 2, &x, &y);
    CHECK(x == 32 && y == 40, "DOS's cell position (16 col - 16, 16 row + 8): (32, 40)");
    bad = 0;
    for (i = 0; i < PDOS_SPACE_PARTS; i++) {
        pdos_space_part_cells(i, &w, &h);
        bad += w != ((i == 3 || i >= 6) ? 2 : 1) || h != (i >= 6 ? 2 : 1);
    }
    CHECK(bad == 0, "the sizes in cells: 2 wide for types 3 and 6..9, 2 high for 6..9");
    pdos_space_star_xy(0, 0, &x, &y);
    CHECK(x == 0 && y == 0, "L(0) = 0");
    pdos_space_star_xy(16, 1, &x, &y);
    CHECK(x == 10 && y == 1, "L(16) = 10, L(1) = 1 (floor((10 d + 9) / 16))");
    pdos_space_star_xy(383, 319, &x, &y);
    CHECK(x == 239 && y == 199, "the core's field 384 x 320 to DOS's 240 x 200: L(383) = 239, L(319) = 199");
    CHECK(pdos_space_star_colour(0) == 7u && pdos_space_star_colour(1) == 3u && pdos_space_star_colour(2) == 8u &&
              pdos_space_star_colour(3) == 8u && pdos_space_star_colour(4) == 7u && pdos_space_star_colour(19) == 8u,
          "the star colours by i mod 4: 7, 3, 8, 8 (O18:0C57..0CF1)");
    CHECK(pdos_space_civ_colour(0x10) == 100u && pdos_space_civ_colour(0x17) == 107u &&
              pdos_space_civ_colour(0x0F) == 0x0Fu && pdos_space_civ_colour(0x18) == 0x18u &&
              pdos_space_civ_colour(0) == 0u,
          "civ + 10h is [1946h + 2 civ]; other colours stay");
    CHECK(pdos_space_slots[0].slot == 1u && pdos_space_slots[0].rate == 30u && pdos_space_slots[0].lo == 0xD0u &&
              pdos_space_slots[0].hi == 0xDFu && pdos_space_slots[1].rate == 11u && pdos_space_slots[1].lo == 0xC0u &&
              pdos_space_slots[2].rate == 20u && pdos_space_slots[2].lo == 0xE0u && pdos_space_slots[3].rate == 8u &&
              pdos_space_slots[3].lo == 0x90u && pdos_space_slots[3].hi == 0x9Fu && pdos_space_slots[4].slot == 5u &&
              pdos_space_slots[4].rate == 150u && pdos_space_slots[4].lo == 0x80u && pdos_space_slots[4].hi == 0x81u,
          "the five slots of O18:0000 (1: 30 D0h..DFh, 2: 11 C0h..CFh, 3: 20 E0h..EFh, 4: 8 90h..9Fh, "
          "5: 150 80h..81h)");
    CHECK(pdos_space_launch_hit(243, 190) && pdos_space_launch_hit(319, 199) && !pdos_space_launch_hit(242, 199) &&
              !pdos_space_launch_hit(300, 189),
          "DOS's launch corner: x > F2h and y >= BEh (O18:0B73..0B81)");
    CHECK(pdos_space_launch_key(0x6C) && !pdos_space_launch_key(0x4C) && !pdos_space_launch_key(-1),
          "DOS's launch key: 'l' only (O18:0B83)");
}

/* ---- the drawing helpers ------------------------------------------------------------------------------- */
static void test_draw(void)
{
    PdosPort p;
    setup();
    p = test_port(9u);
    CHECK(pdos_space_shape(&p, 2, 40, 24) == 1 && shape_bad(&g_surf, 2, 40, 24, 9u) == 0 &&
              at_px(&g_surf, 39, 24) == 9u && at_px(&g_surf, 56, 24) == 9u,
          "record 2's G#32 at (40, 24): its 16 x 16 cut, colour 0 transparent, nothing beside it");
    p = test_port(9u);
    CHECK(pdos_space_shape(&p, 9, 300, 180) == 1 && shape_bad(&g_surf, 9, 300, 180, 9u) == 0,
          "a shape over the edge is clipped");
    g_no_pic = 1;
    CHECK(pdos_space_shape(&p, 2, 40, 24) == 0 && pdos_space_diag()->pic_missing == 1u,
          "without DOCKER.PIC: nothing drawn, counted");
    g_no_pic = 0;
    CHECK(pdos_space_shape(&p, 10, 40, 24) == 0 && pdos_space_diag()->pic_missing == 2u, "no record 10");
    p = test_port(9u);
    pdos_space_frame(&p, 3, 2, 2, 1);
    CHECK(at_px(&g_surf, 32, 40) == 12u && at_px(&g_surf, 63, 40) == 12u && at_px(&g_surf, 32, 55) == 12u &&
              at_px(&g_surf, 63, 55) == 12u && at_px(&g_surf, 64, 40) == 9u && at_px(&g_surf, 33, 41) == 9u &&
              count_v(&g_surf, 12u, 0, 0, W, H) == 2 * 32 + 2 * 14,
          "a 2 x 1 frame at cell (3, 2): R:1D05:0A05(32, 40, 31, 15, 12), the outline only");
    p = test_port(9u);
    pdos_space_launch_label(&p);
    CHECK(at_px(&g_surf, 242, 188) == 0u && at_px(&g_surf, 318, 188) == 0u && at_px(&g_surf, 242, 197) == 0u &&
              at_px(&g_surf, 318, 197) == 0u && at_px(&g_surf, 241, 188) == 9u && at_px(&g_surf, 319, 197) == 9u,
          "the LAUNCH box: R:1D05:0A05(242, 188, 76, 9, 0)");
    CHECK(at_px(&g_surf, 256, 190) == 0u && at_px(&g_surf, 263, 192) == 0u && at_px(&g_surf, 255, 190) == 9u,
          "its text at (256, 190) in colour 0 (DGROUP:4D8E's string, here the synthetic \"AB\")");
}

/* ---- T18 ---------------------------------------------------------------------------------------------- */
static void test_t18(void)
{
    PresentRect r;
    PdosProvDos o;
    setup();
    r.l = 0;
    r.t = 72;
    r.r = 48;
    r.b = 96;
    CHECK(pdos_prov_t18(PDOS_PROV_T18_PIC, &r, &o) == 1 && o.how == PDOS_PROV_FILE && o.file == PDOS_F_DOCKER_PIC &&
              o.x == RX[3] && o.y == RY[3] && o.w == 32 && o.h == 16 && o.row == 118u,
          "picture 5581's cut (0, 72) - (48, 96), part 3: DOCKER.PIC's record 3, row T18 (118)");
    r.t = 312;
    r.b = 360;
    CHECK(pdos_prov_t18(PDOS_PROV_T18_PIC, &r, &o) == 1 && o.x == RX[9] && o.w == 32 && o.h == 32,
          "the last cut, part 9");
    r.t = 73;
    r.b = 97;
    CHECK(pdos_prov_t18(PDOS_PROV_T18_PIC, &r, &o) == 0, "a cut that is no part's: no rule");
    r.t = 72;
    r.b = 96;
    CHECK(pdos_prov_t18(0x15CEu, &r, &o) == 0, "another picture: no rule");
}

/* ---- a screen from a synthetic stream ---------------------------------------------------------------- */
static void stars_mem(int dx, int dy)
{
    int i;
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        w16(VA_STAR_X + 2u * (uint32_t)i, (uint16_t)(16 * i + 3 + dx));
        w16(VA_STAR_Y + 2u * (uint32_t)i, (uint16_t)(24 + 13 * i + dy));
    }
}

static void open_screen(int civ, int ticks)
{
    int k;
    for (k = 0; k < PDOS_SPACE_PARTS; k++) {
        w16(VA_PART_TILES + 2u * (uint32_t)k, (uint16_t)(TILE0 + k));
    }
    pin(OBS_P_OpenSpaceshipScreen, RA_ANY);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    pin(OBS_P_GR_PortOpen, RA_OPEN_PORT);
    ev_bitmap(BMP, 512, 320);
    w16(VA_PORT_BMP, BMP);
    pout(OBS_P_GR_PortOpen, RA_OPEN_PORT);
    pout(OBS_P_OpenSpaceshipScreen, RA_ANY);
    argw(0, civ);
    argw(1, ticks);
    argw(2, 1);
    pin(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
}

/* a DrawTile(tile, g_spaceshipPort, x, y) at ra: the module's entry, the tile's bitmap and copy, the exit */
static void draw_tile(uint32_t ra, int k, int x, int y)
{
    argw(0, TILE0 + k);
    argp(1, VA_PORT);
    argw(3, x);
    argw(4, y);
    argw(5, 1);
    pin(OBS_P_DrawTile, ra);
    ev_bitmap(TBMP, 24, 24);
    ev_blt(0u, BMP, TBMP, 24, 24);
    ev_delete(TBMP);
    pout(OBS_P_DrawTile, ra);
}

static void test_screen(void)
{
    PdosMach *m;
    PdosSurf *p0;
    PdosShadow *ps;
    PdosSurf *pss;
    PdosReplayPlaceFn place;
    void *pctx = NULL;
    PdosReplaySite st;
    int i, n, bad;
    int16_t sx, sy, hx, hy;
    uint8_t before;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
        m->dac.v[i][0] = 1u;
    }
    stars_mem(0, 0);

    open_screen(1, -1);
    CHECK(pdos_space_shown() && pdos_space_wnd() == WND && pdos_space_diag()->opens == 1u,
          "OpenSpaceshipScreen's GR_DialogOpen returned with dialog 148: the screen shows (O18:0000)");
    CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 102u && pdos_scene_is_ready(102u) &&
              pdos_scene_is_ready(25u) && pdos_scene_is_ready(78u) && pdos_scene_wants_n(),
          "row 102 on top, rows 102, 78 and 25 ready: the N frame");
    CHECK(count_v(p0, 0u, 0, 0, W, H) == W * H, "page 0 black (O18:0025..0038)");
    CHECK(m->dac.v[200][0] == g_docker.m0[600] && m->dac.v[5][2] == g_docker.m0[17] && pdos_ma()->dac.v[5][0] == 33u,
          "the DAC: DOCKER's 256 entries over the play palette (R:1FA1:04C0); the play palette itself untouched");
    CHECK(logged("space", 102) != 0 && count_logged("space_slot") == 5 && logged("space_slot", 30) != 0 &&
              logged("space_slot", 11) != 0 && logged("space_slot", 20) != 0 && logged("space_slot", 8) != 0 &&
              logged("space_slot", 150) != 0 && count_logged("cycle_setup") == 5 && count_logged("cycle_start") == 5,
          "logged: space (row 102), the five slots' rates, their setup and start at the open");
    before = m->dac.v[0x90][0];
    n = 0;
    for (i = 0x90; i <= 0x9F; i++) {
        n += m->dac.v[i][0] != g_docker.m0[3 * i];
    }
    CHECK(n == 0, "the slots' entries as loaded at the open");
    g_t += 2000000u;
    pdos_space_advance(g_t);
    n = 0;
    for (i = 0x90; i <= 0x9F; i++) {
        n += m->dac.v[i][0] != g_docker.m0[3 * i];
    }
    CHECK(n > 0 && m->dac.v[0x50][0] == g_docker.m0[3 * 0x50] && m->dac.v[0x82][0] == g_docker.m0[3 * 0x82],
          "two seconds on: slot 4's entries (90h..9Fh) have cycled, entries outside the slots not");
    (void)before;

    ev_fill(WND, 0u);
    ev_fill(0u, BMP);
    ps = pdos_shadow_find(PDOS_SK_BITMAP, BMP, PDOS_RS_DOS);
    CHECK(ps != NULL && pdos_shadow_res(ps) == PDOS_RES_LOGICAL && pdos_shadow_surf(ps)->w == W &&
              pdos_shadow_surf(ps)->h == H && pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS) != NULL,
          "the port's bitmap and the window claimed by \"space\" at the logical resolution (320 x 200)");
    CHECK(count_v(p0, 0u, 0, 0, W, H) == W * H && pdos_shadow_unexplained() == 0u,
          "the core's fills: black, nothing unexplained");
    pss = pdos_shadow_surf(ps);
    memset(pss->px, 0, (size_t)pss->stride * (size_t)pss->h);

    /* the place hook: the bar and panel in [1946h + 2 civ], the frame at DOS's grid, another site chained */
    place = pdos_replay_place(&pctx);
    CHECK(place != NULL, "a place hook is registered");
    memset(&st, 0, sizeof st);
    st.id = OBS_P_FillRectLogical;
    st.ra = RA_BAR;
    st.a[2] = 320;
    st.a[3] = 8;
    st.a[4] = 0x11;
    CHECK(place(&st, ps, pctx) == 1 && st.a[4] == 101, "the title bar's civ + 10h (11h) drawn in [1946h + 2] (101)");
    st.ra = RA_PANEL;
    st.a[4] = 0x0F;
    CHECK(place(&st, ps, pctx) == 1 && st.a[4] == 0x0F, "a colour that is no civ's stays");
    st.ra = RA_OTHER;
    st.a[4] = 0x11;
    CHECK(place(&st, ps, pctx) == 1 && st.a[4] == 0x11, "another call site: unchanged, drawn");
    st.ra = RA_BAR;
    CHECK(place(&st, pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS), pctx) == 1 && st.a[4] == 0x11,
          "the bar's site on another shadow: unchanged");

    /* parts and the mass shape at DOS's grid */
    draw_tile(RA_PART, 3, 24 * 2 - 24, 24 * 3 + 20);
    CHECK(shape_bad(pss, 3, 16, 56, 0u) == 0 && pdos_space_diag()->parts == 1u,
          "part 3's DrawTile at device (24, 92), cell (2, 3): DOS's record 3 at (16, 56) (O18:038F..03AF)");
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, TBMP, PDOS_RS_DOS) == NULL && pdos_shadow_unexplained() == 0u,
          "the DrawTile's bitmap declined (no shadow); its copy into the port dropped");
    draw_tile(RA_MASS, 5, 0xE4, 0x8C);
    CHECK(shape_bad(pss, 5, 152, 88, 0u) == 0 && pdos_space_diag()->masses == 1u,
          "the mass shape's DrawTile (1070:0711): record 5 at (152, 88) (O18:051C..052C)");
    argw(0, 0x0999);
    argp(1, VA_PORT);
    pin(OBS_P_DrawTile, RA_PART);
    pout(OBS_P_DrawTile, RA_PART);
    CHECK(pdos_space_diag()->tile_unknown == 1u, "a tile that is no part's: counted, nothing drawn");
    /* an unconnected part's frame: FrameRectDoubleDevice(24, 92, 48, 24) -> the replay's site */
    argw(0, 24);
    argw(1, 92);
    argw(2, 48);
    argw(3, 24);
    pin(OBS_P_FrameRectDoubleDevice, RA_FRAME);
    memset(&st, 0, sizeof st);
    st.id = OBS_P_FrameRectDoubleDevice;
    st.ra = RA_FRAME;
    CHECK(place(&st, ps, pctx) == 0 && at_px(pss, 16, 56) == 12u && at_px(pss, 47, 56) == 12u &&
              at_px(pss, 16, 71) == 12u && at_px(pss, 47, 71) == 12u && pdos_space_diag()->frames == 1u,
          "the frame drawn at DOS's grid, R:1D05:0A05(16, 56, 31, 15, 12), not the replay's (0)");
    pout(OBS_P_FrameRectDoubleDevice, RA_FRAME);

    /* the core's star pixels dropped; the stars at the copy */
    ev_pixel(BMP, 30, 40);
    CHECK(pdos_space_diag()->absorbed >= 1u && at_px(pss, 18, 25) == 0u, "the core's SetPortPixelIndex dropped");
    w16(VA_STAR_X + 2u * 4u, 24);               /* star 4 on a pixel that is not 0 */
    w16(VA_STAR_Y + 2u * 4u, (uint16_t)(92 + 2));
    pdos_space_star_xy(24, 94, &hx, &hy);
    pss->px[(size_t)hy * (size_t)pss->stride + (size_t)hx] = 77u;
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    bad = 0;
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        if (i == 4) {
            continue;
        }
        pdos_space_star_xy((int16_t)(16 * i + 3), (int16_t)(24 + 13 * i), &sx, &sy);
        bad += at_px(pss, sx, sy) != pdos_space_star_colour(i);
    }
    CHECK(bad == 0 && pdos_space_diag()->stars == 19u && pdos_space_diag()->stars_hidden == 1u &&
              pdos_space_diag()->star_frames == 1u && at_px(pss, hx, hy) == 77u,
          "the copy after AnimateSpaceshipStarfield: the 19 stars on black at (L(x), L(y)) in their class colours, "
          "the one over the part not drawn (O18:0CA4)");
    CHECK(pdos_space_waiting() && pdos_space_launch_wnd() == 0u, "the wait follows (frames < 0); no Launch button");
    ev_blt(WND, 0u, BMP, 512, 320);
    CHECK(pdos_space_diag()->copies == 1u && at_px(p0, 16, 56) == at_px(pss, 16, 56) && at_px(p0, 16, 56) == 12u &&
              shape_bad(p0, 3, 16, 56, 0u) > 0 && at_px(p0, 152 + 1, 88 + 1) == at_px(pss, 153, 89),
          "the copy to the window shows the port's shadow on page 0");
    bad = 0;
    for (i = 0; i < W * H; i++) {
        bad += p0->px[(size_t)(i / W) * (size_t)p0->stride + (size_t)(i % W)] !=
               pss->px[(size_t)(i / W) * (size_t)pss->stride + (size_t)(i % W)];
    }
    CHECK(bad == 0, "page 0 is the port's shadow pixel for pixel");
    /* the next frame: the stars move, the old ones are put back to 0 */
    stars_mem(6, 0);
    pin(OBS_P_CopyPortToWindow, RA_COPY2);
    pdos_space_star_xy(3, 24, &sx, &sy);
    CHECK(at_px(pss, sx, sy) == 0u && pdos_space_diag()->star_frames == 2u, "star 0's old point put back to 0");
    pdos_space_star_xy(9, 24, &sx, &sy);
    CHECK(at_px(pss, sx, sy) == 7u, "star 0 at its new point in colour 7");
    pin(OBS_P_CopyPortToWindow, RA_OTHER);
    CHECK(pdos_space_diag()->star_frames == 2u, "a copy at another site moves no star");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    CHECK(!pdos_space_waiting() && pdos_space_shown() && pdos_scene_wants_n(),
          "EvaluateAndShowSpaceship returned: no wait; the screen stays (row 25)");

    /* a second showing with the Launch button */
    argw(0, 1);
    argw(1, -1);
    pin(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    for (i = 0; i < W * H; i++) {
        pss->px[(size_t)(i / W) * (size_t)pss->stride + (size_t)(i % W)] = 9u;
    }
    ev_child(BTN, WND, 0x3E7u);
    CHECK(pdos_space_diag()->labels == 1u && logged("space_launch_label", 0) != 0 && at_px(pss, 242, 188) == 0u &&
              at_px(pss, 256, 190) == 0u && at_px(pss, 241, 188) == 9u,
          "the Launch button's creation (control 999): DOS's LAUNCH label in the port (O18:0AA8..0AD2)");
    ev_child(0x0161u, WND, 0x3E8u);
    CHECK(pdos_space_diag()->labels == 1u, "another child: no label");
    CHECK(pdos_space_launch_wnd() == 0u, "no Launch button for the adapter before the wait");
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    CHECK(pdos_space_waiting() && pdos_space_launch_wnd() == BTN, "in the wait: the Launch button for I-space");
    ev_destroy(BTN);
    ev_fill(0u, BMP);
    CHECK(pdos_space_diag()->erases == 1u && at_px(pss, 242, 188) == 0u && at_px(pss, 241, 188) == 9u &&
              pdos_space_launch_wnd() == 0u,
          "the button destroyed: the core's erase of its place (FillRect 1070:0EE7) dropped, the label kept");
    ev_fill(0u, BMP);
    CHECK(pdos_space_diag()->erases == 1u && count_v(pss, 0u, 0, 0, W, H) == W * H,
          "the next fill is the core's clear again (black)");
    pin(OBS_P_LaunchSpaceship, RA_ANY);
    CHECK(!pdos_space_waiting(), "LaunchSpaceship: the wait is over (its boxes are R boxes)");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);

    /* a timed showing (frames > 0): no wait */
    argw(1, 30);
    pin(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    CHECK(!pdos_space_waiting(), "a timed showing (frames 30): no wait for the adapter");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);

    /* the end (CloseSpaceshipScreen's GR_DialogClose) */
    ev_destroy(WND);
    CHECK(!pdos_space_shown() && pdos_space_wnd() == 0u && pdos_space_diag()->ends == 1u &&
              logged("space_end", PDOS_EXIT_1B44) != 0 && count_logged("cycle_stop") == 5,
          "the window's destruction: the end (O18:016D), the five slots stopped (O18:018A..01A1)");
    CHECK(!pdos_scene_is_ready(102u) && !pdos_scene_is_ready(78u) && pdos_fx_exit_pending() == PDOS_EXIT_1B44,
          "rows 102 and 78 not ready; the exit kind R:0238:1B44 named (decision 3)");
    n = g_nlog;
    g_t += 1000000u;
    pdos_space_advance(g_t);
    CHECK(g_nlog == n, "no slot runs after the end");
}

/* ---- extension D7l2: DOS's star frame O18:0C49 (pure) ----------------------------------------------------------- */
static void test_stars_rule(void)
{
    PdosSpaceStars st;
    PdosPort p;
    PdosRand r, ref;
    int i, bad;
    int16_t y4;
    setup();
    p = test_port(0u);
    memset(&st, 0, sizeof st);
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        st.x[i] = (uint8_t)(10 + 11 * i);
        st.y[i] = (uint8_t)(20 + 3 * i);
    }
    st.x[4] = 0xEEu;                            /* class 0: + 2 reaches F0h, the wrap */
    g_surf_px[(20 + 3 * 5) * W + (10 + 11 * 5 + 1)] = 99u;   /* star 5's next point (class 1: + 1) is drawn on */
    pdos_srand(&r, 1234u);
    ref = r;
    pdos_space_stars_step(&st, &p, &r);
    y4 = (int16_t)(pdos_random(&ref, 0xC0) + 8);
    CHECK(st.x[0] == 12u && st.drawn[0] && at_px(&g_surf, 12, 20) == 7u && st.x[1] == 22u && st.drawn[1] &&
              at_px(&g_surf, 22, 23) == 3u && st.x[2] == 32u && at_px(&g_surf, 32, 26) == 8u && st.x[3] == 43u &&
              at_px(&g_surf, 43, 29) == 8u,
          "the first frame (the count 0, even): class 0 + 2 in colour 7, class 1 + 1 in 3, classes 2 and 3 stay, in 8 "
          "(O18:0C57..0CF1)");
    CHECK(st.x[4] == 1u && st.y[4] == (uint8_t)y4 && st.drawn[4] && at_px(&g_surf, 1, y4) == 7u,
          "a star reaching F0h wraps to x 1 with the row random(C0h) + 8 of the given generator (O18:0C67..0C88)");
    CHECK(st.x[5] == 66u && !st.drawn[5] && at_px(&g_surf, 66, 35) == 99u,
          "a star whose new point is not 0 (G#14) is not drawn and the pixel stays (O18:0CA4, 0CF4)");
    CHECK(st.count == 1u, "the count + 1 (O18:0D47)");
    pdos_space_stars_step(&st, &p, &r);
    CHECK(at_px(&g_surf, 12, 20) == 0u && at_px(&g_surf, 14, 20) == 7u && st.x[2] == 33u &&
              at_px(&g_surf, 32, 26) == 0u && at_px(&g_surf, 33, 26) == 8u && st.x[3] == 44u,
          "the second frame (the count 1, odd): the drawn stars put back to 0, classes 2 and 3 + 1");
    CHECK(at_px(&g_surf, 66, 35) == 99u && st.x[5] == 67u && st.drawn[5] && at_px(&g_surf, 67, 35) == 3u,
          "a star not drawn is not erased: its pixel stays");
    bad = 0;
    for (i = 0; i < W * H; i++) {
        bad += g_surf_px[i] != 0u && g_surf_px[i] != 3u && g_surf_px[i] != 7u && g_surf_px[i] != 8u &&
               g_surf_px[i] != 99u;
    }
    CHECK(bad == 0 && count_v(&g_surf, 7u, 0, 0, W, H) + count_v(&g_surf, 3u, 0, 0, W, H) +
                              count_v(&g_surf, 8u, 0, 0, W, H) == PDOS_SPACE_STARS,
          "twenty points on the page after two frames, nothing else drawn");
}

/* ---- extension D7l2: DOS's motion where the core's stars stand ------------------------------------------------- */
#define FRAME4_US 57100u                        /* four DOS frames: 4 x 17024 / 1193182 s = 57,071 us */

static void test_motion(void)
{
    PdosMach *m;
    PdosSurf *p0, *pss;
    PdosShadow *ps;
    PdosRand ref;
    uint64_t t0;
    uint32_t calls;
    int16_t x0, y0, x1, y1, x2, y2, yw;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    stars_mem(0, 0);
    w16(VA_STAR_X, 381);                        /* star 0 at L(381) = 238: its first step wraps */
    open_screen(1, -1);
    ev_fill(WND, 0u);
    ev_fill(0u, BMP);
    ps = pdos_shadow_find(PDOS_SK_BITMAP, BMP, PDOS_RS_DOS);
    CHECK(ps != NULL, "the port's shadow");
    if (ps == NULL) {
        return;
    }
    pss = pdos_shadow_surf(ps);
    pdos_fx_rand(&ref, "space_stars", 0u);
    yw = (int16_t)(pdos_random(&ref, 0xC0) + 8);
    calls = pdos_rand_calls();
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    t0 = g_t;
    CHECK(logged("space_stars", 4) != 0 && pdos_fx_count("space_stars") == 1u && pdos_space_diag()->star_moves == 0u,
          "the showing's first copy in the wait before the launch: DOS's motion starts, every 4 frames "
          "(O18:0AF3..0B18; logged space_stars 4)");
    ev_blt(WND, 0u, BMP, 512, 320);
    pdos_space_star_xy(381, 24, &x0, &y0);
    pdos_space_star_xy(16 + 3, 24 + 13, &x1, &y1);
    pdos_space_star_xy(32 + 3, 24 + 26, &x2, &y2);
    CHECK(x0 == 238 && at_px(pss, x0, y0) == 7u && at_px(p0, x0, y0) == 7u && at_px(p0, x1, y1) == 3u,
          "the core's stars shown at their DOS points");
    pdos_space_advance(t0 + FRAME4_US - 2000u);
    CHECK(pdos_space_diag()->star_moves == 0u, "nothing moves before the fourth frame");
    pdos_space_advance(t0 + FRAME4_US);
    CHECK(pdos_space_diag()->star_moves == 1u && at_px(pss, x0, y0) == 0u && at_px(p0, x0, y0) == 0u &&
              at_px(pss, 1, yw) == 7u && at_px(p0, 1, yw) == 7u,
          "the fourth frame: star 0 wraps to (1, %d) (the row from effect \"space_stars\"'s generator, instance 0), "
          "its old point back to 0, on the port's shadow and page 0", (int)yw);
    CHECK(at_px(pss, x1, y1) == 0u && at_px(pss, x1 + 1, y1) == 3u && at_px(p0, x1 + 1, y1) == 3u &&
              at_px(p0, x2, y2) == 8u,
          "star 1 (class 1) one pixel right; star 2 (class 2, the count even) where it was");
    pdos_space_advance(t0 + 2u * FRAME4_US);
    CHECK(pdos_space_diag()->star_moves == 2u && at_px(p0, x2, y2) == 0u && at_px(p0, x2 + 1, y2) == 8u &&
              at_px(pss, x2 + 1, y2) == 8u,
          "the eighth frame (the count odd): star 2 one pixel right");
    CHECK(pdos_rand_calls() - calls == 2u,
          "the generator: its seed for the instance and one draw, the wrapped star's row (R:1DC4:005D)");
    g_t = t0 + 2u * FRAME4_US + 1000u;
    stars_mem(6, 0);
    pin(OBS_P_CopyPortToWindow, RA_COPY2);
    ev_blt(WND, 0u, BMP, 512, 320);
    CHECK(at_px(pss, x1 + 2, y1) == 0u && at_px(pss, 3, yw) == 0u && at_px(p0, 3, yw) == 0u &&
              pdos_space_diag()->star_frames == 2u,
          "the core's next star frame (1070:0E88): the moved stars put back to 0, the core's stars drawn");
    pdos_space_advance(g_t + 10u * FRAME4_US);
    CHECK(pdos_space_diag()->star_moves == 2u, "and DOS's motion stopped there");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);

    /* after the launch: the core's own wait moves the stars, no motion of DOS's; a timed showing every 2 frames */
    w16(VA_SHIP_FLAGS, 0x0002u);                /* civ 1 launched */
    argw(0, 1);
    argw(1, -1);
    pin(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    pdos_space_advance(g_t + 3u * FRAME4_US);
    CHECK(pdos_fx_count("space_stars") == 1u && pdos_space_diag()->star_moves == 2u,
          "the wait after the launch: the core moves the stars (1070:0E59..0E88), no motion of DOS's");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    argw(1, 30);
    pin(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    t0 = g_t;
    CHECK(logged("space_stars", 2) != 0 && pdos_fx_count("space_stars") == 2u,
          "a timed showing after the launch: DOS's motion every 2 frames (O18:0B0F), the effect's instance 1");
    pdos_space_advance(t0 + FRAME4_US);
    CHECK(pdos_space_diag()->star_moves == 4u, "two steps in four frames");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    pdos_space_advance(t0 + 10u * FRAME4_US);
    CHECK(pdos_space_diag()->star_moves == 4u, "EvaluateAndShowSpaceship returned: the motion stopped");
    w16(VA_SHIP_FLAGS, 0u);
    argw(1, 30);
    pin(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    CHECK(count_logged("space_stars") == 3 && pdos_fx_count("space_stars") == 3u,
          "a timed showing before the launch: every 4 frames");
    ev_destroy(WND);
    pdos_space_advance(g_t + 10u * FRAME4_US);
    CHECK(!pdos_space_shown() && pdos_space_diag()->star_moves == 4u, "the screen's end stops the motion");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
}

/* World > Spaceships (row 78) and a ProcessCity row held; a state that cannot be read */
static void test_opener(void)
{
    setup();
    pin(OBS_P_ShowSpaceshipOfChosenNation, RA_ANY);
    open_screen(2, -1);
    CHECK(pdos_space_shown() && logged("space", 78) != 0 && pdos_scene_is_ready(78u),
          "from World > Spaceships: logged with row 78, which is ready");
    ev_destroy(WND);
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    pout(OBS_P_ShowSpaceshipOfChosenNation, RA_ANY);
    CHECK(!pdos_space_shown() && !pdos_scene_is_ready(78u), "its end");

    setup();
    pin(OBS_P_ProcessCity, RA_ANY);
    CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 97u, "ProcessCity's row 97 on the stack");
    open_screen(1, -1);
    CHECK(pdos_scene_is_ready(97u) && pdos_space_diag()->holds97 == 1u,
          "the screen inside ProcessCity: row 97 held ready (the turn's boxes over the spaceship)");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    ev_destroy(WND);
    CHECK(!pdos_space_shown(), "the end");
    pout(OBS_P_ProcessCity, RA_ANY);

    setup();
    open_screen(1, -1);
    g_unreadable = 1;
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    CHECK(pdos_space_diag()->unread >= 1u && pdos_space_diag()->stars == 0u,
          "the stars unreadable: counted, none drawn");
    g_unreadable = 0;
    ev_destroy(WND);
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    CHECK(!pdos_space_shown() && strncmp(pdos_space_diag_line(), "space opens 1 ends 1", 20) == 0,
          "the diag line: \"%s\"", pdos_space_diag_line());
}

/* ---- OPT-GFX-EGA-06: the spaceship screen on the EGA driver -------------------------------------------- */
static uint8_t e0_of(uint8_t c)
{
    return (uint8_t)((c * 23u + 5u) & 0xFFu);
}

static void docker_e0(int on)
{
    int c;
    g_docker.has_e0 = (uint8_t)on;
    g_docker.e0_first = 0u;
    g_docker.e0_last = 255u;
    g_docker.e0_n = on ? 256u : 0u;
    for (c = 0; c < 256; c++) {
        g_docker.e0[c] = on ? e0_of((uint8_t)c) : 0u;
    }
}

/* the EGA colour E#19 writes for index v at (x, y): the pair's high nibble at even x + y (EGA-DRIVER.md 4.1) */
static uint8_t ega_px(uint8_t v, int x, int y)
{
    uint8_t e = g_docker.e0[v];
    return ((x + y) & 1) == 0 ? (uint8_t)(e >> 4) : (uint8_t)(e & 15u);
}

/* shape_bad on EGA: the cut holds page 1's EGA colours (DOCKER at (0, 0) through its E0 table), EGA 0 transparent */
static int shape_bad_ega(const PdosSurf *s, int k, int x, int y, uint8_t bg)
{
    int16_t r[4];
    int c, rr, bad = 0;
    if (!pdos_space_part_rect(k, r)) {
        return -1;
    }
    for (rr = 0; rr < r[3]; rr++) {
        for (c = 0; c < r[2]; c++) {
            uint8_t e = ega_px(docker_v(r[0] + c, r[1] + rr), r[0] + c, r[1] + rr);
            if (x + c < 0 || x + c >= W || y + rr < 0 || y + rr >= H) {
                continue;
            }
            bad += at_px(s, x + c, y + rr) != (e != 0u ? e : bg);
        }
    }
    return bad;
}

static void test_ega(void)
{
    PdosPort p;
    PdosMach *m;
    PdosSurf *p0, *pss;
    PdosShadow *ps;
    int i, n;
    docker_e0(1);
    setup();
    pdos_ega_select(1);                              /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    p = test_port(9u);
    g_surf.drv = 1u;
    CHECK(pdos_space_shape(&p, 2, 40, 24) == 1 && shape_bad_ega(&g_surf, 2, 40, 24, 9u) == 0 &&
              shape_bad(&g_surf, 2, 40, 24, 9u) > 0,
          "EGA: record 2's G#32 at (40, 24) from page 1's EGA colours (DOCKER's E0 table at the picture's place)");
    p = test_port(9u);
    CHECK(pdos_space_shape(&p, 2, 40, 24) == 1 && shape_bad(&g_surf, 2, 40, 24, 9u) == 0,
          "a surface that follows no driver: the indices as they are");

    setup();
    pdos_ega_select(1);
    m = pdos_mn();
    p0 = &m->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
        m->dac.v[i][0] = 1u;
    }
    stars_mem(0, 0);
    open_screen(1, -1);
    CHECK(pdos_space_shown() && count_v(p0, 0u, 0, 0, W, H) == W * H && m->dac.v[200][0] == 33u &&
              m->dac.v[0x90][0] == 33u,
          "EGA: page 0 black, the DAC the play palette's (E#28 ignores DOCKER's M0)");
    CHECK(count_logged("cycle_setup") == 5 && count_logged("cycle_start") == 0 && pdos_space_diag()->ega_slots == 1u,
          "EGA: the five slots set up, none started (O18:0148 jumps over the starts)");
    g_t += 2000000u;
    pdos_space_advance(g_t);
    n = 0;
    for (i = 0x90; i <= 0x9F; i++) {
        n += m->dac.v[i][0] != 33u;
    }
    CHECK(n == 0, "EGA: two seconds on: nothing cycled");
    ev_fill(WND, 0u);
    ev_fill(0u, BMP);
    ps = pdos_shadow_find(PDOS_SK_BITMAP, BMP, PDOS_RS_DOS);
    pss = ps != NULL ? pdos_shadow_surf(ps) : NULL;
    CHECK(pss != NULL && pss->drv == 1u, "the port's DOS shadow follows the program's driver");
    if (pss != NULL) {
        memset(pss->px, 0, (size_t)pss->stride * (size_t)pss->h);
        draw_tile(RA_PART, 3, 24 * 2 - 24, 24 * 3 + 20);
        CHECK(shape_bad_ega(pss, 3, 16, 56, 0u) == 0 && pdos_space_diag()->parts == 1u,
              "EGA: part 3 at DOS's grid (16, 56) in page 1's EGA colours");
    }
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    ev_destroy(WND);
    CHECK(!pdos_space_shown() && pdos_space_diag()->ends == 1u && count_logged("cycle_stop") == 0 &&
              pdos_fx_exit_pending() == PDOS_EXIT_1B44 && strstr(pdos_space_diag_line(), " ega_slots 1") != NULL,
          "EGA: the end without stops (O18:0183); the diag line: \"%s\"", pdos_space_diag_line());
    docker_e0(0);
}

/* ---- OPT-GFX-PC98-06: the PC-98's spaceship screen (docs/pc98-graphics-record.md 4.17; no PC-98 file here: the
 * rules, the helpers on a surface of k 2 and the screen on the PC-98 driver's machine) ---------------------------- */
static PdosSurf g_surf98;
static uint8_t g_surf98_px[4 * W * H];

static PdosPort test_port98(uint8_t bg)
{
    PdosPort p;
    memset(g_surf98_px, bg, sizeof g_surf98_px);
    memset(&g_surf98, 0, sizeof g_surf98);
    g_surf98.w = 2 * W;
    g_surf98.h = 2 * H;
    g_surf98.stride = 2 * W;
    g_surf98.px = g_surf98_px;
    g_surf98.k = 2u;
    pdos_port_init(&p, &g_surf98, 2);
    return p;
}

/* the pixel of each drawn star of `st` on s (k 2): its colour at (2x, 2y), its block's other three pixels 0 */
static int stars98_bad(const PdosSurf *s, const PdosSpaceStars *st)
{
    int i, bad = 0;
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        int x = 2 * st->x[i], y = 2 * st->y[i];
        if (!st->drawn[i]) {
            continue;
        }
        bad += at_px(s, x, y) != pdos_space_star_colour(i) || at_px(s, x + 1, y) != 0u || at_px(s, x, y + 1) != 0u ||
               at_px(s, x + 1, y + 1) != 0u;
    }
    return bad;
}

static void test_p98(void)
{
    static const uint8_t civ[8] = {4u, 13u, 7u, 9u, 5u, 6u, 14u, 2u};
    PdosSpaceStars st;
    PdosPort p;
    PdosRand r;
    PdosMach *m;
    PdosSurf *p0, *pss, *wss;
    PdosShadow *ps;
    PdosReplayPlaceFn place;
    void *pctx = NULL;
    PdosReplaySite site;
    uint8_t rgb[3], dac4[16][3];
    int32_t px, py;
    int16_t sx, sy;
    int i, bad, drawn;

    bad = 0;
    for (i = 0; i < 8; i++) {
        bad += pdos_space_civ_colour98(i) != civ[i];
    }
    CHECK(bad == 0 && pdos_space_civ_colour98(-1) == 0u && pdos_space_civ_colour98(8) == 0u,
          "PC-98: the civ colours D:1A2A {4, 13, 7, 9, 5, 6, 14, 2} for civs 0..7, 0 outside");
    pdos_space_pal98(12, rgb);
    CHECK(rgb[0] == 10u && rgb[1] == 0u && rgb[2] == 0u, "PC-98: D:4B5C's 12 is (10, 0, 0), the frames' red");
    pdos_space_pal98(13, rgb);
    CHECK(rgb[0] == 15u && rgb[1] == 15u && rgb[2] == 15u, "PC-98: D:4B5C's 13 is white (the boxes' bar)");
    pdos_space_pal98(16, rgb);
    CHECK(rgb[0] == 0u && rgb[1] == 0u && rgb[2] == 0u, "PC-98: no entry 16");
    pdos_space_star_px98(0, 8, &px, &py);
    CHECK(px == 0 && py == 16, "PC-98: a star at DOS (0, 8) is the pixel (0, 16) (OVL18 0BBE: (2x, 2y + 16))");
    pdos_space_star_px98(239, 199, &px, &py);
    CHECK(px == 478 && py == 398, "PC-98: DOS (239, 199) is (478, 398)");

    /* DOS's star frame on a surface of k 2: single pixels */
    setup();
    p = test_port98(0u);
    memset(&st, 0, sizeof st);
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        st.x[i] = (uint8_t)(10 + 11 * i);
        st.y[i] = (uint8_t)(20 + 3 * i);
    }
    g_surf98_px[(size_t)(2 * 35) * (size_t)(2 * W) + (size_t)(2 * 66)] = 99u;   /* star 5's next pixel drawn on */
    pdos_srand(&r, 1234u);
    pdos_space_stars_step(&st, &p, &r);
    drawn = 0;
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        drawn += st.drawn[i] != 0u;
    }
    CHECK(stars98_bad(&g_surf98, &st) == 0 && drawn == 19 &&
              count_v(&g_surf98, 0u, 0, 0, 2 * W, 2 * H) == 4 * W * H - 20,
          "PC-98: each star one pixel (2x, 2y) in its class colour, its block's three others 0 (OVL18 0BBE)");
    CHECK(!st.drawn[5] && at_px(&g_surf98, 132, 70) == 99u && at_px(&g_surf98, 133, 70) == 0u,
          "PC-98: a star whose pixel is not 0 is not drawn (OVL18 0BBE: GetPixel)");
    pdos_space_stars_step(&st, &p, &r);
    CHECK(at_px(&g_surf98, 24, 40) == 0u && st.x[0] == 14u && at_px(&g_surf98, 28, 40) == 7u &&
              stars98_bad(&g_surf98, &st) == 0,
          "PC-98: the next frame erases the one pixel and draws the next");

    /* the frame and the LAUNCH label, one PC-98 pixel wide */
    p = test_port98(0u);
    pdos_space_frame98(&p, 2, 3, 2, 1);
    CHECK(at_px(&g_surf98, 32, 112) == 12u && at_px(&g_surf98, 95, 112) == 12u && at_px(&g_surf98, 32, 143) == 12u &&
              at_px(&g_surf98, 95, 143) == 12u && at_px(&g_surf98, 33, 113) == 0u && at_px(&g_surf98, 31, 112) == 0u &&
              at_px(&g_surf98, 96, 143) == 0u && count_v(&g_surf98, 12u, 0, 0, 2 * W, 2 * H) == 2 * 64 + 2 * 30,
          "PC-98: an unconnected part's frame at cell (2, 3), 2 x 1: DrawRect(32, 112, 63, 31, 12), one pixel wide");
    p = test_port98(13u);
    pdos_space_launch_label98(&p);
    CHECK(at_px(&g_surf98, 484, 376) == 0u && at_px(&g_surf98, 636, 376) == 0u && at_px(&g_surf98, 484, 394) == 0u &&
              at_px(&g_surf98, 636, 394) == 0u && at_px(&g_surf98, 483, 376) == 13u &&
              at_px(&g_surf98, 637, 394) == 13u && at_px(&g_surf98, 485, 377) == 13u &&
              count_v(&g_surf98, 0u, 512, 380, 636, 394) > 0,
          "PC-98: LAUNCH: DOS's label at (512, 380) and DrawRect(484, 376, 152, 18, 0)");
    CHECK(pdos_space_shape98(&p, 3, 16, 56) == 0 && pdos_space_diag()->pic_missing == 1u,
          "PC-98: without DOCKER.SPC no part is drawn (counted)");

    /* the screen on the PC-98 driver's machine */
    setup();
    m = pdos_mn();
    pdos_mach_set_p98(m, 1);
    pdos_ega_select(1);                              /* as pdos_profile.c: the PC-98 driver's machines not on VGA */
    p0 = &m->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
        m->dac.v[i][0] = 1u;
    }
    stars_mem(0, 0);
    open_screen(1, -1);
    pdos_p98_rgb4_of_dac(&m->dac, dac4);
    bad = 0;
    for (i = 0; i < 16; i++) {
        pdos_space_pal98(i, rgb);
        bad += memcmp(rgb, dac4[i], 3u) != 0;
    }
    CHECK(pdos_space_shown() && bad == 0 && m->dac.v[16][0] == 33u && m->dac.v[200][0] == 33u &&
              pdos_space_diag()->pic_missing == 0u,
          "PC-98: the open: D:4B5C in the DAC's 0..15 (OVL18 0000), the play palette above, no DOCKER.PIC");
    CHECK(count_logged("cycle_setup") == 5 && count_logged("cycle_start") == 0,
          "PC-98: the five slots set up, none started (OVL18 0000: [BEF0] 0)");
    CHECK(count_v(p0, 0u, 0, 0, 2 * W, 2 * H) == 4 * W * H, "PC-98: page 0 (640 x 400) black");
    CHECK(pdos_space_words98() == (int)PDOS_P98W_SPACE && pdos_menubox_p98_word(PDOS_P98W_SPACE, 1) ==
                                                              PDOS_P98_MAP_DAC + 13u &&
              pdos_menubox_p98_word(PDOS_P98W_SPACE, 0) == PDOS_P98_MAP_DAC + 2u,
          "PC-98: the boxes over the screen in OVL18 0F40's words (the bar 13)");
    ev_fill(WND, 0u);
    ev_fill(0u, BMP);
    ps = pdos_shadow_find(PDOS_SK_BITMAP, BMP, PDOS_RS_DOS);
    pss = ps != NULL ? pdos_shadow_surf(ps) : NULL;
    wss = pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS) != NULL
              ? pdos_shadow_surf(pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS))
              : NULL;
    CHECK(pss != NULL && wss != NULL && pss->k == 2u && pss->w == 2 * W && pss->h == 2 * H && wss->k == 2u &&
              wss->w == 2 * W && count_v(p0, 0u, 0, 0, 2 * W, 2 * H) == 4 * W * H,
          "PC-98: the port's and the window's shadows of two pixels a DOS pixel (640 x 400); the fills black");
    if (pss == NULL || wss == NULL) {
        pdos_mach_set_p98(m, 0);
        return;
    }
    memset(pss->px, 0, (size_t)pss->stride * (size_t)pss->h);
    place = pdos_replay_place(&pctx);
    memset(&site, 0, sizeof site);
    site.id = OBS_P_FillRectLogical;
    site.ra = RA_BAR;
    site.a[4] = 0x11;
    CHECK(place(&site, ps, pctx) == 1 && site.a[4] == 13, "PC-98: the title bar's civ 1 in D:1A2A[1] (13)");
    site.ra = RA_LINE1;
    site.a[4] = 0x11;
    CHECK(place(&site, ps, pctx) == 0 && at_px(pss, 0, 16) == 13u && at_px(pss, 0, 399) == 13u &&
              at_px(pss, 1, 16) == 0u && at_px(pss, 0, 15) == 0u,
          "PC-98: the left line (0, 16)-(0, 399), one pixel wide, instead of the replay's");
    site.ra = RA_LINE2;
    CHECK(place(&site, ps, pctx) == 0 && at_px(pss, 480, 399) == 13u && at_px(pss, 481, 399) == 0u &&
              at_px(pss, 240, 398) == 0u && pdos_space_diag()->lines98 == 2u,
          "PC-98: the bottom line (0, 399)-(480, 399), one pixel wide");
    argw(0, 24);
    argw(1, 92);
    argw(2, 48);
    argw(3, 24);
    pin(OBS_P_FrameRectDoubleDevice, RA_FRAME);
    memset(&site, 0, sizeof site);
    site.id = OBS_P_FrameRectDoubleDevice;
    site.ra = RA_FRAME;
    CHECK(place(&site, ps, pctx) == 0 && at_px(pss, 32, 112) == 12u && at_px(pss, 95, 143) == 12u &&
              at_px(pss, 96, 143) == 0u && pdos_space_diag()->frames == 1u,
          "PC-98: the unconnected frame at cell (2, 3): DrawRect(32, 112, 63, 31, 12)");
    pout(OBS_P_FrameRectDoubleDevice, RA_FRAME);
    draw_tile(RA_PART, 3, 24 * 2 - 24, 24 * 3 + 20);
    CHECK(pdos_space_diag()->parts == 0u && pdos_space_diag()->pic_missing == 1u,
          "PC-98: a part's DrawTile without DOCKER.SPC: nothing drawn, counted (not DOS's picture)");
    /* the stars at the copy: single pixels, then the port copied to the window and page 0 pixel for pixel */
    pin(OBS_P_CopyPortToWindow, RA_COPY1);
    bad = 0;
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        pdos_space_star_xy((int16_t)(16 * i + 3), (int16_t)(24 + 13 * i), &sx, &sy);
        bad += at_px(pss, 2 * sx, 2 * sy) != pdos_space_star_colour(i) || at_px(pss, 2 * sx + 1, 2 * sy) != 0u ||
               at_px(pss, 2 * sx, 2 * sy + 1) != 0u;
    }
    CHECK(bad == 0 && pdos_space_diag()->stars == 20u, "PC-98: the core's 20 stars, each the pixel (2x, 2y)");
    ev_blt(WND, 0u, BMP, 512, 320);
    bad = 0;
    for (i = 0; i < 4 * W * H; i++) {
        bad += p0->px[(size_t)(i / (2 * W)) * (size_t)p0->stride + (size_t)(i % (2 * W))] !=
               pss->px[(size_t)(i / (2 * W)) * (size_t)pss->stride + (size_t)(i % (2 * W))];
    }
    CHECK(bad == 0 && at_px(p0, 480, 399) == 13u && at_px(p0, 481, 399) == 0u && at_px(p0, 95, 143) == 12u,
          "PC-98: the copy shows the port's shadow on page 0 pixel for pixel (the one-pixel lines and stars kept)");
    /* the Launch button */
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    argw(0, 1);
    argw(1, -1);
    pin(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    memset(pss->px, 9, (size_t)pss->stride * (size_t)pss->h);
    ev_child(BTN, WND, 0x3E7u);
    CHECK(pdos_space_diag()->labels == 1u && at_px(pss, 484, 376) == 0u && at_px(pss, 636, 394) == 0u &&
              at_px(pss, 483, 376) == 9u,
          "PC-98: the Launch button: the label with DrawRect(484, 376, 152, 18, 0)");
    pout(OBS_P_EvaluateAndShowSpaceship, RA_ANY);
    ev_destroy(WND);
    CHECK(!pdos_space_shown() && pdos_space_diag()->ends == 1u && logged("space_end", PDOS_EXIT_NONE) != 0 &&
              pdos_space_words98() == 0 && strstr(pdos_space_diag_line(), " lines98 2") != NULL,
          "PC-98: the end without a fade (OVL18 0150: the play palette at once); the diag line: \"%s\"",
          pdos_space_diag_line());
    pdos_mach_set_p98(m, 0);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_font();
    build_pics();
    CHECK(pdos_font_parse(g_font, sizeof g_font, &g_set) == PDOS_D_OK, "the synthetic font parses");
    pdos_glyph_fonts(&g_set);
    test_rules();
    test_draw();
    test_t18();
    test_screen();
    test_stars_rule();
    test_motion();
    test_opener();
    test_ega();                         /* OPT-GFX-EGA-06 */
    test_p98();                         /* OPT-GFX-PC98-06 */
    pdos_space_set_log(NULL, NULL);
    pdos_space_set_query(NULL);
    pdos_fx_set_log(NULL, NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    pdos_prov_rules_clear();
    pdos_replay_set_place(NULL, NULL);
    pdos_glyph_fonts(NULL);
    return pdos_check_finish("test_pdos_space");
}
