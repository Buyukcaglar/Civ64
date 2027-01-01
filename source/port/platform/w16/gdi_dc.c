/*
 * gdi_dc.c - device contexts of the Win16 emulation (portable C; prompt 5.5 "Device contexts",
 * "Virtual screen geometry, device caps and metrics"; DESIGN.md 3.6): CreateCompatibleDC,
 * DeleteDC, GetDC, ReleaseDC, the DC attributes (SetTextColor, SetBkColor, SetBkMode,
 * SetTextAlign, SetPolyFillMode, MoveTo and their getters) and GetDeviceCaps.
 *
 * Kinds.  A memory DC draws on its selected bitmap; a new one holds its own 1x1 monochrome
 * bitmap (prompt 5.5).  A window DC draws on the virtual screen through the client part of the
 * window's visible region: CS_OWNDC windows (CIV, WdwSmMap, WdwStatus, CIVDIALOG) have one
 * persistent DC created with the window, which GetDC and BeginPaint return and ReleaseDC leaves
 * alone; other windows get a fresh common DC with the Windows 3.1 defaults per GetDC (released by
 * ReleaseDC).  GetDC(NULL) gives a screen DC (queries and CreateCompatibleDC's reference).
 *
 * Defaults (Windows 3.1, prompt 5.5): SYSTEM_FONT, BLACK_PEN, WHITE_BRUSH, the default palette,
 * black text, white OPAQUE background, ALTERNATE fill, TA_LEFT|TA_TOP, position (0,0).
 *
 * Device caps: one recorded table for the screen and every memory DC (prompt 5.5): BITSPIXEL 8,
 * PLANES 1, RASTERCAPS with RC_PALETTE, NUMCOLORS 20, SIZEPALETTE 256, NUMRESERVED 20, HORZRES
 * 640, VERTRES 480, LOGPIXELSX/Y 96; the rest are Windows 3.1 VGA/SVGA driver values (choice,
 * FIDELITY F25; see the table below).  The harness's test switch w16_caps_16_colours (w16_int.h,
 * P4-8) replaces six of them with a 16-colour planar VGA desktop's: BITSPIXEL 1, PLANES 4,
 * NUMCOLORS 16, RASTERCAPS without RC_PALETTE, SIZEPALETTE 0, NUMRESERVED 0 (platform fact
 * (inferred): the Windows 3.1 VGA driver is planar, four 1-bit planes, no palette management).
 */
#include <string.h>

#include "handles.h"
#include "host.h"
#include "prov.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define TRANSPARENT 1
#define OPAQUE 2
#define ALTERNATE 1
#define WINDING 2

static W16HandlePool g_pool;
static W16Dc g_dcs[W16_HDC_COUNT];
/* MODERN-37: the live DCs' indices in g_dcs (any order) and each one's place there, so w16_dc_uses (every DeleteObject
 * and DeleteDC) visits the live DCs instead of all 2,048 (the pool hands out every handle before reusing one) */
static uint16_t g_live[W16_HDC_COUNT];
static uint16_t g_live_at[W16_HDC_COUNT];
static uint32_t g_nlive;

static void live_add(uint32_t i)
{
    g_live_at[i] = (uint16_t)g_nlive;
    g_live[g_nlive++] = (uint16_t)i;
}

static void live_remove(uint32_t i)
{
    uint32_t at = g_live_at[i];
    if (g_nlive == 0u || at >= g_nlive || g_live[at] != i) {
        return;
    }
    g_nlive--;
    g_live[at] = g_live[g_nlive];
    g_live_at[g_live[at]] = (uint16_t)at;
}

W16Dc *w16_dc(uint16_t hdc)
{
    if (!hpool_live(&g_pool, hdc)) {
        return NULL;
    }
    return &g_dcs[(hdc - W16_HDC_FIRST) >> 1];
}

void w16_dc_defaults(W16Dc *dc)
{
    dc->pen = w16_stock(W16_BLACK_PEN);
    dc->brush = w16_stock(W16_WHITE_BRUSH);
    dc->font = w16_stock(W16_SYSTEM_FONT);
    dc->palette = w16_stock(W16_DEFAULT_PALETTE);
    dc->text_color = 0x00000000u;
    dc->bk_color = 0x00FFFFFFu;
    dc->bk_mode = OPAQUE;
    dc->poly_mode = ALTERNATE;
    dc->align = 0u;
    dc->cur_x = 0;
    dc->cur_y = 0;
}

static uint16_t dc_new(int kind, W16Dc **out)
{
    uint16_t h = hpool_alloc(&g_pool);
    W16Dc *dc;
    if (h == 0u) {
        host_log("w16: DC pool exhausted");
        *out = NULL;
        return 0;
    }
    dc = &g_dcs[(h - W16_HDC_FIRST) >> 1];
    if (!dc->used) {
        live_add((uint32_t)((h - W16_HDC_FIRST) >> 1));   /* MODERN-37 */
    }
    memset(dc, 0, sizeof *dc);
    dc->used = 1u;
    dc->kind = (uint8_t)kind;
    w16_dc_defaults(dc);
    *out = dc;
    return h;
}

void w16_dc_reset(void)
{
    uint32_t i;
    for (i = 0; i < W16_HDC_COUNT; i++) {
        if (g_dcs[i].paint != NULL) {
            host_free(g_dcs[i].paint);
        }
    }
    memset(g_dcs, 0, sizeof g_dcs);
    g_nlive = 0u;                                     /* MODERN-37 */
    hpool_init(&g_pool, (uint16_t)W16_HDC_FIRST, (uint16_t)W16_HDC_COUNT);
}

uint16_t w16_dc_new_window(uint16_t hwnd, int owndc)
{
    W16Dc *dc;
    uint16_t h = dc_new(hwnd != 0u ? DCK_WINDOW : DCK_SCREEN, &dc);
    if (h != 0u) {
        dc->hwnd = hwnd;
        dc->owndc = (uint8_t)(owndc != 0);
    }
    return h;
}

void w16_dc_free(uint16_t hdc)
{
    W16Dc *dc = w16_dc(hdc);
    if (dc == NULL) {
        return;
    }
    if (dc->kind == DCK_MEMORY) {
        W16Obj *b = w16_obj_kind(dc->bitmap, GO_BITMAP);
        if (b != NULL) {
            b->u.bmp.dc = 0u;
        }
        dc->bitmap = 0u;
        if (dc->default_bitmap != 0u) {
            (void)w16_DeleteObject(dc->default_bitmap);
        }
    }
    if (dc->paint != NULL) {
        host_free(dc->paint);
    }
    if (dc->used) {
        live_remove((uint32_t)(dc - g_dcs));          /* MODERN-37 */
    }
    memset(dc, 0, sizeof *dc);
    (void)hpool_free(&g_pool, hdc);
}

/* whether a live DC has the object selected (DeleteObject's refusal); MODERN-37: the live DCs only (the others'
 * `used` is 0) */
int w16_dc_uses(uint16_t h)
{
    uint32_t k;
    for (k = 0; k < g_nlive; k++) {
        const W16Dc *dc = &g_dcs[g_live[k]];
        if (dc->used && (dc->pen == h || dc->brush == h || dc->font == h || dc->bitmap == h ||
                         dc->palette == h)) {
            return 1;
        }
    }
    return 0;
}

/* ---- creation and release ------------------------------------------------------------------- */

uint16_t w16_CreateCompatibleDC(uint16_t hdc)
{
    W16Dc *dc;
    uint16_t h;
    uint16_t bm;
    if (hdc != 0u && w16_dc(hdc) == NULL) {
        return 0;
    }
    h = dc_new(DCK_MEMORY, &dc);
    if (h == 0u) {
        return 0;
    }
    bm = w16_bitmap_new(1, 1, 1u);
    if (bm == 0u) {
        w16_dc_free(h);
        return 0;
    }
    dc = w16_dc(h);
    dc->default_bitmap = bm;
    dc->bitmap = bm;
    w16_obj_kind(bm, GO_BITMAP)->u.bmp.dc = h;
    return h;
}

int16_t w16_DeleteDC(uint16_t hdc)
{
    W16Dc *dc = w16_dc(hdc);
    if (dc == NULL || dc->kind != DCK_MEMORY) {
        return 0;               /* window DCs are released with ReleaseDC (choice: FALSE) */
    }
    w16_dc_free(hdc);
    return 1;
}


uint16_t w16_GetDC(uint16_t hwnd)
{
    uint16_t own;
    if (hwnd == 0u) {
        return w16_dc_new_window(0u, 0);
    }
    if (!w16_wnd_is_window(hwnd)) {
        return 0;
    }
    own = w16_wnd_own_dc(hwnd);
    if (own != 0u) {
        return own;
    }
    return w16_dc_new_window(hwnd, 0);
}

int16_t w16_ReleaseDC(uint16_t hwnd, uint16_t hdc)
{
    W16Dc *dc = w16_dc(hdc);
    (void)hwnd;
    if (dc == NULL || dc->kind == DCK_MEMORY) {
        return 0;
    }
    if (dc->owndc) {
        return 1;               /* CS_OWNDC: ReleaseDC does nothing */
    }
    w16_dc_free(hdc);
    return 1;
}

/* ---- attributes ------------------------------------------------------------------------------- */

uint32_t w16_SetTextColor(uint16_t hdc, uint32_t clrref)
{
    W16Dc *dc = w16_dc(hdc);
    uint32_t old;
    if (dc == NULL) {
        return 0x80000000u;     /* CLR_INVALID (choice for Win16's failure value) */
    }
    old = dc->text_color;
    dc->text_color = clrref;
    return old;
}

uint32_t w16_GetTextColor(uint16_t hdc)
{
    W16Dc *dc = w16_dc(hdc);
    return dc != NULL ? dc->text_color : 0u;
}

uint32_t w16_SetBkColor(uint16_t hdc, uint32_t clrref)
{
    W16Dc *dc = w16_dc(hdc);
    uint32_t old;
    if (dc == NULL) {
        return 0x80000000u;
    }
    old = dc->bk_color;
    dc->bk_color = clrref;
    return old;
}

uint32_t w16_GetBkColor(uint16_t hdc)
{
    W16Dc *dc = w16_dc(hdc);
    return dc != NULL ? dc->bk_color : 0u;
}

int16_t w16_SetBkMode(uint16_t hdc, int16_t fnBkMode)
{
    W16Dc *dc = w16_dc(hdc);
    int16_t old;
    if (dc == NULL || (fnBkMode != TRANSPARENT && fnBkMode != OPAQUE)) {
        return 0;
    }
    old = dc->bk_mode;
    dc->bk_mode = fnBkMode;
    return old;
}

int16_t w16_GetBkMode(uint16_t hdc)
{
    W16Dc *dc = w16_dc(hdc);
    return dc != NULL ? dc->bk_mode : 0;
}

uint16_t w16_SetTextAlign(uint16_t hdc, uint16_t fuAlign)
{
    W16Dc *dc = w16_dc(hdc);
    uint16_t old;
    if (dc == NULL) {
        return 0;
    }
    old = dc->align;
    dc->align = fuAlign;
    return old;
}

int16_t w16_SetPolyFillMode(uint16_t hdc, int16_t fnMode)
{
    W16Dc *dc = w16_dc(hdc);
    int16_t old;
    if (dc == NULL || (fnMode != ALTERNATE && fnMode != WINDING)) {
        return 0;
    }
    old = dc->poly_mode;
    dc->poly_mode = fnMode;
    return old;
}

uint32_t w16_MoveTo(uint16_t hdc, int16_t nXPos, int16_t nYPos)
{
    W16Dc *dc = w16_dc(hdc);
    uint32_t old;
    if (dc == NULL) {
        return 0u;
    }
    old = ((uint32_t)(uint16_t)dc->cur_y << 16) | (uint16_t)dc->cur_x;
    dc->cur_x = nXPos;
    dc->cur_y = nYPos;
    return old;
}

/* ---- device caps ------------------------------------------------------------------------------- */

/* the recorded table (FIDELITY F25): index -> value; unlisted indices give 0 */
static int16_t caps_value(int16_t i)
{
    switch (i) {
    case 0: return 0x030A;          /* DRIVERVERSION: a Windows 3.1 driver */
    case 2: return 1;               /* TECHNOLOGY: DT_RASDISPLAY */
    case 4: return 208;             /* HORZSIZE (mm), VGA */
    case 6: return 156;             /* VERTSIZE (mm), VGA */
    case 8: return (int16_t)W16_SCREEN_W;  /* HORZRES: the screen (640, or the game screen F105) */
    case 10: return (int16_t)W16_SCREEN_H; /* VERTRES */
    case 12: return 8;              /* BITSPIXEL */
    case 14: return 1;              /* PLANES */
    case 16: return -1;             /* NUMBRUSHES: more than 2^15 (palette device) */
    case 18: return -1;             /* NUMPENS */
    case 20: return 0;              /* NUMMARKERS */
    case 22: return 0;              /* NUMFONTS: no device fonts */
    case 24: return 20;             /* NUMCOLORS: the static colours */
    case 26: return 0;              /* PDEVICESIZE (not modelled) */
    case 28: return 0;              /* CURVECAPS: GDI simulates curves */
    case 30: return 0x0022;         /* LINECAPS: LC_POLYLINE | LC_STYLED */
    case 32: return 0x0008;         /* POLYGONALCAPS: PC_SCANLINE */
    case 34: return 0x2004;         /* TEXTCAPS: TC_CP_STROKE | TC_RA_ABLE */
    case 36: return 1;              /* CLIPCAPS: CP_RECTANGLE */
    case 38: return 0x3F99;         /* RASTERCAPS: BITBLT|BITMAP64|GDI20_OUTPUT|DI_BITMAP|PALETTE|
                                       DIBTODEV|BIGFONT|STRETCHBLT|FLOODFILL|STRETCHDIB */
    case 40: return 36;             /* ASPECTX */
    case 42: return 36;             /* ASPECTY */
    case 44: return 51;             /* ASPECTXY */
    case 88: return 96;             /* LOGPIXELSX */
    case 90: return 96;             /* LOGPIXELSY */
    case 104: return 256;           /* SIZEPALETTE */
    case 106: return 20;            /* NUMRESERVED */
    case 108: return 18;            /* COLORRES: 6-bit DAC */
    default: return 0;
    }
}

int w16_caps_16_colours;

int16_t w16_GetDeviceCaps(uint16_t hdc, int16_t iCapability)
{
    if (w16_dc(hdc) == NULL) {
        return 0;
    }
    if (w16_caps_16_colours) {
        switch (iCapability) {
        case 12: return 1;          /* BITSPIXEL */
        case 14: return 4;          /* PLANES */
        case 24: return 16;         /* NUMCOLORS */
        case 38: return (int16_t)(caps_value(38) & ~0x0100); /* RASTERCAPS without RC_PALETTE */
        case 104: return 0;         /* SIZEPALETTE */
        case 106: return 0;         /* NUMRESERVED */
        default: break;
        }
    }
    return caps_value(iCapability);
}

/* ---- drawing targets ---------------------------------------------------------------------------- */

int w16_dc_target(uint16_t hdc, W16Target *t)
{
    W16Dc *dc = w16_dc(hdc);
    if (dc == NULL) {
        return -1;
    }
    memset(t, 0, sizeof *t);
    t->dc = dc;
    if (dc->kind == DCK_MEMORY) {
        W16Obj *b = w16_obj_kind(dc->bitmap, GO_BITMAP);
        W16Rect all;
        if (b == NULL) {
            return -1;
        }
        t->s.px = b->u.bmp.bits;
        t->s.w = b->u.bmp.w;
        t->s.h = b->u.bmp.h;
        t->s.stride = b->u.bmp.w;
        t->s.mono = b->u.bmp.bpp == 1u;
        /* MODERN-02a (prov.h): a colour bitmap's planes while the switch is on (one branch) */
        if (w16_prov_on && !t->s.mono) {
            t->s.prov = &b->u.bmp.prov;
            t->s.pstride = b->u.bmp.w;
        }
        all.l = 0;
        all.t = 0;
        all.r = b->u.bmp.w;
        all.b = b->u.bmp.h;
        rgn_set(&t->clip, &all);
        return 0;
    }
    t->s.px = w16_screen();
    t->s.w = W16_SCREEN_W;
    t->s.h = W16_SCREEN_H;
    t->s.stride = W16_SCREEN_W;
    t->s.mono = 0;
    t->s.prov = w16_prov_screen_store();      /* MODERN-02a: NULL while the switch is off */
    t->s.pstride = W16_SCREEN_W;
    t->screen = 1;
    if (dc->kind == DCK_SCREEN) {
        W16Rect all = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
        rgn_set(&t->clip, &all);
        return 0;
    }
    if (w16_wnd_client_vis(dc->hwnd, &t->ox, &t->oy, &t->clip) != 0) {
        rgn_clear(&t->clip);
        return 0;
    }
    if (dc->painting && dc->paint != NULL) {
        rgn_and(&t->clip, dc->paint);
    }
    {
        W16Rect all = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
        rgn_and_rect(&t->clip, &all);
    }
    return 0;
}

void w16_target_done(const W16Target *t, const W16Rect *changed)
{
    W16_OBS_FORBID("w16_target_done");
    if (t->screen && changed != NULL && !w16_rect_empty(changed)) {
        w16_screen_dirty(changed);
    }
#if CIV_OBSERVER
    /* a memory DC's bitmap changed (draft A 3.3: the second damage funnel) */
    if (!t->screen && t->dc != NULL && changed != NULL && !w16_rect_empty(changed)) {
        W16_OBS_BITMAP(OBS_BMP_DAMAGE, t->dc->bitmap,
                       (uint16_t)(W16_HDC_FIRST + 2u * (uint32_t)(t->dc - g_dcs)), changed);
    }
#endif
}
