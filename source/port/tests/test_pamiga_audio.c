/*
 * test_pamiga_audio.c - the Amiga audio source (OPT-AUDIO-AMIGA-02..05, docs/amiga-audio-record.md 6): Paula and
 * the A500 filters on hand-made samples (present/pamiga_paula.c), and the player of hunk 111 (present/pamiga_med.c)
 * and the source (present/pamiga_audio.c) on the release's 23 MED modules, read at run time from build\amigadata,
 * else the local _references\amiga\data copy (those parts skipped when neither is there).  No module byte is in the
 * repository; the vectors are hand-written.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/pamiga_audio.h"
#include "../present/pamiga_med.h"
#include "../present/pamiga_paula.h"
#include "../present/pamiga_tunes.h"
#include "../res/amiga_resource.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define RATE PAMIGA_PAULA_RATE
static int16_t g_pcm[RATE * 4u];

/* ---- Paula ------------------------------------------------------------------------------------------------- */

static size_t run(PamigaPaula *p, size_t frames, int16_t *out)
{
    return pamiga_paula_run(p, (uint64_t)frames * PAMIGA_PAULA_TICKS_PER_SAMPLE, out, frames);
}

static int peak(const int16_t *s, size_t n)
{
    int m = 0;
    size_t i;
    for (i = 0u; i < n; i++) {
        int v = s[i] < 0 ? -s[i] : s[i];
        if (v > m) m = v;
    }
    return m;
}

static double rms(const int16_t *s, size_t n)
{
    double e = 0.0;
    size_t i;
    for (i = 0u; i < n; i++) e += (double)s[i] * s[i];
    return n != 0u ? e / (double)n : 0.0;          /* the mean square; compared as ratios */
}

static unsigned rises(const int16_t *s, size_t n)
{
    unsigned c = 0u;
    size_t i;
    for (i = 1u; i < n; i++) c += s[i - 1u] < 0 && s[i] >= 0;
    return c;
}

static void tone(PamigaPaula *p, const uint8_t *mem, uint32_t size, uint16_t per, uint16_t vol)
{
    pamiga_paula_reset(p, mem, size);
    pamiga_paula_lc(p, 0u, 0u);
    pamiga_paula_len(p, 0u, (uint16_t)(size / 2u));
    pamiga_paula_per(p, 0u, per);
    pamiga_paula_vol(p, 0u, vol);
    pamiga_paula_dmacon(p, 0x8001u);
}

static void test_paula(void)
{
    static const uint8_t square[8] = {100, 100, 100, 100, 156, 156, 156, 156};     /* +100 x4, -100 x4 */
    static const uint8_t high[2] = {127, 128};                                      /* +127, -128 */
    static uint8_t latch[64];
    PamigaPaula p;
    size_t n, i;
    unsigned r;
    int pk64, pk32;
    double on, off;
    char h1[65], h2[65];

    pamiga_paula_reset(&p, NULL, 0u);
    n = run(&p, RATE, g_pcm);
    CHECK(n == RATE && peak(g_pcm, n) == 0, "Paula at rest: %zu samples, peak %d", n, peak(g_pcm, n));

    /* 3,546,895 / (1007 * 8) = 440.28 Hz */
    tone(&p, square, sizeof square, 1007u, 64u);
    n = run(&p, RATE, g_pcm);
    r = rises(g_pcm + RATE / 10u, RATE - RATE / 10u);
    pk64 = peak(g_pcm + RATE / 2u, RATE / 2u);
    CHECK(r >= 392u && r <= 401u, "a 440.28 Hz square: %u rises in 0.9 s", r);
    CHECK(pk64 >= 5000 && pk64 <= 7400, "its peak at volume 64: %d (level 6,400 before the filters)", pk64);
    tone(&p, square, sizeof square, 1007u, 32u);
    (void)run(&p, RATE, g_pcm);
    pk32 = peak(g_pcm + RATE / 2u, RATE / 2u);
    CHECK(pk32 * 2 >= pk64 - 4 && pk32 * 2 <= pk64 + 4, "volume 32 halves it: %d against %d", pk32, pk64);
    tone(&p, square, sizeof square, 1007u, 0x40u | 0x10u);
    (void)run(&p, RATE, g_pcm);
    CHECK(peak(g_pcm + RATE / 2u, RATE / 2u) == pk64, "AUDxVOL bit 6 is 64: %d", peak(g_pcm + RATE / 2u, RATE / 2u));
    tone(&p, square, sizeof square, 1007u, 0u);
    (void)run(&p, RATE, g_pcm);
    CHECK(peak(g_pcm, RATE) == 0, "volume 0 is silent: %d", peak(g_pcm, RATE));

    /* 15.7 kHz: the LED filter takes most of it */
    tone(&p, high, sizeof high, 113u, 64u);
    (void)run(&p, RATE / 2u, g_pcm);
    off = rms(g_pcm + RATE / 4u, RATE / 4u);
    tone(&p, high, sizeof high, 113u, 64u);
    pamiga_paula_led(&p, 1);
    (void)run(&p, RATE / 2u, g_pcm);
    on = rms(g_pcm + RATE / 4u, RATE / 4u);
    CHECK(off > 0.0 && on * 9.0 < off, "15.7 kHz with the LED filter: mean square %.0f against %.0f", on, off);

    /* LC and LEN are latches: a pass of one silent word at 1,000 samples a second, then the loud loop */
    memset(latch, 0, sizeof latch);
    for (i = 8u; i < sizeof latch; i++) latch[i] = (uint8_t)((i & 2u) != 0u ? 120 : 136);
    pamiga_paula_reset(&p, latch, sizeof latch);
    pamiga_paula_lc(&p, 0u, 0u);
    pamiga_paula_len(&p, 0u, 1u);
    pamiga_paula_per(&p, 0u, 3547u);
    pamiga_paula_vol(&p, 0u, 64u);
    pamiga_paula_dmacon(&p, 0x8001u);
    pamiga_paula_lc(&p, 0u, 8u);
    pamiga_paula_len(&p, 0u, 28u);
    (void)run(&p, RATE / 100u, g_pcm);
    CHECK(peak(g_pcm, 80u) == 0 && peak(g_pcm + 100u, 300u) > 1000,
          "the new LC/LEN after the pass: %d in the first 1.8 ms, %d after", peak(g_pcm, 80u), peak(g_pcm + 100u, 300u));
    pamiga_paula_dmacon(&p, 0x0001u);
    (void)run(&p, RATE, g_pcm);
    CHECK(peak(g_pcm + RATE / 2u, RATE / 2u) <= 2, "DMA off: the output at rest (%d)", peak(g_pcm + RATE / 2u, RATE / 2u));

    /* bit 0 of LC is not wired; a word outside memory reads 0 */
    tone(&p, square, sizeof square, 1007u, 64u);
    pamiga_paula_lc(&p, 0u, 1u);
    pamiga_paula_dmacon(&p, 0x0001u);
    pamiga_paula_dmacon(&p, 0x8001u);
    (void)run(&p, RATE, g_pcm);
    CHECK(peak(g_pcm + RATE / 2u, RATE / 2u) == pk64, "an odd LC plays from the word: %d", peak(g_pcm + RATE / 2u, RATE / 2u));
    tone(&p, square, sizeof square, 1007u, 64u);
    pamiga_paula_dmacon(&p, 0x0001u);
    pamiga_paula_lc(&p, 0u, 4096u);
    pamiga_paula_dmacon(&p, 0x8001u);
    (void)run(&p, RATE, g_pcm);
    CHECK(peak(g_pcm + RATE / 2u, RATE / 2u) <= 2, "outside memory: silence (%d)", peak(g_pcm + RATE / 2u, RATE / 2u));

    /* any block sizes give the same output */
    tone(&p, square, sizeof square, 1007u, 64u);
    (void)run(&p, RATE, g_pcm);
    sha256_hex((const uint8_t *)g_pcm, RATE * sizeof *g_pcm, h1);
    tone(&p, square, sizeof square, 1007u, 64u);
    for (i = 0u; i < RATE;) {
        size_t k = 1u + (i * 7u) % 613u;
        if (k > RATE - i) k = RATE - i;
        i += run(&p, k, g_pcm + i);
    }
    sha256_hex((const uint8_t *)g_pcm, RATE * sizeof *g_pcm, h2);
    CHECK(strcmp(h1, h2) == 0, "Paula: the same output in any block sizes");
}

/* ---- the modules ------------------------------------------------------------------------------------------- */

static char g_dir[1100];
static AmigaBuffer g_mod[PAMIGA_TUNE_COUNT];

static int folder_read(void *ctx, const char *name, uint8_t *buf, uint32_t capacity)
{
    char path[1300];
    FILE *f;
    long size;
    int got = -1;
    (void)ctx;
    snprintf(path, sizeof path, "%s\\%s", g_dir, name);
    f = fopen(path, "rb");
    if (f == NULL) return -1;
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0) {
        if (buf == NULL) got = (int)size;
        else if ((uint32_t)size <= capacity && fread(buf, 1, (size_t)size, f) == (size_t)size) got = (int)size;
    }
    fclose(f);
    return got;
}

static int find_data(const char *gamedata)
{
    char try1[1100], full[1100];
    snprintf(try1, sizeof try1, "%s\\..\\amigadata", gamedata);
    if (_fullpath(full, try1, sizeof full) != NULL) snprintf(g_dir, sizeof g_dir, "%s", full);
    if (folder_read(NULL, "title", NULL, 0u) > 0) return 0;
    snprintf(try1, sizeof try1, "%s\\..\\..\\..\\..\\_references\\amiga\\data", gamedata);
    if (_fullpath(full, try1, sizeof full) != NULL) snprintf(g_dir, sizeof g_dir, "%s", full);
    return folder_read(NULL, "title", NULL, 0u) > 0 ? 0 : -1;
}

static int load_modules(void)
{
    unsigned i;
    for (i = 0u; i < PAMIGA_TUNE_COUNT; i++) {
        int n = folder_read(NULL, pamiga_tune_files[i].name, NULL, 0u);
        uint8_t *raw;
        if (n <= 0) return -1;
        raw = (uint8_t *)malloc((size_t)n);
        if (raw == NULL || folder_read(NULL, pamiga_tune_files[i].name, raw, (uint32_t)n) != n ||
            amiga_resource_unpack(raw, (uint32_t)n, &g_mod[i]) != AMIGA_RESOURCE_OK) {
            free(raw);
            return -1;
        }
        free(raw);
    }
    return 0;
}

static int tune_index(const char *name)
{
    unsigned i;
    for (i = 0u; i < PAMIGA_TUNE_COUNT; i++)
        if (strcmp(pamiga_tune_files[i].name, name) == 0) return (int)i;
    return -1;
}

static uint32_t be32(const uint8_t *b, uint32_t at)
{
    return ((uint32_t)b[at] << 24) | ((uint32_t)b[at + 1u] << 16) | ((uint32_t)b[at + 2u] << 8) | b[at + 3u];
}

static void test_check(void)
{
    unsigned i, ok = 0u;
    uint8_t *copy;
    const AmigaBuffer *t = &g_mod[0];
    for (i = 0u; i < PAMIGA_TUNE_COUNT; i++) {
        ok += g_mod[i].size == pamiga_tune_files[i].unpacked_size && pamiga_med_check(g_mod[i].data, g_mod[i].size) == 0;
    }
    CHECK(ok == PAMIGA_TUNE_COUNT, "the release's modules pass the check: %u of %u", ok, (unsigned)PAMIGA_TUNE_COUNT);
    CHECK(pamiga_med_check(t->data, t->size / 2u) != 0, "a truncated module fails");
    CHECK(pamiga_med_check(NULL, 0u) != 0, "no module fails");
    copy = (uint8_t *)malloc(t->size);
    if (copy == NULL) return;
    memcpy(copy, t->data, t->size);
    copy[0] = 'X';
    CHECK(pamiga_med_check(copy, t->size) != 0, "not MMD0: fails");
    memcpy(copy, t->data, t->size);
    copy[8] = 0x7Fu;                                    /* the song pointer outside */
    CHECK(pamiga_med_check(copy, t->size) != 0, "a song outside the module fails");
    memcpy(copy, t->data, t->size);
    copy[be32(copy, 8u) + 0x313u] = 0u;                 /* no instruments */
    CHECK(pamiga_med_check(copy, t->size) != 0, "no instruments: fails");
    free(copy);
}

/* a module with padding, as the source keeps it */
static uint8_t *padded(unsigned i)
{
    uint8_t *b = (uint8_t *)calloc(g_mod[i].size + PAMIGA_MED_PAD, 1u);
    if (b != NULL) memcpy(b, g_mod[i].data, g_mod[i].size);
    return b;
}

static void test_player(void)
{
    static PamigaMed m;
    int e = tune_index("evoltn");
    uint8_t *mod;
    uint32_t song, blocks, lines0, k, total = 0u, len;
    const uint8_t *d;
    if (e < 0 || (mod = padded((unsigned)e)) == NULL) return;
    d = g_mod[e].data;
    song = be32(d, 8u);
    blocks = be32(d, 0x10u);
    pamiga_med_init(&m);
    CHECK(pamiga_med_period(&m) == 0u && m.latch == 470000u / 33u && m.state == 0u,
          "InitPlayer: the timer stopped at tempo 33 (latch %u)", m.latch);
    pamiga_med_play(&m, mod, g_mod[e].size);
    CHECK(m.state == 2u && m.running && pamiga_med_period(&m) == 470000u / 33u + 1u && m.line == 0u &&
              m.block == d[song + 0x1FCu] && m.tempo2 == 5u,
          "PlayModule evoltn: state %u, period %u E clocks, line %u, block %u, %u ticks a line", m.state,
          pamiga_med_period(&m), m.line, m.block, m.tempo2);
    /* evoltn has no command: each line takes 5 underflows, the first plays line 0 */
    lines0 = d[be32(d, blocks + 4u * d[song + 0x1FCu]) + 1u] + 1u;
    for (k = 0u; k < lines0 * 5u + 1u; k++) pamiga_med_interrupt(&m);
    CHECK(m.pos == 1u && m.line == 1u && m.block == d[song + 0x1FDu],
          "after block 0's %u lines: position %u, line %u, block %u", lines0, m.pos, m.line, m.block);
    len = ((uint32_t)d[song + 0x1FAu] << 8) | d[song + 0x1FBu];
    for (k = 0u; k < len; k++) total += d[be32(d, blocks + 4u * d[song + 0x1FCu + k]) + 1u] + 1u;
    for (k = lines0 * 5u + 1u; k < total * 5u + 1u; k++) pamiga_med_interrupt(&m);
    CHECK(m.pos == 0u && m.line == 1u && m.state == 2u, "after the song's %u lines it starts again: position %u, line %u",
          total, m.pos, m.line);
    CHECK(m.paula.led == 1u, "evoltn's flags 03h: the LED filter on");
    pamiga_med_stop(&m);
    CHECK(m.state == 0u && !m.running && m.mod == NULL && !m.paula.ch[0].on && !m.paula.ch[1].on &&
              !m.paula.ch[2].on && !m.paula.ch[3].on,
          "StopPlayer: the timer stopped, every channel off");
    e = tune_index("shaka");
    if (e >= 0) {
        uint8_t *s = padded((unsigned)e);
        if (s != NULL) {
            pamiga_med_play(&m, s, g_mod[e].size);
            CHECK(m.paula.led == 0u, "shaka's flags 02h: the LED filter off");
            pamiga_med_stop(&m);
            free(s);
        }
    }
    e = tune_index("alexander");
    if (e >= 0) {
        uint8_t *s = padded((unsigned)e);
        if (s != NULL) {
            pamiga_med_play(&m, s, g_mod[e].size);
            CHECK(m.latch == 31333u, "alexander's tempo 15: the latch %u (470,000 / 15)", m.latch);
            pamiga_med_stop(&m);
            free(s);
        }
    }
    /* tempos 1..10 from BABF0 (no module of the release has one): evoltn with tempo 6 */
    mod[song + 0x2FCu] = 0u;
    mod[song + 0x2FDu] = 6u;
    pamiga_med_play(&m, mod, g_mod[tune_index("evoltn")].size);
    CHECK(m.latch == 14500u, "tempo 6: the latch %u from BABF0", m.latch);
    pamiga_med_stop(&m);
    free(mod);
}

static void test_source(void)
{
    unsigned i, sounding = 0u, quiet = 0u;
    int id, bad = 0;
    char h1[65], h2[65];
    size_t k;
    CHECK(pamiga_audio_open(NULL, NULL) != 0 && !pamiga_audio_ready(), "no reader: closed");
    CHECK(pamiga_audio_open(folder_read, NULL) == 0 && pamiga_audio_ready(), "the source opens on %s", g_dir);
    if (!pamiga_audio_ready()) return;
    CHECK(pamiga_audio_tune(5) == pamiga_audio_tune(19) && pamiga_audio_tune(5) == tune_index("lincoln") &&
              pamiga_audio_tune(18) == tune_index("saladin") && pamiga_audio_tune(33) == tune_index("war") &&
              pamiga_audio_tune(36) == tune_index("war") && pamiga_audio_tune(38) == tune_index("sword") &&
              pamiga_audio_tune(43) == tune_index("explode") && pamiga_audio_tune(44) == tune_index("building") &&
              pamiga_audio_tune(37) < 0 && pamiga_audio_tune(45) < 0 && pamiga_audio_tune(3) == tune_index("title"),
          "hunk 110's table: the leaders twice, war twice, SWORD/EXPLODE, 37 and 45 none");
    (void)pamiga_audio_render(g_pcm, RATE);
    CHECK(peak(g_pcm, RATE) == 0, "silence before an event: %d", peak(g_pcm, RATE));
    pamiga_audio_event(3);
    CHECK(pamiga_audio_state() == 2, "id 3 plays Title: state %d", pamiga_audio_state());
    (void)pamiga_audio_render(g_pcm, RATE * 4u);
    printf("Title's first 4 s: peak %d, mean square %.0f\n", peak(g_pcm, RATE * 4u), rms(g_pcm, RATE * 4u));
    CHECK(peak(g_pcm, RATE * 4u) > 2000, "Title sounds: peak %d", peak(g_pcm, RATE * 4u));
    pamiga_audio_event(2);
    CHECK(pamiga_audio_state() == 2, "id 2 (the query) changes nothing");
    pamiga_audio_event(1);
    CHECK(pamiga_audio_state() == 0, "id 1 stops: state %d", pamiga_audio_state());
    (void)pamiga_audio_render(g_pcm, RATE);
    CHECK(peak(g_pcm + RATE / 2u, RATE / 2u) <= 2, "silence after the stop: %d", peak(g_pcm + RATE / 2u, RATE / 2u));
    /* every module sounds within 6 s; ids without one stop */
    for (i = 0u; i < PAMIGA_TUNE_COUNT; i++) {
        for (id = 3; id <= 45 && pamiga_audio_tune(id) != (int)i; id++) {
        }
        pamiga_audio_event(id);
        (void)pamiga_audio_render(g_pcm, RATE * 4u);
        if (peak(g_pcm, RATE * 4u) > 1000) sounding++;
        else printf("quiet: %s (id %d), peak %d\n", pamiga_tune_files[i].name, id, peak(g_pcm, RATE * 4u));
        (void)pamiga_audio_render(g_pcm, RATE * 2u);
    }
    CHECK(sounding == PAMIGA_TUNE_COUNT, "each module sounds in its first 4 s: %u of %u", sounding,
          (unsigned)PAMIGA_TUNE_COUNT);
    pamiga_audio_event(37);
    CHECK(pamiga_audio_state() == 0, "id 37 (no name) stops only");
    pamiga_audio_event(45);
    (void)pamiga_audio_render(g_pcm, RATE);
    quiet += pamiga_audio_state() == 0 && peak(g_pcm + RATE / 2u, RATE / 2u) <= 2;
    pamiga_audio_event(3);
    pamiga_audio_event(46);
    pamiga_audio_event(-1);
    quiet += pamiga_audio_state() == 2;
    CHECK(quiet == 2u, "id 45 (funkeeee, no file) stops only; ids 46 and -1 change nothing");
    /* every id, and winspace past its play sequence's missing blocks (5..8: about 70 s in) */
    for (id = 0; id <= 50; id++) {
        pamiga_audio_event(id);
        (void)pamiga_audio_render(g_pcm, RATE / 4u);
        bad += (id <= 2 || id == 37 || id >= 45) ? 0 : pamiga_audio_state() != 2;
    }
    CHECK(bad == 0, "ids 3..44 with a module play (%d did not)", bad);
    pamiga_audio_event(34);
    for (k = 0u; k < 40u; k++) (void)pamiga_audio_render(g_pcm, RATE * 3u);
    CHECK(pamiga_audio_state() == 2, "winspace 120 s: still playing, past its play sequence's end");
    /* the same output in any block sizes, each from a fresh source (the filters and Paula keep their state over
     * the sounds) */
    CHECK(pamiga_audio_open(folder_read, NULL) == 0, "opened again");
    pamiga_audio_event(10);
    (void)pamiga_audio_render(g_pcm, RATE * 2u);
    sha256_hex((const uint8_t *)g_pcm, RATE * 2u * sizeof *g_pcm, h1);
    CHECK(pamiga_audio_open(folder_read, NULL) == 0, "opened again");
    pamiga_audio_event(10);
    for (k = 0u; k < RATE * 2u;) {
        size_t n = 1u + (k * 13u) % 997u;
        if (n > RATE * 2u - k) n = RATE * 2u - k;
        (void)pamiga_audio_render(g_pcm + k, n);
        k += n;
    }
    sha256_hex((const uint8_t *)g_pcm, RATE * 2u * sizeof *g_pcm, h2);
    CHECK(strcmp(h1, h2) == 0, "ceasar: the same 2 s in any block sizes");
    pamiga_audio_close();
    CHECK(!pamiga_audio_ready() && pamiga_audio_state() == 0, "closed");
    (void)pamiga_audio_render(g_pcm, 100u);
    CHECK(peak(g_pcm, 100u) == 0, "closed: silence");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    unsigned i;
    if (argc < 3) {
        printf("usage: test_pamiga_audio <gamedata> <outdir>\n");
        return 2;
    }
    test_paula();
    if (find_data(argv[1]) != 0 || load_modules() != 0) {
        printf("SKIP: the Amiga modules (build\\amigadata or _references\\amiga\\data) are not there\n");
    } else {
        test_check();
        test_player();
        test_source();
    }
    for (i = 0u; i < PAMIGA_TUNE_COUNT; i++) amiga_buffer_free(&g_mod[i]);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pamiga_audio");
}
