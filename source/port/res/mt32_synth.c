/*
 * mt32_synth.c - the Roland MT-32 synthesizer (mt32_synth.h; OPT-AUDIO-MT32-03; docs/dos-audio-mt32-record.md 8):
 * libmt32emu 2.8.3 through its C interface (MT32EMU_API_TYPE 1).  The library's sources are compiled into the
 * program unchanged (build.cmd's MT32SRC; third_party/README.md).  No stdio.  Portable C.
 *
 * The library's output depends a little on the lengths it is asked to render (a sample in the last bit), so it
 * renders CHUNK frames at a time, whatever the caller asks; the caller's samples are those, MT32_SYNTH_DELAY frames
 * later.  A byte is timestamped at the output position the caller has rendered to (at the library's 32,000 Hz),
 * which the delay keeps ahead of what the library has rendered, so the byte plays there exactly.
 *
 * The library draws the C library's rand() (TVP.cpp: its pitch timer's period varied by 0..3 samples, as the
 * MT-32's own timer varies).  This seeds it before each chunk from the chunk's number, so the output is a function
 * of the bytes and their positions alone, whatever thread renders and whatever other MT-32 ran before.  The game
 * has no part in that stream: its random numbers are rt_rand's and pdos_rand's, in the emulated memory.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "mt32_synth.h"

#define MT32EMU_API_TYPE 1
#include "../third_party/mt32emu/src/mt32emu.h"

#define CHUNK 128u                          /* frames the library renders at a time */
#define NATIVE_RATE 32000u                  /* the library's own rate (MT32EMU_SAMPLE_RATE): its timestamps' unit */

struct Mt32Synth {
    mt32emu_context ctx;
    uint8_t *control;                       /* the ROMs' copies: the library reads them in place */
    uint8_t *pcm;
    uint32_t rate;
    uint64_t pos;                           /* frames given to the caller */
    uint32_t lead;                          /* of the delay's silence still to give */
    uint32_t used;                          /* frames of buf given (CHUNK: none left) */
    uint32_t chunks;                        /* chunks the library rendered: the next one's rand() seed */
    int16_t buf[CHUNK];                     /* the library's last chunk, mono */
    uint32_t late;                          /* bytes timestamped before the library's rendered count */
    char lcd[21];                           /* the display's last text (Display::LCD_TEXT_SIZE 20) */
};

/* ---- the report handler: nothing printed (the library's default writes to stdout); the display's text kept ---- */
static mt32emu_report_handler_version MT32EMU_C_CALL rh_version(mt32emu_report_handler_i i)
{
    (void)i;
    return MT32EMU_REPORT_HANDLER_VERSION_0;
}

static void MT32EMU_C_CALL rh_debug(void *instance, const char *fmt, va_list list)
{
    (void)instance;
    (void)fmt;
    (void)list;
}

static void MT32EMU_C_CALL rh_lcd(void *instance, const char *message)
{
    Mt32Synth *s = (Mt32Synth *)instance;
    size_t k = 0u;
    if (s == NULL || message == NULL) {
        return;
    }
    while (k < sizeof s->lcd - 1u && message[k] != '\0') {
        s->lcd[k] = message[k];
        k++;
    }
    s->lcd[k] = '\0';
}

static const mt32emu_report_handler_i_v0 g_report = {
    rh_version, rh_debug, NULL, NULL, rh_lcd, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
};

/* err := a, b (cut to n - 1 characters) */
static void say(char *err, size_t n, const char *a, const char *b)
{
    size_t k = 0u;
    const char *p;
    if (err == NULL || n == 0u) {
        return;
    }
    for (p = a; *p != '\0' && k < n - 1u; p++) {
        err[k++] = *p;
    }
    for (p = b; *p != '\0' && k < n - 1u; p++) {
        err[k++] = *p;
    }
    err[k] = '\0';
}

const char *mt32_synth_version(void)
{
    return mt32emu_get_library_version_string();
}

static void release(Mt32Synth *s)
{
    if (s->ctx != NULL) {
        mt32emu_free_context(s->ctx);       /* closes the synthesizer when open */
    }
    host_free(s->control);
    host_free(s->pcm);
    host_free(s);
}

int mt32_synth_open(Mt32Synth **out, const Mt32Roms *roms, uint32_t rate, char *err, size_t n)
{
    Mt32Synth *s;
    mt32emu_report_handler_i rh;
    say(err, n, "", "");
    if (out == NULL) {
        say(err, n, "The MT-32 synthesizer has nowhere to go.", "");
        return -1;
    }
    *out = NULL;
    if (roms == NULL || roms->control == NULL || roms->pcm == NULL) {
        say(err, n, "The MT-32 synthesizer needs the control ROM and the PCM ROM (", MT32_ROMS_ZIP ").");
        return -1;
    }
    if (rate < 8000u || rate > 192000u) {
        say(err, n, "The MT-32 synthesizer's output rate is outside 8000..192000 samples a second.", "");
        return -1;
    }
    s = (Mt32Synth *)host_alloc(sizeof *s);
    s->control = (uint8_t *)host_alloc(MT32_ROMS_CONTROL_SIZE);
    s->pcm = (uint8_t *)host_alloc(MT32_ROMS_PCM_SIZE);
    memcpy(s->control, roms->control, MT32_ROMS_CONTROL_SIZE);
    memcpy(s->pcm, roms->pcm, MT32_ROMS_PCM_SIZE);
    s->rate = rate;
    s->lead = MT32_SYNTH_DELAY;
    s->used = CHUNK;
    rh.v0 = &g_report;
    s->ctx = mt32emu_create_context(rh, s);
    if (s->ctx == NULL) {
        release(s);
        say(err, n, "libmt32emu could not make an MT-32.", "");
        return -1;
    }
    if (mt32emu_add_rom_data(s->ctx, s->control, MT32_ROMS_CONTROL_SIZE, NULL) != MT32EMU_RC_ADDED_CONTROL_ROM) {
        release(s);
        say(err, n, MT32_ROMS_CONTROL, " is not a control ROM libmt32emu knows.");
        return -1;
    }
    if (mt32emu_add_rom_data(s->ctx, s->pcm, MT32_ROMS_PCM_SIZE, NULL) != MT32EMU_RC_ADDED_PCM_ROM) {
        release(s);
        say(err, n, MT32_ROMS_PCM, " is not a PCM ROM libmt32emu knows.");
        return -1;
    }
    mt32emu_set_analog_output_mode(s->ctx, mt32emu_get_best_analog_output_mode((double)rate));
    mt32emu_set_stereo_output_samplerate(s->ctx, (double)rate);
    mt32emu_set_samplerate_conversion_quality(s->ctx, MT32EMU_SRCQ_GOOD);
    if (mt32emu_open_synth(s->ctx) != MT32EMU_RC_OK) {
        release(s);
        say(err, n, "libmt32emu did not start the MT-32 with ", "these ROMs.");
        return -1;
    }
    if (mt32emu_get_actual_stereo_output_samplerate(s->ctx) != rate) {
        release(s);
        say(err, n, "libmt32emu does not give the MT-32's output at this rate.", "");
        return -1;
    }
    /* the MPU-401's model spaces the bytes on the MIDI line already (record 7): no second delay */
    mt32emu_set_midi_delay_mode(s->ctx, MT32EMU_MDM_IMMEDIATE);
    *out = s;
    return 0;
}

void mt32_synth_close(Mt32Synth *s)
{
    if (s != NULL) {
        release(s);
    }
}

void mt32_synth_midi(Mt32Synth *s, uint8_t b)
{
    uint32_t ts;
    if (s == NULL) {
        return;
    }
    /* the caller's position at the library's rate, rounded (its counter wraps at 2^32 as this does) */
    ts = (uint32_t)((s->pos * NATIVE_RATE + s->rate / 2u) / s->rate);
    if ((int32_t)(ts - mt32emu_get_internal_rendered_sample_count(s->ctx)) < 0) {
        s->late++;
    }
    mt32emu_parse_stream_at(s->ctx, &b, 1u, ts);
}

void mt32_synth_render(Mt32Synth *s, int16_t *pcm, size_t frames)
{
    if (s == NULL) {
        memset(pcm, 0, frames * sizeof *pcm);
        return;
    }
    while (frames > 0u) {
        size_t k;
        if (s->lead > 0u) {                 /* the delay */
            k = frames < s->lead ? frames : s->lead;
            memset(pcm, 0, k * sizeof *pcm);
            s->lead -= (uint32_t)k;
        } else {
            if (s->used == CHUNK) {
                int16_t st[2u * CHUNK];
                uint32_t i;
                srand((unsigned)(s->chunks++ * 2654435761u ^ 0x4D543332u));   /* "MT32" */
                mt32emu_render_bit16s(s->ctx, st, CHUNK);
                for (i = 0u; i < CHUNK; i++) {
                    s->buf[i] = (int16_t)(((int32_t)st[2u * i] + (int32_t)st[2u * i + 1u]) / 2);
                }
                s->used = 0u;
            }
            k = CHUNK - s->used;
            k = frames < k ? frames : k;
            memcpy(pcm, s->buf + s->used, k * sizeof *pcm);
            s->used += (uint32_t)k;
        }
        pcm += k;
        frames -= k;
        s->pos += k;
    }
}

const char *mt32_synth_lcd(const Mt32Synth *s)
{
    return s != NULL ? s->lcd : "";
}

uint32_t mt32_synth_late(const Mt32Synth *s)
{
    return s != NULL ? s->late : 0u;
}
