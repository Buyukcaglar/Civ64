/*
 * test_mt32_synth.c - the MT-32 synthesizer (res/mt32_synth.h; OPT-AUDIO-MT32-03, docs/dos-audio-mt32-record.md 8):
 * libmt32emu 2.8.3 compiled in, on the real ROMs of build\mt32data\MT32-ROMs.zip (gen/gamedata.py --mt32), read at
 * run time; no ROM byte is held here, and without the package only the refusals run.  Checks: the version; the
 * refusals (no ROMs, a rate out of range, ROM bytes libmt32emu does not know, the two ROMs exchanged); silence
 * before any note; a note on part 1 (MIDI channel 2) sounds, and after its note-off by running status the sound
 * dies away; a SysEx message given one byte at a time reaches the display; the same bytes at the same output
 * positions give the same samples in any render block sizes; RSOUND.CVL of build\dosdata through pdos_audio's MT-32
 * driver (OPT-AUDIO-MT32-04): its setup silent with the driver's text on the display, tune 3 sounding, tune 0
 * quiet, no byte late, its MT-32 closed with it; no leak.
 *
 * Usage: test_mt32_synth <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_audio.h"
#include "../res/mt32_roms.h"
#include "../res/mt32_synth.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define RATE 44100u

static uint8_t g_zip[MT32_ROMS_PCM_SIZE + MT32_ROMS_CONTROL_SIZE + 4096u];
static int16_t g_a[3u * RATE];
static int16_t g_b[3u * RATE];

static int peak(const int16_t *p, size_t n)
{
    int m = 0;
    size_t i;
    for (i = 0u; i < n; i++) {
        int v = p[i] < 0 ? -(int)p[i] : (int)p[i];
        m = v > m ? v : m;
    }
    return m;
}

static void bytes(Mt32Synth *s, const uint8_t *b, size_t n)
{
    size_t i;
    for (i = 0u; i < n; i++) {
        mt32_synth_midi(s, b[i]);
    }
}

static void test_refusals(const Mt32Roms *roms)
{
    Mt32Synth *s = (Mt32Synth *)(uintptr_t)1u;      /* not NULL: the refusal sets it */
    Mt32Roms bad;
    char err[300];
    CHECK(strcmp(mt32_synth_version(), "2.8.3") == 0, "the library compiled in is libmt32emu 2.8.3 (%s)",
          mt32_synth_version());
    CHECK(mt32_synth_open(&s, NULL, RATE, err, sizeof err) == -1 && s == NULL && strstr(err, "control ROM") != NULL,
          "no ROMs: refused (%s)", err);
    CHECK(mt32_synth_open(NULL, roms, RATE, err, sizeof err) == -1, "nowhere to put it: refused (%s)", err);
    if (roms == NULL) {
        return;
    }
    CHECK(mt32_synth_open(&s, roms, 4000u, err, sizeof err) == -1 && s == NULL && strstr(err, "rate") != NULL,
          "a rate of 4000: refused (%s)", err);
    bad.control = (uint8_t *)host_alloc(MT32_ROMS_CONTROL_SIZE);
    bad.pcm = (uint8_t *)host_alloc(MT32_ROMS_PCM_SIZE);
    memset(bad.control, 0x55, MT32_ROMS_CONTROL_SIZE);
    memcpy(bad.pcm, roms->pcm, MT32_ROMS_PCM_SIZE);
    CHECK(mt32_synth_open(&s, &bad, RATE, err, sizeof err) == -1 && s == NULL &&
              strstr(err, "MT32_CONTROL.ROM is not a control ROM") != NULL,
          "made-up control ROM bytes: refused (%s)", err);
    /* the two exchanged: the PCM ROM's first 64 KB as the control ROM, the control ROM at the PCM ROM's start */
    memcpy(bad.control, roms->pcm, MT32_ROMS_CONTROL_SIZE);
    memset(bad.pcm, 0, MT32_ROMS_PCM_SIZE);
    memcpy(bad.pcm, roms->control, MT32_ROMS_CONTROL_SIZE);
    CHECK(mt32_synth_open(&s, &bad, RATE, err, sizeof err) == -1 && s == NULL, "the ROMs exchanged: refused (%s)",
          err);
    memcpy(bad.control, roms->control, MT32_ROMS_CONTROL_SIZE);
    CHECK(mt32_synth_open(&s, &bad, RATE, err, sizeof err) == -1 && s == NULL &&
              strstr(err, "MT32_PCM.ROM is not a PCM ROM") != NULL,
          "a made-up PCM ROM: refused (%s)", err);
    host_free(bad.control);
    host_free(bad.pcm);
}

static void test_play(const Mt32Roms *roms)
{
    static const uint8_t on[3] = {0x91, 60, 100};       /* part 1: MIDI channel 2 (the MT-32's default) */
    static const uint8_t off[2] = {60, 0};              /* running status: note-on, velocity 0 */
    /* DT1 to the display (20 00 00): "CIV64 MT-32", Roland's checksum */
    uint8_t sysex[8 + 11 + 2] = {0xF0, 0x41, 0x10, 0x16, 0x12, 0x20, 0x00, 0x00};
    const char *text = "CIV64 MT-32";
    Mt32Synth *s = NULL;
    char err[300];
    unsigned sum = 0x20u, i;
    int p0, p1, p2;
    for (i = 0; i < 11u; i++) {
        sysex[8 + i] = (uint8_t)text[i];
        sum += (unsigned)(uint8_t)text[i];
    }
    sysex[19] = (uint8_t)((128u - sum % 128u) % 128u);
    sysex[20] = 0xF7;
    CHECK(mt32_synth_open(&s, roms, RATE, err, sizeof err) == 0 && s != NULL, "opened at %u Hz (%s)", RATE, err);
    if (s == NULL) {
        return;
    }
    CHECK(strcmp(mt32_synth_lcd(s), "") == 0, "the display: nothing written yet");
    mt32_synth_render(s, g_a, RATE / 5u);
    p0 = peak(g_a, RATE / 5u);
    CHECK(p0 == 0, "0.2 s before any note: silence (peak %d)", p0);
    bytes(s, on, sizeof on);
    mt32_synth_render(s, g_a, RATE / 2u);
    p1 = peak(g_a, RATE / 2u);
    CHECK(p1 > 1000, "a note on part 1 (channel 2): 0.5 s of sound (peak %d)", p1);
    bytes(s, off, sizeof off);
    mt32_synth_render(s, g_a, 3u * RATE);
    mt32_synth_render(s, g_a, 3u * RATE);
    p2 = peak(g_a + 5u * RATE / 2u, RATE / 2u);
    CHECK(p2 < p1 / 100, "its note-off by running status: 5.5..6 s later the sound has died away (peak %d)", p2);
    bytes(s, sysex, sizeof sysex);
    mt32_synth_render(s, g_a, MT32_SYNTH_DELAY + 128u);
    CHECK(strcmp(mt32_synth_lcd(s), text) == 0, "a SysEx message byte by byte: the display shows \"%s\"",
          mt32_synth_lcd(s));
    CHECK(mt32_synth_late(s) == 0u, "no byte late (%u)", mt32_synth_late(s));
    mt32_synth_close(s);
}

/* the events at output positions 0, 22050 and 30000, 2 s rendered in blocks of `blk` (0: varying sizes); the
 * bytes that came late */
static uint32_t run(const Mt32Roms *roms, int16_t *out, size_t blk)
{
    static const uint8_t a[3] = {0x91, 64, 110};
    static const uint8_t b[3] = {0x81, 64, 64};
    static const uint8_t c[6] = {0x92, 48, 90, 0x99, 36, 120};    /* part 2, then the rhythm part's bass drum */
    static const size_t at[4] = {0u, 22050u, 30000u, 2u * RATE};
    static const size_t vary[5] = {1u, 7u, 131u, 1000u, 4093u};
    Mt32Synth *s = NULL;
    char err[300];
    size_t pos = 0u, k = 0u;
    uint32_t late;
    int e;
    if (mt32_synth_open(&s, roms, RATE, err, sizeof err) != 0) {
        return ~0u;
    }
    for (e = 0; e < 4; e++) {
        while (pos < at[e]) {
            size_t n = blk != 0u ? blk : vary[k++ % 5u];
            n = n < at[e] - pos ? n : at[e] - pos;
            mt32_synth_render(s, out + pos, n);
            pos += n;
        }
        if (e == 0) {
            bytes(s, a, sizeof a);
        } else if (e == 1) {
            bytes(s, b, sizeof b);
        } else if (e == 2) {
            bytes(s, c, sizeof c);
        }
    }
    late = mt32_synth_late(s);
    mt32_synth_close(s);
    return late;
}

static void test_blocks(const Mt32Roms *roms)
{
    size_t d = 0u;
    size_t first = 0u;
    uint32_t la, lb;
    memset(g_a, 0x11, sizeof g_a);
    memset(g_b, 0x22, sizeof g_b);
    la = run(roms, g_a, 4410u);
    srand(777u);                    /* another state of the C library's rand(), which libmt32emu draws */
    lb = run(roms, g_b, 0u);
    while (d < 2u * RATE && g_a[d] == g_b[d]) {
        d++;
    }
    while (first < 2u * RATE && g_a[first] == 0) {
        first++;
    }
    CHECK(la == 0u && lb == 0u && first >= MT32_SYNTH_DELAY && first < MT32_SYNTH_DELAY + 256u,
          "a note at 0: its sound from frame %u, after the delay of %u frames; no byte late (%u, %u)", (unsigned)first,
          MT32_SYNTH_DELAY, la, lb);
    CHECK(d == 2u * RATE && peak(g_a, 2u * RATE) > 1000,
          "the same bytes at the same output positions: the same samples in blocks of 4410 and of 1 to 4093 frames, "
          "the second MT-32 after the first (first difference at %u: %d, %d; peak %d)", (unsigned)d, d < 2u * RATE ? g_a[d] : 0,
          d < 2u * RATE ? g_b[d] : 0, peak(g_a, 2u * RATE));
}

/* ---- OPT-AUDIO-MT32-04: RSOUND.CVL of build\dosdata through pdos_audio's MT-32 driver on this synthesizer ---- */
static const Mt32Roms *g_roms;
static Mt32Synth *g_live;                           /* the driver's, while open */

static void *e_open(uint32_t rate)
{
    Mt32Synth *s = NULL;
    char err[300];
    if (mt32_synth_open(&s, g_roms, rate, err, sizeof err) != 0) {
        return NULL;
    }
    g_live = s;
    return s;
}

static void e_close(void *syn)
{
    if (syn == g_live) {
        g_live = NULL;
    }
    mt32_synth_close((Mt32Synth *)syn);
}

static void e_midi(void *syn, uint8_t b)
{
    mt32_synth_midi((Mt32Synth *)syn, b);
}

static void e_render(void *syn, int16_t *pcm, size_t frames)
{
    mt32_synth_render((Mt32Synth *)syn, pcm, frames);
}

static void test_driver(const Mt32Roms *roms, const char *dos)
{
    static const PdosAudioSynth syn = {e_open, e_close, e_midi, e_render};
    size_t half = RATE / 2u;
    int p0, p1 = 0, p2;
    int i;
    g_roms = roms;
    if (hh_set_dos_source(dos) != 0) {
        printf("SKIP: RSOUND.CVL on the MT-32: no DOS files in %s\n", dos);
        return;
    }
    pdos_audio_set_synth(&syn);
    CHECK(pdos_audio_open(PDOS_AUDIO_MT32, RATE) == 0 && g_live != NULL,
          "RSOUND.CVL opens on the MPU-401 with this MT-32");
    if (g_live == NULL) {
        pdos_audio_set_synth(NULL);
        (void)hh_set_dos_source(NULL);
        return;
    }
    (void)pdos_audio_render(PDOS_AUDIO_MT32, g_a, 3u * half);
    p0 = peak(g_a, 3u * half);
    CHECK(p0 == 0 && strstr(mt32_synth_lcd(g_live), "Civilization") != NULL,
          "its setup (S#0's controllers and SysEx, 1.2 s): silent (peak %d), the MT-32's display shows \"%s\"", p0,
          mt32_synth_lcd(g_live));
    pdos_audio_event(PDOS_AUDIO_MT32, 3);
    for (i = 1; i <= 20 && p1 <= 1000; i++) {
        (void)pdos_audio_render(PDOS_AUDIO_MT32, g_a, half);
        p1 = peak(g_a, half);
    }
    CHECK(p1 > 1000, "tune 3 (the intro) sounds on the MT-32 within %d ms (peak %d)", (i - 1) * 500, p1);
    pdos_audio_event(PDOS_AUDIO_MT32, 0);
    (void)pdos_audio_render(PDOS_AUDIO_MT32, g_a, 3u * RATE);
    (void)pdos_audio_render(PDOS_AUDIO_MT32, g_a, 3u * RATE);
    p2 = peak(g_a + 5u * half, half);
    CHECK(p2 < p1 / 100, "tune 0: 5.5..6 s later the MT-32 is quiet (peak %d)", p2);
    CHECK(mt32_synth_late(g_live) == 0u, "no MIDI byte reached the MT-32 late (%u)", mt32_synth_late(g_live));
    printf("RSOUND on the MT-32: the display \"%s\"; tune 3 sounding within %d ms (peak %d), %d after tune 0\n",
           mt32_synth_lcd(g_live), (i - 1) * 500, p1, p2);
    pdos_audio_close(PDOS_AUDIO_MT32);
    CHECK(g_live == NULL && !pdos_audio_ready(PDOS_AUDIO_MT32), "closing the driver closes its MT-32");
    pdos_audio_set_synth(NULL);
    (void)hh_set_dos_source(NULL);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    char dos[1200];
    char full[1200];
    char path[1200];
    char err[300];
    Mt32Roms roms;
    FILE *f;
    uint32_t n;
    if (argc < 3) {
        printf("usage: test_mt32_synth <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s\\..\\mt32data\\%s", argv[1], MT32_ROMS_ZIP);
    f = fopen(path, "rb");
    if (f == NULL) {
        printf("SKIP: the MT-32's sound: no %s (gen/gamedata.py --mt32 makes it)\n", path);
        test_refusals(NULL);
        CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
        return pdos_check_finish("test_mt32_synth");
    }
    n = (uint32_t)fread(g_zip, 1, sizeof g_zip, f);
    fclose(f);
    if (n >= sizeof g_zip || mt32_roms_load(g_zip, n, &roms, err, sizeof err) != 0) {
        CHECK(0, "the GameData package %s: %s", path, err);
        return pdos_check_finish("test_mt32_synth");
    }
    test_refusals(&roms);
    test_play(&roms);
    test_blocks(&roms);
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    test_driver(&roms, dos);
    mt32_roms_free(&roms);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_mt32_synth");
}
