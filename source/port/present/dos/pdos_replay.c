/*
 * pdos_replay.c - logical replay (pdos_replay.h; extension D6b; ext-d1-draft-B.md 8.1..8.4).  The primitives'
 * functions and argument words are those of the port's sources (claude/src): FillRectLogical 11E8:0504
 * (port far, x, y, w, h, colour), FrameRectLogical 1220:1086 and FrameRectDoubleDevice 1220:114B (x, y, w, h,
 * colour), DrawScreenLine 10D8:0000 (x1, y1, x2, y2, colour; through DrawAxisAlignedLine 11E8:0912 to
 * FillRectLogical at (min x, y1)), DrawTextAtPortXY 10D8:00E0 (text far, device x, y, colour), DrawScreenText
 * 10D8:01B0, DrawShadowedScreenText 10D8:01FA (text far, x, y, colour), DrawScreenTextWithShadow 10D8:02DF (...,
 * shadow colour), DrawCenteredScreenText 10D8:0528, DrawCenteredShadowedScreenText 10D8:046E (text far, cx, y,
 * colour), DrawCenteredScreenTextWithShadow 10D8:0495 (..., shadow colour), DrawShapeAndFlush 11E8:0674 (port
 * far, x, y, hShape), DrawMapSprite 11C8:008A (index, x, y: g_mapSprites[index] 1420:9350),
 * DrawImprovementIconLogical 1030:84BE (id, x, y: ids 22..24 none, g_improvementIcons[id - 1, less 3 from 24]
 * 1420:98F4 at ScaleLogical coordinates into g_currentGrPort), DrawTextInRect 1098:0ED1 (text far, rect far,
 * flags, colour index), TextBoxSetup 1068:2072 (text far, rect far, delta far) / TextBoxDraw 1068:258F (handle,
 * justify) / TextBoxDrawAndClose 1068:255A, TruncateStringToLogicalWidth 11D0:02E4 (str far, width) and
 * FlushSquareToWindow 11E8:07C3 (x, y; copy only, a frame for the kind check).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_fontmap.h"
#include "pdos_glyph.h"
#include "pdos_pal.h"
#include "pdos_prov.h"
#include "pdos_replay.h"
#include "pdos_scene.h"
#include "pdos_scn_city.h"                /* extension D7d */
#include "pdos_scn_cityview.h"            /* extension D7e */
#include "pdos_scn_leader.h"              /* extension D7k */
#include "pdos_scn_news.h"                /* extension D7o (a D7i follow-up) */
#include "pdos_scn_pedia.h"               /* extension D7h */
#include "pdos_shadow.h"
#include "pdos_ui.h"
#include "w16_obs.h"

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_DIALOG_PORT 0x14209948u          /* g_currentDialogPort (far pointer) */
#define VA_CITY_MODE 0x1260002Cu            /* g_cityTileDrawMode */
#define VA_SCROLL_Y 0x140800C4u             /* g_mapScrollY */
#define VA_SCROLL_X 0x140800C6u             /* g_mapScrollX */
#define VA_GRAF 0x14209960u                 /* g_graf (far pointer): +2 hdc */
#define VA_CURRENT_GR_PORT 0x142017CCu      /* g_currentGrPort (far pointer) */
#define VA_LAST_NON_MAIN 0x142017AEu        /* g_lastNonMainGrPort (far pointer) */
#define VA_MAP_PORT_HDC 0x12D8455Au         /* g_mapOffscreenPort 12D8:4542 graf.hdc (+0x18) */
#define VA_EGA_TO_SYS 0x12D845BEu           /* g_egaToSystemColor[16] */
#define VA_MONO 0x12D828FCu                 /* g_monochromeMode */
#define VA_MAP_SPRITES 0x14209350u          /* g_mapSprites[320] */
#define VA_IMPROVEMENT_ICONS 0x142098F4u    /* g_improvementIcons[42] */
#define VA_GOD_PALETTE 0x14209966u          /* g_hGodPalette */
#define OF_PORT_HDC 0x18u                   /* GrPort: graf.hdc (GR_PortOpen 10D0:0160) */
#define OF_GRAF_HDC 0x02u                   /* graf: hdc */

#define F_MAX 32
#define PAIR_MAX 8
#define TEXT_MAX 256
#define TRUNC_MAX 8
#define TB_MAX 8
#define TB_TEXT 1024
#define PEND_MAX 4

enum { K_NONE = 0, K_STATUS = 1, K_MAP = 2, K_DIALOG = 3, K_SCALED = 4, K_DEVICE = 5 };
enum Form {
    F_FILL = 1, F_FRAME, F_FRAME2, F_LINE, F_TEXT_DEV, F_TEXT, F_TEXT_SH, F_CTEXT, F_CTEXT_SH, F_SHAPE,
    F_SPRITE, F_ICON, F_TEXTRECT, F_TEXTBOX, F_FLUSH
};

typedef struct Prim {
    uint16_t id;
    uint8_t form;
    uint8_t mlpp;                           /* calls MapLogicalPointToPort first (the kind check) */
    uint8_t shadow;                         /* text: 0 none, 1 colour 0, 2 the shadow colour argument */
} Prim;

static const Prim g_prim[] = {
    {OBS_P_FillRectLogical, F_FILL, 1u, 0u},
    {OBS_P_FrameRectLogical, F_FRAME, 1u, 0u},
    {OBS_P_FrameRectDoubleDevice, F_FRAME2, 1u, 0u},
    {OBS_P_DrawScreenLine, F_LINE, 0u, 0u},
    {OBS_P_DrawTextAtPortXY, F_TEXT_DEV, 0u, 0u},
    {OBS_P_DrawScreenText, F_TEXT, 1u, 0u},
    {OBS_P_DrawShadowedScreenText, F_TEXT_SH, 0u, 1u},
    {OBS_P_DrawScreenTextWithShadow, F_TEXT_SH, 1u, 2u},
    {OBS_P_DrawCenteredScreenText, F_CTEXT, 0u, 0u},
    {OBS_P_DrawCenteredShadowedScreenText, F_CTEXT_SH, 0u, 1u},
    {OBS_P_DrawCenteredScreenTextWithShadow, F_CTEXT_SH, 0u, 2u},
    {OBS_P_DrawShapeAndFlush, F_SHAPE, 1u, 0u},
    {OBS_P_DrawMapSprite, F_SPRITE, 0u, 0u},
    {OBS_P_DrawImprovementIconLogical, F_ICON, 0u, 0u},
    {OBS_P_DrawTextInRect, F_TEXTRECT, 0u, 0u},
    {OBS_P_TextBoxDraw, F_TEXTBOX, 0u, 0u},
    {OBS_P_FlushSquareToWindow, F_FLUSH, 1u, 0u},
};
#define NPRIM ((int)(sizeof g_prim / sizeof g_prim[0]))

typedef struct Frame {
    uint16_t id;
    uint32_t ra;
    const Prim *pr;
    uint8_t kind;                           /* K_* */
    uint8_t city;                           /* kind 3 in city mode */
    uint8_t target;                         /* the bracket's target is named */
    uint8_t left;                           /* its leave ran */
    uint8_t tkind;
    uint16_t tkey;
    int16_t a[6];                           /* the form's words (pdos_replay.c's header) */
    int16_t px, py;                         /* the device point of the kind */
    int16_t sx, sy;                         /* g_mapScrollX/Y at the entry */
    uint16_t shape;                         /* the shape handle */
    uint32_t text_vptr;
    char text[TEXT_MAX];
    int16_t trunc;                          /* TruncateStringToLogicalWidth's width for this text, -1 none */
    PresentRect rect;                       /* DrawTextInRect's device rectangle */
    int font;                               /* the DOS font at the entry, 0 not drawn */
    uint8_t mono;                           /* g_monochromeMode at the entry */
    int16_t pv[PAIR_MAX], ps[PAIR_MAX];     /* (v, ScaleLogical(v)) pairs */
    uint8_t paxis[PAIR_MAX];                /* 0 ScaleLogicalX, 1 ScaleLogicalY */
    uint8_t npair;
    uint8_t mlpp;                           /* 1: its MapLogicalPointToPort call is open, 2: compared */
    uint32_t mlpp_ra;
    uint32_t mlpp_px, mlpp_py;              /* the far pointers that call received */
} Frame;

typedef struct Trunc {
    uint32_t vptr;
    int16_t w;
    uint32_t age;
    char text[TEXT_MAX];
} Trunc;

typedef struct TBox {
    uint16_t h;
    uint32_t age;
    PresentRect r;                          /* TextBoxSetup's device rectangle at its entry */
    char text[TB_TEXT];
} TBox;

typedef struct Pend {
    uint32_t ra;
    uint16_t h;                             /* TextBoxDrawAndClose's handle */
    PresentRect r;
    char text[TB_TEXT];
} Pend;

static Frame g_f[F_MAX];
static int g_nf;
static Trunc g_trunc[TRUNC_MAX];
static TBox g_tb[TB_MAX];
static Pend g_setup[PEND_MAX];
static int g_nsetup;
static Pend g_close[PEND_MAX];
static int g_nclose;
static uint32_t g_age;
static PdosReplayDiag g_d;
static PdosReplayQ g_q;
static char g_line[1024];
static PdosReplayPlaceFn g_place;          /* extension D7b: a renderer's placement (pdos_replay.h) */
static uint8_t g_p98_shadow;               /* OPT-GFX-PC98-05: pdos_replay_set_p98_shadow */
static void *g_place_ctx;

/* ---- the queries ---------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

static uint32_t def_strn(uint32_t vptr, char *dst, uint32_t max)
{
    return w16q_strn((vptr_t)vptr, dst, max);
}

static uint16_t def_ret_ax(void)
{
    return w16q_ret_ax();
}

static int def_dc_target(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    W16qDc dc;
    if (hdc == 0u || !w16q_dc(hdc, &dc)) {
        return 0;
    }
    if (dc.bitmap != 0u) {
        *kind = PDOS_SK_BITMAP;
        *key = dc.bitmap;
        return 1;
    }
    if (dc.hwnd != 0u) {
        *kind = PDOS_SK_WINDOW;
        *key = dc.hwnd;
        return 1;
    }
    return 0;
}

static int def_logical_font(uint32_t ra)
{
    return pdos_fontmap_logical(ra, NULL);
}

static int def_win_rgb(uint16_t index, uint8_t rgb[3])
{
    int ok = 1;
    uint16_t h = w16q_rd16((vptr_t)VA_GOD_PALETTE, &ok);
    W16qPal pal;
    if (!ok || h == 0u || !w16q_palette(h, &pal) || pal.entries == NULL || index >= pal.n) {
        return 0;
    }
    rgb[0] = pal.entries[4u * index];
    rgb[1] = pal.entries[4u * index + 1u];
    rgb[2] = pal.entries[4u * index + 2u];
    return 1;
}
#else
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static uint32_t def_strn(uint32_t vptr, char *dst, uint32_t max)
{
    (void)vptr;
    if (max > 0u) {
        dst[0] = '\0';
    }
    return 0u;
}

static uint16_t def_ret_ax(void)
{
    return 0u;
}

static int def_dc_target(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    (void)hdc;
    (void)kind;
    (void)key;
    return 0;
}

static int def_logical_font(uint32_t ra)
{
    (void)ra;
    return 0;
}

static int def_win_rgb(uint16_t index, uint8_t rgb[3])
{
    (void)index;
    (void)rgb;
    return 0;
}
#endif

static int def_graf_font(uint32_t graf)
{
    return pdos_fontmap_current_on(graf, NULL, NULL);
}

static int def_scripted(void)
{
    int i;
    for (i = 0; i < pdos_scene_depth(); i++) {
        const PdosSceneRow *r = pdos_scene_at(i);
        if (r != NULL && r->renderer == PDOS_RD_SCRIPT) {
            return 1;
        }
    }
    return 0;
}

static void set_defaults(PdosReplayQ *q)
{
    q->read = def_read;
    q->strn = def_strn;
    q->ret_ax = def_ret_ax;
    q->dc_target = def_dc_target;
    q->logical_font = def_logical_font;
    q->graf_font = def_graf_font;
    q->win_rgb = def_win_rgb;
    q->top = pdos_scene_top_non_r;
    q->ready = pdos_scene_is_ready;
    q->scripted = def_scripted;
}

void pdos_replay_set_query(const PdosReplayQ *q)
{
    set_defaults(&g_q);
    if (q != NULL) {
        if (q->read != NULL) {
            g_q.read = q->read;
        }
        if (q->strn != NULL) {
            g_q.strn = q->strn;
        }
        if (q->ret_ax != NULL) {
            g_q.ret_ax = q->ret_ax;
        }
        if (q->dc_target != NULL) {
            g_q.dc_target = q->dc_target;
        }
        if (q->logical_font != NULL) {
            g_q.logical_font = q->logical_font;
        }
        if (q->graf_font != NULL) {
            g_q.graf_font = q->graf_font;
        }
        if (q->win_rgb != NULL) {
            g_q.win_rgb = q->win_rgb;
        }
        if (q->top != NULL) {
            g_q.top = q->top;
        }
        if (q->ready != NULL) {
            g_q.ready = q->ready;
        }
        if (q->scripted != NULL) {
            g_q.scripted = q->scripted;
        }
    }
}

static void ensure_q(void)
{
    if (g_q.read == NULL) {
        set_defaults(&g_q);
    }
}

/* the word at a far pointer plus an offset (the offset wraps within the selector, fp_add) */
static uint16_t rd16_at(uint32_t vptr, uint32_t off)
{
    uint8_t b[2] = {0u, 0u};
    uint32_t p = (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
    if (g_q.read(p, b, 2u) < 2u) {
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

static uint32_t rd32_at(uint32_t vptr, uint32_t off)
{
    return (uint32_t)rd16_at(vptr, off) | ((uint32_t)rd16_at(vptr, off + 2u) << 16);
}

static int16_t arg16(const ObsProbe *p, unsigned i)
{
    return (int16_t)rd16_at(p->arg_base, 2u * i);
}

static uint32_t arg32(const ObsProbe *p, unsigned i)
{
    return rd32_at(p->arg_base, 2u * i);
}

static void read_rect(uint32_t rp, PresentRect *r)
{
    r->l = (int16_t)rd16_at(rp, 0u);
    r->t = (int16_t)rd16_at(rp, 2u);
    r->r = (int16_t)rd16_at(rp, 4u);
    r->b = (int16_t)rd16_at(rp, 6u);
}

static void read_text(uint32_t vptr, char *dst, uint32_t max)
{
    uint32_t n;
    dst[0] = '\0';
    if (vptr == 0u) {
        return;
    }
    n = g_q.strn(vptr, dst, max);
    dst[n < max ? n : max - 1u] = '\0';
}

/* ---- coordinates (8.3) ---------------------------------------------------------------------------- */
static int32_t floordiv(int32_t a, int32_t b)
{
    int32_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        q--;
    }
    return q;
}

static int16_t wrap16(int32_t v)
{
    uint16_t u = (uint16_t)((uint32_t)v & 0xFFFFu);
    return u >= 0x8000u ? (int16_t)((int32_t)u - 65536) : (int16_t)u;
}

int16_t pdos_scale_logical(int16_t v)
{
    return wrap16((int32_t)v * 160 / 100);              /* idiv truncates; the core keeps AX (RV2-15) */
}

int32_t pdos_logical_of_device(int32_t d)
{
    return floordiv(10 * d + 9, 16);                    /* L(d), Choice B9 */
}

int pdos_replay_kind(int16_t x, int16_t y, uint32_t dialog, int16_t city, int16_t scroll_x, int16_t scroll_y,
                     int16_t *px, int16_t *py, int *city_out)
{
    *city_out = 0;
    if (dialog != 0u) {                                 /* 1220:0F39 */
        if (city != 0) {                                /* 1220:0F57: the map transform */
            *py = wrap16(((int32_t)y - 8) * 2 - scroll_y);
            *px = wrap16(((int32_t)x - 200) * 2 - scroll_x);
            *city_out = 1;
        } else {                                        /* 1220:0F89 */
            *py = pdos_scale_logical(y);
            *px = pdos_scale_logical(x);
        }
        return K_DIALOG;
    }
    if (x >= 0 && x < 200) {                            /* 1220:0FDE */
        *px = x;
        *py = y;
        return K_STATUS;
    }
    if (y >= 8 && x >= 200) {                           /* 1220:100B */
        *py = wrap16(((int32_t)y - 8) * 2 - scroll_y);
        *px = wrap16(((int32_t)x - 200) * 2 - scroll_x);
        return K_MAP;
    }
    *px = x;
    *py = y;
    return K_NONE;
}

/* the device point of a logical point for the frame's kind */
static void dev_of(const Frame *f, int16_t lx, int16_t ly, int32_t *dx, int32_t *dy)
{
    if (f->kind == K_MAP || (f->kind == K_DIALOG && f->city)) {
        *dx = wrap16(((int32_t)lx - 200) * 2 - f->sx);
        *dy = wrap16(((int32_t)ly - 8) * 2 - f->sy);
    } else if (f->kind == K_DIALOG || f->kind == K_SCALED) {
        *dx = pdos_scale_logical(lx);
        *dy = pdos_scale_logical(ly);
    } else {
        *dx = lx;
        *dy = ly;
    }
}

/* ---- frames ----------------------------------------------------------------------------------------- */
static const Prim *prim_of(uint16_t id)
{
    int i;
    for (i = 0; i < NPRIM; i++) {
        if (g_prim[i].id == id) {
            return &g_prim[i];
        }
    }
    return NULL;
}

static Frame *frame_find(uint16_t id, uint32_t ra)
{
    int i;
    for (i = g_nf - 1; i >= 0; i--) {
        if (g_f[i].id == id && g_f[i].ra == ra) {
            return &g_f[i];
        }
    }
    return NULL;
}

/* an exact preimage of a device value in the frame's pairs or its caller's (8.3) */
static int preimage(const Frame *f, int32_t d, int axis, int32_t *v)
{
    int fi = (int)(f - g_f);
    int k;
    for (k = fi; k >= 0 && k >= fi - 1; k--) {
        int i;
        for (i = (int)g_f[k].npair - 1; i >= 0; i--) {
            if (g_f[k].paxis[i] == (uint8_t)axis && g_f[k].ps[i] == d) {
                *v = g_f[k].pv[i];
                return 1;
            }
        }
    }
    return 0;
}

/* ---- the place a frame draws on: its shadow's port, mapped by its resolution ------------------------ */
typedef struct Place {
    uint8_t res;
    PdosPort port;
    const PdosDac *dac;                     /* the DAC the shadow is shown with (8.4's nearest) */
} Place;

static void place_init(Place *pl, PdosShadow *s, const Frame *f, int32_t dx, int32_t dy)
{
    pl->res = pdos_shadow_res(s);
    pl->port = pdos_shadow_port(s);
    pl->port.font = (uint16_t)(f->font > 0 ? f->font : 1);
    pl->dac = pl->res == PDOS_RES_LOGICAL ? &pdos_mn()->dac : &pdos_ma()->dac;
    if (pl->res == PDOS_RES_MAP) {
        /* k 2: the origin carries the point's parity, so the 2 x 2 blocks start at the device point */
        const PdosSurf *sf = pdos_shadow_surf(s);
        int32_t ox = dx - 2 * floordiv(dx, 2);
        int32_t oy = dy - 2 * floordiv(dy, 2);
        pl->port.ox = (int16_t)ox;
        pl->port.oy = (int16_t)oy;
        pl->port.maxx = (int16_t)((sf->w - ox) / 2 - 1);
        pl->port.maxy = (int16_t)((sf->h - oy) / 2 - 1);
    }
}

/* a device value of the target surface -> a DOS coordinate of the place */
static int16_t dos_of_dev(const Place *pl, const Frame *f, int32_t d, int axis)
{
    if (pl->res == PDOS_RES_LOGICAL) {
        int32_t v;
        if (preimage(f, d, axis, &v)) {
            g_d.preimages++;
            return (int16_t)v;
        }
        return (int16_t)pdos_logical_of_device(d);
    }
    if (pl->res == PDOS_RES_MAP) {
        return (int16_t)floordiv(d - (axis != 0 ? pl->port.oy : pl->port.ox), 2);
    }
    return (int16_t)floordiv(d, 2);                     /* HALF: floor(d / 2) */
}

/* the DOS rectangle of a device rectangle [l, r) x [t, b) */
static PresentRect dos_rect_of_dev(const Place *pl, const Frame *f, int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect o;
    if (pl->res == PDOS_RES_LOGICAL) {
        o.l = dos_of_dev(pl, f, l, 0);
        o.t = dos_of_dev(pl, f, t, 1);
        o.r = r > l ? (int32_t)dos_of_dev(pl, f, r - 1, 0) + 1 : o.l;   /* [L(l), L(r - 1) + 1) */
        o.b = b > t ? (int32_t)dos_of_dev(pl, f, b - 1, 1) + 1 : o.t;
        return o;
    }
    o.l = dos_of_dev(pl, f, l, 0);
    o.t = dos_of_dev(pl, f, t, 1);
    o.r = (int32_t)dos_of_dev(pl, f, r + 1, 0);          /* ceil */
    o.b = (int32_t)dos_of_dev(pl, f, b + 1, 1);
    return o;
}

/* a logical point of the frame -> the place's DOS point: kind 3 (and the scaled icon) on a logical shadow are
 * DOS coordinates themselves (8.3); the others go through the device point of the kind */
static void dos_point(const Place *pl, const Frame *f, int16_t lx, int16_t ly, int16_t *x, int16_t *y)
{
    int32_t dx, dy;
    if (pl->res == PDOS_RES_LOGICAL && (f->kind == K_DIALOG || f->kind == K_SCALED)) {
        *x = lx;
        *y = ly;
        return;
    }
    dev_of(f, lx, ly, &dx, &dy);
    *x = dos_of_dev(pl, f, dx, 0);
    *y = dos_of_dev(pl, f, dy, 1);
}

/* the DOS rectangle of a logical rectangle drawn by FillRectLogical / FrameRectLogical (11E8:059A, 1220:10DA: the
 * map's size doubled, the others ScaleLogical) */
static PresentRect dos_rect_logical(const Place *pl, const Frame *f, int16_t x, int16_t y, int16_t w, int16_t h)
{
    PresentRect o;
    int32_t dx, dy, dr, db;
    if (pl->res == PDOS_RES_LOGICAL && (f->kind == K_DIALOG || f->kind == K_SCALED)) {
        o.l = x;
        o.t = y;
        o.r = (int32_t)x + w;
        o.b = (int32_t)y + h;
        return o;
    }
    dev_of(f, x, y, &dx, &dy);
    if (f->kind == K_MAP) {
        dr = dx + 2 * (int32_t)w;
        db = dy + 2 * (int32_t)h;
    } else {
        dr = dx + pdos_scale_logical(w);
        db = dy + pdos_scale_logical(h);
    }
    return dos_rect_of_dev(pl, f, dx, dy, dr, db);
}

/* ---- colours (8.4) ---------------------------------------------------------------------------------- */
static uint8_t nearest_rgb(const uint8_t rgb[3], const PdosDac *dac)
{
    int i;
    int best = 0;
    int32_t bd = -1;
    /* ---- extension D6cF (R2): on the A machine's DAC the play slots 60h..7Fh cycle at every CyclePaletteColors
     * (R:1DC4:05DD, pdos_play_cycle); a replayed colour taken there would cycle with them, so the search skips them
     * there (the N machine's DAC has no play slots) ---- */
    int play = dac == &pdos_ma()->dac;
    /* ---- end of extension D6cF ---- */
    for (i = 0; i < 256; i++) {
        int32_t r;
        int32_t g;
        int32_t b;
        int32_t dd;
        if (play && i >= 0x60 && i <= 0x7F) {
            continue;                                    /* extension D6cF (R2) */
        }
        r = (int32_t)pdos_v8[dac->v[i][0] & 63u] - rgb[0];
        g = (int32_t)pdos_v8[dac->v[i][1] & 63u] - rgb[1];
        b = (int32_t)pdos_v8[dac->v[i][2] & 63u] - rgb[2];
        dd = r * r + g * g + b * b;
        if (bd < 0 || dd < bd) {                         /* the lowest index on ties */
            bd = dd;
            best = i;
        }
    }
    pdos_diag_note(PDOS_DIAG_COLOUR_NEAREST);
    return (uint8_t)best;
}

/* a Windows game index: the system index of an EGA colour (12D8:45BE), the scene row's table, the nearest */
static uint8_t colour_win(uint16_t idx, const PdosDac *dac)
{
    uint8_t e2s[16];
    uint8_t rgb[3] = {0u, 0u, 0u};
    const PdosSceneRow *top = g_q.top();
    int c;
    if (g_q.read(VA_EGA_TO_SYS, e2s, 16u) == 16u) {
        for (c = 0; c < 16; c++) {
            if (e2s[c] == idx) {
                return (uint8_t)c;
            }
        }
    }
    if (top != NULL && top->colours != NULL) {
        const struct PdosColourMap *m = top->colours;
        uint16_t i;
        for (i = 0u; i < m->n; i++) {
            if (m->pair[i][0] == idx) {
                return m->pair[i][1];
            }
        }
    }
    (void)g_q.win_rgb(idx, rgb);                         /* unreadable: black's nearest */
    return nearest_rgb(rgb, dac);
}

/* a COLORREF of the DC (a recorded TEXTOUT's colour): PALETTEINDEX (01h in the top byte) or RGB */
static uint8_t colour_ref(uint32_t cref, const PdosDac *dac)
{
    uint8_t rgb[3];
    if ((cref >> 24) == 1u) {
        return colour_win((uint16_t)(cref & 0xFFFFu), dac);
    }
    rgb[0] = (uint8_t)(cref & 0xFFu);
    rgb[1] = (uint8_t)((cref >> 8) & 0xFFu);
    rgb[2] = (uint8_t)((cref >> 16) & 0xFFu);
    return nearest_rgb(rgb, dac);
}

/* ---- the drawing at the exit (8.2) ------------------------------------------------------------------ */
static size_t dos_text(const Frame *f, PdosPort *port, uint8_t *out, size_t cap)
{
    size_t n = pdos_fold((const uint8_t *)f->text, strlen(f->text), out, cap);
    if (f->trunc >= 0) {
        pdos_truncate(port, out, f->trunc);             /* 10.3: the DOS truncation of the original */
        g_d.truncations++;
        n = strlen((const char *)out);
    }
    return n;
}

static void fill_clipped(PdosPort *p, PresentRect r, uint16_t c)
{
    if (r.l < 0) {
        r.l = 0;
    }
    if (r.t < 0) {
        r.t = 0;
    }
    if (r.r <= r.l || r.b <= r.t) {
        return;
    }
    pdos_fill_rect(p, (int16_t)r.l, (int16_t)r.t, (int16_t)(r.r - r.l), (int16_t)(r.b - r.t), c);
}

static void outline_rect(PdosPort *p, PresentRect r, uint16_t c)
{
    if (r.r <= r.l || r.b <= r.t) {
        return;
    }
    pdos_outline(p, (int16_t)r.l, (int16_t)r.t, (int16_t)(r.r - r.l - 1), (int16_t)(r.b - r.t - 1), c);
}

/* TextBoxDraw: the text wrapped by R:1F4D:0000/0088 in the box, the justification from the argument (1 centre,
 * 3 right, otherwise left: 1068:2659) */
static void draw_text_box(Place *pl, const Frame *f, const TBox *tb, int justify, uint16_t colour)
{
    static uint8_t buf[TB_TEXT + 64];
    PresentRect r = dos_rect_of_dev(pl, f, tb->r.l, tb->r.t, tb->r.r, tb->r.b);
    int16_t cols = (int16_t)((r.r - r.l) / 8);
    if (cols < 1) {
        cols = 1;
    }
    (void)pdos_fold((const uint8_t *)tb->text, strlen(tb->text), buf, sizeof buf - 2u);
    if (justify != 1 && justify != 3) {
        (void)pdos_wrap_draw(&pl->port, buf, cols, (int16_t)r.l, (int16_t)r.t, colour);
        return;
    }
    pdos_wrap_prepare(buf, sizeof buf, cols);
    {
        uint8_t *s = buf;
        int16_t y = (int16_t)r.t;
        int16_t lh = pdos_line_height(pl->port.font);
        while (*s != 0u) {
            uint8_t *e = s;
            uint8_t keep;
            int16_t w;
            int16_t x;
            while (*e != 0u && *e != 0x0Au) {
                e++;
            }
            keep = *e;
            *e = 0u;
            w = pdos_text_width(&pl->port, s);
            x = (int16_t)(justify == 1 ? r.l + (r.r - r.l - w) / 2 : r.r - w);
            (void)pdos_text_t(&pl->port, s, x, y, colour);
            *e = keep;
            y = (int16_t)(y + lh);
            s = keep != 0u ? e + 1 : e;
        }
    }
}

static const TBox *tb_find(uint16_t h)
{
    int i;
    for (i = 0; i < TB_MAX; i++) {
        if (g_tb[i].age != 0u && g_tb[i].h == h) {
            return &g_tb[i];
        }
    }
    return NULL;
}

/* OPT-GFX-PC98-05: the PC-98's 1321:00AA at DOS point (x, y) of a port of k 2: the text in 1 ([9CF2]) at PC-98 pixel
 * (2x + 1, 2y), then in 0 ([BBF0]) at (x, y); no shadow in monochrome mode */
static void text98(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, int mono)
{
    if (!mono) {
        int16_t qx;
        int16_t qy;
        PdosPort q = pdos_p98_at(p, 2 * (int32_t)x + 1, 2 * (int32_t)y, &qx, &qy);
        (void)pdos_text_t(&q, s, qx, qy, 1u);
    }
    (void)pdos_text_t(p, s, x, y, 0u);
}

/* OPT-GFX-PC98-06: the PC-98's DrawLine 1321:0008 and DrawRect 2243:09B8 for a DOS line or frame on a port of k 2
 * while a report shows (DOS's places doubled, as OVL13 1000:05EF and 061F draw the power graph's frame and grid): one
 * PC-98 pixel wide through the top-left pixels of DOS's points.  0 when a point lies outside the port (the DOS form
 * then, clipped) */
static int line98(PdosPort *p, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t c)
{
    if (x1 < 0 || y1 < 0 || x2 < 0 || y2 < 0 || x1 > p->maxx || x2 > p->maxx || y1 > p->maxy || y2 > p->maxy) {
        return 0;
    }
    pdos_p98_line(p, 2 * (int32_t)x1, 2 * (int32_t)y1, 2 * (int32_t)x2, 2 * (int32_t)y2, (uint8_t)c);
    return 1;
}

static int frame98(PdosPort *p, PresentRect r, uint16_t c)
{
    if (r.r <= r.l || r.b <= r.t || r.l < 0 || r.t < 0 || r.r - 1 > p->maxx || r.b - 1 > p->maxy) {
        return 0;
    }
    pdos_p98_frame(p, 2 * r.l, 2 * r.t, 2 * (r.r - r.l - 1), 2 * (r.b - r.t - 1), (uint8_t)c);
    return 1;
}

static void draw(Frame *f, PdosShadow *dst, const PdosBracket *b)
{
    static uint8_t s[TEXT_MAX + 64];
    Place pl;
    int32_t dx = 0;
    int32_t dy = 0;
    int16_t x;
    int16_t y;
    uint16_t c;
    if (g_place != NULL) {                               /* extension D7b: the renderer's DOS position */
        PdosReplaySite site;
        site.id = f->id;
        site.ra = f->ra;
        memcpy(site.a, f->a, sizeof site.a);
        site.text = f->text;
        site.font = f->font;
        site.kind = f->kind;
        if (!g_place(&site, dst, g_place_ctx)) {
            return;
        }
        memcpy(f->a, site.a, sizeof f->a);
    }
    /* the place's origin parity follows the primitive's first device point */
    switch (f->pr->form) {
    case F_TEXT_DEV:
        dx = f->a[0];
        dy = f->a[1];
        break;
    case F_FRAME2:
        dx = f->a[0];
        dy = f->a[1];
        break;
    case F_TEXTRECT:
        dx = f->rect.l;
        dy = f->rect.t;
        break;
    case F_TEXTBOX: {
        const TBox *tb = tb_find((uint16_t)f->a[0]);
        if (tb != NULL) {
            dx = tb->r.l;
            dy = tb->r.t;
        }
        break;
    }
    default:
        dev_of(f, f->a[0], f->a[1], &dx, &dy);
        break;
    }
    place_init(&pl, dst, f, dx, dy);
    switch (f->pr->form) {
    case F_FILL:
        fill_clipped(&pl.port, dos_rect_logical(&pl, f, f->a[0], f->a[1], f->a[2], f->a[3]),
                     (uint16_t)(f->a[4] & 0xFF));
        break;
    case F_FRAME: {
        PresentRect r = dos_rect_logical(&pl, f, f->a[0], f->a[1], f->a[2], f->a[3]);
        c = (uint16_t)(f->a[4] & 0xFF);
        if (!(g_p98_shadow && pl.port.k == 2u && frame98(&pl.port, r, c))) {
            outline_rect(&pl.port, r, c);
        }
        break;
    }
    case F_FRAME2: {                                     /* 1220:11AF and 1220:11D1: the rectangle and its inset */
        PresentRect r = dos_rect_of_dev(&pl, f, f->a[0], f->a[1], (int32_t)f->a[0] + f->a[2],
                                        (int32_t)f->a[1] + f->a[3]);
        c = (uint16_t)(f->a[4] & 0xFF);
        outline_rect(&pl.port, r, c);
        r.l++;
        r.t++;
        r.r--;
        r.b--;
        outline_rect(&pl.port, r, c);
        break;
    }
    case F_LINE: {
        int16_t x2;
        int16_t y2;
        dos_point(&pl, f, f->a[0], f->a[1], &x, &y);
        dos_point(&pl, f, f->a[2], f->a[3], &x2, &y2);
        c = (uint16_t)(f->a[4] & 0xFF);
        if (!(g_p98_shadow && pl.port.k == 2u && line98(&pl.port, x, y, x2, y2, c))) {
            pdos_line(&pl.port, x, y, x2, y2, c);
        }
        break;
    }
    case F_TEXT_DEV:
        (void)dos_text(f, &pl.port, s, sizeof s);
        x = dos_of_dev(&pl, f, f->a[0], 0);
        y = dos_of_dev(&pl, f, f->a[1], 1);
        (void)pdos_text_t(&pl.port, s, x, y, (uint16_t)(f->a[2] & 0xFF));
        break;
    case F_TEXT:                                         /* R:0182:002A, transparent (ext-D6b-record.md) */
        (void)dos_text(f, &pl.port, s, sizeof s);
        dos_point(&pl, f, f->a[0], f->a[1], &x, &y);
        (void)pdos_text_t(&pl.port, s, x, y, (uint16_t)(f->a[2] & 0xFF));
        break;
    case F_TEXT_SH:                                      /* R:0182:0086: the shadow below, then the text */
        (void)dos_text(f, &pl.port, s, sizeof s);
        dos_point(&pl, f, f->a[0], f->a[1], &x, &y);
        if (g_p98_shadow && pl.port.k == 2u) {
            text98(&pl.port, s, x, y, f->mono);
            break;
        }
        if (!f->mono) {
            (void)pdos_text_t(&pl.port, s, x, (int16_t)(y + 1), (uint16_t)(f->pr->shadow == 2u ? f->a[3] & 0xFF : 0));
        }
        (void)pdos_text_t(&pl.port, s, x, y, (uint16_t)(f->a[2] & 0xFF));
        break;
    case F_CTEXT:                                        /* R:0182:00B3 */
        (void)dos_text(f, &pl.port, s, sizeof s);
        dos_point(&pl, f, f->a[0], f->a[1], &x, &y);
        pdos_text_centred(&pl.port, s, x, y, (uint16_t)(f->a[2] & 0xFF));
        break;
    case F_CTEXT_SH: {                                   /* R:0182:00B3's centring, R:0182:0086's shadow */
        int16_t w;
        (void)dos_text(f, &pl.port, s, sizeof s);
        dos_point(&pl, f, f->a[0], f->a[1], &x, &y);
        w = pdos_text_width(&pl.port, s);
        x = (int16_t)(x - (w >= 0 ? w / 2 : floordiv(w, 2)));
        if (g_p98_shadow && pl.port.k == 2u) {
            text98(&pl.port, s, x, y, f->mono);
            break;
        }
        if (!f->mono) {
            (void)pdos_text_t(&pl.port, s, x, (int16_t)(y + 1), (uint16_t)(f->pr->shadow == 2u ? f->a[3] & 0xFF : 0));
        }
        (void)pdos_text_t(&pl.port, s, x, y, (uint16_t)(f->a[2] & 0xFF));
        break;
    }
    case F_SHAPE:
    case F_SPRITE:
    case F_ICON:                                         /* 8.5: the provenance shape with G#6 at (x, y) */
        dos_point(&pl, f, f->a[0], f->a[1], &x, &y);
        (void)pdos_prov_draw(&pl.port, x, y, f->shape);
        break;
    case F_TEXTRECT: {                                   /* 1098:0F67 vertical centring, flags & 0xF alignment */
        PresentRect r = dos_rect_of_dev(&pl, f, f->rect.l, f->rect.t, f->rect.r, f->rect.b);
        int16_t w;
        int16_t lh = pdos_line_height(pl.port.font);
        int flags = (uint16_t)f->a[0];
        (void)dos_text(f, &pl.port, s, sizeof s);
        w = pdos_text_width(&pl.port, s);
        switch (flags & 0xF) {
        case 1:
            x = (int16_t)(r.l + (r.r - r.l - w) / 2);
            break;
        case 2:
            x = (int16_t)r.l;
            break;
        case 3:
            x = (int16_t)(r.r - w);
            break;
        default:
            return;                                      /* 1098:0FD6: nothing */
        }
        y = (int16_t)(r.t + (r.b - r.t - lh) / 2);
        if ((flags & 0x30) != 0 && !f->mono) {           /* a DOS one-pixel shadow below */
            uint16_t sc = (flags & 0x20) != 0 ? 0u : colour_win((uint16_t)((f->a[1] + 1) & 0xFF), pl.dac);
            (void)pdos_text_t(&pl.port, s, x, (int16_t)(y + 1), sc);
        }
        (void)pdos_text_t(&pl.port, s, x, y, colour_win((uint16_t)(f->a[1] & 0xFF), pl.dac));   /* SetForeColor's byte */
        break;
    }
    case F_TEXTBOX: {
        const TBox *tb = tb_find((uint16_t)f->a[0]);
        if (tb == NULL) {
            return;
        }
        c = b->text_rgb_set ? colour_ref(b->text_rgb, pl.dac) : 15u;
        draw_text_box(&pl, f, tb, f->a[1], c);
        g_d.text_boxes++;
        break;
    }
    default:
        return;
    }
    g_d.draws++;
}

/* ---- the macros ------------------------------------------------------------------------------------- */
static int t_prim(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    const Frame *f = g_nf > 0 ? &g_f[g_nf - 1] : NULL;
    (void)ctx;
    if (f == NULL || f->id != p->id || f->ra != p->ra || !f->target) {
        return 0;                                        /* not drawn by the replay: no bracket */
    }
    *kind = f->tkind;
    *key = f->tkey;
    return 1;
}

static void l_prim(const ObsProbe *p, PdosShadow *dst, int rule_set, const PdosBracket *b, void *ctx)
{
    Frame *f = frame_find(p->id, p->ra);
    (void)ctx;
    if (f == NULL || dst == NULL || rule_set != PDOS_RS_DOS) {
        return;
    }
    f->left = 1u;
    if (b->nevents == 0u) {
        g_d.nothing++;                                   /* 8.1: the core drew nothing */
        return;
    }
    draw(f, dst, b);
}

#define RMF ((uint8_t)((unsigned)PDOS_MAC_DROP | (unsigned)PDOS_MAC_LEAVE_DRAWS))
#define RRS ((uint8_t)PDOS_RSBIT(PDOS_RS_DOS))

static const PdosMacro g_macros[] = {
    {OBS_P_FillRectLogical, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_FrameRectLogical, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_FrameRectDoubleDevice, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawScreenLine, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawTextAtPortXY, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawScreenText, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawShadowedScreenText, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawScreenTextWithShadow, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawCenteredScreenText, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawCenteredShadowedScreenText, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawCenteredScreenTextWithShadow, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawShapeAndFlush, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawMapSprite, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawImprovementIconLogical, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_DrawTextInRect, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
    {OBS_P_TextBoxDraw, 0u, RMF, RRS, t_prim, NULL, l_prim, NULL},
};

/* ---- the entry reads ---------------------------------------------------------------------------------- */
static uint16_t port_dc(uint32_t port)
{
    return port != 0u ? rd16_at(port, OF_PORT_HDC) : 0u;
}

/* the DC the primitive draws with: the map port after MapLogicalPointToPort's SetGrPort (1220:1054); the shapes
 * into g_currentGrPort (DrawTile 11E8:06B3, 1030:84E1; kind 3 sets it to g_lastNonMainGrPort, 1220:0FAD); the
 * others into g_graf's DC */
static uint16_t target_dc(const Frame *f)
{
    int form = f->pr->form;
    uint32_t g;
    if (f->kind == K_MAP) {
        return rd16_at(VA_MAP_PORT_HDC, 0u);
    }
    if (form == F_SHAPE || form == F_SPRITE) {
        return port_dc(rd32_at(f->kind == K_DIALOG ? VA_LAST_NON_MAIN : VA_CURRENT_GR_PORT, 0u));
    }
    if (form == F_ICON) {
        return port_dc(rd32_at(VA_CURRENT_GR_PORT, 0u));
    }
    g = rd32_at(VA_GRAF, 0u);
    return g != 0u ? rd16_at(g, OF_GRAF_HDC) : 0u;
}

static int text_form(int form)
{
    return form == F_TEXT || form == F_TEXT_SH || form == F_CTEXT || form == F_CTEXT_SH;
}

/* the target of the bracket (pdos_replay.h "Which scenes replay") */
static void decide(Frame *f, const ObsProbe *p)
{
    const PdosSceneRow *top = g_q.top();
    int n_ready = top != NULL && top->cls == PDOS_N && top->renderer == PDOS_RD_REPLAY && g_q.ready(top->row);
    int logical_kind = f->kind == K_DIALOG || f->kind == K_SCALED || f->kind == K_DEVICE;
    uint8_t sk = 0u;
    uint16_t skey = 0u;
    uint16_t hdc;
    PdosShadow *s;
    uint8_t res;
    if (f->pr->form == F_FLUSH) {
        return;                                          /* copy only (8.2) */
    }
    if ((top != NULL && top->renderer == PDOS_RD_SCRIPT) || g_q.scripted()) {
        g_d.scripted++;                                  /* area C's timelines draw these scenes */
        return;
    }
    if (f->kind == K_NONE) {
        return;                                          /* 1220:107D: nothing drawable */
    }
    if (f->kind == K_DIALOG && f->city) {
        g_d.city++;                                      /* OB9 (D7) */
        return;
    }
    hdc = target_dc(f);
    if (hdc == 0u || !g_q.dc_target(hdc, &sk, &skey)) {
        g_d.no_shadow++;
        return;
    }
    s = pdos_shadow_get(sk, skey, PDOS_RS_DOS, 0);       /* an owner's claim, B's logical window */
    if (s == NULL && n_ready && logical_kind) {
        s = pdos_shadow_get(sk, skey, PDOS_RS_DOS, 1);   /* 7.1: a logical bitmap shadow, lazily */
    }
    if (s == NULL) {
        g_d.no_shadow++;
        return;
    }
    if (pdos_city_owns(s)) {
        g_d.city++;                                      /* extension D7d: the city screen's shadows are drawn by
                                                            its renderer from the state (pdos_scn_city.h) */
        return;
    }
    if (pdos_cityview_owns(s)) {
        g_d.city++;                                      /* extension D7e: the city view's, the founding's and the
                                                            animations' shadows likewise (pdos_scn_cityview.h) */
        return;
    }
    if (pdos_leader_owns(s)) {
        g_d.leader++;                                    /* extension D7k: the leader screen's shadows; its renderer
                                                            draws page 0 (pdos_scn_leader.h) */
        return;
    }
    if (pdos_pedia_owns(s)) {
        g_d.pedia++;                                     /* extension D7h: the Civilopedia's shadows; its renderer
                                                            draws page 0 (pdos_scn_pedia.h) */
        return;
    }
    if (pdos_news_kind() == PDOS_NEWS_K_DISC || pdos_news_kind() == PDOS_NEWS_K_QUIZ) {
        g_d.news++;                                      /* extension D7o (a D7i follow-up): the discovery and the quiz
                                                            draw DOS's whole screen on page 0 (pdos_scn_news.h), their
                                                            window's copies absorbed; a text box replayed into the
                                                            logical port took a nearest colour (rows 23, 24, 26) */
        return;
    }
    res = pdos_shadow_res(s);
    if (res == PDOS_RES_LOGICAL && !n_ready) {
        g_d.no_scene++;
        return;
    }
    if (res != PDOS_RES_LOGICAL && (f->kind == K_DIALOG || f->kind == K_SCALED)) {
        g_d.no_shadow++;                                 /* a dialog's port is no A surface */
        return;
    }
    if (text_form(f->pr->form)) {
        f->font = g_q.logical_font(p->ra);               /* 10.1: g_pScreenPort's font at the text's site */
        if (f->font == PDOS_FONT_NOT_DRAWN) {
            g_d.font_none++;
            return;
        }
    } else {
        uint32_t graf = rd32_at(VA_GRAF, 0u);
        f->font = g_q.graf_font(graf);
        if (f->font <= 0) {
            f->font = 1;                                 /* 10.1: font 1 in play (inferred) */
        }
    }
    f->target = 1u;
    f->tkind = sk;
    f->tkey = skey;
    g_d.brackets[f->kind]++;
}

static void trunc_apply(Frame *f)
{
    int i;
    for (i = 0; i < TRUNC_MAX; i++) {
        if (g_trunc[i].age != 0u && g_trunc[i].vptr == f->text_vptr) {
            memcpy(f->text, g_trunc[i].text, sizeof f->text);
            f->trunc = g_trunc[i].w;
            g_trunc[i].age = 0u;                         /* the next draw of that buffer only */
            return;
        }
    }
}

static void frame_push(const Prim *pr, const ObsProbe *p)
{
    Frame *f;
    int16_t x = 0;
    int16_t y = 0;
    int city = 0;
    uint32_t dlg;
    int16_t cm;
    if (g_nf >= F_MAX) {
        g_d.lost++;
        return;
    }
    f = &g_f[g_nf++];
    memset(f, 0, sizeof *f);
    f->id = p->id;
    f->ra = p->ra;
    f->pr = pr;
    f->trunc = -1;
    g_d.frames++;
    switch (pr->form) {
    case F_FILL:                                         /* (port far, x, y, w, h, colour) */
    case F_SHAPE:                                        /* (port far, x, y, hShape) */
        f->a[0] = arg16(p, 2u);
        f->a[1] = arg16(p, 3u);
        f->a[2] = arg16(p, 4u);
        f->a[3] = arg16(p, 5u);
        f->a[4] = arg16(p, 6u);
        if (pr->form == F_SHAPE) {
            f->shape = (uint16_t)f->a[2];
        }
        x = f->a[0];
        y = f->a[1];
        break;
    case F_FRAME:
    case F_FRAME2:                                       /* (x, y, w, h, colour) */
    case F_LINE:                                         /* (x1, y1, x2, y2, colour) */
        f->a[0] = arg16(p, 0u);
        f->a[1] = arg16(p, 1u);
        f->a[2] = arg16(p, 2u);
        f->a[3] = arg16(p, 3u);
        f->a[4] = arg16(p, 4u);
        x = f->a[0];
        y = f->a[1];
        if (pr->form == F_LINE && f->a[2] < x) {
            x = f->a[2];                                 /* 11E8:0933: FillRectLogical at (min x, y1) */
        }
        break;
    case F_TEXT_DEV:
    case F_TEXT:
    case F_TEXT_SH:
    case F_CTEXT:
    case F_CTEXT_SH:                                     /* (text far, x, y, colour[, shadow colour]) */
        f->text_vptr = arg32(p, 0u);
        read_text(f->text_vptr, f->text, TEXT_MAX);
        trunc_apply(f);
        f->a[0] = arg16(p, 2u);
        f->a[1] = arg16(p, 3u);
        f->a[2] = arg16(p, 4u);
        f->a[3] = pr->shadow == 2u ? arg16(p, 5u) : 0;
        f->mono = (uint8_t)(rd16_at(VA_MONO, 0u) != 0u);   /* 10D8:038D: no shadow in monochrome mode */
        x = f->a[0];
        y = f->a[1];
        break;
    case F_SPRITE:                                       /* (index, x, y) */
    case F_ICON:                                         /* (id, x, y) */
        f->a[2] = arg16(p, 0u);
        f->a[0] = arg16(p, 1u);
        f->a[1] = arg16(p, 2u);
        x = f->a[0];
        y = f->a[1];
        if (pr->form == F_SPRITE) {
            if (f->a[2] >= 0 && f->a[2] < 320) {
                f->shape = rd16_at(VA_MAP_SPRITES, 2u * (uint32_t)f->a[2]);
            }
        } else {
            int idx = f->a[2];
            if (idx < 22 || idx > 24) {                  /* 1030:84C9 */
                idx--;
                if (idx >= 24) {
                    idx -= 3;                            /* 1030:84D8 */
                }
                if (idx >= 0 && idx < 42) {
                    f->shape = rd16_at(VA_IMPROVEMENT_ICONS, 2u * (uint32_t)idx);
                }
            }
        }
        break;
    case F_TEXTRECT:                                     /* (text far, rect far, flags, colour index) */
        f->text_vptr = arg32(p, 0u);
        read_text(f->text_vptr, f->text, TEXT_MAX);
        trunc_apply(f);
        read_rect(arg32(p, 2u), &f->rect);
        f->a[0] = arg16(p, 4u);
        f->a[1] = arg16(p, 5u);
        f->mono = (uint8_t)(rd16_at(VA_MONO, 0u) != 0u);
        break;
    case F_TEXTBOX:                                      /* (handle, justify) */
        f->a[0] = arg16(p, 0u);
        f->a[1] = arg16(p, 1u);
        break;
    case F_FLUSH:                                        /* (x, y) */
        f->a[0] = arg16(p, 0u);
        f->a[1] = arg16(p, 1u);
        x = f->a[0];
        y = f->a[1];
        break;
    default:
        break;
    }
    f->sx = (int16_t)rd16_at(VA_SCROLL_X, 0u);
    f->sy = (int16_t)rd16_at(VA_SCROLL_Y, 0u);
    if (pr->form == F_ICON) {
        f->kind = K_SCALED;                              /* no MapLogicalPointToPort: ScaleLogical, 1030:84E1 */
        f->px = pdos_scale_logical(x);
        f->py = pdos_scale_logical(y);
    } else if (pr->form == F_TEXT_DEV || pr->form == F_TEXTRECT || pr->form == F_TEXTBOX) {
        f->kind = K_DEVICE;
    } else {
        dlg = rd32_at(VA_DIALOG_PORT, 0u);
        cm = (int16_t)rd16_at(VA_CITY_MODE, 0u);
        f->kind = (uint8_t)pdos_replay_kind(x, y, dlg, cm, f->sx, f->sy, &f->px, &f->py, &city);
        f->city = (uint8_t)city;
    }
    decide(f, p);
}

static void frame_pop(const ObsProbe *p)
{
    int i;
    for (i = g_nf - 1; i >= 0; i--) {
        if (g_f[i].id == p->id && g_f[i].ra == p->ra) {
            if (g_f[i].target && !g_f[i].left) {
                g_d.muted++;                             /* an outer bracket owned the surface (7.3) */
            }
            g_d.lost += (uint32_t)(g_nf - 1 - i);        /* frames above it lost their exits */
            g_nf = i;
            return;
        }
    }
}

/* MapLogicalPointToPort's exit inside the frame that called it: the computed kind and point against its result */
static void mlpp_exit(const ObsProbe *p)
{
    Frame *f = g_nf > 0 ? &g_f[g_nf - 1] : NULL;
    uint16_t ax;
    if (f == NULL || f->mlpp != 1u || f->mlpp_ra != p->ra) {
        return;
    }
    f->mlpp = 2u;
    if (f->kind > K_DIALOG) {
        return;
    }
    ax = g_q.ret_ax();
    g_d.kind_checks[f->kind]++;
    if (ax != f->kind) {
        g_d.kind_mismatch++;
    } else if (f->kind != K_NONE && (f->mlpp_px != 0u || f->mlpp_py != 0u)) {
        int16_t gx = (int16_t)rd16_at(f->mlpp_px, 0u);
        int16_t gy = (int16_t)rd16_at(f->mlpp_py, 0u);
        if (gx != f->px || gy != f->py) {
            g_d.point_mismatch++;
        }
    }
}

static void trunc_note(const ObsProbe *p)
{
    int i;
    int oldest = 0;
    uint32_t vptr = arg32(p, 0u);
    g_age++;
    for (i = 0; i < TRUNC_MAX; i++) {
        if (g_trunc[i].age != 0u && g_trunc[i].vptr == vptr) {
            oldest = i;
            break;
        }
        if (g_trunc[i].age < g_trunc[oldest].age) {
            oldest = i;
        }
    }
    g_trunc[oldest].vptr = vptr;
    g_trunc[oldest].w = arg16(p, 2u);
    g_trunc[oldest].age = g_age;
    read_text(vptr, g_trunc[oldest].text, TEXT_MAX);
}

static void tb_add(uint16_t h, const Pend *s)
{
    int i;
    int slot = 0;
    if (h == 0u) {
        return;
    }
    g_age++;
    for (i = 0; i < TB_MAX; i++) {
        if (g_tb[i].age != 0u && g_tb[i].h == h) {
            slot = i;
            break;
        }
        if (g_tb[i].age < g_tb[slot].age) {
            slot = i;
        }
    }
    g_tb[slot].h = h;
    g_tb[slot].age = g_age;
    g_tb[slot].r = s->r;
    memcpy(g_tb[slot].text, s->text, sizeof g_tb[slot].text);
}

static void tb_remove(uint16_t h)
{
    int i;
    for (i = 0; i < TB_MAX; i++) {
        if (g_tb[i].age != 0u && g_tb[i].h == h) {
            g_tb[i].age = 0u;
        }
    }
}

static int pend_pop(Pend *stack, int *n, uint32_t ra, Pend *out)
{
    int i;
    for (i = *n - 1; i >= 0; i--) {
        if (stack[i].ra == ra) {
            *out = stack[i];
            *n = i;
            return 1;
        }
    }
    return 0;
}

void pdos_replay_on_probe(const ObsProbe *p)
{
    ensure_q();
    if (p->phase == OBS_ENTER) {
        Frame *top = g_nf > 0 ? &g_f[g_nf - 1] : NULL;
        const Prim *pr;
        switch (p->id) {
        case OBS_P_ScaleLogicalX:                        /* 8.2: (v, ScaleLogical(v)) for 8.3 */
        case OBS_P_ScaleLogicalY:
            if (top != NULL) {
                int16_t v = arg16(p, 0u);
                int k = top->npair < PAIR_MAX ? top->npair++ : PAIR_MAX - 1;
                top->pv[k] = v;
                top->ps[k] = pdos_scale_logical(v);
                top->paxis[k] = (uint8_t)(p->id == OBS_P_ScaleLogicalY ? 1u : 0u);
            }
            return;
        case OBS_P_MapLogicalPointToPort:                /* (px far, py far) */
            if (top != NULL && top->pr->mlpp && top->mlpp == 0u) {
                top->mlpp = 1u;
                top->mlpp_ra = p->ra;
                top->mlpp_px = arg32(p, 0u);
                top->mlpp_py = arg32(p, 2u);
            }
            return;
        case OBS_P_TruncateStringToLogicalWidth:         /* 10.3: the original and the width, by buffer */
            trunc_note(p);
            return;
        case OBS_P_TextBoxSetup:                         /* (text far, rect far, delta far) */
            if (g_nsetup < PEND_MAX) {
                Pend *s = &g_setup[g_nsetup++];
                memset(s, 0, sizeof *s);
                s->ra = p->ra;
                read_text(arg32(p, 0u), s->text, TB_TEXT);
                read_rect(arg32(p, 2u), &s->r);
            }
            return;
        case OBS_P_TextBoxDrawAndClose:                  /* (handle, justify): freed at its exit */
            if (g_nclose < PEND_MAX) {
                Pend *s = &g_close[g_nclose++];
                s->ra = p->ra;
                s->h = (uint16_t)arg16(p, 0u);
            }
            break;
        default:
            break;
        }
        pr = prim_of(p->id);
        if (pr != NULL) {
            frame_push(pr, p);
        }
        return;
    }
    if (p->phase != OBS_EXIT) {
        return;
    }
    switch (p->id) {
    case OBS_P_MapLogicalPointToPort:
        OBS_AT_EXIT(OBS_P_MapLogicalPointToPort);
        mlpp_exit(p);
        return;
    case OBS_P_TextBoxSetup: {
        Pend s;
        OBS_AT_EXIT(OBS_P_TextBoxSetup);
        if (pend_pop(g_setup, &g_nsetup, p->ra, &s)) {
            tb_add(g_q.ret_ax(), &s);                    /* the handle ties the setup to its draw */
        }
        return;
    }
    case OBS_P_TextBoxDrawAndClose: {
        Pend s;
        OBS_AT_EXIT(OBS_P_TextBoxDrawAndClose);
        if (pend_pop(g_close, &g_nclose, p->ra, &s)) {
            tb_remove(s.h);
        }
        return;
    }
    default:
        break;
    }
    if (prim_of(p->id) != NULL) {
        frame_pop(p);
    }
}

/* ---- extension D7b ---- */
void pdos_replay_set_place(PdosReplayPlaceFn fn, void *ctx)
{
    g_place = fn;
    g_place_ctx = ctx;
}

void pdos_replay_set_p98_shadow(int on)
{
    g_p98_shadow = (uint8_t)(on != 0);
}

PdosReplayPlaceFn pdos_replay_place(void **ctx)
{
    if (ctx != NULL) {
        *ctx = g_place_ctx;
    }
    return g_place;
}
/* ---- end of extension D7b ---- */

void pdos_replay_reset(void)
{
    ensure_q();
    memset(g_f, 0, sizeof g_f);
    g_nf = 0;
    memset(g_trunc, 0, sizeof g_trunc);
    memset(g_tb, 0, sizeof g_tb);
    g_nsetup = 0;
    g_nclose = 0;
    g_age = 0u;
    memset(&g_d, 0, sizeof g_d);
    (void)pdos_shadow_macros("replay", g_macros, (int)(sizeof g_macros / sizeof g_macros[0]));
}

const PdosReplayDiag *pdos_replay_diag(void)
{
    return &g_d;
}

/* " name value" appended at g_line[at] (no stdio: the include rule of gen/dos/registry.py); the line is cut at
 * the buffer's end and always terminated */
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

const char *pdos_replay_diag_line(void)
{
    size_t at = 0u;
    memcpy(g_line, "replay", 7u);
    at = 6u;
    at = line_field(at, "frames", g_d.frames);
    at = line_field(at, "brackets0", g_d.brackets[0]);
    at = line_field(at, "brackets1", g_d.brackets[1]);
    at = line_field(at, "brackets2", g_d.brackets[2]);
    at = line_field(at, "brackets3", g_d.brackets[3]);
    at = line_field(at, "brackets_scaled", g_d.brackets[4]);
    at = line_field(at, "brackets_device", g_d.brackets[5]);
    at = line_field(at, "draws", g_d.draws);
    at = line_field(at, "nothing", g_d.nothing);
    at = line_field(at, "muted", g_d.muted);
    at = line_field(at, "scripted", g_d.scripted);
    at = line_field(at, "no_shadow", g_d.no_shadow);
    at = line_field(at, "no_scene", g_d.no_scene);
    at = line_field(at, "city", g_d.city);
    at = line_field(at, "leader", g_d.leader);          /* extension D7k */
    at = line_field(at, "pedia", g_d.pedia);            /* extension D7h */
    at = line_field(at, "news", g_d.news);              /* extension D7o */
    at = line_field(at, "kind_checks0", g_d.kind_checks[0]);
    at = line_field(at, "kind_checks1", g_d.kind_checks[1]);
    at = line_field(at, "kind_checks2", g_d.kind_checks[2]);
    at = line_field(at, "kind_checks3", g_d.kind_checks[3]);
    at = line_field(at, "kind_mismatch", g_d.kind_mismatch);
    at = line_field(at, "point_mismatch", g_d.point_mismatch);
    at = line_field(at, "preimages", g_d.preimages);
    at = line_field(at, "truncations", g_d.truncations);
    at = line_field(at, "text_boxes", g_d.text_boxes);
    at = line_field(at, "font_none", g_d.font_none);
    at = line_field(at, "lost", g_d.lost);
    at = line_field(at, "s3_deferred", pdos_shadow_s3_deferred());
    at = line_field(at, "prov_handles", pdos_prov_count());
    (void)line_field(at, "prov_sheets", pdos_prov_sheet_reads());
    return g_line;
}
