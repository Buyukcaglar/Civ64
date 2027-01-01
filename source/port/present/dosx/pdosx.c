/*
 * pdosx.c - MODERN-52: the DOS profile as three driver instances (pdosx_api.h; docs/dos-gfx-ega-record.md 14).
 * pdosx_profile is what the present layer registers for the DOS profile: the observer's events, probes, core
 * presents and the ticks go to every instance in use, in the order 0, 1, 2 (each keeps its own state, as the
 * profiles do among themselves); the picture, the pointer, the input frame and the layout's questions are the
 * selected instance's.  A select changes nothing in the instances: it only chooses whose picture is shown, so the
 * game's model and random numbers are untouched (GFX-008/009); the next frame is given with the whole picture as
 * its damage and the pointer as changed.
 */
#include "pdosx_api.h"

#include "dos/pdos_inst.h"
#include "pdosx_bsync.h"

static const PdosxApi *const g_api[PDOSX_INSTANCES] = {&pdosx_api0, &pdosx_api1, &pdosx_api2};
static unsigned g_mask = 1u;                   /* bit i: instance i in use */
static int g_sel;                              /* the selected instance */
static int g_fresh_frame, g_fresh_cursor;      /* after a select: the whole frame, the pointer changed */
static int g_bound;                            /* the map layer's instance */
const PdosxApi *pdosx_cur = &pdosx_api0;
const PdosxApi *pdosx_map = &pdosx_api0;

#define EACH(i) for ((i) = 0; (i) < PDOSX_INSTANCES; (i)++) if (g_mask & (1u << (i)))
/* while instance i handles a call, the map layer's routed calls made from inside it (the city screen's squares, the
 * unit stack popup, the map macros of the bound instance) are its own: its driver's shapes and colours */
#define AS(i, call) do { pdosx_map = g_api[i]; call; pdosx_map = g_api[g_bound]; } while (0)

void pdosx_enable(unsigned mask, int selected)
{
    g_mask = 1u | (mask & 6u);
    g_sel = selected >= 0 && selected < PDOSX_INSTANCES && (g_mask & (1u << selected)) ? selected : 0;
    g_bound = g_sel;
    pdosx_cur = pdosx_map = g_api[g_sel];
    g_fresh_frame = g_fresh_cursor = 0;
}

unsigned pdosx_enabled(void)
{
    return g_mask;
}

int pdosx_select(int i)
{
    if (i < 0 || i >= PDOSX_INSTANCES || !(g_mask & (1u << i)) || i == g_sel) {
        return 0;
    }
    g_sel = i;
    pdosx_cur = g_api[i];
    g_fresh_frame = g_fresh_cursor = 1;
    return 1;
}

int pdosx_selected(void)
{
    return g_sel;
}

int pdosx_map_index(void)
{
    return g_bound;
}

void pdosx_bind_map(int i)
{
    if (i >= 0 && i < PDOSX_INSTANCES && (g_mask & (1u << i))) {
        g_bound = i;
        pdosx_map = g_api[i];
    }
}

/* ---- the profile -------------------------------------------------------------------------------------------- */
static int x_available(const char **reason)
{
    return g_api[0]->profile->available(reason);
}

static void x_reset(void)
{
    int i;
    EACH(i) AS(i, g_api[i]->profile->reset());
    g_fresh_frame = g_fresh_cursor = 0;
}

static void x_on_event(const struct ObsEvent *e)
{
    int i;
    EACH(i) AS(i, g_api[i]->profile->on_event(e));
}

static void x_on_probe(const struct ObsProbe *p)
{
    int i;
    EACH(i) AS(i, g_api[i]->profile->on_probe(p));
}

static void x_on_core_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, PresentRect r)
{
    int i;
    EACH(i) AS(i, g_api[i]->profile->on_core_present(screen, w, h, rgb768, r));
}

static void x_advance(uint64_t now_us)
{
    int i;
    EACH(i) AS(i, g_api[i]->profile->advance(now_us));
}

static int x_shows_core_frame(void)
{
    return pdosx_cur->profile->shows_core_frame();
}

static const PresentFrame *x_frame(PresentRect *damage)
{
    const PresentFrame *f = pdosx_cur->profile->frame(damage);
    if (g_fresh_frame && f != NULL) {
        PresentRect all;
        all.l = 0;
        all.t = 0;
        all.r = f->w;
        all.b = f->h;
        if (damage != NULL) {
            *damage = all;
        }
        g_fresh_frame = 0;
    }
    return f;
}

static const PresentFrame *x_peek(void)
{
    return pdosx_cur->profile->peek();
}

static int x_cursor(PresentCursor *out, int *changed)
{
    int r = pdosx_cur->profile->cursor(out, changed);
    if (g_fresh_cursor) {
        *changed = 1;
        g_fresh_cursor = 0;
    }
    return r;
}

static int x_indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768])
{
    return pdosx_cur->profile->indexed(px, w, h, rgb768);
}

static uint8_t x_input_frame(void)
{
    return pdosx_cur->profile->input_frame();
}

static int x_square_only(void)
{
    return pdosx_cur->profile->square_only != NULL ? pdosx_cur->profile->square_only() : 0;
}

static int x_in_play(void)
{
    return pdosx_cur->profile->in_play != NULL ? pdosx_cur->profile->in_play() : 0;
}

const PresentProfile pdosx_profile = {
    "dos",
    x_available,
    x_reset,
    x_on_event,
    x_on_probe,
    x_on_core_present,
    x_advance,
    x_shows_core_frame,
    x_frame,
    x_peek,
    x_cursor,
    x_indexed,
    x_input_frame,
    x_square_only,
    x_in_play,
};

/* ---- the selected instance's filter stage ------------------------------------------------------------------- */
int pdosx_adapt_filter_sel(const HostEvent *ev, HostEvent *out, int max)
{
    return pdosx_cur->adapt_filter(ev, out, max);
}

int pdosx_adapt_note_sel(const HostEvent *ev)
{
    return pdosx_cur->adapt_note(ev);
}

int pdosx_pend_release_sel(HostEvent *out, int max, uint64_t now_us)
{
    return pdosx_cur->pend_release(out, max, now_us);
}

/* ---- the Birth synchronisation's reads (pdosx_bsync.h) ------------------------------------------------------ */
#undef pdos_bsync
#undef pdos_bsync_name
int pdosx_bsync(PdosBsync *out)
{
    return pdosx_cur->bsync(out);
}

const char *pdosx_bsync_name(int phase)
{
    return pdosx_cur->bsync_name(phase);
}

/* ---- the calls every instance sees ---------------------------------------------------------------------------- */
void pdosx_seq_note_press_all(void)
{
    int i;
    EACH(i) g_api[i]->seq_note_press();
}

void pdosx_seq_set_autocontinue_all(int on)
{
    int i;
    EACH(i) g_api[i]->seq_set_autocontinue(on);
}

void pdosx_aplay_set_zoom_area_all(int on, int32_t l, int32_t t, int32_t r, int32_t b)
{
    int i;
    EACH(i) g_api[i]->aplay_set_zoom_area(on, l, t, r, b);
}

void pdosx_compose_core_present_all(PresentRect r)
{
    int i;
    EACH(i) g_api[i]->compose_core_present(r);
}

void pdosx_rdlg_set_unit_all(void (*fn)(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy,
                                        const PresentRect *clip))
{
    int i;
    EACH(i) g_api[i]->rdlg_set_unit(fn);
}

void pdosx_city_set_map_all(const PdosCityMap *m)
{
    int i;
    EACH(i) g_api[i]->city_set_map(m);
}

int pdosx_slots_open_all(void)
{
    int i, r = 0;
    EACH(i) {
        int v = g_api[i]->slots_open();
        if (i == g_sel) {
            r = v;
        }
    }
    return r;
}

void pdosx_slots_close_all(void)
{
    int i;
    EACH(i) g_api[i]->slots_close();
}

int pdosx_slots_input_all(const PdosSlotsIn *in, char name[13])
{
    int i, r = 0;
    char mine[13] = {0};
    EACH(i) {
        char other[13] = {0};
        int v = g_api[i]->slots_input(in, i == g_sel ? mine : other);
        if (i == g_sel) {
            r = v;
        }
    }
    if (name != NULL && r == PDOS_SLOTS_CHOSEN) {
        int k;
        for (k = 0; k < 13; k++) {
            name[k] = mine[k];
        }
    }
    return r;
}
