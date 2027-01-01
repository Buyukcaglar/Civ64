/*
 * pdos_scn_palace.glue.c - the DOS palace (pdos_scn_palace.h; extension D7j).  Portable C.
 *
 * This is civ64's own part: the scene's session, the core's state read through the query, the programs' words filled
 * from it, the programs' calls (pictures, cuts, sprites, fills, texts) turned into civ64's drawing, the shadow owner and
 * the PC-98's preview, which that program does not have.  What the palace is made of, where its pieces go, which labels
 * show and what a key or a click chooses is the programs' own code, recompiled from the builder's copies: overlay 17 of
 * the DOS CIV.EXE (O17) and of the PC-98's (OVL17; recomp/editions16.py, pdos_scn_palace.spec.py).
 *
 * The programs have a memory of their own, made at the first use: the drawing they call may run other recompiled
 * routines.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_p98.h"                                /* OPT-GFX-PC98-06 */
#include "pdos_p98st.h"
#include "pdos_pal.h"
#include "pdos_prov.h"
#include "pdos_registry.h"
#include "pdos_reskin.h"
#include "pdos_scene.h"
#include "pdos_scn_leader.h"                    /* extension D7k: the leader screen's surfaces, through this owner */
#include "pdos_scn_palace.h"
#include "pdos_scn_pedia.h"                     /* extension D7h: the Civilopedia's surfaces, through this owner */
#include "pdos_shadow.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_rc.h"

/* without an edition its routines end at once and its tables are empty */
#ifdef CIV_NO_DOS
static const uint8_t g_words[1] = {0u};
static int rc_palace(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef CIV_NO_PC98
static const uint8_t g_words98[1] = {0u};
static const uint8_t g_cult98[16] = {0u};
static const uint8_t g_w98[10] = {0u};
static int rc_palace98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef _MSC_VER
#pragma optimize("", off)                   /* long functions: cl /O2 is slow on them */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif

/* the scene rows (DOS-PROFILE.md 1.2..1.5) */
#define ROW_PICTURE 25u                     /* dialog 148: the palace window (GR_DialogOpen 1158:09B4) */
#define ROW_VIEW 104u                       /* OpenPalaceView 1158:08E7 (ends at GR_DialogClose's entry, D7j) */
#define ROW_IMPROVE 124u                    /* RunPalaceImprovement 1158:0000 */

/* the call sites (return addresses) of the core's palace functions (core/seg041_1140_r2.c, seg044_1158_r.c) */
#define RA_KING 0x1158004Au                 /* ShowTextDialog(KING "*PALACE", 20, 16), 1158:0045 */
#define RA_VIEW_FIRST 0x11580054u           /* OpenPalaceView(0) in the improvement, 1158:0051 */
#define RA_PROMPT 0x115800A2u               /* DrawCenteredShadowedScreenText(prompt, 160, 25, 4), 1158:009D */
#define RA_DIGIT 0x1158016Au                /* DrawShadowedScreenText(digit, 48k - 36, 144, 14), 1158:0165 */
#define RA_LETTER 0x115801EBu               /* DrawShadowedScreenText(letter, 120j + 40, 160, 14), 1158:01E6 */
#define RA_WAIT1 0x11580266u                /* WaitForKeyOrClick, the section, 1158:0261 */
#define RA_WAIT2 0x11580838u                /* WaitForKeyOrClick, the style, 1158:0833 */
#define RA_VIEW_NEW 0x115808A5u             /* OpenPalaceView(0) after the commit, 1158:08A2 */
#define RA_VIEW_ARRIVAL 0x11D806BBu         /* OpenPalaceView(1) in ShowSpaceshipArrival 11D8:06B6 (extension D7l) */
#define RA_OPEN_DLG 0x115809B9u             /* GR_DialogOpen(148, 1, &g_palaceWindow), 1158:09B4 */
#define RA_OPEN_PORT 0x11580A2Cu            /* GR_PortOpen(g_palacePort, ...), 1158:0A27 */

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_LEVEL 0x135000DCu                /* g_palaceSectionLevel[12] (int) */
#define VA_VARIANT 0x135000C4u              /* g_palaceSectionVariant[12] (int) */
#define VA_PORT 0x13500056u                 /* g_palacePort */
#define VA_CLICK_Y 0x1328000Eu              /* g_clickY */
#define VA_CLICK_X 0x13280010u              /* g_clickX */
#define VA_CLICK_BUTTON 0x13280012u         /* g_mouseClickButton */
#define OF_PORT_BITMAP 0x1Au                /* a GrPort's graf hBitmap (pdos_shadow.h, D6a) */

/* the DOS scene (SCENES-PLAY 7.8; DOS listing ovl17.lst) */
#define PAL_X0 0x10                         /* O17:08E0: mov [bp-1Ch], 10h */
#define FONT 1                              /* the font in play (inferred: P14, OB4; PDOS_R_FONT) */

/* OPT-GFX-PC98-06: the PC-98's scene (OVL17; PC-98 pixels) */
#define VA_HUMAN 0x12D84300u                /* g_humanPlayer */
#define VA_PLAYER_CIV_ID 0x12D84454u        /* g_playerCivId[8] (int): the slot's tribe */
#define P98_LEVELS 4                        /* the art's levels 0..3 */
#define P98_SKY 14                          /* CBACK's sky: the preview boxes' ground (port choice) */
#define TEXT_MAX 160

/* ---- the queries ------------------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

static uint16_t def_ret_ax(void)
{
    return w16q_ret_ax();
}
#else
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static uint16_t def_ret_ax(void)
{
    return 0u;
}
#endif

static const PdosPic *def_pic(int file)
{
    return pdos_assets_status() == PDOS_OK ? pdos_pic(file) : NULL;
}

static PdosPalaceQ g_q = {def_read, def_ret_ax, def_pic, pdos_table_u16, pdos_table_u8, pdos_table_str};

void pdos_palace_set_query(const PdosPalaceQ *q)
{
    g_q.read = def_read;
    g_q.ret_ax = def_ret_ax;
    g_q.pic = def_pic;
    g_q.u16 = pdos_table_u16;
    g_q.u8 = pdos_table_u8;
    g_q.str = pdos_table_str;
    if (q != NULL) {
        if (q->read != NULL) {
            g_q.read = q->read;
        }
        if (q->ret_ax != NULL) {
            g_q.ret_ax = q->ret_ax;
        }
        if (q->pic != NULL) {
            g_q.pic = q->pic;
        }
        if (q->u16 != NULL) {
            g_q.u16 = q->u16;
        }
        if (q->u8 != NULL) {
            g_q.u8 = q->u8;
        }
        if (q->str != NULL) {
            g_q.str = q->str;
        }
    }
}

/* ---- state ------------------------------------------------------------------------------------------------------- */
enum { K_NONE = 0, K_IMPROVE, K_VIEW };
enum {                                      /* the improvement's steps (the listing's order) */
    S_KING = 0,                             /* O17:0000..00D2: the palace, the KING box over it */
    S_PROMPT,                               /* O17:00DA..0222: the prompt box and the labels */
    S_SELECT,                               /* O17:0231: the first wait */
    S_PREVIEW,                              /* O17:030E..06BE: the preview drawn */
    S_STYLE,                                /* O17:06C8: the second wait */
    S_COMMIT,                               /* O17:070A..075D: the palace again, the commit */
    S_REVEAL,                               /* O17:0780: G#10 */
    S_FINAL                                 /* O17:078D: R:1459:0918, then the end */
};
static struct {
    uint8_t kind;                           /* K_* */
    uint8_t step;                           /* S_* (the improvement) */
    uint8_t opening;                        /* between OpenPalaceView's entry and GR_DialogOpen's exit: the next dialog
                                               148 is the palace window */
    uint8_t hidden;                         /* the DOS pointer hidden */
    uint8_t ready25;                        /* row 25's readiness before the scene (restored at its end) */
    uint8_t ready104;
    uint8_t king;                           /* inside the KING ShowTextDialog (1158:0045) */
    int8_t idx;                             /* the first choice, -1 none */
    uint16_t wnd;                           /* the palace window, 0 none */
    uint16_t bmp;                           /* the palace port's bitmap, 0 none (followed when the port's bitmap is
                                               replaced: GR_PortDataToBitmap in OpenPalaceView) */
} g;
static PdosPalaceDiag g_d;
static char g_line[512];
static void (*g_log)(void *ctx, const struct PdosLogStep *s);
static void *g_log_ctx;
static uint8_t g_mark;                      /* the claimed shadows' context */
static PdosTl g_tl;                         /* the reveal's dissolve (TX, its own grid) */
static PdosTlSession g_ses;

static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;        /* no timeline of its own (TS): a probe step, as the report's */
    s.frame = 0u;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

/* ---- reads ------------------------------------------------------------------------------------------------------- */
static uint16_t rd16(uint32_t vptr, int *ok)
{
    uint8_t b[2] = {0u, 0u};
    if (g_q.read(vptr, b, 2u) != 2u) {
        *ok = 0;
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static int16_t arg16(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    return (int16_t)rd16(at(p->arg_base, 2u * i), &ok);
}

static uint32_t arg32(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    uint32_t lo = rd16(at(p->arg_base, 2u * i), &ok);
    uint32_t hi = rd16(at(p->arg_base, 2u * i + 2u), &ok);
    return lo | (hi << 16);
}

static void rd_text(uint32_t vptr, char *dst, uint32_t max)
{
    uint32_t i;
    dst[0] = '\0';
    for (i = 0u; vptr != 0u && i + 1u < max; i++) {
        uint8_t c = 0u;
        if (g_q.read(at(vptr, i), &c, 1u) != 1u || c == 0u) {
            break;
        }
        dst[i] = (char)c;
    }
    dst[i < max ? i : max - 1u] = '\0';
}

int pdos_palace_read_state(PdosPalaceState *st)
{
    int i;
    int ok = 1;
    for (i = 0; i < PDOS_PALACE_SECTIONS; i++) {
        st->level[i] = (int16_t)rd16(VA_LEVEL + 2u * (uint32_t)i, &ok);
        st->variant[i] = (int16_t)rd16(VA_VARIANT + 2u * (uint32_t)i, &ok);
    }
    return ok;
}

/* ---- the programs' machines ---------------------------------------------------------------------------------------- */
#define DS PDOS_RC_DS                       /* DOS's DGROUP; its stack is in it, as the program's (near pointers) */
#define DS98 0x5000u                        /* the PC-98's */
#define OVL 0x2374u                         /* the overlay area */
#define OVL98 0x1E00u
#define BP 0xFC00u                          /* the frame of a routine entered behind its prologue */
#define SP (BP - 0x120u)
#define PORT_0 0xF000u                      /* the screen's port and page 1's: a word with the page */
#define PORT_1 0xF010u
#define ZERO 0xF020u                        /* a byte that is 0 */

/* DGROUP */
#define G_PORT_0 0x00AAu                    /* the two ports */
#define G_PORT_1 0x19D4u
#define G_WORDS 0x4ADEu                     /* the strings, widths and y offsets (the specification's DATA) */
#define G_WIDTHS 0x4B2Cu                    /* 5 words */
#define G_YOFS 0x4B36u
#define YOFS_N 75
#define G_VARIANT 0xB222u                   /* words by section */
#define G_HANDLE 0xB23Cu                    /* words by section and half */
#define G_TYPE 0xB25Eu                      /* bytes by section and half */
#define G_LEVEL 0xD91Eu
#define G_VGA 0xD762u
#define G_BUTTON 0xDB3Au                    /* the click: its button, x and y */
#define G_CX 0xDB3Cu
#define G_CY 0xDB3Eu
#define G_DEBA 0xDEBAu
/* O17:0000's locals */
#define L_K (BP - 0x108u)
#define L_STYLE (BP - 0x10Au)
#define L_IDX (BP - 0x10Eu)
#define L_NEW (BP - 0x110u)
/* O17:07EC's */
#define C_SHAPE (BP - 0x26u)
#define C_S (BP - 0x22u)

/* the PC-98's DGROUP */
#define Q_PORT_0 0x1BE6u
#define Q_PORT_2 0x1ACCu
#define Q_WORDS 0x4A26u
#define Q_VARIANT 0x9D56u
#define Q_KIND 0x9D92u                      /* K[]: bytes by section, kept across compositions */
#define Q_SPC1 0xBCC8u                      /* the far pointers of the two sprite files */
#define Q_SPC2 0xBCCCu
#define Q_TRIBE 0xC00Au
#define Q_LEVEL 0xC114u
#define Q_MODE 0xC6D2u                      /* 1: the composition leaves the screen's mode alone */

enum { M_RULE = 0, M_COMPOSE, M_PREVIEW, M_SCREEN };
typedef struct Cut {
    const PdosPic *pic;                     /* a garden's picture; else */
    int8_t file;                            /* the castle on page 1 when it was cut */
    int16_t r[4];
} Cut;
typedef struct Run {
    DosCpu c;                               /* first: a hook's context is the run */
    PdosMach *m;
    int mode;
    int ok;
    uint16_t at;                            /* the probe or the call (its offset) that ended a rule's run */
    int16_t v[4];                           /* what it found */
    char name[3][16];                       /* file names */
    int8_t castle;                          /* the castle's file on page 1, -1 none */
    const PdosPic *pic;                     /* the preview's */
    Cut cut[20];
    int cuts;
    uint8_t polls, clicked, seen;
    uint16_t key;
    const uint8_t *text;                    /* the label looked for */
    /* the PC-98's */
    PdosP98Spc spc[2];
    uint8_t have[2];
    const PdosP98Pic *strips;
} Run;
static uint8_t *g_mem;
static int16_t g_new_level;                 /* the last preview's level */

static uint8_t *memory(void)
{
    if (g_mem == NULL) {
        g_mem = (uint8_t *)host_alloc(DOSC_MEM);
        if (g_mem != NULL) {
            memset(g_mem, 0, DOSC_MEM);
        }
    }
    return g_mem;
}

static uint16_t get(const Run *r, uint16_t off)
{
    return (uint16_t)dosc_r16(&r->c, r->c.ds, off);
}

static void put(Run *r, uint16_t off, int v)
{
    dosc_w16(&r->c, r->c.ds, off, (uint16_t)v);
}

static void name_at(const Run *r, uint16_t off, char out[16])
{
    int i;
    for (i = 0; i < 15; i++) {
        out[i] = (char)dosc_r8(&r->c, r->c.ds, (uint16_t)(off + i));
        if (out[i] == '\0') {
            return;
        }
    }
    out[15] = '\0';
}

static void text_at(const Run *r, uint16_t off, uint8_t out[TEXT_MAX])
{
    int i;
    for (i = 0; i < TEXT_MAX - 1; i++) {
        out[i] = (uint8_t)dosc_r8(&r->c, r->c.ds, (uint16_t)(off + i));
        if (out[i] == 0u) {
            return;
        }
    }
    out[i] = 0u;
}

/* the C library's: a string's copy, its end, a small number */
static void copy_str(Run *r, uint16_t d, uint16_t s)
{
    uint8_t b;
    do {
        b = (uint8_t)dosc_r8(&r->c, r->c.ds, s++);
        dosc_w8(&r->c, r->c.ds, d++, b);
    } while (b != 0u);
}

static void add_str(Run *r, uint16_t d, uint16_t s)
{
    while (dosc_r8(&r->c, r->c.ds, d) != 0u) {
        d++;
    }
    copy_str(r, d, s);
}

static void digit_str(Run *r, int v, uint16_t d)
{
    dosc_w8(&r->c, r->c.ds, d, (uint8_t)('0' + v % 10));
    dosc_w8(&r->c, r->c.ds, (uint16_t)(d + 1u), 0u);
}

static int hook_dos(DosCpu *c, int kind, uint32_t value);
static int hook_98(DosCpu *c, int kind, uint32_t value);

static int run_init(Run *r, int mode, PdosMach *m, int p98)
{
    memset(r, 0, sizeof *r);
    pdos_rc_cpu(&r->c, NULL, p98 ? hook_98 : hook_dos, r);
    r->c.mem = memory();
    r->mode = mode;
    r->m = m;
    r->ok = 1;
    r->castle = -1;
    if (r->c.mem == NULL) {
        return 0;
    }
    r->c.ds = r->c.es = r->c.ss = p98 ? DS98 : DS;
    r->c.bp = BP;
    r->c.sp = SP;
    memset(r->c.mem + dosc_lin(r->c.ds, SP - 0x100u), 0, 0x120u + 0x140u);
    return 1;
}

/* a run on O17 with the state's words; the sections next to the table count as not built */
static int run_dos(Run *r, int mode, PdosMach *m, const PdosPalaceState *st)
{
    int i;
    if (!run_init(r, mode, m, 0)) {
        return 0;
    }
    memcpy(r->c.mem + dosc_lin(DS, G_WORDS), g_words, sizeof g_words);
    for (i = -2; i < PDOS_PALACE_SECTIONS + 2; i++) {
        int in = st != NULL && i >= 0 && i < PDOS_PALACE_SECTIONS;
        put(r, (uint16_t)(G_LEVEL + 2 * i), in ? st->level[i] : -1);
        put(r, (uint16_t)(G_VARIANT + 2 * i), in ? st->variant[i] : 0);
    }
    memset(r->c.mem + dosc_lin(DS, G_HANDLE), 0, 2u * 2u * 8u);
    put(r, G_PORT_0, PORT_0);
    put(r, G_PORT_1, PORT_1);
    put(r, PORT_0, 0);
    put(r, PORT_1, 1);
    put(r, ZERO, 0);
    put(r, G_VGA, m == NULL || m->vga);
    if (mode == M_COMPOSE || mode == M_PREVIEW) {
        for (i = 0; i < 5; i++) {
            put(r, (uint16_t)(G_WIDTHS + 2 * i), g_q.u16(PDOS_T_PALACE_WIDTHS, (uint32_t)i));
        }
        for (i = 0; i < YOFS_N; i++) {
            dosc_w8(&r->c, DS, (uint16_t)(G_YOFS + i), g_q.u8(PDOS_T_PALACE_YOFS, (uint32_t)i));
        }
    }
    return 1;
}

/* goes on at ip; `call`: a far call with the n arguments pushed before */
static int go(Run *r, uint16_t ip, int call)
{
    if (call) {
        dosc_enter(&r->c, r->c.ds == DS98 ? OVL98 : OVL, ip, 1);
    } else {
        r->c.cs = r->c.ds == DS98 ? OVL98 : OVL;
        r->c.ip = ip;
    }
    return r->c.ds == DS98 ? rc_palace98(&r->c) : rc_palace(&r->c);
}

/* ---- drawing ----------------------------------------------------------------------------------------------------- */
/* G#32 of a rectangle of a picture (a sprite G#2 cut from the picture's page): colour 0 transparent; clipped to the
 * surface (the DOS G#32 does not clip; every placement of the listing lies inside the page).  OPT-GFX-EGA-06: on EGA
 * the cut holds the page's EGA colours, which E#19 wrote through the picture's E0 table at its own coordinates (the
 * picture at (0, 0) of page 1); whole (R:1FA1:044C, the picture made a sprite by E#35) takes the opposite phase */
static void sprite(PdosSurf *dst, int32_t x, int32_t y, const PdosPic *pic, int32_t sx, int32_t sy, int32_t w,
                   int32_t h, int whole)
{
    int32_t r, c;
    int ega;
    if (pic == NULL || pic->px == NULL) {
        return;
    }
    ega = pdos_surf_ega(dst) != NULL;
    for (r = 0; r < h; r++) {
        int32_t dy = y + r;
        int32_t py = sy + r;
        if (dy < 0 || dy >= dst->h || py < 0 || py >= (int32_t)pic->h) {
            continue;
        }
        for (c = 0; c < w; c++) {
            int32_t dx = x + c;
            int32_t px = sx + c;
            uint8_t v;
            if (dx < 0 || dx >= dst->w || px < 0 || px >= (int32_t)pic->w) {
                continue;
            }
            v = pic->px[(size_t)py * pic->w + (size_t)px];
            if (ega) {
                v = pdos_ega_pic_px(pic, v, px + (whole != 0), py);
            }
            if (v != 0u) {
                dst->px[(size_t)dy * (size_t)dst->stride + (size_t)dx] = v;
            }
        }
    }
    pdos_surf_dirty(dst, x < 0 ? 0 : x, y < 0 ? 0 : y, x + w, y + h);
}

/* R:1FA1:0254 / 01A2: a picture's rows written to the page at (0, y) (palette not applied); 0 when missing.
 * OPT-GFX-EGA-06: on EGA E#19 writes them through the picture's E0 table at the screen's coordinates */
static int rows_to(PdosSurf *dst, int file, int32_t y)
{
    const PdosPic *pic = file >= 0 ? g_q.pic(file) : NULL;
    int ega = pdos_surf_ega(dst) != NULL;
    int32_t r, x;
    if (pic == NULL || pic->px == NULL || pic->w != PDOS_SCR_W) {
        g_d.pic_missing++;
        return 0;
    }
    for (r = 0; r < (int32_t)pic->h && y + r < dst->h; r++) {
        if (y + r >= 0) {
            uint8_t *row = dst->px + (size_t)(y + r) * (size_t)dst->stride;
            const uint8_t *src = pic->px + (size_t)r * PDOS_SCR_W;
            if (ega) {
                for (x = 0; x < PDOS_SCR_W; x++) {
                    row[x] = pdos_ega_pic_px(pic, src[x], x, y + r);
                }
            } else {
                memcpy(row, src, PDOS_SCR_W);
            }
        }
    }
    pdos_surf_dirty(dst, 0, y < 0 ? 0 : y, PDOS_SCR_W, y + (int32_t)pic->h);
    return 1;
}
/* a copy of the machine's port of a page (its origin, limits and span), in DOS font 1 */
static PdosPort port_on(PdosMach *m, int page)
{
    PdosPort p;
    const PdosPort *mp = pdos_mach_port(m, page);
    if (mp != NULL) {
        p = *mp;
    } else {
        pdos_port_init(&p, &m->page[0], 1);
    }
    p.font = FONT;
    return p;
}


/* a sprite of the palace's or the preview's pieces or a garden */
static void dos_sprite(Run *r, int page, int32_t x, int32_t y, unsigned h)
{
    const Cut *k = h > 0u && h <= (unsigned)r->cuts ? &r->cut[h - 1u] : NULL;
    const PdosPic *pic;
    PdosSurf *dst = &r->m->page[page & 1];
    if (r->mode == M_PREVIEW && r->pic == NULL) {
        return;
    }
    if (k == NULL) {
        g_d.piece_none++;                            /* the listing would draw the slot's last sprite (FFh) */
        return;
    }
    if (k->pic != NULL) {
        sprite(dst, x, y, k->pic, 0, 0, (int32_t)k->pic->w, (int32_t)k->pic->h, 1);
        return;
    }
    pic = k->file >= 0 ? g_q.pic(k->file) : NULL;
    if (pic == NULL) {
        g_d.pic_missing++;
        r->ok = 0;
        return;
    }
    sprite(dst, x, y, pic, k->r[0], k->r[1], k->r[2], k->r[3], 0);
    g_d.pieces++;
}

static int dos_probe(Run *r, uint16_t at)
{
    DosCpu *c = &r->c;
    if (r->mode == M_RULE) {
        if (at == 0x0F02u && !r->seen) {             /* the quadrant is made: the width's rule reads the style again */
            r->seen = 1u;
            put(r, G_VARIANT + 2u, r->v[0]);
            return 0;
        }
        if (at == 0x0E74u) {
            r->v[0] = (int16_t)(c->bx + c->di);
        }
        r->at = at;
        return 1;
    }
    switch (at) {
    case 0x0E74u:                                    /* DrawPiece's y offset; its sprite's handle is on the stack */
        if ((uint16_t)(c->bx + c->di) >= YOFS_N && dosc_r16(c, c->ss, c->sp) != 0u) {
            g_d.yofs_out++;
            c->bx = 0u;
            c->di = (uint16_t)(ZERO - G_YOFS);
        }
        return 0;
    case 0x00C5u:                                    /* the ends of the parts that are run */
    case 0x0747u:
    case 0x07DCu:
    case 0x0CE8u:
        return r->mode == M_SCREEN;
    case 0x0C94u:
        return r->mode == M_COMPOSE;
    default:
        return 0;
    }
}

static int hook_dos(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    PdosMach *m = r->m;
    PdosPort p;
    uint8_t text[TEXT_MAX];
    char name[16];
    uint16_t ret;
    int i;
#define A(i) dosc_arg(c, kind, (i))
#define S(i) ((int16_t)A(i))
    if (kind == DOSC_PROBE) {
        return dos_probe(r, (uint16_t)value);
    }
    if (kind != DOSC_FAR) {
        return 1;
    }
    ret = (uint16_t)dosc_r16(c, c->ss, c->sp);
    c->ax = value == 0x20452098u || value == 0x1D050AC9u ? 0u : c->ax;
    switch (value) {
    /* ---- the C library and the small helpers */
    case 0x20451E62u:
        copy_str(r, A(0), A(1));
        break;
    case 0x20451E22u:
        add_str(r, A(0), A(1));
        break;
    case 0x20451F6Au:
        digit_str(r, S(0), A(1));
        c->ax = A(1);
        break;
    case 0x1DC4007Cu:                                /* a number within its bounds */
        c->ax = (uint16_t)(S(0) < S(1) ? S(1) : S(0) > S(2) ? S(2) : S(0));
        break;
    /* ---- the input */
    case 0x01A80223u:                                /* the wait goes on: nothing was chosen */
        if (r->polls++ != 0u) {
            r->at = 0u;
            return 1;
        }
        break;
    case 0x20452098u:
        c->ax = r->clicked ? 0u : 1u;
        break;
    case 0x1D050AC9u:
        c->ax = r->key >= 'A' && r->key <= 'Z' ? (uint16_t)(r->key + 'a' - 'A') : r->key;   /* 1158:02AF tolower */
        break;
    case 0x01A80268u:                                /* the pointer goes: the choice is made */
    case 0x000004D4u:                                /* the sad palace's fade */
        if (r->mode == M_RULE) {
            r->at = (uint16_t)value;
            return 1;
        }
        break;
    case 0x04034545u:                                /* the preview is drawn */
        return 1;
    /* ---- pictures */
    case 0x1FA10254u:
        name_at(r, A(1), name);
        i = pdos_file_id(name);
        if (ret == 0x1086u) {                        /* a castle, for its cuts */
            r->castle = (int8_t)i;
            if (r->mode == M_PREVIEW) {
                r->pic = i >= 0 ? g_q.pic(i) : NULL;
                g_d.pic_missing += r->pic == NULL;
            }
        } else if (!rows_to(&m->page[A(0) & 1u], i, 0)) {
            r->ok = 0;
        }
        break;
    case 0x1FA101A2u:
        name_at(r, A(3), r->name[0]);
        if (r->mode == M_RULE) {
            return 1;
        }
        if (!rows_to(&m->page[A(0) & 1u], pdos_file_id(r->name[0]), S(2))) {
            r->ok = 0;
        }
        break;
    case 0x1FA1044Cu:                                /* a garden: the whole picture a sprite */
        name_at(r, A(0), r->name[0]);
        if (r->mode == M_RULE) {
            return 1;
        }
        i = pdos_file_id(r->name[0]);
        c->ax = 0xFFFFu;
        if (r->cuts < (int)(sizeof r->cut / sizeof r->cut[0]) && i >= 0) {
            Cut *k = &r->cut[r->cuts];
            memset(k, 0, sizeof *k);
            k->pic = g_q.pic(i);
            if (k->pic != NULL) {
                c->ax = (uint16_t)++r->cuts;
            }
        }
        if (c->ax == 0xFFFFu) {
            g_d.pic_missing++;
            r->ok = 0;
        }
        break;
    case 0x0000077Du:                                /* G#2: a cut of page 1 */
        if (r->mode == M_RULE) {
            for (i = 0; i < 4; i++) {
                r->v[i] = S(1 + i);
            }
            return 1;
        }
        c->ax = 0u;
        if (r->cuts < (int)(sizeof r->cut / sizeof r->cut[0])) {
            Cut *k = &r->cut[r->cuts++];
            k->pic = NULL;
            k->file = r->castle;
            for (i = 0; i < 4; i++) {
                k->r[i] = S(1 + i);
            }
            c->ax = (uint16_t)r->cuts;
        }
        break;
    case 0x0000084Du:                                /* G#32 */
        if (A(3) != 0xFFFFu) {
            dos_sprite(r, get(r, A(0)), S(1), S(2), A(3));
        }
        break;
    case 0x1FA1026Cu:                                /* a picture's palette; EGA: E#28 ignores M0 */
        name_at(r, A(0), name);
        {
            const PdosPic *pic = g_q.pic(pdos_file_id(name));
            if (pic == NULL) {
                g_d.pic_missing += ret == 0x0CE5u;
            } else if (m->vga) {
                pdos_dac_load_m0(&m->dac, pic);
            }
        }
        break;
    /* ---- fills, copies, texts */
    case 0x00000BFAu:
        if (r->mode == M_RULE) {
            r->at = (uint16_t)value;
            return 1;
        }
        p = port_on(m, get(r, A(0)) & 1);
        pdos_fill_rect(&p, S(1), S(2), S(3), S(4), (uint8_t)A(5));
        break;
    case 0x000007FBu:
        pdos_copy_rect(pdos_mach_port(m, get(r, A(0)) & 1), S(1), S(2), S(3), S(4),
                       pdos_mach_port(m, get(r, A(5)) & 1), S(6), S(7));
        break;
    case 0x018200B3u: {                              /* the heading: the query's text */
        uint32_t len = 0u;
        const uint8_t *t = g_q.str(PDOS_T_PALACE_SELECT, 0u, &len);
        if (t == NULL) {
            g_d.pic_missing++;
            break;
        }
        len = len < TEXT_MAX ? len : TEXT_MAX - 1u;
        memcpy(text, t, len);
        text[len] = 0u;
        p = port_on(m, 0);
        pdos_text_centred(&p, text, S(1), S(2), (uint8_t)A(3));
        break;
    }
    case 0x01820086u:
        text_at(r, A(0), text);
        p = port_on(m, 0);
        pdos_text_shadow(&p, text, S(1), S(2), (uint8_t)A(3));
        break;
    default:                                         /* the pointer, the tunes, the picture memory: nothing here */
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
#undef A
#undef S
}

/* ---- O17's rules ------------------------------------------------------------------------------------------------- */
int pdos_palace_shape(const PdosPalaceState *st, int s)
{
    Run r;
    if (!run_dos(&r, M_RULE, NULL, st)) {
        return 0;
    }
    put(&r, C_S, s);
    r.c.si = (uint16_t)(2 * s);
    (void)go(&r, 0x0B17u, 0);
    return (int16_t)get(&r, C_SHAPE);
}

void pdos_palace_types(const PdosPalaceState *st, int s, int actual, int8_t types[2])
{
    Run r;
    uint16_t at = (uint16_t)(G_TYPE + 2 * s);
    if (!run_dos(&r, M_RULE, NULL, st)) {
        return;
    }
    dosc_w8(&r.c, DS, at, (uint8_t)types[0]);
    dosc_w8(&r.c, DS, (uint16_t)(at + 1u), (uint8_t)types[1]);
    dosc_push(&r.c, 0u);
    dosc_push(&r.c, (uint16_t)actual);
    dosc_push(&r.c, (uint16_t)s);
    (void)go(&r, 0x0CFEu, 1);
    types[0] = (int8_t)dosc_r8(&r.c, DS, at);
    types[1] = (int8_t)dosc_r8(&r.c, DS, (uint16_t)(at + 1u));
}

/* section 1 in the style asked for, its first half of the type: LoadSprites from its quadrant to the cut G#2 */
int pdos_palace_cut(int t, int style, int wide, int16_t rect[4])
{
    Run r;
    if (!run_dos(&r, M_RULE, NULL, NULL)) {
        return 0;
    }
    put(&r, G_VARIANT + 2u, style);
    dosc_w8(&r.c, DS, G_TYPE + 2u, (uint8_t)t);
    put(&r, BP - 0x12u, 1);                          /* the section */
    put(&r, BP + 8u, 1);                             /* the palace's, not the preview's */
    r.v[0] = (int16_t)(wide != 0);
    if (go(&r, 0x0FFCu, 0) != DOSC_WAIT || r.at != 0u) {
        return 0;                                    /* no sprite (FFh) */
    }
    memcpy(rect, r.v, sizeof r.v);
    return 1;
}

int pdos_palace_yofs_index(int level, int variant, int type)
{
    Run r;
    int i;
    if (type < 0 || !run_dos(&r, M_RULE, NULL, NULL)) {
        return -1;
    }
    put(&r, G_VARIANT + 2u, variant);
    dosc_w8(&r.c, DS, G_TYPE + 2u, (uint8_t)type);
    for (i = 0; i < 3; i++) {                        /* the half, y, x */
        dosc_push(&r.c, 0u);
    }
    dosc_push(&r.c, 1u);
    dosc_push(&r.c, (uint16_t)level);
    if (go(&r, 0x0E2Fu, 1) != DOSC_WAIT) {
        return -1;
    }
    return r.v[0] < 0 || r.v[0] >= YOFS_N ? -1 : r.v[0];
}

/* a label's test from ip on: 1 when the run comes to `yes` */
static int label_shown(const PdosPalaceState *st, int k, uint16_t ip, uint16_t yes)
{
    Run r;
    if (!run_dos(&r, M_RULE, NULL, st)) {
        return 0;
    }
    put(&r, L_K, k);
    (void)go(&r, ip, 0);
    return r.at == yes;
}

int pdos_palace_digit_shown(const PdosPalaceState *st, int k)
{
    return label_shown(st, k, 0x0148u, 0x016Au);
}

int pdos_palace_letter_shown(const PdosPalaceState *st, int j)
{
    return label_shown(st, j, 0x01CDu, 0x01DAu);
}

/* a wait from ip on with one key or click: the local it chose, -1 when it waits again */
static int choose(const PdosPalaceState *st, uint16_t ip, uint16_t local, int ax, int clicked, int cx, int cy, int *v)
{
    Run r;
    if (!run_dos(&r, M_RULE, NULL, st)) {
        return 0;
    }
    put(&r, G_LEVEL - 2u, 0);
    r.key = (uint16_t)ax;
    r.clicked = (uint8_t)(clicked != 0);
    put(&r, G_BUTTON, clicked != 0);
    put(&r, G_CX, cx);
    put(&r, G_CY, cy);
    if (go(&r, ip, 0) != DOSC_WAIT || r.at != 0x0268u) {
        return 0;
    }
    *v = (int16_t)get(&r, local);
    return 1;
}

int pdos_palace_choose_section(const PdosPalaceState *st, int ax, int clicked, int cx, int cy)
{
    int v = -1;
    return choose(st, 0x0231u, L_IDX, ax, clicked, cx, cy, &v) && v >= 0 && v < PDOS_PALACE_SECTIONS ? v : -1;
}

int pdos_palace_choose_style(int ax, int clicked, int cx)
{
    int v = -1;
    return choose(NULL, 0x06C8u, L_STYLE, ax, clicked, cx, 0, &v) ? v : -1;
}

/* the picture that the run from ip on names, for one garden at this level */
static int named_file(int garden, int level, uint16_t ip)
{
    PdosPalaceState st;
    Run r;
    if (level < 1 || level > 3) {
        return -1;
    }
    memset(&st, 0, sizeof st);
    st.level[garden] = (int16_t)level;
    if (!run_dos(&r, M_RULE, NULL, &st) || go(&r, ip, 0) != DOSC_WAIT || r.name[0][0] == '\0') {
        return -1;
    }
    return pdos_file_id(r.name[0]);
}

int pdos_palace_garden_file(int level, int right)
{
    return named_file(right ? 11 : 9, level, 0x0BE1u);
}

int pdos_palace_strip_file(int level)
{
    return named_file(10, level, 0x08A7u);
}

int pdos_palace_sad_fades(int vga, int deba)
{
    Run r;
    if (!run_dos(&r, M_RULE, NULL, NULL)) {
        return 0;
    }
    put(&r, G_VGA, vga);
    put(&r, G_DEBA, deba);
    (void)go(&r, 0x0CA2u, 0);
    return r.at == 0x04D4u;
}

/* ---- OPT-GFX-PC98-06: the PC-98's OVL17 (docs/pc98-graphics-record.md 4.13) ---------------------------------------- */
static int8_t g_cult = -1;                  /* the culture of the last composition, -1 none */
static uint8_t g_kind[8];                   /* K[] as the last composition left it */

static int spc98(const char *name, PdosP98Spc *out)
{
    uint32_t len = 0u;
    const uint8_t *b = pdos_p98_file(name, &len);
    return b != NULL && pdos_p98_spc_open(b, len, out) == PDOS_D_OK;
}

/* a run on OVL17; the art ends at level 3 (port choice: the core's level 4 as 3) */
static int run_98(Run *r, int mode, PdosMach *m, const PdosPalaceState *st)
{
    int i;
    if (!run_init(r, mode, m, 1)) {
        return 0;
    }
    memcpy(r->c.mem + dosc_lin(DS98, Q_WORDS), g_words98, sizeof g_words98);
    for (i = -1; i <= PDOS_PALACE_SECTIONS; i++) {
        int l = st != NULL && i >= 0 && i < PDOS_PALACE_SECTIONS && i != 8 ? st->level[i] : -1;
        put(r, (uint16_t)(Q_LEVEL + 2 * i), l < P98_LEVELS ? l : P98_LEVELS - 1);
    }
    put(r, Q_PORT_0, PORT_0);
    put(r, Q_PORT_2, PORT_1);
    put(r, PORT_0, 0);
    put(r, PORT_1, 2);
    put(r, Q_MODE, 1);
    put(r, Q_SPC1, 0);                               /* the two files: this module's numbers */
    put(r, Q_SPC2, 1);
    memcpy(r->c.mem + dosc_lin(DS98, Q_KIND), g_kind, sizeof g_kind);
    return 1;
}

static int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

static void upper_name(const Run *r, uint16_t off, char out[16])
{
    int i;
    name_at(r, off, out);
    for (i = 0; out[i] != '\0'; i++) {
        out[i] = (char)upper((unsigned char)out[i]);
    }
}

static int hook_98(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    PdosMach *m = r->m;
    char name[16];
    uint16_t ret;
    int i;
#define A(i) dosc_arg(c, kind, (i))
#define S(i) ((int16_t)A(i))
    if (kind == DOSC_PROBE) {
        r->at = (uint16_t)value;
        return r->mode == M_RULE;
    }
    if (kind != DOSC_FAR) {
        return 1;
    }
    ret = (uint16_t)dosc_r16(c, c->ss, c->sp);
    switch (value) {
    case 0x1AC301A0u:                                /* the stack for a routine's locals */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    case 0x1AC308EEu:
        digit_str(r, S(0), A(1));
        c->ax = A(1);
        break;
    case 0x1AC3087Cu:
        add_str(r, A(0), A(1));
        break;
    case 0x1AC308BCu:
        copy_str(r, A(0), A(1));
        break;
    case 0x032100AAu:                                /* a label: the one looked for */
        if (r->text != NULL && dosc_r8(c, c->ds, A(0)) == r->text[0]) {
            r->v[0] = S(1);
            r->v[1] = S(2);
            r->seen = 1u;
        }
        break;
    case 0x1A1B0322u: {                              /* a picture into a page, its palette not applied */
        const PdosP98Pic *q;
        upper_name(r, A(1), name);
        q = pdos_p98_pic(name);
        if (A(0) == 2u) {                            /* the strips' */
            r->strips = q;
            g_d.pic_missing += q == NULL;
        } else if (q == NULL || !pdos_load_p98_pic(m, A(0) & 1, q, 1, 0)) {
            g_d.pic_missing++;
            r->ok = 0;
            return 1;
        }
        break;
    }
    case 0x00DC0255u:                                /* a strip, opaque */
        if (r->strips != NULL) {
            PdosSurf *dst = &m->page[get(r, A(5)) & 1u];
            int y;
            for (y = 0; y < S(4) && S(7) + y < dst->h; y++) {
                memcpy(dst->px + (size_t)(S(7) + y) * (size_t)dst->stride + A(6),
                       r->strips->px + (size_t)(S(2) + y) * PDOS_P98_WIDTH + A(1), A(3));
            }
            pdos_surf_dirty(dst, 0, S(7), dst->w, dst->h);
        }
        break;
    case 0x1A1B037Cu:                                /* a sprite file */
        i = A(0) & 1;
        if (r->mode == M_RULE) {
            upper_name(r, A(2), r->name[i]);
            break;
        }
        upper_name(r, A(2), name);
        r->have[i] = (uint8_t)spc98(name, &r->spc[i]);
        if (!r->have[i] && ret != 0x0A0Au && ret != 0x0A87u) {   /* the castle's: no palace (a garden's: counted below) */
            g_d.pic_missing++;
            r->ok = 0;
            return 1;
        }
        break;
    case 0x1A1B0360u:                                /* the culture's palette (pal98) */
        upper_name(r, A(0), r->name[2]);
        break;
    case 0x1A1B0392u:                                /* a sprite's handle */
        c->ax = (uint16_t)((A(1) & 1u) << 8 | (A(0) & 0xFFu));
        break;
    case 0x00DC02B0u:
        if (r->mode == M_RULE) {
            r->v[0] = S(1);
            r->v[1] = S(2);
            break;
        }
        {
            const PdosP98Spc *f = &r->spc[A(3) >> 8 & 1u];
            uint32_t n = A(3) & 0xFFu;
            uint16_t w = 0u, h = 0u;
            PdosSurf *dst = &m->page[get(r, A(0)) & 1u];
            if (ret != 0x0B53u) {                    /* a garden, not a piece */
                if (r->have[A(3) >> 8 & 1u]) {
                    pdos_p98_sprite(dst, f, n, S(1), S(2));
                } else {
                    g_d.pic_missing++;
                }
                break;
            }
            pdos_p98_spc_size(f, n, &w, &h);
            if (w == 0u || h == 0u) {
                g_d.piece_none++;
                break;
            }
            pdos_p98_sprite(dst, f, n, S(1), S(2));
            g_d.pieces++;
        }
        break;
    default:                                         /* the screen's mode and its palette */
        c->ax = 0u;
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
#undef A
#undef S
}

int pdos_palace_culture98(int tribe)
{
#ifdef CIV_NO_PC98
    (void)tribe;
    (void)g_cult98;
    return -1;
#else
    return tribe >= 0 && tribe < (int)sizeof g_cult98 ? (int)g_cult98[tribe] : -1;
#endif
}

/* a width of the PC-98's pieces */
static int32_t w98(int i)
{
    return g_w98[2 * i] | (g_w98[2 * i + 1] << 8);
}

int pdos_palace_files98(int culture, char spc1[16], char spc2[16], char pic[16])
{
    Run r;
    if (culture < 0 || culture >= PDOS_PALACE_CULTURES98 || !run_98(&r, M_RULE, NULL, NULL)) {
        return 0;
    }
    dosc_push(&r.c, (uint16_t)culture);
    if (go(&r, 0x0B5Cu, 1) != DOSC_DONE) {
        return 0;
    }
    memcpy(spc1, r.name[0], 16u);
    memcpy(spc2, r.name[1], 16u);
    memcpy(pic, r.name[2], 16u);
    return 1;
}

/* 0B04 for section 0, which no palace has, at y 0 */
int pdos_palace_yofs98(int level, int culture, int kind)
{
    Run r;
    int i;
    if (level < 0 || level >= P98_LEVELS || culture < 0 || culture >= PDOS_PALACE_CULTURES98 || kind < 0 || kind > 4 ||
        !run_98(&r, M_RULE, NULL, NULL)) {
        return 0;
    }
    put(&r, Q_VARIANT, culture);
    dosc_w8(&r.c, DS98, Q_KIND, (uint8_t)kind);
    for (i = 0; i < 4; i++) {                        /* the sprite, y, x, the section */
        dosc_push(&r.c, 0u);
    }
    dosc_push(&r.c, (uint16_t)level);
    (void)go(&r, 0x0B04u, 1);
    return r.v[1];
}

int pdos_palace_brush98(int level, int right, char name[16], int16_t *x, int16_t *y)
{
    PdosPalaceState st;
    Run r;
    if (level < 1 || level > 3) {
        return 0;
    }
    memset(&st, 0, sizeof st);
    st.level[right ? 11 : 9] = (int16_t)level;
    if (!run_98(&r, M_RULE, NULL, &st) || go(&r, 0x09D3u, 0) != DOSC_WAIT) {
        return 0;
    }
    memcpy(name, r.name[0], 16u);
    *x = r.v[0];
    *y = r.v[1];
    return 1;
}

int pdos_palace_label98(const uint8_t *text, int16_t *x, int16_t *y)
{
    PdosPalaceState st;
    Run r;
    if (text == NULL || text[0] == 0u || text[1] != 0u) {
        return 0;
    }
    memset(&st, 0, sizeof st);                       /* every label shows */
    if (!run_98(&r, M_RULE, NULL, &st)) {
        return 0;
    }
    r.text = text;
    if (go(&r, 0x0131u, 0) != DOSC_STOP || !r.seen) {
        return 0;
    }
    *x = r.v[0];
    *y = r.v[1];
    return 1;
}

/* a section's shape by the PC-98's own code, as O17's */
static int shape98(const PdosPalaceState *st, int s)
{
    Run r;
    if (!run_98(&r, M_RULE, NULL, st)) {
        return 0;
    }
    put(&r, BP - 0x2Cu, s);
    r.c.si = (uint16_t)(2 * s);
    (void)go(&r, 0x08CCu, 0);
    return (int16_t)get(&r, BP - 0x30u);
}

/* the human's culture now (0 E when unreadable, counted) */
static int culture98(void)
{
    int ok = 1;
    int16_t civ = (int16_t)rd16(VA_HUMAN, &ok);
    int16_t tribe = ok && civ >= 0 && civ < 8 ? (int16_t)rd16(VA_PLAYER_CIV_ID + 2u * (uint32_t)civ, &ok) : (int16_t)-1;
    int c = ok ? pdos_palace_culture98(tribe) : -1;
    if (c < 0) {
        g_d.unread++;
        return 0;
    }
    return c;
}

/* the culture's palette (<c>CASTLE.PIC; 0B5C) into the DAC's 0..15 */
static void pal98(PdosMach *m, int cult)
{
    char s1[16], s2[16], pn[16];
    const PdosP98Pic *q = pdos_palace_files98(cult, s1, s2, pn) ? pdos_p98_pic(pn) : NULL;
    if (q == NULL) {
        g_d.pic_missing++;
        return;
    }
    pdos_p98_dac(&m->dac, q);
}

static int compose98(PdosMach *m, const PdosPalaceState *st)
{
    Run r;
    int t;
    g_cult = (int8_t)culture98();
    if (!run_98(&r, M_COMPOSE, m, st)) {
        return 0;
    }
    for (t = 0; t < 16 && pdos_palace_culture98(t) != g_cult; t++) {
    }
    put(&r, Q_TRIBE, t);                             /* the program goes from the tribe to the culture */
    dosc_push(&r.c, 0u);
    t = go(&r, 0x040Cu, 1);
    memcpy(g_kind, r.c.mem + dosc_lin(DS98, Q_KIND), sizeof g_kind);
    if (t != DOSC_DONE || !r.ok) {
        return 0;
    }
    g_d.composed++;
    return 1;
}

/* ---- the palace ------------------------------------------------------------------------------------------------- */
int pdos_palace_compose(PdosMach *m, const PdosPalaceState *st, int sad)
{
    Run r;
    if (m == NULL || st == NULL) {
        return 0;
    }
    if (m->p98 != 0u) {
        return compose98(m, st);                     /* OPT-GFX-PC98-06: no sad palace on the PC-98 (OVL04 0994..0A2C:
                                                        040C(0)) */
    }
    if (!run_dos(&r, M_COMPOSE, m, st)) {
        return 0;
    }
    dosc_push(&r.c, 0u);
    dosc_push(&r.c, (uint16_t)(sad != 0));
    if (go(&r, 0x07ECu, 1) != DOSC_WAIT) {
        return 0;
    }
    g_d.composed++;
    return r.ok;
}

/* a part of the screen's drawing in O17:0000 or the sad palace's, from ip to its probe */
static void screen_part(PdosMach *m, uint16_t ip)
{
    Run r;
    if (run_dos(&r, M_SCREEN, m, NULL)) {
        (void)go(&r, ip, 0);
    }
}

void pdos_palace_label(PdosMach *m, const uint8_t *text, int16_t x, int16_t y, uint8_t c)
{
    PdosPort p = port_on(m, 0);
    int16_t px, py;
    if (m->p98 != 0u && pdos_palace_label98(text, &px, &py)) {   /* OPT-GFX-PC98-06: 1321:00AA in [9CF2] at x + 1,
                                                                     then in [BBF0] at x: both 0 */
        int16_t dx, dy;
        PdosPort q = pdos_p98_at(&p, px + 1, py, &dx, &dy);
        (void)pdos_text_t(&q, text, dx, dy, 0u);
        q = pdos_p98_at(&p, px, py, &dx, &dy);
        (void)pdos_text_t(&q, text, dx, dy, 0u);
        return;
    }
    pdos_text_shadow(&p, text, x, y, c);            /* R:0182:0086 */
}

/* a section's level, -1 (not built) outside the table */
static int16_t lev(const PdosPalaceState *st, int i)
{
    return i >= 0 && i < PDOS_PALACE_SECTIONS ? st->level[i] : (int16_t)-1;
}

/* OPT-GFX-PC98-06: piece i of f bottom-aligned at PC-98 x in the box (bx, by, bw, bh) of page 0, clipped to it */
static void box_piece98(PdosSurf *s0, const PdosP98Spc *f, int i, int32_t x, int32_t bx, int32_t by, int32_t bw,
                        int32_t bh)
{
    uint16_t w = 0u, h = 0u;
    pdos_p98_spc_size(f, (uint32_t)i, &w, &h);
    if (w == 0u || bx < 0 || by < 0 || bx + bw > s0->w || by + bh > s0->h) {
        g_d.piece_none++;
        return;
    }
    pdos_p98_spc_draw(f, (uint32_t)i, s0->px + (size_t)by * (size_t)s0->stride + (size_t)bx, s0->stride, bw, bh,
                      x - bx, bh - 4 - (int32_t)h);
    pdos_surf_dirty(s0, bx, by, bx + bw, by + bh);
    g_d.pieces++;
}

/* the core's style choice on the PC-98 driver (port choice: the PC-98 has none): a preview in the PC-98's box
 * routine, the palace's words: the panel's box (32, 4, 576, 204), the heading centred at (320, 6) in 0, three boxes
 * (200 k - 160, 20, 160, 184) in the sky's colour with the new level's pieces of the section's shape, alike, and the
 * digits at (200 k - 88, 24) as the labels */
static int preview98(PdosMach *m, const PdosPalaceState *st, int idx)
{
    PdosPort p0 = port_on(m, 0);
    PdosSurf *s0 = &m->page[0];
    PdosSurf *s1 = &m->page[1];
    char s1n[16], s2n[16], pn[16];
    PdosP98Spc a, b;
    const uint8_t *head;
    uint32_t len = 0u;
    int cult = g_cult >= 0 ? g_cult : culture98();
    int nl = lev(st, idx) + 1;
    int shape = shape98(st, idx);
    int wing = SPR98_WING;
    int ok, k;
    int32_t r;
    nl = nl < 1 ? 1 : nl > P98_LEVELS - 1 ? P98_LEVELS - 1 : nl;
    for (r = 0; r < s0->h && r < s1->h; r++) {      /* page 1 again on page 0 (O17:032B) */
        memcpy(s0->px + (size_t)r * (size_t)s0->stride, s1->px + (size_t)r * (size_t)s1->stride,
               (size_t)(s0->w < s1->w ? s0->w : s1->w));
    }
    ok = pdos_palace_files98(cult, s1n, s2n, pn) && spc98(s1n, &a) && spc98(s2n, &b);
    if (!ok) {
        g_d.pic_missing++;
    }
    pdos_p98_box(&p0, (int)PDOS_P98W_PALACE, 32, 4, 576, 204);
    head = g_q.str(PDOS_T_PALACE_SELECT, 0u, &len);
    if (head != NULL) {
        uint8_t buf[TEXT_MAX];
        if (len >= sizeof buf) {
            len = sizeof buf - 1u;
        }
        memcpy(buf, head, len);
        buf[len] = 0u;
        pdos_text98_centred(&p0, buf, 320, 6, 0u);
    } else {
        g_d.pic_missing++;
    }
    for (k = 1; k <= 3; k++) {
        int32_t bx = 200 * k - 160;
        int32_t x;
        uint8_t dig[2];
        pdos_p98_fill(&p0, bx, 20, 160, 184, P98_SKY);
        pdos_p98_frame(&p0, bx, 20, 159, 183, 0u);
        if (ok) {
            x = bx + 20;
            switch (shape) {
            case 0:                                  /* the left end's tower (and section 3's wing) */
                box_piece98(s0, &b, 2 * nl, x, bx + 1, 21, 158, 182);
                if (idx == 3) {
                    box_piece98(s0, &a, 2 * nl + (cult == 3 ? SPR98_WING_J : wing), x + w98(3), bx + 1, 21, 158, 182);
                }
                break;
            case 1:                                  /* two wings */
                box_piece98(s0, &a, 2 * nl + wing, x + 10, bx + 1, 21, 158, 182);
                box_piece98(s0, &a, 2 * nl + SPR98_WING_J, x + 10 + w98(1), bx + 1, 21, 158, 182);
                break;
            case 2:                                  /* the centre */
                box_piece98(s0, &a, nl, bx + 27, bx + 1, 21, 158, 182);
                break;
            default:                                 /* the right end (and section 5's wing) */
                if (idx == 5) {
                    box_piece98(s0, &a, 2 * nl + wing, x, bx + 1, 21, 158, 182);
                    x += w98(1);
                }
                box_piece98(s0, &b, 2 * nl + 1, x, bx + 1, 21, 158, 182);
                break;
            }
        }
        dig[0] = (uint8_t)('0' + k);
        dig[1] = 0u;
        {
            int16_t dx, dy;
            PdosPort q = pdos_p98_at(&p0, 200 * k - 88 + 1, 24, &dx, &dy);
            (void)pdos_text_t(&q, dig, dx, dy, 0u);
            q = pdos_p98_at(&p0, 200 * k - 88, 24, &dx, &dy);
            (void)pdos_text_t(&q, dig, dx, dy, 0u);
        }
    }
    pdos_surf_dirty(s0, 0, 0, s0->w, s0->h);
    g_d.previews++;
    return ok;
}

int pdos_palace_preview(PdosMach *m, const PdosPalaceState *st, int idx)
{
    Run r;
    g_new_level = (int16_t)(LEVEL_TOP);
    if (idx >= 0 && idx < PDOS_PALACE_SECTIONS && st->level[idx] < LEVEL_TOP) {
        g_new_level = (int16_t)(st->level[idx] + 1);
    }
    if (idx < 1 || idx > 7) {
        return 0;
    }
    if (m->p98 != 0u) {
        return preview98(m, st, idx);                /* OPT-GFX-PC98-06 */
    }
    if (!run_dos(&r, M_PREVIEW, m, st)) {
        return 0;
    }
    put(&r, L_IDX, idx);
    if (go(&r, 0x0313u, 0) != DOSC_WAIT) {
        return 0;
    }
    pdos_surf_dirty(&m->page[0], 0, 0, PDOS_SCR_W, PDOS_SCR_H);
    g_d.previews++;
    return r.pic != NULL;
}

void pdos_palace_prompt(PdosMach *m)
{
    PdosPort p0 = port_on(m, 0);
    PdosMenuBox box;
    uint8_t buf[TEXT_MAX];
    const uint8_t *lines[4];
    const uint8_t *t;
    uint32_t len = 0u;
    uint32_t i;
    int n = 0;
    t = g_q.str(PDOS_T_PALACE_PROMPT, 0u, &len);     /* DGROUP:4AF0 */
    if (t == NULL) {
        g_d.pic_missing++;
        return;
    }
    if (len >= sizeof buf) {
        len = sizeof buf - 1u;
    }
    memcpy(buf, t, len);
    buf[len] = 0u;
    lines[n++] = buf;                                /* every line ended by 0Ah (R:1D05:0475) */
    for (i = 0u; i < len && n < 4; i++) {
        if (buf[i] == 0x0Au) {
            buf[i] = 0u;
            if (i + 1u < len) {
                lines[n++] = buf + i + 1u;
            }
        }
    }
    memset(&box, 0, sizeof box);
    box.h8 = 0u;                                     /* DGROUP:3936 taken as FFFFh, as the other boxes of play */
    if (m->p98 != 0u) {                              /* OPT-GFX-PC98-06: 2243:0028(D:4A0C), framed, in the
                                                        palace's words; port choice: moved left until it fits */
        int16_t x = P98_PROMPT_X2 / 2;                /* in DOS units */
        int16_t el, et, er, eb;
        box.p98 = PDOS_P98W_PALACE;
        (void)pdos_menubox_layout(&box, m, &p0, lines, n, x, P98_PROMPT_Y2 / 2);
        pdos_menubox_extent(&box, &el, &et, &er, &eb);
        if (er > PDOS_SCR_W) {
            x = (int16_t)(x - (er - PDOS_SCR_W) < 0 ? 0 : x - (er - PDOS_SCR_W));
            (void)pdos_menubox_layout(&box, m, &p0, lines, n, x, P98_PROMPT_Y2 / 2);
        }
    } else {
        (void)pdos_menubox_layout(&box, m, &p0, lines, n, PROMPT_X, PROMPT_Y);
    }
    pdos_menubox_draw(m, &p0, &box, lines);         /* DGROUP:DB38 = 1 (O17:0122): drawn only, no wait */
    g_d.prompts++;
}

void pdos_palace_sad_finish(PdosMach *m)
{
    if (m->p98 != 0u) {
        PdosPort p0 = port_on(m, 0);
        pdos_fill_rect(&p0, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 0u);
        pal98(m, g_cult >= 0 ? g_cult : culture98());   /* OPT-GFX-PC98-06: no sad palace: the castle's palette */
        return;
    }
    screen_part(m, 0x0CC1u);                         /* black, then SAD.PIC's palette */
}

/* ---- the shadow owner "palace" (draft B 7.5) --------------------------------------------------------------------- */
/* the palace port's bitmap now (g_palacePort +1Ah), 0 before this scene opened its port or when unreadable: the port's
 * bitmap read at GR_PortOpen's exit is replaced inside OpenPalaceView (GR_PortDataToBitmap 10B8:0E36 after the raw
 * bits), and RunPalaceImprovement's preview (FillRect 1158:0462, 04DF; DrawTile 1158:0599..0769) draws on the new
 * one */
static uint16_t port_bitmap(void)
{
    int ok = 1;
    uint16_t h;
    if (g.bmp == 0u) {
        return 0u;
    }
    h = rd16(at(VA_PORT, OF_PORT_BITMAP), &ok);
    return ok ? h : 0u;
}

static int own_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res,
                     void **sctx, void *ctx)
{
    int32_t w = pdos_shadow_logical_size(dev_w);
    int32_t h = pdos_shadow_logical_size(dev_h);
    (void)ctx;
    /* extension D7k: the leader window and the leader port's bitmap (pdos_scn_leader.h; no owner of its own,
       PDOS_OWNER_MAX) */
    if (pdos_leader_claim(kind, key, dev_w, dev_h, rule_set, res)) {
        *sctx = pdos_leader_mark();
        return 1;
    }
    /* extension D7h: the Civilopedia's dialogs 130 and the pedia port's bitmap (pdos_scn_pedia.h; no owner of its
       own) */
    if (pdos_pedia_claim(kind, key, dev_w, dev_h, rule_set, res)) {
        *sctx = pdos_pedia_mark();
        return 1;
    }
    if (rule_set != PDOS_RS_DOS || g.kind == K_NONE || key == 0u) {
        return 0;
    }
    if (kind == PDOS_SK_WINDOW && key == g.wnd) {
        res->res = PDOS_RES_LOGICAL;                 /* the palace window */
        res->w = w < 1 ? 1 : w;
        res->h = h < 1 ? 1 : h;
    } else if (kind == PDOS_SK_BITMAP && (key == g.bmp || key == port_bitmap())) {
        g.bmp = key;                                 /* the palace port's bitmap (replaced: followed) */
        /* at the device resolution: a copy from it makes no logical shadow of its destination (pdos_shadow.h
         * pdos_shadow_get), so the buffers of the preview's DrawTile calls (11A8:0CB1 -> DrawTileImpl: the port's
         * square copied in, the tile composed as raw bits, copied back) get none and their raw bits are not counted;
         * the Windows preview has no DOS counterpart (DOS draws the preview's pieces itself) */
        res->res = PDOS_RES_MAP;
        res->w = dev_w < 1 ? 1 : dev_w;
        res->h = dev_h < 1 ? 1 : dev_h;
    } else {
        return 0;
    }
    *sctx = &g_mark;
    return 1;
}

/* every core drawing on the palace window and port is the Windows palace: absorbed (page 0 is the DOS palace) */
static int own_draw(PdosShadow *s, const struct ObsDraw *d, void *ctx)
{
    (void)d;
    (void)ctx;
    if (s != NULL && pdos_leader_owns(s)) {
        pdos_leader_absorb();                        /* extension D7k: the core's leader screen (page 0 is DOS's) */
        return 1;
    }
    if (s != NULL && pdos_pedia_owns(s)) {
        pdos_pedia_absorb();                         /* extension D7h: the core's Civilopedia (page 0 is DOS's) */
        return 1;
    }
    g_d.absorbed++;
    return 1;
}

static int own_copy(PdosShadow *dst, PdosShadow *src, const struct ObsDraw *d, void *ctx)
{
    (void)src;
    (void)d;
    (void)ctx;
    if (dst != NULL && pdos_leader_owns(dst)) {
        pdos_leader_absorb();                        /* extension D7k */
        return 1;
    }
    if (dst != NULL && pdos_pedia_owns(dst)) {
        pdos_pedia_absorb();                         /* extension D7h */
        return 1;
    }
    if (dst == NULL || pdos_shadow_ctx(dst) != (void *)&g_mark) {
        return 0;
    }
    g_d.absorbed++;
    return 1;
}

static const PdosShadowHooks g_hooks = {(uint8_t)PDOS_RSBIT(PDOS_RS_DOS), own_claim, own_draw, own_copy, NULL, NULL};

/* ---- the reveal (TX): G#10 on its own grid ------------------------------------------------------------------------ */
static int reveal_prog(PdosTl *tl)
{
    if (tl->pc == 0u) {
        uint16_t n = (uint16_t)(DISSOLVE > 0 ? DISSOLVE : PDOS_PALACE_DISSOLVE);   /* the PC-98 alone: the DOS palace's (port choice) */
        pdos_tl_step(tl, "palace_reveal", "O17:0780", n);
        tl->pc = 1u;
        pdos_tl_dissolve(tl, 1, n, "O17:0780");
        pdos_tl_tail(tl);                            /* the core's end during the dissolve: the rest at once */
        return 1;
    }
    g_d.reveal_frames = tl->frame;
    pdos_tl_step(tl, "palace_reveal_end", "O17:0788", (int32_t)tl->frame);
    if (g.kind == K_IMPROVE && g.step == S_REVEAL) {
        g.step = S_FINAL;                            /* O17:0788: R:0403:4545, then R:1459:0918 */
    }
    return 0;
}

/* ---- the scene --------------------------------------------------------------------------------------------------- */
static void rows(int on)
{
    if (on) {
        g.ready25 = (uint8_t)pdos_scene_is_ready(ROW_PICTURE);
        g.ready104 = (uint8_t)pdos_scene_is_ready(ROW_VIEW);
        pdos_scene_set_ready(ROW_PICTURE, 1);
        pdos_scene_set_ready(ROW_VIEW, 1);
        if (g.kind == K_IMPROVE) {
            pdos_scene_set_ready(ROW_IMPROVE, 1);
        }
    } else {
        pdos_scene_set_ready(ROW_PICTURE, g.ready25);
        pdos_scene_set_ready(ROW_VIEW, g.ready104);
        pdos_scene_set_ready(ROW_IMPROVE, 0);
    }
}

/* compose (page 1), then page 0 black, the CBACK palette, page 1 to page 0: O17:0055..00BD (R:0403:07A5..0800) */
static void show_palace(const PdosPalaceState *st)
{
    PdosMach *m = pdos_mn();
    (void)pdos_palace_compose(m, st, 0);
    pdos_dac_copy_range(&m->dac, &pdos_ma()->dac, 0, 255);   /* PDOS_PAL_KEEP: the play palette in the DAC */
    if (m->p98 == 0u) {
        screen_part(m, 0x0055u);
    } else {                                         /* OPT-GFX-PC98-06 */
        const PdosPic *cb = g_q.pic(PDOS_F_CBACK_PIC);
        PdosPort p0 = port_on(m, 0);
        pdos_fill_rect(&p0, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 0u);
        if (cb != NULL && m->vga) {
            pdos_dac_load_m0(&m->dac, cb);
        }
        pal98(m, g_cult >= 0 ? g_cult : 0);          /* 0B5C's <c>CASTLE.PIC (BEF6), at once (port choice: no fades);
                                                        16..31 keep play's for the KING box */
        pdos_copy_rect(pdos_mach_port(m, 1), 0, 0, PDOS_SCR_W, PDOS_SCR_H, pdos_mach_port(m, 0), 0, 0);
    }
    pdos_compose_note_n_drawn();
}

static void begin(int kind, const ObsProbe *p)
{
    PdosPalaceState st;
    if (!pdos_palace_read_state(&st)) {
        g_d.unread++;
        return;                                      /* nothing to compose: the rows stay not ready (the A frame) */
    }
    memset(&g, 0, sizeof g);
    g.kind = (uint8_t)kind;
    g.idx = -1;
    g.hidden = 1u;                                   /* O17:0009, R:0403:0796: R:01A8:0268 */
    show_palace(&st);
    rows(1);
    if (kind == K_IMPROVE) {
        g.step = S_KING;
        g_d.improvements++;
        log_step("palace", "O17:0000", (int32_t)ROW_IMPROVE, p->t_us);
    } else {
        g.opening = 1u;
        g_d.views++;
        log_step("palace", "R:0403:0796", (int32_t)ROW_VIEW, p->t_us);
    }
}

static void end(uint64_t t_us)
{
    int p98, kind;
    if (g.kind == K_NONE) {
        return;
    }
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_finish(&g_tl, t_us);                 /* the dissolve's rest at once (its tail) */
    }
    p98 = pdos_mn()->p98 != 0u;
    if ((g.kind == K_IMPROVE && !pdos_mn()->vga) || p98) {
        if (!p98) {
            screen_part(pdos_mn(), 0x07BAu);         /* OPT-GFX-EGA-06: black before R:0238:1B44 on EGA */
        } else {                                     /* OPT-GFX-PC98-06: the PC-98 fills black always (03B2..0404,
                                                        24E1:0821's ClearPage) */
            PdosPort p0 = port_on(pdos_mn(), 0);
            pdos_fill_rect(&p0, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 0u);
        }
        pdos_compose_note_n_drawn();
        g_d.ega_black++;
    }
    rows(0);
    kind = p98 ? PDOS_EXIT_NONE : PDOS_EXIT_1B44;   /* OPT-GFX-PC98-06: 1358:1DBC sets BASE.PIC's palette at once */
    pdos_fx_exit_set(kind);                          /* O17:07DC, R:0403:0826: R:0238:1B44 */
    g_d.ends++;
    log_step("palace_end", p98 ? "OVL17 1000:03B2" : g.kind == K_IMPROVE ? "O17:07DC" : "R:0403:0826", (int32_t)kind,
             t_us);
    memset(&g, 0, sizeof g);
    g.idx = -1;
}

static void choice1(const ObsProbe *p)
{
    PdosPalaceState st;
    int ok = 1;
    int clicked = rd16(VA_CLICK_BUTTON, &ok) != 0u;
    int16_t cx = (int16_t)rd16(VA_CLICK_X, &ok);
    int16_t cy = (int16_t)rd16(VA_CLICK_Y, &ok);
    int idx;
    if (!ok || !pdos_palace_read_state(&st)) {
        g_d.unread++;
        return;
    }
    idx = pdos_palace_choose_section(&st, (int)(int16_t)g_q.ret_ax(), clicked, cx, cy);
    if (idx < 0) {
        return;                                      /* the core waits again (O17:0231) */
    }
    g.idx = (int8_t)idx;
    g.hidden = 1u;                                   /* O17:030E */
    log_step("palace_choice", "O17:030E", idx, p->t_us);
    if (idx >= 9) {
        g.step = S_COMMIT;                           /* a garden: O17:0353 -> 0747, the reveal follows */
        return;
    }
    (void)pdos_palace_preview(pdos_mn(), &st, idx);
    pdos_compose_note_n_drawn();
    g.step = S_PREVIEW;
    log_step("palace_preview", "O17:03D4", g_new_level, p->t_us);
}

static void choice2(const ObsProbe *p)
{
    PdosPalaceState st;
    int ok = 1;
    int clicked = rd16(VA_CLICK_BUTTON, &ok) != 0u;
    int16_t cx = (int16_t)rd16(VA_CLICK_X, &ok);
    int v;
    if (!ok) {
        g_d.unread++;
        return;
    }
    v = pdos_palace_choose_style((int)(int16_t)g_q.ret_ax(), clicked, cx);
    if (v < 0) {
        return;                                      /* O17:06C8 again */
    }
    g.hidden = 1u;                                   /* O17:070A */
    g.step = S_COMMIT;
    log_step("palace_style", "O17:070A", v, p->t_us);
    if (pdos_palace_read_state(&st)) {               /* not committed yet: the palace as it was (O17:071C..073F) */
        PdosMach *m = pdos_mn();
        (void)pdos_palace_compose(m, &st, 0);
        if (m->p98 == 0u) {
            screen_part(m, 0x0722u);
        } else {
            pdos_copy_rect(pdos_mach_port(m, 1), 0, 0, PDOS_SCR_W, PDOS_SCR_H, pdos_mach_port(m, 0), 0, 0);
        }
        pdos_compose_note_n_drawn();
    } else {
        g_d.unread++;
    }
}

/* the core's second OpenPalaceView (the state committed): O17:075D..0780, the new palace on page 1 and G#10 */
static void reveal(const ObsProbe *p)
{
    PdosPalaceState st;
    if (!pdos_palace_read_state(&st)) {
        g_d.unread++;
        return;
    }
    (void)pdos_palace_compose(pdos_mn(), &st, 0);
    g.step = S_REVEAL;
    g.hidden = 1u;
    g.opening = 1u;
    g_d.reveals++;
    pdos_tl_start(&g_tl, PDOS_SEQ_FX_DISSOLVE, p->t_us);   /* its first steps at the instant (M2) */
}

void pdos_palace_on_probe(const ObsProbe *p)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, p->t_us);                 /* the dissolve reaches the probe's time first */
    }
    if (p->phase == OBS_ENTER) {
        switch (p->id) {
        case OBS_P_RunPalaceImprovement:
            if (g.kind != K_NONE) {
                end(p->t_us);                        /* a scene without its end: forget it */
            }
            begin(K_IMPROVE, p);
            break;
        case OBS_P_OpenPalaceView:
            if (p->ra == RA_VIEW_ARRIVAL) {
                break;                               /* the arrival's palace (extension D7l) */
            }
            if (g.kind == K_IMPROVE) {
                if (p->ra == RA_VIEW_FIRST) {
                    g.step = S_PROMPT;               /* O17:00DA..011F: the box's rows from page 1, page 0 to page 1 */
                    g.opening = 1u;
                } else if (p->ra == RA_VIEW_NEW) {
                    reveal(p);
                }
            } else if (g.kind == K_NONE) {
                begin(K_VIEW, p);                    /* R:0403:0796 */
            }
            break;
        case OBS_P_ShowTextDialog:
            if (g.kind == K_IMPROVE && p->ra == RA_KING) {
                g.hidden = 0u;                       /* R:1D05:0135 in O17:00D2's box */
                g.king = 1u;                         /* its box's dialog follows (GR_DialogOpen 1220:00FD) */
            }
            break;
        case OBS_P_DrawCenteredShadowedScreenText:
            if (g.kind == K_IMPROVE && p->ra == RA_PROMPT) {
                pdos_palace_prompt(pdos_mn());
                pdos_compose_note_n_drawn();
                log_step("palace_prompt", "O17:0134", 0, p->t_us);
            }
            break;
        case OBS_P_DrawShadowedScreenText:
            if (g.kind == K_IMPROVE && (p->ra == RA_DIGIT || p->ra == RA_LETTER)) {
                char raw[TEXT_MAX];
                uint8_t txt[TEXT_MAX];
                rd_text(arg32(p, 0u), raw, sizeof raw);
                (void)pdos_fold((const uint8_t *)raw, strlen(raw), txt, sizeof txt);
                pdos_palace_label(pdos_mn(), txt, arg16(p, 2u), arg16(p, 3u), LABEL_COLOUR);  /* O17:01AE, 0209 */
                pdos_compose_note_n_drawn();
                g_d.labels++;
            }
            break;
        case OBS_P_WaitForKeyOrClick:
            if (g.kind == K_IMPROVE && p->ra == RA_WAIT1 && g.step == S_PROMPT) {
                g.step = S_SELECT;                   /* O17:022C: R:01A8:0250 (already shown) */
                g.hidden = 0u;
            } else if (g.kind == K_IMPROVE && p->ra == RA_WAIT2 && g.step == S_PREVIEW) {
                g.step = S_STYLE;                    /* O17:06BE..06C3: R:0403:4545, R:01A8:0250 */
                g.hidden = 0u;
            }
            break;
        default:
            break;
        }
        return;
    }
    if (p->phase != OBS_EXIT || g.kind == K_NONE) {
        return;
    }
    switch (p->id) {
    case OBS_P_GR_DialogOpen:
        OBS_AT_EXIT(OBS_P_GR_DialogOpen);
        if (p->ra == RA_OPEN_DLG) {
            g.opening = 0u;
        }
        break;
    case OBS_P_GR_PortOpen:
        OBS_AT_EXIT(OBS_P_GR_PortOpen);
        if (p->ra == RA_OPEN_PORT) {
            int ok = 1;
            uint16_t h = rd16(at(VA_PORT, OF_PORT_BITMAP), &ok);
            g.bmp = ok ? h : 0u;
        }
        break;
    case OBS_P_ShowTextDialog:
        OBS_AT_EXIT(OBS_P_ShowTextDialog);
        if (p->ra == RA_KING) {
            g.king = 0u;
        }
        break;
    case OBS_P_OpenPalaceView:
        OBS_AT_EXIT(OBS_P_OpenPalaceView);
        if (g.kind == K_VIEW && p->ra != RA_VIEW_ARRIVAL) {
            g.hidden = 0u;                           /* R:0403:0808: R:01A8:0250 before the wait */
        }
        break;
    case OBS_P_WaitForKeyOrClick:
        OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);
        if (g.kind == K_IMPROVE && p->ra == RA_WAIT1 && g.step == S_SELECT) {
            choice1(p);
        } else if (g.kind == K_IMPROVE && p->ra == RA_WAIT2 && g.step == S_STYLE) {
            choice2(p);
        }
        break;
    case OBS_P_RunPalaceImprovement:
        OBS_AT_EXIT(OBS_P_RunPalaceImprovement);
        if (g.kind == K_IMPROVE) {
            end(p->t_us);                            /* the improvement returned (its window already gone) */
        }
        break;
    default:
        break;
    }
}

void pdos_palace_on_event(const ObsEvent *e)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, e->t_us);
    }
    switch (e->type) {
    case OBS_DLG_CREATE:
        if (g.kind == K_IMPROVE && g.king && e->hwnd != 0u && (e->u.create.tmpl == 136u || e->u.create.tmpl == 145u)) {
            /* the KING text's box (ShowTextDialog's MenuZ at (0, 0), dialog 136 or 145): DOS draws it at (20, 16)
               (O17:00C5..00D2, R:1D05:0018), the re-skinned box's place (pdos_reskin_anchor) */
            pdos_reskin_anchor(e->hwnd, KING_X, KING_Y);
            g_d.king_boxes++;
        }
        if (g.kind != K_NONE && g.opening && e->hwnd != 0u && e->u.create.tmpl == 148u) {
            g.wnd = e->hwnd;                         /* the palace window (GR_DialogOpen(0x94, ...)) */
            g.bmp = 0u;                              /* its port follows (GR_PortOpen 1158:0A27) */
        }
        break;
    case OBS_WND_CREATE:
    case OBS_WND_DESTROY:
        if (e->hwnd == 0u || e->hwnd != g.wnd) {
            break;
        }
        g.wnd = 0u;
        g.bmp = 0u;
        if (g.kind == K_VIEW || (g.kind == K_IMPROVE && (g.step == S_REVEAL || g.step == S_FINAL))) {
            end(e->t_us);                            /* ClosePalaceView: the last wait took its key, the map follows */
        }                                            /* the improvement's first window (1158:089B): the scene goes on */
        break;
    default:
        break;
    }
}

void pdos_palace_advance(uint64_t t_us)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, t_us);
    }
}

int pdos_palace_shown(void)
{
    return g.kind != K_NONE;
}

uint16_t pdos_palace_wnd(void)
{
    return g.kind != K_NONE ? g.wnd : 0u;
}

int pdos_palace_phase(void)
{
    if (g.kind == K_VIEW) {
        return PDOS_PALACE_WAIT;
    }
    if (g.kind != K_IMPROVE) {
        return PDOS_PALACE_NONE;
    }
    switch (g.step) {
    case S_KING:
    case S_PROMPT:
    case S_SELECT:
    case S_STYLE:
        return PDOS_PALACE_SELECT;
    case S_FINAL:
        return PDOS_PALACE_WAIT;
    default:
        return PDOS_PALACE_BUSY;
    }
}

int pdos_palace_pointer_hidden(void)
{
    return g.kind != K_NONE && g.hidden;
}

void pdos_palace_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
    pdos_tl_set_log(&g_tl, fn, ctx);
}

void pdos_palace_reset(void)
{
    if (g_q.read == NULL) {
        pdos_palace_set_query(NULL);
    }
    memset(&g, 0, sizeof g);
    g.idx = -1;
    memset(&g_d, 0, sizeof g_d);
    host_free(g_mem);                                /* the programs' machine: made again at the next run */
    g_mem = NULL;
    g_cult = -1;                                     /* OPT-GFX-PC98-06 (K[] kept: the listing's bytes) */
    pdos_tl_session_init(&g_ses);
    g_ses.fade_measured = 1u;                        /* M4: in play the session's first fade is long past */
    pdos_tl_bind(&g_tl, reveal_prog, pdos_mn(), &g_ses, NULL);
    pdos_tl_set_log(&g_tl, g_log, g_log_ctx);
    (void)pdos_shadow_hooks("palace", &g_hooks, NULL);
    (void)pdos_prov_rule(PDOS_PROV_T7_PIC_LO, PDOS_PROV_T7_PIC_HI, pdos_prov_t7);
}

const PdosPalaceDiag *pdos_palace_diag(void)
{
    return &g_d;
}

static size_t line_field(size_t at, const char *name, uint32_t v)
{
    char digits[10];
    size_t n = 0u;
    if (at + 1u < sizeof g_line) {
        g_line[at++] = ' ';
    }
    while (*name != '\0' && at + 1u < sizeof g_line) {
        g_line[at++] = *name++;
    }
    if (at + 1u < sizeof g_line) {
        g_line[at++] = ' ';
    }
    do {
        digits[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < sizeof digits);
    while (n > 0u && at + 1u < sizeof g_line) {
        g_line[at++] = digits[--n];
    }
    g_line[at] = '\0';
    return at;
}

const char *pdos_palace_diag_line(void)
{
    size_t at;
    memcpy(g_line, "palace", 7u);
    at = 6u;
    at = line_field(at, "improvements", g_d.improvements);
    at = line_field(at, "views", g_d.views);
    at = line_field(at, "composed", g_d.composed);
    at = line_field(at, "pieces", g_d.pieces);
    at = line_field(at, "piece_none", g_d.piece_none);
    at = line_field(at, "yofs_out", g_d.yofs_out);
    at = line_field(at, "pic_missing", g_d.pic_missing);
    at = line_field(at, "king_boxes", g_d.king_boxes);
    at = line_field(at, "prompts", g_d.prompts);
    at = line_field(at, "labels", g_d.labels);
    at = line_field(at, "previews", g_d.previews);
    at = line_field(at, "reveals", g_d.reveals);
    at = line_field(at, "reveal_frames", g_d.reveal_frames);
    at = line_field(at, "ends", g_d.ends);
    at = line_field(at, "absorbed", g_d.absorbed);
    at = line_field(at, "unread", g_d.unread);
    (void)line_field(at, "ega_black", g_d.ega_black);
    return g_line;
}
