/*
 * test_pmst44.c - MODERN-44 (audit F9, docs/modern-performance-audit-20261108.md): the Modern startup art's
 * preparation in pool rounds (present/modern/pmst_assets.c) against the MODERN-43 serial preparation, byte for byte.
 *  - a synthetic pack (png_encode) with every startup role, the four Georgia atlases and their cells, a style picture
 *    and font, a terrain sheet and a glyph atlas;
 *  - the reference: the MODERN-43 code (fit, strip, panel, selection, dissolve order, motion masks, fonts, the fonts
 *    each text fits) over png_decode_rgba's pixels of the same files;
 *  - pmst_art_step to ready at 1, 3 and 800 row bands on the caller's thread, then (Win32) on civ64.exe's pool of
 *    8 threads at the default bands and at 3 (host_par_run rounds), then each phase on the pool's threads alone
 *    (host_par_start, the caller polling) at the default and 800 bands, also with a host_par_stop after every call
 *    (the calls left out run on the caller's thread): every prepared picture, mask and font equal; the decoded
 *    originals not in the pack's cache;
 *  - failures in the old step order: a corrupt title and a missing birth-03 give the title's sentence and its file's
 *    notes only; a corrupt optional fame leaves its page's fallback with its notes, the art ready;
 *  - the prewarm's jobs (pmod_pack.c pw_jobs): no startup/ file, the style picture and font kept, the terrain sheet
 *    first, then the glyph atlases, then the terrain's frames;
 *  - with a third argument (a Modern pack's directory, not in the suite): the same comparison over that pack's own
 *    startup pictures, atlases and cells, on the caller's thread and (Win32) on the pool alone.
 *
 * Usage: test_pmst44 <gamedata> <outdir> [<pack>]   (outdir: the packs are written there)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir((p), 0755)
#endif

#include "../platform/w16/host.h"
#include "../present/modern/pmst_assets.h"
#include "../present/modern/pmst_int.h"
#include "../present/pmod.h"
#include "../present/pmod_int.h"
#include "../present/pmod_pack.h"
#include "../res/png.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

extern const char *const pmst_heading[5];
extern const char *const pmst_credit[PMST_CREDIT_COUNT];

static const char *const k_role[PMST_IMGS] = {
    "birth-01", "birth-02", "birth-03", "birth-04", "birth-05", "birth-06", "birth-07", "birth-08",
    "menu-background", "title", "briefing-frame", "difficulty", "portraits", "intro-panorama",
    "slots-art", "custom-art", "fame"};
static const int32_t k_size[PMST_IMGS][2] = {
    {317, 198}, {320, 201}, {311, 197}, {333, 205}, {300, 190}, {317, 199}, {329, 211}, {318, 196},
    {401, 250}, {300, 120}, {500, 333}, {1450, 760}, {200, 100}, {611, 173}, {120, 90}, {130, 80}, {333, 222}};

typedef struct Png {
    uint8_t *data;
    size_t len;
} Png;
static Png g_img[PMST_IMGS];
static Png g_atlas[PMST_FONTS];
static char g_cells[PMST_FONTS][8192];
static const uint8_t *g_cp[PMST_FONTS];         /* the reference's cells: g_cells, or the real pack's */
static size_t g_cn[PMST_FONTS];
static uint32_t g_seed = 0x2545F491u;

static uint32_t rnd(void)
{
    g_seed = g_seed * 1664525u + 1013904223u;
    return g_seed >> 8;
}

/* a picture over every hue (the motion's materials) with noise; the title's alpha 0, 255 and between */
static Png make_png(int32_t w, int32_t h, int title)
{
    Png p;
    uint32_t *px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    int32_t x, y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int c[3];
            uint32_t a;
            int k;
            c[0] = (int)(x * 255 / w);
            c[1] = (int)(y * 255 / h);
            c[2] = (int)((x + y) * 127 / (w + h)) + (int)((x * y) % 97);
            for (k = 0; k < 3; k++) {
                c[k] += (int)(rnd() % 61u) - 30;
                c[k] = c[k] < 0 ? 0 : (c[k] > 255 ? 255 : c[k]);
            }
            a = title ? ((x / 7 + y / 5) % 3 == 0 ? 0u : (x / 7 + y / 5) % 3 == 1 ? 255u : rnd() % 256u)
                      : (rnd() % 8u == 0u ? rnd() % 256u : 255u);
            px[(size_t)y * w + x] = a << 24 | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | (uint32_t)c[2];
        }
    }
    p.data = png_encode(px, w, h, 1, &p.len);
    free(px);
    return p;
}

/* an atlas of 96 cells of 6 x 8 (code points 32..127) and its cells JSON (pmst_font_load) */
static void make_font(int i)
{
    static const int32_t height[PMST_FONTS] = {60, 40, 34, 26};
    uint32_t *px = (uint32_t *)malloc(96u * 48u * sizeof(uint32_t));
    size_t n = 0;
    int k;
    for (k = 0; k < 96 * 48; k++) {
        px[k] = (rnd() % 256u) << 24 | 0xFFFFFFu;
    }
    g_atlas[i].data = png_encode(px, 96, 48, 1, &g_atlas[i].len);
    free(px);
    n += (size_t)snprintf(g_cells[i] + n, sizeof g_cells[i] - n, "{\"px\": %d, \"height\": %d, \"ascent\": %d, "
                          "\"glyphs\": [", (int)pmst_font_px[i], (int)height[i], (int)height[i] * 3 / 4);
    for (k = 0; k < 96; k++) {
        n += (size_t)snprintf(g_cells[i] + n, sizeof g_cells[i] - n, "%s[%d, %d, %d, 6, 8, 0, %d, %d]",
                              k != 0 ? ", " : "", 32 + k, (k % 16) * 6, (k / 16) * 8, -(int)height[i] / 2,
                              5 + (int)pmst_font_px[i] / 8);
    }
    (void)snprintf(g_cells[i] + n, sizeof g_cells[i] - n, "]}");
}

static void write_file(const char *dir, const char *name, const void *d, size_t n)
{
    char p[1024];
    FILE *f;
    snprintf(p, sizeof p, "%s/%s", dir, name);
    f = fopen(p, "wb");
    if (f != NULL) {
        (void)fwrite(d, 1u, n, f);
        fclose(f);
    }
}

static const char *img_file(int i)
{
    static char name[PMST_IMGS][48];
    snprintf(name[i], sizeof name[i], "startup/%s.png", k_role[i]);
    return name[i];
}

/* a pack folder: bad_role's picture corrupt (-1 none), gone_role's not written (-1 none) */
static void write_pack(const char *dir, int bad_role, int gone_role)
{
    char sub[1024], name[64];
    char *m = (char *)malloc(65536u);
    size_t n = 0;
    uint32_t px[64 * 32];
    Png sheet, glyph, style, sfont;
    int i;
    (void)MKDIR(dir);
    snprintf(sub, sizeof sub, "%s/startup", dir);
    (void)MKDIR(sub);
    snprintf(sub, sizeof sub, "%s/startup/fonts", dir);
    (void)MKDIR(sub);
    snprintf(sub, sizeof sub, "%s/style", dir);
    (void)MKDIR(sub);
    snprintf(sub, sizeof sub, "%s/terrain", dir);
    (void)MKDIR(sub);
    snprintf(sub, sizeof sub, "%s/glyphs", dir);
    (void)MKDIR(sub);
    for (i = 0; i < PMST_IMGS; i++) {
        if (i == gone_role) {
            continue;
        }
        if (i == bad_role) {
            write_file(dir, img_file(i), g_img[i].data, g_img[i].len / 2u);   /* truncated: not decodable */
        } else {
            write_file(dir, img_file(i), g_img[i].data, g_img[i].len);
        }
    }
    for (i = 0; i < PMST_FONTS; i++) {
        snprintf(name, sizeof name, "startup/fonts/georgia-%d.png", (int)pmst_font_px[i]);
        write_file(dir, name, g_atlas[i].data, g_atlas[i].len);
        snprintf(name, sizeof name, "startup/fonts/georgia-%d.json", (int)pmst_font_px[i]);
        write_file(dir, name, g_cells[i], strlen(g_cells[i]));
    }
    for (i = 0; i < 64 * 32; i++) {
        px[i] = 0xFF000000u | (uint32_t)i * 2654435761u >> 8;
    }
    sheet.data = png_encode(px, 64, 32, 1, &sheet.len);
    glyph.data = png_encode(px, 32, 16, 1, &glyph.len);
    style.data = png_encode(px, 16, 16, 1, &style.len);
    sfont.data = png_encode(px, 32, 32, 1, &sfont.len);
    write_file(dir, "terrain/sheet.png", sheet.data, sheet.len);
    write_file(dir, "terrain/water-1.png", sheet.data, sheet.len);
    write_file(dir, "glyphs/system.png", glyph.data, glyph.len);
    write_file(dir, "glyphs/system.json", "{}", 2u);
    write_file(dir, "style/ring.png", style.data, style.len);
    write_file(dir, "style/f90.png", sfont.data, sfont.len);
    write_file(dir, "style/f90.json", g_cells[0], strlen(g_cells[0]));
    host_free(sheet.data);
    host_free(glyph.data);
    host_free(style.data);
    host_free(sfont.data);
    n += (size_t)snprintf(m + n, 65536u - n, "{\"terrain\": {\"sheet\": \"terrain/sheet.png\", \"cell\": 16, "
                          "\"animated\": [{\"cells\": [[0, 0]], \"frames\": {\"files\": [\"terrain/sheet.png\", "
                          "\"terrain/water-1.png\"], \"period_ms\": 250}}]},\n"
                          " \"glyphs\": [{\"face\": \"system\", \"atlas\": \"glyphs/system.png\", "
                          "\"cells\": \"glyphs/system.json\"}],\n \"startup\": {\"images\": [\n");
    for (i = 0; i < PMST_IMGS; i++) {
        n += (size_t)snprintf(m + n, 65536u - n, "  {\"role\": \"%s\", \"file\": \"%s\"},\n", k_role[i], img_file(i));
    }
    n += (size_t)snprintf(m + n, 65536u - n, "  {\"role\": \"style/ring\", \"file\": \"style/ring.png\"}],\n"
                          " \"fonts\": [\n");
    for (i = 0; i < PMST_FONTS; i++) {
        n += (size_t)snprintf(m + n, 65536u - n, "  {\"px\": %d, \"file\": \"startup/fonts/georgia-%d.png\", "
                              "\"cells\": \"startup/fonts/georgia-%d.json\"},\n", (int)pmst_font_px[i],
                              (int)pmst_font_px[i], (int)pmst_font_px[i]);
    }
    n += (size_t)snprintf(m + n, 65536u - n, "  {\"px\": 90, \"file\": \"style/f90.png\", \"cells\": "
                          "\"style/f90.json\"}]}}\n");
    write_file(dir, "manifest.json", m, n);
    free(m);
}

/* ---- the reference: MODERN-43's serial preparation (pmst_assets.c before MODERN-44) ---------------------------- */
typedef struct Ref {
    PmstRaster img[PMST_IMGS];
    uint32_t *strip, *arrived, *panel, *selection, *order;
    PmstMotion motion[8], intro;
    PmstFont font[PMST_FONTS];
    int credit_font[PMST_CREDIT_COUNT], heading_font;
} Ref;
static Ref R;

static int ref_load(int role, PmstRaster *out)
{
    PngImage im;
    char err[200];
    if (png_decode_rgba(g_img[role].data, g_img[role].len, &im, err, sizeof err) != 0) {
        printf("reference: %s not decoded (%s)\n", k_role[role], err);
        return -1;
    }
    out->w = im.w;
    out->h = im.h;
    out->px = im.px;
    return 0;
}

static void ref_fit(int role, int alpha)
{
    PmstRaster src, *r = &R.img[role];
    double scale, w, h, ox, oy;
    int32_t x, y;
    size_t i;
    if (ref_load(role, &src) != 0) {
        return;
    }
    scale = (double)PMST_W / src.w < (double)PMST_H / src.h ? (double)PMST_W / src.w : (double)PMST_H / src.h;
    w = src.w * scale;
    h = src.h * scale;
    ox = (PMST_W - w) / 2.0;
    oy = (PMST_H - h) / 2.0;
    for (i = 0; i < (size_t)src.w * (size_t)src.h; i++) {
        uint32_t c = src.px[i];
        unsigned a = c >> 24;
        src.px[i] = alpha ? (pmst_mix(0u, c, a) | (a << 24)) : (c | 0xFF000000u);
    }
    r->w = PMST_W;
    r->h = PMST_H;
    r->px = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
    for (y = 0; y < PMST_H; y++) {
        for (x = 0; x < PMST_W; x++) {
            uint32_t p = (x + 0.5 < ox || x + 0.5 >= ox + w || y + 0.5 < oy || y + 0.5 >= oy + h) ?
                             (alpha ? 0u : PMST_INK) :
                             pmst_sample(&src, (x + 0.5 - ox) / scale - 0.5, (y + 0.5 - oy) / scale - 0.5);
            r->px[(size_t)y * PMST_W + x] = alpha ? p : (p & 0xFFFFFFu);
        }
    }
    host_free(src.px);
}

static void ref_strip(void)
{
    PmstRaster pano, *r = &pano;
    double scale, ox, oy;
    int32_t x, y;
    if (ref_load(PMST_IMG_PANORAMA, r) != 0) {
        return;
    }
    scale = 2560.0 / r->w < 1024.0 / r->h ? 2560.0 / r->w : 1024.0 / r->h;
    ox = (2560.0 - r->w * scale) / 2.0;
    oy = (1024.0 - r->h * scale) / 2.0;
    R.strip = (uint32_t *)host_alloc((size_t)2 * PMST_W * PMST_H * sizeof(uint32_t));
    R.arrived = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
    for (y = 0; y < PMST_H; y++) {
        for (x = 0; x < 2 * PMST_W; x++) {
            uint32_t p = y >= 48 && y < 752 ?
                             pmst_sample(r, (x + 0.5 - ox) / scale - 0.5, (y + 112.5 - oy) / scale - 0.5) & 0xFFFFFFu :
                             0u;
            if ((unsigned)x < 128u) {
                unsigned n = (unsigned)x, denom = 128u * 128u * 128u;
                unsigned weight = (n * n * (3u * 128u - 2u * n) * 255u + denom / 2u) / denom;
                p = pmst_mix(0u, p, weight);
            }
            R.strip[(size_t)y * 2 * PMST_W + x] = p;
            if (x >= PMST_W) {
                R.arrived[(size_t)y * PMST_W + (x - PMST_W)] = p;
            }
        }
    }
    host_free(pano.px);
}

static int32_t ref_width(int f, const char *s)
{
    uint32_t cp[128];
    size_t n = pmst_utf8(s, cp, 128);
    return pmst_text_width(&R.font[f], cp, n);
}

static int ref_make(void)
{
    size_t k;
    int i;
    for (i = 0; i < PMST_FONTS; i++) {
        PngImage im;
        char err[200];
        if (png_decode_rgba(g_atlas[i].data, g_atlas[i].len, &im, err, sizeof err) != 0 ||
            pmst_font_load(&R.font[i], im.px, im.w, im.h, g_cp[i], g_cn[i]) != 0) {
            printf("reference: font %d not made\n", i);
            return -1;
        }
        png_free(&im);
    }
    ref_fit(PMST_IMG_MENU, 0);
    ref_fit(PMST_IMG_TITLE, 1);
    ref_fit(PMST_IMG_BRIEFING, 0);
    for (i = 0; i < 8; i++) {
        ref_fit(PMST_IMG_BIRTH + i, 0);
    }
    if (ref_load(PMST_IMG_DIFFICULTY, &R.img[PMST_IMG_DIFFICULTY]) != 0 ||
        ref_load(PMST_IMG_PORTRAITS, &R.img[PMST_IMG_PORTRAITS]) != 0) {
        return -1;
    }
    ref_strip();
    R.panel = (uint32_t *)host_alloc(256u * 128u * sizeof(uint32_t));
    for (k = 0; k < 256u * 128u; k++) {
        R.panel[k] = pmst_sample(&R.img[PMST_IMG_DIFFICULTY], 1200.0 + (double)(k % 256u) * 220.0 / 256.0,
                                 600.0 + (double)(k / 256u) * 150.0 / 128.0) & 0xFFFFFFu;
    }
    R.selection = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
    for (k = 0; k < PMST_PIXELS; k++) {
        R.selection[k] = pmst_mix(R.img[PMST_IMG_MENU].px[k], PMST_STONE, 96u);
    }
    {
        uint16_t lfsr = 1u;
        uint32_t rank = 0u;
        R.order = (uint32_t *)host_alloc(64000u * sizeof(uint32_t));
        do {
            lfsr = (uint16_t)((lfsr >> 1) ^ ((lfsr & 1u) ? 0xB400u : 0u));
            if (lfsr <= 64000u) {
                R.order[lfsr - 1u] = rank++;
            }
        } while (rank < 64000u);
    }
    for (i = 0; i < 8; i++) {
        if (pmst_motion_prepare(R.img[PMST_IMG_BIRTH + i].px, (unsigned)i, 0, &R.motion[i]) != 0) {
            printf("reference: birth-%02d has no motion material\n", i + 1);
            return -1;
        }
    }
    if (pmst_motion_prepare(R.arrived, 0u, 1, &R.intro) != 0) {
        printf("reference: the panorama has no motion material\n");
        return -1;
    }
    for (i = 0; i < PMST_CREDIT_COUNT; i++) {
        R.credit_font[i] = ref_width(PMST_FONT_DISPLAY, pmst_credit[i]) <= 1040 &&
                                   R.font[PMST_FONT_DISPLAY].height <= 180 ?
                               PMST_FONT_DISPLAY :
                               PMST_FONT_HEADING;
    }
    R.heading_font = PMST_FONT_HEADING;
    for (i = 0; i < 5; i++) {
        if (ref_width(PMST_FONT_HEADING, pmst_heading[i]) > PMST_SETUP_CONTENT_W ||
            R.font[PMST_FONT_HEADING].height > PMST_SETUP_HEADING_B - PMST_SETUP_HEADING_T) {
            R.heading_font = PMST_FONT_BODY;
        }
    }
    ref_load(PMST_IMG_UI_SLOTS, &R.img[PMST_IMG_UI_SLOTS]);
    ref_load(PMST_IMG_UI_CUSTOM, &R.img[PMST_IMG_UI_CUSTOM]);
    ref_fit(PMST_IMG_UI_FAME, 0);
    return 0;
}

/* ---- the comparison ---------------------------------------------------------------------------------------------- */
static int same_px(const uint32_t *a, const uint32_t *b, size_t n)
{
    return a != NULL && b != NULL && memcmp(a, b, n * sizeof(uint32_t)) == 0;
}

static int same_motion(const PmstMotion *a, const PmstMotion *b)
{
    return a->count == b->count && a->scene == b->scene && a->bands == b->bands && a->prepared == b->prepared &&
           a->px != NULL && b->px != NULL && memcmp(a->px, b->px, a->count * sizeof *a->px) == 0;
}

static int same_font(const PmstFont *a, const PmstFont *b)
{
    int32_t k;
    if (a->px != b->px || a->height != b->height || a->ascent != b->ascent || a->aw != b->aw || a->ah != b->ah ||
        a->ng != b->ng || a->alpha == NULL || b->alpha == NULL ||
        memcmp(a->alpha, b->alpha, (size_t)a->aw * (size_t)a->ah) != 0) {
        return 0;
    }
    for (k = 0; k < a->ng; k++) {
        const PmstGlyph *p = &a->g[k], *q = &b->g[k];
        if (p->cp != q->cp || p->x != q->x || p->y != q->y || p->w != q->w || p->h != q->h || p->ox != q->ox ||
            p->oy != q->oy || p->adv != q->adv) {
            return 0;
        }
    }
    return 1;
}

/* pmst_art_step to the end, as the ticks call it (a millisecond apart while a phase runs on the pool alone);
 * stop: after each call the pool's calls not yet taken left out (host_par_stop, as pmod_comp.c's compose stop) */
static int g_stop;

static int prepare(int *ticks)
{
    int r;
    *ticks = 0;
    pmst_art_free();
    do {
        r = pmst_art_step();
        ++*ticks;
        if (r == 0 && g_stop) {
            (void)host_par_stop();
        }
#ifdef _WIN32
        if (r == 0 && host_par_busy()) {
            Sleep(1);
        }
#endif
    } while (r == 0 && *ticks < 100000);
    return r;
}

static void compare(const char *what)
{
    int ticks, r, i, bad = 0;
    uint32_t *base;
    r = prepare(&ticks);
    CHECK(r == 1 && pmst_art.ready == 1, "%s: the art ready (%d after %d calls: %s)", what, r, ticks, pmst_art.why);
    if (r != 1) {
        return;
    }
    for (i = 0; i < PMST_IMGS; i++) {
        const PmstRaster *a = &pmst_art.img[i], *b = &R.img[i];
        if (i == PMST_IMG_PANORAMA) {
            CHECK(a->px == NULL, "%s: the panorama freed once its strip is made", what);
            continue;
        }
        if (a->w != b->w || a->h != b->h || !same_px(a->px, b->px, (size_t)b->w * (size_t)b->h)) {
            bad++;
            printf("  %s: %s differs (%dx%d, the reference %dx%d)\n", what, k_role[i], (int)a->w, (int)a->h,
                   (int)b->w, (int)b->h);
        }
    }
    CHECK(bad == 0, "%s: the 16 pictures equal the reference (%d differ)", what, bad);
    CHECK(same_px(pmst_art.strip, R.strip, 2u * PMST_PIXELS) && same_px(pmst_art.arrived, R.arrived, PMST_PIXELS),
          "%s: the Intro's strip and arrived panorama equal", what);
    CHECK(pmst_art.panel.w == 256 && pmst_art.panel.h == 128 && same_px(pmst_art.panel.px, R.panel, 256u * 128u),
          "%s: the portrait panel's stone equal", what);
    CHECK(same_px(pmst_art.selection, R.selection, PMST_PIXELS), "%s: the selection stone equal", what);
    CHECK(same_px(pmst_art.clear_order, R.order, 64000u), "%s: the dissolve's order equal", what);
    for (i = 0, bad = 0; i < 8; i++) {
        bad += !same_motion(&pmst_art.motion[i], &R.motion[i]);
    }
    CHECK(bad == 0 && same_motion(&pmst_art.intro_motion, &R.intro), "%s: the 8 Birth masks and the Intro's equal "
          "(%d Birth masks differ)", what, bad);
    for (i = 0, bad = 0; i < PMST_FONTS; i++) {
        bad += !same_font(&pmst_art.font[i], &R.font[i]);
    }
    CHECK(bad == 0, "%s: the four fonts equal (%d differ)", what, bad);
    CHECK(memcmp(pmst_art.credit_font, R.credit_font, sizeof R.credit_font) == 0 &&
              pmst_art.heading_font == R.heading_font,
          "%s: the fonts each text fits equal", what);
    base = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
    pmst_draw_menu_base(base);
    CHECK(same_px(pmst_art.menu_base, base, PMST_PIXELS), "%s: the menu's base made from the prepared art", what);
    host_free(base);
    CHECK(!pmod_img_resident(pmod_startup_image("title")) && !pmod_img_resident(pmod_startup_image("birth-01")) &&
              !pmod_img_resident(pmod_startup_image("intro-panorama")),
          "%s: the decoded originals are not in the pack's cache", what);
    printf("  %s: ready after %d calls\n", what, ticks);
}

/* the notes added since `from`: whether one holds `s` */
static int noted(uint32_t from, const char *s)
{
    const char *t;
    uint32_t n = pmod_pack_notes(&t), i;
    for (i = 0; i < n; i++) {
        if (i >= from && strstr(t, s) != NULL) {
            return 1;
        }
        t += strlen(t) + 1u;
    }
    return 0;
}

/* the real pack (the optional third argument): its startup pictures, atlases and cells (read through the pack,
 * pmod_file_read) as the reference's inputs, the preparation compared on the caller's thread and on the pool alone */
static void real_pack(const char *pack)
{
    char err[200];
    int i, bad = 0;
    if (present_modern_set_pack(pack) != 0 || !pmst_art_available()) {
        CHECK(0, "the real pack %s loaded (%s)", pack, present_modern_reason());
        return;
    }
    for (i = 0; i < PMST_IMGS; i++) {
        host_free(g_img[i].data);
        g_img[i].data = NULL;
        g_img[i].len = 0u;
        if (pmod_file_read(pmod_startup_image(k_role[i]), &g_img[i].data, &g_img[i].len, err, sizeof err) != 0) {
            printf("  the real pack: %s not read (%s)\n", k_role[i], err);
            bad++;
        }
    }
    for (i = 0; i < PMST_FONTS; i++) {
        int32_t cells = -1, fi = pmod_startup_font(pmst_font_px[i], &cells);
        uint8_t *c = NULL;
        host_free(g_atlas[i].data);
        g_atlas[i].data = NULL;
        g_atlas[i].len = 0u;
        bad += pmod_file_read(fi, &g_atlas[i].data, &g_atlas[i].len, err, sizeof err) != 0;
        bad += pmod_file_read(cells, &c, &g_cn[i], err, sizeof err) != 0;
        g_cp[i] = c;
    }
    CHECK(bad == 0, "the real pack's startup files read (%d not)", bad);
    if (bad != 0) {
        return;
    }
    memset(&R, 0, sizeof R);                    /* the synthetic reference left (the test ends) */
    CHECK(ref_make() == 0, "the real pack's reference made");
    pmst_assets_test_bands(0);
    compare("the real pack, the caller's thread");
#ifdef _WIN32
    host_headless_par(8);
    host_headless_par_async(1);
    compare("the real pack, 8 threads, the pool alone");
    host_headless_par_async(0);
    host_headless_par(0);
#endif
}

int main(int argc, char **argv)
{
    char dir[1024], bad[1024], opt[1024];
    const char *t;
    uint32_t n0;
    int i, r, ticks;
    if (argc < 3) {
        printf("usage: test_pmst44 <gamedata> <outdir> [<a Modern pack's directory>]\n");
        return 2;
    }
    for (i = 0; i < PMST_IMGS; i++) {
        g_img[i] = make_png(k_size[i][0], k_size[i][1], i == PMST_IMG_TITLE);
    }
    for (i = 0; i < PMST_FONTS; i++) {
        make_font(i);
        g_cp[i] = (const uint8_t *)g_cells[i];
        g_cn[i] = strlen(g_cells[i]);
    }
    snprintf(dir, sizeof dir, "%s/pmst44-pack", argv[2]);
    snprintf(bad, sizeof bad, "%s/pmst44-bad", argv[2]);
    snprintf(opt, sizeof opt, "%s/pmst44-opt", argv[2]);
    write_pack(dir, -1, -1);
    write_pack(bad, PMST_IMG_TITLE, PMST_IMG_BIRTH + 2);
    write_pack(opt, PMST_IMG_UI_FAME, -1);
    CHECK(ref_make() == 0, "the reference made");

    /* ---- the rounds on the caller's thread ---- */
    CHECK(present_modern_set_pack(dir) == 0 && pmst_art_available(), "the pack loaded (%s)", present_modern_reason());
    pmst_assets_test_bands(1);
    compare("1 band");
    pmst_assets_test_bands(3);
    compare("3 bands");
    pmst_assets_test_bands(800);
    compare("800 bands");
    pmst_assets_test_bands(0);
    compare("the default bands");

    /* ---- failures in the old step order ---- */
    CHECK(present_modern_set_pack(bad) == 0, "the bad pack loaded");
    n0 = pmod_pack_notes(&t);
    r = prepare(&ticks);
    CHECK(r == -1 && pmst_art.ready == -1 && strcmp(pmst_art.why, "startup: the title image cannot be read") == 0,
          "a corrupt title before a missing birth-03: the title's sentence (%d: %s)", r, pmst_art.why);
    CHECK(noted(n0, "file startup/title.png") && noted(n0, "  skipped: ") &&
              noted(n0, "startup: the title image cannot be read") && !noted(n0, "birth-03"),
          "the title's file noted, birth-03 not (as the old steps stopped at the title)");
    CHECK(pmst_art.strip == NULL && pmst_art.img[PMST_IMG_MENU].px == NULL && pmst_art.font[0].alpha == NULL,
          "the failed preparation freed");
    CHECK(present_modern_set_pack(opt) == 0, "the pack with a corrupt fame loaded");
    n0 = pmod_pack_notes(&t);
    r = prepare(&ticks);
    CHECK(r == 1 && pmst_art.img[PMST_IMG_UI_FAME].px == NULL && pmst_art.img[PMST_IMG_UI_SLOTS].px != NULL &&
              pmst_art.img[PMST_IMG_UI_CUSTOM].px != NULL,
          "a corrupt optional fame: the art ready, the Hall of Fame's fallback (%d: %s)", r, pmst_art.why);
    CHECK(noted(n0, "file startup/fame.png") && noted(n0, "startup: the fame image cannot be read") &&
              pmst_art.why[0] == '\0',
          "the fame's file and sentence noted");

#ifdef _WIN32
    /* ---- civ64.exe's pool: 8 threads ---- */
    CHECK(present_modern_set_pack(dir) == 0, "the pack again");
    host_headless_par(8);
    pmst_assets_test_bands(0);
    compare("8 threads, the default bands");
    pmst_assets_test_bands(3);
    compare("8 threads, 3 bands");
    /* each phase on the pool's threads alone (host_par_start), the core's thread polling */
    host_headless_par_async(1);
    pmst_assets_test_bands(0);
    compare("8 threads, the pool alone");
    pmst_assets_test_bands(800);
    compare("8 threads, the pool alone, 800 bands");
    /* a stop after each call (another start's host_par_stop): the calls left out run on the caller's thread */
    g_stop = 1;
    compare("8 threads, the pool alone, stopped each call");
    pmst_assets_test_bands(0);
    compare("8 threads, the pool alone, the default bands, stopped each call");
    g_stop = 0;
    host_headless_par_async(0);
    host_headless_par(0);
#endif

    /* ---- the prewarm's jobs ---- */
    CHECK(present_modern_set_pack(dir) == 0, "the pack for the prewarm");
    {
        int32_t nj = pmod_prewarm_test_inline(), sheet = -1, glyph = -1, water = -1, ring = -1, f90 = -1, j;
        int32_t startup = 0;
        for (j = 0; j < nj; j++) {
            const char *nm = pmod_file_name(pmod_prewarm_test_file(j));
            if (nm == NULL) {
                continue;
            }
            startup += strncmp(nm, "startup/", 8) == 0;
            sheet = strcmp(nm, "terrain/sheet.png") == 0 ? j : sheet;
            glyph = strcmp(nm, "glyphs/system.png") == 0 ? j : glyph;
            water = strcmp(nm, "terrain/water-1.png") == 0 ? j : water;
            ring = strcmp(nm, "style/ring.png") == 0 ? j : ring;
            f90 = strcmp(nm, "style/f90.png") == 0 ? j : f90;
        }
        CHECK(nj > 0 && startup == 0, "the prewarm decodes no startup/ file (%d of %d jobs)", (int)startup, (int)nj);
        CHECK(ring >= 0 && f90 >= 0, "the style picture and font still prewarmed (%d, %d)", (int)ring, (int)f90);
        CHECK(sheet >= 0 && glyph > sheet && water > glyph, "the terrain sheet, the glyph atlases, then the frames "
              "(%d, %d, %d)", (int)sheet, (int)glyph, (int)water);
        CHECK(pmod_prewarm_test_file(nj) == -1 && pmod_prewarm_test_file(-1) == -1, "no job beyond them");
    }
    if (argc > 3) {
        real_pack(argv[3]);
    }
    pmst_art_free();
    present_modern_set_pack(NULL);
    return pdos_check_finish("test_pmst44");
}
