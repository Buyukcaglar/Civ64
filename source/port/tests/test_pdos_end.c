/*
 * test_pdos_end.c - the end of the game in the DOS graphics (extension D7m; docs/verify/BRIEF-d7.md unit D7m;
 * present/dos/pdos_scn_end.c and pdos_scn_report.c's D7m part):
 *   - the power graph (O12:0573): the civilizations shown (alive, or not above g_numAiOpponents + 1), the scale from
 *     32h over the shown civilizations 1..8 and every sample (no 96h limit), the polylines of civilizations 1..7 from
 *     (4, C0h), 2 pixels a sample, at most 96h samples, the samples turn / 4 (clamped), the state read;
 *   - the rating ladder (O3:065D): the rank rule (16-bit product, the last i with i * i / 3 below the percentage, -1
 *     none, at most 19), the fill, the ornamental border's tiles chosen by pdos_rand (the same seed, the same tiles;
 *     either choice), the two portraits from page 2, the texture and bevel, the heading lines of both forms, the ladder
 *     and the rank's row recoloured 15 -> 14, the texts read from the core's memory;
 *   - the replay (O9:0000): the map's fills (ocean 1, land 8, rows 1..48), the map page read (the offset wrapping in
 *     its segment), the log's event sizes, the distance (the x wrap), the nearest city (the first least), the
 *     territory's colours and clamps, the event bar (the human's upper-cased, cut to 138h), the replay question's words
 *     against a DOS-form menu (synthetic);
 *   - through the module (synthetic ObsEvent / ObsProbe streams, tests/pdos_obs.h; the emulated memory is the test's
 *     own table): the graph's frame sites, the core's lines dropped, the polylines in the port at CloseReportScreen's
 *     entry and on page 0 after the copy; the rating on page 0 at its dialog's GR_DialogOpen (a running return fade
 *     abandoned first), its window's events dropped, the border's tiles per effect instance, no screen without a rank;
 *     the replay view (the map at PlayReplay, the bars, the territory at the first square copy or at the poll, the log
 *     followed through the polls), its end at the window's destruction with the question again, mode 4 quiet, the end
 *     at RunReplayMenu's return; L26: the play palette taken at InsertHallOfFameEntry's entry; the diag line;
 *   - extension D7n, the conqueror ending (O9:0DDE, O9:0F79): the trophies' places (centre-out from both ends, the
 *     second row from the eighth, the signed byte count), the cells and places, the drawing of one leader (SLAM1, the
 *     SLAM2 strip 197 wide, the trophies, the head with colour 0 transparent, the mouths at the face place, the
 *     palette splice, page 1 rebuilt, the lines in font 6 with their 14h row below, the strip to page 1, the final
 *     panel); through the module: the view at its GR_DialogOpen, the window's events dropped and the scene's bitmaps
 *     declined, a leader's fades and dissolve on the timeline (TX) with the lines and the dissolve released by the
 *     core's copies (TC: the lines wait for the fade-in), a leader's entry completing the last one's tail, the final
 *     panel, the trophies compared with the core's, the end with R:0238:1B44, no leader (black, the play palette).
 * The font, pictures and texts are synthetic and hand-written; no DOS byte is held.
 * Usage: test_pdos_end <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_charmap.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_p98st.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_rand.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_replay.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_end.h"
#include "../present/dos/pdos_scn_report.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_tl.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define SRCCOPY 0x00CC0020u

/* the core's globals the module and pdos_scn_end.c read (core/gen/civ_layout.h) */
#define VA_HUMAN 0x12D84300u
#define VA_GOVERNMENT 0x12D83B8Au
#define VA_KNOWN_ADV 0x12D83F0Eu
#define VA_TURN 0x12D842FEu
#define VA_ALIVE 0x12D842F8u
#define VA_AI 0x12D83B9Au
#define VA_POWER 0x12D83200u
#define VA_DIFFICULTY 0x12D842F6u
#define VA_TBM 0x12D80000u                      /* g_terrainByMapColor[256] */
#define VA_MESSAGE 0x12D824FAu                  /* g_messageText */
#define VA_FAME_NAMES 0x12A00000u               /* g_fameRankNames[20], 25 bytes */
#define VA_FAME_HEADS 0x12A001F4u               /* g_fameHeadingTexts[4], 25 bytes */
#define VA_EXCEEDS 0x1420158Bu
#define VA_BANG 0x1420159Au
#define VA_SCRBUF 0x1420B394u                   /* g_lpScreenBuffer */
#define VA_REPLAY_LEN 0x13880000u
#define VA_REPLAY_CIV 0x1390009Au
#define VA_REPLAY_MODE 0x1390009Cu
#define VA_CITY_OWNER 0x139000A0u
#define VA_CITY_Y 0x139001A0u
#define VA_CITY_X 0x139002A0u
#define VA_REPLAY_LOG 0x139003AFu
#define VA_PLAYER_CIV_ID 0x12D84454u            /* extension D7n: g_playerCivId[8] */
#define VA_TRIBE_PORTRAIT 0x13600008u           /* g_tribePortraitIndices[16] */
#define VA_TROPHY_COUNT 0x139003A0u             /* g_conquestTrophyCount, then g_conquestTrophySlots[14] */

/* the call sites (return addresses) of the core's functions (claude/src/asm) */
#define RA_END 0x10880C00u                      /* any: RunEndGameSequence's calls (their site is not read) */
#define RA_BLANK 0x118807D5u                    /* ShowPowerGraph's OpenBlankReportScreen */
#define RA_BLANK_DLG 0x11880036u                /* GR_DialogOpen(148, ...) in OpenBlankReportScreen 1188:0000 */
#define RA_BLANK_PORT 0x118800C6u               /* GR_PortOpen there */
#define RA_CLOSE 0x11880A00u                    /* ShowPowerGraph's CloseReportScreen (its site is not read) */
#define RA_G_FRAME 0x11880801u                  /* the graph's frame */
#define RA_G_GRID 0x11880844u                   /* a grid line */
#define RA_G_NAME 0x1188094Eu                   /* a civilization's name */
#define RA_G_TITLE 0x118809C8u                  /* the title */
#define RA_RATING_DLG 0x1080077Cu               /* ShowCivilizationRatingRanking's GR_DialogOpen */
#define RA_REPLAY_ASK 0x118001A1u               /* ChooseReplayModeAndOpenWindow's ShowTextDialog */
#define RA_REPLAY_DLG 0x118001D9u               /* its GR_DialogOpen */
#define RA_REPLAY_PORT 0x1180024Cu              /* its GR_PortOpen */
#define RA_REPLAY_SQUARE 0x11801361u            /* RedrawReplayTerritory's CopyPortToWindow */
#define RA_REPLAY_POLL 0x11800DCDu              /* PlayReplay's PollMouseClick */
#define RA_REPLAY_PLAY 0x11800100u              /* RunReplayMenu's PlayReplay (its site is not read) */
#define RA_REPLAY_LINE 0x11800500u              /* PlayReplay's ShowReplayLine (its site is not read) */
#define RA_OTHER_POLL 0x10101234u               /* a PollMouseClick elsewhere */
#define RA_CONQ_DLG 0x1180154Bu                 /* extension D7n: ShowConquerorEnding's GR_DialogOpen */
#define RA_CONQ_PORT 0x1180159Bu                /* its GR_PortOpen */
#define RA_CONQ_HAILS 0x118016D9u               /* its first line */
#define RA_CONQ_NAME 0x11801722u                /* its second line */
#define RA_CONQ_STRIP 0x11801764u               /* its caption strip's CopyPortToWindow */
#define RA_CL_ENTRY 0x11800D54u                 /* PlayReplay's ShowConqueredCivLeader (its site is not read) */
#define RA_CL_LINE1 0x11801E31u                 /* the leader's year line */
#define RA_CL_LINE2 0x11801E86u                 /* the victim line */
#define RA_CL_TEXT 0x11801EBBu                  /* the caption strip's CopyPortToWindow */
#define RA_CL_WHOLE 0x11801FA5u                 /* the whole background's */

/* the test's own far pointers */
#define ARGS 0x30000100u
#define STR_TEXT 0x31000200u
#define PORT 0x32000100u                        /* the report or replay port: +1Ah the bitmap */
#define SCR 0x33000000u                         /* the test's map page */

#define WND 0x0148u
#define BMP 0x0B10u

/* ---- the emulated memory ---------------------------------------------------------------------------------- */
#define NSEG 10
static const uint16_t g_sel[NSEG] = {0x12D8u, 0x3000u, 0x3100u, 0x3200u, 0x1420u, 0x12A0u, 0x1388u, 0x1390u, 0x3300u,
                                     0x1360u};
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

static void w8(uint32_t vptr, uint8_t v)
{
    seg_of(vptr)[vptr & 0xFFFFu] = v;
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

/* the human player, its government and whether it knows advance 14h (the portraits' state, D7a) */
static void set_state(int human, int gov, int modern)
{
    w16(VA_HUMAN, (uint16_t)human);
    w16(VA_GOVERNMENT + 2u * (uint32_t)human, (uint16_t)gov);
    w16(VA_KNOWN_ADV + 10u * (uint32_t)human + 2u, (uint16_t)(modern ? 0x0010u : 0u));
}

/* ---- the queries -------------------------------------------------------------------------------------------- */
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

static int q_font(uint32_t ra)
{
    (void)ra;
    return 1;
}

static uint8_t g_pic_px[160 * 60];
static PdosPic g_pic;
static int g_pic_file = -1;

/* extension D7n: the conqueror ending's pictures (portrait 2), set by conq_pics */
static uint8_t g_king_px[320 * 200], g_slam1_px[320 * 200], g_slam2_px[197 * 67];
static PdosPic g_king, g_king_pal, g_slam1, g_slam2, g_slam1_pal;
static int g_conq_pics;
/* OPT-GFX-EGA-06: the EGA files (KINK00/KINK03 and SLAG2: no E0, indices 0..15), set by conq_ega_pics */
static uint8_t g_kink_px[320 * 200], g_slag2_px[197 * 67];
static PdosPic g_kink, g_slag2;

static const PdosPic *q_pic(int file)
{
    if (g_conq_pics) {
        if (file >= PDOS_F_KING00_PIC && file <= PDOS_F_KING13_PIC) {
            return &g_king;                      /* every portrait: the same synthetic KING */
        }
        if (file >= PDOS_F_KING00_PAL && file <= PDOS_F_KING13_PAL) {
            return &g_king_pal;
        }
        switch (file) {
        case PDOS_F_KINK00_PIC:
        case PDOS_F_KINK03_PIC:
            return &g_kink;
        case PDOS_F_SLAG2_PIC:
            return &g_slag2;
        case PDOS_F_SLAM1_PIC:
            return &g_slam1;
        case PDOS_F_SLAM2_PIC:
            return &g_slam2;
        case PDOS_F_SLAM1_PAL:
            return &g_slam1_pal;
        default:
            break;
        }
    }
    return file == g_pic_file ? &g_pic : NULL;
}

/* the civilizations' DOS colours (PDOS_T_CIV_MAIN_COLOUR): civ 2 -> 12, civ c -> c + 1 otherwise */
static uint16_t q_u16(int table, uint32_t i)
{
    /* extension D7n: portrait 2's face words (4p / 2 = 4, 5): x = 90 + (BEh - B4h) - 4 = 96, y = (5Eh - 40h) - 5 = 25 */
    if (table == PDOS_T_LEADER_FACE_X && (i == 4u || i == 5u)) {
        return i == 4u ? 0xBEu : 4u;
    }
    if (table == PDOS_T_LEADER_FACE_Y && (i == 4u || i == 5u)) {
        return i == 4u ? 0x5Eu : 5u;
    }
    if (table != PDOS_T_CIV_MAIN_COLOUR || i > 7u) {
        return 0u;
    }
    return (uint16_t)(i == 2u ? 12u : i + 1u);
}

/* extension D7n: LEADER_PORTRAIT: tribe t -> (t + 2) mod 14 */
static uint8_t q_u8(int table, uint32_t i)
{
    return table == PDOS_T_LEADER_PORTRAIT && i < 16u ? (uint8_t)((i + 2u) % 14u) : 0u;
}

/* the same as the graph's colour query */
static uint16_t civ_col(int civ)
{
    return q_u16(PDOS_T_CIV_MAIN_COLOUR, (uint32_t)civ);
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, m_read, NULL};
static const PdosReportQ g_q = {m_read, q_font, q_pic, q_u16};

/* ---- the synthetic font set: fonts 1..7 share one bitmap; A solid, B the left half, C the right half, D the left
 * column (8 wide, 3 rows) ------------------------------------------------------------------------------------- */
static const uint16_t GL[4] = {0xFF00u, 0xF000u, 0x0F00u, 0x8000u};
static uint8_t g_font[56];
static PdosFontSet g_set;

static void build_font(void)
{
    int g;
    int r;
    int n;
    memset(g_font, 0, sizeof g_font);
    g_font[0] = 7u;                    /* seven fonts */
    for (n = 1; n <= 7; n++) {
        g_font[2 * n] = 24u;           /* each bitmap at 24 */
    }
    g_font[16] = 'A';
    g_font[17] = 'D';
    g_font[18] = 2u;                   /* two bytes per row */
    g_font[19] = 8u;                   /* fixed width 8 */
    g_font[20] = 3u;                   /* height */
    g_font[21] = 0u;                   /* spacing: none, so a glyph advances 8 */
    g_font[22] = 1u;                   /* line spacing */
    for (r = 0; r < 3; r++) {
        for (g = 0; g < 4; g++) {
            g_font[24 + r * 8 + g * 2] = (uint8_t)(GL[g] >> 8);
            g_font[24 + r * 8 + g * 2 + 1] = (uint8_t)(GL[g] & 0xFFu);
        }
    }
}

/* ---- the step log ------------------------------------------------------------------------------------------- */
#define LOG_MAX 256                             /* extension D7n: 64 -> 256 (the timeline's steps) */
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
        (void)snprintf(g_log[g_nlog].dos, sizeof g_log[g_nlog].dos, "%s", s->dos);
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

static int logged_dos(const char *op, const char *dos)
{
    int i;
    for (i = 0; i < g_nlog && i < LOG_MAX; i++) {
        if (strcmp(g_log[i].op, op) == 0 && strcmp(g_log[i].dos, dos) == 0) {
            return i + 1;
        }
    }
    return 0;
}

/* ---- events and probes: pdos_profile.c's order ---------------------------------------------------------------- */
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

/* a LINE (LineTo) on the port's bitmap from (0, 0) to (500, 300) */
static void ev_line(void)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_LINE;
    d.hbmp = BMP;
    d.rect.l = 0;
    d.rect.t = 0;
    d.rect.r = 501;
    d.rect.b = 301;
    d.changed = d.rect;
    d.x = 500;
    d.y = 300;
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

/* the w x h rectangle of a at (ax, ay) equals b's at (bx, by) */
static int rect_eq(const PdosSurf *a, int ax, int ay, const PdosSurf *b, int bx, int by, int w, int h)
{
    int x, y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (at_px(a, ax + x, ay + y) != at_px(b, bx + x, by + y)) {
                return 0;
            }
        }
    }
    return 1;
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

/* page 2 of a machine: a pattern that never holds the drawing colours 0..15 */
static uint8_t p2v(int x, int y)
{
    return (uint8_t)(16 + (x * 7 + y * 3) % 200);
}

static void page2_pattern(PdosSurf *p2)
{
    int x, y;
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            p2->px[(size_t)y * (size_t)p2->stride + (size_t)x] = p2v(x, y);
        }
    }
}

/* x of a text centred at 160 in the test's font (R:0182:00B3) */
static int centred_x(const char *s)
{
    PdosSurf tmp;
    PdosPort p;
    uint8_t txt[64];
    int16_t w;
    pdos_surf_init(&tmp, 8, 8, 0);
    pdos_port_init(&p, &tmp, 1);
    p.font = 7u;
    (void)pdos_fold((const uint8_t *)s, strlen(s), txt, sizeof txt);
    w = pdos_text_width(&p, txt);
    pdos_surf_free(&tmp);
    return 160 - w / 2;
}

static void setup(void)
{
    int i;
    memset(g_mem, 0, sizeof g_mem);
    g_unreadable = 0;
    g_nlog = 0;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_report_set_query(&g_q);
    pdos_report_set_u8(q_u8);                    /* extension D7n */
    g_conq_pics = 0;
    pdos_report_reset();
    pdos_report_set_log(log_fn, NULL);
    pdos_fx_reset();
    pdos_fx_set_log(log_fn, NULL);
    set_state(1, 2, 0);
    g_pic_file = -1;
    for (i = 0; i < PDOS_REPLAY_CITIES; i++) {
        w16(VA_CITY_OWNER + 2u * (uint32_t)i, 0xFFFFu);   /* no city */
    }
}

/* ================================================================================================================
 * the pure parts (pdos_scn_end.c)
 * ============================================================================================================= */
static PdosGraphState g_gs;

static void test_graph_rule(void)
{
    PdosSurf s;
    PdosPort p;
    int j, c;
    memset(&g_gs, 0, sizeof g_gs);
    for (c = 0; c < 9; c++) {
        g_gs.colour[c] = (uint8_t)(c + 1);
    }
    g_gs.turn = 40;
    g_gs.samples = 10;
    g_gs.alive = 0x0002u;                       /* civilization 1 alive */
    g_gs.ai = 2;
    CHECK(pdos_graph_shown(&g_gs, 1) && pdos_graph_shown(&g_gs, 2) && pdos_graph_shown(&g_gs, 3) &&
              !pdos_graph_shown(&g_gs, 4) && !pdos_graph_shown(&g_gs, 7),
          "O12:06D8..06ED: alive, or not above g_numAiOpponents + 1 (3)");
    g_gs.alive = 0x0022u;
    CHECK(pdos_graph_shown(&g_gs, 5) && !pdos_graph_shown(&g_gs, 6), "a dead civilization above it: not shown");
    g_gs.ai = 0;
    g_gs.alive = 0x0002u;
    CHECK(pdos_graph_max(&g_gs) == 0x32u, "the scale starts at 32h (O12:05A1)");
    for (j = 0; j < 10; j++) {
        g_gs.power[8 * j + 1] = (uint8_t)(10 * j);
    }
    g_gs.power[8 * 3 + 2] = 200u;              /* civilization 2: not shown */
    g_gs.power[8 * 12 + 1] = 250u;             /* sample 12: past turn / 4 */
    CHECK(pdos_graph_max(&g_gs) == 90u, "the scale: the largest power of the shown civilizations' samples (%u)",
          (unsigned)pdos_graph_max(&g_gs));
    g_gs.alive = 0x0102u;
    g_gs.power[8 * 5 + 8] = 120u;              /* civilization 8, sample 5 (= civilization 0 of sample 6) */
    CHECK(pdos_graph_max(&g_gs) == 120u, "civilization 8 counts for the scale when shown (O12:06CF: 1..8)");
    g_gs.alive = 0x0002u;

    pdos_surf_init(&s, 320, 200, 0);
    pdos_port_init(&p, &s, 1);
    CHECK(pdos_graph_lines(&g_gs, &p) == 10, "10 samples: 10 segments");
    /* v = (B4h * 10 j) / 90 = 20 j: (4, C0h) -> (4, C0h) -> (6, ACh) -> ... -> (22, 12) */
    CHECK(at_px(&s, 4, 0xC0) == 2u && at_px(&s, 6, 0xC0 - 20) == 2u && at_px(&s, 8, 0xC0 - 40) == 2u &&
              at_px(&s, 22, 0xC0 - 180) == 2u,
          "the polyline from (4, C0h), 2 pixels a sample, C0h - v, in the civilization's colour");
    CHECK(at_px(&s, 24, 0xC0) == 0u && at_px(&s, 3, 0xC0) == 0u && count_v(&s, 3u, 0, 0, 320, 200) == 0,
          "nothing past the last sample; civilization 2 not drawn");
    pdos_surf_clear(&s);
    g_gs.turn = 800;
    g_gs.samples = 200;
    g_gs.alive = 0x0102u;
    CHECK(pdos_graph_lines(&g_gs, &p) == 0x96, "200 samples: at most 96h segments (O12:07B2), civilization 8 none");
    pdos_surf_free(&s);
}

static void test_graph_read(void)
{
    int c;
    setup();
    w16(VA_TURN, 41u);
    w16(VA_ALIVE, 0x0006u);
    w16(VA_AI, 1u);
    w8(VA_POWER + 8u * 9u + 2u, 77u);
    w8(VA_POWER + 8u * 10u + 2u, 99u);         /* sample 10: read (8 (samples + 1) bytes), not counted */
    CHECK(pdos_graph_read(&g_gs, m_read, civ_col) == 1 && g_gs.turn == 41 && g_gs.alive == 6u && g_gs.ai == 1 &&
              g_gs.samples == 10 && g_gs.power[8 * 9 + 2] == 77u && g_gs.power[8 * 10 + 2] == 99u,
          "the state read: turn 41 -> 10 samples (toward 0), 88 bytes of the history");
    for (c = 0; c < 8; c++) {
        CHECK(g_gs.colour[c] == (uint8_t)q_u16(PDOS_T_CIV_MAIN_COLOUR, (uint32_t)c), "civilization %d's colour", c);
    }
    CHECK(g_gs.colour[8] == 15u && pdos_graph_max(&g_gs) == 77u, "civilization 8's colour 15; the scale 77");
    w16(VA_TURN, (uint16_t)-9);
    CHECK(pdos_graph_read(&g_gs, m_read, civ_col) == 1 && g_gs.samples == 0, "a negative turn: no sample");
    w16(VA_TURN, 4u * 300u);
    CHECK(pdos_graph_read(&g_gs, m_read, civ_col) == 1 && g_gs.samples == PDOS_GRAPH_SAMPLES,
          "turn / 4 above 256: 256 samples read for the scale");
    g_unreadable = 1;
    CHECK(pdos_graph_read(&g_gs, m_read, civ_col) == 0 && pdos_graph_read(&g_gs, NULL, civ_col) == 0,
          "unreadable: 0");
    g_unreadable = 0;
}

static void test_rating_rank(void)
{
    int16_t pct = 99;
    CHECK(pdos_rating_rank(3, 0, 2, &pct) == 3 && pct == 0, "no score: the fallback rank, no percentage");
    CHECK(pdos_rating_rank(-1, 0, 2, &pct) == -1 && pdos_rating_rank(25, 0, 0, &pct) == 19,
          "no score: -1 no screen; at most 19");
    CHECK(pdos_rating_rank(7, 200, 0, &pct) == 2 && pct == 4, "200 * 1 / 50 = 4: i 3 (3 < 4), not 4 (5): rank 2");
    CHECK(pdos_rating_rank(7, 300, 2, &pct) == 6 && pct == 18, "300 * 3 / 50 = 18: i 7 (16 < 18): rank 6");
    CHECK(pdos_rating_rank(7, 50, 0, &pct) == 0 && pct == 1, "percentage 1: i 1 (0 < 1): rank 0");
    CHECK(pdos_rating_rank(7, 1, 0, &pct) == -1 && pct == 0, "percentage 0: none below it: -1 (no screen)");
    CHECK(pdos_rating_rank(7, 10000, 4, &pct) == -1 && pct == -310,
          "the 16-bit product (O3:0671..0673: imul, cwd): 50,000 wraps to -15,536, / 50 = -310: no rank");
    CHECK(pdos_rating_rank(7, 6000, 0, &pct) == 17 && pct == 120, "percentage 120: i 18 (108), not 19 (120 is not "
          "below 120): rank 17");
    CHECK(pdos_rating_rank(7, 6700, 0, &pct) == 19 && pct == 134, "percentage 134: i 20 (133): rank 19, the last");
    CHECK(pdos_rating_rank(7, 200, 0, NULL) == 2, "no percentage wanted");
}

static PdosRatingText g_rt;

static void rating_texts(PdosRatingText *t)
{
    int i;
    memset(t, 0, sizeof *t);
    for (i = 0; i < 20; i++) {
        (void)snprintf(t->names[i], sizeof t->names[i], "%s", "A");
    }
    (void)snprintf(t->names[18], sizeof t->names[18], "%s", "B");
    (void)snprintf(t->names[17], sizeof t->names[17], "%s", "C");
    (void)snprintf(t->head[0], sizeof t->head[0], "%s", "B");
    (void)snprintf(t->head[1], sizeof t->head[1], "%s", "C");
    (void)snprintf(t->head[2], sizeof t->head[2], "%s", "D");
    (void)snprintf(t->head[3], sizeof t->head[3], "%s", "A");
    (void)snprintf(t->exceeds, sizeof t->exceeds, "%s", "B");
    (void)snprintf(t->bang, sizeof t->bang, "%s", "D");
}

static void test_rating_draw(void)
{
    PdosMach m;
    PdosSurf d, d2;
    PdosPort p, p_2;
    PdosRand r, rr;
    const PdosSurf *p2;
    int16_t base;
    int x, ok, i;
    uint16_t seed0 = 0u, seed1 = 0u, s;
    int have0 = 0, have1 = 0;
    pdos_mach_init(&m);
    p2 = &m.page[2];
    page2_pattern(&m.page[2]);
    pdos_surf_init(&d, 320, 200, 0);
    pdos_surf_init(&d2, 320, 200, 0);
    pdos_port_init(&p, &d, 1);
    pdos_port_init(&p_2, &d2, 1);
    rating_texts(&g_rt);
    for (s = 1u; s < 0xFFFFu && !(have0 && have1); s++) {    /* small seeds all give rand() below 4000h */
        pdos_srand(&r, s);
        if (pdos_random(&r, 2) == 0) {
            seed0 = s;
            have0 = 1;
        } else {
            seed1 = s;
            have1 = 1;
        }
    }
    CHECK(have0 && have1, "seeds of both tile choices found (%u, %u)", (unsigned)seed0, (unsigned)seed1);

    /* rank 2, a score: percentage 4 */
    pdos_srand(&r, seed0);
    rr = r;
    base = (int16_t)(0xC0 + (pdos_random(&rr, 2) << 5));
    pdos_rating_draw(&m, &p, &r, &g_rt, 2, 200, 4);
    CHECK(base == 0xC0 && rect_eq(&d, 0, 0, p2, base, 120, 8, 8) && rect_eq(&d, 312, 0, p2, base + 8, 120, 8, 8) &&
              rect_eq(&d, 312, 192, p2, base + 24, 120, 8, 8) && rect_eq(&d, 0, 192, p2, base + 16, 120, 8, 8),
          "R:0866:260E's corners from page 2 (C0h + 20h random(2), 120)");
    ok = 1;
    for (i = 1; i < 39 && ok; i++) {                /* the texture (80, 4, 160, 27) covers rows 4..7 of 10..29 */
        ok = rect_eq(&d, 8 * i, 0, p2, base, 128, 8, i >= 10 && i < 30 ? 4 : 8) &&
             rect_eq(&d, 8 * i, 192, p2, base + 16, 128, 8, 8);
    }
    for (i = 1; i < 24 && ok; i++) {
        ok = rect_eq(&d, 0, 8 * i, p2, base + 24, 128, 8, 8) && rect_eq(&d, 312, 8 * i, p2, base + 8, 128, 8, 8);
    }
    CHECK(ok && at_px(&d, 80, 4) != p2v(base, 128 + 4),
          "the edges (top base, bottom base + 16, left base + 24, right base + 8, row 128); the texture over the "
          "top edge's lower rows (drawn after the border, O3:0747)");
    CHECK(rect_eq(&d, 10, 10, p2, 200, 140, 40, 60) && rect_eq(&d, 270, 10, p2, 240, 140, 40, 60),
          "the portraits of advisors 1 and 2 from page 2 (200, 140) and (240, 140) at (10, 10) and (270, 10)");
    CHECK(at_px(&d, 9, 10) == 15u && at_px(&d, 50, 10) == 15u && at_px(&d, 10, 70) == 15u && at_px(&d, 160, 100) == 15u,
          "the fill in 15 around them");
    CHECK(at_px(&d, 81, 5) == p2v(289, 121) && at_px(&d, 81 + 32, 5) == p2v(289, 121) &&
              at_px(&d, 81, 21) == p2v(289, 121) && at_px(&d, 230, 28) == p2v(288 + (230 - 80) % 32, 120 + 24 % 16),
          "the texture (80, 4, 160, 27) in 32 x 16 tiles from page 2 (288, 120) (R:1DC4:03CE)");
    CHECK(at_px(&d, 80, 4) == 8u && at_px(&d, 100, 4) == 8u && at_px(&d, 239, 10) == 8u && at_px(&d, 239, 30) == 8u &&
              at_px(&d, 80, 10) == 11u && at_px(&d, 80, 30) == 11u && at_px(&d, 100, 30) == 11u &&
              at_px(&d, 240, 10) == 15u && at_px(&d, 100, 31) == 15u,
          "the bevel (80, 4, 159, 26): top and right 8, bottom and left 11 (R:1D05:0A66)");
    x = centred_x("D");
    CHECK(at_px(&d, x, 6) == 15u && at_px(&d, x, 8) == 15u && at_px(&d, x + 1, 6) == p2v(288 + (x + 1 - 80) % 32, 122),
          "with a score: head[2] centred at y 6 in 15 (O3:0814..083C)");
    x = centred_x("A4B");
    CHECK(x == centred_x("AB") && at_px(&d, x, 14) == 15u && at_px(&d, x + 8, 14) == 15u &&
              at_px(&d, x + 12, 14) == p2v(288 + (x + 12 - 80) % 32, 120 + 10),
          "head[3], itoa(percentage) and the tail centred at y 14 (O3:0844..089C)");
    x = centred_x("CD");
    CHECK(at_px(&d, x + 4, 22) == 15u && at_px(&d, x + 8, 22) == 15u &&
              at_px(&d, x, 22) == p2v(288 + (x - 80) % 32, 120 + 2),
          "the rank's name and its tail at y 22 (O3:08A4..08EA)");
    x = centred_x("A");
    CHECK(count_v(&d, 7u, x, 184, x + 8, 187) == 24 && count_v(&d, 7u, x, 176, x + 4, 179) == 12 &&
              at_px(&d, x + 4, 176) == 15u,
          "the ladder: rank 0's name at y 184, rank 1's at 176, in 7 (O3:08F2..0955)");
    CHECK(count_v(&d, 0u, x + 4, 168, x + 8, 171) == 12 && at_px(&d, x, 168) == 14u,
          "the rank's own name (rank 2) at y 168 in 0, on its row recoloured");
    CHECK(count_v(&d, 14u, 80, 167, 240, 175) == 160 * 8 - 12 && at_px(&d, 79, 167) == 15u &&
              at_px(&d, 240, 167) == 15u && at_px(&d, 80, 166) == 15u && at_px(&d, 80, 175) == 15u,
          "the rank's row (80, B7h - 8 rank, 160, 8) recoloured 15 -> 14 (O3:0957..097C)");
    CHECK(count_v(&d, 7u, 80, 0, 240, 166) == 0 && count_v(&d, 0u, 0, 8, 320, 166) == 0,
          "no row above the rank");

    /* the same seed: the same screen; the other choice: the other tiles */
    pdos_srand(&r, seed0);
    pdos_rating_draw(&m, &p_2, &r, &g_rt, 2, 200, 4);
    CHECK(memcmp(d.px, d2.px, (size_t)d.stride * 200u) == 0, "the same seed draws the same screen (pdos_rand only)");
    pdos_srand(&r, seed1);
    pdos_rating_draw(&m, &p_2, &r, &g_rt, 2, 200, 4);
    CHECK(rect_eq(&d2, 0, 0, p2, 0xE0, 120, 8, 8) && rect_eq(&d2, 8, 0, p2, 0xE0, 128, 8, 8) &&
              !rect_eq(&d2, 0, 0, &d, 0, 0, 8, 8),
          "random(2) = 1: the tile set at E0h");

    /* no score: head[0] and head[1]; rank 0 */
    pdos_srand(&r, seed0);
    pdos_rating_draw(&m, &p_2, &r, &g_rt, 0, 0, 0);
    x = centred_x("B");
    CHECK(count_v(&d2, 15u, x, 6, x + 4, 9) == 12 && at_px(&d2, x + 4, 6) != 15u, "no score: head[0] at y 6");
    x = centred_x("C");
    CHECK(count_v(&d2, 15u, x + 4, 14, x + 8, 17) == 12, "head[1] at y 14 (O3:07B8..07E0)");
    x = centred_x("A");
    CHECK(count_v(&d2, 0u, x, 184, x + 8, 187) == 24 && count_v(&d2, 14u, 80, 183, 240, 191) == 160 * 8 - 24 &&
              count_v(&d2, 7u, 0, 0, 320, 200) == 0,
          "rank 0: one ladder row, in 0, its row recoloured");
    m.vga = 0u;
    pdos_srand(&r, seed0);
    pdos_rating_draw(&m, &p_2, &r, &g_rt, 0, 0, 0);
    CHECK(at_px(&d2, 81, 5) == 7u, "no VGA: the texture is a fill in 7 (R:1DC4:03DA..045D)");
    m.vga = 1u;
    memset(d2.px, 0x33, (size_t)d2.stride * 200u);
    pdos_rating_draw(&m, &p_2, &r, &g_rt, -1, 0, 0);
    pdos_rating_draw(NULL, &p_2, &r, &g_rt, 2, 0, 0);
    CHECK(at_px(&d2, 0, 0) == 0x33u && at_px(&d2, 160, 100) == 0x33u, "no rank, or no machine: nothing drawn");
    pdos_surf_free(&d);
    pdos_surf_free(&d2);
    pdos_mach_free(&m);
}

static void test_rating_read(void)
{
    int i;
    setup();
    for (i = 0; i < 20; i++) {
        wstr(VA_FAME_NAMES + 25u * (uint32_t)i, i == 3 ? "ABCDABCDABCDABCDABCDABCD" : "AB");
    }
    for (i = 0; i < 4; i++) {
        wstr(VA_FAME_HEADS + 25u * (uint32_t)i, i == 1 ? "CD" : "DA");
    }
    wstr(VA_EXCEEDS, "BC");
    wstr(VA_BANG, "D");
    CHECK(pdos_rating_read(&g_rt, m_read) == 1 && strcmp(g_rt.names[0], "AB") == 0 &&
              strcmp(g_rt.names[3], "ABCDABCDABCDABCDABCDABCD") == 0 && strcmp(g_rt.head[1], "CD") == 0 &&
              strcmp(g_rt.head[3], "DA") == 0 && strcmp(g_rt.exceeds, "BC") == 0 && strcmp(g_rt.bang, "D") == 0,
          "the core's texts: the 20 names and 4 headings (25 bytes apart), the tails");
    g_unreadable = 1;
    CHECK(pdos_rating_read(&g_rt, m_read) == 0 && g_rt.names[0][0] == '\0', "unreadable: 0, the texts empty");
    g_unreadable = 0;
}

static PdosReplayMap g_rm;
static PdosReplayCities g_rc;

static void test_replay_pure(void)
{
    static const uint8_t log[] = {0x15u, 0x07u, 1u, 2u, 10u, 11u,      /* type 1, turn 507h: 4 bytes */
                                  0x20u, 0x08u, 3u,                    /* type 2: 1 */
                                  0x50u, 0x09u, 1u, 2u,                /* type 5: 2 */
                                  0xB0u, 0x0Au, 1u, 2u, 3u,            /* type B: 3 */
                                  0xC0u, 0x0Bu, 1u, 2u, 3u, 4u,        /* type C: 4 */
                                  0x70u, 0x0Cu,                        /* type 7: 0 */
                                  0x90u, 0x0Du, 0xFFu, 5u, 79u, 2u,    /* type 9: 4 */
                                  0xA0u};                              /* cut */
    static const int next[] = {6, 9, 13, 18, 24, 26, 32};
    PdosReplayEvent e;
    PdosSurf s;
    PdosPort p;
    uint8_t colour[8];
    int16_t dd;
    int at = 0, i, n;
    for (i = 0; i < 7; i++) {
        n = pdos_replay_event(log, (int)sizeof log, at, &e);
        CHECK(n == next[i], "event %d: the next at %d (got %d)", i, next[i], n);
        at = n;
    }
    CHECK(pdos_replay_event(log, (int)sizeof log, 32, &e) == -1 &&
              pdos_replay_event(log, (int)sizeof log, 33, &e) == -1 &&
              pdos_replay_event(NULL, 4, 0, &e) == -1,
          "a cut event, the end, no log: -1");
    (void)pdos_replay_event(log, (int)sizeof log, 0, &e);
    CHECK(e.type == 1u && e.turn == 0x507u && e.civ == 1u && e.name == 2u && e.x == 10u && e.y == 11u,
          "type 1: the turn's 12 bits, civilization, name, x, y");
    (void)pdos_replay_event(log, (int)sizeof log, 26, &e);
    CHECK(e.type == 9u && e.civ == 0xFFu && e.x == 79u && e.y == 2u, "type 9: the same fields");

    CHECK(pdos_replay_dist(0, 79, 0, 0) == 1 && pdos_replay_dist(0, 40, 0, 0) == 40 &&
              pdos_replay_dist(0, 41, 0, 0) == 39 &&
              pdos_replay_dist(10, 13, 10, 14) == 5 && pdos_replay_dist(13, 10, 14, 10) == 5 &&
              pdos_replay_dist(10, 16, 10, 12) == 7,
          "R:1DC4:0289: |dx| wrapped above 40, the larger + the smaller / 2");

    memset(&g_rc, 0, sizeof g_rc);
    for (i = 0; i < PDOS_REPLAY_CITIES; i++) {
        g_rc.owner[i] = -1;
    }
    CHECK(pdos_replay_nearest(&g_rc, 5, 5, &dd) == -1 && dd == 0x3E7, "no city: none, 3E7h");
    g_rc.owner[3] = 2;
    g_rc.x[3] = 8;
    g_rc.y[3] = 5;
    g_rc.owner[7] = 4;
    g_rc.x[7] = 2;
    g_rc.y[7] = 5;
    CHECK(pdos_replay_nearest(&g_rc, 5, 5, &dd) == 3 && dd == 3, "two at distance 3: the first slot (O9:0AA5 jge)");
    CHECK(pdos_replay_nearest(&g_rc, 3, 5, NULL) == 7, "the nearer");

    /* the map: ocean at (0, 1) and (6, 5); body 3 at (7, 5) */
    memset(&g_rm, 0, sizeof g_rm);
    g_rm.water[1][0] = 1u;
    g_rm.water[5][6] = 1u;
    g_rm.body[5][7] = 3u;
    pdos_surf_init(&s, 320, 200, 0);
    pdos_port_init(&p, &s, 1);
    memset(s.px, 0x55, (size_t)s.stride * 200u);
    CHECK(pdos_replay_map_draw(&g_rm, &p) == 48 * 80 - 2, "the land squares of rows 1..48");
    CHECK(at_px(&s, 0, 8) == 1u && at_px(&s, 3, 11) == 1u && at_px(&s, 4, 8) == 8u && at_px(&s, 24, 24) == 1u &&
              at_px(&s, 0, 7) == 0u && at_px(&s, 319, 4) == 0u && at_px(&s, 319, 199) == 8u,
          "O9:0113..0191: the fill in 0, the squares (4 x, 4 y + 4) of rows 1..48 in 1 (ocean) or 8");

    for (i = 0; i < 8; i++) {
        colour[i] = (uint8_t)(20 + i);
    }
    /* the territory of (8, 5): x 3..12, y 2..9 (clamped below 2: y 0 and 1 not drawn) */
    n = pdos_replay_territory(&g_rm, &g_rc, colour, 8, 5, &p);
    CHECK(n == 10 * 8 - 1, "the squares x - 5 .. x + 4, y clamped to 2 .. y + 4, ocean left out (%d)", n);
    CHECK(at_px(&s, 32, 24) == 15u, "the city's own square: 15 (owner 2, not 1)");
    CHECK(at_px(&s, 28, 24) == 8u, "(7, 5) on another body (R:1AEA:1942): 8");
    CHECK(at_px(&s, 24, 24) == 1u, "ocean untouched");
    CHECK(at_px(&s, 40, 24) == 22u && at_px(&s, 32, 12) == 22u, "nearer than 6, the same body: colour[owner]");
    CHECK(at_px(&s, 12, 24) == 24u, "(3, 5): city 7 (owner 4) is nearer");
    CHECK(at_px(&s, 48, 36) == 22u && at_px(&s, 48, 40) == 8u,
          "(12, 8): distance 4 + 3 / 2 = 5: the colour; (12, 9): 4 + 4 / 2 = 6: 8");
    CHECK(at_px(&s, 48, 32) == 22u, "(12, 7): distance 5: colour");
    CHECK(at_px(&s, 32, 8) == 8u && at_px(&s, 32, 4) == 0u, "rows 0 and 1 not drawn (clamp to 2)");
    g_rc.owner[3] = 1;
    (void)pdos_replay_territory(&g_rm, &g_rc, colour, 8, 5, &p);
    CHECK(at_px(&s, 32, 24) == 7u && at_px(&s, 40, 24) == 21u, "civilization 1's city square: 7");
    g_rc.owner[3] = 9;
    (void)pdos_replay_territory(&g_rm, &g_rc, colour, 8, 5, &p);
    CHECK(at_px(&s, 40, 24) == 15u, "an owner outside 0..7: 15");
    g_rc.owner[3] = 0;
    g_rc.x[3] = 78;
    g_rc.y[3] = 48;
    n = pdos_replay_territory(&g_rm, &g_rc, colour, 78, 48, &p);
    CHECK(n == 7 * 6 && at_px(&s, 4 * 79, 4 * 48 + 4) == 20u && at_px(&s, 4 * 78, 4 * 48 + 4) == 15u,
          "at the edge: x up to 79 (no wrap), y up to 48");
    pdos_surf_free(&s);
}

static void test_replay_map_read(void)
{
    setup();
    w16(VA_TBM + 2u * 0x22u, 0x0Au);
    w16(VA_TBM + 2u * 0x23u, 0x0Bu);
    w32(VA_SCRBUF, SCR);
    seg_of(SCR)[3 * 320 + 5] = 0x22u;
    seg_of(SCR)[3 * 320 + 6] = 0x23u;
    seg_of(SCR)[53 * 320 + 5] = 7u;
    CHECK(pdos_replay_map_read(&g_rm, m_read) == 1 && g_rm.water[3][5] == 1u && g_rm.water[3][6] == 0u &&
              g_rm.water[3][4] == 0u && g_rm.body[3][5] == 7u && g_rm.body[3][4] == 0u,
          "GetTerrainType == 0Ah (pixel (x, y) through g_terrainByMapColor), the body pixel (x, y + 50)");
    w32(VA_SCRBUF, SCR | 0xFFE0u);
    memset(seg_of(SCR), 0, 65536u);
    seg_of(SCR)[0xFFE0u + 2u] = 0x22u;
    seg_of(SCR)[0x0008u] = 0x22u;              /* row 0, x 40: past the segment's end, offset 8 */
    seg_of(SCR)[(0xFFE0u + 320u + 1u) & 0xFFFFu] = 0x22u;
    CHECK(pdos_replay_map_read(&g_rm, m_read) == 1 && g_rm.water[0][2] == 1u && g_rm.water[0][40] == 1u &&
              g_rm.water[1][1] == 1u,
          "the page's offset wraps in its segment (11E8:0DF3)");
    g_unreadable = 1;
    CHECK(pdos_replay_map_read(&g_rm, m_read) == 0 && pdos_replay_cities_read(&g_rc, m_read) == 0, "unreadable: 0");
    g_unreadable = 0;
    w16(VA_CITY_OWNER + 2u * 5u, 3u);
    w16(VA_CITY_Y + 2u * 5u, 17u);
    w16(VA_CITY_X + 2u * 5u, 44u);
    CHECK(pdos_replay_cities_read(&g_rc, m_read) == 1 && g_rc.owner[5] == 3 && g_rc.y[5] == 17 && g_rc.x[5] == 44 &&
              g_rc.owner[0] == -1,
          "the city table: owner, y, x");
}

static void test_replay_bar(void)
{
    PdosSurf s;
    PdosPort p;
    char longt[64];
    uint8_t ab[3] = {'A', 'B', 0u};
    int x;
    pdos_surf_init(&s, 320, 200, 0);
    pdos_port_init(&p, &s, 1);
    p.font = 1u;
    memset(s.px, 0x55, (size_t)s.stride * 200u);
    CHECK(pdos_text_width(&p, ab) == 16, "the test font: 8 a glyph");
    pdos_replay_bar(&p, "ab", 1);
    CHECK(count_v(&s, 0u, 4, 1, 12, 4) == 24 && count_v(&s, 0u, 12, 1, 16, 4) == 12 && at_px(&s, 16, 1) == 15u,
          "the human's event: upper-cased (R:2045:298A), drawn at (4, 1) in 0 (R:0182:005C)");
    CHECK(count_v(&s, 15u, 0, 0, 320, 8) == 320 * 8 - 36 && at_px(&s, 0, 8) == 0x55u,
          "the bar (0, 0, 320, 8) in 15 (O9:0945..0959)");
    pdos_replay_bar(&p, "ab", 0);
    CHECK(count_v(&s, 15u, 0, 0, 320, 8) == 320 * 8, "another's event: not upper-cased (the test font has no a, b)");
    memset(longt, 'A', 50u);
    longt[50] = '\0';
    pdos_replay_bar(&p, longt, 0);
    x = 4 + 312;
    CHECK(at_px(&s, x - 1, 1) == 0u && at_px(&s, x, 1) == 15u && at_px(&s, 4, 1) == 0u,
          "cut to 138h by R:1F4D:04F7's rule (O9:0935): 39 glyphs");
    pdos_replay_bar(NULL, "A", 0);
    pdos_replay_bar(&p, NULL, 0);
    pdos_surf_free(&s);
}

static void test_replay_menu_rule(void)
{
    static const uint8_t dos[] = "Q?\n X\n YZ\n";
    static const uint8_t nospace[] = "Q?\nX\n YZ\n";
    CHECK(pdos_replay_menu_same("Q?_X_YZ", dos, (uint32_t)sizeof dos) == 1, "the same words: 1");
    CHECK(pdos_replay_menu_same("Q?_X_YZ", dos, (uint32_t)sizeof dos - 2u) == 1, "the last line feed optional");
    CHECK(pdos_replay_menu_same("Q?_X_YA", dos, (uint32_t)sizeof dos) == 0, "a word differs: 0");
    CHECK(pdos_replay_menu_same("Q?_X", dos, (uint32_t)sizeof dos) == 0 &&
              pdos_replay_menu_same("Q?_X_YZ_W", dos, (uint32_t)sizeof dos) == 0,
          "an item more or fewer: 0");
    CHECK(pdos_replay_menu_same("Q?_X_YZ", nospace, (uint32_t)sizeof nospace) == 0, "an item without its space: 0");
    CHECK(pdos_replay_menu_same("", (const uint8_t *)"", 1u) == 0 && pdos_replay_menu_same(NULL, dos, 4u) == 0 &&
              pdos_replay_menu_same("Q", NULL, 0u) == 0,
          "nothing: 0");
}

/* ================================================================================================================
 * through the module (pdos_scn_report.c)
 * ============================================================================================================= */
static PdosShadow *port_shadow(void)
{
    return pdos_shadow_find(PDOS_SK_BITMAP, BMP, PDOS_RS_DOS);
}

static PdosShadow *wnd_shadow(void)
{
    return pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS);
}

static void open_port(uint32_t ra_dlg, uint32_t ra_port)
{
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, ra_dlg);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, ra_dlg);
    ev_fill(WND, 0u);
    ev_bitmap(BMP, 512, 320);
    argp(0u, PORT);
    pin(OBS_P_GR_PortOpen, ra_port);
    w16(PORT + 0x1Au, BMP);
    pout(OBS_P_GR_PortOpen, ra_port);
    ev_fill(0u, BMP);
}

/* the power graph (row 122): the frame's sites, the polylines at CloseReportScreen's entry */
static void test_graph_module(void)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    PdosSurf *ps;
    const PdosReportDiag *d;
    int16_t a[6];
    uint32_t dropped;
    int j;
    setup();
    w16(VA_TURN, 40u);
    w16(VA_ALIVE, 0x0002u);
    w16(VA_AI, 0u);
    for (j = 0; j < 10; j++) {
        w8(VA_POWER + 8u * (uint32_t)j + 1u, (uint8_t)(10 * j));
    }
    pin(OBS_P_ShowPowerGraph, RA_END);
    CHECK(!pdos_report_shown(), "the graph's entry alone shows nothing");
    argw(0u, 0);
    pin(OBS_P_OpenBlankReportScreen, RA_BLANK);
    open_port(RA_BLANK_DLG, RA_BLANK_PORT);
    ps = shadow_surf(PDOS_SK_BITMAP, BMP);
    d = pdos_report_diag();
    CHECK(pdos_report_shown() && pdos_scene_is_ready(122u) && pdos_scene_is_ready(98u) && logged("report", 122) &&
              logged_dos("report", "O12:0573") && ps != NULL && count_v(ps, 8u, 0, 0, 320, 200) == 320 * 200 &&
              at_px(p0, 160, 100) == 8u,
          "ShowPowerGraph (row 122, O12:0573): D7a's frame in DOS's background 8 (O12:0585; the core passes 0)");
    CHECK(place(RA_G_FRAME, 4, 9, 0x137, 0xB7, 0, "", port_shadow(), a) == 1 && words(a, 4, 9, 0x138, 0xB8, 0),
          "the frame R:1D05:0A05(4, 9, 137h, B7h, 0), inclusive (O12:05A6..05B9)");
    CHECK(place(RA_G_GRID, 54, 9, 54, 0xBF, 8, "", port_shadow(), a) == 1 && words(a, 54, 9, 54, 0xC0, 0),
          "a grid line to C0h in 0 (O12:05E1..05EE; the core's to BFh in 8)");
    CHECK(place(RA_G_NAME, 8, 20, 0x12, 0, 0, "AB", port_shadow(), a) == 1 && words(a, 8, 20, 12, 0, 0),
          "a civilization's name in [1946h + 2 civ] (the core's civ + 10h; O12:06EF..070B)");
    CHECK(place(RA_G_TITLE, 40, 2, 15, 0, 0, "AB", port_shadow(), a) == 0 && at_px(ps, 0x64, 2) == 15u &&
              at_px(ps, 0x64, 5) == 0u && at_px(ps, 40, 2) == 8u,
          "the title R:0182:0086 at x 64h, its shadow below in 0, not centred (O12:071B..072B)");
    dropped = d->dropped;
    ev_line();
    CHECK(d->dropped == dropped + 1u && at_px(ps, 160, 96) == 8u, "the core's lines on the port dropped");
    CHECK(d->graphs == 0u, "no polyline before CloseReportScreen");
    pin(OBS_P_CloseReportScreen, RA_CLOSE);
    CHECK(d->graphs == 1u && d->graph_segments == 10u && logged("report_graph", 10) &&
              logged_dos("report_graph", "O12:0733"),
          "CloseReportScreen's entry: the polylines into the port (%u segments)", d->graph_segments);
    CHECK(at_px(ps, 4, 0xC0) == 2u && at_px(ps, 6, 0xC0 - 20) == 2u && at_px(ps, 22, 0xC0 - 180) == 2u,
          "civilization 1's line in its DOS colour (O12:0733..07E8)");
    CHECK(at_px(p0, 6, 0xC0 - 20) == 8u, "not on page 0 before the copy");
    ev_copy();
    CHECK(at_px(p0, 6, 0xC0 - 20) == 2u && at_px(p0, 0x64, 2) == 15u, "the copy shows them on page 0");
    ev_destroy(WND);
    pout(OBS_P_ShowPowerGraph, RA_END);
    CHECK(!pdos_report_shown() && !pdos_scene_is_ready(122u) && pdos_fx_exit_pending() == PDOS_EXIT_NONE,
          "the end: no fade (O12:07F3: R:0866:25D7)");

    setup();
    w16(VA_TURN, 40u);
    pin(OBS_P_ShowPowerGraph, RA_END);
    pin(OBS_P_OpenBlankReportScreen, RA_BLANK);
    open_port(RA_BLANK_DLG, RA_BLANK_PORT);
    g_unreadable = 1;
    pin(OBS_P_CloseReportScreen, RA_CLOSE);
    g_unreadable = 0;
    CHECK(pdos_report_diag()->graphs == 0u && pdos_report_diag()->end_unread == 1u, "an unreadable state: counted");
    ev_destroy(WND);
    pout(OBS_P_ShowPowerGraph, RA_END);
}

static void fame_texts(void)
{
    int i;
    for (i = 0; i < 20; i++) {
        wstr(VA_FAME_NAMES + 25u * (uint32_t)i, i == 18 ? "B" : (i == 17 ? "C" : "A"));
    }
    wstr(VA_FAME_HEADS + 25u * 0u, "B");
    wstr(VA_FAME_HEADS + 25u * 1u, "C");
    wstr(VA_FAME_HEADS + 25u * 2u, "D");
    wstr(VA_FAME_HEADS + 25u * 3u, "A");
    wstr(VA_EXCEEDS, "B");
    wstr(VA_BANG, "D");
}

static void open_rating(int fallback, int score)
{
    argw(0u, fallback);
    argw(1u, score);
    pin(OBS_P_ShowCivilizationRatingRanking, RA_END);
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_RATING_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_RATING_DLG);
}

static void close_rating(void)
{
    ev_destroy(WND);
    pout(OBS_P_ShowCivilizationRatingRanking, RA_END);
}

static uint8_t g_page0[320 * 200];

/* the rating (row 120): page 0 at its dialog's GR_DialogOpen */
static void test_rating_module(void)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    PdosSurf *p2 = &pdos_ma()->page[2];
    PdosDac play;
    PdosRand r;
    const PdosReportDiag *d;
    int16_t base0, base1;
    int16_t a[6];
    int x;
    setup();
    page2_pattern(p2);
    fame_texts();
    w16(VA_DIFFICULTY, 0u);
    pdos_fx_rand(&r, "border", 0u);
    base0 = (int16_t)(0xC0 + (pdos_random(&r, 2) << 5));
    pdos_fx_rand(&r, "border", 1u);
    base1 = (int16_t)(0xC0 + (pdos_random(&r, 2) << 5));
    /* the Score's R:0238:1B44 fade still running when the rating opens */
    fill_dac(&play, 3u, 40u);
    pdos_ma()->dac = play;
    memset(pdos_mn()->dac.v, 0, sizeof pdos_mn()->dac.v);
    pdos_fx_exit_set(PDOS_EXIT_1B44);
    (void)pdos_fx_return(&pdos_ma()->dac, NULL, g_t);
    CHECK(pdos_fx_return_active() && pdos_ma()->dac.v[5][0] == 0u, "a return fade from black runs");

    argw(0u, 7);
    argw(1u, 200);
    pin(OBS_P_ShowCivilizationRatingRanking, RA_END);
    CHECK(!pdos_report_shown() && pdos_fx_return_active(), "its entry alone shows nothing");
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_RATING_DLG);
    d = pdos_report_diag();
    CHECK(pdos_report_shown() && pdos_scene_is_ready(120u) && pdos_scene_is_ready(98u) && pdos_scene_is_ready(25u) &&
              d->ratings == 1u && logged("report", 120) && logged("report_rating", 2) &&
              logged_dos("report_rating", "O3:065D"),
          "ShowCivilizationRatingRanking (row 120, O3:065D): drawn at its GR_DialogOpen, rank 2 (score 200, "
          "difficulty 0)");
    CHECK(!pdos_fx_return_active() && dac_eq(&pdos_ma()->dac, &play) && dac_eq(&pdos_mn()->dac, &play) &&
              pdos_fx_return_diag()->abandoned == 1u,
          "the running fade is completed first (C.9): the N machine takes the play palette, not black");
    CHECK(rect_eq(p0, 0, 0, p2, base0, 120, 8, 8) && rect_eq(p0, 8, 0, p2, base0, 128, 8, 8) &&
              rect_eq(p0, 312, 192, p2, base0 + 24, 120, 8, 8),
          "the border's tiles of instance 0 of the effect \"border\" (base %d)", base0);
    CHECK(rect_eq(p0, 10, 10, p2, 200, 140, 40, 60) && at_px(p0, 81, 5) == p2v(289, 121) && at_px(p0, 80, 10) == 11u,
          "the portraits, texture and bevel from the A machine's page 2");
    x = centred_x("A");
    CHECK(count_v(p0, 7u, x, 184, x + 8, 187) == 24 && count_v(p0, 0u, x + 4, 168, x + 8, 171) == 12 &&
              at_px(p0, x, 168) == 14u && at_px(p0, 160, 100) == 15u,
          "the ladder from the core's names (names[19 - i]), the rank's row recoloured");
    x = centred_x("D");
    CHECK(at_px(p0, x, 6) == 15u, "the heading from the core's g_fameHeadingTexts");
    memcpy(g_page0, p0->px, sizeof g_page0);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_RATING_DLG);
    ev_fill(WND, 0u);
    ev_bitmap(BMP, 512, 320);
    CHECK(place(0x10800900u, 10, 20, 15, 0, 0, "AB", wnd_shadow(), a) == 0, "the core's texts on its window dropped");
    ev_copy();
    CHECK(memcmp(g_page0, p0->px, sizeof g_page0) == 0 && d->dropped >= 2u,
          "its window's events dropped: page 0 holds the DOS screen (%u dropped)", d->dropped);
    close_rating();
    CHECK(!pdos_report_shown() && !pdos_scene_is_ready(120u) && pdos_fx_exit_pending() == PDOS_EXIT_NONE &&
              logged("report_end", PDOS_EXIT_NONE),
          "the end at its window's destruction: no fade (O3:099E: R:0866:25D7)");

    /* the next instance of the effect */
    open_rating(7, 200);
    CHECK(d->ratings == 2u && rect_eq(p0, 0, 0, p2, base1, 120, 8, 8) && rect_eq(p0, 8, 0, p2, base1, 128, 8, 8),
          "a second rating: instance 1's tiles (base %d)", base1);
    close_rating();
    /* the profile's reset: instance 0 again, the same screen */
    setup();
    page2_pattern(p2);
    fame_texts();
    open_rating(7, 200);
    CHECK(memcmp(g_page0, p0->px, sizeof g_page0) == 0, "after the profile's reset: the same screen (pdos_rand)");
    close_rating();

    /* no score, the fallback rank; no rank: no screen */
    setup();
    page2_pattern(p2);
    fame_texts();
    open_rating(0, 0);
    x = centred_x("B");
    CHECK(pdos_report_shown() && logged("report_rating", 0) && count_v(p0, 15u, x, 6, x + 4, 9) == 12,
          "no score: the caller's rank 0, head[0]");
    close_rating();
    setup();
    open_rating(7, 1);
    CHECK(!pdos_report_shown() && pdos_report_diag()->ratings == 0u, "no rank (percentage 0): no screen");
    close_rating();

    /* the portraits read at use: the government's picture on page 2 (D7a) */
    setup();
    page2_pattern(p2);
    fame_texts();
    for (x = 0; x < 160 * 60; x++) {
        g_pic_px[x] = (uint8_t)(100 + x % 50);
    }
    memset(&g_pic, 0, sizeof g_pic);
    g_pic.w = 160u;
    g_pic.h = 60u;
    g_pic.px = g_pic_px;
    g_pic_file = PDOS_F_GOVT1A_PIC;
    open_rating(7, 200);
    CHECK(at_px(p0, 10, 10) == g_pic_px[40] && at_px(p0, 270, 10) == g_pic_px[80],
          "advisors 1 and 2 of the government's portraits (govt1a: Monarchy, ancient)");
    close_rating();
    g_pic_file = -1;
}

/* the replay (row 103): the view's lifecycle */
static void replay_memory(void)
{
    static const uint8_t log[] = {0x10u, 0x05u, 1u, 0u, 10u, 10u,       /* turn 5: civilization 1's city at (10, 10) */
                                  0x20u, 0x06u, 3u,                     /* turn 6: another event */
                                  0x10u, 0x07u, 2u, 1u, 30u, 20u};      /* turn 7: civilization 2's at (30, 20) */
    uint32_t i;
    w16(VA_REPLAY_MODE, 1u);
    w16(VA_REPLAY_LEN, (uint16_t)sizeof log);
    for (i = 0u; i < sizeof log; i++) {
        w8(VA_REPLAY_LOG + i, log[i]);
    }
    w16(VA_TBM + 2u * 0x22u, 0x0Au);
    w32(VA_SCRBUF, SCR);
    seg_of(SCR)[10 * 320 + 9] = 0x22u;         /* (9, 10): ocean */
    seg_of(SCR)[60 * 320 + 12] = 3u;           /* (12, 10): body 3 */
}

static void open_replay_view(void)
{
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_REPLAY_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_REPLAY_DLG);
    ev_bitmap(BMP, 512, 320);
    argp(0u, PORT);
    pin(OBS_P_GR_PortOpen, RA_REPLAY_PORT);
    w16(PORT + 0x1Au, BMP);
    pout(OBS_P_GR_PortOpen, RA_REPLAY_PORT);
}

static void city(int slot, int owner, int x, int y)
{
    w16(VA_CITY_OWNER + 2u * (uint32_t)slot, (uint16_t)owner);
    w16(VA_CITY_X + 2u * (uint32_t)slot, (uint16_t)x);
    w16(VA_CITY_Y + 2u * (uint32_t)slot, (uint16_t)y);
}

static void replay_line(int civ, const char *text)
{
    w16(VA_REPLAY_CIV, (uint16_t)civ);
    wstr(VA_MESSAGE, text);
    pin(OBS_P_ShowReplayLine, RA_REPLAY_LINE);
    pout(OBS_P_ShowReplayLine, RA_REPLAY_LINE);
}

static void poll(void)
{
    pin(OBS_P_PollMouseClick, RA_REPLAY_POLL);
    pout(OBS_P_PollMouseClick, RA_REPLAY_POLL);
}

static void test_replay_module(void)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    const PdosReportDiag *d;
    setup();
    replay_memory();
    memset(p0->px, 0x44, (size_t)p0->stride * 200u);
    pin(OBS_P_RunReplayMenu, RA_END);
    wstr(STR_TEXT, "AB_C_D");
    argp(0u, STR_TEXT);
    pin(OBS_P_ShowTextDialog, RA_REPLAY_ASK);
    d = pdos_report_diag();
    CHECK(!pdos_report_active() && !pdos_scene_is_ready(103u) && d->menu_same == 0u && d->menu_differs == 0u &&
              at_px(p0, 0, 0) == 0x44u,
          "the question first: no N view (D5b's R box over the A frame); no DOS menu without the assets");
    pout(OBS_P_ShowTextDialog, RA_REPLAY_ASK);
    pin(OBS_P_ChooseReplayModeAndOpenWindow, RA_END);
    open_replay_view();
    CHECK(pdos_report_shown() && pdos_scene_is_ready(103u) && pdos_scene_is_ready(98u) && logged("report", 103) &&
              logged_dos("report", "O9:0000") && at_px(p0, 0, 0) == 0u && d->replays == 0u,
          "RunReplayMenu (row 103, O9:0000): the view at its GR_DialogOpen, page 0 in 0");
    pout(OBS_P_ChooseReplayModeAndOpenWindow, RA_END);
    pin(OBS_P_PlayReplay, RA_REPLAY_PLAY);
    CHECK(d->replays == 1u && logged("report_replay", 48 * 80 - 1) && logged_dos("report_replay", "O9:0113"),
          "PlayReplay's entry: the map (%u)", d->replays);
    CHECK(at_px(p0, 36, 44) == 1u && at_px(p0, 40, 44) == 8u && at_px(p0, 0, 4) == 0u && at_px(p0, 319, 199) == 8u,
          "the map's fills: ocean 1, land 8, from row 1");
    ev_fill(WND, 0u);
    ev_fill(0u, BMP);
    ev_copy();
    CHECK(at_px(p0, 40, 44) == 8u && at_px(p0, 0, 4) == 0u, "the core's map on its port and window dropped");
    replay_line(1, "ab");
    CHECK(d->replay_lines == 1u && count_v(p0, 0u, 4, 1, 12, 4) == 24 && at_px(p0, 300, 7) == 15u &&
              at_px(p0, 300, 8) == 8u,
          "ShowReplayLine: the bar, the human's event upper-cased");
    city(0, 1, 10, 10);
    pin(OBS_P_CopyPortToWindow, RA_REPLAY_SQUARE);
    pout(OBS_P_CopyPortToWindow, RA_REPLAY_SQUARE);
    CHECK(d->replay_regions == 1u && d->replay_squares == 99u, "the city event's territory at the first square copy "
          "(%u squares)", d->replay_squares);
    CHECK(at_px(p0, 40, 44) == 7u && at_px(p0, 44, 44) == 2u && at_px(p0, 48, 44) == 8u && at_px(p0, 52, 44) == 2u &&
              at_px(p0, 36, 44) == 1u && at_px(p0, 20, 44) == 2u && at_px(p0, 56, 56) == 2u && at_px(p0, 56, 60) == 8u,
          "O9:0AC8: the city's square 7 (civilization 1), its colour near, 8 on another body or from distance 6, "
          "ocean left");
    city(0, 1, 11, 10);
    pin(OBS_P_CopyPortToWindow, RA_REPLAY_SQUARE);
    CHECK(d->replay_regions == 1u && at_px(p0, 40, 44) == 7u, "once per event");
    city(0, 1, 10, 10);
    poll();
    replay_line(3, "ab");
    CHECK(d->replay_lines == 2u && count_v(p0, 15u, 0, 0, 320, 8) == 320 * 8, "another civilization's event: as is");
    pin(OBS_P_CopyPortToWindow, RA_REPLAY_SQUARE);
    CHECK(d->replay_regions == 1u, "not a city event: no territory");
    pin(OBS_P_PollMouseClick, RA_OTHER_POLL);
    poll();
    city(1, 2, 30, 20);
    poll();
    CHECK(d->replay_regions == 2u && d->replay_squares == 199u && at_px(p0, 124, 84) == 12u &&
              at_px(p0, 120, 84) == 15u,
          "a city event without a square copy: its territory at the poll after it (civilization 2: 12; its city 15)");
    poll();
    CHECK(d->replay_regions == 2u, "past the log's end: nothing");
    ev_destroy(WND);
    CHECK(!pdos_report_shown() && !pdos_scene_is_ready(103u) && pdos_fx_exit_pending() == PDOS_EXIT_NONE &&
              logged_dos("report_end", "O9:0877") && d->ends == 1u,
          "CloseReplayWindow: the view ends (O9:0877, no fade)");
    pin(OBS_P_ShowTextDialog, RA_REPLAY_ASK);
    CHECK(!pdos_report_active(), "the question again over the A frame (RunReplayMenu's loop)");
    w16(VA_REPLAY_MODE, 4u);
    memcpy(g_page0, p0->px, sizeof g_page0);
    open_replay_view();
    CHECK(pdos_report_active() && !pdos_report_shown() && pdos_report_pointer_hidden() && d->quiets == 1u &&
              logged("report_quiet", 103) && !pdos_scene_is_ready(103u),
          "mode 4: quiet (O9:0111, 08A9, 0AD0), the A frame stays");
    pin(OBS_P_PlayReplay, RA_REPLAY_PLAY);
    replay_line(1, "AB");
    ev_fill(WND, 0u);
    poll();
    CHECK(memcmp(g_page0, p0->px, sizeof g_page0) == 0 && d->replays == 1u && d->replay_lines == 2u,
          "mode 4: nothing drawn, the window's events dropped");
    ev_destroy(WND);
    CHECK(!pdos_report_active() && d->ends == 1u, "its end: not shown, nothing ended");
    w16(VA_REPLAY_MODE, 3u);
    open_replay_view();
    CHECK(!pdos_report_active() && !pdos_scene_is_ready(103u) && logged("report_defer", 103) &&
              memcmp(g_page0, p0->px, sizeof g_page0) == 0,
          "mode 3: the view waits (the core's save dialog, row 125, over the A frame; I-report not active)");
    pin(OBS_P_PlayReplay, RA_REPLAY_PLAY);
    CHECK(pdos_report_shown() && pdos_scene_is_ready(103u) && d->replays == 2u && at_px(p0, 36, 44) == 1u,
          "mode 3: the view and the map from PlayReplay (DOS: the map after creating its file, O9:0085)");
    ev_destroy(WND);
    CHECK(!pdos_report_active() && d->ends == 2u, "mode 3: its end");
    pout(OBS_P_RunReplayMenu, RA_END);
    w16(VA_REPLAY_MODE, 1u);
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_REPLAY_DLG);
    CHECK(!pdos_report_active(), "after RunReplayMenu's return: its dialog site does nothing");
    pout(OBS_P_GR_DialogOpen, RA_REPLAY_DLG);
    CHECK(strstr(pdos_report_diag_line(), " graphs 0 graph_segments 0 ratings 0 replays 2 replay_lines 2 "
                                          "replay_regions 2 replay_squares 199 menu_same 0 menu_differs 0 "
                                          "fame_palettes 0 end_unread 0") != NULL,
          "the diag line's D7m counters");

    setup();
    replay_memory();
    pin(OBS_P_RunReplayMenu, RA_END);
    open_replay_view();
    g_unreadable = 1;
    pin(OBS_P_PlayReplay, RA_REPLAY_PLAY);
    replay_line(1, "AB");
    poll();
    g_unreadable = 0;
    CHECK(pdos_report_diag()->replays == 0u && pdos_report_diag()->replay_lines == 0u &&
              pdos_report_diag()->end_unread == 1u,
          "an unreadable state: no map (counted), so no bar and no territory");
    ev_destroy(WND);
    pout(OBS_P_RunReplayMenu, RA_END);
}

/* L26: the Hall of Fame after the game shows in the play palette */
static void test_fame_palette(void)
{
    PdosDac play;
    setup();
    fill_dac(&play, 9u, 30u);
    pdos_ma()->dac = play;
    memset(pdos_mn()->dac.v, 0, sizeof pdos_mn()->dac.v);
    pin(OBS_P_InsertHallOfFameEntry, RA_END);
    CHECK(dac_eq(&pdos_mn()->dac, &play) && pdos_report_diag()->fame_palettes == 1u,
          "InsertHallOfFameEntry's entry: the N machine takes the play palette (R:0238:08A0 loads none)");
    pout(OBS_P_InsertHallOfFameEntry, RA_END);
    memset(pdos_mn()->dac.v, 0, sizeof pdos_mn()->dac.v);
    pdos_fx_exit_set(PDOS_EXIT_1B44);
    (void)pdos_fx_return(&pdos_ma()->dac, NULL, g_t);
    pin(OBS_P_InsertHallOfFameEntry, RA_END);
    CHECK(!pdos_fx_return_active() && dac_eq(&pdos_ma()->dac, &play) && dac_eq(&pdos_mn()->dac, &play) &&
              pdos_report_diag()->fame_palettes == 2u,
          "a return fade still running is completed first");
    pout(OBS_P_InsertHallOfFameEntry, RA_END);
}

/* ================================================================================================================
 * extension D7n: the conqueror ending (O9:0DDE, O9:0F79)
 * ============================================================================================================= */
static void test_conq_slots(void)
{
    static const int want[16] = {0, 6, 1, 5, 2, 4, 3, 7, 13, 8, 12, 9, 11, 10, 7, 13};
    PdosConq c;
    int i, ok = 1;
    int16_t r[4], x, y;
    pdos_conq_reset(&c);
    CHECK(c.count == 0 && c.slot[0] == -1 && c.slot[13] == -1, "O9:0DF4..0E12: the count 0, every place FFh");
    for (i = 0; i < 16; i++) {
        ok &= pdos_conq_add(&c, i % 14) == want[i];
    }
    CHECK(ok && c.count == 16 && c.slot[0] == 0 && c.slot[6] == 1 && c.slot[3] == 6 && c.slot[7] == 0 &&
              c.slot[13] == 1 && c.slot[10] == 13,
          "O9:1254..1299: places 0, 6, 1, 5, 2, 4, 3, then 7, 13, 8, 12, 9, 11, 10, then 7 again (count %d)", c.count);
    c.count = -1;                                /* a byte past 127 (theoretical) */
    CHECK(pdos_conq_add(&c, 5) == 6 && c.count == 0, "a count of FFh: -1 mod 7 odd, place 6 (cbw, idiv)");
    c.count = 127;
    CHECK(pdos_conq_add(&c, 5) == 13 && c.count == -128 && pdos_conq_add(&c, 4) == -1 && c.count == -127,
          "127: 1 -> 6, + 7 = place 13, the byte wraps to -128; -128: -2 -> -1, no place (DOS writes before the "
          "table, not modelled)");
    pdos_conq_cell(9, r);
    pdos_conq_place(10, &x, &y);
    CHECK(r[0] == 57 && r[1] == 167 && r[2] == 27 && r[3] == 33 && x == 146 && y == 7,
          "cell 9: (57, 167, 27, 33); place 10: (146, 7) (O9:10DB..1155)");
    pdos_conq_place(6, &x, &y);
    CHECK(x == 284 && y == 49, "place 6: (284, 49)");
}

static void conq_pics(void)
{
    int x, y, i;
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            g_king_px[y * 320 + x] = (uint8_t)(20 + (x + y) % 200);
            g_slam1_px[y * 320 + x] = (uint8_t)(30 + (3 * x + y) % 100);
        }
    }
    for (y = 67; y < 70; y++) {
        for (x = 181; x < 190; x++) {
            g_king_px[y * 320 + x] = 0u;         /* transparent in the head's top-left corner */
        }
    }
    for (y = 0; y < 67; y++) {
        for (x = 0; x < 197; x++) {
            g_slam2_px[y * 197 + x] = (uint8_t)(140 + (x + 2 * y) % 50);
        }
    }
    memset(&g_king, 0, sizeof g_king);
    g_king.w = 320u;
    g_king.h = 200u;
    g_king.px = g_king_px;
    g_slam1 = g_king;
    g_slam1.px = g_slam1_px;
    memset(&g_slam2, 0, sizeof g_slam2);
    g_slam2.w = 197u;
    g_slam2.h = 67u;
    g_slam2.px = g_slam2_px;
    memset(&g_king_pal, 0, sizeof g_king_pal);
    memset(&g_slam1_pal, 0, sizeof g_slam1_pal);
    g_king_pal.has_m0 = 1u;
    g_slam1_pal.has_m0 = 1u;
    for (i = 0; i < 256; i++) {
        g_king_pal.m0[3 * i] = (uint8_t)(i & 63);
        g_king_pal.m0[3 * i + 1] = 1u;
        g_king_pal.m0[3 * i + 2] = 2u;
        g_slam1_pal.m0[3 * i] = 5u;
        g_slam1_pal.m0[3 * i + 1] = (uint8_t)(i & 63);
        g_slam1_pal.m0[3 * i + 2] = 9u;
    }
    g_conq_pics = 1;
}

static PdosConqPics conq_pp(void)
{
    PdosConqPics pp;
    pp.king = &g_king;
    pp.king_pal = &g_king_pal;
    pp.slam1 = &g_slam1;
    pp.slam2 = &g_slam2;
    pp.slam1_pal = &g_slam1_pal;
    return pp;
}

static uint8_t king_at(int x, int y)
{
    return g_king_px[y * 320 + x];
}

static uint8_t slam1_at(int x, int y)
{
    return g_slam1_px[y * 320 + x];
}

static uint8_t slam2_at(int x, int y)
{
    return g_slam2_px[y * 197 + x];
}

/* the w x h rectangle of surface a at (ax, ay) equals a picture's at (bx, by) */
static int pic_eq(const PdosSurf *a, int ax, int ay, uint8_t (*b)(int, int), int bx, int by, int w, int h)
{
    int x, y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (at_px(a, ax + x, ay + y) != b(bx + x, by + y)) {
                return 0;
            }
        }
    }
    return 1;
}

static void test_conq_draw(void)
{
    PdosMach *m = pdos_mn();
    PdosSurf *p0 = &m->page[0];
    PdosSurf *p1 = &m->page[1];
    PdosConqPics pp;
    PdosConq c;
    PdosDac d;
    int x;
    setup();
    conq_pics();
    pp = conq_pp();
    CHECK(pdos_conq_pics_ok(&pp), "the synthetic pictures are complete");
    pp.slam2 = NULL;
    CHECK(!pdos_conq_pics_ok(&pp), "a missing picture is refused");
    pp = conq_pp();
    pdos_conq_reset(&c);
    c.slot[6] = 9;                               /* an earlier trophy: portrait 9 at place 6 (beside the head) */
    pdos_conq_slam1(m, &pp);
    CHECK(pic_eq(p1, 0, 0, slam1_at, 0, 0, 320, 200), "O9:1059: SLAM1 into page 1");
    CHECK(pdos_conq_show(m, &pp, &c, 96, 25) == 1, "one trophy shown");
    CHECK(pic_eq(p0, 0, 140, slam1_at, 0, 140, 320, 60) && pic_eq(p0, 312, 0, slam1_at, 312, 0, 8, 140),
          "O9:1081: page 1 to page 0 (outside the head and the trophies)");
    CHECK(pic_eq(p1, 0, 133, slam2_at, 0, 0, 197, 67) && at_px(p1, 197, 140) == slam1_at(197, 140),
          "SLAM2 into page 1 at (0, 133), 197 pixels a row (P27: the 198th not drawn)");
    CHECK(pic_eq(p0, 284, 49, slam2_at, 57, 34, 27, 33), "the trophy: cell 9 (57, 167) to place 6 (284, 49)");
    CHECK(at_px(p0, 92, 0) == slam1_at(92, 0) && at_px(p0, 98, 2) == slam1_at(98, 2) &&
              at_px(p0, 100, 3) == king_at(191, 70) && at_px(p0, 200, 120) == king_at(291, 187),
          "the head (181, 67, 139, 133) at (90, 0), colour 0 transparent");
    CHECK(at_px(p0, 96, 23) == king_at(1, 51) && at_px(p0, 154, 71) == king_at(59, 99),
          "the upper mouth (1, 51, 59, 49) at (96, 25 - 2)");
    memset(&d, 0, sizeof d);
    pdos_conq_palette(&d, &pp);
    CHECK(d.v[63][1] == 63u && d.v[64][0] == 0u && d.v[64][1] == 1u && d.v[143][0] == 15u && d.v[144][0] == 5u,
          "O9:1208..1242: SLAM1.PAL with KING's entries 64..143");
    CHECK(pdos_conq_add(&c, 2) == 0 && pdos_conq_rebuild(m, &pp, &c) == 2, "the trophy's place 0; page 1 rebuilt");
    CHECK(pic_eq(p1, 8, 49, slam2_at, 57, 0, 27, 33) && pic_eq(p1, 284, 49, slam2_at, 57, 34, 27, 33) &&
              pic_eq(p1, 0, 0, slam1_at, 0, 0, 8, 49) && pic_eq(p1, 0, 133, slam2_at, 0, 0, 197, 67),
          "O9:12A3..134C: SLAM1, SLAM2 at y 133, the trophies copied within page 1");
    pdos_conq_lines(m, "A", "AA");
    x = centred_x("A");
    CHECK(at_px(p0, x, 151) == 0x17u && at_px(p0, x, 153) == 0x17u && at_px(p0, x, 154) == 0x14u &&
              at_px(p0, x - 1, 152) == slam1_at(x - 1, 152),
          "line 1 centred: colour 17h at y 151, its 14h row below (R:0182:00B3 at 152 first)");
    x = centred_x("AA");
    CHECK(at_px(p0, x, 167) == 0x17u && at_px(p0, x + 15, 169) == 0x17u && at_px(p0, x, 170) == 0x14u,
          "line 2 at y 167 (and 168)");
    pdos_conq_strip(m, &pp, 96, 25);
    CHECK(rect_eq(p1, 0, 133, p0, 0, 133, 320, 67) && at_px(p0, 96, 23) == king_at(1, 151) &&
              at_px(p1, 96, 23) != king_at(1, 151),
          "O9:1490..14CB: the strip to page 1, then the lower mouth (1, 151, 59, 49) on page 0 only");
    pdos_conq_page1_shown(m);
    CHECK(rect_eq(p0, 0, 0, p1, 0, 0, 320, 200), "O9:1538: page 1 shown");
    pdos_conq_final(m, "A", "AA");
    x = centred_x("A");
    CHECK(at_px(p0, 18, 150) == 0x22u && at_px(p0, 301, 181) == 0x22u && at_px(p0, 17, 150) != 0x22u &&
              at_px(p0, 18, 182) != 0x22u && at_px(p0, x, 151) == 0x17u && at_px(p0, x, 154) == 0x14u,
          "O9:0E5B..0F32: the panel (18, 150, 284, 32) in 22h and the lines");
}

static void conq_open(void)
{
    pin(OBS_P_ShowConquerorEnding, RA_END);
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_CONQ_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_CONQ_DLG);
    ev_bitmap(BMP, 512, 320);
    argp(0u, PORT);
    pin(OBS_P_GR_PortOpen, RA_CONQ_PORT);
    w16(PORT + 0x1Au, BMP);
    pout(OBS_P_GR_PortOpen, RA_CONQ_PORT);
}

static void conq_leader(int victim, int tribe, int year)
{
    w16(VA_PLAYER_CIV_ID + 2u * (uint32_t)victim, (uint16_t)tribe);
    w8(VA_TRIBE_PORTRAIT + (uint32_t)tribe, (uint8_t)((tribe + 2) % 14));
    argw(0u, victim);
    argw(1u, year);
    pin(OBS_P_ShowConqueredCivLeader, RA_CL_ENTRY);
}

static void conq_text(uint32_t ra, const char *s)
{
    wstr(STR_TEXT, s);
    argp(0u, STR_TEXT);
    pin(OBS_P_DrawCenteredShadowedScreenText, ra);
    pout(OBS_P_DrawCenteredShadowedScreenText, ra);
}

static void conq_copy(uint32_t ra)
{
    pin(OBS_P_CopyPortToWindow, ra);
    ev_copy();
    pout(OBS_P_CopyPortToWindow, ra);
}

static void conq_advance(uint64_t us)
{
    g_t += us;
    pdos_report_advance(g_t);
}

/* a copy of the claimed port's bitmap to another bitmap */
static void ev_copy_to(uint16_t dst)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.hbmp = dst;
    d.rect.l = 0;
    d.rect.t = 0;
    d.rect.r = 64;
    d.rect.b = 64;
    d.changed = d.rect;
    d.src_hbmp = BMP;
    d.rop = SRCCOPY;
    e.u.draw = &d;
    ev(&e);
}

static void test_conq_module(void)
{
    PdosMach *m = pdos_mn();
    PdosSurf *p0 = &m->page[0];
    PdosSurf *p1 = &m->page[1];
    const PdosReportDiag *d;
    PdosConqPics pp;
    PdosDac play, target;
    int x;
    setup();
    conq_pics();
    pp = conq_pp();
    fill_dac(&play, 3u, 40u);
    pdos_ma()->dac = play;
    memset(p0->px, 7, 320u * 200u);
    conq_open();
    d = pdos_report_diag();
    CHECK(pdos_report_shown() && pdos_scene_is_ready(114u) && pdos_scene_is_ready(98u) && d->conquests == 1u &&
              logged("report", 114) && logged_dos("report", "O9:0DDE") && count_v(p0, 0u, 0, 0, 320, 200) == 64000 &&
              dac_eq(&m->dac, &play),
          "ShowConquerorEnding (row 114, O9:0DDE): its view at its GR_DialogOpen, page 0 filled 0, the play palette");
    ev_fill(WND, 0u);
    ev_bitmap(0x0C20u, 64, 64);                  /* a bitmap of the scene (the background, a leader's port) */
    ev_copy_to(0x0C20u);
    CHECK(count_v(p0, 0u, 0, 0, 320, 200) == 64000 && shadow_surf(PDOS_SK_BITMAP, 0x0C20u) == NULL &&
              d->dropped >= 1u,
          "its window's events dropped; a bitmap made in the scene declined (no shadow from the port's copy)");

    /* the first leader: victim 3 of tribe 0 (portrait 2) */
    conq_leader(3, 0, -1000);
    CHECK(d->conq_leaders == 1u && logged("conq_leader", 2) && d->conq_portrait_differs == 0u,
          "ShowConqueredCivLeader(3, -1000): O9:0F79 for portrait 2 (LEADER_PORTRAIT[g_playerCivId[3]])");
    conq_advance(200000u);
    CHECK(m->dac.v[100][1] < 40u && m->dac.v[100][1] > 0u && !logged("conq_head", 1),
          "the fade to black runs (TX, 5 steps of 6 frames)");
    conq_advance(300000u);
    CHECK(logged("conq_head", 0) && pic_eq(p0, 0, 140, slam1_at, 0, 140, 320, 60) &&
              at_px(p0, 100, 3) == king_at(191, 70) && at_px(p0, 96, 23) == king_at(1, 51),
          "after 30 frames: SLAM1, the head and the upper mouth at the face place (96, 23)");
    conq_text(RA_CL_LINE1, "A");
    conq_text(RA_CL_LINE2, "AA");
    conq_copy(RA_CL_TEXT);
    CHECK(d->conq_texts == 0u && !logged("conq_trophy", 0), "the core's caption before the fade-in's end: it waits");
    conq_advance(800000u);
    memset(&target, 0, sizeof target);
    pdos_conq_palette(&target, &pp);
    x = centred_x("A");
    CHECK(dac_eq(&m->dac, &target) && logged("conq_trophy", 0) && d->conq_trophies == 1u && d->conq_texts == 1u &&
              at_px(p0, x, 151) == 0x17u && at_px(p0, 96, 23) == king_at(1, 151) &&
              pic_eq(p1, 8, 49, slam2_at, 57, 0, 27, 33) && rect_eq(p1, 0, 140, p0, 0, 140, 320, 60),
          "after the fade-in (48 frames): the target palette, trophy place 0, the lines, the strip, the lower mouth");
    conq_copy(RA_CL_WHOLE);
    CHECK(d->conq_dissolves == 1u && logged("conq_dissolve", 0x1E), "the core's whole background: the dissolve");
    conq_advance(4000000u);                      /* M10: 64000 / (8800 / 1Eh) -> 219 frames */
    CHECK(logged("conq_shown", 0) && rect_eq(p0, 0, 0, p1, 0, 0, 320, 200) && pic_eq(p0, 8, 49, slam2_at, 57, 0, 27, 33)
              && at_px(p0, 100, 3) == slam1_at(100, 3) && at_px(p0, x, 151) == 0x17u,
          "the dissolve's end: page 1 shown (the trophy and the lines, no head)");

    /* the second leader: its tail completed at once by the third's entry */
    conq_leader(4, 7, 1500);
    CHECK(logged("conq_leader", 9) && d->conq_leaders == 2u, "the second leader (tribe 7, portrait 9)");
    conq_leader(5, 1, 1600);
    CHECK(d->conq_leaders == 3u && d->conq_trophies == 2u && logged("conq_trophy", 6) && logged("conq_leader", 3),
          "the third's entry completes the second's fades at once (its trophy at place 6), then stops at its wait");
    /* the final strip: the panel and the lines; the trophies compared with the core's */
    conq_advance(1000000u);
    w8(VA_TROPHY_COUNT, 2u);
    memset(seg_of(VA_TROPHY_COUNT + 1u) + ((VA_TROPHY_COUNT + 1u) & 0xFFFFu), 0xFF, 14u);
    w8(VA_TROPHY_COUNT + 1u, 3u);
    w8(VA_TROPHY_COUNT + 1u + 6u, 4u);
    conq_text(RA_CONQ_HAILS, "A");
    conq_text(RA_CONQ_NAME, "AA");
    conq_copy(RA_CONQ_STRIP);
    CHECK(d->conq_finals == 1u && at_px(p0, 18, 150) == 0x22u && at_px(p0, centred_x("AA"), 167) == 0x17u &&
              d->conq_trophy_differs == 1u && logged("conq_final", 3),
          "the final strip (O9:0E5B): the panel and the lines; the third leader's trophy is DOS's alone (count 3, the "
          "core's 2: differs)");
    ev_destroy(WND);
    CHECK(!pdos_report_shown() && !pdos_scene_is_ready(114u) && pdos_fx_exit_pending() == PDOS_EXIT_1B44 &&
              logged("report_end", PDOS_EXIT_1B44),
          "the end at its window's destruction: R:0238:1B44 (O9:0F6A)");
    pout(OBS_P_ShowConquerorEnding, RA_END);

    /* no leader: black, the play palette, the panel */
    setup();
    conq_pics();
    pdos_ma()->dac = play;
    conq_open();
    memset(seg_of(VA_TROPHY_COUNT + 1u) + ((VA_TROPHY_COUNT + 1u) & 0xFFFFu), 0xFF, 14u);   /* the core's: none */
    conq_text(RA_CONQ_HAILS, "A");
    conq_text(RA_CONQ_NAME, "AA");
    conq_copy(RA_CONQ_STRIP);
    d = pdos_report_diag();
    CHECK(d->conq_leaders == 0u && d->conq_finals == 1u && d->conq_trophy_differs == 0u && dac_eq(&m->dac, &play) &&
              at_px(p0, 5, 5) == 0u && at_px(p0, 18, 150) == 0x22u,
          "no leader destroyed by the human: the panel over black in the play palette");
    ev_destroy(WND);
    pout(OBS_P_ShowConquerorEnding, RA_END);
    CHECK(strstr(pdos_report_diag_line(), " conquests 1 conq_leaders 0") != NULL &&
              strstr(pdos_report_diag_line(), " conq_unread 0") != NULL,
          "the diag line's D7n fields");
    g_conq_pics = 0;
}

/* ---- OPT-GFX-EGA-06: the conqueror ending on the EGA driver ----------------------------------------- */
/* an E0 table whose nibbles are 0 only for index 0 (both halves differ for most indices) */
static uint8_t conq_e0(int c)
{
    return c == 0 ? 0u : (uint8_t)(((1 + c % 15) << 4) | (1 + (c * 7) % 15));
}

/* KING and SLAM1 with E0 tables (on 1), KINK and SLAG2 filled; without (on 0) */
static void conq_ega_pics(int on)
{
    PdosPic *pics[2] = {&g_king, &g_slam1};
    int i, c, x, y;
    for (i = 0; i < 2; i++) {
        pics[i]->has_e0 = (uint8_t)on;
        pics[i]->e0_first = 0u;
        pics[i]->e0_last = 255u;
        pics[i]->e0_n = on ? 256u : 0u;
        for (c = 0; c < 256; c++) {
            pics[i]->e0[c] = on ? conq_e0(c) : 0u;
        }
    }
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            g_kink_px[y * 320 + x] = (uint8_t)(1 + (3 * x + y) % 15);
        }
    }
    for (y = 67; y < 70; y++) {
        for (x = 181; x < 190; x++) {
            g_kink_px[y * 320 + x] = 0u;         /* transparent in the head's top-left corner, as KING's */
        }
    }
    for (y = 0; y < 67; y++) {
        for (x = 0; x < 197; x++) {
            g_slag2_px[y * 197 + x] = (uint8_t)(1 + (x + 3 * y) % 15);
        }
    }
    memset(&g_kink, 0, sizeof g_kink);
    g_kink.w = 320u;
    g_kink.h = 200u;
    g_kink.px = g_kink_px;
    memset(&g_slag2, 0, sizeof g_slag2);
    g_slag2.w = 197u;
    g_slag2.h = 67u;
    g_slag2.px = g_slag2_px;
}

/* the EGA colour E#19 writes for index v at (x, y): the pair's high nibble at even x + y (EGA-DRIVER.md 4.1) */
static uint8_t conq_ega(const PdosPic *pic, uint8_t v, int x, int y)
{
    uint8_t e;
    if (!pic->has_e0) {
        return (uint8_t)(v & 15u);
    }
    e = pic->e0[v];
    return ((x + y) & 1) == 0 ? (uint8_t)(e >> 4) : (uint8_t)(e & 15u);
}

static uint8_t slam1_ega(int x, int y)
{
    return conq_ega(&g_slam1, slam1_at(x, y), x, y);
}

static uint8_t king_ega(int x, int y)
{
    return conq_ega(&g_king, king_at(x, y), x, y);
}

static uint8_t kink_at(int x, int y)
{
    return g_kink_px[y * 320 + x];
}

static uint8_t slag2_at(int x, int y)
{
    return g_slag2_px[y * 197 + x];
}

static int all_ega(const PdosSurf *s)
{
    int x, y, ok = 1;
    for (y = 0; y < s->h; y++) {
        for (x = 0; x < s->w; x++) {
            ok &= at_px(s, x, y) < 16u;
        }
    }
    return ok;
}

static void test_conq_ega(void)
{
    PdosMach *m;
    PdosSurf *p0, *p1;
    PdosConqPics pp;
    PdosConq c;
    PdosDac play;
    const PdosReportDiag *d;
    int16_t r[4];
    int x;
    setup();
    conq_pics();
    conq_ega_pics(1);
    pdos_ega_select(1);                          /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    m = pdos_mn();
    p0 = &m->page[0];
    p1 = &m->page[1];

    /* the pure drawing with what conq_leader gives for portrait 0 on EGA: KINK00 and SLAG2 */
    pp = conq_pp();
    pp.king = &g_kink;
    pp.slam2 = &g_slag2;
    pdos_conq_reset(&c);
    c.slot[6] = 9;
    pdos_conq_slam1(m, &pp);
    CHECK(pic_eq(p1, 0, 0, slam1_ega, 0, 0, 320, 200), "EGA: SLAM1 into page 1 through its E0 table (O9:1059)");
    CHECK(pdos_conq_show(m, &pp, &c, 96, 25) == 1, "EGA: one trophy shown");
    CHECK(pic_eq(p1, 0, 133, slag2_at, 0, 0, 197, 67) && at_px(p1, 197, 140) == slam1_ega(197, 140),
          "EGA: SLAG2 (no E0: its own colours) into page 1 at (0, 133) (O9:10B1..10CE)");
    CHECK(pic_eq(p0, 284, 49, slag2_at, 57, 34, 27, 33), "EGA: the trophy: cell 9 of SLAG2 to place 6");
    CHECK(at_px(p0, 92, 0) == slam1_ega(92, 0) && at_px(p0, 98, 2) == slam1_ega(98, 2) &&
              at_px(p0, 100, 3) == kink_at(191, 70) && at_px(p0, 200, 120) == kink_at(291, 187) &&
              at_px(p0, 96, 23) == kink_at(1, 51) && at_px(p0, 154, 71) == kink_at(59, 99),
          "EGA: KINK00's head and upper mouth (no E0), colour 0 transparent over SLAM1's EGA colours");
    pdos_conq_lines(m, "A", "AA");
    x = centred_x("A");
    CHECK(at_px(p0, x, 151) == 15u && at_px(p0, x, 153) == 15u && at_px(p0, x, 154) == 4u,
          "EGA: line 1 in 0Fh (O9:13FB), its 14h row in 4 (write mode 2: bits 0..3)");
    pdos_conq_final(m, "A", "AA");
    CHECK(at_px(p0, 18, 150) == 7u && at_px(p0, 301, 181) == 7u && at_px(p0, 17, 150) != 7u &&
              at_px(p0, x, 151) == 15u && at_px(p0, x, 154) == 4u && all_ega(p0) && all_ega(p1),
          "EGA: the final panel in 7 (O9:0E67), its lines in 0Fh; every pixel of pages 0 and 1 below 16");

    /* the stream: KINK00 for portrait 0, KING02 through its E0 table for portrait 2, the play palette throughout */
    setup();
    conq_pics();
    conq_ega_pics(1);
    pdos_ega_select(1);
    m = pdos_mn();
    p0 = &m->page[0];
    p1 = &m->page[1];
    fill_dac(&play, 3u, 40u);
    pdos_ma()->dac = play;
    conq_open();
    d = pdos_report_diag();
    CHECK(pdos_report_shown() && count_v(p0, 0u, 0, 0, 320, 200) == 64000 && dac_eq(&m->dac, &play),
          "EGA: ShowConquerorEnding: page 0 filled 0, the play palette");
    conq_leader(3, 12, -1000);                   /* tribe 12: portrait 0 */
    conq_advance(20000u);
    CHECK(logged("conq_leader", 0) && logged("conq_head", 0) && dac_eq(&m->dac, &play) &&
              at_px(p0, 100, 3) == kink_at(191, 70) && pic_eq(p0, 0, 140, slam1_ega, 0, 140, 320, 60),
          "EGA: portrait 0: no fade to black (O9:1069), KINK00's head over SLAM1 at once, the DAC kept");
    conq_text(RA_CL_LINE1, "A");
    conq_text(RA_CL_LINE2, "AA");
    conq_copy(RA_CL_TEXT);
    conq_advance(20000u);
    x = centred_x("A");
    pdos_conq_cell(0, r);
    CHECK(logged("conq_trophy", 0) && d->conq_trophies == 1u && d->conq_texts == 1u && dac_eq(&m->dac, &play) &&
              at_px(p0, x, 151) == 15u && pic_eq(p1, 8, 49, slag2_at, r[0], r[1] - 133, r[2], r[3]),
          "EGA: no palette and no fade-in (O9:11F1): trophy place 0 from SLAG2's cell 0, the lines in 0Fh");
    conq_copy(RA_CL_WHOLE);
    conq_advance(4000000u);
    CHECK(logged("conq_shown", 0) && rect_eq(p0, 0, 0, p1, 0, 0, 320, 200) && dac_eq(&m->dac, &play),
          "EGA: the dissolve's end: page 1 shown");
    conq_leader(4, 0, 1500);                     /* tribe 0: portrait 2 */
    conq_advance(20000u);
    CHECK(logged("conq_leader", 2) && at_px(p0, 100, 3) == king_ega(191, 70) &&
              at_px(p0, 96, 23) == king_ega(1, 51) && dac_eq(&m->dac, &play),
          "EGA: portrait 2: KING02 (E0) through its table at the picture's place");
    ev_destroy(WND);
    pout(OBS_P_ShowConquerorEnding, RA_END);
    CHECK(!pdos_report_shown() && pdos_fx_exit_pending() == PDOS_EXIT_1B44 && dac_eq(&m->dac, &play),
          "EGA: the end: R:0238:1B44, the DAC never touched");
    conq_ega_pics(0);
    g_conq_pics = 0;
}

/* ---- OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.19): the endings on the PC-98 driver's machine (pages 640 x
 * 400, PC-98 pixels): the power graph's polylines, the rating ladder, the replay's bar, the conqueror ending's
 * helpers, and the conquered leader through the module (without the PC-98 files: their absence counted) -------- */
static PdosMach g_m98, g_a98;

static void p98_machines(void)
{
    pdos_mach_init(&g_m98);
    pdos_mach_set_p98(&g_m98, 1);
    pdos_mach_init(&g_a98);
}

static void test_p98_draw(void)
{
    PdosSurf s;
    PdosPort p, *p0;
    PdosRand r, rr;
    PdosSurf *s0, *s2;
    int j, x, y, ok;
    /* the power graph (OVL13 1000:07F3..0821): one PC-98 pixel wide, DOS's points doubled */
    memset(&g_gs, 0, sizeof g_gs);
    for (j = 0; j < 9; j++) {
        g_gs.colour[j] = (uint8_t)(j + 1);
    }
    g_gs.turn = 40;
    g_gs.samples = 10;
    g_gs.alive = 0x0002u;
    for (j = 0; j < 10; j++) {
        g_gs.power[8 * j + 1] = (uint8_t)(10 * j);
    }
    pdos_surf_init(&s, 640, 400, 0);
    s.k = 2u;
    pdos_port_init(&p, &s, 2);
    CHECK(pdos_graph_lines(&g_gs, &p) == 10 && at_px(&s, 8, 384) == 2u && at_px(&s, 12, 344) == 2u &&
              at_px(&s, 44, 24) == 2u && count_v(&s, 2u, 0, 0, 640, 400) == 1 + 9 * 40,
          "PC-98: the polyline (4 j + 8, 180h - 2 v) one pixel wide (DrawLine 1321:0008; %d pixels)",
          count_v(&s, 2u, 0, 0, 640, 400));
    pdos_surf_free(&s);

    /* the rating ladder (OVL05 1000:0778) */
    p98_machines();
    page2_pattern(&g_a98.page[2]);
    rating_texts(&g_rt);
    p0 = pdos_mach_port(&g_m98, 0);
    s0 = &g_m98.page[0];
    pdos_srand(&r, 77u);
    rr = r;
    pdos_rating_draw(&g_a98, p0, &r, &g_rt, 2, 200, 4);
    CHECK(memcmp(&r, &rr, sizeof r) == 0 && at_px(s0, 0, 0) == 15u && at_px(s0, 6, 6) == 15u &&
              at_px(s0, 20, 20) == 15u && at_px(s0, 540, 20) == 15u && at_px(s0, 639, 399) == 15u,
          "PC-98 ladder: the screen in 15, its three rectangles in 15 (154C:2D4A), no border (no draw), no portraits");
    CHECK(at_px(s0, 162, 10) == 2u && at_px(s0, 479, 30) == 2u && at_px(s0, 300, 61) == 2u && at_px(s0, 480, 30) == 15u
              && at_px(s0, 300, 62) == 15u,
          "PC-98 ladder: the texture a flat (160, 8, 320, 54) in 2 (22FF:0450)");
    CHECK(at_px(s0, 160, 8) == 8u && at_px(s0, 200, 8) == 8u && at_px(s0, 478, 30) == 8u && at_px(s0, 160, 30) == 11u &&
              at_px(s0, 200, 60) == 11u && at_px(s0, 200, 9) == 2u && at_px(s0, 477, 30) == 2u,
          "PC-98 ladder: the bevel (160, 8, 318, 52, 11, 8) one pixel wide (2243:0A20)");
    CHECK(at_px(s0, 161, 334) == 14u && at_px(s0, 478, 349) == 14u && at_px(s0, 159, 334) == 15u &&
              at_px(s0, 161, 350) == 15u && at_px(s0, 161, 333) == 15u,
          "PC-98 ladder: rank 2's row recoloured 15 -> 14 over (160, 334, 320, 16) (1358:1ED0)");

    /* the replay's bar (OVL11 1000:0972) */
    pdos_surf_init(&s, 640, 400, 0);
    s.k = 2u;
    memset(s.px, 0x55, (size_t)s.stride * 400u);
    pdos_port_init(&p, &s, 2);
    p.font = 1u;
    pdos_replay_bar(&p, "a", 1);
    CHECK(count_v(&s, 0u, 4, 1, 20, 7) == 96 && at_px(&s, 3, 1) == 15u && at_px(&s, 4, 0) == 15u &&
              at_px(&s, 20, 1) == 15u && at_px(&s, 4, 7) == 15u && count_v(&s, 15u, 0, 0, 640, 16) == 640 * 16 - 96 &&
              at_px(&s, 0, 16) == 0x55u,
          "PC-98 bar: (0, 0, 640, 16) in 15, the text at PC-98 pixel (4, 1) (DOS's numbers undoubled)");
    pdos_surf_free(&s);

    /* the conqueror's helpers */
    CHECK(pdos_conq98_sprite(0) == 0 && pdos_conq98_sprite(2) == 2 && pdos_conq98_sprite(3) == 2 &&
              pdos_conq98_sprite(4) == 3 && pdos_conq98_sprite(13) == 12 && pdos_conq98_sprite(14) == -1 &&
              pdos_conq98_sprite(-1) == -1,
          "PC-98: SLAM2.SPC's sprite of a portrait: i < 3 ? i : i - 1 (portraits 2 and 3 share sprite 2)");
    CHECK(pdos_conq98_x(0) == 14 && pdos_conq98_x(1) == 566 && pdos_conq98_x(2) == 106 && pdos_conq98_x(3) == 474 &&
              pdos_conq98_x(4) == 198 && pdos_conq98_x(5) == 382 && pdos_conq98_x(6) == 290 &&
              pdos_conq98_x(7) == -1 && pdos_conq98_x(-1) == -1,
          "PC-98: D:40C8, the trophy's x by the victim (victim 7: none)");
    s2 = &g_m98.page[2];
    memset(s0->px, 0, (size_t)s0->stride * 400u);
    pdos_conq98_lines(&g_m98, "A", "AA", 0);
    x = 2 * centred_x("A");
    CHECK(at_px(s0, 36, 300) == 7u && at_px(s0, 603, 363) == 7u && at_px(s0, 35, 300) == 0u &&
              at_px(s0, 604, 300) == 0u && at_px(s0, 36, 364) == 0u && at_px(s0, 36, 299) == 0u,
          "PC-98 leader: the panel (36, 300, 568, 64) in 7 (1000:1376)");
    CHECK(at_px(s0, x, 302) == 15u && at_px(s0, x + 15, 307) == 15u && at_px(s0, x, 308) == 4u &&
              at_px(s0, x, 301) == 7u && at_px(s0, x - 1, 302) == 7u,
          "PC-98 leader: line 1 at (320, 302) in 0Fh over its shadow at 303 in 14h (a page keeps 4)");
    x = 2 * centred_x("AA");
    CHECK(at_px(s0, x, 337) == 15u && at_px(s0, x + 31, 342) == 15u && at_px(s0, x, 343) == 4u &&
              at_px(s0, x, 336) == 7u,
          "PC-98 leader: line 2 at (320, 337), its shadow at 338 (DOS's doubled 334 / 336 moved down)");
    pdos_conq98_lines(&g_m98, "A", "AA", 1);
    x = 2 * centred_x("A");
    CHECK(at_px(s0, x, 303) == 15u && at_px(s0, x, 308) == 15u && at_px(s0, x, 309) == 8u && at_px(s0, x, 302) == 7u,
          "PC-98 final: line 1 at (320, 303) in 0Fh, its shadow at 304 in 28h (8)");
    for (y = 0; y < 400; y++) {
        for (x = 0; x < 640; x++) {
            s0->px[(size_t)y * (size_t)s0->stride + (size_t)x] = (uint8_t)((x + 3 * y) & 15);
        }
    }
    memset(s2->px, 9, (size_t)s2->stride * 400u);
    CHECK(pdos_conq98_strip(&g_m98, NULL, 5, 1) == 0 && rect_eq(s2, 0, 266, s0, 0, 266, 640, 134) &&
              count_v(s2, 9u, 0, 0, 640, 266) == 640 * 266,
          "PC-98: the strip (0, 266, 640, 134) of page 0 to page 2 (1000:14B6), the rows above kept; no sprite file");
    pdos_conq98_bg(&g_m98);
    CHECK(rect_eq(s0, 0, 0, s2, 0, 0, 640, 400), "PC-98: page 2 to page 0 whole (1000:11F0, 1537)");
    {
        uint8_t pal[16][3];
        memset(pal, 3, sizeof pal);
        ok = pdos_conq98_slam1(&g_m98, NULL, pal);
        CHECK(!ok && pal[15][0] == 3u, "PC-98: no SLAM1.PIC: nothing loaded, the palette untouched");
    }
    pdos_mach_free(&g_m98);
    pdos_mach_free(&g_a98);
}

static void test_conq98_module(void)
{
    PdosMach *m;
    PdosSurf *p0, *p2;
    const PdosReportDiag *d;
    PdosDac play, want;
    uint8_t rgb4[16][3];
    int i, x, black;
    setup();
    conq_pics();
    pdos_mach_set_p98(pdos_mn(), 1);
    pdos_ega_select(1);                          /* as the real profile's PC-98 driver (pdos_profile.c) */
    m = pdos_mn();
    p0 = &m->page[0];
    p2 = &m->page[2];
    fill_dac(&play, 3u, 40u);
    pdos_ma()->dac = play;
    memset(p2->px, 9, (size_t)p2->stride * 400u);
    conq_open();
    d = pdos_report_diag();
    CHECK(pdos_report_shown() && count_v(p0, 0u, 0, 0, 640, 400) == 640 * 400 && dac_eq(&m->dac, &play),
          "PC-98: ShowConquerorEnding: page 0 (640 x 400) black (OVL11 1000:0FF6), the play palette");
    conq_leader(3, 0, -1000);
    CHECK(d->conq_leaders == 1u && logged("conq_leader", 2) && d->conq_pic_missing == 1u,
          "PC-98: ShowConqueredCivLeader: OVL11 1000:1160 for portrait 2 (SLAM2.SPC missing: counted)");
    conq_advance(100000u);
    CHECK(m->dac.v[1][1] < play.v[1][1] && m->dac.v[1][1] > 0u && !logged("conq_head", 0),
          "PC-98: the 16-pass fade out runs (root 1000:06A6, a pass a frame)");
    conq_advance(300000u);
    CHECK(logged("conq_head", 0) && d->conq_pic_missing == 2u && count_v(p0, 9u, 0, 0, 640, 400) == 640 * 400,
          "PC-98: then page 2 to page 0 (no SLAM1.PIC: counted, page 2 as it was), the fade in");
    conq_text(RA_CL_LINE1, "A");
    conq_text(RA_CL_LINE2, "AA");
    conq_copy(RA_CL_TEXT);
    conq_advance(800000u);
    pdos_p98_rgb4_of_dac(&play, rgb4);
    want = play;
    pdos_p98_dac_rgb4(&want, rgb4);
    black = 0;
    for (i = 0; i < 16; i++) {
        black += memcmp(m->dac.v[i], want.v[i], 3u) != 0;
    }
    x = 2 * centred_x("A");
    CHECK(black == 0 && logged("conq_trophy", 0) && d->conq_trophies == 1u && d->conq_texts == 1u &&
              at_px(p0, 36, 300) == 7u && at_px(p0, x, 302) == 15u && at_px(p0, x, 308) == 4u &&
              rect_eq(p2, 0, 266, p0, 0, 266, 640, 134) && count_v(p2, 9u, 0, 0, 640, 266) == 640 * 266,
          "PC-98: after the fade in (to the colours before it, without SLAM1): trophy place 0, the panel and lines, "
          "the strip to page 2");
    conq_copy(RA_CL_WHOLE);
    CHECK(d->conq_dissolves == 0u && logged("conq_shown", 0) && rect_eq(p0, 0, 0, p2, 0, 0, 640, 400),
          "PC-98: the core's whole background: page 2 to page 0 at once, no dissolve (1000:1537)");
    conq_leader(4, 7, 1500);
    conq_advance(2000000u);
    CHECK(d->conq_leaders == 2u && logged("conq_leader", 9) && d->conq_pic_missing == 3u && d->conq_trophies == 2u,
          "PC-98: the second leader (SLAM1 tried once an ending: only SLAM2 counted again)");
    conq_text(RA_CONQ_HAILS, "A");
    conq_text(RA_CONQ_NAME, "AA");
    conq_copy(RA_CONQ_STRIP);
    x = 2 * centred_x("A");
    CHECK(d->conq_finals == 1u && at_px(p0, 36, 300) == 7u && at_px(p0, x, 303) == 15u && at_px(p0, x, 309) == 8u,
          "PC-98: the final strip: the panel, line 1 at 303 over its 28h shadow (OVL11 1000:102A..10F8)");
    ev_destroy(WND);
    pout(OBS_P_ShowConquerorEnding, RA_END);
    CHECK(!pdos_report_shown() && pdos_fx_exit_pending() == PDOS_EXIT_NONE && logged("report_end", PDOS_EXIT_NONE),
          "PC-98: the end without a fade (OVL11 1000:1150: 533C's play palette at once)");
    pdos_mach_set_p98(pdos_mn(), 0);
    pdos_ega_select(0);
    g_conq_pics = 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_font();
    CHECK(pdos_font_parse(g_font, sizeof g_font, &g_set) == PDOS_D_OK && g_set.count == 7,
          "the synthetic font set parses (seven fonts)");
    pdos_glyph_fonts(&g_set);
    test_graph_rule();
    test_graph_read();
    test_rating_rank();
    test_rating_draw();
    test_rating_read();
    test_replay_pure();
    test_replay_map_read();
    test_replay_bar();
    test_replay_menu_rule();
    test_graph_module();
    test_rating_module();
    test_replay_module();
    test_fame_palette();
    test_conq_slots();                           /* extension D7n */
    test_conq_draw();
    test_conq_module();
    test_conq_ega();                             /* OPT-GFX-EGA-06 */
    test_p98_draw();                             /* OPT-GFX-PC98-06 */
    test_conq98_module();
    pdos_report_set_log(NULL, NULL);
    pdos_report_set_u8(NULL);
    pdos_fx_set_log(NULL, NULL);
    pdos_report_set_query(NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    pdos_glyph_fonts(NULL);
    return pdos_check_finish("test_pdos_end");
}
