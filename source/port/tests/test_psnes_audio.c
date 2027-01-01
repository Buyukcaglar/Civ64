/*
 * test_psnes_audio.c - the SNES audio source (OPT-AUDIO-SNES-02..05, docs/snes-audio-record.md 7): the SPC700 on
 * hand-written programs (present/psnes_spc.c), the S-DSP on hand-set registers and a hand-written sample
 * (present/psnes_dsp.c), the map of the Win16 sound ids, and the cartridge's sound program through the source
 * (present/psnes_audio.c), the cartridge image read at run time from build\snesdata\civilization.sfc, else the local
 * _references\snes copy (those parts skipped when neither is there).  No byte of the cartridge is in the repository;
 * the vectors are hand-written.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/psnes_audio.h"
#include "../present/psnes_dsp.h"
#include "../present/psnes_spc.h"
#include "civ_layout.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define RATE PSNES_AUDIO_RATE
static int16_t g_pcm[RATE * 4u];
static PsnesSpc g_spc;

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

/* ---- the CPU ----------------------------------------------------------------------------------------------- */

/* the program `code` at 0200h, run for `steps` instructions: the cycles they took */
static unsigned run_code(const uint8_t *code, size_t n, unsigned steps)
{
    unsigned c = 0u, i;
    psnes_spc_reset(&g_spc, 0x0200u);
    memcpy(g_spc.ram + 0x0200u, code, n);
    for (i = 0u; i < steps; i++) c += psnes_spc_step(&g_spc);
    return c;
}

static void test_cpu(void)
{
    static const uint8_t adc[] = {0x60, 0xE8, 0x7F, 0x88, 0x01};             /* CLRC; MOV A,#7Fh; ADC A,#1 */
    static const uint8_t div[] = {0x8D, 0x12, 0xE8, 0x34, 0xCD, 0x56, 0x9E}; /* MOV Y,#12h; MOV A,#34h; MOV X,#56h; DIV */
    static const uint8_t ovf[] = {0x8D, 0x0F, 0xE8, 0xFF, 0xCD, 0x01, 0x9E}; /* YA 0FFFh / 1: the quotient overflows */
    static const uint8_t mul[] = {0x8D, 0x12, 0xE8, 0x34, 0xCF};             /* MOV Y,#12h; MOV A,#34h; MUL YA */
    static const uint8_t daa[] = {0x60, 0xE8, 0x9A, 0xDF};                   /* CLRC; MOV A,#9Ah; DAA A */
    /* MOV A,#3; MOV 10h,A; DEC 10h; BNE -4 (the DEC); MOV A,#77h */
    static const uint8_t loop[] = {0xE8, 0x03, 0xC4, 0x10, 0x8B, 0x10, 0xD0, 0xFC, 0xE8, 0x77};
    /* MOVW YA from 20h (1234h); ADDW YA,22h (0EDCh): 2110h */
    static const uint8_t addw[] = {0xBA, 0x20, 0x7A, 0x22};
    /* the timer 0 at 2 steps (of 128 cycles): CONTROL 01h; then 255 NOPs */
    static const uint8_t timer[] = {0x8F, 0x02, 0xFA, 0x8F, 0x01, 0xF1};
    unsigned c;

    c = run_code(adc, sizeof adc, 3u);
    CHECK(g_spc.a == 0x80u && (g_spc.psw & 0xCBu) == 0xC8u && c == 6u,
          "7Fh + 1: 80h with N, V and H (psw %02X, %u cycles)", g_spc.psw, c);
    c = run_code(div, sizeof div, 4u);
    CHECK(g_spc.a == 0x36u && g_spc.y == 0x10u && (g_spc.psw & 0x40u) == 0u && c == 2u + 2u + 2u + 12u,
          "1234h / 56h: A %02X Y %02X (36h, 10h), %u cycles", g_spc.a, g_spc.y, c);
    (void)run_code(ovf, sizeof ovf, 4u);
    CHECK(g_spc.a == 0xF1u && g_spc.y == 0x0Eu && (g_spc.psw & 0x40u) != 0u,
          "0FFFh / 1 overflows: A %02X Y %02X (F1h, 0Eh) with V", g_spc.a, g_spc.y);
    c = run_code(mul, sizeof mul, 3u);
    CHECK(g_spc.y == 0x03u && g_spc.a == 0xA8u && c == 2u + 2u + 9u, "12h x 34h: %02X%02X (03A8h), %u cycles",
          g_spc.y, g_spc.a, c);
    (void)run_code(daa, sizeof daa, 3u);
    CHECK(g_spc.a == 0x00u && (g_spc.psw & 0x01u) != 0u && (g_spc.psw & 0x02u) != 0u, "DAA of 9Ah: 00h, C and Z");
    c = run_code(loop, sizeof loop, 2u + 3u * 2u + 1u);
    CHECK(g_spc.a == 0x77u && g_spc.ram[0x10] == 0u && c == 2u + 4u + 3u * 4u + 2u * 4u + 2u + 2u,
          "the loop of three: A %02X, %u cycles", g_spc.a, c);
    psnes_spc_reset(&g_spc, 0x0200u);
    memcpy(g_spc.ram + 0x0200u, addw, sizeof addw);
    g_spc.ram[0x20] = 0x34u; g_spc.ram[0x21] = 0x12u; g_spc.ram[0x22] = 0xDCu; g_spc.ram[0x23] = 0x0Eu;
    c = psnes_spc_step(&g_spc) + psnes_spc_step(&g_spc);
    CHECK(g_spc.y == 0x21u && g_spc.a == 0x10u && c == 10u, "MOVW and ADDW: %02X%02X (2110h), %u cycles", g_spc.y,
          g_spc.a, c);

    psnes_spc_reset(&g_spc, 0x0200u);
    memcpy(g_spc.ram + 0x0200u, timer, sizeof timer);
    c = psnes_spc_step(&g_spc) + psnes_spc_step(&g_spc);
    while (c < 10u + 1000u) c += psnes_spc_step(&g_spc);    /* NOPs */
    CHECK(g_spc.counter[0] == 1000u / 256u || g_spc.counter[0] == 1000u / 256u + 1u,
          "the timer 0 at 2 steps: %u counts in 1000 cycles", g_spc.counter[0]);
    psnes_spc_reset(&g_spc, 0xFFC0u);
    CHECK(g_spc.ram[0xFFC0] == 0u && g_spc.sp == 0xEFu && g_spc.pc == 0xFFC0u, "the reset: SP EFh, PC as given");
}

/* ---- the DSP ----------------------------------------------------------------------------------------------- */

static uint8_t g_ram[0x10000];

/* voice 0 on a constant sample (7 shifted by 11: 7168), the directory at 0200h, its block at 0300h looping */
static void dsp_voice(PsnesDsp *d, uint8_t gain)
{
    unsigned i;
    memset(g_ram, 0, sizeof g_ram);
    g_ram[0x0200] = 0x00u; g_ram[0x0201] = 0x03u; g_ram[0x0202] = 0x00u; g_ram[0x0203] = 0x03u;
    g_ram[0x0300] = 0xB3u;                          /* shift 11, filter 0, loop, end */
    for (i = 1u; i <= 8u; i++) g_ram[0x0300 + i] = 0x77u;
    psnes_dsp_reset(d, g_ram);
    psnes_dsp_write(d, 0x6C, 0x20u);                /* FLG: the echo writes off, no reset or mute */
    psnes_dsp_write(d, 0x5D, 0x02u);
    psnes_dsp_write(d, 0x0C, 0x7Fu);
    psnes_dsp_write(d, 0x1C, 0x7Fu);
    psnes_dsp_write(d, 0x00, 0x7Fu);
    psnes_dsp_write(d, 0x01, 0x7Fu);
    psnes_dsp_write(d, 0x02, 0x00u);
    psnes_dsp_write(d, 0x03, 0x10u);                /* pitch 1000h: 32 kHz */
    psnes_dsp_write(d, 0x04, 0x00u);
    psnes_dsp_write(d, 0x05, 0x00u);                /* ADSR off: the GAIN */
    psnes_dsp_write(d, 0x07, gain);
    psnes_dsp_write(d, 0x4C, 0x01u);
}

static void run_dsp(PsnesDsp *d, unsigned n, int16_t *l, int16_t *r)
{
    unsigned i;
    for (i = 0u; i < n; i++) psnes_dsp_sample(d, l, r);
}

static void test_dsp(void)
{
    static PsnesDsp d;
    int16_t l = 0, r = 0;
    unsigned i, bad = 0u, first = 0u;
    for (i = 0u; i < 256u; i++) {
        int s = psnes_dsp_gauss(255u - i) + psnes_dsp_gauss(511u - i) + psnes_dsp_gauss(256u + i) + psnes_dsp_gauss(i);
        if (s < 0x7FF || s > 0x801) bad++;
    }
    CHECK(bad == 0u && psnes_dsp_gauss(0u) == 0 && psnes_dsp_gauss(511u) == 0x519,
          "the Gaussian table: each window's four weights sum to 7FFh..801h (%u not), the ends 0 and 519h", bad);

    dsp_voice(&d, 0x7Fu);                           /* the direct gain 7Fh: the envelope 7F0h */
    for (i = 0u; i < 16u; i++) {
        psnes_dsp_sample(&d, &l, &r);
        if (first == 0u && l != -1) first = i + 1u;
    }
    CHECK(first >= 5u && first <= 9u, "the key-on delay: the first sound at sample %u", first);
    run_dsp(&d, 64u, &l, &r);
    CHECK(l == r && l <= -13800 && l >= -14200,
          "7168 at the envelope 7F0h, the volumes 7Fh: %d (about -14000, the output inverted)", l);
    CHECK((psnes_dsp_read(&d, 0x08) & 0x7Fu) == 0x7Fu && (psnes_dsp_read(&d, 0x7C) & 1u) != 0u,
          "ENVX %02X, ENDX after the end block", psnes_dsp_read(&d, 0x08));
    psnes_dsp_write(&d, 0x6C, 0x60u);               /* the mute */
    psnes_dsp_sample(&d, &l, &r);
    CHECK(l == -1 && r == -1, "the mute: %d", l);
    psnes_dsp_write(&d, 0x6C, 0x20u);
    psnes_dsp_write(&d, 0x5C, 0x01u);               /* the key off: the release, 8 a sample */
    run_dsp(&d, 300u, &l, &r);
    CHECK(l == -1 && (psnes_dsp_read(&d, 0x08) & 0x7Fu) == 0u, "the release ended: %d, ENVX %02X", l,
          psnes_dsp_read(&d, 0x08));

    dsp_voice(&d, 0xDFu);                           /* the linear increase at rate 1Fh: 32 a sample */
    run_dsp(&d, 16u, &l, &r);
    i = (unsigned)d.v[0].env;
    run_dsp(&d, 10u, &l, &r);
    CHECK((unsigned)d.v[0].env == i + 320u, "the linear increase: %u, then %d after 10 samples", i, d.v[0].env);
    run_dsp(&d, 100u, &l, &r);
    CHECK(d.v[0].env == 0x7FF, "the increase stops at 7FFh: %X", (unsigned)d.v[0].env);
    psnes_dsp_write(&d, 0x6C, 0xA0u);               /* the soft reset: every voice released at once */
    psnes_dsp_sample(&d, &l, &r);
    CHECK(d.v[0].env == 0, "the soft reset: the envelope %d", d.v[0].env);
}

/* ---- the map ----------------------------------------------------------------------------------------------- */

static void test_map(void)
{
    int theme[PSNES_AUDIO_CIVS], alt[PSNES_AUDIO_CIVS];
    unsigned c;
    for (c = 0u; c < PSNES_AUDIO_CIVS; c++) {
        theme[c] = c >= 1u && c <= 14u ? 5 + (int)((c * 5u) % 14u) : 0;   /* a permutation of 5..18 */
        alt[c] = theme[c] != 0 ? theme[c] + 14 : 0;
    }
    CHECK(psnes_audio_map(0, theme, alt) == PSNES_AUDIO_STOP && psnes_audio_map(1, theme, alt) == PSNES_AUDIO_STOP &&
              psnes_audio_map(2, theme, alt) == -1 && psnes_audio_map(3, theme, alt) == PSNES_AUDIO_SONG(7) &&
              psnes_audio_map(4, theme, alt) == PSNES_AUDIO_SONG(2),
          "0 and 1 the stop, 2 none, 3 the intro (song 7), 4 the new game's song 2");
    for (c = 1u; c <= 14u; c++) {
        if (psnes_audio_map(theme[c], theme, alt) != PSNES_AUDIO_SONG(13 + (int)c) ||
            psnes_audio_map(alt[c], theme, alt) != PSNES_AUDIO_SONG(13 + (int)c))
            break;
    }
    CHECK(c == 15u, "the leaders' themes and alternatives: civilization c's song 13 + c (%u)", c);
    CHECK(psnes_audio_map(5, NULL, alt) == -1 && psnes_audio_map(19, theme, NULL) == -1, "no ids: none");
    CHECK(psnes_audio_map(33, theme, alt) == -1 && psnes_audio_map(34, theme, alt) == PSNES_AUDIO_SONG(37) &&
              psnes_audio_map(35, theme, alt) == PSNES_AUDIO_SONG(3) && psnes_audio_map(36, theme, alt) == -1 &&
              psnes_audio_map(37, theme, alt) == -1 && psnes_audio_map(38, theme, alt) == PSNES_AUDIO_EFFECT(11) &&
              psnes_audio_map(39, theme, alt) == PSNES_AUDIO_EFFECT(8) &&
              psnes_audio_map(40, theme, alt) == PSNES_AUDIO_EFFECT(13) &&
              psnes_audio_map(41, theme, alt) == PSNES_AUDIO_EFFECT(8) &&
              psnes_audio_map(42, theme, alt) == PSNES_AUDIO_EFFECT(9) &&
              psnes_audio_map(43, theme, alt) == PSNES_AUDIO_EFFECT(14) && psnes_audio_map(44, theme, alt) == -1,
          "21h..2Ch as record 4");
    CHECK(psnes_audio_map(45, theme, alt) == -1 && psnes_audio_map(-1, theme, alt) == -1, "45 and -1: none");
}

/* ---- the cartridge ----------------------------------------------------------------------------------------- */

static uint8_t *g_rom;
static size_t g_rom_size;

static int load(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    if (f == NULL) return -1;
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || n > (long)(PSNES_AUDIO_ROM_SIZE + 512u) ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    g_rom = (uint8_t *)malloc((size_t)n);
    if (g_rom == NULL || fread(g_rom, 1u, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(g_rom);
        g_rom = NULL;
        return -1;
    }
    fclose(f);
    g_rom_size = (size_t)n;
    return 0;
}

static int find_rom(const char *gamedata)
{
    char path[1200];
    snprintf(path, sizeof path, "%s\\..\\snesdata\\civilization.sfc", gamedata);
    if (load(path) == 0) return 0;
    snprintf(path, sizeof path, "%s\\..\\..\\..\\..\\_references\\snes\\Sid Meier's Civilization (USA).sfc", gamedata);
    return load(path);
}

static void play(int request, unsigned seconds)
{
    psnes_audio_event(request);
    (void)psnes_audio_render(g_pcm, RATE * seconds);
}

static void test_source(void)
{
    uint8_t *copy, *bad;
    unsigned n, quiet = 0u;
    char h1[65], h2[65];
    size_t i;

    CHECK(psnes_audio_pinned(g_rom, g_rom_size), "the image is the pinned cartridge (%zu bytes)", g_rom_size);
    bad = (uint8_t *)malloc(g_rom_size);
    memcpy(bad, g_rom, g_rom_size);
    bad[g_rom_size / 2u] ^= 1u;
    CHECK(!psnes_audio_pinned(bad, g_rom_size) && psnes_audio_open(bad, g_rom_size) != 0 && !psnes_audio_ready(),
          "another image: the source stays closed");
    free(bad);
    copy = (uint8_t *)malloc(g_rom_size + 512u);
    memset(copy, 0, 512u);
    memcpy(copy + 512u, g_rom, g_rom_size);
    CHECK(psnes_audio_pinned(copy, g_rom_size + 512u) && psnes_audio_open(copy, g_rom_size + 512u) == 0,
          "with a copier header: the same cartridge");
    free(copy);

    CHECK(psnes_audio_open(g_rom, g_rom_size) == 0 && psnes_audio_ready(), "the source opens");
    if (!psnes_audio_ready()) return;
    CHECK(psnes_audio_pending() == 0u && psnes_audio_dsp(0x6C) == 0x12u && psnes_audio_dsp(0x7D) == 4u &&
              psnes_audio_dsp(0x6D) == 0xDFu,
          "the start done: FLG %02X, EDL %u, ESA %02X (12h, 4, DFh)", psnes_audio_dsp(0x6C), psnes_audio_dsp(0x7D),
          psnes_audio_dsp(0x6D));
    CHECK(psnes_audio_ram(0x1100) == 0x00u && psnes_audio_ram(0x1101) == 0x2Bu, "the song table base 2B00h at 1100h");
    (void)psnes_audio_render(g_pcm, RATE);
    CHECK(peak(g_pcm, RATE) < 4, "silence after the start: %d", peak(g_pcm, RATE));

    for (n = 1u; n < PSNES_AUDIO_SONGS; n++) {
        play(PSNES_AUDIO_SONG((int)n), 2u);
        if (peak(g_pcm, RATE * 2u) < 1000) {
            printf("  song %u: peak %d\n", n, peak(g_pcm, RATE * 2u));
            quiet++;
        }
    }
    CHECK(quiet == 0u, "the 37 songs play for 2 seconds: %u not", quiet);
    play(PSNES_AUDIO_STOP, 2u);
    CHECK(peak(g_pcm, RATE / 4u) >= 1000 && peak(g_pcm + RATE, RATE) < 4,
          "the stop: the release and the echo, then silence after a second (%d, then %d)", peak(g_pcm, RATE / 4u),
          peak(g_pcm + RATE, RATE));
    quiet = 0u;
    for (n = 1u; n <= 16u; n++) {
        if (n == 10u) continue;                     /* the table's effect 10 is silent */
        play(PSNES_AUDIO_EFFECT((int)n), 4u);
        if (peak(g_pcm, RATE) < 1000 || peak(g_pcm + RATE * 3u, RATE) >= 4) {
            printf("  effect %u: peak %d, then %d\n", n, peak(g_pcm, RATE), peak(g_pcm + RATE * 3u, RATE));
            quiet++;
        }
    }
    CHECK(quiet == 0u, "the effects 1..9 and 11..16 play and end within 3 seconds: %u not", quiet);
    play(PSNES_AUDIO_SONG(37), 1u);
    n = (unsigned)peak(g_pcm, RATE);
    (void)psnes_audio_render(g_pcm, RATE * 4u);
    (void)psnes_audio_render(g_pcm, RATE);
    CHECK(n >= 1000u && peak(g_pcm, RATE) < 4, "song 37 ends: %u, then %d after 5 seconds", n, peak(g_pcm, RATE));
    play(PSNES_AUDIO_SONG(37), 1u);
    CHECK(peak(g_pcm, RATE) >= 1000, "the same song again (no transfer): it plays");
    play(PSNES_AUDIO_SONG(99), 1u);
    play(PSNES_AUDIO_EFFECT(40), 1u);
    play(0x400, 1u);
    CHECK(psnes_audio_pending() == 0u, "other values: nothing queued");

    /* the same samples in any blocks */
    (void)psnes_audio_open(g_rom, g_rom_size);
    play(PSNES_AUDIO_SONG(14), 2u);
    sha256_hex((const uint8_t *)g_pcm, RATE * 2u * sizeof *g_pcm, h1);
    (void)psnes_audio_open(g_rom, g_rom_size);
    psnes_audio_event(PSNES_AUDIO_SONG(14));
    for (i = 0u; i < RATE * 2u; i += 400u) (void)psnes_audio_render(g_pcm + i, 400u);
    sha256_hex((const uint8_t *)g_pcm, RATE * 2u * sizeof *g_pcm, h2);
    CHECK(strcmp(h1, h2) == 0, "song 14's 2 seconds in one block and in blocks of 400: %.16s / %.16s", h1, h2);
    psnes_audio_close();
    CHECK(!psnes_audio_ready() && psnes_audio_ram(0x0800) == 0u && psnes_audio_dsp(0x6C) == 0u, "closed");
    (void)psnes_audio_render(g_pcm, 100u);
    CHECK(peak(g_pcm, 100u) == 0, "silence while closed");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_audio <gamedata> <outdir>\n");
        return 2;
    }
    test_cpu();
    test_dsp();
    test_map();
    CHECK(psnes_audio_open(NULL, 0u) != 0 && !psnes_audio_ready(), "no image: the source stays closed");
    if (find_rom(argv[1]) != 0) {
        printf("SKIP: the SNES cartridge (build\\snesdata or _references\\snes) is not there\n");
    } else {
        test_source();
        free(g_rom);
    }
    psnes_audio_close();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_audio");
}
