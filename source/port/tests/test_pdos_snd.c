/*
 * test_pdos_snd.c - a DOS sound driver on the DOS clock (present/dos/pdos_snd.h; OPT-AUDIO-IBM-02/03,
 * docs/dos-audio-ibm-record.md 2..6), on the real ISOUND.CVL read at run time from build\dosdata (pinned by
 * size and SHA-256; no DOS byte is held here).  Checks: rejected inputs; S#0's state; the clock (60 sound ticks
 * a second on VGA); tune 3's first note (divisor 8360, 142.7 Hz) and its length (6948 ticks, the static decode of
 * the record's section 3); the fast and slow requests; priorities (a lower tune dropped while a theme's note
 * plays, started in its rest, which has priority 62h; silence lowering the priority); tunes 0, 1, 4, 33 and 37;
 * ids above 44; determinism.  The Tandy chip and TSOUND.CVL (OPT-AUDIO-TANDY-02/03, docs/dos-audio-tandy-record.md):
 * S#0's state, a 440.4 Hz tone, volumes, noise, tunes 0, 3 and 4 (the Birth, silent with ISOUND), every id,
 * determinism.  The YM3812 (OPT-AUDIO-ADLIB-03, docs/dos-audio-adlib-record.md 4): the timers and status as ASOUND's
 * detection reads them, a 440 Hz sine at full level and 12 dB down, the release, the waveform enable, the decay,
 * the rhythm's hi-hat.  ASOUND.CVL on the AdLib card: the detection, tunes 0 and 3, a leader theme's full
 * arrangement (S#1's second word), every id, determinism.  RSOUND.CVL on the MPU-401 (OPT-AUDIO-MT32-02,
 * docs/dos-audio-mt32-record.md): the open fails without PIT channel 0 and an MPU-401; S#0's delay calibration on the
 * instruction clock; the setup (the channels' controllers, ten SysEx messages with their addresses and checksums,
 * each followed by the delay); the MIDI line's rate; tune 3's notes, tune 0's stop, a leader theme repeating past
 * 60 s, every id; the machine's own output silent; determinism.  The MT-32's ROMs (res/mt32_roms.h): refusals on
 * made-up archives (no ZIP, a ROM missing, twice, of another size or SHA-256), the search ignoring folders and case,
 * and the real GameData package when build\mt32data\MT32-ROMs.zip is there (gen/gamedata.py --mt32; else skipped).
 * pdos_audio.h's four drivers through the DOS source (refusals: no source, another index, a changed or missing
 * file, a bad rate), their events, silence and independence, the MT-32's on a stand-in synthesizer
 * (OPT-AUDIO-MT32-04): no synthesizer or one that does not open refused; the output the synthesizer's in order in
 * any block sizes; each MIDI byte at the frame its clock falls in; a new synthesizer closing the driver; no leak.
 *
 * Usage: test_pdos_snd <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/dos/pdos_audio.h"
#include "../present/dos/pdos_snd.h"
#include "../res/mt32_roms.h"
#include "../res/zip.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ISOUND_SIZE 18264u
#define ISOUND_SHA256 "306447d060c71ec437c919a9032c6b313a6cf2f36c1307193184e04c5f74443e"
#define TSOUND_SIZE 28055u
#define TSOUND_SHA256 "0b6514a4651c5b20e609a739f0acf8760f6c9b71fb169805326706c56e3bc0a2"
#define ASOUND_SIZE 37923u
#define ASOUND_SHA256 "8a9b5b097bf7e5d3cf3202c065c58d7a3e2bf1bcf6a1adfebc021e407bec86f9"
#define RSOUND_SIZE 37322u
#define RSOUND_SHA256 "9e1eed445e2c9ac098220e6ea9921868bb48daa1c6407fe1a25943ebc99f54e6"
#define RATE 44100u

static uint8_t *g_cvl;
static size_t g_size;
static int16_t g_pcm[RATE * 2u];

/* the driver's data segment (the relocated word 002Ah) */
static uint16_t dw(const PdosSnd *s, uint16_t off)
{
    uint32_t base = (uint32_t)PDOS_SND_SEG << 4;
    uint16_t ds = (uint16_t)(s->mem[base + 0x2Au] | (s->mem[base + 0x2Bu] << 8));
    uint32_t a = (((uint32_t)ds << 4) + off) & (PDOS_X86_MEM - 1u);
    return (uint16_t)(s->mem[a] | (s->mem[a + 1u] << 8));
}

static int load(const char *dir)
{
    char path[1200];
    char hex[65];
    FILE *f;
    snprintf(path, sizeof path, "%s\\ISOUND.CVL", dir);
    f = fopen(path, "rb");
    if (f == NULL) {
        return -1;
    }
    g_cvl = (uint8_t *)malloc(ISOUND_SIZE + 1u);
    g_size = g_cvl != NULL ? fread(g_cvl, 1, ISOUND_SIZE + 1u, f) : 0u;
    fclose(f);
    if (g_cvl == NULL || g_size != ISOUND_SIZE) {
        return -1;
    }
    sha256_hex(g_cvl, g_size, hex);
    return strcmp(hex, ISOUND_SHA256) == 0 ? 0 : -1;
}

static void render_ms(PdosSnd *s, unsigned ms)
{
    size_t n = (size_t)RATE * ms / 1000u;
    while (n > 0u) {
        size_t k = n > RATE ? RATE : n;
        (void)pdos_snd_render(s, g_pcm, k);
        n -= k;
    }
}

static int sounding(const PdosSnd *s)
{
    return (s->spk.port61 & 3u) == 3u;
}

static void test_rejects(void)
{
    PdosSnd s;
    uint8_t *bad = (uint8_t *)malloc(g_size);
    CHECK(pdos_snd_open(&s, g_cvl, 10, PDOS_SND_SPEAKER, RATE) == PDOS_SND_MALFORMED && s.mem == NULL,
          "a truncated file is rejected, nothing held");
    CHECK(pdos_snd_open(&s, g_cvl, g_size, PDOS_SND_NONE, RATE) == PDOS_SND_DEVICE, "no device model: rejected");
    CHECK(pdos_snd_open(&s, g_cvl, g_size, PDOS_SND_SPEAKER, 1000u) == PDOS_SND_DEVICE, "a rate out of range");
    if (bad != NULL) {
        memcpy(bad, g_cvl, g_size);
        bad[0] = 'X';
        CHECK(pdos_snd_open(&s, bad, g_size, PDOS_SND_SPEAKER, RATE) == PDOS_SND_MALFORMED, "no MZ: rejected");
        memcpy(bad, g_cvl, g_size);
        bad[512u + 0x30u] = 12u;                    /* the function count */
        CHECK(pdos_snd_open(&s, bad, g_size, PDOS_SND_SPEAKER, RATE) == PDOS_SND_MALFORMED,
              "not 11 functions: rejected");
        memcpy(bad, g_cvl, g_size);
        bad[512u + 0x32u] = 0xFFu;                  /* S#0 out of the image */
        bad[512u + 0x33u] = 0xFFu;
        CHECK(pdos_snd_open(&s, bad, g_size, PDOS_SND_SPEAKER, RATE) == PDOS_SND_MALFORMED,
              "a function outside the image: rejected");
        free(bad);
    }
}

static void test_tune3(void)
{
    PdosSnd s;
    size_t i;
    int crossings = 0;
    int peak = 0;
    unsigned ticks;
    unsigned guard;
    double hz;
    CHECK(pdos_snd_open(&s, g_cvl, g_size, PDOS_SND_SPEAKER, RATE) == PDOS_SND_OK, "ISOUND.CVL opens");
    if (s.mem == NULL) {
        return;
    }
    CHECK(s.calls == 1u && (dw(&s, 0xA6u) & 0xFFu) == 0xFFu && !sounding(&s) && pdos_snd_ticks(&s) == 0u,
          "S#0: enabled, silent, counter 0");
    (void)pdos_snd_render(&s, g_pcm, RATE);
    for (i = 0; i < RATE; i++) {
        peak = abs(g_pcm[i]) > peak ? abs(g_pcm[i]) : peak;
    }
    CHECK(pdos_snd_ticks(&s) == 60u && !s.fast && peak == 0,
          "one second without a tune: 60 sound ticks (70 frames, 10 skipped), slow, silent (%u, peak %d)",
          pdos_snd_ticks(&s), peak);
    CHECK(pdos_snd_start(&s, 3) == PDOS_X86_OK && dw(&s, 0x5Bu) == 0x0144u && (dw(&s, 0x57u) & 0xFFu) == 0x7Eu &&
              sounding(&s) && pdos_snd_ticks(&s) == 0u,
          "tune 3 starts at ds:0144, priority 7Eh, speaker on, counter cleared");
    render_ms(&s, 20);
    CHECK(s.fast, "a note asks for the fast mode");
    (void)pdos_snd_render(&s, g_pcm, RATE * 3u / 10u);
    for (i = 1; i < RATE * 3u / 10u; i++) {
        crossings += (g_pcm[i - 1] < 0) != (g_pcm[i] < 0);
    }
    hz = crossings / 2.0 / 0.3;
    CHECK(hz > 135.0 && hz < 150.0, "the first note: about 142.7 Hz (divisor 8360): %.1f Hz", hz);
    for (guard = 0; guard < 20000u && (sounding(&s) || dw(&s, 0x57u) != 0u); guard++) {
        render_ms(&s, 10);
    }
    ticks = pdos_snd_ticks(&s);
    CHECK(ticks >= 6947u && ticks <= 6949u, "tune 3 lasts 6948 ticks (115.7 s): %u", ticks);
    CHECK(!s.fast, "its end asks for the slow mode");
    render_ms(&s, 100);
    peak = 0;
    for (i = RATE / 20u; i < RATE / 10u; i++) {
        peak = abs(g_pcm[i]) > peak ? abs(g_pcm[i]) : peak;
    }
    CHECK(peak < 200, "silence after it (peak %d)", peak);
    CHECK(s.fault == 0, "no driver call failed (%d)", s.fault);
    pdos_snd_close(&s);
}

static void test_priorities(void)
{
    PdosSnd s;
    uint16_t t;
    int ok = 1;
    int i;
    if (pdos_snd_open(&s, g_cvl, g_size, PDOS_SND_SPEAKER, RATE) != PDOS_SND_OK) {
        CHECK(0, "ISOUND.CVL opens (priorities)");
        return;
    }
    render_ms(&s, 50);
    (void)pdos_snd_start(&s, 5);
    render_ms(&s, 5);
    CHECK(dw(&s, 0x5Bu) == 0x08CAu && sounding(&s) && (dw(&s, 0x57u) & 0xFFu) == 0x7Eu,
          "theme 5 plays its first note (ds:08CA, priority 7Eh): [5B] %04X [57] %04X port61 %02X", dw(&s, 0x5Bu),
          dw(&s, 0x57u), s.spk.port61);
    (void)pdos_snd_start(&s, 19);
    CHECK(dw(&s, 0x5Bu) == 0x08CAu && pdos_snd_ticks(&s) == 0u,
          "tune 19 (first priority 68h) is dropped under the theme's 7Eh; the counter is cleared anyway");
    (void)pdos_snd_start(&s, 4);
    CHECK(dw(&s, 0x5Bu) == 0x08CAu, "tune 4 does nothing (ret)");
    (void)pdos_snd_start(&s, 45);
    CHECK(dw(&s, 0x5Bu) == 0x08CAu, "tune 45 is outside the table: nothing");
    render_ms(&s, 50);
    CHECK(dw(&s, 0x5Bu) == 0x08CAu && !sounding(&s) && (dw(&s, 0x57u) & 0xFFu) == 0x62u,
          "50 ms on: the theme's first rest, priority 62h ([57] %04X)", dw(&s, 0x57u));
    (void)pdos_snd_start(&s, 0);
    CHECK(!sounding(&s) && dw(&s, 0x57u) == 0u, "tune 0: silence at once, priority 0");
    (void)pdos_snd_start(&s, 5);
    render_ms(&s, 50);
    (void)pdos_snd_start(&s, 19);
    CHECK(dw(&s, 0x5Bu) == 0x0C20u, "in the theme's rest (62h) tune 19 (68h) starts");
    (void)pdos_snd_start(&s, 0);
    (void)pdos_snd_start(&s, 19);
    render_ms(&s, 50);
    CHECK(dw(&s, 0x5Bu) == 0x0C20u && sounding(&s), "now tune 19 starts (ds:0C20)");
    (void)pdos_snd_start(&s, 1);
    CHECK(dw(&s, 0x5Du) == 0x08C8u && dw(&s, 0x57u) != 0u, "tune 1: the list ends after the note; priority kept");
    render_ms(&s, 1000);
    CHECK(!sounding(&s) && dw(&s, 0x57u) == 0u, "then silence");
    for (i = 0; i < 4; i++) {
        (void)pdos_snd_start(&s, 0);
        render_ms(&s, 17 * (i + 1));
        (void)pdos_snd_start(&s, 33);
        t = dw(&s, 0x5Bu);
        ok = ok && (t == 0x33ACu || t == 0x3412u || t == 0x3488u || t == 0x352Eu);
    }
    CHECK(ok, "tune 33: one of its four sequences");
    (void)pdos_snd_start(&s, 0);
    (void)pdos_snd_start(&s, 37);
    CHECK(dw(&s, 0x57u) == 97u && sounding(&s), "tune 37: word records, priority 97");
    render_ms(&s, 200);
    CHECK(!sounding(&s) && dw(&s, 0x57u) == 0u && !s.fast, "tune 37 ends after 5 ticks, slow mode again");
    CHECK(s.fault == 0, "no driver call failed (%d)", s.fault);
    pdos_snd_close(&s);
}

static void test_determinism(void)
{
    PdosSnd a;
    PdosSnd b;
    static int16_t pa[RATE / 2u];
    static int16_t pb[RATE / 2u];
    int same = 1;
    int i;
    if (pdos_snd_open(&a, g_cvl, g_size, PDOS_SND_SPEAKER, RATE) != PDOS_SND_OK ||
        pdos_snd_open(&b, g_cvl, g_size, PDOS_SND_SPEAKER, RATE) != PDOS_SND_OK) {
        CHECK(0, "ISOUND.CVL opens twice");
        pdos_snd_close(&a);
        return;
    }
    for (i = 0; i < 6; i++) {
        (void)pdos_snd_start(&a, (int16_t)(i * 7 + 3));
        (void)pdos_snd_start(&b, (int16_t)(i * 7 + 3));
        (void)pdos_snd_render(&a, pa, RATE / 2u);
        (void)pdos_snd_render(&b, pb, RATE / 4u);
        (void)pdos_snd_render(&b, pb + RATE / 4u, RATE / 4u);
        same = same && memcmp(pa, pb, sizeof pa) == 0;
    }
    CHECK(same, "the same events give the same samples, in any block sizes");
    pdos_snd_close(&a);
    pdos_snd_close(&b);
}

/* ---- pdos_audio.h: the pinned file through the DOS source (OPT-AUDIO-IBM-04) ---------------------------------- */
static int any_sound(const int16_t *pcm, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (pcm[i] > 2000 || pcm[i] < -2000) {
            return 1;
        }
    }
    return 0;
}

/* ---- the Tandy chip and TSOUND.CVL (OPT-AUDIO-TANDY-02/03) ----------------------------------------------------- */
static uint8_t *read_pinned(const char *dir, const char *name, size_t size, const char *sha, size_t *got)
{
    char path[1200];
    char hex[65];
    uint8_t *b;
    FILE *f;
    snprintf(path, sizeof path, "%s\\%s", dir, name);
    f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    b = (uint8_t *)malloc(size + 1u);
    *got = b != NULL ? fread(b, 1, size + 1u, f) : 0u;
    fclose(f);
    if (b != NULL && *got == size) {
        sha256_hex(b, size, hex);
        if (strcmp(hex, sha) == 0) {
            return b;
        }
    }
    free(b);
    return NULL;
}

static int peak(const int16_t *pcm, size_t n)
{
    size_t i;
    int m = 0;
    for (i = 0; i < n; i++) {
        int v = pcm[i] < 0 ? -pcm[i] : pcm[i];
        m = v > m ? v : m;
    }
    return m;
}

/* rising zero crossings a second over n samples */
static double rising_hz(const int16_t *pcm, size_t n)
{
    size_t i;
    unsigned c = 0;
    for (i = 1; i < n; i++) {
        c += pcm[i - 1] < 0 && pcm[i] >= 0;
    }
    return (double)c * RATE / (double)n;
}

/* the seconds tune n sounds from its start: the last second with sound, ending after four silent ones (up to max) */
static int sounding_seconds(PdosSnd *s, int n, int max)
{
    static int16_t b[RATE];
    int k;
    int last = 0;
    (void)pdos_snd_start(s, (int16_t)n);
    for (k = 0; k < max && k - last < 4; k++) {
        (void)pdos_snd_render(s, b, RATE);
        if (peak(b, RATE) > 300) {
            last = k + 1;
        }
    }
    return last;
}

static int all_off(const PdosSnd *s)
{
    return s->psg.atten[0] == 15u && s->psg.atten[1] == 15u && s->psg.atten[2] == 15u && s->psg.atten[3] == 15u;
}

static void test_tandy(const char *dos)
{
    PdosSnd t;
    PdosSnd u;
    size_t n = 0;
    uint8_t *cvl = read_pinned(dos, "TSOUND.CVL", TSOUND_SIZE, TSOUND_SHA256, &n);
    static int16_t pa[RATE];
    static int16_t pb[RATE];
    int fast = 0;
    int i;
    double hz;
    if (cvl == NULL) {
        CHECK(0, "the pinned TSOUND.CVL in %s", dos);
        return;
    }
    CHECK(pdos_snd_open(&t, cvl, n, PDOS_SND_TANDY, RATE) == PDOS_SND_OK && t.fault == 0,
          "TSOUND.CVL opens on the Tandy chip (S#0's INT 1Ah AH=81h answered)");
    CHECK(all_off(&t) && t.psg.period[0] == 2u && t.psg.period[1] == 3u && t.psg.period[2] == 4u &&
              t.psg.noise == 3u,
          "S#0 (04C4): tones 2, 3, 4, noise 3, every channel off (%u %u %u %u)", t.psg.period[0], t.psg.period[1],
          t.psg.period[2], t.psg.noise);
    (void)pdos_snd_render(&t, pa, RATE / 2u);
    CHECK(!any_sound(pa, RATE / 2u), "silent before an event");
    /* the chip: tone 0 at period 254 is 3579545 / (32 * 254) = 440.4 Hz */
    pdos_snd_port_out(&t, 0xC0u, 0x8Eu);
    pdos_snd_port_out(&t, 0xC0u, 0x0Fu);
    pdos_snd_port_out(&t, 0xC0u, 0x90u);
    (void)pdos_snd_render(&t, pa, RATE);
    hz = rising_hz(pa + RATE / 10u, RATE - RATE / 10u);
    CHECK(t.psg.period[0] == 254u && t.psg.atten[0] == 0u && hz > 437.0 && hz < 444.0,
          "the chip: tone 0, period 254, attenuation 0: %.1f Hz (440.4)", hz);
    pdos_snd_port_out(&t, 0xC0u, 0x0Au);                 /* a data byte: the latched register is tone 0's volume */
    CHECK(t.psg.atten[0] == 10u && t.psg.period[0] == 254u, "a data byte after a volume latch sets the volume");
    pdos_snd_port_out(&t, 0xC0u, 0x9Fu);
    (void)pdos_snd_render(&t, pa, RATE / 4u);
    (void)pdos_snd_render(&t, pa, RATE / 4u);
    CHECK(!any_sound(pa, RATE / 4u), "the chip: attenuation 15 silences it");
    pdos_snd_port_out(&t, 0xC0u, 0xE4u);
    pdos_snd_port_out(&t, 0xC0u, 0xF0u);
    (void)pdos_snd_render(&t, pa, RATE / 4u);
    CHECK(any_sound(pa, RATE / 4u) && t.psg.noise == 4u, "the chip: white noise at rate 0 sounds");
    pdos_snd_port_out(&t, 0xC0u, 0xFFu);
    (void)pdos_snd_start(&t, 3);
    for (i = 0; i < 20; i++) {
        (void)pdos_snd_render(&t, pa, RATE / 20u);
        fast |= t.fast;
    }
    CHECK(t.fault == 0 && !all_off(&t) && !fast, "tune 3 plays on the chip, without a fast-timer request");
    (void)pdos_snd_render(&t, pa, RATE / 2u);
    CHECK(peak(pa, RATE / 2u) > 1000, "tune 3 sounds (softly: TSOUND plays it at attenuation 8 to 12): %d",
          peak(pa, RATE / 2u));
    (void)pdos_snd_start(&t, 0);
    (void)pdos_snd_render(&t, pa, RATE / 4u);
    (void)pdos_snd_render(&t, pa, RATE / 2u);
    CHECK(t.fault == 0 && all_off(&t) && !any_sound(pa, RATE / 2u), "tune 0 silences every channel");
    {
        int intro = sounding_seconds(&t, 3, 300);
        int birth;
        (void)pdos_snd_start(&t, 0);
        birth = sounding_seconds(&t, 4, 300);
        (void)pdos_snd_start(&t, 0);
        CHECK(t.fault == 0 && intro > 60 && birth > 5,
              "Tandy: the intro (3) and the Birth (4, silent with ISOUND) play tunes of their own (%d s, %d s)", intro,
              birth);
        if (getenv("PDOS_SND_LENGTHS") != NULL) {
            for (i = 3; i <= 44; i++) {
                printf("TSOUND tune %d: %d s\n", i, sounding_seconds(&t, i, 300));
                (void)pdos_snd_start(&t, 0);
                (void)pdos_snd_render(&t, pa, RATE / 10u);
            }
        }
    }
    for (i = 4; i <= 44; i++) {
        (void)pdos_snd_start(&t, (int16_t)i);
        (void)pdos_snd_render(&t, pa, RATE / 10u);
    }
    (void)pdos_snd_start(&t, 45);
    CHECK(t.fault == 0, "tunes 4..44 and 45 run without a fault (%d)", t.fault);
    pdos_snd_close(&t);
    if (pdos_snd_open(&t, cvl, n, PDOS_SND_TANDY, RATE) == PDOS_SND_OK &&
        pdos_snd_open(&u, cvl, n, PDOS_SND_TANDY, RATE) == PDOS_SND_OK) {
        int same = 1;
        for (i = 0; i < 4; i++) {
            (void)pdos_snd_start(&t, (int16_t)(i * 9 + 5));
            (void)pdos_snd_start(&u, (int16_t)(i * 9 + 5));
            (void)pdos_snd_render(&t, pa, RATE / 2u);
            (void)pdos_snd_render(&u, pb, RATE / 8u);
            (void)pdos_snd_render(&u, pb + RATE / 8u, RATE / 2u - RATE / 8u);
            same = same && memcmp(pa, pb, RATE / 2u * sizeof pa[0]) == 0;
        }
        CHECK(same, "Tandy: the same events give the same samples, in any block sizes");
    } else {
        CHECK(0, "TSOUND.CVL opens twice");
    }
    pdos_snd_close(&t);
    pdos_snd_close(&u);
    free(cvl);
}

/* ---- the YM3812 and ASOUND.CVL (OPT-AUDIO-ADLIB-02/03) -------------------------------------------------------- */
#define OPL_HZ 49716u                   /* the chip's samples a second */

static int32_t g_opl[OPL_HZ];

static void opl_run(PdosOpl *o, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        g_opl[i] = pdos_opl_sample(o);
    }
}

static int32_t opl_peak(size_t from, size_t n)
{
    size_t i;
    int32_t m = 0;
    for (i = from; i < n; i++) {
        int32_t v = g_opl[i] < 0 ? -g_opl[i] : g_opl[i];
        m = v > m ? v : m;
    }
    return m;
}

static int32_t opl_min(size_t from, size_t n)
{
    size_t i;
    int32_t m = 0;
    for (i = from; i < n; i++) {
        m = g_opl[i] < m ? g_opl[i] : m;
    }
    return m;
}

/* channel 0 as one sine: the modulator silent (AR 0), the carrier at TL tl, attack 15, sustain at 0 dB, RR rr,
 * F-number f, block b, keyed on */
static void opl_tone(PdosOpl *o, unsigned tl, unsigned rr, unsigned f, unsigned b)
{
    pdos_opl_write(o, 0x23u, 0x21u, 0);                  /* EGT (held), MULT 1 */
    pdos_opl_write(o, 0x43u, (uint8_t)tl, 0);
    pdos_opl_write(o, 0x63u, 0xF0u, 0);
    pdos_opl_write(o, 0x83u, (uint8_t)rr, 0);
    pdos_opl_write(o, 0xA0u, (uint8_t)(f & 0xFFu), 0);
    pdos_opl_write(o, 0xB0u, (uint8_t)(0x20u | (b << 2) | (f >> 8)), 0);
}

static void test_opl(void)
{
    PdosOpl o;
    size_t i;
    unsigned c = 0;
    double hz;
    int32_t p;
    uint8_t st;
    pdos_opl_reset(&o);
    opl_run(&o, OPL_HZ / 10u);
    CHECK(opl_peak(0, OPL_HZ / 10u) == 0, "OPL2: silent after reset");
    /* the timers as ASOUND's detection uses them (0E1B) */
    pdos_opl_write(&o, 0x04u, 0x60u, 1000u);
    pdos_opl_write(&o, 0x04u, 0x80u, 1000u);
    st = pdos_opl_status(&o, 1000u);
    CHECK((st & 0xE0u) == 0u && (st & 0x06u) == 0x06u, "OPL2: status after the reset: %02Xh (bits 1-2 set)", st);
    pdos_opl_write(&o, 0x02u, 0xFFu, 1000u);
    pdos_opl_write(&o, 0x04u, 0x21u, 1000u);
    st = pdos_opl_status(&o, 1000u + PDOS_OPL_T1_PIT - 1u);
    CHECK((st & 0xE0u) == 0u, "OPL2: timer 1 at FFh has not overflowed one PIT clock before 80.4 us (%02Xh)", st);
    st = pdos_opl_status(&o, 1000u + PDOS_OPL_T1_PIT);
    CHECK((st & 0xE0u) == 0xC0u, "OPL2: then IRQ and timer 1's flag (%02Xh)", st);
    pdos_opl_write(&o, 0x04u, 0x80u, 2000u);
    st = pdos_opl_status(&o, 2000u);
    CHECK((st & 0xE0u) == 0u, "OPL2: the IRQ reset clears the flag (%02Xh)", st);
    st = pdos_opl_status(&o, 2000u + 10u * PDOS_OPL_T1_PIT);
    CHECK((st & 0xE0u) == 0xC0u, "OPL2: the running timer sets it again (%02Xh)", st);
    pdos_opl_write(&o, 0x04u, 0x60u, 5000u);
    st = pdos_opl_status(&o, 9000u);
    CHECK((st & 0xE0u) == 0u, "OPL2: masked and stopped: no flag (%02Xh)", st);
    pdos_opl_write(&o, 0x03u, 0xFEu, 9000u);
    pdos_opl_write(&o, 0x04u, 0x42u, 9000u);             /* timer 2 at FEh, timer 1 masked */
    st = pdos_opl_status(&o, 9000u + 2u * PDOS_OPL_T2_PIT - 1u);
    CHECK((st & 0xE0u) == 0u, "OPL2: timer 2 at FEh: no flag before 643.6 us (%02Xh)", st);
    st = pdos_opl_status(&o, 9000u + 2u * PDOS_OPL_T2_PIT);
    CHECK((st & 0xE0u) == 0xA0u, "OPL2: then timer 2's flag (%02Xh)", st);
    /* a sine: F-number 580, block 4 is 580 * 49716 * 16 / 2^20 = 440.0 Hz; TL 0 is the full 4084 */
    pdos_opl_reset(&o);
    opl_tone(&o, 0u, 0u, 580u, 4u);
    opl_run(&o, OPL_HZ);
    for (i = OPL_HZ / 10u; i < OPL_HZ; i++) {
        c += g_opl[i - 1u] < 0 && g_opl[i] >= 0;
    }
    hz = (double)c * OPL_HZ / (double)(OPL_HZ - OPL_HZ / 10u);
    p = opl_peak(OPL_HZ / 10u, OPL_HZ);
    CHECK(hz > 439.0 && hz < 441.0 && p == 4085 && opl_min(OPL_HZ / 10u, OPL_HZ) == -4085,
          "OPL2: F-number 580, block 4: %.1f Hz (440.0), peaks 4084 and -4085 (%d)", hz, (int)p);
    pdos_opl_write(&o, 0x43u, 0x10u, 0);                 /* TL 16: 12 dB down, 4084 * 10^(-12/20) = 1025 */
    opl_run(&o, OPL_HZ / 10u);
    p = opl_peak(OPL_HZ / 50u, OPL_HZ / 10u);
    CHECK(p > 1000 && p < 1050, "OPL2: TL 16 is 12 dB down: peak %d (1025)", (int)p);
    pdos_opl_write(&o, 0x83u, 0x0Fu, 0);                 /* RR 15 */
    pdos_opl_write(&o, 0xB0u, 0x12u, 0);                 /* key off */
    opl_run(&o, OPL_HZ / 50u);
    p = opl_peak(OPL_HZ / 100u, OPL_HZ / 50u);
    CHECK(p <= 1, "OPL2: key off with RR 15: silent within 10 ms (%d)", (int)p);
    /* the waveforms: half sine has no negative half while 01h bit 5 is set; without it, a sine */
    pdos_opl_reset(&o);
    pdos_opl_write(&o, 0xE3u, 0x01u, 0);
    opl_tone(&o, 0u, 0u, 580u, 4u);
    opl_run(&o, OPL_HZ / 10u);
    CHECK(opl_min(OPL_HZ / 50u, OPL_HZ / 10u) < -4000, "OPL2: without 01h bit 5 the waveform register is ignored");
    pdos_opl_write(&o, 0x01u, 0x20u, 0);
    opl_run(&o, OPL_HZ / 10u);
    CHECK(opl_min(0, OPL_HZ / 10u) >= -1 && opl_peak(0, OPL_HZ / 10u) == 4084,
          "OPL2: waveform 1 (half sine) with 01h bit 5: no negative half (%d)", (int)opl_min(0, OPL_HZ / 10u));
    /* the decay: DR 15 to SL 15 (off) is 512 steps of 4: about 2.6 ms */
    pdos_opl_reset(&o);
    opl_tone(&o, 0u, 0u, 580u, 4u);
    pdos_opl_write(&o, 0x23u, 0x01u, 0);                 /* not held: the decay runs */
    pdos_opl_write(&o, 0x63u, 0xFFu, 0);
    pdos_opl_write(&o, 0x83u, 0xF0u, 0);
    opl_run(&o, OPL_HZ / 20u);
    CHECK(o.slot[3].stage >= 2u && opl_peak(OPL_HZ / 100u, OPL_HZ / 20u) <= 1,
          "OPL2: DR 15 decays to silence within 10 ms (stage %u)", o.slot[3].stage);
    /* the rhythm: BDh bit 5 and the hi-hat (slot 13, channel 7's modulator) */
    pdos_opl_reset(&o);
    pdos_opl_write(&o, 0x31u, 0x01u, 0);
    pdos_opl_write(&o, 0x51u, 0x00u, 0);
    pdos_opl_write(&o, 0x71u, 0xF0u, 0);
    pdos_opl_write(&o, 0x91u, 0x00u, 0);
    pdos_opl_write(&o, 0xA7u, 0x44u, 0);
    pdos_opl_write(&o, 0xB7u, 0x12u, 0);
    pdos_opl_write(&o, 0xBDu, 0x20u, 0);
    opl_run(&o, OPL_HZ / 20u);
    CHECK(opl_peak(0, OPL_HZ / 20u) <= 10, "OPL2: rhythm mode without a drum bit: silent (%d: the off slots' -1s,"
          " doubled)", (int)opl_peak(0, OPL_HZ / 20u));
    pdos_opl_write(&o, 0xBDu, 0x21u, 0);
    opl_run(&o, OPL_HZ / 20u);
    CHECK(opl_peak(0, OPL_HZ / 20u) > 4000 && o.slot[13].key == 2u, "OPL2: the hi-hat bit sounds slot 13 (%d)",
          (int)opl_peak(0, OPL_HZ / 20u));
    pdos_opl_write(&o, 0xBDu, 0x00u, 0);
    CHECK(o.slot[13].key == 0u, "OPL2: rhythm mode off releases the drums");
}

static void test_adlib(const char *dos)
{
    PdosSnd t;
    PdosSnd u;
    size_t n = 0;
    uint8_t *cvl = read_pinned(dos, "ASOUND.CVL", ASOUND_SIZE, ASOUND_SHA256, &n);
    static int16_t pa[RATE];
    static int16_t pb[RATE];
    int fast = 0;
    int i;
    if (cvl == NULL) {
        CHECK(0, "the pinned ASOUND.CVL in %s", dos);
        return;
    }
    CHECK(pdos_snd_open(&t, cvl, n, PDOS_SND_ADLIB, RATE) == PDOS_SND_OK && t.fault == 0,
          "ASOUND.CVL opens on the AdLib card: S#0's detection (0E1B) finds the chip and returns 0");
    CHECK(dw(&t, 0x7401u) == 0u && t.bus >= 235u,
          "the detection: an AdLib (7401h = 0, no SB Pro mixer or PAS read back), %u status reads", (unsigned)t.bus);
    (void)pdos_snd_render(&t, pa, RATE / 2u);
    CHECK(!any_sound(pa, RATE / 2u), "AdLib: silent before an event");
    (void)pdos_snd_start(&t, 3);
    {
        int top = 0;
        for (i = 0; i < 30; i++) {
            (void)pdos_snd_render(&t, pa, RATE / 10u);
            top = peak(pa, RATE / 10u) > top ? peak(pa, RATE / 10u) : top;
        }
        CHECK(t.fault == 0 && top > 1000, "AdLib: tune 3 (the intro) sounds in its first 3 s: peak %d", top);
    }
    (void)pdos_snd_start(&t, 0);
    (void)pdos_snd_render(&t, pa, RATE / 4u);
    (void)pdos_snd_render(&t, pa, RATE / 2u);
    CHECK(t.fault == 0 && !any_sound(pa, RATE / 2u), "AdLib: tune 0 silences it");
    {
        int intro = sounding_seconds(&t, 3, 300);
        int birth;
        (void)pdos_snd_start(&t, 0);
        birth = sounding_seconds(&t, 4, 300);
        (void)pdos_snd_start(&t, 0);
        CHECK(t.fault == 0 && intro > 30, "AdLib: the intro (3) plays for %d s; the Birth (4) %d s", intro, birth);
        intro = sounding_seconds(&t, 15, 70);
        (void)pdos_snd_start(&t, 0);
        CHECK(t.fault == 0 && intro > 60,
              "AdLib: leader theme 15 with S#1's second word 3 starts all its parts and repeats (%d s; with 0, one "
              "chord of three voices)", intro);
        if (getenv("PDOS_SND_LENGTHS") != NULL) {
            for (i = 3; i <= 44; i++) {
                printf("ASOUND tune %d: %d s\n", i, sounding_seconds(&t, i, 300));
                (void)pdos_snd_start(&t, 0);
                (void)pdos_snd_render(&t, pa, RATE / 10u);
            }
        }
    }
    {
        unsigned bd = 0;
        unsigned wse = 0;
        int top = 0;
        for (i = 4; i <= 44; i++) {
            int k;
            (void)pdos_snd_start(&t, (int16_t)i);
            for (k = 0; k < 10; k++) {
                (void)pdos_snd_render(&t, pa, RATE / 10u);
                bd |= t.opl.bd;
                wse |= t.opl.wse;
                fast |= t.fast;
                top = peak(pa, RATE / 10u) > top ? peak(pa, RATE / 10u) : top;
            }
        }
        (void)pdos_snd_start(&t, 45);
        CHECK(t.fault == 0, "AdLib: tunes 4..44 and 45 run without a fault (%d)", t.fault);
        printf("ASOUND: BDh bits used %02Xh, waveforms enabled %u, a fast request %d, peak %d (first second of "
               "each tune)\n", bd, wse, fast, top);
    }
    pdos_snd_close(&t);
    if (pdos_snd_open(&t, cvl, n, PDOS_SND_ADLIB, RATE) == PDOS_SND_OK &&
        pdos_snd_open(&u, cvl, n, PDOS_SND_ADLIB, RATE) == PDOS_SND_OK) {
        int same = 1;
        for (i = 0; i < 4; i++) {
            (void)pdos_snd_start(&t, (int16_t)(i * 9 + 5));
            (void)pdos_snd_start(&u, (int16_t)(i * 9 + 5));
            (void)pdos_snd_render(&t, pa, RATE / 2u);
            (void)pdos_snd_render(&u, pb, RATE / 8u);
            (void)pdos_snd_render(&u, pb + RATE / 8u, RATE / 2u - RATE / 8u);
            same = same && memcmp(pa, pb, RATE / 2u * sizeof pa[0]) == 0;
        }
        CHECK(same, "AdLib: the same events give the same samples, in any block sizes");
    } else {
        CHECK(0, "ASOUND.CVL opens twice");
    }
    pdos_snd_close(&t);
    pdos_snd_close(&u);
    free(cvl);
}

/* ---- the MPU-401 and RSOUND.CVL (OPT-AUDIO-MT32-02) ---------------------------------------------------------- */
#define MIDI_CAP 100000u
#define MIDI_BYTE_PIT 381u              /* a byte on the MIDI line, in whole PIT clocks (381.8) */

typedef struct MidiLog {
    PdosMidi e[MIDI_CAP];
    size_t n;
    size_t lost;
} MidiLog;

static MidiLog g_ma;
static MidiLog g_mb;

static void midi_log(void *ctx, uint64_t t, uint8_t b)
{
    MidiLog *l = (MidiLog *)ctx;
    if (l->n < MIDI_CAP) {
        l->e[l->n].t = t;
        l->e[l->n].b = b;
        l->n++;
    } else {
        l->lost++;
    }
}

/* what a stretch of the log holds (a MIDI parser with running status) */
typedef struct MidiScan {
    unsigned sysex;                 /* complete Roland DT1 messages to the MT-32 with a right checksum */
    unsigned sysex_bad;             /* other SysEx */
    uint32_t addr[16];              /* the first sixteen's addresses */
    uint64_t gap;                   /* the least time from a SysEx's F7 to the next byte */
    unsigned on, off, ctl;          /* note-ons (velocity > 0), note-offs, controllers */
    unsigned held;                  /* notes sounding at the end */
    uint16_t chans;                 /* the channels with a note-on */
    uint64_t last_on;               /* the clock of the last note-on */
    int spaced;                     /* every byte at least a byte's time after the one before */
} MidiScan;

static void midi_scan(const MidiLog *l, size_t from, MidiScan *m)
{
    static uint8_t held[16][128];
    uint8_t sx[400];
    size_t sn = 0;
    int in_sx = 0;
    uint64_t f7 = 0;
    uint8_t run = 0;
    uint8_t d[2];
    unsigned k = 0;
    size_t i;
    memset(m, 0, sizeof *m);
    memset(held, 0, sizeof held);
    m->spaced = 1;
    m->gap = UINT64_MAX;
    for (i = from; i < l->n; i++) {
        uint8_t b = l->e[i].b;
        unsigned ch;
        if (i > from && l->e[i].t < l->e[i - 1u].t + MIDI_BYTE_PIT) {
            m->spaced = 0;
        }
        if (f7 != 0u) {
            m->gap = l->e[i].t - f7 < m->gap ? l->e[i].t - f7 : m->gap;
            f7 = 0;
        }
        if (b >= 0xF8u) {
            continue;
        }
        if (in_sx && b < 0x80u) {
            if (sn < sizeof sx) {
                sx[sn++] = b;
            }
            continue;
        }
        if (in_sx) {
            unsigned sum = 0;
            size_t j;
            for (j = 4; j < sn; j++) {
                sum += sx[j];
            }
            if (b == 0xF7u && sn >= 8u && sx[0] == 0x41u && sx[1] == 0x10u && sx[2] == 0x16u && sx[3] == 0x12u &&
                (sum & 0x7Fu) == 0u) {
                if (m->sysex < 16u) {
                    m->addr[m->sysex] = ((uint32_t)sx[4] << 16) | ((uint32_t)sx[5] << 8) | sx[6];
                }
                m->sysex++;
            } else {
                m->sysex_bad++;
            }
            in_sx = 0;
            if (b == 0xF7u) {
                f7 = l->e[i].t;
                run = 0;
                continue;
            }
        }
        if (b == 0xF0u) {
            in_sx = 1;
            sn = 0;
            run = 0;
            continue;
        }
        if (b >= 0x80u) {
            run = b < 0xF0u ? b : 0u;
            k = 0;
            continue;
        }
        if (run == 0u) {
            continue;
        }
        d[k++] = b;
        if (k < ((run & 0xF0u) == 0xC0u || (run & 0xF0u) == 0xD0u ? 1u : 2u)) {
            continue;
        }
        k = 0;
        ch = run & 15u;
        if ((run & 0xF0u) == 0x90u && d[1] != 0u) {
            m->on++;
            held[ch][d[0]]++;
            m->chans = (uint16_t)(m->chans | (1u << ch));
            m->last_on = l->e[i].t;
        } else if ((run & 0xF0u) == 0x80u || (run & 0xF0u) == 0x90u) {
            m->off++;
            if (held[ch][d[0]] != 0u) {
                held[ch][d[0]]--;
            }
        } else if ((run & 0xF0u) == 0xB0u) {
            m->ctl++;
            if (d[0] == 0x7Bu) {
                memset(held[ch], 0, sizeof held[ch]);
            }
        }
    }
    for (k = 0; k < 16u; k++) {
        size_t j;
        for (j = 0; j < 128u; j++) {
            m->held += held[k][j];
        }
    }
}

static void test_mt32(const char *dos)
{
    static const uint32_t setup[11] = {0x200000u, 0x200000u, 0x100000u, 0x050000u, 0x050200u, 0x080000u,
                                       0x080200u, 0x080400u, 0x080600u, 0x080800u, 0x080A00u};
    PdosSnd t;
    PdosSnd u;
    MidiScan m;
    size_t n = 0;
    uint8_t *cvl = read_pinned(dos, "RSOUND.CVL", RSOUND_SIZE, RSOUND_SHA256, &n);
    static int16_t pa[RATE];
    static int16_t pb[RATE];
    uint64_t delay;
    size_t from;
    int silent = 1;
    int i;
    if (cvl == NULL) {
        CHECK(0, "the pinned RSOUND.CVL in %s", dos);
        return;
    }
    CHECK(pdos_snd_open(&t, cvl, n, PDOS_SND_ADLIB, RATE) == PDOS_SND_FAILED && t.mem == NULL,
          "RSOUND.CVL without PIT channel 0 and an MPU-401 (on the AdLib card): S#0 fails (its calibration divides "
          "by zero)");
    CHECK(pdos_snd_open(&t, cvl, n, PDOS_SND_MPU, RATE) == PDOS_SND_OK && t.fault == 0 && t.mpu.uart == 1u,
          "RSOUND.CVL opens on the MPU-401: S#0 resets it, enters the UART mode (3Fh) and returns 0");
    delay = (uint64_t)dw(&t, 0x60u) * 2u * PDOS_SND_MPU_INSN;
    CHECK(dw(&t, 0x60u) == 40u << 10,
          "S#0's calibration (00EE): 266 instructions between the latches, 532 counts in mode 3, [60] = (5140h / 532 + "
          "1) << 10 = %u (a SysEx delay of %.1f ms)", dw(&t, 0x60u), (double)delay * 1000.0 / PDOS_SND_PIT_HZ);
    g_ma.n = 0;
    pdos_snd_midi_sink(&t, midi_log, &g_ma);
    for (i = 0; i < 2; i++) {
        (void)pdos_snd_render(&t, pa, RATE);
        silent = silent && !any_sound(pa, RATE);
    }
    midi_scan(&g_ma, 0, &m);
    CHECK(m.sysex == 11u && m.sysex_bad == 0u && m.ctl == 36u && m.on == 0u && t.mpu.n == 0u,
          "the setup reaches the MT-32 in its first 2 s: %u controllers (four on each of nine channels), %u SysEx "
          "messages (%u bad)", m.ctl, m.sysex, m.sysex_bad);
    CHECK(memcmp(m.addr, setup, sizeof setup) == 0,
          "the SysEx addresses: the display 20 00 00 (0C87), then the list of 02B5: the display, the system area "
          "10 00 00, the rhythm setup 05 00 00 and 05 02 00, six timbres 08 00 00..08 0A 00");
    CHECK(m.spaced && m.gap + MIDI_BYTE_PIT + 1u >= delay,
          "the MIDI line: the bytes a byte's time apart (31,250 baud) and each SysEx followed by the delay (least gap "
          "%.1f ms, the F7 itself up to two bytes behind its write)", (double)m.gap * 1000.0 / PDOS_SND_PIT_HZ);
    from = g_ma.n;
    (void)pdos_snd_start(&t, 3);
    for (i = 0; i < 10; i++) {
        (void)pdos_snd_render(&t, pa, RATE);
        silent = silent && !any_sound(pa, RATE);
    }
    midi_scan(&g_ma, from, &m);
    CHECK(t.fault == 0 && m.on >= 10u && (m.chans & 0x06u) == 0x06u && m.sysex == 0u && m.spaced,
          "MT-32: tune 3 (the intro, a slow swell) plays %u notes in its first 10 s on channels %04Xh", m.on,
          (unsigned)m.chans);
    (void)pdos_snd_start(&t, 0);
    (void)pdos_snd_render(&t, pa, RATE / 2u);
    midi_scan(&g_ma, from, &m);
    CHECK(t.fault == 0 && m.held == 0u, "MT-32: tune 0 stops it, no note left sounding (%u)", m.held);
    from = g_ma.n;
    (void)pdos_snd_start(&t, 15);
    for (i = 0; i < 70; i++) {
        (void)pdos_snd_render(&t, pa, RATE);
        silent = silent && !any_sound(pa, RATE);
    }
    midi_scan(&g_ma, from, &m);
    CHECK(t.fault == 0 && m.last_on >= 60u * (uint64_t)PDOS_SND_PIT_HZ + g_ma.e[from].t,
          "MT-32: leader theme 15 (S#1's second word 3) still plays notes after 60 s (%u notes, channels %04Xh)",
          m.on, (unsigned)m.chans);
    (void)pdos_snd_start(&t, 0);
    for (i = 4; i <= 44; i++) {
        (void)pdos_snd_start(&t, (int16_t)i);
        (void)pdos_snd_render(&t, pa, RATE);
        silent = silent && !any_sound(pa, RATE);
    }
    (void)pdos_snd_start(&t, 45);
    CHECK(t.fault == 0 && t.mpu.lost == 0u && g_ma.lost == 0u, "MT-32: tunes 4..44 and 45 run without a fault");
    CHECK(silent, "the MPU-401's own output is silence (the sound is the MT-32's)");
    printf("RSOUND: %u driver calls, %zu MIDI bytes\n", (unsigned)t.calls, g_ma.n);
    pdos_snd_close(&t);
    g_ma.n = 0;
    g_mb.n = 0;
    if (pdos_snd_open(&t, cvl, n, PDOS_SND_MPU, RATE) == PDOS_SND_OK &&
        pdos_snd_open(&u, cvl, n, PDOS_SND_MPU, RATE) == PDOS_SND_OK) {
        int same = 1;
        size_t j;
        pdos_snd_midi_sink(&t, midi_log, &g_ma);
        pdos_snd_midi_sink(&u, midi_log, &g_mb);
        for (i = 0; i < 4; i++) {
            (void)pdos_snd_start(&t, (int16_t)(i * 9 + 5));
            (void)pdos_snd_start(&u, (int16_t)(i * 9 + 5));
            (void)pdos_snd_render(&t, pa, RATE / 2u);
            (void)pdos_snd_render(&u, pb, RATE / 8u);
            (void)pdos_snd_render(&u, pb + RATE / 8u, RATE / 2u - RATE / 8u);
        }
        same = g_ma.n == g_mb.n && g_ma.n > 0u;
        for (j = 0; same && j < g_ma.n; j++) {
            same = g_ma.e[j].t == g_mb.e[j].t && g_ma.e[j].b == g_mb.e[j].b;
        }
        CHECK(same, "MT-32: the same events give the same MIDI bytes at the same clocks, in any block sizes (%zu)",
              g_ma.n);
    } else {
        CHECK(0, "RSOUND.CVL opens twice");
    }
    pdos_snd_close(&t);
    pdos_snd_close(&u);
    free(cvl);
}

/* ---- the MT-32's ROMs (res/mt32_roms.h) ------------------------------------------------------------------------ */
static uint8_t g_zip[MT32_ROMS_PCM_SIZE + 2u * MT32_ROMS_CONTROL_SIZE + 4096u];   /* `twice`: two control ROMs */

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v & 0xFFFFu);
    put16(p + 2, v >> 16);
}

/* a ZIP of k stored entries: names[i], sizes[i] bytes of the value i + 1 (made up: no ROM byte here) */
static uint32_t make_zip(const char *const *names, const uint32_t *sizes, unsigned k)
{
    uint32_t off[4];
    uint32_t crc[4];
    uint32_t at = 0;
    uint32_t cd;
    unsigned i;
    for (i = 0; i < k; i++) {
        uint32_t nl = (uint32_t)strlen(names[i]);
        uint8_t *h = g_zip + at;
        memset(h, 0, 30u);
        memset(h + 30u + nl, (int)(i + 1u), sizes[i]);
        crc[i] = zip_crc32(0, h + 30u + nl, sizes[i]);
        off[i] = at;
        put32(h, 0x04034B50u);
        put16(h + 4, 20u);
        put16(h + 12, 0x21u);                   /* 1980-01-01 */
        put32(h + 14, crc[i]);
        put32(h + 18, sizes[i]);
        put32(h + 22, sizes[i]);
        put16(h + 26, nl);
        memcpy(h + 30, names[i], nl);
        at += 30u + nl + sizes[i];
    }
    cd = at;
    for (i = 0; i < k; i++) {
        uint32_t nl = (uint32_t)strlen(names[i]);
        uint8_t *c = g_zip + at;
        memset(c, 0, 46u);
        put32(c, 0x02014B50u);
        put16(c + 4, 20u);
        put16(c + 6, 20u);
        put16(c + 14, 0x21u);
        put32(c + 16, crc[i]);
        put32(c + 20, sizes[i]);
        put32(c + 24, sizes[i]);
        put16(c + 28, nl);
        put32(c + 42, off[i]);
        memcpy(c + 46, names[i], nl);
        at += 46u + nl;
    }
    memset(g_zip + at, 0, 22u);
    put32(g_zip + at, 0x06054B50u);
    put16(g_zip + at + 8, k);
    put16(g_zip + at + 10, k);
    put32(g_zip + at + 12, at - cd);
    put32(g_zip + at + 16, cd);
    return at + 22u;
}

static void test_mt32_roms(const char *gamedata)
{
    static const char *const both[2] = {"MT32_CONTROL.ROM", "MT32_PCM.ROM"};
    static const char *const nested[2] = {"roms/mt32_control.rom", "roms/Mt32_Pcm.Rom"};
    static const char *const twice[3] = {"a/MT32_CONTROL.ROM", "b/MT32_CONTROL.ROM", "MT32_PCM.ROM"};
    static const char *const pcm_only[1] = {"MT32_PCM.ROM"};
    const uint32_t sizes[3] = {MT32_ROMS_CONTROL_SIZE, MT32_ROMS_PCM_SIZE, MT32_ROMS_PCM_SIZE};
    const uint32_t twice_sizes[3] = {MT32_ROMS_CONTROL_SIZE, MT32_ROMS_CONTROL_SIZE, MT32_ROMS_PCM_SIZE};
    const uint32_t short_sizes[2] = {MT32_ROMS_CONTROL_SIZE - 1u, MT32_ROMS_PCM_SIZE};
    Mt32Roms r;
    char err[300];
    char path[1200];
    uint32_t n;
    FILE *f;
    CHECK(mt32_roms_load(NULL, 0, &r, err, sizeof err) == -1 && r.control == NULL && r.pcm == NULL &&
              strstr(err, "not a valid ZIP") != NULL,
          "MT-32 ROMs: no archive: refused (%s)", err);
    memset(g_zip, 0x55, 64u);
    CHECK(mt32_roms_load(g_zip, 64u, &r, err, sizeof err) == -1 && strstr(err, "not a valid ZIP") != NULL,
          "MT-32 ROMs: not a ZIP: refused (%s)", err);
    n = make_zip(pcm_only, sizes + 1, 1u);
    CHECK(mt32_roms_load(g_zip, n, &r, err, sizeof err) == -1 && strstr(err, "does not hold MT32_CONTROL.ROM") != NULL,
          "MT-32 ROMs: the control ROM missing: refused (%s)", err);
    n = make_zip(twice, twice_sizes, 3u);
    CHECK(mt32_roms_load(g_zip, n, &r, err, sizeof err) == -1 && strstr(err, "more than one MT32_CONTROL.ROM") != NULL,
          "MT-32 ROMs: the control ROM twice: refused (%s)", err);
    n = make_zip(both, short_sizes, 2u);
    CHECK(mt32_roms_load(g_zip, n, &r, err, sizeof err) == -1 && strstr(err, "65535 bytes") != NULL,
          "MT-32 ROMs: a control ROM of another size: refused (%s)", err);
    n = make_zip(both, sizes, 2u);
    CHECK(mt32_roms_load(g_zip, n, &r, err, sizeof err) == -1 && strstr(err, "MT32_CONTROL.ROM") != NULL &&
              strstr(err, "SHA-256") != NULL && r.control == NULL && r.pcm == NULL,
          "MT-32 ROMs: the pinned sizes with other bytes: refused, nothing held (%s)", err);
    n = make_zip(nested, sizes, 2u);
    CHECK(mt32_roms_load(g_zip, n, &r, err, sizeof err) == -1 && strstr(err, "SHA-256") != NULL,
          "MT-32 ROMs: found in a folder and ignoring case, then checked (%s)", err);
    snprintf(path, sizeof path, "%s\\..\\mt32data\\%s", gamedata, MT32_ROMS_ZIP);
    f = fopen(path, "rb");
    if (f == NULL) {
        printf("SKIP: MT-32 ROMs: no %s (gen/gamedata.py --mt32 makes it)\n", path);
        return;
    }
    n = (uint32_t)fread(g_zip, 1, sizeof g_zip, f);
    fclose(f);
    CHECK(n < sizeof g_zip && mt32_roms_load(g_zip, n, &r, err, sizeof err) == 0 && r.control != NULL &&
              r.pcm != NULL,
          "MT-32 ROMs: the GameData package %s holds the pinned control ROM 1.07 and PCM ROM", path);
    mt32_roms_free(&r);
    CHECK(r.control == NULL && r.pcm == NULL, "MT-32 ROMs: freed");
}

/* ---- pdos_audio's MT-32 driver (OPT-AUDIO-MT32-04) on a stand-in synthesizer: it follows the notes (running status,
 * SysEx skipped, all notes off) and sounds 4000 while one is held, or (ramp) numbers its frames; it logs each byte
 * with the frame it came at (g_mb: t is the frame) ---- */
static struct {
    uint64_t pos;                   /* frames rendered */
    uint8_t run, k, d0, in_sx;      /* the parser's running status, data bytes, first data byte, inside a SysEx */
    uint8_t held[16][128];
    unsigned notes;
} g_fs;
static int g_fs_opens, g_fs_closes, g_fs_fail, g_fs_ramp;

static void *fs_open(uint32_t rate)
{
    (void)rate;
    g_fs_opens++;
    if (g_fs_fail) {
        return NULL;
    }
    memset(&g_fs, 0, sizeof g_fs);
    g_mb.n = 0;
    g_mb.lost = 0;
    return &g_fs;
}

static void fs_close(void *syn)
{
    if (syn == &g_fs) {
        g_fs_closes++;
    }
}

static void fs_midi(void *syn, uint8_t b)
{
    (void)syn;
    midi_log(&g_mb, g_fs.pos, b);
    if (b == 0xF0u) {
        g_fs.in_sx = 1;
        return;
    }
    if (g_fs.in_sx) {
        g_fs.in_sx = (uint8_t)(b != 0xF7u);
        return;
    }
    if (b >= 0x80u) {
        g_fs.run = (uint8_t)(b < 0xF0u ? b : 0u);
        g_fs.k = 0;
        return;
    }
    if (g_fs.run == 0u) {
        return;
    }
    if (g_fs.k == 0u && (g_fs.run & 0xF0u) != 0xC0u && (g_fs.run & 0xF0u) != 0xD0u) {
        g_fs.d0 = b;
        g_fs.k = 1;
        return;
    }
    g_fs.k = 0;
    if ((g_fs.run & 0xF0u) == 0x90u || (g_fs.run & 0xF0u) == 0x80u) {
        uint8_t *h = &g_fs.held[g_fs.run & 15u][g_fs.d0];
        if ((g_fs.run & 0xF0u) == 0x90u && b != 0u) {
            g_fs.notes += *h == 0u;
            *h = 1;
        } else {
            g_fs.notes -= *h != 0u;
            *h = 0;
        }
    } else if ((g_fs.run & 0xF0u) == 0xB0u && g_fs.d0 == 0x7Bu) {
        unsigned j;
        for (j = 0; j < 128u; j++) {
            g_fs.notes -= g_fs.held[g_fs.run & 15u][j] != 0u;
        }
        memset(g_fs.held[g_fs.run & 15u], 0, sizeof g_fs.held[0]);
    }
}

static void fs_render(void *syn, int16_t *pcm, size_t frames)
{
    size_t i;
    (void)syn;
    for (i = 0; i < frames; i++) {
        pcm[i] = (int16_t)(g_fs_ramp ? (int)((g_fs.pos + i) & 0x3FFFu) : g_fs.notes != 0u ? 4000 : 0);
    }
    g_fs.pos += frames;
}

static const PdosAudioSynth g_fake_synth = {fs_open, fs_close, fs_midi, fs_render};

static void test_audio_mt32(const char *dos)
{
    static const size_t vary[5] = {1u, 7u, 131u, 1000u, 4093u};
    static int16_t out[3u * RATE];
    size_t n = 0, pos = 0, k = 0, i, bad = 0, first_bad = 0;
    unsigned short_renders = 0u;
    uint8_t *cvl = read_pinned(dos, "RSOUND.CVL", RSOUND_SIZE, RSOUND_SHA256, &n);
    PdosSnd t;
    if (cvl == NULL) {
        CHECK(0, "the pinned RSOUND.CVL in %s", dos);
        return;
    }
    CHECK(hh_set_dos_source(dos) == 0, "MT-32 audio: the DOS source %s", dos);
    pdos_audio_set_synth(NULL);
    CHECK(pdos_audio_open(PDOS_AUDIO_MT32, RATE) == -1 && !pdos_audio_ready(PDOS_AUDIO_MT32),
          "MT-32 audio: no synthesizer: the pinned RSOUND.CVL does not open");
    g_fs_opens = g_fs_closes = 0;
    g_fs_fail = 1;
    pdos_audio_set_synth(&g_fake_synth);
    CHECK(pdos_audio_open(PDOS_AUDIO_MT32, RATE) == -1 && !pdos_audio_ready(PDOS_AUDIO_MT32) && g_fs_opens == 1 &&
              g_fs_closes == 0,
          "MT-32 audio: the synthesizer did not open: refused, the driver closed");
    g_fs_fail = 0;
    g_fs_ramp = 1;
    CHECK(pdos_audio_open(PDOS_AUDIO_MT32, RATE) == 0 && pdos_audio_ready(PDOS_AUDIO_MT32) && g_fs_opens == 2,
          "MT-32 audio: opened, with its synthesizer");
    /* the same events as a machine of its own, whose bytes are logged at their clocks: 3 s, tune 3 at 1 s, the
     * driver's output in blocks of 1 to 4093 frames */
    while (pos < 3u * RATE) {
        size_t m = vary[k++ % 5u];
        if (pos < RATE && pos + m > RATE) {
            m = RATE - pos;
        }
        m = m < 3u * RATE - pos ? m : 3u * RATE - pos;
        short_renders += pdos_audio_render(PDOS_AUDIO_MT32, out + pos, m) != m;
        pos += m;
        if (pos == RATE) {
            pdos_audio_event(PDOS_AUDIO_MT32, 3);
        }
    }
    for (i = 0; i < 3u * RATE; i++) {
        if (out[i] != (int16_t)(i & 0x3FFFu) && bad++ == 0u) {
            first_bad = i;
        }
    }
    CHECK(bad == 0u && g_fs.pos == 3u * RATE && short_renders == 0u,
          "MT-32 audio: in blocks of 1 to 4093 frames the output is the synthesizer's, its frames in order (%u "
          "wrong, the first at %u; %u rendered; %u renders short)", (unsigned)bad, (unsigned)first_bad,
          (unsigned)g_fs.pos, short_renders);
    g_ma.n = 0;
    g_ma.lost = 0;
    if (pdos_snd_open(&t, cvl, n, PDOS_SND_MPU, RATE) == PDOS_SND_OK) {
        pdos_snd_midi_sink(&t, midi_log, &g_ma);
        (void)pdos_snd_render(&t, g_pcm, RATE);
        (void)pdos_snd_start(&t, 3);
        (void)pdos_snd_render(&t, g_pcm, RATE);
        (void)pdos_snd_render(&t, g_pcm, RATE);
        pdos_snd_close(&t);
    }
    bad = 0;
    first_bad = 0;
    for (i = 0; i < g_ma.n && i < g_mb.n; i++) {
        if (g_mb.e[i].b != g_ma.e[i].b || g_mb.e[i].t != g_ma.e[i].t * RATE / PDOS_SND_PIT_HZ) {
            if (bad++ == 0u) {
                first_bad = i;
            }
        }
    }
    CHECK(g_ma.n > 1000u && g_mb.n == g_ma.n && bad == 0u && g_ma.lost == 0u && g_mb.lost == 0u,
          "MT-32 audio: the synthesizer receives the machine's %u bytes (%u), each at the frame its PIT clock falls "
          "in, floor(t * rate / 1193182) (%u differ, the first %u)", (unsigned)g_ma.n, (unsigned)g_mb.n,
          (unsigned)bad, (unsigned)first_bad);
    pdos_audio_set_synth(NULL);
    CHECK(!pdos_audio_ready(PDOS_AUDIO_MT32) && g_fs_closes == 1,
          "MT-32 audio: a new synthesizer (none) closes the driver and the old one's synthesizer");
    g_fs_ramp = 0;
    free(cvl);
}

static void test_audio(const char *dos)
{
    static const char *const upper[PDOS_AUDIO_DRIVERS] = {"ISOUND.CVL", "TSOUND.CVL", "ASOUND.CVL", "RSOUND.CVL"};
    static const char *const lower[PDOS_AUDIO_DRIVERS] = {"isound.cvl", "tsound.cvl", "asound.cvl", "rsound.cvl"};
    size_t n = RATE / 2u;
    int d, i;
    pdos_audio_set_synth(&g_fake_synth);       /* the MT-32 driver's: the stand-in above */
    (void)hh_set_dos_source(NULL);
    CHECK(pdos_audio_open(PDOS_AUDIO_IBM, RATE) == -1 && !pdos_audio_ready(PDOS_AUDIO_IBM) &&
              pdos_audio_open(PDOS_AUDIO_TANDY, RATE) == -1 && !pdos_audio_ready(PDOS_AUDIO_TANDY),
          "audio: no DOS source: not open");
    CHECK(pdos_audio_render(PDOS_AUDIO_IBM, g_pcm, 100u) == 100u && !any_sound(g_pcm, 100u),
          "audio: not open: silence");
    pdos_audio_event(PDOS_AUDIO_IBM, 3);
    CHECK(hh_set_dos_source(dos) == 0, "audio: the DOS source %s", dos);
    CHECK(pdos_audio_open(-1, RATE) == -1 && pdos_audio_open(PDOS_AUDIO_DRIVERS, RATE) == -1 &&
              !pdos_audio_ready(-1) && !pdos_audio_ready(PDOS_AUDIO_DRIVERS) &&
              pdos_audio_render(PDOS_AUDIO_DRIVERS, g_pcm, 100u) == 100u && !any_sound(g_pcm, 100u),
          "audio: another driver index: refused, silent");
    pdos_audio_event(PDOS_AUDIO_DRIVERS, 3);
    pdos_audio_close(-1);
    for (d = 0; d < PDOS_AUDIO_DRIVERS; d++) {
        hh_dos_inject(lower[d], HH_DOS_FLIP);
        CHECK(pdos_audio_open(d, RATE) == -1 && !pdos_audio_ready(d), "audio %s: a different file (one bit): refused",
              upper[d]);
        hh_dos_inject(upper[d], HH_DOS_MISSING);
        CHECK(pdos_audio_open(d, RATE) == -1, "audio %s: missing: refused", upper[d]);
        hh_dos_inject(NULL, 0);
        CHECK(pdos_audio_open(d, 7999u) == -1 && !pdos_audio_ready(d), "audio %s: a rate below 8000: refused",
              upper[d]);
        CHECK(pdos_audio_open(d, RATE) == 0 && pdos_audio_ready(d), "audio %s: the pinned file opens", upper[d]);
        (void)pdos_audio_render(d, g_pcm, n);
        CHECK(!any_sound(g_pcm, n), "audio %s: silent before an event", upper[d]);
        pdos_audio_event(d, -1);
        pdos_audio_event(d, 45);
        pdos_audio_event(d, 1000);
        (void)pdos_audio_render(d, g_pcm, n);
        CHECK(!any_sound(g_pcm, n), "audio %s: ids outside 0..44 ignored", upper[d]);
        pdos_audio_event(d, 3);
        (void)pdos_audio_render(d, g_pcm, n);
        for (i = 1; i < 20 && peak(g_pcm, n) <= 1000; i++) {   /* RSOUND's first notes follow its setup's SysEx */
            (void)pdos_audio_render(d, g_pcm, n);
        }
        CHECK(peak(g_pcm, n) > 1000, "audio %s: tune 3 sounds within %d ms (%d)", upper[d], i * 500,
              peak(g_pcm, n));
        pdos_audio_event(d, 0);
        (void)pdos_audio_render(d, g_pcm, n);
        (void)pdos_audio_render(d, g_pcm, n);
        CHECK(!any_sound(g_pcm, n), "audio %s: 0 silences it", upper[d]);
        CHECK(pdos_audio_open(d, RATE) == 0 && pdos_audio_ready(d), "audio %s: opened again (the old one closed)",
              upper[d]);
    }
    /* the drivers are independent: an event and the clock of one leave the other silent and open */
    pdos_audio_event(PDOS_AUDIO_IBM, 3);
    (void)pdos_audio_render(PDOS_AUDIO_IBM, g_pcm, n);
    CHECK(peak(g_pcm, n) > 1000, "audio: the IBM driver's tune 3 sounds beside an open Tandy driver");
    (void)pdos_audio_render(PDOS_AUDIO_TANDY, g_pcm, n);
    CHECK(!any_sound(g_pcm, n), "audio: the Tandy driver stays silent meanwhile");
    pdos_audio_close(PDOS_AUDIO_IBM);
    CHECK(!pdos_audio_ready(PDOS_AUDIO_IBM) && pdos_audio_ready(PDOS_AUDIO_TANDY),
          "audio: closing one leaves the other open");
    pdos_audio_close(PDOS_AUDIO_TANDY);
    pdos_audio_close(PDOS_AUDIO_ADLIB);
    pdos_audio_close(PDOS_AUDIO_MT32);
    CHECK(!pdos_audio_ready(PDOS_AUDIO_TANDY) && !pdos_audio_ready(PDOS_AUDIO_ADLIB) &&
              !pdos_audio_ready(PDOS_AUDIO_MT32),
          "audio: closed");
    pdos_audio_set_synth(NULL);
    (void)hh_set_dos_source(NULL);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_snd <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (load(dos) != 0) {
        CHECK(0, "the pinned ISOUND.CVL in %s", dos);
        free(g_cvl);
        return pdos_check_finish("test_pdos_snd");
    }
    test_rejects();
    test_tune3();
    test_priorities();
    test_determinism();
    test_audio(dos);
    test_audio_mt32(dos);
    test_tandy(dos);
    test_opl();
    test_adlib(dos);
    test_mt32(dos);
    test_mt32_roms(argv[1]);
    free(g_cvl);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_snd");
}
