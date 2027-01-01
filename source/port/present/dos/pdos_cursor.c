/*
 * pdos_cursor.c - the DOS pointer (pdos_cursor.h; extension D4a; ext-d1-draft-B.md 6.7; its size since
 * extension UX1).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_compose.h"
#include "pdos_cursor.h"
#include "pdos_obs44.h"                       /* MODERN-44: the switch, the verify mode and its note */
#include "pdos_pal.h"
#include "pdos_shapes.h"

#define ICON_TORCH 7        /* D4CE[7] (R:0403:10AB), the same pixels as TORCH 0 (E.9.2) */
#define ICON_GO 2           /* D4CE[2] */

static int g_id;                    /* the core's cursor id; 0: none set */
static int g_hidden_rule;
static PdosCursorImg g_img;
static int g_have;                  /* g_img is a pointer of ours (not NULL-current) */
static uint32_t *g_buf;
static size_t g_cap;                /* pixels the buffer holds */
static uint32_t g_gen;
static int g_last_kind;
static int g_last_hidden;
static int16_t g_last_w, g_last_h;
/* MODERN-37: the inputs of the last image built (the DAC's registers, the shape and its pixels): the same inputs build
 * the same pixels, so pdos_cursor_update, called after every probe and event, skips the conversion when nothing
 * changed (at 1:1 a scroll's 150,000 probes spent about 7 % of its time there) */
static int g_c_valid;
static uint8_t g_c_dac[256][3];
static const PdosShape *g_c_sh;
static uint16_t g_c_w, g_c_h;
static uint8_t *g_c_px;
static size_t g_c_cap;
/* MODERN-44 (audit F5): the generations those inputs were read at: the shapes' (pdos_shapes_gen), the machine whose
 * DAC was read, its DAC's gen and the DAC write serial (pdos_dac_serial).  All equal: no shape pixel and no register of
 * that DAC changed since (pdos_shapes.h, pdos_pal.h: every product write bumps them), so the comparisons below would
 * find the same inputs; the key decides without them.  Any one different: the comparisons decide, as in MODERN-37 */
static const PdosMach *g_c_mach;
static uint32_t g_c_dgen, g_c_serial, g_c_sgen;

void pdos_cursor_reset(void)
{
    if (g_buf != NULL) {
        host_free(g_buf);
    }
    if (g_c_px != NULL) {
        host_free(g_c_px);
    }
    g_c_px = NULL;
    g_c_cap = 0u;
    g_c_valid = 0;
    g_c_sh = NULL;
    g_c_w = 0u;
    g_c_h = 0u;
    g_c_mach = NULL;                          /* MODERN-44 */
    g_c_dgen = 0u;
    g_c_serial = 0u;
    g_c_sgen = 0u;
    g_buf = NULL;
    g_cap = 0u;
    g_id = 0;
    g_hidden_rule = 0;
    memset(&g_img, 0, sizeof g_img);
    g_have = 0;
    g_gen = 0u;
    g_last_kind = 0;
    g_last_hidden = 0;
    g_last_w = 0;
    g_last_h = 0;
}

void pdos_cursor_set_id(int id)
{
    g_id = id;
}

void pdos_cursor_set_hidden_rule(int hidden)
{
    g_hidden_rule = hidden != 0;
}

/* the DOS pointer for a Windows cursor id: 0 hidden, 1 the torch, 2 the GO arrow, 3 none of its own */
static int pointer_for(int id)
{
    if (g_hidden_rule) {
        return 0;                                    /* C's rule first: it overrides every row */
    }
    if (id == PDOS_CUR_MOVIE || id == PDOS_CUR_BUSY) {
        return 0;                                    /* C4; C5: Choice B5 hides the busy pointer */
    }
    if (id == PDOS_CUR_GOTO) {
        return 2;                                    /* C6 */
    }
    if (id >= PDOS_CUR_SCROLL_FIRST && id <= PDOS_CUR_SCROLL_LAST) {
        return 3;                                    /* C9..C16: the game's cursor */
    }
    return 1;                                        /* C2, C3, C7 and any other: the torch */
}

void pdos_cursor_update(void)
{
    int kind = pdos_compose_kind();
    int which = pointer_for(g_id);
    int hidden = which == 0;
    const PdosShape *sh = NULL;
    int16_t w = 0, h = 0;
    uint32_t changed = 0u;
    if (which == 3) {
        if (g_have || g_last_kind != kind) {
            g_have = 0;
            g_gen++;
        }
        g_last_kind = kind;
        return;
    }
    if (which == 1) {
        sh = pdos_shape(PDOS_SH_ICON, ICON_TORCH);
    } else if (which == 2) {
        sh = pdos_shape(PDOS_SH_ICON, ICON_GO);
    }
    if (!hidden && (sh == NULL || sh->px == NULL || sh->w == 0u || sh->h == 0u)) {
        hidden = 1;                                  /* the shape is not available: no pointer */
    }
    if (!hidden) {
        /* the shape's own pixels on either frame (UX1): the back end's whole factor, never this
         * image, sets the displayed size */
        const PdosMach *m = kind == PDOS_FRAME_A ? pdos_ma() : pdos_mn();
        uint8_t tab[768];
        size_t need = (size_t)sh->w * (size_t)sh->h;
        int32_t x, y;
        /* MODERN-37: the inputs of the image g_buf holds: the loop below would find no pixel changed */
        int base = g_have && g_c_valid && g_c_sh == sh && g_c_w == sh->w && g_c_h == sh->h && need <= g_c_cap;
        /* MODERN-44: the generation key; in the verify mode the comparisons run anyway and decide */
        int key = PDOS_OBS44 && base && g_c_mach == m && g_c_dgen == m->dac.gen && g_c_serial == pdos_dac_serial() &&
                  g_c_sgen == pdos_shapes_gen();
        int same = key && !pdos_obs44_verify();
        if (!same) {
            same = base && memcmp(g_c_dac, m->dac.v, sizeof g_c_dac) == 0 && memcmp(g_c_px, sh->px, need) == 0;
            if (key) {
                pdos_obs44_note_cursor(!same);
            }
        }
        if (!same) {
            pdos_dac_to_rgb8(&m->dac, tab);
            if (need > g_cap) {
                if (g_buf != NULL) {
                    host_free(g_buf);
                }
                g_buf = (uint32_t *)host_alloc(need * sizeof(uint32_t));
                g_cap = need;
            }
        }
        w = (int16_t)sh->w;
        h = (int16_t)sh->h;
        for (y = 0; y < h && !same; y++) {
            for (x = 0; x < w; x++) {
                uint8_t idx = sh->px[(size_t)y * sh->w + (size_t)x];
                uint32_t px = idx == 0u ? 0u
                                        : (0xFF000000u | ((uint32_t)tab[3u * idx] << 16) |
                                           ((uint32_t)tab[3u * idx + 1u] << 8) | tab[3u * idx + 2u]);
                if (g_buf[(size_t)y * (size_t)w + (size_t)x] != px || !g_have) {
                    changed = 1u;
                }
                g_buf[(size_t)y * (size_t)w + (size_t)x] = px;
            }
        }
        if (!same) {
            if (need > g_c_cap) {
                if (g_c_px != NULL) {
                    host_free(g_c_px);
                }
                g_c_px = (uint8_t *)host_alloc(need);
                g_c_cap = need;
            }
            memcpy(g_c_px, sh->px, need);
            memcpy(g_c_dac, m->dac.v, sizeof g_c_dac);
            g_c_sh = sh;
            g_c_w = sh->w;
            g_c_h = sh->h;
            g_c_valid = 1;
        }
        if (!key) {
            g_c_mach = m;                     /* MODERN-44: the key of these inputs (equal ones keep theirs) */
            g_c_dgen = m->dac.gen;
            g_c_serial = pdos_dac_serial();
            g_c_sgen = pdos_shapes_gen();
        }
    }
    if (hidden != g_last_hidden || kind != g_last_kind || w != g_last_w || h != g_last_h || !g_have) {
        changed = 1u;
    }
    if (changed) {
        g_gen++;
    }
    g_have = 1;
    g_last_hidden = hidden;
    g_last_kind = kind;
    g_last_w = w;
    g_last_h = h;
    g_img.hidden = hidden;
    g_img.w = w;
    g_img.h = h;
    g_img.hx = (int16_t)PDOS_POINTER_HOT_X;    /* the back end scales it with the image */
    g_img.hy = (int16_t)PDOS_POINTER_HOT_Y;
    g_img.argb = hidden ? NULL : g_buf;
    g_img.gen = g_gen;
}

const PdosCursorImg *pdos_cursor_current(void)
{
    if (!g_have) {
        return NULL;
    }
    g_img.gen = g_gen;
    return &g_img;
}
