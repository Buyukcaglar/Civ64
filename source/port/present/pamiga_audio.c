/*
 * pamiga_audio.c - the Amiga audio source (pamiga_audio.h, docs/amiga-audio-record.md 2 and 5): the modules, the
 * glue of hunk 109 and the stream.
 */
#include "pamiga_audio.h"

#include <string.h>
#include "amiga_resource.h"
#include "host.h"
#include "pamiga_med.h"
#include "pamiga_tunes.h"

/* hunk 110's table (B914E, 46 names) as indexes of pamiga_tune_files: ids 0..2 and 37 "", the leaders twice
 * (5..18, 19..32), 38..41 and 43 SWORD and EXPLODE (the copies B8000 reads at the start: the same modules), 45
 * funkeeee (no file in the release) */
static const signed char g_tune_of[46] = {
    -1, -1, -1, 0, 1,
    2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
    2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
    16, 17, 18, 16, -1, 19, 19, 20, 20, 21, 20, 22, -1
};

static struct {
    int open;
    uint8_t *mod[PAMIGA_TUNE_COUNT];    /* each module, then PAMIGA_MED_PAD zeros */
    uint32_t size[PAMIGA_TUNE_COUNT];
    PamigaMed med;
    uint64_t irq;                       /* ticks to the timer's next underflow */
} g;

int pamiga_audio_tune(int id)
{
    return id >= 0 && id < (int)(sizeof g_tune_of) ? g_tune_of[id] : -1;
}

int pamiga_audio_state(void)
{
    return g.open ? g.med.state : 0;
}

int pamiga_audio_ready(void)
{
    return g.open;
}

void pamiga_audio_close(void)
{
    unsigned i;
    for (i = 0u; i < PAMIGA_TUNE_COUNT; i++) host_free(g.mod[i]);
    memset(&g, 0, sizeof g);
}

/* one module read, unpacked and checked into a padded buffer: 0, or -1 */
static int load(PamigaRead read, void *ctx, unsigned i)
{
    const PamigaTuneFile *f = &pamiga_tune_files[i];
    AmigaBuffer raw;
    uint8_t *packed;
    int size = read(ctx, f->name, NULL, 0u), result;
    if (size <= 0 || (uint32_t)size > AMIGA_RESOURCE_MAX) return -1;
    packed = (uint8_t *)host_alloc((size_t)size);
    if (read(ctx, f->name, packed, (uint32_t)size) != size) {
        host_free(packed);
        return -1;
    }
    result = amiga_resource_unpack(packed, (uint32_t)size, &raw);
    host_free(packed);
    if (result != AMIGA_RESOURCE_OK) return -1;
    if (raw.size != f->unpacked_size || pamiga_med_check(raw.data, raw.size) != 0) {
        amiga_buffer_free(&raw);
        return -1;
    }
    g.mod[i] = (uint8_t *)host_alloc((size_t)raw.size + PAMIGA_MED_PAD);   /* zero-filled */
    memcpy(g.mod[i], raw.data, raw.size);
    g.size[i] = raw.size;
    amiga_buffer_free(&raw);
    return 0;
}

int pamiga_audio_open(PamigaRead read, void *ctx)
{
    unsigned i;
    pamiga_audio_close();
    if (read == NULL) return -1;
    for (i = 0u; i < PAMIGA_TUNE_COUNT; i++) {
        if (load(read, ctx, i) != 0) {
            pamiga_audio_close();
            return -1;
        }
    }
    pamiga_med_init(&g.med);        /* B8000: InitPlayer, then the two copies (here the modules themselves) */
    g.open = 1;
    return 0;
}

static uint64_t period_ticks(void)
{
    return (uint64_t)pamiga_med_period(&g.med) * 5u * PAMIGA_PAULA_TICKS_PER_CLOCK;   /* E = colour clock / 5 */
}

void pamiga_audio_event(int id)
{
    int t;
    if (!g.open || id < 0 || id > 45 || id == 2) return;     /* B80C0: above 45; B80E0: 2 returns BABC6 */
    pamiga_med_stop(&g.med);                                /* B80D8 (0, 1), B80EA */
    t = pamiga_audio_tune(id);
    if (id <= 1 || t < 0) return;                           /* "" and funkeeee: the Open fails (B81BE) */
    pamiga_med_play(&g.med, g.mod[t], g.size[t]);           /* B81EA..B81FA: RelocModule, PlayModule */
    g.irq = period_ticks();                                 /* the timer started: its counter from the latch */
}

size_t pamiga_audio_render(int16_t *pcm, size_t frames)
{
    size_t n = 0u;
    if (!g.open) {
        memset(pcm, 0, frames * sizeof *pcm);
        return frames;
    }
    while (n < frames) {
        uint64_t room = (uint64_t)(frames - n) * PAMIGA_PAULA_TICKS_PER_SAMPLE - g.med.paula.pos;
        if (!g.med.running || g.irq > room) {
            n += pamiga_paula_run(&g.med.paula, room, pcm + n, frames - n);
            if (g.med.running) g.irq -= room;
            break;
        }
        n += pamiga_paula_run(&g.med.paula, g.irq, pcm + n, frames - n);
        pamiga_med_interrupt(&g.med);
        g.irq = period_ticks();      /* the latch as the interrupt left it; 0 when it stopped the timer */
    }
    while (n < frames) pcm[n++] = 0;    /* not reached: the runs fill the frames */
    return frames;
}
