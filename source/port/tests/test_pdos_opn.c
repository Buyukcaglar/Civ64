/*
 * test_pdos_opn.c - the PC-98 audio source (OPT-AUDIO-PC98-02..04; docs/pc98-audio-record.md): the YM2203 of
 * present/dos/pdos_opn.h on hand-written register vectors, then the PC-98 game's YSOUND.CVL on the PC-98 machine of
 * present/dos/pdos_snd.h and through pdos_audio.h, the driver read at run time from build\pc98data\Civ-PC98.zip
 * (gen/gamedata.py --pc98; pinned by size and SHA-256; no PC-98 byte is held here; without it those checks are
 * skipped).  The chip: silence after the reset; a 440 Hz sine at full level (its peak and trough through the DAC)
 * and 12 dB down; the release; the phase step with detune and multiple; the attack at rates 62 and 0; the decay to
 * the sustain level; feedback and modulation changing the wave; the frequency latch; channel 3 and the status.  The
 * driver: S#0 on the board; S#3 once a VSYNC (56 a second) and never S#4; tune 3's first note as YSOUND writes it
 * (channel 1, algorithm 2, feedback 7, F-number 39Dh at block 5, all four operators keyed); every id 0..44 without a
 * fault; tune 0 silencing; the PCM within 16 bits; determinism; pdos_audio's refusals, events, silence, no leak.
 *
 * Usage: test_pdos_opn <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/dos/pdos_audio.h"
#include "../present/dos/pdos_opn.h"
#include "../present/dos/pdos_snd.h"
#include "../res/zip.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define OPN_HZ (PDOS_OPN_CLOCK / PDOS_OPN_SAMPLE_CLOCKS)   /* 55,466 samples a second */
#define RATE 44100u

static int32_t g_opn[OPN_HZ];
static int16_t g_pcm[RATE];

/* ---- the chip ------------------------------------------------------------------------------------------- */

static void run(PdosOpn *o, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        g_opn[i] = pdos_opn_sample(o);
    }
}

static int32_t opn_peak(size_t from, size_t n)
{
    size_t i;
    int32_t m = 0;
    for (i = from; i < n; i++) {
        m = g_opn[i] > m ? g_opn[i] : m;
    }
    return m;
}

static int32_t opn_min(size_t from, size_t n)
{
    size_t i;
    int32_t m = 0;
    for (i = from; i < n; i++) {
        m = g_opn[i] < m ? g_opn[i] : m;
    }
    return m;
}

/* channel 0's operator 1 alone (algorithm 7), MUL 1, the given TL, AR 31, RR rr, F-number f at block b, keyed */
static void tone(PdosOpn *o, unsigned tl, unsigned rr, unsigned f, unsigned b)
{
    pdos_opn_write(o, 0xB0u, 0x07u);
    pdos_opn_write(o, 0x30u, 0x01u);
    pdos_opn_write(o, 0x40u, (uint8_t)tl);
    pdos_opn_write(o, 0x50u, 0x1Fu);
    pdos_opn_write(o, 0x80u, (uint8_t)rr);
    pdos_opn_write(o, 0xA4u, (uint8_t)((b << 3) | (f >> 8)));
    pdos_opn_write(o, 0xA0u, (uint8_t)(f & 0xFFu));
    pdos_opn_write(o, 0x28u, 0x10u);
}

static void test_chip(void)
{
    static int32_t plain[OPN_HZ / 10u];
    PdosOpn o;
    size_t i;
    unsigned c = 0;
    double hz;
    long diff;
    int ok;
    pdos_opn_reset(&o);
    run(&o, OPN_HZ / 10u);
    CHECK(opn_peak(0, OPN_HZ / 10u) == 0 && opn_min(0, OPN_HZ / 10u) == 0, "OPN: silent after the reset");
    tone(&o, 0u, 15u, 0x410u, 4u);
    run(&o, OPN_HZ);
    for (i = 1; i < OPN_HZ; i++) {
        c += g_opn[i - 1u] < 0 && g_opn[i] >= 0;
    }
    hz = (double)c;
    CHECK(hz >= 439.0 && hz <= 441.0 && opn_peak(0, OPN_HZ) == 8160 && opn_min(0, OPN_HZ) == -8176,
          "OPN: F-number 410h at block 4 is 440.1 Hz at full level, the DAC's 8160 and -8176 (%.0f Hz, %d, %d)", hz,
          (int)opn_peak(0, OPN_HZ), (int)opn_min(0, OPN_HZ));
    pdos_opn_write(&o, 0x40u, 0x10u);                    /* TL 16: 12 dB, exactly a quarter (2042 through the DAC) */
    run(&o, OPN_HZ / 10u);
    CHECK(opn_peak(0, OPN_HZ / 10u) == 2040, "OPN: TL 16 is 12 dB down (%d)", (int)opn_peak(0, OPN_HZ / 10u));
    pdos_opn_write(&o, 0x28u, 0x00u);                    /* key off, RR 15: rate 62 */
    run(&o, OPN_HZ / 50u);
    CHECK(opn_peak(OPN_HZ / 100u, OPN_HZ / 50u) == 0 && opn_min(OPN_HZ / 100u, OPN_HZ / 50u) == 0 &&
              o.op[0][0].stage == 3u,
          "OPN: the release at RR 15 silent within 10 ms");

    /* the phase step: (F << block) / 2, the detune by key code (block 4, F 410h: key code 18, DT 3: 9), MUL */
    pdos_opn_reset(&o);
    tone(&o, 0u, 15u, 0x410u, 4u);
    run(&o, 100u);
    ok = o.op[0][0].phase == (100u * 8320u) % 0x100000u;
    pdos_opn_write(&o, 0x30u, 0x31u);                    /* DT 3 */
    pdos_opn_write(&o, 0x28u, 0x00u);
    run(&o, 1u);
    pdos_opn_write(&o, 0x28u, 0x10u);
    run(&o, 100u);
    ok = ok && o.op[0][0].phase == (100u * 8329u) % 0x100000u;
    pdos_opn_write(&o, 0x30u, 0x71u);                    /* DT 7: minus 9 */
    pdos_opn_write(&o, 0x28u, 0x00u);
    run(&o, 1u);
    pdos_opn_write(&o, 0x28u, 0x10u);
    run(&o, 100u);
    ok = ok && o.op[0][0].phase == (100u * 8311u) % 0x100000u;
    pdos_opn_write(&o, 0x30u, 0x00u);                    /* MUL 0: a half */
    pdos_opn_write(&o, 0x28u, 0x00u);
    run(&o, 1u);
    pdos_opn_write(&o, 0x28u, 0x10u);
    run(&o, 100u);
    ok = ok && o.op[0][0].phase == (100u * 4160u) % 0x100000u;
    pdos_opn_write(&o, 0x30u, 0x03u);                    /* MUL 3 */
    pdos_opn_write(&o, 0x28u, 0x00u);
    run(&o, 1u);
    pdos_opn_write(&o, 0x28u, 0x10u);
    run(&o, 100u);
    CHECK(ok && o.op[0][0].phase == (100u * 24960u) % 0x100000u,
          "OPN: the phase steps 8320, DT 3 8329, DT 7 8311, MUL 0 4160, MUL 3 24960 (from 0 at the key on)");

    /* the envelope: AR 31 at once at 0; AR 0 never moves; DR 31 to SL 15's 992 in 124 steps of 8, then SR 0 holds */
    pdos_opn_reset(&o);
    tone(&o, 0u, 15u, 0x410u, 4u);
    run(&o, 1u);
    ok = o.op[0][0].env == 0u;
    pdos_opn_write(&o, 0x50u, 0x00u);
    pdos_opn_write(&o, 0x28u, 0x00u);
    run(&o, OPN_HZ / 50u);
    pdos_opn_write(&o, 0x28u, 0x10u);
    run(&o, OPN_HZ / 10u);
    CHECK(ok && o.op[0][0].env == 0x3FFu && o.op[0][0].stage == 0u && opn_peak(0, OPN_HZ / 10u) == 0,
          "OPN: AR 31 reaches 0 at the key on; AR 0 stays at full attenuation, silent (%u)", o.op[0][0].env);
    pdos_opn_reset(&o);
    pdos_opn_write(&o, 0x60u, 0x1Fu);                    /* DR 31 */
    pdos_opn_write(&o, 0x80u, 0xFFu);                    /* SL 15, RR 15 */
    tone(&o, 0u, 0xFFu, 0x410u, 4u);
    run(&o, 3u * 60u);
    ok = o.op[0][0].stage == 1u && o.op[0][0].env > 0u && o.op[0][0].env % 8u == 0u && o.op[0][0].env < 992u;
    run(&o, 3u * 80u);
    CHECK(ok && o.op[0][0].stage == 2u && o.op[0][0].env == 992u,
          "OPN: DR 31 decays in steps of 8 to SL 15 (992), where SR 0 holds it (%u, stage %u)", o.op[0][0].env,
          o.op[0][0].stage);

    /* feedback (FB 7) and modulation (algorithm 4: operator 1 into 2) change the wave, within 14 bits */
    pdos_opn_reset(&o);
    tone(&o, 0u, 15u, 0x410u, 4u);
    run(&o, OPN_HZ / 10u);
    memcpy(plain, g_opn, sizeof plain);
    pdos_opn_write(&o, 0xB0u, 0x3Fu);
    run(&o, OPN_HZ / 10u);
    for (diff = 0, i = 0; i < OPN_HZ / 10u; i++) {
        diff += labs((long)(g_opn[i] - plain[i]));
    }
    CHECK(diff > 1000000L && opn_peak(0, OPN_HZ / 10u) <= 8160 && opn_min(0, OPN_HZ / 10u) >= -8176,
          "OPN: feedback 7 changes operator 1's wave (%ld)", diff);
    pdos_opn_reset(&o);
    pdos_opn_write(&o, 0xB0u, 0x04u);                    /* algorithm 4: 1 -> 2, 3 -> 4; out 2 + 4 */
    pdos_opn_write(&o, 0x38u, 0x01u);                    /* operator 2 (offset 8): MUL 1, TL 0, AR 31 */
    pdos_opn_write(&o, 0x48u, 0x00u);
    pdos_opn_write(&o, 0x58u, 0x1Fu);
    pdos_opn_write(&o, 0x30u, 0x01u);
    pdos_opn_write(&o, 0x40u, 0x7Fu);                    /* operator 1 silent */
    pdos_opn_write(&o, 0x50u, 0x1Fu);
    pdos_opn_write(&o, 0xA4u, 0x24u);
    pdos_opn_write(&o, 0xA0u, 0x10u);
    pdos_opn_write(&o, 0x28u, 0x30u);                    /* operators 1 and 2 */
    run(&o, OPN_HZ / 10u);
    memcpy(plain, g_opn, sizeof plain);
    ok = opn_peak(0, OPN_HZ / 10u) == 8160;
    pdos_opn_write(&o, 0x40u, 0x00u);                    /* operator 1 at full level modulates 2 */
    run(&o, OPN_HZ / 10u);
    for (diff = 0, i = 0; i < OPN_HZ / 10u; i++) {
        diff += labs((long)(g_opn[i] - plain[i]));
    }
    CHECK(ok && diff > 1000000L && opn_peak(0, OPN_HZ / 10u) <= 8160,
          "OPN: algorithm 4, operator 2 a plain sine with operator 1 silent, changed by its modulation (%ld)", diff);

    /* the latch: A4h's byte goes to the channel of the next A0h..A2h write; A0h alone keeps the high bits */
    pdos_opn_reset(&o);
    pdos_opn_write(&o, 0xA4u, 0x2Bu);
    pdos_opn_write(&o, 0xA1u, 0x9Du);
    ok = o.fnum[1] == 0x39Du && o.block[1] == 5u && o.fnum[0] == 0u && o.block[0] == 0u;
    pdos_opn_write(&o, 0xA1u, 0x12u);
    ok = ok && o.fnum[1] == 0x312u && o.block[1] == 5u;
    pdos_opn_write(&o, 0x28u, 0xF3u);                    /* channel "3" does not exist */
    pdos_opn_write(&o, 0x33u, 0x7Fu);
    pdos_opn_write(&o, 0x07u, 0xBFu);
    CHECK(ok && !o.op[0][0].key && !o.op[1][0].key && !o.op[2][0].key && o.op[0][0].mul == 0u &&
              pdos_opn_status(&o) == 0u && pdos_opn_read(&o, 0x07u) == 0xBFu && pdos_opn_read(&o, 0x28u) == 0xFFu,
          "OPN: the latch, A1h alone, the missing channel 3, the status 0, an SSG register read back");
}

/* ---- YSOUND.CVL on the PC-98 machine ------------------------------------------------------------------- */

static uint8_t *g_cvl;

/* <gamedata>\..\pc98data\Civ-PC98.zip's YSOUND.CVL, pinned; NULL without it */
static uint8_t *read_ysound(const char *gamedata)
{
    char path[1200];
    char err[600];
    char hex[65];
    ZipArchive z;
    uint8_t *zip = NULL;
    uint8_t *cvl = NULL;
    size_t prefix = 0u;
    long n = 0;
    int e;
    FILE *f;
    snprintf(path, sizeof path, "%s\\..\\pc98data\\Civ-PC98.zip", gamedata);
    f = fopen(path, "rb");
    if (f == NULL) {
        printf("SKIP: PC-98: no %s (gen/gamedata.py --pc98 makes it)\n", path);
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0) {
        zip = (uint8_t *)malloc((size_t)n);
        if (zip != NULL && fread(zip, 1, (size_t)n, f) != (size_t)n) {
            free(zip);
            zip = NULL;
        }
    }
    fclose(f);
    if (zip == NULL || zip_open(&z, zip, (uint32_t)n, err, sizeof err) != 0) {
        CHECK(0, "PC-98: %s opens as a ZIP", path);
        free(zip);
        return NULL;
    }
    e = zip_find_base(&z, PDOS_AUDIO_PC98_FILE, &prefix);
    if (e >= 0 && z.entries[e].usize == PDOS_AUDIO_PC98_SIZE) {
        cvl = (uint8_t *)malloc(PDOS_AUDIO_PC98_SIZE);
        if (cvl != NULL && zip_extract(&z, (uint32_t)e, cvl, err, sizeof err) == 0) {
            sha256_hex(cvl, PDOS_AUDIO_PC98_SIZE, hex);
            if (strcmp(hex, PDOS_AUDIO_PC98_SHA256) != 0) {
                free(cvl);
                cvl = NULL;
            }
        } else {
            free(cvl);
            cvl = NULL;
        }
    }
    zip_close(&z);
    free(zip);
    CHECK(cvl != NULL, "PC-98: %s holds the pinned %s", path, PDOS_AUDIO_PC98_FILE);
    return cvl;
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

static void test_driver(void)
{
    PdosSnd *s = (PdosSnd *)malloc(sizeof *s);
    char hex[2][65];
    int k;
    int id;
    int faults = 0;
    int silent = 0;
    int loud = 0;
    int top = 0;
    if (s == NULL) {
        CHECK(0, "PC-98: memory");
        return;
    }
    CHECK(pdos_snd_open(s, g_cvl, PDOS_AUDIO_PC98_SIZE, PDOS_SND_OPN, RATE) == PDOS_SND_OK && s->calls == 1u,
          "YSOUND: S#0 on the YM2203 returns 0");
    (void)pdos_snd_render(s, g_pcm, RATE);
    CHECK(s->calls == 57u && s->fault == 0 && !s->fast && s->sub_left == 0u && peak(g_pcm, RATE) == 0,
          "YSOUND: one second is 56 VSYNCs, S#3 each, no S#4, silence (%u calls)", (unsigned)s->calls);
    (void)pdos_snd_start(s, 3);
    (void)pdos_snd_render(s, g_pcm, (size_t)(PDOS_SND_PC98_FRAME * (uint64_t)RATE / PDOS_SND_PIT_HZ) + 2u);
    CHECK(s->opn.alg[1] == 2u && s->opn.fb[1] == 7u && s->opn.fnum[1] == 0x39Du && s->opn.block[1] == 5u &&
              s->opn.op[1][0].key && s->opn.op[1][1].key && s->opn.op[1][2].key && s->opn.op[1][3].key,
          "YSOUND: tune 3's first note at the next VSYNC: channel 1, algorithm 2, feedback 7, 39Dh at block 5, keyed");
    (void)pdos_snd_render(s, g_pcm, RATE);
    k = peak(g_pcm, RATE);
    CHECK(k > 800 && k < 32767, "YSOUND: tune 3 sounds within 16 bits (peak %d)", k);
    pdos_snd_close(s);

    for (id = 0; id <= 44; id++) {
        int p = 0;
        CHECK(pdos_snd_open(s, g_cvl, PDOS_AUDIO_PC98_SIZE, PDOS_SND_OPN, RATE) == PDOS_SND_OK, "YSOUND: open");
        (void)pdos_snd_start(s, (int16_t)id);
        for (k = 0; k < 3; k++) {
            int q;
            (void)pdos_snd_render(s, g_pcm, RATE);
            q = peak(g_pcm, RATE);
            p = q > p ? q : p;
        }
        faults += s->fault != 0;
        silent += p == 0 && id <= 2;
        loud += p > 100;
        top = p > top ? p : top;
        if (id == 5) {                                   /* a leader theme, then the stop */
            (void)pdos_snd_start(s, 0);
            (void)pdos_snd_render(s, g_pcm, RATE);
            (void)pdos_snd_render(s, g_pcm, RATE);
            CHECK(peak(g_pcm, RATE) == 0, "YSOUND: tune 0 silences a leader theme within a second");
        }
        pdos_snd_close(s);
    }
    CHECK(faults == 0 && silent == 3 && loud == 42 && top < 32767,
          "YSOUND: ids 0..44, no fault; 0, 1, 2 silent, the others sounding within 3 s (%d faults, %d silent, %d "
          "sounding, peak %d)", faults, silent, loud, top);

    for (k = 0; k < 2; k++) {
        size_t i;
        uint8_t digest[32];
        Sha256 h;
        (void)pdos_snd_open(s, g_cvl, PDOS_AUDIO_PC98_SIZE, PDOS_SND_OPN, RATE);
        (void)pdos_snd_start(s, 7);
        sha256_init(&h);
        for (i = 0; i < 4u; i++) {
            (void)pdos_snd_render(s, g_pcm, RATE);
            sha256_update(&h, (const uint8_t *)g_pcm, sizeof g_pcm);
        }
        sha256_final(&h, digest);
        for (i = 0; i < 32u; i++) {
            snprintf(hex[k] + 2u * i, 3u, "%02x", digest[i]);
        }
        pdos_snd_close(s);
    }
    CHECK(strcmp(hex[0], hex[1]) == 0, "YSOUND: the same output twice");
    free(s);
}

static void test_audio(void)
{
    static uint8_t bad[PDOS_AUDIO_PC98_SIZE];
    long live0 = hh_live_allocs;
    memcpy(bad, g_cvl, sizeof bad);
    bad[100] ^= 1u;
    CHECK(pdos_audio_open_pc98(NULL, PDOS_AUDIO_PC98_SIZE, RATE) == -1 &&
              pdos_audio_open_pc98(g_cvl, PDOS_AUDIO_PC98_SIZE - 1u, RATE) == -1 &&
              pdos_audio_open_pc98(bad, sizeof bad, RATE) == -1 &&
              pdos_audio_open_pc98(g_cvl, PDOS_AUDIO_PC98_SIZE, 7999u) == -1 && !pdos_audio_ready(PDOS_AUDIO_PC98),
          "audio PC-98: no file, another size, one bit changed, a bad rate: refused");
    pdos_audio_event(PDOS_AUDIO_PC98, 3);
    CHECK(pdos_audio_render(PDOS_AUDIO_PC98, g_pcm, RATE) == RATE && peak(g_pcm, RATE) == 0,
          "audio PC-98: closed, silence");
    CHECK(pdos_audio_open_pc98(g_cvl, PDOS_AUDIO_PC98_SIZE, RATE) == 0 && pdos_audio_ready(PDOS_AUDIO_PC98) &&
              !pdos_audio_ready(PDOS_AUDIO_IBM),
          "audio PC-98: the pinned file opens, by itself");
    pdos_audio_event(PDOS_AUDIO_PC98, 3);
    pdos_audio_event(PDOS_AUDIO_PC98, 45);               /* ignored */
    CHECK(pdos_audio_render(PDOS_AUDIO_PC98, g_pcm, RATE) == RATE && peak(g_pcm, RATE) > 800,
          "audio PC-98: tune 3 sounds");
    CHECK(pdos_audio_open(PDOS_AUDIO_PC98, RATE) == -1 && !pdos_audio_ready(PDOS_AUDIO_PC98),
          "audio PC-98: not from the DOS source (and closed by that open)");
    CHECK(pdos_audio_open_pc98(g_cvl, PDOS_AUDIO_PC98_SIZE, RATE) == 0, "audio PC-98: opens again");
    pdos_audio_close(PDOS_AUDIO_PC98);
    CHECK(!pdos_audio_ready(PDOS_AUDIO_PC98) && hh_live_allocs == live0, "audio PC-98: closed, nothing left (%ld)",
          hh_live_allocs - live0);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_pdos_opn <gamedata> <outdir>\n");
        return 2;
    }
    test_chip();
    g_cvl = read_ysound(argv[1]);
    if (g_cvl != NULL) {
        test_driver();
        test_audio();
        free(g_cvl);
    }
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_opn");
}
