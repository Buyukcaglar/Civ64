/*
 * test_patari_audio.c - the Atari ST audio source (OPT-AUDIO-ATARI-02..05, docs/atari-audio-record.md 6): the
 * YM2149F model on hand-set registers (present/patari_ym.c), the map of the Win16 sound ids, and the driver of
 * GAME.PRG (present/patari_music.c) through the source (present/patari_audio.c), GAME.PRG read at run time from
 * build\ataridata, else the local _references\atarist\data copy (those parts skipped when neither is there).  No
 * byte of the program is in the repository; the vectors are hand-written.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/patari_audio.h"
#include "../present/patari_music.h"
#include "../present/patari_ym.h"
#include "civ_layout.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define RATE PATARI_YM_RATE
static int16_t g_pcm[RATE * 4u];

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

/* ---- the chip ---------------------------------------------------------------------------------------------- */

static size_t run(PatariYm *y, size_t frames, int16_t *out)
{
    return patari_ym_run(y, (uint64_t)frames * PATARI_YM_TICKS_PER_SAMPLE, out, frames);
}

static void tone_a(PatariYm *y, unsigned period, unsigned volume)
{
    patari_ym_reset(y);
    patari_ym_write(y, 0u, (uint8_t)(period & 0xFFu));
    patari_ym_write(y, 1u, (uint8_t)(period >> 8));
    patari_ym_write(y, 7u, 0x3Eu);                  /* tone A only */
    patari_ym_write(y, 8u, (uint8_t)volume);
}

static void test_ym(void)
{
    PatariYm y;
    size_t n, i;
    unsigned r;
    double v15, v14;
    char h1[65], h2[65];

    patari_ym_reset(&y);
    patari_ym_write(&y, 7u, 0x3Fu);                 /* tone and noise off: a constant 1 */
    patari_ym_write(&y, 8u, 15u);
    CHECK(patari_ym_level(&y) == 8191, "volume 15 of a channel held at 1: %d", patari_ym_level(&y));
    patari_ym_write(&y, 8u, 7u);
    CHECK(patari_ym_level(&y) == 517, "volume 7 (step 15): %d", patari_ym_level(&y));
    patari_ym_write(&y, 8u, 0x1Fu);
    CHECK(patari_ym_level(&y) == 0, "the envelope's volume (never started): %d", patari_ym_level(&y));
    patari_ym_write(&y, 8u, 0u);
    patari_ym_write(&y, 9u, 15u);
    patari_ym_write(&y, 10u, 15u);
    CHECK(patari_ym_level(&y) == 2 * 8191, "channels B and C summed: %d", patari_ym_level(&y));
    patari_ym_write(&y, 16u, 15u);
    CHECK(patari_ym_level(&y) == 2 * 8191, "register 16 is not the chip's");

    /* 8,021,247 / (64 * 284) = 441.3 Hz */
    tone_a(&y, 284u, 15u);
    n = run(&y, RATE, g_pcm);
    r = rises(g_pcm, n);
    CHECK(n == RATE && r >= 440u && r <= 442u, "period 284: %u rises in a second (441)", r);
    tone_a(&y, 0x1000u + 284u, 15u);                /* the period's upper bits are not the chip's */
    n = run(&y, RATE, g_pcm);
    CHECK(rises(g_pcm, n) == r, "a 12-bit period: %u", rises(g_pcm, n));
    v15 = rms(g_pcm + RATE / 2u, RATE / 2u);
    tone_a(&y, 284u, 14u);
    n = run(&y, RATE, g_pcm);
    v14 = rms(g_pcm + RATE / 2u, RATE / 2u);
    CHECK(v14 > 0.0 && v15 / v14 > 1.9 && v15 / v14 < 2.1, "a volume step is 3 dB: power ratio %.3f", v15 / v14);
    tone_a(&y, 284u, 0u);
    n = run(&y, RATE, g_pcm);
    CHECK(peak(g_pcm, n) == 0, "volume 0: %d", peak(g_pcm, n));

    /* the noise alone on A: no period, many crossings */
    patari_ym_reset(&y);
    patari_ym_write(&y, 6u, 1u);
    patari_ym_write(&y, 7u, 0x37u);
    patari_ym_write(&y, 8u, 15u);
    n = run(&y, RATE, g_pcm);
    r = rises(g_pcm, n);
    CHECK(r > 2000u && rms(g_pcm, n) > 1.0e6, "noise: %u rises, mean square %.0f", r, rms(g_pcm, n));
    patari_ym_write(&y, 6u, 31u);
    n = run(&y, RATE, g_pcm);
    CHECK(rises(g_pcm, n) < r, "a longer noise period crosses less: %u", rises(g_pcm, n));

    /* the constant 1 is DC: the high-pass takes it away */
    patari_ym_reset(&y);
    patari_ym_write(&y, 7u, 0x3Fu);
    patari_ym_write(&y, 8u, 15u);
    n = run(&y, RATE * 2u, g_pcm);
    CHECK(peak(g_pcm, 1u) > 4000 && peak(g_pcm + n - 100u, 100u) < 100, "DC removed: %d then %d", peak(g_pcm, 1u),
          peak(g_pcm + n - 100u, 100u));

    /* the same samples in any blocks */
    tone_a(&y, 123u, 13u);
    patari_ym_write(&y, 2u, 77u);
    patari_ym_write(&y, 6u, 5u);
    patari_ym_write(&y, 7u, 0x2Cu);                 /* tone A, tone B and noise B, noise C */
    patari_ym_write(&y, 9u, 11u);
    patari_ym_write(&y, 10u, 9u);
    n = run(&y, RATE, g_pcm);
    sha256_hex((const uint8_t *)g_pcm, n * sizeof *g_pcm, h1);
    tone_a(&y, 123u, 13u);
    patari_ym_write(&y, 2u, 77u);
    patari_ym_write(&y, 6u, 5u);
    patari_ym_write(&y, 7u, 0x2Cu);
    patari_ym_write(&y, 9u, 11u);
    patari_ym_write(&y, 10u, 9u);
    for (i = 0u; i < RATE; i += 441u) (void)run(&y, 441u, g_pcm + i);
    sha256_hex((const uint8_t *)g_pcm, RATE * sizeof *g_pcm, h2);
    CHECK(strcmp(h1, h2) == 0, "a second in one block and in blocks of 441: %.16s / %.16s", h1, h2);
    CHECK(patari_ym_run(&y, PATARI_YM_TICKS_PER_SAMPLE * 3u, g_pcm, 2u) == 2u && y.pos == 0u,
          "no room for a third sample: it stops before it");
}

/* ---- the map --------------------------------------------------------------------------------------------- */

static void test_map(void)
{
    int theme[PATARI_AUDIO_CIVS], alt[PATARI_AUDIO_CIVS];
    unsigned c;
    for (c = 0u; c < PATARI_AUDIO_CIVS; c++) {
        theme[c] = -1;
        alt[c] = -1;
    }
    CHECK(PATARI_AUDIO_WIN16_CIVS == VA_g_civAttributes && PATARI_AUDIO_WIN16_CIV_SIZE == SZ_CivAttributes &&
              PATARI_AUDIO_CIVS == GN_g_civAttributes && PATARI_AUDIO_WIN16_THEME == OF_CivAttributes_themeSoundId &&
              PATARI_AUDIO_WIN16_ALT == OF_CivAttributes_altThemeSoundId,
          "the Win16 civilizations' layout is civ_layout.h's");
    CHECK(patari_audio_map(0, 0u, theme, alt) == 0x19 && patari_audio_map(1, 0u, theme, alt) == 0x1A &&
              patari_audio_map(2, 0u, theme, alt) == -1 && patari_audio_map(3, 0u, theme, alt) == 1 &&
              patari_audio_map(4, 0u, theme, alt) == 0x11,
          "0 clears, 1 fades, 2 none, 3 the title, 4 _MapMessage's tune");
    CHECK(patari_audio_map(0x21, 0u, theme, alt) == 0 && patari_audio_map(0x22, 0u, theme, alt) == 0 &&
              patari_audio_map(0x23, 0u, theme, alt) == 0x0E && patari_audio_map(0x24, 0u, theme, alt) == 0 &&
              patari_audio_map(0x25, 0u, theme, alt) == 0,
          "21h..25h: the tune request 0, 23h the sad tune");
    CHECK(patari_audio_map(0x26, 0u, theme, alt) == 0x12 && patari_audio_map(0x27, 0u, theme, alt) == 0x13 &&
              patari_audio_map(0x28, 0u, theme, alt) == 0x14 && patari_audio_map(0x29, 0u, theme, alt) == 0x15 &&
              patari_audio_map(0x2A, 0u, theme, alt) == 0x16 && patari_audio_map(0x2B, 0u, theme, alt) == 0x17 &&
              patari_audio_map(0x2C, 0u, theme, alt) == 0x18,
          "the combats, the explosion and the city view as the Atari effects");
    CHECK(patari_audio_map(45, 0u, theme, alt) == -1 && patari_audio_map(46, 0u, theme, alt) == -1 &&
              patari_audio_map(-1, 0u, theme, alt) == -1,
          "45 and others: none");
    CHECK(patari_audio_map(0x22, PATARI_AUDIO_RA_ARRIVAL, theme, alt) == -1 &&
              patari_audio_map(3, PATARI_AUDIO_RA_ARRIVAL, theme, alt) == 1 &&
              patari_audio_map(3, PATARI_AUDIO_RA_REPLAY, theme, alt) == -1 &&
              patari_audio_map(1, PATARI_AUDIO_RA_REPLAY, theme, alt) == -1,
          "the arrival's 22h and the replay's calls: none");
    if (!patari_audio_ready()) {
        theme[3] = 7;
        CHECK(patari_audio_map(7, 0u, theme, alt) == -1, "a leader without the open source: none");
    }
}

/* ---- the driver -------------------------------------------------------------------------------------------- */

static char g_dir[1100];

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

/* a GAME.PRG whose first byte is changed (the edition check) */
static int bad_read(void *ctx, const char *name, uint8_t *buf, uint32_t capacity)
{
    int n = folder_read(ctx, name, buf, capacity);
    if (buf != NULL && n > 0) buf[0] ^= 1u;
    return n;
}

static int find_data(const char *gamedata)
{
    char try1[1100], full[1100];
    snprintf(try1, sizeof try1, "%s\\..\\ataridata", gamedata);
    if (_fullpath(full, try1, sizeof full) != NULL) snprintf(g_dir, sizeof g_dir, "%s", full);
    if (folder_read(NULL, "game.prg", NULL, 0u) > 0) return 0;
    snprintf(try1, sizeof try1, "%s\\..\\..\\..\\..\\_references\\atarist\\data", gamedata);
    if (_fullpath(full, try1, sizeof full) != NULL) snprintf(g_dir, sizeof g_dir, "%s", full);
    return folder_read(NULL, "game.prg", NULL, 0u) > 0 ? 0 : -1;
}

#define S PATARI_MUSIC_BLOCK
static unsigned at(uint32_t a)
{
    return patari_audio_byte(a);
}

static unsigned active(void)
{
    return at(S + 0x20u + 0x37u) | at(S + 0x5Au + 0x37u) | at(S + 0x94u + 0x37u) | at(S + 0xCEu + 0x37u);
}

/* the source opened again and `id` given: `seconds` (at most 4) rendered */
static void play(int id, unsigned seconds)
{
    (void)patari_audio_open(folder_read, NULL);
    patari_audio_event(id);
    (void)patari_audio_render(g_pcm, RATE * seconds);
}

static void test_source(void)
{
    int theme[PATARI_AUDIO_CIVS], alt[PATARI_AUDIO_CIVS];
    unsigned c, t, quiet = 0u, ended = 0u;
    char h1[65], h2[65];
    size_t i;

    CHECK(patari_audio_open(bad_read, NULL) != 0 && !patari_audio_ready(), "another program: the source stays closed");
    CHECK(patari_audio_open(folder_read, NULL) == 0 && patari_audio_ready(), "the source opens on %s", g_dir);
    if (!patari_audio_ready()) return;
    CHECK(at(0x6971Cu) == 0u && at(0x6971Du) == 1u, "_MUSIC_FLAG is 1");
    CHECK(at(S + 6u) == 0u && at(S + 7u) == 0x10u && at(S + 0x20u) == 0u && at(S + 0x22u) == 1u &&
              at(S + 0x5Au) == 2u && at(S + 0x94u) == 4u && at(S + 0xCEu) == 4u,
          "the block as the program holds it: the master 10h, the channels' registers A 0/1, B 2, C and effect 4");

    /* the leaders: the Atari civilization records' tunes (civ 0 and 8 none) */
    for (c = 0u; c < PATARI_AUDIO_CIVS; c++) {
        theme[c] = 5 + (int)c;
        alt[c] = 19 + (int)c;
    }
    CHECK(patari_audio_map(5 + 1, 0u, theme, alt) == 2 && patari_audio_map(5 + 2, 0u, theme, alt) == 15 &&
              patari_audio_map(5 + 13, 0u, theme, alt) == 6 && patari_audio_map(5 + 0, 0u, theme, alt) == 0 &&
              patari_audio_map(5 + 8, 0u, theme, alt) == 0,
          "themes: Caesar 2, Hammurabi 15, Mao 6, civ 0 and 8 the tune request 0");
    CHECK(patari_audio_map(19 + 1, 0u, theme, alt) == 2 && patari_audio_map(19 + 13, 0u, theme, alt) == 6,
          "alternative themes: the same tunes");
    theme[2] = -1;
    theme[6] = 7;
    theme[9] = 7;
    CHECK(patari_audio_map(7, 0u, theme, alt) == 7, "the first civilization with the theme: Alexander (6) 7");

    (void)patari_audio_render(g_pcm, RATE);
    CHECK(peak(g_pcm, RATE) == 0, "silence before an event: %d", peak(g_pcm, RATE));

    /* every tune plays, and keeps playing */
    for (t = 1u; t <= 17u; t++) {
        play((int)t, 3u);
        if (at(S + 1u) != t || active() == 0u || rms(g_pcm + RATE, RATE * 2u) < 1.0e4) {
            printf("  tune %u: current %u, active %u, mean square %.0f\n", t, at(S + 1u), active(),
                   rms(g_pcm + RATE, RATE * 2u));
            quiet++;
        }
    }
    CHECK(quiet == 0u, "the 17 tunes play for 3 seconds: %u not", quiet);
    play(0x12, 0u);
    CHECK(at(S + 2u) == 1u && at(S + 3u) == 0u, "an effect requested: 1, current at the next vertical blank");

    /* the fade: the master down every 20 vertical blanks, then everything stopped */
    play(1, 1u);
    patari_audio_event(0x1A);
    (void)patari_audio_render(g_pcm, RATE * 4u);
    CHECK(at(S + 4u) == 20u && at(S + 7u) < 0x10u && at(S + 7u) > 0u, "fading: the master %u", at(S + 7u));
    (void)patari_audio_render(g_pcm, RATE * 4u);
    CHECK(at(S + 1u) == 0u && active() == 0u && at(S + 7u) == 0u && peak(g_pcm + RATE * 3u, RATE) < 100,
          "faded out: current %u, active %u, then silence (%d)", at(S + 1u), active(), peak(g_pcm + RATE * 3u, RATE));

    /* the effects 1..5 play on channel C and end; 6 and 7 are dropped */
    for (t = 0x12u; t <= 0x16u; t++) {
        play((int)t, 1u);
        if (peak(g_pcm, RATE) == 0) {
            printf("  effect %02Xh: current %u, peak %d\n", t, at(S + 3u), peak(g_pcm, RATE));
            quiet++;
        }
        for (c = 0u; c < 15u && at(S + 3u) != 0u; c++) (void)patari_audio_render(g_pcm, RATE);
        if (at(S + 3u) == 0u) ended++;
        else printf("  effect %02Xh still playing after 16 seconds\n", t);
    }
    CHECK(quiet == 0u && ended == 5u, "the effects 12h..16h play (%u not) and end (%u of 5)", quiet, ended);
    play(0x17, 2u);
    CHECK(at(S + 3u) == 0u && peak(g_pcm, RATE * 2u) == 0, "effect 17h dropped: silence");
    play(0x18, 2u);
    CHECK(at(S + 3u) == 0u && peak(g_pcm, RATE * 2u) == 0, "effect 18h dropped: silence");
    play(0x13, 0u);
    (void)patari_audio_render(g_pcm, 1000u);
    patari_audio_event(0x14);
    (void)patari_audio_render(g_pcm, 1000u);
    CHECK(at(S + 3u) == 2u, "a higher effect waits: current %u", at(S + 3u));
    patari_audio_event(0x12);
    (void)patari_audio_render(g_pcm, 1000u);
    CHECK(at(S + 3u) == 1u, "a lower one takes over: current %u", at(S + 3u));

    /* 19h: the requests and the current tune and effect cleared */
    play(1, 1u);
    patari_audio_event(0x19);
    CHECK(at(S + 0u) == 0u && at(S + 1u) == 0u && at(S + 2u) == 0u && at(S + 3u) == 0u, "19h clears S+0..3");
    patari_audio_event(0x1B);
    patari_audio_event(0x40);
    CHECK(at(S + 0u) == 0u && at(S + 2u) == 0u && at(S + 4u) == 0u, "1Bh and above: nothing");

    /* the same samples in any blocks */
    play(2, 2u);
    sha256_hex((const uint8_t *)g_pcm, RATE * 2u * sizeof *g_pcm, h1);
    (void)patari_audio_open(folder_read, NULL);
    patari_audio_event(2);
    for (i = 0u; i < RATE * 2u; i += 441u) (void)patari_audio_render(g_pcm + i, 441u);
    sha256_hex((const uint8_t *)g_pcm, RATE * 2u * sizeof *g_pcm, h2);
    CHECK(strcmp(h1, h2) == 0, "Caesar's 2 seconds in one block and in blocks of 441: %.16s / %.16s", h1, h2);
    patari_audio_close();
    CHECK(!patari_audio_ready() && patari_audio_byte(S + 6u) == 0u, "closed");
    (void)patari_audio_render(g_pcm, 100u);
    CHECK(peak(g_pcm, 100u) == 0, "silence while closed");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_patari_audio <gamedata> <outdir>\n");
        return 2;
    }
    test_ym();
    test_map();
    if (find_data(argv[1]) != 0) {
        printf("SKIP: GAME.PRG (build\\ataridata or _references\\atarist\\data) is not there\n");
    } else {
        test_source();
    }
    patari_audio_close();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_patari_audio");
}
