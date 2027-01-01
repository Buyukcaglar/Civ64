/*
 * test_pdos_leader.c - the DOS leader screen of extension D7k (present/dos/pdos_scn_leader.c, pdos_prov.c's T2, T3
 * and T5 rules; docs/verify/BRIEF-d7.md unit D7k, decisions 9 and 17; docs/dos/SCENES-PLAY.md 7.9):
 *   - the listing's rules: the expressions' KING cells with cells 8, 9, 13 and 14 skipped (O6:1FB3..1FBF) and their
 *     upper and lower rectangles (O6:1FC3..2026), the body (O6:1F56..1F6A), the attendant figures (O6:1EA5..1EBD) and
 *     frames (O6:20D1..20EF), the court style's GOVT / BACK files and the KING files, the animation style
 *     (O6:2380..23AF), the attendant slots by rank (O6:2244..2256), the frames' places (O6:23E2..2454, 2485..24C2);
 *   - the composer O6:21AC on synthetic pictures and tables: BACK on page 1, the figures of the slots at (LEADER_SLOT_X
 *     [s], 34), the body at (90, 0), page 0 the copy of page 1, the DAC the play palette with BACK's entries (KING's
 *     64..143 over them: pdos_recipe_king) over it; a missing picture and a style outside 0..6 counted;
 *   - the frame O6:2362: the attendant frame of every slot at its throne-room place unless it is the one drawn last,
 *     the upper and lower expressions at the portrait's place (y - 2, y + 12h), the bad ones counted;
 *   - pdos_prov's T2 (the body: ExtractScaledTile's device rectangle), T3 (the face cells of the core's 4Fh x 51h grid,
 *     the skipped cells none) and T5 (the attendant frames of the court picture) rules;
 *   - an audience from a synthetic stream through the scene engine, the shadow engine (the owner "palace") and the
 *     module: HoldDiplomaticAudience (row 100), the leader window (dialog 142, row 19), LoadLeaderScreen's entry (the
 *     pointer hidden, the civ's tribe, portrait and rank read), the core's KING and court picture reads, the window's
 *     show (the DOS throne room on page 0, rows 19 and 100 ready: the N frame, the pointer shown, logged), the core's
 *     drawings on the window and on the leader port's bitmap (replaced: followed) absorbed, the idle frames read at
 *     DrawLeaderAnimationFrame's copies, the boxes' font (8 + LEADER_FONT[tribe], 10 -> 3, while g_leaderMood is not
 *     -1) and place (36, 139), the end at the window's destruction (rows back, the exit kind R:0238:1B44, logged);
 *     the portrait the core reads differing from DOS's, a box before the show, a missing picture, an unreadable
 *     state, the audience outside HoldDiplomaticAudience (row 19 alone);
 *   - OPT-GFX-PC98-05 (docs/pc98-graphics-record.md 4.12): the PC-98's portrait of tribe 10, its courts by portrait,
 *     the file names (p 3 -> KING00), the expressions' and the attendant frames' places, the strip's colour words;
 *   - the leader message's box through pdos_reskin (extension D7k's PdosRSpec h8 and at_place): frameless at (36, 139)
 *     with the bars of y 139 and 8-pixel lines over the screen, DOS's line clamp at the place, without the place moved
 *     up, without h8 the font's own line height, removed; the diag's first choice box.
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h), the emulated memory is a table of the
 * test's own and every query is injected (PdosShadowQ, PdosLeaderQ): no emulation runs.  The pictures and tables are
 * synthetic and hand-written; no DOS byte is held.
 * Usage: test_pdos_leader <gamedata> <outdir>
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
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_reskin.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_leader.h"
#include "../present/dos/pdos_scn_palace.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_tl.h"
#include "../present/dos/pdos_ui.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the core's globals the module reads (pdos_scn_leader.c; claude/src) */
#define VA_LEADER_CIV 0x13780058u
#define VA_PORT_BMP 0x1378002Eu                 /* g_leaderPort 1378:0014 + 1Ah */
#define VA_PLAYER_CIV_ID 0x12D84454u
#define VA_CIV_RANK 0x12D83E9Eu
#define VA_LEADER_MOOD 0x1358000Au

/* the call sites (return addresses) of the core's leader functions (claude/src seg 1160) */
#define RA_ANY 0x11680400u                      /* HoldDiplomaticAudience's caller (any) */
#define RA_OPEN_DLG 0x11602256u                 /* GR_DialogOpen(142) in RequestLeaderAudience */
#define RA_LOAD 0x1160225Fu
#define RA_PIC_KING 0x11602AAAu
#define RA_PIC_COURT 0x11602BB5u
#define RA_COPY_ATT 0x11603061u
#define RA_COPY_UPPER 0x1160317Fu
#define RA_COPY_LOWER 0x11603246u
#define RA_COPY_OTHER 0x11602DD0u               /* a CopyPortToWindow elsewhere */
#define RA_MENU 0x11603382u                     /* ShowLeaderMessage's MenuZ */
#define RA_CLOSE 0x11602E10u                    /* GR_DialogClose in CloseLeaderScreen */

/* the test's own far pointers */
#define ARGS 0x30000100u
#define FRAME_BP 0x31000200u                    /* DrawLeaderAnimationFrame's bp: its rectangle at bp - 16h */

#define WND 0x0142u                             /* the leader window (dialog 142) */
#define WND2 0x0143u
#define BMP 0x0C10u                             /* the leader port's bitmap */
#define BMP2 0x0C20u                            /* its replacement (GR_PortDataToBitmap 1160:2DC2) */
#define BG 5u                                   /* BACK's synthetic pixels */

#define W 320
#define H 200

/* ---- the emulated memory ------------------------------------------------------------------------------- */
#define NSEG 5
static const uint16_t g_sel[NSEG] = {0x1378u, 0x12D8u, 0x1358u, 0x3000u, 0x3100u};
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

/* the audience's civ in the core's memory */
static void mem_civ(int civ, int tribe, int rank)
{
    w16(VA_LEADER_CIV, (uint16_t)civ);
    w16(VA_PLAYER_CIV_ID + 2u * (uint32_t)civ, (uint16_t)tribe);
    w16(VA_CIV_RANK + 2u * (uint32_t)civ, (uint16_t)rank);
}

/* ---- the synthetic pictures and tables ---------------------------------------------------------------- */
static uint8_t g_govt_px[W * H];
static uint8_t g_back_px[W * H];
static uint8_t g_king_px[W * H];
static uint8_t g_kink_px[W * H];
static PdosPic g_govt, g_back, g_back_pal, g_king, g_king_pal;
static PdosPic g_kink;                          /* KINK00/KINK03: a 16-colour picture without E0 (OPT-GFX-EGA-05) */
static int g_missing = -1;                      /* a file the store does not give */
static int g_asked_govt = -1, g_asked_back = -1, g_asked_king = -1;

static void build_pics(void)
{
    int x, y, i;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            g_govt_px[y * W + x] = (uint8_t)(((x * 3 + y * 5) % 7 == 0) ? 0 : 16 + (x + 2 * y) % 200);
            g_king_px[y * W + x] = (uint8_t)(((x + y) % 6 == 0) ? 0 : 30 + (x * 11 + y * 3) % 200);
            g_kink_px[y * W + x] = (uint8_t)((x + 3 * y) % 16);
        }
    }
    memset(g_back_px, BG, sizeof g_back_px);
    memset(&g_govt, 0, sizeof g_govt);
    g_govt.w = W;
    g_govt.h = H;
    g_govt.px = g_govt_px;
    g_back = g_govt;
    g_back.px = g_back_px;
    g_king = g_govt;
    g_king.px = g_king_px;
    g_kink = g_govt;
    g_kink.px = g_kink_px;
    memset(&g_back_pal, 0, sizeof g_back_pal);
    g_back_pal.has_m0 = 1u;
    g_back_pal.m0_first = 0u;
    g_back_pal.m0_last = 199u;                  /* entries 200..255 stay the play palette's */
    g_king_pal = g_back_pal;
    g_king_pal.m0_last = 255u;
    for (i = 0; i < 768; i++) {
        g_back_pal.m0[i] = (uint8_t)((i * 7) % 64);
        g_king_pal.m0[i] = (uint8_t)(63 - i % 64);
    }
}

static const PdosPic *q_pic(int file)
{
    if (file == g_missing) {
        return NULL;
    }
    if (file >= PDOS_F_GOVT0A_PIC && file <= PDOS_F_GOVT3A_PIC) {
        g_asked_govt = file;
        return &g_govt;
    }
    if (file >= PDOS_F_BACK0A_PIC && file <= PDOS_F_BACK3A_PIC) {
        g_asked_back = file;
        return &g_back;
    }
    if (file >= PDOS_F_BACK0A_PAL && file <= PDOS_F_BACK3A_PAL) {
        return &g_back_pal;
    }
    if (file >= PDOS_F_KING00_PIC && file <= PDOS_F_KING13_PIC) {
        g_asked_king = file;
        return &g_king;
    }
    if (file == PDOS_F_KINK00_PIC || file == PDOS_F_KINK03_PIC) {
        g_asked_king = file;
        return &g_kink;
    }
    if (file >= PDOS_F_KING00_PAL && file <= PDOS_F_KING13_PAL) {
        return &g_king_pal;
    }
    return NULL;
}

/* synthetic tables: the slots' x (20, 70, 220, 270); the throne-room words giving the attendant frame of slot s at
   (LEADER_SLOT_X[s] + 6 + as, 38) and the expressions of portrait p at (115 + p, 37); LEADER_PORTRAIT[t] = (t + 3) mod
   14; LEADER_FONT[t] = t mod 3 */
static const uint16_t SLOT_X[4] = {20u, 70u, 220u, 270u};

static uint16_t q_u16(int table, uint32_t i)
{
    uint32_t v = (i / 2u) % 4u;
    uint32_t as = i / 8u;
    switch (table) {
    case PDOS_T_LEADER_SLOT_X:
        return i < 4u ? SLOT_X[i] : 0u;
    case PDOS_T_LEADER_ATTEND_X:
        return i >= 56u ? 0u : (i % 2u == 0u ? (uint16_t)(0x50u * v + 10u + as) : (uint16_t)(0xA0u + 4u));
    case PDOS_T_LEADER_ATTEND_Y:
        return i >= 56u ? 0u : (i % 2u == 0u ? (uint16_t)(0x64u + 6u) : (uint16_t)(0x19u * v + 2u));
    case PDOS_T_LEADER_FACE_X:
        return i >= 28u ? 0u : (i % 2u == 0u ? (uint16_t)(0xB4u + 30u + i / 2u) : 5u);
    case PDOS_T_LEADER_FACE_Y:
        return i >= 28u ? 0u : (i % 2u == 0u ? (uint16_t)(0x40u + 40u) : 3u);
    default:
        return 0u;
    }
}

static uint8_t q_u8(int table, uint32_t i)
{
    if (table == PDOS_T_LEADER_PORTRAIT && i < 16u) {
        return (uint8_t)((i + 3u) % 14u);
    }
    if (table == PDOS_T_LEADER_FONT && i < 16u) {
        return (uint8_t)(i % 3u);
    }
    return 0u;
}

static const PdosLeaderQ g_lq = {m_read, q_pic, q_u16, q_u8};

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
    if (hwnd != WND && hwnd != WND2) {
        return 0;
    }
    *w = 512;
    *h = 320;
    return 1;
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, m_read, NULL};

/* ---- the step log ------------------------------------------------------------------------------------- */
#define LOG_MAX 32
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

/* ---- events and probes: pdos_profile.c's order ---------------------------------------------------------- */
static uint64_t g_t;

static void ev(ObsEvent *e)
{
    pdos_scene_on_event(e);
    pdos_palace_on_event(e);
    pdos_leader_on_event(e);
    pdos_shadow_on_event(e);
}

static void pin(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_scene_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_palace_on_probe(&p);
    pdos_leader_on_probe(&p);
}

static void pout(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_shadow_on_probe(&p);
    pdos_palace_on_probe(&p);
    pdos_leader_on_probe(&p);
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

static void ev_simple(uint16_t type, uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(type, hwnd, g_t += 100u);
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

/* a BITBLT from a memory bitmap to the window (the leader port shown) */
static void ev_blt_to_window(uint16_t hwnd, uint16_t src)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.screen = 1u;
    d.src_hbmp = src;
    d.rop = 0x00CC0020u;
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* one of DrawLeaderAnimationFrame's copies: its arguments at bp + 6, 8, 0Ah, the copy's rectangle at bp - 16h */
static void idle_copy(uint32_t ra, int upper, int lower, int attendant)
{
    w16(FRAME_BP + 6u, (uint16_t)(int16_t)upper);
    w16(FRAME_BP + 8u, (uint16_t)(int16_t)lower);
    w16(FRAME_BP + 0x0Au, (uint16_t)(int16_t)attendant);
    argp(4u, FRAME_BP - 0x16u);
    pin(OBS_P_CopyPortToWindow, ra);
    pout(OBS_P_CopyPortToWindow, ra);
}

/* ---- pixels ------------------------------------------------------------------------------------------------ */
static uint8_t at_px(const PdosSurf *s, int x, int y)
{
    return s != NULL ? s->px[(size_t)y * (size_t)s->stride + (size_t)x] : 0xEEu;
}

static int diff_surf(const PdosSurf *a, const PdosSurf *b)
{
    int x, y, n = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            n += at_px(a, x, y) != at_px(b, x, y);
        }
    }
    return n;
}

/* the expected canvas: a machine of the test's own (page 0) */
static PdosMach g_exp;
static int g_ega_ref;                           /* 1: the pictures as E#19 wrote them, through their E0 tables */
static const PdosPic *g_exp_king = &g_king;     /* the portrait picture of exp_room */

/* page 0 filled with v; on EGA as BACK's rows of v through BACK's E0 table */
static void exp_fill(uint8_t v)
{
    PdosSurf *s = &g_exp.page[0];
    int x, y;
    for (y = 0; y < s->h; y++) {
        memset(s->px + (size_t)y * (size_t)s->stride, v, (size_t)s->w);
        for (x = 0; g_ega_ref && x < s->w; x++) {
            s->px[(size_t)y * (size_t)s->stride + (size_t)x] = pdos_ega_pic_px(&g_back, v, x, y);
        }
    }
}

/* G#32 as the test reads the listing: the picture's rectangle at (x, y), colour 0 transparent */
static void exp_blit(int x, int y, const PdosPic *pic, int sx, int sy, int w, int h)
{
    PdosSurf *s = &g_exp.page[0];
    int r, c;
    for (r = 0; r < h; r++) {
        for (c = 0; c < w; c++) {
            uint8_t v;
            if (y + r < 0 || y + r >= s->h || x + c < 0 || x + c >= s->w || sy + r >= pic->h || sx + c >= pic->w) {
                continue;
            }
            v = pic->px[(size_t)(sy + r) * pic->w + (size_t)(sx + c)];
            if (g_ega_ref) {
                v = pdos_ega_pic_px(pic, v, sx + c, sy + r);   /* EGA colour 0 transparent */
            }
            if (v != 0u) {
                s->px[(size_t)(y + r) * (size_t)s->stride + (size_t)(x + c)] = v;
            }
        }
    }
}

/* the throne room of civ, rank (the slots' variants (s + civ) & 3) */
static void exp_room(int civ, int rank)
{
    int s, n = (rank + 1) / 2;
    exp_fill(BG);
    for (s = 0; s < n && s < 4; s++) {
        int v = (s + civ) & 3;
        exp_blit(SLOT_X[s], 34, &g_govt, 80 * v + 1, 101, 78, 99);
    }
    exp_blit(90, 0, g_exp_king, 181, 67, 139, 133);
}

static void setup(void)
{
    memset(g_mem, 0, sizeof g_mem);
    g_unreadable = 0;
    g_nlog = 0;
    g_missing = -1;
    g_asked_govt = g_asked_back = g_asked_king = -1;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_prov_rules_clear();
    pdos_palace_set_query(NULL);
    pdos_palace_reset();
    pdos_leader_set_query(&g_lq);
    pdos_leader_reset();
    pdos_leader_set_log(log_fn, NULL);
    pdos_fx_reset();
    w16(VA_LEADER_MOOD, 0xFFFFu);
}

/* ---- the listing's rules ------------------------------------------------------------------------------- */
static void test_rules(void)
{
    static const int CELLS[14] = {0, 1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 15, 16, 17};
    int16_t r[4];
    int i, gv, bk, bp, kg, kp, skipped = 0;
    int16_t x, y;
    for (i = 0; i < 14; i++) {
        CHECK(pdos_leader_cell(i) == CELLS[i], "expression %d: cell %d (%d)", i, CELLS[i], pdos_leader_cell(i));
    }
    for (i = 0; i < 14; i++) {
        int k = pdos_leader_cell(i);
        skipped += k == 8 || k == 9 || k == 13 || k == 14;
    }
    CHECK(skipped == 0 && pdos_leader_cell(-1) == -1 && pdos_leader_cell(14) == -1,
          "cells 8, 9, 13 and 14 are skipped (O6:1FB3..1FBF: + 2 at i 8 and 11); none outside 0..13");
    CHECK(pdos_leader_face_rect(0, 0, r) && r[0] == 1 && r[1] == 1 && r[2] == 59 && r[3] == 20,
          "expression 0's upper half: (1, 1, 59 x 20)");
    CHECK(pdos_leader_face_rect(0, 1, r) && r[0] == 1 && r[1] == 21 && r[2] == 59 && r[3] == 29,
          "its lower half: (1, 21, 59 x 29)");
    CHECK(pdos_leader_face_rect(7, 0, r) && r[0] == 2 * 60 + 1 && r[1] == 51,
          "expression 7 (cell 7: column 2, row 1): (121, 51)");
    CHECK(pdos_leader_face_rect(8, 1, r) && r[0] == 1 && r[1] == 2 * 50 + 21 && r[3] == 29,
          "expression 8 (cell 10: column 0, row 2), lower: (1, 121) 29 high");
    CHECK(pdos_leader_face_rect(13, 1, r) && r[0] == 121 && r[1] == 171 && r[1] + r[3] == 200,
          "expression 13 (cell 17), lower: (121, 171), down to row 200");
    CHECK(!pdos_leader_face_rect(14, 0, r) && !pdos_leader_face_rect(-1, 1, r), "no expression outside 0..13");
    pdos_leader_body_rect(r);
    CHECK(r[0] == 181 && r[1] == 67 && r[2] == 139 && r[3] == 133, "the body: (181, 67, 139 x 133)");
    CHECK(pdos_leader_figure_rect(0, r) && r[0] == 1 && r[1] == 101 && r[2] == 78 && r[3] == 99 &&
              pdos_leader_figure_rect(3, r) && r[0] == 241 && !pdos_leader_figure_rect(4, r),
          "the figures: (80v + 1, 101, 78 x 99), v 0..3");
    CHECK(pdos_leader_frame_rect(0, 0, r) && r[0] == 161 && r[1] == 1 && r[2] == 28 && r[3] == 24 &&
              pdos_leader_frame_rect(3, 2, r) && r[0] == 219 && r[1] == 76 && !pdos_leader_frame_rect(1, 3, r) &&
              !pdos_leader_frame_rect(4, 0, r),
          "the frames: (29a + 161, 25v + 1, 28 x 24), a 0..2, v 0..3");
    CHECK(pdos_leader_court_files(0, &gv, &bk, &bp) && gv == PDOS_F_GOVT0A_PIC && bk == PDOS_F_BACK0A_PIC &&
              bp == PDOS_F_BACK0A_PAL,
          "style 0: GOVT0A, BACK0A");
    CHECK(pdos_leader_court_files(3, &gv, &bk, &bp) && gv == PDOS_F_GOVT3A_PIC && bk == PDOS_F_BACK3A_PIC &&
              bp == PDOS_F_BACK3A_PAL,
          "style 3 (Communism): GOVT3A, BACK3A");
    CHECK(pdos_leader_court_files(4, &gv, &bk, &bp) && gv == PDOS_F_GOVT0M_PIC && bk == PDOS_F_BACK0M_PIC &&
              pdos_leader_court_files(6, &gv, NULL, &bp) && gv == PDOS_F_GOVT2M_PIC && bp == PDOS_F_BACK2M_PAL,
          "styles 4..6 (advance 14h): GOVT<s - 4>M, BACK<s - 4>M");
    CHECK(!pdos_leader_court_files(7, &gv, &bk, &bp) && !pdos_leader_court_files(-1, NULL, NULL, NULL),
          "no style outside 0..6");
    CHECK(pdos_leader_king_files(0, &kg, &kp) && kg == PDOS_F_KING00_PIC && kp == PDOS_F_KING00_PAL &&
              pdos_leader_king_files(13, &kg, &kp) && kg == PDOS_F_KING13_PIC && kp == PDOS_F_KING13_PAL &&
              !pdos_leader_king_files(14, &kg, &kp),
          "KING00..13 (.PIC, .PAL)");
    CHECK(pdos_leader_anim_style(0) == 0 && pdos_leader_anim_style(2) == 2 && pdos_leader_anim_style(3) == 6 &&
              pdos_leader_anim_style(4) == 3 && pdos_leader_anim_style(6) == 5 && pdos_leader_anim_style(7) == -1,
          "the animation style: 0..2 -> s, 3 -> 6, 4..6 -> s - 1 (O6:2380..23AF)");
    CHECK(pdos_leader_slots(0) == 0 && pdos_leader_slots(1) == 1 && pdos_leader_slots(2) == 1 &&
              pdos_leader_slots(3) == 2 && pdos_leader_slots(7) == 4 && pdos_leader_slots(9) == 4 &&
              pdos_leader_slots(-2) == 0 && pdos_leader_slots(-3) == 0,
          "the slots: (rank + 1) / 2 (C division), at most 4, none below 0");
    pdos_leader_attend_pos(100, 1, 0x60u, 0xA5u, 0x70u, 0x20u, &x, &y);
    CHECK(x == 111 && y == 39, "the attendant's place: 100 + (60h - 50h) - (A5h - A0h), (70h - 64h) - (20h - 19h) + 22h"
                               " (%d, %d)", x, y);
    pdos_leader_attend_pos(0, 3, 0x00u, 0xA0u, 0x64u, 0x60u, &x, &y);
    CHECK(x == -240 && y == 13, "16-bit signed: (0 - F0h) - 0, 0 - (60h - 4Bh) + 22h (%d, %d)", x, y);
    pdos_leader_face_pos(0xC0u, 3u, 0x50u, 2u, &x, &y);
    CHECK(x == 99 && y == 14, "the expressions' place: 5Ah + (C0h - B4h) - 3, (50h - 40h) - 2 (%d, %d)", x, y);
}

/* ---- the composer and the frame -------------------------------------------------------------------------- */
static void test_compose(void)
{
    PdosLeaderScene sc;
    PdosMach *m;
    int i, last;
    const PdosLeaderDiag *d;
    setup();
    m = pdos_mn();
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
        pdos_ma()->dac.v[i][1] = 34u;
        m->dac.v[i][0] = 1u;
    }
    memset(m->page[0].px, 9, (size_t)m->page[0].stride * (size_t)m->page[0].h);
    sc.civ = 1;
    sc.tribe = 5;
    sc.portrait = 3;
    sc.style = 4;
    sc.rank = 5;
    CHECK(pdos_leader_compose(m, &sc) == 1, "the throne room composes");
    CHECK(g_asked_govt == PDOS_F_GOVT0M_PIC && g_asked_back == PDOS_F_BACK0M_PIC && g_asked_king == PDOS_F_KING03_PIC,
          "style 4: GOVT0M and BACK0M; portrait 3: KING03");
    exp_room(1, 5);
    CHECK(diff_surf(&m->page[1], &g_exp.page[0]) == 0,
          "page 1: BACK, the figures of slots 0..2 (variants 1, 2, 3) at (x, 34), the body at (90, 0) (%d differ)",
          diff_surf(&m->page[1], &g_exp.page[0]));
    CHECK(diff_surf(&m->page[0], &g_exp.page[0]) == 0, "page 0: page 1's copy (G#20)");
    CHECK(m->dac.v[10][0] == g_back_pal.m0[30] && m->dac.v[63][2] == g_back_pal.m0[191] &&
              m->dac.v[64][0] == g_king_pal.m0[192] && m->dac.v[143][2] == g_king_pal.m0[431] &&
              m->dac.v[144][0] == g_back_pal.m0[432] && m->dac.v[199][1] == g_back_pal.m0[598],
          "the DAC: BACK's entries 0..199 with KING's 64..143 (pdos_recipe_king, E21)");
    CHECK(m->dac.v[200][0] == 33u && m->dac.v[255][1] == 34u, "entries 200..255: the play palette (PDOS_PAL_KEEP)");
    d = pdos_leader_diag();
    CHECK(d->composed == 1u && d->figures == 3u && d->pic_missing == 0u && d->table_bad == 0u,
          "one composition, three figures");

    /* the frame: attendant frame 1 of the three slots (animation style 3) at (x + 9, 38); the upper expression 2
       (cell 2) at (118, 35), the lower 9 (cell 11) at (118, 55) */
    last = -1;
    pdos_leader_frame(m, &sc, 2, 9, 1, &last);
    for (i = 0; i < 3; i++) {
        int v = (i + 1) & 3;
        exp_blit(SLOT_X[i] + 9, 38, &g_govt, 29 + 161, 25 * v + 1, 28, 24);
    }
    exp_blit(118, 35, &g_king, 121, 1, 59, 20);
    exp_blit(118, 55, &g_king, 61, 121, 59, 29);
    CHECK(diff_surf(&m->page[0], &g_exp.page[0]) == 0, "page 0: the frames and the expressions (%d differ)",
          diff_surf(&m->page[0], &g_exp.page[0]));
    CHECK(last == 1 && d->attendants == 3u && d->faces == 2u && d->frame_bad == 0u,
          "three attendant frames, two expressions; the last frame 1 (DGROUP:67E8)");
    pdos_leader_frame(m, &sc, -1, -1, 1, &last);
    CHECK(d->attendants == 3u && d->faces == 2u, "frame 1 again: not redrawn; -1 expressions: none");
    pdos_leader_frame(m, &sc, -1, -1, 0, &last);
    CHECK(d->attendants == 6u && last == 0, "frame 0: the three slots again");
    pdos_leader_frame(m, &sc, 14, -1, 3, &last);
    CHECK(d->frame_bad == 2u && d->faces == 2u && last == 0, "expression 14 and frame 3: counted, nothing drawn");

    /* missing pictures and a style outside the table */
    g_missing = PDOS_F_KING03_PIC;
    CHECK(pdos_leader_compose(m, &sc) == 0 && d->pic_missing == 1u, "KING03 missing: counted");
    g_missing = PDOS_F_BACK0M_PAL;
    CHECK(pdos_leader_compose(m, &sc) == 0 && d->pic_missing == 2u, "BACK0M.PAL missing: counted");
    g_missing = -1;
    sc.style = 7;
    CHECK(pdos_leader_compose(m, &sc) == 0 && d->table_bad == 1u, "style 7: counted");
    sc.style = 4;
    sc.portrait = 14;
    CHECK(pdos_leader_compose(m, &sc) == 0 && d->table_bad == 2u && d->composed == 1u, "portrait 14: counted");
}

/* OPT-GFX-PC98-05: OVL08's tables and names */
static void test_p98_rules(void)
{
    char g[16], b[16], k[16], a[16];
    int16_t x = 0, y = 0;
    CHECK(pdos_leader_portrait98(10, 3) == 14 && pdos_leader_portrait98(5, 4) == 4 && pdos_leader_portrait98(14, 0) == 0,
          "D:38FA: tribe 10 takes portrait 14, the others DOS's");
    CHECK(pdos_leader_court98(0) == 3 && pdos_leader_court98(4) == 5 && pdos_leader_court98(10) == 4 &&
              pdos_leader_court98(14) == 7 && pdos_leader_court98(15) == -1 && pdos_leader_court98(-1) == -1,
          "25D1:0010: the courts by portrait");
    CHECK(pdos_leader_files98(12, g, b, k, a) && strcmp(g, "GOVT1M.SPC") == 0 && strcmp(b, "BACK1M.PIC") == 0 &&
              strcmp(k, "KING12.SPC") == 0 && strcmp(a, "KING12A.SPC") == 0,
          "2664 / 27F6 / 22B5: Frederick, court 3: GOVT1M, BACK1M, KING12, KING12A");
    CHECK(pdos_leader_files98(14, g, b, k, a) && strcmp(g, "GOVT3M.SPC") == 0 && strcmp(b, "BACK3M.PIC") == 0 &&
              strcmp(k, "KING14.SPC") == 0 && strcmp(a, "KING14A.SPC") == 0,
          "portrait 14, court 7: GOVT3M, BACK3M, KING14");
    CHECK(pdos_leader_files98(3, g, b, k, a) && strcmp(g, "GOVT0A.SPC") == 0 && strcmp(k, "KING00.SPC") == 0 &&
              strcmp(a, "KING00A.SPC") == 0,
          "1000:22D5..22EE: portrait 3 loads KING00");
    CHECK(pdos_leader_files98(10, g, b, k, a) && strcmp(b, "BACK2A.PIC") == 0 && strcmp(k, "KING10.SPC") == 0 &&
              !pdos_leader_files98(15, g, b, k, a),
          "Caesar: BACK2A, KING10; portrait 15: none");
    CHECK(pdos_leader_face98(0, 0, &x, &y) && x == 266 && y == 68 && pdos_leader_face98(0, 1, &x, &y) && y == 108 &&
              pdos_leader_face98(14, 1, &x, &y) && x == 288 && y == 134 && !pdos_leader_face98(15, 0, &x, &y),
          "D:3A76 / D:3A94: the upper half at y - 4, the lower at y + 36 (p 14: + 22)");
    CHECK(pdos_leader_attend98(0, 0, 41, &x, &y) && x == 82 + 65 && y == 69 + 28 &&
              pdos_leader_attend98(7, 3, 239, &x, &y) && x == 478 + 40 && y == 69 + 17 &&
              !pdos_leader_attend98(8, 0, 1, &x, &y) && !pdos_leader_attend98(0, 4, 1, &x, &y),
          "D:3AB2 / D:3AF2: the frames at (2 SLOT_X + DX[v][var], 69 + DY[v][var])");
    CHECK(pdos_menubox_p98_word(PDOS_P98W_COURT(0), 0) == 16u + 7u && pdos_menubox_p98_word(PDOS_P98W_COURT(0), 1) == 16u + 9u &&
              pdos_menubox_p98_word(PDOS_P98W_COURT(3), 1) == 16u + 11u &&
              pdos_menubox_p98_word(PDOS_P98W_COURT(7), 2) == 16u + 15u &&
              pdos_menubox_p98_word(PDOS_P98W_COURT(7), 3) == 16u + 7u &&
              pdos_menubox_p98_word(PDOS_P98W_COURT(8), 0) == pdos_menubox_p98_word(PDOS_P98W_PALACE, 0) &&
              pdos_menubox_p98_word((int)PDOS_P98W_LAST + 1, 0) == 0u,
          "1000:2664: the strip's colour words by court (courts 0..7; the next set the palace's; none past the last)");
    CHECK(pdos_leader_words98() == 0, "no PC-98 screen shown: no court words");
}

/* ---- pdos_prov's T2, T3, T5 ------------------------------------------------------------------------------ */
static void test_prov(void)
{
    PdosProvDos o;
    PresentRect r;
    /* T2: ExtractScaledTile(B5h, 43h, 8Bh, 85h): device x * 133 / 100, y * 16 / 10 */
    r.l = 240;
    r.t = 107;
    r.r = 425;
    r.b = 320;
    CHECK(pdos_prov_t2(503u, &r, &o) == 1 && o.how == PDOS_PROV_FILE && o.file == PDOS_F_KING03_PIC && o.x == 181 &&
              o.y == 67 && o.w == 139 && o.h == 133 && o.row == 102u,
          "picture 503, the body's device rectangle: KING03's body (181, 67, 139 x 133), row T2");
    r.r = 426;
    CHECK(pdos_prov_t2(503u, &r, &o) == 0, "another rectangle is not the body");
    /* T3: the cells 4Fh x 51h from (0, 1); the upper 1Eh, the lower 28h at + 1Eh */
    r.l = 0;
    r.t = 1;
    r.r = 0x4F;
    r.b = 1 + 0x1E;
    CHECK(pdos_prov_t2(500u, &r, &o) == 1 && o.file == PDOS_F_KING00_PIC && o.x == 1 && o.y == 1 && o.w == 59 &&
              o.h == 20 && o.row == 103u,
          "picture 500, cell 0's upper half: expression 0's (1, 1, 59 x 20), row T3");
    r.t = 1 + 0x1E;
    r.b = r.t + 0x28;
    CHECK(pdos_prov_t2(500u, &r, &o) == 1 && o.x == 1 && o.y == 21 && o.h == 29, "its lower half: (1, 21, 59 x 29)");
    r.l = 0;
    r.t = 2 * 0x51 + 1;
    r.r = 0x4F;
    r.b = r.t + 0x1E;
    CHECK(pdos_prov_t2(513u, &r, &o) == 1 && o.file == PDOS_F_KING13_PIC && o.x == 1 && o.y == 101,
          "picture 513, cell 10 (expression 8): (1, 101)");
    r.l = 2 * 0x4F;
    r.t = 3 * 0x51 + 1 + 0x1E;
    r.r = r.l + 0x4F;
    r.b = r.t + 0x28;
    CHECK(pdos_prov_t2(501u, &r, &o) == 1 && o.x == 121 && o.y == 171 && o.h == 29,
          "cell 17 (expression 13), lower: (121, 171)");
    r.l = 3 * 0x4F;
    r.t = 0x51 + 1;
    r.r = r.l + 0x4F;
    r.b = r.t + 0x1E;
    CHECK(pdos_prov_t2(501u, &r, &o) == 0, "cell 8 is skipped: no counterpart");
    r.l = 4 * 0x4F;
    r.r = r.l + 0x4F;
    CHECK(pdos_prov_t2(501u, &r, &o) == 0, "cell 9 neither");
    r.l = 3 * 0x4F;
    r.t = 2 * 0x51 + 1;
    r.r = r.l + 0x4F;
    r.b = r.t + 0x1E;
    CHECK(pdos_prov_t2(501u, &r, &o) == 0, "nor cell 13");
    r.l = 0;
    r.t = 2;
    r.r = 0x4F;
    r.b = 2 + 0x1E;
    CHECK(pdos_prov_t2(501u, &r, &o) == 0, "a cell off the grid's rows");
    r.t = 1;
    r.b = 1 + 0x28;
    CHECK(pdos_prov_t2(501u, &r, &o) == 0, "an upper half 28h high");
    r.b = 1 + 0x1E;
    CHECK(pdos_prov_t2(499u, &r, &o) == 0 && pdos_prov_t2(514u, &r, &o) == 0 && pdos_prov_t2(500u, NULL, &o) == 0,
          "pictures 500..513 only");
    /* T5: (200h + 26h (3 (v / 2) + a), 50h + 28h (v mod 2), 26h x 28h) */
    r.l = 0x200;
    r.t = 0x50;
    r.r = r.l + 0x26;
    r.b = r.t + 0x28;
    CHECK(pdos_prov_t5(400u, &r, &o) == 1 && o.how == PDOS_PROV_FILE && o.file == PDOS_F_GOVT0A_PIC && o.x == 161 &&
              o.y == 1 && o.w == 28 && o.h == 24 && o.row == 105u,
          "picture 400, frame (0, 0): GOVT0A (161, 1, 28 x 24), row T5");
    r.l = 0x200 + 5 * 0x26;
    r.t = 0x50 + 0x28;
    r.r = r.l + 0x26;
    r.b = r.t + 0x28;
    CHECK(pdos_prov_t5(406u, &r, &o) == 1 && o.file == PDOS_F_GOVT2M_PIC && o.x == 219 && o.y == 76,
          "picture 406, column 5, row 1: variant 3, frame 2 of GOVT2M (219, 76)");
    r.l = 0x200 + 2 * 0x26;
    r.t = 0x50;
    r.r = r.l + 0x26;
    r.b = r.t + 0x28;
    CHECK(pdos_prov_t5(403u, &r, &o) == 1 && o.file == PDOS_F_GOVT3A_PIC && o.x == 219 && o.y == 1,
          "picture 403, column 2: variant 0, frame 2 of GOVT3A");
    r.l = 0x200 + 6 * 0x26;
    r.r = r.l + 0x26;
    CHECK(pdos_prov_t5(403u, &r, &o) == 0, "column 6: none");
    r.l = 0x200 + 1;
    r.r = r.l + 0x26;
    CHECK(pdos_prov_t5(403u, &r, &o) == 0, "off the columns");
    r.l = 0x200;
    r.r = r.l + 0x26;
    r.t = 0x50 + 2 * 0x28;
    r.b = r.t + 0x28;
    CHECK(pdos_prov_t5(403u, &r, &o) == 0, "row 2: none");
    r.t = 0x50;
    r.b = r.t + 0x27;
    CHECK(pdos_prov_t5(403u, &r, &o) == 0 && pdos_prov_t5(407u, &r, &o) == 0 && pdos_prov_t5(399u, &r, &o) == 0,
          "another height; pictures 400..406 only");
}

/* ---- the audience through the engines ------------------------------------------------------------------- */
/* RequestLeaderAudience's start: the leader window, LoadLeaderScreen's entry, the core's picture reads */
static void open_screen(uint16_t wnd, int civ, int core_portrait, int court)
{
    argw(0u, 0x8E);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(wnd, 142u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    argw(0u, civ);
    pin(OBS_P_LoadLeaderScreen, RA_LOAD);
    argw(0u, 500 + core_portrait);
    pin(OBS_P_GR_PicRead, RA_PIC_KING);
    pout(OBS_P_GR_PicRead, RA_PIC_KING);
    argw(0u, 400 + court);
    pin(OBS_P_GR_PicRead, RA_PIC_COURT);
    ev_bitmap(BMP, 640, 400);
    w16(VA_PORT_BMP, BMP);
    pout(OBS_P_GR_PicRead, RA_PIC_COURT);
}

static void test_audience(void)
{
    PdosMach *m;
    PdosSurf *p0;
    int i, f;
    int16_t x, y;
    const PdosLeaderDiag *d;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    mem_civ(1, 2, 5);                           /* civ 1: tribe 2 (portrait (2 + 3) mod 14 = 5), rank 5 */
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
    }
    d = pdos_leader_diag();

    pin(OBS_P_HoldDiplomaticAudience, RA_ANY);
    CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 100u && !pdos_scene_is_ready(100u) &&
              !pdos_scene_wants_n(),
          "HoldDiplomaticAudience: row 100 on top, not ready (the A frame until the screen shows)");
    open_screen(WND, 1, 5, 4);
    CHECK(pdos_leader_wnd() == WND && pdos_scene_top()->row == 19u, "dialog 142 is the leader window (row 19)");
    CHECK(pdos_leader_pointer_hidden() && !pdos_leader_shown() && !pdos_scene_wants_n(),
          "LoadLeaderScreen's entry hides the pointer (O6:17D1); nothing shown yet");
    ev_fill(0u, BMP);
    CHECK(d->absorbed == 1u, "the core's drawing on the leader port's bitmap is absorbed");
    ev_bitmap(BMP2, 640, 400);                  /* GR_PortDataToBitmap: the port's new bitmap */
    w16(VA_PORT_BMP, BMP2);
    ev_fill(0u, BMP2);
    CHECK(d->absorbed == 2u && pdos_shadow_find(PDOS_SK_BITMAP, BMP2, PDOS_RS_DOS) != NULL &&
              pdos_shadow_res(pdos_shadow_find(PDOS_SK_BITMAP, BMP2, PDOS_RS_DOS)) == PDOS_RES_MAP,
          "the replaced bitmap is followed: claimed at the device resolution, its fill absorbed");

    ev_simple(OBS_WND_SHOW, WND);               /* ShowWindow 1160:2DD3 */
    exp_room(1, 5);
    CHECK(pdos_leader_shown() && !pdos_leader_pointer_hidden() && d->screens == 1u && d->composed == 1u &&
              d->portrait_differs == 0u,
          "the window's show: the DOS screen, the pointer shown (O6:2332)");
    CHECK(g_asked_govt == PDOS_F_GOVT0M_PIC && g_asked_king == PDOS_F_KING05_PIC,
          "the court picture 404 is style 4 (GOVT0M); tribe 2's portrait 5 (KING05)");
    CHECK(diff_surf(p0, &g_exp.page[0]) == 0, "page 0: the throne room (%d differ)", diff_surf(p0, &g_exp.page[0]));
    CHECK(m->dac.v[64][0] == g_king_pal.m0[192] && m->dac.v[230][0] == 33u, "the DAC: E21 over the play palette");
    CHECK(pdos_scene_is_ready(19u) && pdos_scene_is_ready(100u) && pdos_scene_wants_n(),
          "rows 19 and 100 ready: the N frame");
    CHECK(logged("leader", 1) != 0 && strcmp(g_log[logged("leader", 1) - 1].dos, "O6:1D2B") == 0,
          "logged: leader (civ 1) at O6:1D2B");
    ev_fill(WND, 0u);
    ev_blt_to_window(WND, BMP2);
    CHECK(d->absorbed == 4u && diff_surf(p0, &g_exp.page[0]) == 0 && pdos_shadow_unexplained() == 0u,
          "the core's fill of the window and the port's copy to it are absorbed; page 0 unchanged");
    CHECK(pdos_shadow_n_attached() == NULL, "the owner's shadows are never attached to page 0");
    CHECK(pdos_leader_owns(pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS)) &&
              pdos_leader_owns(pdos_shadow_find(PDOS_SK_BITMAP, BMP2, PDOS_RS_DOS)) && !pdos_leader_owns(NULL),
          "the window's and the port's shadows are the leader's (the replay draws nothing there)");

    /* the idle frames: the attendant copies (one per slot), the upper and the lower expression */
    idle_copy(RA_COPY_ATT, 2, 9, 1);
    idle_copy(RA_COPY_ATT, 2, 9, 1);
    idle_copy(RA_COPY_ATT, 2, 9, 1);
    idle_copy(RA_COPY_UPPER, 2, 9, 1);
    idle_copy(RA_COPY_LOWER, 2, 9, 1);
    CHECK(d->idle == 5u && d->attendants == 3u && d->faces == 2u,
          "five copies followed; the three slots' frame 1 drawn once, the two expressions");
    for (i = 0; i < 3; i++) {
        int v = (i + 1) & 3;
        exp_blit(SLOT_X[i] + 9, 38, &g_govt, 190, 25 * v + 1, 28, 24);
    }
    exp_blit(120, 35, &g_king, 121, 1, 59, 20);  /* portrait 5: (115 + 5, 37 - 2) */
    exp_blit(120, 55, &g_king, 61, 121, 59, 29);
    CHECK(diff_surf(p0, &g_exp.page[0]) == 0, "page 0: O6:2362's frame (%d differ)", diff_surf(p0, &g_exp.page[0]));
    idle_copy(RA_COPY_OTHER, 3, 3, 0);
    CHECK(d->idle == 5u, "a copy elsewhere is not an idle frame");

    /* the boxes: the leader font while g_leaderMood is not -1, the leader message's place */
    CHECK(pdos_leader_box_font(&f) == 0, "g_leaderMood -1: no leader font");
    w16(VA_LEADER_MOOD, 1u);
    f = 0;
    CHECK(pdos_leader_box_font(&f) == 1 && f == 3, "mood 1: tribe 2's byte 2: font 8 + 2 -> 3 (%d)", f);
    mem_civ(1, 4, 5);
    CHECK(pdos_leader_box_font(&f) == 1 && f == 9, "tribe 4 (byte 1): font 9, read at use (%d)", f);
    mem_civ(1, 2, 5);
    CHECK(pdos_leader_box_place(WND, &x, &y) == 1 && x == 36 && y == 139, "the leader message's box at (36, 139)");
    CHECK(pdos_leader_box_place(WND2, &x, &y) == 0 && pdos_leader_box_place(0u, &x, &y) == 0, "another window: none");
    pin(OBS_P_MenuZ, RA_MENU);
    CHECK(pdos_leader_shown() && d->unread == 0u, "the box after the show leaves the screen as it is");
    pout(OBS_P_MenuZ, RA_MENU);
    w16(VA_LEADER_MOOD, 0xFFFFu);

    /* the end: CloseLeaderScreen's GR_DialogClose destroys the window */
    pin(OBS_P_GR_DialogClose, RA_CLOSE);
    ev_simple(OBS_WND_DESTROY, WND);
    pout(OBS_P_GR_DialogClose, RA_CLOSE);
    CHECK(!pdos_leader_shown() && pdos_leader_wnd() == 0u && !pdos_leader_pointer_hidden() && d->ends == 1u,
          "the window's destruction ends the screen");
    CHECK(!pdos_scene_is_ready(19u) && !pdos_scene_is_ready(100u), "rows 19 and 100 not ready again");
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_1B44 && logged("leader_end", PDOS_EXIT_1B44) != 0,
          "the exit kind R:0238:1B44 named (O6:16B9), logged");
    pout(OBS_P_HoldDiplomaticAudience, RA_ANY);
    CHECK(pdos_scene_depth() == 0, "the stack empty");
    CHECK(strstr(pdos_leader_diag_line(), "leader screens 1 composed 1 figures 3 idle 5 faces 2 attendants 3 ") ==
                  pdos_leader_diag_line() &&
              strstr(pdos_leader_diag_line(), " ends 1 absorbed 4 unread 0") != NULL,
          "the diag line: %s", pdos_leader_diag_line());
}

static void test_audience_cases(void)
{
    const PdosLeaderDiag *d;
    setup();
    d = pdos_leader_diag();
    mem_civ(3, 9, 0);                           /* tribe 9: portrait (9 + 3) mod 14 = 12; rank 0: no figure */

    /* outside HoldDiplomaticAudience (RequestLeaderAudience 1168:03E5): row 19 alone; the core's KING 513 differs */
    open_screen(WND, 3, 13, 3);
    ev_simple(OBS_WND_SHOW, WND);
    CHECK(pdos_leader_shown() && d->portrait_differs == 1u && d->figures == 0u && g_asked_king == PDOS_F_KING12_PIC &&
              g_asked_govt == PDOS_F_GOVT3A_PIC,
          "DOS's portrait (KING12) is drawn; the core's 513 counted as differing; rank 0: no figure; style 3");
    CHECK(pdos_scene_top()->row == 19u && pdos_scene_wants_n(), "row 19 alone: the N frame");
    ev_simple(OBS_WND_DESTROY, WND);
    CHECK(!pdos_leader_shown() && d->ends == 1u && pdos_scene_depth() == 0, "its end");

    /* a box before the show: no DOS screen, the pointer shown */
    pdos_fx_reset();
    open_screen(WND2, 3, 12, 0);
    CHECK(pdos_leader_pointer_hidden(), "hidden while it loads");
    pin(OBS_P_MenuZ, RA_MENU);
    CHECK(!pdos_leader_pointer_hidden() && d->unread == 1u, "a box before the show: the pointer shown, counted");
    pout(OBS_P_MenuZ, RA_MENU);
    ev_simple(OBS_WND_SHOW, WND2);
    CHECK(!pdos_leader_shown() && d->screens == 1u, "the show after it is not followed");
    ev_simple(OBS_WND_DESTROY, WND2);
    CHECK(d->ends == 1u && pdos_fx_exit_pending() != PDOS_EXIT_1B44, "no end for a screen not shown");

    /* a missing picture: no DOS screen, the rows not ready */
    g_missing = PDOS_F_BACK0A_PIC;
    open_screen(WND, 3, 12, 0);
    ev_simple(OBS_WND_SHOW, WND);
    CHECK(!pdos_leader_shown() && !pdos_leader_pointer_hidden() && d->pic_missing == 1u && !pdos_scene_is_ready(19u),
          "BACK0A missing: counted, the A frame");
    ev_simple(OBS_WND_DESTROY, WND);
    g_missing = -1;

    /* an unreadable state */
    g_unreadable = 1;
    argw(0u, 3);
    pin(OBS_P_LoadLeaderScreen, RA_LOAD);
    CHECK(!pdos_leader_pointer_hidden() && d->unread == 2u, "LoadLeaderScreen with the state unreadable: counted");
    CHECK(pdos_leader_box_font(NULL) == 0, "the boxes' font unread: none");
    g_unreadable = 0;
    /* LoadLeaderScreen from elsewhere (not RequestLeaderAudience's call) is not this scene */
    pin(OBS_P_LoadLeaderScreen, 0x11683000u);
    CHECK(!pdos_leader_pointer_hidden(), "another call site: not followed");
}

/* ---- the leader message's box (pdos_reskin's extension D7k) --------------------------------------------------------
 * three synthetic fonts of the codes 20h..7Eh, fixed width 5 + spacing 1, every glyph but the space a full 5-column
 * block: fonts 1 and 2 height 7 + line spacing 2 (FontLineHeight 9), font 3 height 8 + 2 (10: without the 8-pixel
 * lines its rows are 10 apart) */
#define NGLYPH 95
#define F1_P 16u
#define F_ROWS 10u
#define F2_P (F1_P + NGLYPH * F_ROWS + 8u)
#define F3_P (F2_P + NGLYPH * F_ROWS + 8u)
#define FONT_FILE (F3_P + NGLYPH * F_ROWS)
static uint8_t g_fonts[FONT_FILE];
static PdosFontSet g_fset;

static void font_at(uint32_t p, uint8_t height, uint8_t extra)
{
    uint32_t r;
    uint32_t g;
    g_fonts[p - 8u] = 0x20u;           /* first */
    g_fonts[p - 7u] = 0x7Eu;           /* last */
    g_fonts[p - 6u] = 1u;              /* one byte a row */
    g_fonts[p - 5u] = 5u;              /* fixed width 5 */
    g_fonts[p - 4u] = height;
    g_fonts[p - 3u] = 1u;              /* character spacing */
    g_fonts[p - 2u] = extra;           /* line spacing */
    for (r = 0u; r < height; r++) {
        for (g = 1u; g < NGLYPH; g++) {
            g_fonts[p + r * NGLYPH + g] = 0xF8u;
        }
    }
}

static void build_fonts(void)
{
    memset(g_fonts, 0, sizeof g_fonts);
    g_fonts[0] = 3u;
    g_fonts[2] = (uint8_t)(F1_P & 0xFFu);
    g_fonts[3] = (uint8_t)(F1_P >> 8);
    g_fonts[4] = (uint8_t)(F2_P & 0xFFu);
    g_fonts[5] = (uint8_t)(F2_P >> 8);
    g_fonts[6] = (uint8_t)(F3_P & 0xFFu);
    g_fonts[7] = (uint8_t)(F3_P >> 8);
    font_at(F1_P, 7u, 2u);
    font_at(F2_P, 7u, 2u);
    font_at(F3_P, 8u, 2u);
}

/* the composed N canvas's index at (x, y) */
static uint8_t npx(int32_t x, int32_t y)
{
    PresentRect r;
    uint8_t v = 0xEEu;
    r.l = x;
    r.t = y;
    r.r = x + 1;
    r.b = y + 1;
    pdos_compose_n_read(r, 0u, &v, 1);
    return v;
}

/* the spec of a MenuZ box on the leader window: one header line, then `rows` rows */
static void box_spec(PdosRSpec *s, int rows, int h8, int at_place)
{
    int i;
    pdos_r_spec_init(s, WND, PDOS_RK_MENU, 36, 139);
    (void)pdos_r_spec_header(s, (const uint8_t *)"AB", 2u, 0);
    for (i = 0; i < rows; i++) {
        (void)pdos_r_spec_row(s, (const uint8_t *)"CD", 2u, 0, 0u, NULL, i, 0);
    }
    s->font = 3u;
    s->h8 = (uint8_t)h8;
    s->at_place = (uint8_t)at_place;
}

static void test_boxes(void)
{
    static PdosRSpec s;
    const PdosMenuBox *b;
    const PdosLeaderDiag *d;
    int32_t ex = 0;
    int32_t ey = 0;
    build_fonts();
    CHECK(pdos_font_parse(g_fonts, sizeof g_fonts, &g_fset) == PDOS_D_OK && g_fset.count == 3, "the synthetic fonts");
    pdos_glyph_fonts(&g_fset);
    pdos_reskin_reset();
    pdos_compose_reset();
    memset(pdos_mn()->page[0].px, 2, PDOS_PAGE_BYTES);    /* the leader screen: colour 2 */
    pdos_surf_dirty(&pdos_mn()->page[0], 0, 0, PDOS_SCR_W, PDOS_SCR_H);
    /* the leader message: at DOS's (36, 139) itself, frameless (y odd), the bars of y 139, 8-pixel lines */
    box_spec(&s, 2, 1, 1);
    CHECK(pdos_r_set(&s) == 0, "the leader message's box is set");
    b = pdos_r_box(WND);
    (void)pdos_r_surface(WND, &ex, &ey);
    CHECK(b != NULL && b->x == 36 && b->y == 139 && b->h == 8 && b->h8 == 1u && b->framed == 0u && b->bar == 7u &&
              b->bar2 == 8 && b->nlines == 3 && b->first_item == 1 && b->nitems == 2 && ex == 36 && ey == 139,
          "at (36, 139): frameless, bar 7 and bar2 8 (R:1D05:00BF..00C6), lines of 8 in the leader font (R:1D05:00A8)");
    CHECK(npx(36, 139) == 2u && npx(41, 144) == 15u && npx(41, 151) == 15u && npx(47, 152) == 0u &&
              npx(41, 152) == 2u,
          "the leader screen kept under the frameless box, the header in 15 at (x + 5, y + 5), row 0's text in 0 at "
          "y + 13 after its space");
    /* seven rows: DOS's line clamp at y 139, (192 - 139) / 8 = 6 lines (R:1D05:057D..059A), the place kept */
    box_spec(&s, 7, 1, 1);
    CHECK(pdos_r_set(&s) == 0, "seven rows");
    b = pdos_r_box(WND);
    (void)pdos_r_surface(WND, &ex, &ey);
    CHECK(b != NULL && b->nlines == 6 && b->y == 139 && b->bottom == 139 + 6 * 8 + 6 && ey == 139,
          "seven rows at y 139: six lines drawn, the box not moved (bottom %d)", b != NULL ? b->bottom : -1);
    /* without the place: the reskin's rule moves the box up inside the canvas with y's parity (200 - 73 = 127) */
    box_spec(&s, 7, 1, 0);
    CHECK(pdos_r_set(&s) == 0, "seven rows, not at the place");
    b = pdos_r_box(WND);
    (void)pdos_r_surface(WND, &ex, &ey);
    CHECK(b != NULL && b->nlines == 8 && b->y == 127 && ey == 127 && b->bar == 2u && b->bar2 == -1,
          "not at the place: moved up to y 127, every line drawn, the frameless bars of another y");
    /* without the 8-pixel lines font 3's rows are 10 apart */
    box_spec(&s, 2, 0, 1);
    CHECK(pdos_r_set(&s) == 0 && pdos_r_box(WND) != NULL && pdos_r_box(WND)->h == 10 && pdos_r_box(WND)->h8 == 0u,
          "without h8 the font's line height 10");
    pdos_r_remove(WND);
    CHECK(pdos_r_box(WND) == NULL && npx(41, 144) == 2u, "removed (the MenuZ's return): the leader screen again");
    /* the diag line's box: the first one with two rows or more (the first choice) */
    pdos_leader_reset();
    pdos_leader_note_box(36, 139, -1, 0, 8, 3);  /* a speech */
    pdos_leader_note_box(36, 139, 4, 1, 8, 3);   /* one row */
    pdos_leader_note_box(36, 139, 1, 2, 8, 3);   /* the first choice */
    pdos_leader_note_box(36, 139, 1, 3, 8, 3);   /* a later one with more rows */
    d = pdos_leader_diag();
    CHECK(d->boxes == 4u && d->box_x == 36 && d->box_y == 139 && d->box_first == 1 && d->box_rows == 2 &&
              d->box_h == 8 && d->box_font == 3 && strstr(pdos_leader_diag_line(), "box_y 139") != NULL,
          "the diag keeps the first choice (two rows): %s", pdos_leader_diag_line());
    pdos_reskin_reset();
    pdos_compose_reset();
    pdos_glyph_fonts(NULL);
}

/* ---- OPT-GFX-EGA-05: the throne room with the program's driver EGA ---------------------------------------- */
/* E0 tables: BACK's 5 dithers 1 and 2; GOVT's and KING's tables give EGA 0 for some indices (transparent) */
static void ega_tables(int on)
{
    PdosPic *pics[3] = {&g_govt, &g_back, &g_king};
    int i, k;
    for (k = 0; k < 3; k++) {
        pics[k]->has_e0 = (uint8_t)on;
        pics[k]->e0_first = 0u;
        pics[k]->e0_last = 255u;
        pics[k]->e0_n = on ? 256u : 0u;
        for (i = 0; i < 256; i++) {
            pics[k]->e0[i] = k == 0   ? (uint8_t)((((i * 7) & 0xF) << 4) | ((i * 3 + 1) & 0xF))
                             : k == 1 ? (uint8_t)0x12u
                                      : (uint8_t)((((i + 5) & 0xF) << 4) | (i & 0xF));
        }
    }
}

static void test_ega(void)
{
    PdosLeaderScene sc;
    PdosMach *m;
    PdosDac dac;
    int i, last;
    const PdosLeaderDiag *d;
    ega_tables(1);
    setup();
    pdos_ega_select(1);                              /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    m = pdos_mn();
    d = pdos_leader_diag();
    dac = m->dac;
    sc.civ = 1;
    sc.tribe = 5;
    sc.portrait = 3;
    sc.style = 4;
    sc.rank = 5;
    CHECK(pdos_leader_compose(m, &sc) == 1 && g_asked_king == PDOS_F_KINK03_PIC,
          "EGA: leader 3 from KINK03.PIC (O6:1F2D..1F42: name byte 3 := 'k')");
    g_ega_ref = 1;
    g_exp_king = &g_kink;
    exp_room(1, 5);
    CHECK(diff_surf(&m->page[1], &g_exp.page[0]) == 0 && diff_surf(&m->page[0], &g_exp.page[0]) == 0,
          "EGA: BACK, the figures and KINK03's body through their tables (KINK03 without one: the low nibble), "
          "EGA colour 0 transparent; page 0 page 1's copy (%d differ)",
          diff_surf(&m->page[1], &g_exp.page[0]));
    CHECK(memcmp(m->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA: the DAC unchanged: the M0 block of O6:230A does nothing (E#28)");
    last = -1;
    pdos_leader_frame(m, &sc, 2, 9, 1, &last);
    for (i = 0; i < 3; i++) {
        int v = (i + 1) & 3;
        exp_blit(SLOT_X[i] + 9, 38, &g_govt, 29 + 161, 25 * v + 1, 28, 24);
    }
    exp_blit(118, 35, &g_kink, 121, 1, 59, 20);
    exp_blit(118, 55, &g_kink, 61, 121, 59, 29);
    CHECK(diff_surf(&m->page[0], &g_exp.page[0]) == 0 && d->attendants == 3u && d->faces == 2u,
          "EGA: the attendants and KINK03's expressions the same way (%d differ)",
          diff_surf(&m->page[0], &g_exp.page[0]));
    sc.portrait = 0;
    CHECK(pdos_leader_compose(m, &sc) == 1 && g_asked_king == PDOS_F_KINK00_PIC, "EGA: leader 0 from KINK00.PIC");
    sc.portrait = 5;
    g_exp_king = &g_king;
    CHECK(pdos_leader_compose(m, &sc) == 1 && g_asked_king == PDOS_F_KING05_PIC, "EGA: leader 5 from KING05.PIC");
    exp_room(1, 5);
    CHECK(diff_surf(&m->page[0], &g_exp.page[0]) == 0 && memcmp(m->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA: KING05's body through its E0 table, the DAC unchanged (%d differ)",
          diff_surf(&m->page[0], &g_exp.page[0]));
    g_ega_ref = 0;
    pdos_ega_select(0);
    sc.portrait = 3;
    CHECK(pdos_leader_compose(m, &sc) == 1 && g_asked_king == PDOS_F_KING03_PIC && m->dac.v[64][0] == g_king_pal.m0[192],
          "VGA again: leader 3 from KING03.PIC with pdos_recipe_king's DAC");
    exp_room(1, 5);
    CHECK(diff_surf(&m->page[0], &g_exp.page[0]) == 0, "VGA again: the pictures' own indices");
    ega_tables(0);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_pics();
    pdos_mach_init(&g_exp);
    test_rules();
    test_p98_rules();                   /* OPT-GFX-PC98-05 */
    test_compose();
    test_ega();
    test_prov();
    test_audience();
    test_audience_cases();
    test_boxes();
    pdos_leader_set_log(NULL, NULL);
    pdos_leader_set_query(NULL);
    pdos_palace_set_query(NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    pdos_prov_rules_clear();
    pdos_mach_free(&g_exp);
    return pdos_check_finish("test_pdos_leader");
}
