/*
 * pdos_audio.c - the sound of the DOS audio sources (pdos_audio.h; OPT-AUDIO-IBM-04, OPT-AUDIO-TANDY-04,
 * OPT-AUDIO-ADLIB-04, OPT-AUDIO-MT32-04; docs/dos-audio-ibm-record.md 6, docs/dos-audio-tandy-record.md,
 * docs/dos-audio-adlib-record.md, docs/dos-audio-mt32-record.md 9).  One machine per driver for the run: ISOUND.CVL
 * on the PC speaker, TSOUND.CVL on the Tandy chip, ASOUND.CVL on the AdLib card, RSOUND.CVL on the MPU-401, whose
 * MIDI bytes play on the host's synthesizer; YSOUND.CVL, the PC-98 game's, on the PC-9801-26's YM2203
 * (OPT-AUDIO-PC98-04; docs/pc98-audio-record.md 6), the host giving its bytes.  The events are the raw sound ids of PlaySoundEffect's entry (the Windows game's pre-remap id equals
 * the DOS tune number, IBM record 3; TSOUND's and ASOUND's S#1 take the same 0..44), gated
 * as the core gates them (core/seg041_1140.c PlaySoundEffect 1150:00DB, 011E, 0134) and read only: the core is not
 * changed.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "observe.h"
#include "pdos_audio.h"
#include "pdos_registry.h"
#include "pdos_snd.h"
#include "sha256.h"
#include "w16_obs.h"

#define VA_SOUND_ENABLED 0x12E00012u        /* g_soundEnabled (i16) */
#define VA_OPTIONS 0x12D00064u              /* g_gameOptions (u16): bit 10h, the sound option */
#define OPT_SOUND 0x10u
#define TUNE_MAX 44                         /* the last tune of S#1's table: ISOUND (IBM record 2), TSOUND 00DD,
                                             * ASOUND 1D86 */

static const struct {
    int file;                               /* pdos_registry.h PDOS_F_* */
    int device;                             /* pdos_snd.h PDOS_SND_* */
} g_drv[PDOS_AUDIO_DRIVERS] = {{PDOS_F_ISOUND_CVL, PDOS_SND_SPEAKER}, {PDOS_F_TSOUND_CVL, PDOS_SND_TANDY},
                                {PDOS_F_ASOUND_CVL, PDOS_SND_ADLIB}, {PDOS_F_RSOUND_CVL, PDOS_SND_MPU}};

static PdosSnd *g_snd[PDOS_AUDIO_ALL];       /* host_alloc'd while open */

/* ---- the MT-32 (OPT-AUDIO-MT32-04) ---- */
#define MT32_SCRATCH 1024u                  /* frames of the MPU-401's own output (silence) rendered at a time */

static PdosAudioSynth g_synth;              /* the host's synthesizer; open NULL: none */
static struct {
    void *syn;                              /* g_synth's, while PDOS_AUDIO_MT32 is open */
    uint32_t rate;
    uint64_t pos;                           /* frames the synthesizer has rendered since the driver opened */
    uint64_t base;                          /* the frame of out[0] */
    uint64_t end;                           /* the end of the piece being rendered */
    int16_t *out;                           /* the caller's samples during pdos_audio_render */
} g_mt;
static int16_t g_scratch[MT32_SCRATCH];

/* the synthesizer's output up to frame `at` (at most the piece's end) */
static void mt32_upto(uint64_t at)
{
    if (at > g_mt.end) {
        at = g_mt.end;
    }
    if (at > g_mt.pos) {
        g_synth.render(g_mt.syn, g_mt.out + (size_t)(g_mt.pos - g_mt.base), (size_t)(at - g_mt.pos));
        g_mt.pos = at;
    }
}

/* pdos_snd_midi_sink: a byte the MT-32 receives at PIT clock t, given at the output frame t falls in (the
 * machine's sample k spans the clocks k..k+1 output periods; its rendering reaches t in time order) */
static void mt32_byte(void *ctx, uint64_t t, uint8_t b)
{
    (void)ctx;
    mt32_upto(t * g_mt.rate / PDOS_SND_PIT_HZ);
    g_synth.midi(g_mt.syn, b);
}

static size_t mt32_render(int16_t *pcm, size_t frames)
{
    size_t done = 0u;
    g_mt.out = pcm;
    g_mt.base = g_mt.pos;
    while (done < frames) {
        size_t n = frames - done < MT32_SCRATCH ? frames - done : MT32_SCRATCH;
        g_mt.end = g_mt.base + done + n;
        (void)pdos_snd_render(g_snd[PDOS_AUDIO_MT32], g_scratch, n);   /* the bytes reach mt32_byte */
        mt32_upto(g_mt.end);
        done += n;
    }
    g_mt.out = NULL;
    return frames;
}

void pdos_audio_set_synth(const PdosAudioSynth *syn)
{
    pdos_audio_close(PDOS_AUDIO_MT32);
    if (syn != NULL && syn->open != NULL && syn->close != NULL && syn->midi != NULL && syn->render != NULL) {
        g_synth = *syn;
    } else {
        memset(&g_synth, 0, sizeof g_synth);
    }
}

static int valid(int driver)
{
    return driver >= 0 && driver < PDOS_AUDIO_ALL;
}

int pdos_audio_open(int driver, uint32_t rate)
{
    const PdosPin *pin;
    uint8_t *cvl;
    char hex[65];
    int r;
    if (!valid(driver) || driver == PDOS_AUDIO_PC98 || (driver == PDOS_AUDIO_MT32 && g_synth.open == NULL)) {
        pdos_audio_close(driver);
        return -1;
    }
    pdos_audio_close(driver);
    pin = &pdos_pins[g_drv[driver].file];
    cvl = (uint8_t *)host_alloc(pin->size);
    if (host_dos_read(pin->name, cvl, pin->size) != HOST_DOS_OK) {
        host_free(cvl);
        return -1;
    }
    sha256_hex(cvl, pin->size, hex);
    if (memcmp(hex, pin->sha256, 64u) != 0) {
        host_free(cvl);
        return -1;
    }
    g_snd[driver] = (PdosSnd *)host_alloc(sizeof *g_snd[driver]);
    r = pdos_snd_open(g_snd[driver], cvl, pin->size, g_drv[driver].device, rate);
    host_free(cvl);                          /* pdos_snd_open copied the load module */
    if (r != PDOS_SND_OK) {
        host_free(g_snd[driver]);
        g_snd[driver] = NULL;
        return -1;
    }
    if (driver == PDOS_AUDIO_MT32) {
        memset(&g_mt, 0, sizeof g_mt);
        g_mt.syn = g_synth.open(rate);
        if (g_mt.syn == NULL) {
            pdos_audio_close(driver);
            return -1;
        }
        g_mt.rate = rate;
        pdos_snd_midi_sink(g_snd[driver], mt32_byte, NULL);
    }
    return 0;
}

int pdos_audio_pc98_pinned(const uint8_t *cvl, size_t size)
{
    char hex[65];
    if (cvl == NULL || size != PDOS_AUDIO_PC98_SIZE) {
        return 0;
    }
    sha256_hex(cvl, size, hex);
    return memcmp(hex, PDOS_AUDIO_PC98_SHA256, 64u) == 0;
}

int pdos_audio_open_pc98(const uint8_t *cvl, size_t size, uint32_t rate)
{
    pdos_audio_close(PDOS_AUDIO_PC98);
    if (!pdos_audio_pc98_pinned(cvl, size)) {
        return -1;
    }
    g_snd[PDOS_AUDIO_PC98] = (PdosSnd *)host_alloc(sizeof *g_snd[PDOS_AUDIO_PC98]);
    if (pdos_snd_open(g_snd[PDOS_AUDIO_PC98], cvl, size, PDOS_SND_OPN, rate) != PDOS_SND_OK) {
        host_free(g_snd[PDOS_AUDIO_PC98]);
        g_snd[PDOS_AUDIO_PC98] = NULL;
        return -1;
    }
    return 0;
}

void pdos_audio_close(int driver)
{
    if (valid(driver) && g_snd[driver] != NULL) {
        pdos_snd_close(g_snd[driver]);
        host_free(g_snd[driver]);
        g_snd[driver] = NULL;
        if (driver == PDOS_AUDIO_MT32 && g_mt.syn != NULL) {
            g_synth.close(g_mt.syn);
            memset(&g_mt, 0, sizeof g_mt);
        }
    }
}

int pdos_audio_ready(int driver)
{
    return valid(driver) && g_snd[driver] != NULL;
}

int pdos_audio_sound_id(const struct ObsProbe *p)
{
#if CIV_OBSERVER
    int ok = 0;
    int id;
    if (p == NULL || p->id != OBS_P_PlaySoundEffect || p->phase != OBS_ENTER) {
        return -1;
    }
    id = w16q_arg16(p, 0u);                  /* soundId, [bp+6] */
    if ((int16_t)w16q_rd16((vptr_t)VA_SOUND_ENABLED, &ok) == 0 || !ok) {
        return -1;                           /* 1150:00DB: no sound at all */
    }
    if (id == 0 || id == 1) {
        return id;                           /* 1150:011E: the stop, whatever the option */
    }
    ok = 0;
    if ((w16q_rd16((vptr_t)VA_OPTIONS, &ok) & OPT_SOUND) == 0u || !ok) {
        return -1;                           /* 1150:0134: the sound option off */
    }
    return id;
#else
    (void)p;
    return -1;
#endif
}

void pdos_audio_event(int driver, int id)
{
    if (pdos_audio_ready(driver) && id >= 0 && id <= TUNE_MAX) {
        (void)pdos_snd_start(g_snd[driver], (int16_t)id);
    }
}

size_t pdos_audio_render(int driver, int16_t *pcm, size_t frames)
{
    if (!pdos_audio_ready(driver)) {
        memset(pcm, 0, frames * sizeof *pcm);
        return frames;
    }
    if (driver == PDOS_AUDIO_MT32) {
        return mt32_render(pcm, frames);
    }
    return pdos_snd_render(g_snd[driver], pcm, frames);
}
