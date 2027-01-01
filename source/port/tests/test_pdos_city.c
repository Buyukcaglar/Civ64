/*
 * test_pdos_city.c - the DOS city screen of extension D7d (present/dos/pdos_scn_city.c; docs/verify/BRIEF-d7.md unit
 * D7d, ruling 4's accepted alternative and its three conditions; draft B 6.3, 7.5, 9.2; draft C C.9, C.12.7 I-city):
 *   - the pure parts: the production box's K (R:0D12:3D54..3D82), the yield icons' spacing (R:0D12:692D), the
 *     citizens' pitch (R:0D12:6ED4), and the core's logical points of the 5x5 map, the units' cells and the list rows
 *     checked against the core's own formulas (CityScreenWndProc's grid, the units' cells, the list's rows);
 *   - a session from a synthetic stream through the scene engine, the shadow engine and the module (pdos_profile.c's
 *     order): ProcessCity(city, 1) starts it (rows 97 and 25 ready, the N frame, page 0 black, the play palette),
 *     the city window (dialog 148) and the two port bitmaps (named at their creation inside GR_PortOpen) are the owner
 *     `city`'s, every drawing on them is absorbed (the row-14 case: the window's fill), the copy into the window
 *     renders the DOS screen from the state (the header panel, the 5x5 map at R:0D12:03BA's places with an unseen
 *     square skipped and the colour-12 outlines of squares other cities work, the panel texture from page 2, the EXIT
 *     button in R:0D12:71BF's colours), the replay muted on its shadows;
 *   - condition 2: the self-check's counters 0 when the core's totals equal the transcription's (food, shields, trade,
 *     happy, unhappy), and a counted mismatch when one differs (the failing check of ext_adapt's d7d pair);
 *   - the CHANGE blink (R:0D12:49EF / 4A16): 9 -> 14 at once, back 10 frames later;
 *   - the dynamic readiness: a scene over it (ShowCityView's row 88) hides it, its pop renders it again; a
 *     recomputation ProcessCity(city, -1) keeps it shown;
 *   - input (I-city, R:0D12:4A4E..5CCF): keys ('A' as 'a', the action keys, Escape for any other, the keypad digits),
 *     the presses (the tabs, BUY, CHANGE with either button, RENAME, the citizens' message, a map square or '#', a
 *     sale as the core's list click, refused while the list is scrolled), the cursors 's' and 'p' (their Return as
 *     the list's or the square's click, their Escape), the pointer hidden in a cursor, a foreign city;
 *   - the end at the window's destruction: rows back, the exit kind (none; R:0238:1B44 after the city view), the steps
 *     logged, the diag line.
 * The emulated memory is a table of the test's own, the map module's hooks and every query are injected: no emulation
 * runs, no DOS byte is held (the texts are synthetic).
 * Usage: test_pdos_city <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_clock.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_city.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_tl.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define SRCCOPY 0x00CC0020u

/* the core's globals the module reads (pdos_scn_city.c) */
#define VA_PANEL 0x12500002u
#define VA_RADIUS_DX 0x12580000u
#define VA_RADIUS_DY 0x12600000u
#define VA_SCROLL_UP_OFF 0x12600030u
#define VA_SCRATCH 0x126000AEu
#define VA_SHIP 0x12D000B6u
#define VA_NAMES 0x12D804DAu
#define VA_CAPITAL_X 0x12D8391Eu
#define VA_WONDER_CITY 0x12D8393Eu
#define VA_GOVERNMENT 0x12D83B8Au
#define VA_RULES 0x12D83E9Cu
#define VA_CITY_COUNT 0x12D83EFEu
#define VA_DIFFICULTY 0x12D842F6u
#define VA_YEAR 0x12D842FAu
#define VA_HUMAN 0x12D84300u
#define VA_WONDER_OBS 0x12C00000u
#define VA_TERRAIN 0x142017D4u
#define VA_IMPR_TYPES 0x14201924u
#define VA_CITIES 0x142054FCu
#define VA_UNITS 0x142062FCu

/* the call sites (return addresses) ProcessCity's session watches (core/seg007_1030_p1.c) */
#define RA_CALLER 0x10500123u
#define RA_RECOMPUTE 0x10305E00u
#define RA_OPEN_DLG 0x103000F8u
#define RA_SCREEN_PORT 0x103001A0u
#define RA_OVERLAY_PORT 0x103001C8u
#define RA_VIEW 0x10305EBAu

/* the test's own far pointers and handles */
#define ARGS 0x30000100u
#define PORT_SCR 0x32000100u
#define PORT_OVL 0x32000200u
#define WND 0x0C48u
#define BMP_SCR 0x0B10u
#define BMP_OVL 0x0B20u

#define CITY 3
#define OTHER 5
#define CX 40
#define CY 25
#define OWNER 1

/* ---- the emulated memory ------------------------------------------------------------------------------- */
#define NSEG 10
static const uint16_t g_sel[NSEG] = {0x1250u, 0x1258u, 0x1260u, 0x12B8u, 0x12C0u, 0x12D0u, 0x12D8u, 0x1420u,
                                     0x3000u, 0x3200u};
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

static void w8(uint32_t vptr, uint8_t v)
{
    seg_of(vptr)[vptr & 0xFFFFu] = v;
}

static void w16(uint32_t vptr, uint16_t v)
{
    w8(vptr, (uint8_t)(v & 0xFFu));
    w8(vptr + 1u, (uint8_t)(v >> 8));
}

static void w32(uint32_t vptr, uint32_t v)
{
    w16(vptr, (uint16_t)(v & 0xFFFFu));
    w16(vptr + 2u, (uint16_t)(v >> 16));
}

static void argw(unsigned i, int v)
{
    w16(ARGS + 2u * i, (uint16_t)(int16_t)v);
}

static void argp(unsigned i, uint32_t vptr)
{
    w32(ARGS + 2u * i, vptr);
}

static uint32_t city_at(int c)
{
    return VA_CITIES + 28u * (uint32_t)c;
}

/* the core's totals at 1260:00AE..00E3 (offsets from VA_SCRATCH) */
static void scratch(unsigned off, int v)
{
    w16(VA_SCRATCH + off, (uint16_t)(int16_t)v);
}

static const int8_t RDX[21] = {0, 1, 1, 1, 0, -1, -1, -1, 0, 2, 0, -2, 1, 2, 2, 1, -1, -2, -2, -1, 0};
static const int8_t RDY[21] = {-1, -1, 0, 1, 1, 1, 0, -1, -2, 0, 2, 0, -2, -1, 1, 2, 2, 1, -1, -2, 0};

/* a human city of size 3 at (40, 25) working its centre, (0, -1) and (1, -1) on terrain 5 (2 food, 1 shield, 1
 * trade: 6, 3, 3); building Palace while it holds one (the CHANGE blink); a foreign city at (42, 25) works (-1, 1)
 * of it, (41, 26): (1, 1) and (2, 0) of the session's city are blocked */
static void set_state(void)
{
    int i;
    memset(g_mem, 0, sizeof g_mem);
    for (i = 0; i < 128; i++) {
        w8(city_at(i) + 6u, 0xFFu);
    }
    for (i = 0; i < 21; i++) {
        w16(VA_RADIUS_DX + 2u * (uint32_t)i, (uint16_t)(int16_t)RDX[i]);
        w16(VA_RADIUS_DY + 2u * (uint32_t)i, (uint16_t)(int16_t)RDY[i]);
    }
    for (i = 0; i < 22; i++) {
        w16(VA_WONDER_CITY + 2u * (uint32_t)i, 0xFFFFu);
        w16(VA_WONDER_OBS + 2u * (uint32_t)i, 0x7Fu);
    }
    for (i = 0; i < 8 * 128; i++) {
        w8(VA_UNITS + 12u * (uint32_t)i + 3u, 0xFFu);   /* no unit */
    }
    /* terrain 5: food 2, shields 1, trade 1 */
    w8(VA_TERRAIN + 8u * 5u + 2u, 2u);
    w8(VA_TERRAIN + 8u * 5u + 3u, 1u);
    w8(VA_TERRAIN + 8u * 5u + 4u, 1u);
    w16(VA_IMPR_TYPES + 6u * 1u, 20u);                 /* Palace's cost */
    /* the session's city */
    w32(city_at(CITY), 0x00000001u);                   /* Palace built */
    w8(city_at(CITY) + 4u, CX);
    w8(city_at(CITY) + 5u, CY);
    w8(city_at(CITY) + 6u, 0u);
    w8(city_at(CITY) + 7u, 3u);
    w8(city_at(CITY) + 9u, 0xFFu);                     /* production -1: Palace */
    w8(city_at(CITY) + 0x0Bu, OWNER);
    w16(city_at(CITY) + 0x0Cu, 5u);
    w16(city_at(CITY) + 0x0Eu, 4u);
    w32(city_at(CITY) + 0x10u, (1ul << 20) | 3ul);     /* the centre, k0, k1; no specialist */
    w8(city_at(CITY) + 0x16u, 3u);
    w8(city_at(CITY) + 0x17u, 0xFFu);
    w8(city_at(CITY) + 0x18u, 0xFFu);
    w8(city_at(CITY) + 0x19u, 0xFFu);
    w8(city_at(CITY) + 0x1Au, 0xFFu);
    w8(city_at(CITY) + 0x1Bu, 0xFFu);
    memcpy(seg_of(VA_NAMES) + ((VA_NAMES + 32u * 3u) & 0xFFFFu), "Abcd", 5u);
    /* the foreign city */
    w8(city_at(OTHER) + 4u, CX + 2);
    w8(city_at(OTHER) + 5u, CY);
    w8(city_at(OTHER) + 6u, 0u);
    w8(city_at(OTHER) + 7u, 1u);
    w8(city_at(OTHER) + 0x0Bu, 2u);
    w32(city_at(OTHER) + 0x10u, (1ul << 20) | (1ul << 5));   /* its centre and (-1, 1) */
    w8(city_at(OTHER) + 0x16u, 5u);
    /* the civilizations and the rules */
    w16(VA_HUMAN, OWNER);
    w16(VA_GOVERNMENT + 2u * OWNER, 2u);               /* Monarchy */
    w16(VA_CITY_COUNT + 2u * OWNER, 1u);
    w16(VA_CAPITAL_X + 2u * OWNER, CX);
    w16(VA_DIFFICULTY, 0u);
    w16(VA_RULES, 2u);
    w16(VA_YEAR, 100u);
    w16(VA_SHIP, 0u);
    w16(VA_PANEL, 0u);
    w16(VA_SCROLL_UP_OFF, 1u);
    /* the core's totals: the transcription's (condition 2) */
    scratch(0x04u, CITY);                              /* g_currentCity */
    scratch(0x16u, 1);                                 /* the pollution divisor */
    scratch(0x24u, 2);                                 /* tax */
    scratch(0x28u, 6);                                 /* food */
    scratch(0x2Au, 3);                                 /* shields */
    scratch(0x2Cu, 3);                                 /* trade */
    scratch(0x34u, 1);                                 /* science */
}

/* ---- the queries and the map hooks ---------------------------------------------------------------------------- */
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

static const uint8_t g_text[2] = {'A', 0u};

static const uint8_t *q_str(int table, uint32_t i, uint32_t *len)
{
    (void)table;
    (void)i;
    *len = 1u;
    return g_text;                                    /* synthetic: every text is "A" */
}

static const uint8_t *q_tab(int table, uint32_t *len)
{
    (void)table;
    *len = 0u;
    return NULL;
}

static const PdosShape *q_shape(int family, int index)
{
    (void)family;
    (void)index;
    return NULL;                                      /* no shape: the icons and citizens draw nothing */
}

static const PdosCityQ g_q = {m_read, q_shape, q_str, q_tab};

static int on_map(int x, int y)
{
    return x >= 0 && x < 80 && y >= 0 && y < 50;
}

static int h_terrain(int x, int y)
{
    return on_map(x, y) ? 5 : -1;
}

static int h_zero(int x, int y)
{
    (void)x;
    (void)y;
    return 0;
}

static int h_body(int x, int y)
{
    (void)x;
    (void)y;
    return 1;
}

static int h_unit_civ(int x, int y)
{
    (void)x;
    (void)y;
    return -1;
}

static int h_unit_at(int x, int y, int *civ)
{
    (void)x;
    (void)y;
    *civ = -1;
    return -1;
}

static int h_seen(int x, int y)
{
    return (x == CX - 2 && y == CY) ? 0 : 0xFF;      /* (-2, 0) unseen */
}

static void fill16(PdosSurf *d, int32_t dx, int32_t dy, uint8_t c)
{
    int32_t x, y;
    for (y = dy; y < dy + 16; y++) {
        for (x = dx; x < dx + 16; x++) {
            if (x >= 0 && x < d->w && y >= 0 && y < d->h) {
                d->px[(size_t)y * (size_t)d->stride + (size_t)x] = c;
            }
        }
    }
}

static int g_squares;

static void h_square(int x, int y, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip)
{
    (void)x;
    (void)y;
    (void)clip;
    g_squares++;
    fill16(dst, dx, dy, 6u);
}

static void h_square_unit(int x, int y, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip)
{
    (void)x;
    (void)y;
    (void)clip;
    fill16(dst, dx, dy, 5u);
}

static void h_unit(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip)
{
    (void)civ;
    (void)unit;
    (void)clip;
    fill16(dst, dx, dy, 4u);
}

static const PdosCityMap g_map = {h_terrain, h_zero, h_zero, h_body, h_unit_civ, h_unit_at, h_seen,
                                  h_square, h_square_unit, h_unit};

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
        size_t n = strlen(s->op);
        if (n >= sizeof g_log[0].op) {
            n = sizeof g_log[0].op - 1u;
        }
        memcpy(g_log[g_nlog].op, s->op, n);
        g_log[g_nlog].op[n] = '\0';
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
    pdos_city_on_event(e);
    pdos_shadow_on_event(e);
    pdos_city_sync(e->t_us);
}

static void pin(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_scene_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_city_on_probe(&p);
    pdos_city_sync(p.t_us);
}

static void pout(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_shadow_on_probe(&p);
    pdos_city_on_probe(&p);
    pdos_scene_on_probe(&p);
    pdos_city_sync(p.t_us);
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

/* CopyPortToWindow: the screen port's bitmap to the window, the whole client */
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
    d.src_hbmp = BMP_SCR;
    d.rop = SRCCOPY;
    e.u.draw = &d;
    ev(&e);
}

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

static void setup(void)
{
    PdosSurf *p2;
    int x, y;
    set_state();
    g_nlog = 0;
    g_squares = 0;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_city_set_query(&g_q);
    pdos_city_set_map(&g_map);
    pdos_city_reset();
    pdos_city_set_log(log_fn, NULL);
    pdos_fx_reset();
    p2 = &pdos_mn()->page[2];
    for (y = 100; y < 116; y++) {
        for (x = 208; x < 224; x++) {
            p2->px[(size_t)y * (size_t)p2->stride + (size_t)x] = 3u;   /* the panel texture's cell */
        }
    }
    pdos_mn()->vga = 1u;
}

/* ProcessCity(city, 1) to the copy that shows the screen */
static void open_city(void)
{
    argw(0u, CITY);
    argw(1u, 1);
    pin(OBS_P_ProcessCity, RA_CALLER);
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    argp(0u, PORT_SCR);
    pin(OBS_P_GR_PortOpen, RA_SCREEN_PORT);
    ev_bitmap(BMP_SCR);
    w16(PORT_SCR + 0x1Au, BMP_SCR);
    pout(OBS_P_GR_PortOpen, RA_SCREEN_PORT);
    argp(0u, PORT_OVL);
    pin(OBS_P_GR_PortOpen, RA_OVERLAY_PORT);
    ev_bitmap(BMP_OVL);
    w16(PORT_OVL + 0x1Au, BMP_OVL);
    pout(OBS_P_GR_PortOpen, RA_OVERLAY_PORT);
}

/* ---- the pure parts ------------------------------------------------------------------------------------------ */
static void test_pure(void)
{
    int dx, dy, n, r;
    int bad = 0;
    CHECK(pdos_city_box_k(20, 0) == 2 && pdos_city_box_k(10, 0) == 1 && pdos_city_box_k(11, 0) == 2 &&
              pdos_city_box_k(10, 250) == 3 && pdos_city_box_k(2000, 0) == 99,
          "R:0D12:3D54..3D82: K = Clamp((cost - 1) / 10 + 1, (stored - 1) / 100 + 1, 99), the high bound winning");
    CHECK(pdos_city_icon_step(0) == 8 && pdos_city_icon_step(4) == 8 && pdos_city_icon_step(5) == 5 &&
              pdos_city_icon_step(6) == 5 && pdos_city_icon_step(7) == 3 && pdos_city_icon_step(20) == 3,
          "R:0D12:692D: the yield icons 8 apart up to 4, 5 up to 6, else 3");
    CHECK(pdos_city_pitch(3, 192) == 7 && pdos_city_pitch(27, 192) == 7 && pdos_city_pitch(28, 192) == 6 &&
              pdos_city_pitch(14, 0x5C) == 6 && pdos_city_pitch(0, 192) == 7,
          "R:0D12:6ED4: the pitch 7, or width / size when 7 size > width");
    for (dy = -2; dy <= 2; dy++) {
        for (dx = -2; dx <= 2; dx++) {
            int16_t x, y;
            pdos_city_map_point(dx, dy, &x, &y);
            bad += (x - 133) / 15 - 2 != dx || (y - 27) / 15 - 2 != dy || x < 0x85 || x > 0xD0 || y < 0x1B ||
                   y > 0x65;
        }
    }
    CHECK(bad == 0, "the map points: CityScreenWndProc's grid ((x - 133) / 15 - 2, (y - 27) / 15 - 2) gives each "
                    "(dx, dy) back inside its rectangle (%d bad)", bad);
    bad = 0;
    for (n = 0; n < 18; n++) {
        int16_t x, y;
        pdos_city_unit_point(n, &x, &y);
        bad += ((x * 16) / 10 - 250) / 36 + ((y * 16) / 10 - 170) / 32 * 6 != n || x < 0x9C || x > 0x122 ||
               y < 0x6A;
    }
    CHECK(bad == 0, "the units' cells: ((x * 16) / 10 - 250) / 36 + ((y * 16) / 10 - 170) / 32 * 6 gives each of "
                    "the 18 cells back (%d bad)", bad);
    bad = 0;
    for (r = 0; r < 12; r++) {
        int16_t x, y;
        pdos_city_list_point(r, &x, &y);
        bad += y * 160 / 100 / 12 != r || x < 0xD7 || x > 0x13E || y > 0x59;
    }
    CHECK(bad == 0, "the list rows: y * 160 / 100 / 12 gives each of the 12 rows back (%d bad)", bad);
}

/* ---- a session ------------------------------------------------------------------------------------------------- */
static void test_session(void)
{
    PdosSurf *p0;
    const PdosCityDiag *d;
    PdosShadow *ws;
    PdosGrid g;
    uint64_t t;
    setup();
    p0 = &pdos_mn()->page[0];
    memset(p0->px, 7, (size_t)p0->stride * (size_t)p0->h);
    pdos_mn()->dac.v[5][0] = 1u;
    pdos_ma()->dac.v[5][0] = 33u;

    argw(0u, CITY);
    argw(1u, -1);
    pin(OBS_P_ProcessCity, RA_RECOMPUTE);
    CHECK(!pdos_city_shown() && pdos_city_diag()->sessions == 0u, "ProcessCity(city, -1) starts no session");
    pout(OBS_P_ProcessCity, RA_RECOMPUTE);

    argw(0u, CITY);
    argw(1u, 1);
    pin(OBS_P_ProcessCity, RA_CALLER);
    CHECK(pdos_city_shown() && pdos_scene_is_ready(97u) && pdos_scene_is_ready(25u) && pdos_scene_wants_n(),
          "ProcessCity(city, 1): the session, rows 97 and 25 ready, the N frame");
    CHECK(count_v(p0, 0u, 0, 0, 320, 200) == 320 * 200 && pdos_mn()->dac.v[5][0] == 33u,
          "page 0 black (R:0D12:04A2..04BA), the play palette (PDOS_PAL_KEEP)");
    CHECK(logged("city", CITY) != 0, "logged: city");
    CHECK(!pdos_city_pointer_hidden(), "the pointer shown (R:0D12:4A0D's wait shows it)");
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    CHECK(pdos_city_wnd() == WND && pdos_scene_top()->row == 25u && pdos_city_shown(),
          "dialog 148 is the city window (row 25 over 97), still shown");
    argp(0u, PORT_SCR);
    pin(OBS_P_GR_PortOpen, RA_SCREEN_PORT);
    ev_bitmap(BMP_SCR);
    ev_fill(0u, BMP_SCR);                              /* a drawing inside GR_PortOpen: already the owner's */
    w16(PORT_SCR + 0x1Au, BMP_SCR);
    pout(OBS_P_GR_PortOpen, RA_SCREEN_PORT);
    argp(0u, PORT_OVL);
    pin(OBS_P_GR_PortOpen, RA_OVERLAY_PORT);
    ev_bitmap(BMP_OVL);
    w16(PORT_OVL + 0x1Au, BMP_OVL);
    pout(OBS_P_GR_PortOpen, RA_OVERLAY_PORT);
    ev_fill(WND, 0u);
    ev_fill(0u, BMP_OVL);
    d = pdos_city_diag();
    CHECK(d->draws == 3u && d->renders == 0u, "the port's, the window's and the overlay's fills absorbed (%u)",
          d->draws);
    CHECK(count_v(p0, 0u, 0, 0, 320, 200) == 320 * 200, "page 0 unchanged by them");
    ws = pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS);
    CHECK(ws != NULL && pdos_city_owns(ws) && pdos_city_owns(pdos_shadow_find(PDOS_SK_BITMAP, BMP_SCR, PDOS_RS_DOS)) &&
              pdos_city_owns(pdos_shadow_find(PDOS_SK_BITMAP, BMP_OVL, PDOS_RS_DOS)) && !pdos_city_owns(NULL),
          "the window and both ports' bitmaps are the owner city's (the replay mutes them)");
    CHECK(pdos_shadow_n_attached() == NULL, "its window is never attached to page 0");
    CHECK(pdos_shadow_unexplained() == 0u && pdos_diag_count(PDOS_DIAG_UNEXPLAINED) == 0u,
          "no unexplained event (row 14's fill)");

    /* the copy renders */
    ev_copy();
    d = pdos_city_diag();
    CHECK(d->renders == 1u && d->copies >= 1u, "CopyPortToWindow renders the DOS screen (%u)", d->renders);
    CHECK(logged("city_draw", 1) != 0, "logged: city_draw");
    CHECK(d->checks == 1u && d->mismatch_food == 0u && d->mismatch_shields == 0u && d->mismatch_trade == 0u &&
              d->mismatch_happy == 0u && d->mismatch_unhappy == 0u,
          "condition 2: the transcription's food, shields, trade, happy and unhappy equal the core's");
    CHECK(at_px(p0, 2, 1) == 1u && at_px(p0, 2, 10) == 1u && at_px(p0, 0xD0, 0x15) == 1u,
          "R:0D12:70CB: the header panel's outline in colour 1");
    CHECK(at_px(p0, 0x80, 0x60) == 3u, "R:0D12:710D: the map panel's texture from page 2 (208, 100)");
    CHECK(at_px(p0, 165, 61) == 6u && at_px(p0, 165, 45) == 6u,
          "R:1AEA:03BA: the centre square at (160, 56), (0, -1) at (160, 40)");
    CHECK(at_px(p0, 133, 61) == 3u, "the unseen square (-2, 0) is not drawn (R:0D12:0626..0654)");
    CHECK(at_px(p0, 176, 72) == 12u && at_px(p0, 191, 87) == 12u && at_px(p0, 183, 79) == 6u &&
              at_px(p0, 192, 56) == 12u,
          "the squares the other city works, (1, 1) and its centre (2, 0): outlines in colour 12 (R:0D12:06CA)");
    CHECK(at_px(p0, 285, 191) == 12u && at_px(p0, 284, 190) == 7u && at_px(p0, 316, 198) == 4u,
          "R:0D12:71BF: EXIT's face 12, its top-left edge 7, its bottom-right edge 4");
    CHECK(at_px(p0, 232, 107) == 14u && d->blinks == 1u, "CHANGE's face 9 -> 14 at once: the production must change");
    g.t0_us = g_t;
    t = pdos_frame_us(&g, 10u);
    pdos_city_advance(t);
    CHECK(at_px(p0, 232, 107) == 9u && pdos_city_diag()->blinks == 2u, "10 frames later back to 9 (R:0D12:4A16)");
    pdos_city_advance(pdos_frame_us(&g, 15u));
    CHECK(at_px(p0, 232, 107) == 9u && pdos_city_diag()->blinks == 2u, "no change within the phase");
    pdos_city_advance(pdos_frame_us(&g, 20u));
    CHECK(at_px(p0, 232, 107) == 14u && pdos_city_diag()->blinks == 3u, "and 14 again at frame 20");

    /* condition 2's failing check */
    scratch(0x28u, 7);
    ev_copy();
    CHECK(pdos_city_diag()->mismatch_food == 1u && pdos_city_diag()->checks == 2u,
          "a core food total the transcription does not give is counted (the failing check)");
    scratch(0x28u, 6);
    scratch(0x04u, OTHER);
    ev_copy();
    CHECK(pdos_city_diag()->stale == 1u && pdos_city_diag()->checks == 2u,
          "another city's computation in the scratch globals: rendered, not compared");
    scratch(0x04u, CITY);

    /* a recomputation keeps it; a scene over it hides it */
    argw(0u, CITY);
    argw(1u, -1);
    pin(OBS_P_ProcessCity, RA_RECOMPUTE);
    CHECK(pdos_city_shown() && pdos_scene_top()->row == 97u && pdos_scene_wants_n(),
          "ProcessCity(city, -1) inside: row 97 again on top, still shown");
    pout(OBS_P_ProcessCity, RA_RECOMPUTE);
    CHECK(pdos_city_shown() && pdos_city_diag()->ends == 0u, "its exit does not end the session");
    pin(OBS_P_ShowCityView, RA_VIEW);
    CHECK(!pdos_city_shown() && !pdos_scene_is_ready(97u) && !pdos_scene_is_ready(25u),
          "ShowCityView's row 88 over it: not shown, rows 97 and 25 back to their readiness");
    memset(p0->px, 7, (size_t)p0->stride * (size_t)p0->h);
    pout(OBS_P_ShowCityView, RA_VIEW);
    CHECK(pdos_city_shown() && at_px(p0, 2, 1) == 1u && pdos_city_diag()->renders == 4u,
          "its pop: shown again, the screen rendered again (%u)", pdos_city_diag()->renders);

    /* the end */
    ev_destroy(WND);
    CHECK(!pdos_city_shown() && pdos_city_wnd() == 0u && !pdos_scene_is_ready(97u) && !pdos_scene_is_ready(25u),
          "the window's destruction ends the session, the rows back");
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_1B44 && logged("city_end", PDOS_EXIT_1B44) != 0,
          "the city view seen: the exit kind R:0238:1B44 ([6B64] = 1)");
    pout(OBS_P_ProcessCity, RA_CALLER);
    CHECK(pdos_city_diag()->ends == 1u && pdos_scene_depth() == 0, "ProcessCity's exit: ended once, the stack empty");
    CHECK(strstr(pdos_city_diag_line(), "city sessions 1 ends 1 renders 4") == pdos_city_diag_line() &&
              strstr(pdos_city_diag_line(), " mismatch_food 1 ") != NULL,
          "the diag line (%s)", pdos_city_diag_line());

    /* a second session without the view: no fade */
    pdos_fx_reset();
    open_city();
    ev_copy();
    argw(0u, CITY);
    argw(1u, 1);
    pout(OBS_P_ProcessCity, RA_CALLER);
    CHECK(!pdos_city_shown() && pdos_fx_exit_pending() == PDOS_EXIT_NONE && pdos_city_diag()->sessions == 2u,
          "ProcessCity's exit ends a session too; exit kind none (R:0ADE:040B..0419 restores the screen)");
    ev_destroy(WND);
    CHECK(pdos_city_diag()->ends == 2u, "ended once");
}

/* ---- input ------------------------------------------------------------------------------------------------------ */
static int key_is(const PdosCityIn *in, int c)
{
    return in->act == PDOS_CITY_KEY && in->key == (uint8_t)c;
}

static int click_is(const PdosCityIn *in, int x, int y)
{
    return in->act == PDOS_CITY_CLICK && in->x == x && in->y == y;
}

static void test_input(void)
{
    PdosCityIn in;
    uint64_t t;
    setup();
    open_city();
    ev_copy();
    t = g_t;
    pdos_city_key(0x41u, 0x8041u, t, &in);
    CHECK(key_is(&in, 'a'), "'A' (R:0D12:4A8B): Auto Production, the core's 'a'");
    pdos_city_key(0x42u, 0x8062u, t, &in);
    CHECK(key_is(&in, 'b'), "'b' passes");
    pdos_city_key(0x36u, 0x8036u, t, &in);
    CHECK(key_is(&in, '6'), "'6' passes (R:0D12:532E)");
    pdos_city_key(0x58u, 0x8078u, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "'x': unhandled, the screen exits (Escape to the core)");
    pdos_city_key(0x1Bu, 0x801Bu, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "Escape exits");
    pdos_city_key(0x0Du, 0x800Du, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "Return exits (unhandled in DOS)");
    pdos_city_key(0x61u, 0x8031u, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "keypad 1 with NumLock: a BIOS word, unhandled: exits");
    pdos_city_key(0x65u, 0x8035u, t, &in);
    CHECK(key_is(&in, '5'), "keypad 5 is ASCII '5'");
    pdos_city_key(0x4Du, 0x804Du, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "'M' without MORE exits");
    pdos_city_key(0x26u, 0u, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "an arrow outside a cursor exits");

    pdos_city_press(1, 240, 110, t, &in);
    CHECK(key_is(&in, 'a'), "the right button on CHANGE: 'a'");
    pdos_city_press(1, 20, 150, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "the right button elsewhere exits");
    pdos_city_press(0, 0x65, 0x6C, t, &in);
    CHECK(key_is(&in, 'i'), "INFO's tab: 'i'");
    pdos_city_press(0, 0x60 + 3 * 32 + 5, 0x6C, t, &in);
    CHECK(key_is(&in, 'v'), "VIEW's tab: 'v'");
    pdos_city_press(0, 0x130, 0x6C, t, &in);
    CHECK(key_is(&in, 'b'), "BUY: 'b'");
    pdos_city_press(0, 0xF0, 0x6C, t, &in);
    CHECK(key_is(&in, 'c'), "CHANGE: 'c'");
    pdos_city_press(0, 0xF0, 0xC0, t, &in);
    CHECK(key_is(&in, 'r'), "RENAME: 'r'");
    pdos_city_press(0, 20, 10, t, &in);
    CHECK(click_is(&in, 10, 10), "the citizens of a city under 5: the core's citizens click (its message)");
    pdos_city_press(0, 179, 59, t, &in);
    CHECK(click_is(&in, 185, 64), "the map square (1, 0): the core's click at (185, 64)");
    pdos_city_press(0, 133, 61, t, &in);
    CHECK(key_is(&in, '#'), "the unseen square (-2, 0): the full recompute '#'");
    pdos_city_press(0, 300, 4, t, &in);
    CHECK(click_is(&in, 260, 3), "the Palace's row (its sale): the core's list row 0 at (260, 3)");
    w16(VA_SCROLL_UP_OFF, 0u);
    ev_copy();
    pdos_city_press(0, 300, 4, t, &in);
    CHECK(in.act == PDOS_CITY_NONE && pdos_city_diag()->refused == 1u, "refused while the core's list is scrolled");
    w16(VA_SCROLL_UP_OFF, 1u);
    ev_copy();
    pdos_city_press(0, 0x70, 0x80, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "an empty units cell and nothing else there: exits");

    /* the sale cursor */
    pdos_city_key(0x53u, 0x8073u, t, &in);
    CHECK(in.act == PDOS_CITY_NONE && in.rep == 1u && pdos_city_pointer_hidden(),
          "'s': the sale cursor, nothing for the core, the pointer hidden, its repeats decided");
    pdos_city_press(0, 0x130, 0x6C, t, &in);
    CHECK(in.act == PDOS_CITY_NONE, "no mouse in a cursor");
    pdos_city_key(0x0Du, 0x800Du, t, &in);
    CHECK(click_is(&in, 260, 3) && !pdos_city_pointer_hidden(), "its Return: the sale of the row's building");
    pdos_city_key(0x53u, 0x8073u, t, &in);
    pdos_city_key(0x1Bu, 0x801Bu, t, &in);
    CHECK(in.act == PDOS_CITY_EXIT && !pdos_city_pointer_hidden(), "its Escape leaves the city screen (R:0D12:532E)");
    /* the map cursor */
    pdos_city_key(0x50u, 0x8070u, t, &in);
    CHECK(in.act == PDOS_CITY_NONE && pdos_city_pointer_hidden(), "'p': the map cursor");
    pdos_city_key(0x27u, 0u, t, &in);
    pdos_city_key(0x0Du, 0x800Du, t, &in);
    CHECK(click_is(&in, 185, 64) && pdos_city_pointer_hidden(), "Right, Return: the square (1, 0) toggled, the "
          "cursor stays");
    pdos_city_key(0x25u, 0u, t, &in);
    pdos_city_key(0x25u, 0u, t, &in);
    pdos_city_key(0x25u, 0u, t, &in);
    pdos_city_key(0x0Du, 0x800Du, t, &in);
    CHECK(click_is(&in, 155, 64), "Left three times: (-2, 0) unseen, the cursor stops at (-1, 0)");
    pdos_city_key(0x1Bu, 0x801Bu, t, &in);
    CHECK(key_is(&in, '#') && !pdos_city_pointer_hidden(), "its Escape: the full recompute, the cursor gone");
    ev_destroy(WND);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_1B44,
          "the VIEW tab and the map cursor set [6B64] (R:0D12:4FE3, 54A1): R:0238:1B44");
    pdos_city_key(0x42u, 0x8062u, t, &in);
    CHECK(in.act == PDOS_CITY_NONE, "no session: nothing");

    /* a foreign city */
    setup();
    w8(city_at(CITY) + 0x0Bu, 2u);
    open_city();
    ev_copy();
    pdos_city_key(0x42u, 0x8062u, g_t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "a foreign city: any key leaves (R:0D12:5CBD)");
    pdos_city_press(0, 0x130, 0x6C, g_t, &in);
    CHECK(in.act == PDOS_CITY_EXIT, "and any button");
    CHECK(at_px(&pdos_mn()->page[0], 285, 191) != 12u, "no EXIT button for a foreign city");
    ev_destroy(WND);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_pure();
    test_session();
    test_input();
    pdos_city_set_log(NULL, NULL);
    pdos_city_set_map(NULL);
    pdos_city_set_query(NULL);
    pdos_city_reset();
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    return pdos_check_finish("test_pdos_city");
}
