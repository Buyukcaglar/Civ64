/*
 * psnes_zoom.c - the SNES graphics' world for the map's zoom levels out (psnes_zoom.h; docs/snes-graphics-record.md
 * 15).
 *
 * As G_win (map/pmap_world.c): one PsnesSq per square holds the inputs last drawn (psnes_map_sq of the snapshot); an
 * update, when the snapshot's generation or its viewer mask changed, draws again the squares whose inputs changed,
 * then every city name whose pixels meet a drawn square, clipped to it, and damages the layer there.  The names are
 * the play frame's: every city the squares show, under its square at (32 x + 16 - 4 n, 32 y + 34), 8 pixels a
 * character, in row-major order, wrapping east-west; a name added, removed or moved draws the squares under its old
 * and new pixels again.  The active unit's blink and a move's slide are the client mirror's only (in view).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "map/pmap.h"
#include "psnes_play.h"
#include "psnes_zoom.h"

#define COLS 80
#define ROWS 50
#define SQ 32                           /* a square: world pixels */

static uint8_t *g_px;                   /* PMAP_WORLD_W x PMAP_WORLD_H indices */

#if CIV_OBSERVER
#define LABELS 128
#define DAMAGE_ALL_AT 512               /* more squares drawn: the whole layer again (G_win's rule) */

typedef struct Label {
    int16_t col, row;                   /* the city's square */
    int32_t l, t, r, b;                 /* its pixels, world, unwrapped */
    char name[33];
} Label;

static struct {
    int valid;
    uint32_t gen;                       /* the snapshot drawn */
    int16_t mask;                       /* with this viewer mask */
    int nlab;
    PsnesSq sq[COLS * ROWS];
    Label lab[LABELS];
} g;
static PsnesSq g_new[COLS * ROWS];
static Label g_lnew[LABELS];
static uint8_t g_dirty[COLS * ROWS];

static int32_t fdiv(int32_t n, int32_t d)
{
    return n >= 0 ? n / d : -((d - 1 - n) / d);
}

static void mark(int32_t x, int32_t y)
{
    if (y >= 0 && y < ROWS) g_dirty[y * COLS + ((x % COLS) + COLS) % COLS] = 1u;
}

/* every square a name's pixels touch */
static void mark_label(const Label *l)
{
    int32_t c, r;
    for (r = fdiv(l->t, SQ); r <= fdiv(l->b - 1, SQ); r++)
        for (c = fdiv(l->l, SQ); c <= fdiv(l->r - 1, SQ); c++) mark(c, r);
}

static int same_label(const Label *a, const Label *b)
{
    return a->col == b->col && a->row == b->row && strcmp(a->name, b->name) == 0;
}

int psnes_zoom_update(const PsnesMapArt *a, const uint8_t *rom, const PmapSrc *s)
{
    int all, n = 0, nl = 0, i, j;
    int32_t x, y;
    if (a == NULL || rom == NULL || s == NULL || s->gen == 0u) return 0;
    if (g_px == NULL) {
        g_px = (uint8_t *)host_alloc((size_t)PMAP_WORLD_W * PMAP_WORLD_H);
        if (g_px == NULL) return -1;
        memset(g_px, (int)PSNES_IX_BLACK, (size_t)PMAP_WORLD_W * PMAP_WORLD_H);
        g.valid = 0;
    }
    if (g.valid && g.gen == s->gen && g.mask == s->viewer_mask) return 0;
    all = !g.valid;
    memset(g_dirty, 0, sizeof g_dirty);
    for (y = 0; y < ROWS; y++)
        for (x = 0; x < COLS; x++) {
            PsnesSq *q = &g_new[y * COLS + x];
            psnes_map_sq(q, s, x, y);
            if (all || memcmp(q, &g.sq[y * COLS + x], sizeof *q) != 0) g_dirty[y * COLS + x] = 1u;
            if (q->city && q->ci >= 0 && nl < LABELS) {
                Label *l = &g_lnew[nl++];
                size_t len;
                memset(l, 0, sizeof *l);
                l->col = (int16_t)x;
                l->row = (int16_t)y;
                strncpy(l->name, s->name(s, s->city(s, q->ci)[0x16]), 32);
                len = strlen(l->name);
                l->l = SQ * x + SQ / 2 - (int32_t)(4u * len);
                l->t = SQ * y + SQ + 2;
                l->r = l->l + (int32_t)(8u * len);
                l->b = l->t + 16;
            }
        }
    for (i = 0; !all && (i < nl || i < g.nlab); i++) {
        if (i < nl) {
            for (j = 0; j < g.nlab && !same_label(&g_lnew[i], &g.lab[j]); j++) {
            }
            if (j == g.nlab) mark_label(&g_lnew[i]);
        }
        if (i < g.nlab) {
            for (j = 0; j < nl && !same_label(&g.lab[i], &g_lnew[j]); j++) {
            }
            if (j == nl) mark_label(&g.lab[i]);
        }
    }
    if (all) memset(g_dirty, 1, sizeof g_dirty);
    memcpy(g.sq, g_new, sizeof g.sq);
    memcpy(g.lab, g_lnew, (size_t)nl * sizeof g.lab[0]);
    g.nlab = nl;
    for (y = 0; y < ROWS; y++)
        for (x = 0; x < COLS; x++) {
            uint8_t idx[PSNES_SQ * PSNES_SQ];
            PresentRect cell;
            int32_t r, c;
            if (!g_dirty[y * COLS + x]) continue;
            n++;
            psnes_map_draw(a, &g.sq[y * COLS + x], 1, idx);
            for (r = 0; r < SQ; r++) {
                uint8_t *dst = g_px + (size_t)(SQ * y + r) * PMAP_WORLD_W + (size_t)(SQ * x);
                const uint8_t *row = idx + (r >> 1) * PSNES_SQ;
                for (c = 0; c < SQ; c++) dst[c] = row[c >> 1];
            }
            cell.l = SQ * x;
            cell.t = SQ * y;
            cell.r = cell.l + SQ;
            cell.b = cell.t + SQ;
            for (i = 0; i < g.nlab; i++) {
                const Label *l = &g.lab[i];
                int k;
                if (l->b <= cell.t || l->t >= cell.b) continue;
                for (k = -1; k <= 1; k++) {     /* the copy of the name that meets the square */
                    int32_t sh = k * PMAP_WORLD_W;
                    if (l->l + sh < cell.r && l->r + sh > cell.l)
                        psnes_text_ix(rom, l->name, l->l + sh, l->t, g_px, PMAP_WORLD_W, &cell);
                }
            }
        }
    g.valid = 1;
    g.gen = s->gen;
    g.mask = s->viewer_mask;
    if (n > DAMAGE_ALL_AT) {
        pmap_snes_damage(0, 0, PMAP_WORLD_W, PMAP_WORLD_H, 1);
    } else {
        for (y = 0; y < ROWS; y++)
            for (x = 0; x < COLS; x++)
                if (g_dirty[y * COLS + x]) pmap_snes_damage(SQ * x, SQ * y, SQ * x + SQ, SQ * y + SQ, 1);
    }
    return n;
}
#endif

const uint8_t *psnes_zoom_world(void)
{
#if CIV_OBSERVER
    return g_px != NULL && g.valid ? g_px : NULL;
#else
    return NULL;
#endif
}

void psnes_zoom_free(void)
{
    if (g_px != NULL) host_free(g_px);
    g_px = NULL;
#if CIV_OBSERVER
    memset(&g, 0, sizeof g);
#endif
}
