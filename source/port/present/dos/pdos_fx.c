/*
 * pdos_fx.c - TX effects of the DOS N scenes after Birth (extension D5d; pdos_fx.h; draft C C.9, draft B 9.3).
 * Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_common.h"
#include "pdos_fx.h"
#include "pdos_pal.h"                /* extension D7a: the fade arithmetic */
#include "pdos_tl.h"                 /* extension D7a: PdosLogStep */

#define BLINK_PERIOD (PDOS_FX_BLINK_ON + PDOS_FX_BLINK_OFF)
#define FX_NAME 24                  /* an effect name's bytes kept, NUL included */

/* ---- the text-entry cursor ---------------------------------------------------------------------------------- */
void pdos_blink_restart(PdosBlink *b, uint64_t t_us)
{
    b->grid.t0_us = t_us;
    b->started = 1u;
}

int pdos_blink_on(const PdosBlink *b, uint64_t t_us)
{
    if (!b->started || t_us < b->grid.t0_us) {
        return 0;
    }
    return (pdos_frames_done(&b->grid, t_us) % BLINK_PERIOD) < PDOS_FX_BLINK_ON;
}

uint64_t pdos_blink_next(const PdosBlink *b, uint64_t t_us)
{
    uint32_t f;
    uint32_t p;
    if (!b->started) {
        return PDOS_NONE;
    }
    if (t_us < b->grid.t0_us) {
        return b->grid.t0_us;
    }
    f = pdos_frames_done(&b->grid, t_us);
    p = f % BLINK_PERIOD;
    return pdos_frame_us(&b->grid, f + (p < PDOS_FX_BLINK_ON ? PDOS_FX_BLINK_ON - p : BLINK_PERIOD - p));
}

/* ---- effect instances (Choice B11) ---------------------------------------------------------------------------- */
typedef struct Effect {
    char name[FX_NAME];
    uint32_t count;
} Effect;

static Effect g_fx[PDOS_FX_EFFECTS];
static int g_nfx;
static void ret_reset(void);         /* extension D7a */

void pdos_fx_reset(void)
{
    memset(g_fx, 0, sizeof g_fx);
    g_nfx = 0;
    ret_reset();                                    /* extension D7a: no exit pending, no fade (the log kept) */
}

static Effect *find(const char *effect, int add)
{
    int i;
    size_t n = strlen(effect);
    if (n >= FX_NAME) {
        n = FX_NAME - 1u;
    }
    for (i = 0; i < g_nfx; i++) {
        if (strncmp(g_fx[i].name, effect, n) == 0 && g_fx[i].name[n] == '\0') {
            return &g_fx[i];
        }
    }
    if (!add) {
        return NULL;
    }
    if (g_nfx >= PDOS_FX_EFFECTS) {
        pdos_diag_note(PDOS_DIAG_SEQ);           /* more effect names than counted: the last one is shared */
        return &g_fx[PDOS_FX_EFFECTS - 1];
    }
    memcpy(g_fx[g_nfx].name, effect, n);
    g_fx[g_nfx].name[n] = '\0';
    g_fx[g_nfx].count = 0u;
    return &g_fx[g_nfx++];
}

uint32_t pdos_fx_start(const char *effect)
{
    Effect *e = find(effect, 1);
    return e->count++;
}

void pdos_fx_rand(PdosRand *r, const char *effect, uint32_t ordinal)
{
    pdos_srand(r, pdos_effect_seed(effect, ordinal));
}

uint32_t pdos_fx_count(const char *effect)
{
    const Effect *e = find(effect, 0);
    return e != NULL ? e->count : 0u;
}

/* ---- extension D7a: the return to the map (decision 3) ---------------------------------------------------------- */
static struct {
    int pending1;                    /* the named exit kind + 1, 0 none */
    uint8_t active;
    PdosGrid grid;                   /* t0: the trigger */
    uint32_t frames;                 /* F = 30 */
    uint32_t done;                   /* the last frame written (0: the start only) */
    PdosDac start;                   /* DGROUP:BD06's role (R:0000:0554) */
    PdosDac target;                  /* DGROUP:BA06's role: the play palette (DGROUP:C5BE, R:0238:1C7F) */
} g_ret;
static PdosFxReturnDiag g_rd;
static void (*g_rlog)(void *ctx, const struct PdosLogStep *s);
static void *g_rlog_ctx;

static void ret_reset(void)
{
    memset(&g_ret, 0, sizeof g_ret);
    memset(&g_rd, 0, sizeof g_rd);
}

static void ret_log(const char *op, const char *dos, uint32_t frame, uint64_t t_us, int32_t arg)
{
    PdosLogStep s;
    if (g_rlog == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_FX_FADE; /* C.9's TX effect (its own grid), as Customize World's fades */
    s.frame = frame;
    s.us = t_us;
    s.arg = arg;
    g_rlog(g_rlog_ctx, &s);
}

void pdos_fx_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_rlog = fn;
    g_rlog_ctx = ctx;
}

void pdos_fx_exit_set(int kind)
{
    g_ret.pending1 = 1 + ((kind == PDOS_EXIT_1B44 || kind == PDOS_EXIT_1BEB) ? kind : PDOS_EXIT_NONE);
}

int pdos_fx_exit_pending(void)
{
    return g_ret.pending1 - 1;
}

int pdos_fx_return_active(void)
{
    return g_ret.active;
}

const PdosFxReturnDiag *pdos_fx_return_diag(void)
{
    return &g_rd;
}

uint64_t pdos_fx_return_end_us(void)
{
    return g_ret.active ? pdos_frame_us(&g_ret.grid, g_ret.frames) : 0u;
}

void pdos_fx_return_abandon(PdosDac *dac, uint64_t t_us)
{
    if (!g_ret.active) {
        return;
    }
    pdos_dac_copy_range(dac, &g_ret.target, 0, 255);
    g_ret.active = 0u;
    g_rd.abandoned++;
    ret_log("return_fade_abandon", "R:0000:04AA", g_ret.done, t_us, (int32_t)g_ret.done);
}

int pdos_fx_return(PdosDac *dac, const PdosDac *scene_dac, uint64_t t_us)
{
    int kind = g_ret.pending1 - 1;
    static const char *const dos[3] = {"R:0866:25D7", "R:0238:1B44", "R:0238:1BEB"};
    if (kind < 0) {
        return -1;                                   /* no N scene ended: another dialog's return */
    }
    g_ret.pending1 = 0;
    pdos_fx_return_abandon(dac, t_us);               /* a fade still running ends first */
    g_rd.taken[kind]++;
    ret_log("return", dos[kind], 0u, t_us, kind);
    if (kind == PDOS_EXIT_NONE) {
        return kind;
    }
    g_ret.target = *dac;                             /* the play palette the trigger set (pdos_play_back) */
    if (kind == PDOS_EXIT_1B44) {
        pdos_dac_fill(&g_ret.start, 0, 0, 0);        /* where R:0238:1B66's fade to black ends (abandoned, C.9) */
    } else {
        g_ret.start = scene_dac != NULL ? *scene_dac : *dac;
    }
    g_ret.grid.t0_us = t_us;
    g_ret.frames = pdos_fade_frames(PDOS_FX_RETURN_STEPS);
    g_ret.done = 0u;
    g_ret.active = 1u;
    pdos_dac_copy_range(dac, &g_ret.start, 0, 255);  /* the instant of the call: the start (R:0000:0554) */
    return kind;
}

int pdos_fx_return_run(PdosDac *dac, uint64_t t_us)
{
    uint32_t f;
    if (!g_ret.active) {
        return 0;
    }
    f = pdos_frames_done(&g_ret.grid, t_us);
    if (f > g_ret.frames) {
        f = g_ret.frames;
    }
    if (f > g_ret.done) {
        /* frame j writes the whole DAC from the same start and target: only the last frame run matters (C.5.4);
           frame F's weight is 65535, which gives the target exactly */
        pdos_fade_step(dac, &g_ret.start, &g_ret.target, pdos_fade_weight(f, g_ret.frames));
        g_ret.done = f;
    }
    if (g_ret.done >= g_ret.frames) {
        g_ret.active = 0u;
        g_rd.ended++;
        ret_log("return_fade_end", "R:0238:1C86", g_ret.frames, pdos_frame_us(&g_ret.grid, g_ret.frames),
                (int32_t)g_ret.frames);
        return 0;
    }
    return 1;
}
/* ---- end of extension D7a ---- */
