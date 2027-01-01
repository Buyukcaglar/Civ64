/*
 * pmst_text.c - the Modern startup screens' type (MODERN-16; pmst_int.h).
 *
 * Civ1RE draws with the system's Georgia through GDI (CreateFontW(-h, ..., ANTIALIASED_QUALITY, "Georgia") and
 * DrawTextW); civ64's presentation is portable, so gen/modern/make_startup.py drew each character once with those
 * same GDI calls into the pack's atlases (one per height), and this module lays the text out as DrawText does:
 * single lines or word-broken lines of the font's height (tmHeight), each the sum of its characters' advances (no
 * kerning), left, centred or right, top or vertically centred (DT_SINGLELINE | DT_VCENTER), clipped to the
 * rectangle (no DT_NOCLIP).  The coverage blends the colour over the pixels.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "json.h"
#include "modern/pmst_int.h"

const int32_t pmst_font_px[PMST_FONTS] = {58, 38, 32, 24};

void pmst_font_free(PmstFont *f)
{
    if (f->alpha != NULL) {
        host_free(f->alpha);
    }
    if (f->g != NULL) {
        host_free(f->g);
    }
    memset(f, 0, sizeof *f);
}

int pmst_font_load(PmstFont *f, const uint32_t *argb, int32_t w, int32_t h, const uint8_t *json, size_t n)
{
    JsonDoc d;
    char err[96];
    const JsonNode *root, *gl, *v;
    size_t i;
    int32_t k = 0;
    memset(f, 0, sizeof *f);
    if (argb == NULL || w < 1 || h < 1 || json_parse(&d, json, n, err, sizeof err) != 0) {
        return -1;
    }
    root = json_root(&d);
    gl = json_get(&d, root, "glyphs");
    f->px = (int32_t)json_num(json_get(&d, root, "px"), 0.0);
    f->height = (int32_t)json_num(json_get(&d, root, "height"), 0.0);
    f->ascent = (int32_t)json_num(json_get(&d, root, "ascent"), 0.0);
    if (gl == NULL || gl->n == 0u || f->height < 1) {
        json_free(&d);
        return -1;
    }
    f->g = (PmstGlyph *)host_alloc((size_t)gl->n * sizeof *f->g);
    for (v = json_first(&d, gl); v != NULL; v = json_next(&d, v)) {
        PmstGlyph g;
        double c[8];
        int j;
        for (j = 0; j < 8; j++) {
            c[j] = json_num(json_at(&d, v, (uint32_t)j), -1.0);
        }
        if (c[0] < 0.0 || c[1] < 0.0 || c[2] < 0.0 || c[3] < 0.0 || c[4] < 0.0 || c[1] + c[3] > w ||
            c[2] + c[4] > h) {
            continue;                   /* a cell outside the atlas: the character is not drawn */
        }
        g.cp = (uint32_t)c[0];
        g.x = (int16_t)c[1];
        g.y = (int16_t)c[2];
        g.w = (int16_t)c[3];
        g.h = (int16_t)c[4];
        g.ox = (int16_t)c[5];
        g.oy = (int16_t)c[6];
        g.adv = (int16_t)c[7];
        /* sorted by code point (make_startup.py writes them so; an out-of-order cell is put in place) */
        for (j = k; j > 0 && f->g[j - 1].cp > g.cp; j--) {
            f->g[j] = f->g[j - 1];
        }
        f->g[j] = g;
        k++;
    }
    json_free(&d);
    f->ng = k;
    f->aw = w;
    f->ah = h;
    f->alpha = (uint8_t *)host_alloc((size_t)w * (size_t)h);
    for (i = 0; i < (size_t)w * (size_t)h; i++) {
        f->alpha[i] = (uint8_t)(argb[i] >> 24);
    }
    return k > 0 ? 0 : -1;
}

const PmstGlyph *pmst_glyph(const PmstFont *f, uint32_t cp)
{
    int32_t lo = 0, hi = f->ng - 1;
    while (lo <= hi) {
        int32_t m = (lo + hi) / 2;
        if (f->g[m].cp == cp) {
            return &f->g[m];
        }
        if (f->g[m].cp < cp) {
            lo = m + 1;
        } else {
            hi = m - 1;
        }
    }
    return NULL;
}

/* ---- code points ----------------------------------------------------------------------------------------------- */
size_t pmst_utf8(const char *s, uint32_t *out, size_t max)
{
    const uint8_t *p = (const uint8_t *)s;
    size_t n = 0;
    while (*p != 0u && n < max) {
        uint32_t c = *p++;
        int more = c >= 0xF0u ? 3 : c >= 0xE0u ? 2 : c >= 0xC0u ? 1 : 0;
        if (more) {
            c &= 0x3Fu >> more;
        }
        while (more-- > 0 && (*p & 0xC0u) == 0x80u) {
            c = (c << 6) | (*p++ & 0x3Fu);
        }
        out[n++] = c;
    }
    return n;
}

static const uint16_t k_1252[32] = {
    0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E,
    0x0178};

size_t pmst_cp1252(const uint8_t *s, size_t n, uint32_t *out, size_t max)
{
    size_t i, k = 0;
    for (i = 0; i < n && k < max; i++) {
        uint32_t c = s[i];
        if (c >= 0x80u && c < 0xA0u) {
            c = k_1252[c - 0x80u] != 0u ? k_1252[c - 0x80u] : '?';
        }
        out[k++] = c;
    }
    return k;
}

static const uint16_t k_mac[128] = {
    0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1, 0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7,
    0x00E9, 0x00E8, 0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3, 0x00F2, 0x00F4, 0x00F6, 0x00F5,
    0x00FA, 0x00F9, 0x00FB, 0x00FC, 0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF, 0x00AE, 0x00A9,
    0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8, 0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211,
    0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8, 0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248,
    0x2206, 0x00AB, 0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153, 0x2013, 0x2014, 0x201C, 0x201D,
    0x2018, 0x2019, 0x00F7, 0x25CA, 0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02, 0x2021, 0x00B7,
    0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1, 0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,
    0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC, 0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD,
    0x02DB, 0x02C7};

/* Civ1RE reads its semantic strings as Mac Roman (MultiByteToWideChar(10000)): the Birth's captions (STR# 139) */
size_t pmst_macroman(const uint8_t *s, size_t n, uint32_t *out, size_t max)
{
    size_t i, k = 0;
    for (i = 0; i < n && k < max; i++) {
        out[k++] = s[i] < 0x80u ? s[i] : k_mac[s[i] - 0x80u];
    }
    return k;
}

/* ---- layout ---------------------------------------------------------------------------------------------------- */
static int32_t adv(const PmstFont *f, uint32_t cp)
{
    const PmstGlyph *g = pmst_glyph(f, cp);
    return g != NULL ? g->adv : 0;
}

int32_t pmst_text_width(const PmstFont *f, const uint32_t *cp, size_t n)
{
    int32_t w = 0;
    size_t i;
    for (i = 0; i < n; i++) {
        w += adv(f, cp[i] == '\n' || cp[i] == '\r' ? ' ' : cp[i]);
    }
    return w;
}

typedef struct Line {
    size_t a, b;                        /* the line's characters [a, b) */
    int32_t w;
} Line;
#define LINES_MAX 64

/* DrawText's lines: single, or broken at '\n' and, with PMST_WORDBREAK, before the word that passes the width (a
 * word wider than the width stands alone); the blanks where a line breaks are not drawn */
static int lines_of(const PmstFont *f, const uint32_t *cp, size_t n, int32_t width, unsigned flags, Line *ln)
{
    int k = 0;
    size_t i = 0;
    if (flags & PMST_SINGLE) {
        ln[0].a = 0;
        ln[0].b = n;
        ln[0].w = pmst_text_width(f, cp, n);
        return 1;
    }
    while (k < LINES_MAX) {
        size_t a = i, end = i, last_break = (size_t)-1;
        int32_t w = 0;
        while (end < n && cp[end] != '\n') {
            int32_t cw = adv(f, cp[end] == '\r' ? ' ' : cp[end]);
            if ((flags & PMST_WORDBREAK) && cp[end] == ' ') {
                last_break = end;
            }
            if ((flags & PMST_WORDBREAK) && w + cw > width && cp[end] != ' ' && last_break != (size_t)-1) {
                break;
            }
            w += cw;
            end++;
        }
        if (end < n && cp[end] != '\n' && last_break != (size_t)-1) {
            /* broken at the last blank: the blanks there are dropped */
            size_t b = last_break;
            while (b > a && cp[b - 1] == ' ') {
                b--;
            }
            ln[k].a = a;
            ln[k].b = b;
            ln[k].w = pmst_text_width(f, cp + a, b - a);
            k++;
            i = last_break;
            while (i < n && cp[i] == ' ') {
                i++;
            }
            continue;
        }
        {
            size_t b = end;
            while (b > a && (cp[b - 1] == ' ' || cp[b - 1] == '\r')) {
                b--;
            }
            ln[k].a = a;
            ln[k].b = b;
            ln[k].w = pmst_text_width(f, cp + a, b - a);
            k++;
        }
        if (end >= n) {
            break;
        }
        i = end + 1;                    /* past the '\n' */
    }
    return k;
}

int32_t pmst_text_measure(const PmstFont *f, const uint32_t *cp, size_t n, int32_t width, unsigned flags,
                          int32_t *widest)
{
    Line ln[LINES_MAX];
    int k = lines_of(f, cp, n, width, flags, ln), i;
    int32_t m = 0;
    for (i = 0; i < k; i++) {
        if (ln[i].w > m) {
            m = ln[i].w;
        }
    }
    if (widest != NULL) {
        *widest = m;
    }
    return k * f->height;
}

static void glyph_draw(uint32_t *px, PmstRect clip, const PmstFont *f, const PmstGlyph *g, int32_t x, int32_t y,
                       uint32_t colour)
{
    int32_t gx, gy;
    uint32_t cr = (colour >> 16) & 255u, cg = (colour >> 8) & 255u, cb = colour & 255u;
    for (gy = 0; gy < g->h; gy++) {
        int32_t sy = y + g->oy + gy;
        const uint8_t *a = f->alpha + (size_t)(g->y + gy) * (size_t)f->aw + (size_t)g->x;
        if (sy < clip.t || sy >= clip.b) {
            continue;
        }
        for (gx = 0; gx < g->w; gx++) {
            int32_t sx = x + g->ox + gx;
            unsigned k = a[gx];
            uint32_t *d;
            if (k == 0u || sx < clip.l || sx >= clip.r) {
                continue;
            }
            d = px + (size_t)sy * PMST_W + (size_t)sx;
            if (k == 255u) {
                *d = colour & 0xFFFFFFu;
            } else {
                unsigned m = 255u - k;
                *d = ((((*d >> 16) & 255u) * m + cr * k) / 255u << 16) |
                     ((((*d >> 8) & 255u) * m + cg * k) / 255u << 8) | (((*d & 255u) * m + cb * k) / 255u);
            }
        }
    }
}

void pmst_text_draw(uint32_t *px, PmstRect clip, const PmstFont *f, PmstRect r, const uint32_t *cp, size_t n,
                    uint32_t colour, unsigned flags)
{
    Line ln[LINES_MAX];
    int k, i;
    int32_t y;
    if (f == NULL || f->ng == 0 || n == 0u) {
        return;
    }
    /* DrawText clips to its rectangle */
    if (clip.l < r.l) clip.l = r.l;
    if (clip.t < r.t) clip.t = r.t;
    if (clip.r > r.r) clip.r = r.r;
    if (clip.b > r.b) clip.b = r.b;
    if (clip.l < 0) clip.l = 0;
    if (clip.t < 0) clip.t = 0;
    if (clip.r > PMST_W) clip.r = PMST_W;
    if (clip.b > PMST_H) clip.b = PMST_H;
    if (clip.l >= clip.r || clip.t >= clip.b) {
        return;
    }
    k = lines_of(f, cp, n, r.r - r.l, flags, ln);
    y = r.t;
    if ((flags & PMST_SINGLE) && (flags & PMST_VCENTER)) {
        y = r.t + (r.b - r.t - f->height) / 2;
    }
    for (i = 0; i < k; i++, y += f->height) {
        int32_t x = (flags & PMST_CENTER) ? r.l + (r.r - r.l - ln[i].w) / 2 :
                    (flags & PMST_RIGHT) ? r.r - ln[i].w : r.l;
        size_t j;
        for (j = ln[i].a; j < ln[i].b; j++) {
            uint32_t c = cp[j] == '\n' || cp[j] == '\r' ? ' ' : cp[j];
            const PmstGlyph *g = pmst_glyph(f, c);
            if (g == NULL) {
                continue;
            }
            if (g->w > 0) {
                glyph_draw(px, clip, f, g, x, y, colour);
            }
            x += g->adv;
        }
    }
}
