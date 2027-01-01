/*
 * test_pdos_slots.c - the DOS Save/Load slot screens (present/dos/pdos_scn_slots.c, present/slots.c; extension SL;
 * the user's direction of 2026-10-16; SCENES 7.2) on the real DOS store, with structural checks only (no DOS byte:
 * the expected lines are made from the store's own strings at run time, the pages are compared with colours):
 * - the order: the ten newest by write time, ties by name ignoring case, then as written; more than ten files;
 * - the first free CIVILn.SAV (case ignored, gaps, none free);
 * - the RLL decoding (runs, literals, the zero-length run, the capacity, an input ending inside a run);
 * - the header: Windows -2 and -1 and DOS images (RLL and raw 18DE0h), the core's length check, the human player
 *   and difficulty ranges, the names to their NUL and at most 13 / 11 characters;
 * - the line: the description from SL_TEXT and FAME_RANKS, BC and AD, |year|, the empty slot, the name fallback;
 * - the view: the choosers' probes (only the two call sites, not the replay's), Load's screen (colour 15, the
 *   frameless box at (48, 65), the header's colour switch to 12, ten items, the highlight on item 0, the row
 *   ready), Up and Down without wrap, the hotkey (selects only), Escape, Return on a used and an empty slot, the
 *   mouse (a release without a press, press / move / release, a release with a button still held, a release off
 *   the rows), the end at the exit probe; Save's screen (the border, the inner fill, the box at (48, 33), the
 *   effect "border" started at each entry whether shown or not, the play palette while shown, page 0 and the DAC
 *   restored at the exit), the first free name for an empty slot, a used slot's own name, the highlight on the
 *   last chosen file, Escape keeping it and Load's Escape clearing it; the port's font kept;
 * - the bridge (CIV_OBSERVER only): host events converted to the DOS keys (Up, Down, Return, Space, Escape,
 *   Alt+H, Alt+V, a hotkey character, modifiers ignored) and the mouse in N points;
 * - host_data_list (headless): the .SAV files of a data directory, the times from the run's writes and
 *   hh_data_set_time, directories and other names left out.
 * Usage: test_pdos_slots <gamedata> <outdir>
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_slots.h"
#include "../present/dos/pdos_ui.h"
#include "../present/input.h"
#include "../present/slots.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* ---- helpers ---------------------------------------------------------------------------------------------------- */
static HostDataFile hf(const char *name, uint64_t t)
{
    HostDataFile f;
    memset(&f, 0, sizeof f);
    strncpy(f.name, name, 12u);
    f.mtime = t;
    return f;
}

/* a table string without its line feed */
static size_t tab(uint8_t *b, size_t o, int table, uint32_t i)
{
    uint32_t len = 0u;
    const uint8_t *s = pdos_table_str(table, i, &len);
    if (s == NULL) {
        return o;
    }
    while (len > 0u && s[len - 1u] == '\n') {
        len--;
    }
    memcpy(b + o, s, len);
    b[o + len] = 0u;
    return o + len;
}

static size_t lit(uint8_t *b, size_t o, const char *s)
{
    size_t n = strlen(s);
    memcpy(b + o, s, n + 1u);
    return o + n;
}

/* a plain RLL encoder for the vectors: runs of three or more equal bytes, else literals */
static size_t rll(const uint8_t *src, size_t n, uint8_t *out)
{
    size_t i = 0u, o = 0u;
    while (i < n) {
        size_t r = 1u;
        while (i + r < n && src[i + r] == src[i] && r < 0x7Fu) {
            r++;
        }
        if (r >= 3u) {
            out[o++] = (uint8_t)r;
            out[o++] = src[i];
            i += r;
        } else {
            size_t k = 0u;
            while (i + k < n && k < 0x7Fu) {
                if (i + k + 2u < n && src[i + k] == src[i + k + 1u] && src[i + k] == src[i + k + 2u]) {
                    break;
                }
                k++;
            }
            out[o++] = (uint8_t)(0x80u | k);
            memcpy(out + o, src + i, k);
            o += k;
            i += k;
        }
    }
    return o;
}

static void wr16(uint8_t *b, size_t off, int v)
{
    b[off] = (uint8_t)(v & 0xFF);
    b[off + 1u] = (uint8_t)((v >> 8) & 0xFF);
}

/* an image: the Windows layout (version -2 or -1) or the DOS one */
static uint8_t *image(int layout, size_t len, int human, int year, int diff, const char *leader, const char *civ)
{
    uint8_t *b = (uint8_t *)calloc(1u, len);
    if (b == NULL) {
        return NULL;
    }
    if (layout < 0) {
        wr16(b, 0x00u, layout);
        wr16(b, 0x02u, 7);
        wr16(b, 0x04u, human);
        wr16(b, 0x0Au, year);
        wr16(b, 0x0Cu, diff);
        if (human >= 0 && human < 8) {
            memcpy(b + 0x12 + 32 * human, leader, strlen(leader) < 32u ? strlen(leader) : 31u);
            memcpy(b + 0x112 + 32 * human, civ, strlen(civ) < 32u ? strlen(civ) : 31u);
        }
    } else {
        wr16(b, 0x00u, 7);
        wr16(b, 0x02u, human);
        wr16(b, 0x08u, year);
        wr16(b, 0x0Au, diff);
        if (human >= 0 && human < 8) {
            memcpy(b + 0x10 + 14 * human, leader, strlen(leader) < 14u ? strlen(leader) : 13u);
            memcpy(b + 0x80 + 12 * human, civ, strlen(civ) < 12u ? strlen(civ) : 11u);
        }
    }
    return b;
}

/* ---- the model ------------------------------------------------------------------------------------------------ */
static void test_order(void)
{
    HostDataFile in[14];
    HostDataFile out[PDOS_SLOTS_N];
    char none[13];
    int n;
    in[0] = hf("B.SAV", 5u);
    in[1] = hf("a.sav", 5u);
    in[2] = hf("C.SAV", 9u);
    in[3] = hf("A.SAV", 5u);
    in[4] = hf("D.SAV", 0u);
    n = pdos_slots_order(in, 5, out);
    CHECK(n == 5, "order: %d of 5", n);
    CHECK(strcmp(out[0].name, "C.SAV") == 0 && strcmp(out[1].name, "A.SAV") == 0 &&
          strcmp(out[2].name, "a.sav") == 0 && strcmp(out[3].name, "B.SAV") == 0 &&
          strcmp(out[4].name, "D.SAV") == 0,
          "order: newest first, ties by name (case ignored, then as written): %s %s %s %s %s", out[0].name,
          out[1].name, out[2].name, out[3].name, out[4].name);
    for (n = 0; n < 14; n++) {
        char nm[13];
        snprintf(nm, sizeof nm, "F%02d.SAV", n);
        in[n] = hf(nm, (uint64_t)(100 + (n * 5) % 14));     /* times 100..113, each once */
    }
    n = pdos_slots_order(in, 14, out);
    CHECK(n == PDOS_SLOTS_N, "order: ten of fourteen (%d)", n);
    for (n = 0; n < PDOS_SLOTS_N; n++) {
        CHECK(out[n].mtime == (uint64_t)(113 - n), "order: slot %d time %llu", n, (unsigned long long)out[n].mtime);
    }
    CHECK(pdos_slots_order(NULL, 3, out) == 0 && pdos_slots_order(in, 0, out) == 0, "order: nothing");
    in[0] = hf("CIVIL0.SAV", 1u);
    in[1] = hf("civil1.sav", 1u);
    in[2] = hf("CIVIL3.SAV", 1u);
    CHECK(pdos_slots_free_name(in, 3, none) == 1 && strcmp(none, "CIVIL2.SAV") == 0, "free: %s", none);
    CHECK(pdos_slots_free_name(in, 0, none) == 1 && strcmp(none, "CIVIL0.SAV") == 0, "free: none listed: %s", none);
    {
        HostDataFile *all = (HostDataFile *)calloc(1001u, sizeof *all);
        int i;
        if (all != NULL) {
            for (i = 0; i <= 999; i++) {
                char nm[13];
                snprintf(nm, sizeof nm, "CIVIL%d.SAV", i);
                all[i] = hf(nm, 0u);
            }
            CHECK(pdos_slots_free_name(all, 1000, none) == 0 && none[0] == '\0', "free: CIVIL0..999 all used");
            all[17] = hf("OTHER.SAV", 0u);
            CHECK(pdos_slots_free_name(all, 1000, none) == 1 && strcmp(none, "CIVIL17.SAV") == 0, "free: %s",
                  none);
            free(all);
        }
    }
}

static void test_decode(void)
{
    static const uint8_t v1[] = {0x03u, 0x41u, 0x00u, 0x42u, 0x82u, 0x78u, 0x79u, 0x80u, 0x01u, 0x43u};
    static const uint8_t v2[] = {0x05u, 0x41u};
    static const uint8_t v3[] = {0x83u, 0x61u};
    static const uint8_t v4[] = {0x02u, 0x41u, 0x05u};
    uint8_t d[16];
    size_t n;
    memset(d, 0, sizeof d);
    n = pdos_slots_decode(v1, sizeof v1, d, sizeof d);
    CHECK(n == 6u && memcmp(d, "AAAxyC", 6u) == 0, "decode: runs, a zero run, literals, 80h (%u)", (unsigned)n);
    n = pdos_slots_decode(v2, sizeof v2, d, 3u);
    CHECK(n == 0u, "decode: a run past the capacity ends it (%u)", (unsigned)n);
    n = pdos_slots_decode(v2, sizeof v2, d, 5u);
    CHECK(n == 5u, "decode: a run up to the capacity (%u)", (unsigned)n);
    n = pdos_slots_decode(v3, sizeof v3, d, sizeof d);
    CHECK(n == 1u && d[0] == 0x61u, "decode: literals past the end (%u)", (unsigned)n);
    n = pdos_slots_decode(v4, sizeof v4, d, sizeof d);
    CHECK(n == 2u, "decode: a run's byte past the end (%u)", (unsigned)n);
}

static int header_of(uint8_t *img, size_t len, int encode, PdosSlotHeader *h)
{
    uint8_t *enc = (uint8_t *)malloc(len * 2u + 16u);
    uint8_t *scratch = (uint8_t *)malloc(PDOS_SLOTS_IMAGE);
    int r = 0;
    if (enc != NULL && scratch != NULL && img != NULL) {
        if (encode) {
            size_t n = rll(img, len, enc);
            r = pdos_slots_header(enc, n, scratch, h);
        } else {
            r = pdos_slots_header(img, len, scratch, h);
        }
    }
    free(enc);
    free(scratch);
    free(img);
    return r;
}

static void test_header(void)
{
    PdosSlotHeader h;
    CHECK(header_of(image(-2, PDOS_SLOTS_IMAGE, 3, -3000, 2, "Abc", "Defs"), PDOS_SLOTS_IMAGE, 1, &h) &&
              !h.dos && h.human == 3 && h.year == -3000 && h.difficulty == 2 &&
              strcmp((const char *)h.leader, "Abc") == 0 && strcmp((const char *)h.civ, "Defs") == 0,
          "header: Windows -2 (%d %d %d %s %s)", h.human, h.year, h.difficulty, h.leader, h.civ);
    CHECK(header_of(image(-1, PDOS_SLOTS_IMAGE_W1, 0, 1990, 4, "Gh", "Ij"), PDOS_SLOTS_IMAGE_W1, 1, &h) &&
              !h.dos && h.human == 0 && h.year == 1990 && h.difficulty == 4,
          "header: Windows -1");
    CHECK(header_of(image(0, PDOS_SLOTS_IMAGE_DOS, 7, -10, 0, "Klm", "Nop"), PDOS_SLOTS_IMAGE_DOS, 0, &h) &&
              h.dos && h.human == 7 && h.year == -10 && h.difficulty == 0 &&
              strcmp((const char *)h.leader, "Klm") == 0 && strcmp((const char *)h.civ, "Nop") == 0,
          "header: a raw DOS image (%s %s)", h.leader, h.civ);
    CHECK(header_of(image(0, PDOS_SLOTS_IMAGE_DOS, 1, 100, 1, "Q", "R"), PDOS_SLOTS_IMAGE_DOS, 1, &h) && h.dos &&
              h.human == 1,
          "header: an RLL DOS image");
    CHECK(!header_of(image(-2, PDOS_SLOTS_IMAGE - 2u - 4u, 3, 0, 0, "A", "B"), PDOS_SLOTS_IMAGE - 6u, 1, &h),
          "header: a decoded length the core rejects");
    CHECK(!header_of(image(-2, PDOS_SLOTS_IMAGE, 8, 0, 0, "A", "B"), PDOS_SLOTS_IMAGE, 1, &h),
          "header: human 8");
    CHECK(!header_of(image(-2, PDOS_SLOTS_IMAGE, 1, 0, 5, "A", "B"), PDOS_SLOTS_IMAGE, 1, &h),
          "header: difficulty 5");
    CHECK(!header_of(image(-2, PDOS_SLOTS_IMAGE, 1, 0, -1, "A", "B"), PDOS_SLOTS_IMAGE, 1, &h),
          "header: difficulty -1");
    CHECK(header_of(image(-2, PDOS_SLOTS_IMAGE, 2, 0, 1, "Abcdefghijklmnopqrst", "Uvwxyzabcdefghij"),
                    PDOS_SLOTS_IMAGE, 1, &h) &&
              strlen((const char *)h.leader) == 13u && strlen((const char *)h.civ) == 11u &&
              memcmp(h.leader, "Abcdefghijklm", 13u) == 0,
          "header: long Windows names at most 13 and 11 (%s %s)", h.leader, h.civ);
    CHECK(!pdos_slots_header(NULL, 0u, NULL, &h) && !pdos_slots_header((const uint8_t *)"x", 1u, NULL, &h),
          "header: no file, no scratch");
}

/* the expected description of a header from the store's own strings */
static void desc(uint8_t *want, int diff, const char *leader, const char *civ, const char *year, int bc)
{
    size_t o = tab(want, 0u, PDOS_T_SL_TEXT, PDOS_SLT_SP1);
    o = tab(want, o, PDOS_T_FAME_RANKS, (uint32_t)diff);
    o = tab(want, o, PDOS_T_SL_TEXT, PDOS_SLT_SP2);
    o = lit(want, o, leader);
    o = tab(want, o, PDOS_T_SL_TEXT, PDOS_SLT_COMMA);
    o = lit(want, o, civ);
    o = tab(want, o, PDOS_T_SL_TEXT, PDOS_SLT_SLASH);
    o = lit(want, o, year);
    (void)tab(want, o, PDOS_T_SL_TEXT, bc ? PDOS_SLT_BC : PDOS_SLT_AD);
}

static void test_line(void)
{
    PdosSlotHeader h;
    uint8_t got[PDOS_SLOTS_LINE];
    uint8_t want[PDOS_SLOTS_LINE];
    size_t o;
    memset(&h, 0, sizeof h);
    h.human = 1;
    h.year = -3000;
    h.difficulty = 2;
    memcpy(h.leader, "Abc", 4u);
    memcpy(h.civ, "Defs", 5u);
    (void)pdos_slots_line(&h, NULL, got, sizeof got);
    desc(want, 2, "Abc", "Defs", "3000", 1);
    CHECK(strcmp((const char *)got, (const char *)want) == 0 && strchr((const char *)got, '\n') == NULL,
          "line: the description, BC");
    h.year = 1990;
    h.difficulty = 4;
    (void)pdos_slots_line(&h, NULL, got, sizeof got);
    desc(want, 4, "Abc", "Defs", "1990", 0);
    CHECK(strcmp((const char *)got, (const char *)want) == 0, "line: AD");
    h.year = 0;
    h.difficulty = 0;
    (void)pdos_slots_line(&h, NULL, got, sizeof got);
    desc(want, 0, "Abc", "Defs", "0", 0);
    CHECK(strcmp((const char *)got, (const char *)want) == 0, "line: year 0 is AD");
    h.year = -32768;
    (void)pdos_slots_line(&h, NULL, got, sizeof got);
    desc(want, 0, "Abc", "Defs", "-32768", 1);
    CHECK(strcmp((const char *)got, (const char *)want) == 0, "line: -32768 stays negative in 16 bits");
    h.year = -1;
    (void)pdos_slots_line(&h, NULL, got, sizeof got);
    desc(want, 0, "Abc", "Defs", "1", 1);
    CHECK(strcmp((const char *)got, (const char *)want) == 0, "line: 1 BC");
    (void)pdos_slots_line(NULL, NULL, got, sizeof got);
    (void)tab(want, 0u, PDOS_T_SL_TEXT, PDOS_SLT_EMPTY);
    CHECK(strcmp((const char *)got, (const char *)want) == 0 && got[0] == ' ', "line: the empty slot");
    (void)pdos_slots_line(NULL, "ODD.SAV", got, sizeof got);
    o = tab(want, 0u, PDOS_T_SL_TEXT, PDOS_SLT_SP1);
    (void)lit(want, o, "ODD.SAV");
    CHECK(strcmp((const char *)got, (const char *)want) == 0, "line: the name fallback");
    (void)pdos_slots_line(&h, NULL, got, 8u);
    CHECK(strlen((const char *)got) == 7u, "line: cut at the capacity");
}

/* ---- the view ------------------------------------------------------------------------------------------------- */
typedef struct FakeFile {
    char name[13];
    uint64_t t;
    uint8_t *data;
    uint32_t size;
    int err;
    int unlisted;                    /* readable, but not in the folder's list (more files than it holds) */
} FakeFile;
static FakeFile g_ff[16];
static int g_nff;

static int fake_list(const char *ext, HostDataFile *out, int max)
{
    int i, n = 0;
    (void)ext;
    for (i = 0; i < g_nff && n < max; i++) {
        if (!g_ff[i].unlisted) {
            out[n++] = hf(g_ff[i].name, g_ff[i].t);
        }
    }
    return n;
}

static int fake_read(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size)
{
    int i;
    for (i = 0; i < g_nff; i++) {
        if (_stricmp(g_ff[i].name, name) == 0) {
            *size = g_ff[i].size;
            if (g_ff[i].err) {
                return HOST_DATA_ERROR;
            }
            if (g_ff[i].size > cap) {
                return HOST_DATA_SIZE;
            }
            memcpy(buf, g_ff[i].data, g_ff[i].size);
            return HOST_DATA_OK;
        }
    }
    return HOST_DATA_MISSING;
}

static void add_fake(const char *name, uint64_t t, int human, int diff, int err)
{
    FakeFile *f = &g_ff[g_nff++];
    uint8_t *img = image(-2, PDOS_SLOTS_IMAGE, human, -2000 - (int)t, diff, "Lea", "Civs");
    memset(f, 0, sizeof *f);
    strncpy(f->name, name, 12u);
    f->t = t;
    f->err = err;
    f->data = (uint8_t *)malloc(PDOS_SLOTS_IMAGE);
    if (img != NULL && f->data != NULL) {
        f->size = (uint32_t)rll(img, PDOS_SLOTS_IMAGE, f->data);
    }
    free(img);
}

static void free_fakes(void)
{
    int i;
    for (i = 0; i < g_nff; i++) {
        free(g_ff[i].data);
    }
    g_nff = 0;
}

static void probe(uint16_t id, int phase, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, phase, ra, 1000000u);
    pdos_slots_on_probe(&p);
}

static int in_key(int kind, uint8_t key, char name[13])
{
    PdosSlotsIn in;
    memset(&in, 0, sizeof in);
    in.kind = (uint8_t)kind;
    in.key = key;
    return pdos_slots_input(&in, name);
}

static int in_mouse(int kind, int16_t x, int16_t y, int held, char name[13])
{
    PdosSlotsIn in;
    memset(&in, 0, sizeof in);
    in.kind = (uint8_t)kind;
    in.x = x;
    in.y = y;
    in.held = (uint8_t)held;
    return pdos_slots_input(&in, name);
}

/* the N point in the middle of item r */
static int16_t row_y(const PdosMenuBox *b, int r)
{
    return (int16_t)(b->y + 4 + (r + b->first_item) * b->h + b->h / 2);
}

/* the colours over the row rectangle of item r (R:1D05:0265..0273) */
static void row_colours(const PdosMenuBox *b, int r, int *n11, int *n15)
{
    const PdosMach *m = pdos_mn();
    int y0 = (r + b->first_item) * b->h + b->y + 4;
    int x, y;
    *n11 = 0;
    *n15 = 0;
    for (y = y0; y < y0 + b->h; y++) {
        for (x = b->x + 3; x < b->x + 3 + b->w + 5; x++) {
            uint8_t c = m->page[0].px[y * PDOS_SCR_W + x];
            *n11 += c == 11u;
            *n15 += c == 15u;
        }
    }
}

static void test_load(void)
{
    PdosMach *m = pdos_mn();
    const PdosMenuBox *b = pdos_slots_box();
    const PdosSlot *s = pdos_slots_slots();
    char name[13];
    int n11, n15, x, y, hdr12 = 0, r;
    uint16_t font = m->cur->font;
    g_nff = 0;
    add_fake("OLD.SAV", 10u, 1, 1, 0);
    add_fake("NEW.SAV", 30u, 2, 3, 0);
    add_fake("BAD.SAV", 20u, 9, 1, 0);           /* human 9: the name fallback */
    add_fake("ERR.SAV", 5u, 1, 1, 1);            /* unreadable: the name fallback */
    pdos_slots_set_query(fake_list, fake_read);
    pdos_slots_reset();
    probe(OBS_P_ShowSaveFileDialog, OBS_ENTER, 0x118000ACu);     /* the replay's chooser (row 125) */
    CHECK(pdos_slots_pending() == PDOS_SLOTS_NONE && !pdos_slots_open(), "load: the replay's chooser is not one");
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, 0x11E00807u);
    CHECK(pdos_slots_pending() == PDOS_SLOTS_LOAD, "load: pending after the entry");
    CHECK(pdos_slots_open() == 1 && pdos_slots_shown() && pdos_slots_live(), "load: drawn");
    CHECK(pdos_scene_is_ready(PDOS_SLOTS_ROW_LOAD), "load: row 4 ready");
    CHECK(m->cur->font == font, "load: the port's font kept");
    CHECK(m->page[0].px[0] == 15u && m->page[0].px[PDOS_SCR_W * PDOS_SCR_H - 1] == 15u &&
              m->page[0].px[5 * PDOS_SCR_W + 5] == 15u,
          "load: colour 15, no border");
    CHECK(b->x == PDOS_SLOTS_X && b->y == PDOS_SLOTS_LOAD_Y && !b->framed && b->nitems == 10 && b->nlines == 11 &&
              b->first_item == 1 && b->sel == 0 && b->bar == 15u && b->hdr == 3u,
          "load: the frameless box at (48, 65): %d %d framed %d items %d lines %d first %d sel %d bar %d hdr %d",
          b->x, b->y, b->framed, b->nitems, b->nlines, b->first_item, b->sel, b->bar, b->hdr);
    for (y = b->y + 5; y < b->y + 5 + b->h; y++) {
        for (x = b->x + 5; x < b->right; x++) {
            hdr12 += m->page[0].px[y * PDOS_SCR_W + x] == 12u;
        }
    }
    CHECK(hdr12 > 0, "load: the header in colour 12 (its colour byte)");
    row_colours(b, 0, &n11, &n15);
    CHECK(n11 > 0 && n15 == 0, "load: item 0 highlighted (%d, %d)", n11, n15);
    CHECK(strcmp(s[0].name, "NEW.SAV") == 0 && strcmp(s[1].name, "BAD.SAV") == 0 &&
              strcmp(s[2].name, "OLD.SAV") == 0 && strcmp(s[3].name, "ERR.SAV") == 0 && s[4].name[0] == '\0' &&
              s[9].name[0] == '\0',
          "load: the slots newest first: %s %s %s %s", s[0].name, s[1].name, s[2].name, s[3].name);
    CHECK(s[0].described && !s[1].described && s[2].described && !s[3].described && !s[4].described,
          "load: described from the header, else the name");
    CHECK(in_key(PDOS_SLOTS_IN_UP, 0u, name) == PDOS_SLOTS_GOING && b->sel == 0, "load: Up at item 0 (no wrap)");
    for (r = 0; r < 12; r++) {
        (void)in_key(PDOS_SLOTS_IN_DOWN, 0u, name);
    }
    CHECK(b->sel == 9, "load: Down stops at item 9 (%d)", b->sel);
    row_colours(b, 0, &n11, &n15);
    CHECK(n11 == 0, "load: item 0 no longer highlighted");
    (void)in_key(PDOS_SLOTS_IN_UP, 0u, name);
    CHECK(b->sel == 8, "load: Up (%d)", b->sel);
    (void)in_key(PDOS_SLOTS_IN_HOTKEY, s[2].line[1], name);
    CHECK(b->sel == 8, "load: the hotkey search goes on below item 8 only, no wrap (%d)", b->sel);
    (void)in_key(PDOS_SLOTS_IN_UP, 0u, name);
    while (b->sel > 0) {
        (void)in_key(PDOS_SLOTS_IN_UP, 0u, name);
    }
    r = in_key(PDOS_SLOTS_IN_HOTKEY, s[2].line[1], name);
    CHECK(r == PDOS_SLOTS_GOING && b->sel == 2, "load: the hotkey selects item 2 only (%d)", b->sel);
    r = in_key(PDOS_SLOTS_IN_ALT_V, 0u, name);
    CHECK(r == PDOS_SLOTS_GOING && b->sel == 2, "load: Alt+V consumed");
    r = in_mouse(PDOS_SLOTS_IN_RELEASE, (int16_t)(b->x + 10), row_y(b, 5), 0, name);
    CHECK(r == PDOS_SLOTS_GOING && b->sel == 2, "load: a release without a press ignored");
    r = in_mouse(PDOS_SLOTS_IN_MOVE, (int16_t)(b->x + 10), row_y(b, 5), 0, name);
    CHECK(r == PDOS_SLOTS_GOING && b->sel == 2, "load: a move without a press ignored");
    r = in_mouse(PDOS_SLOTS_IN_PRESS, (int16_t)(b->x + 10), row_y(b, 1), 0, name);
    CHECK(r == PDOS_SLOTS_GOING && b->sel == 1, "load: a press highlights its row (%d)", b->sel);
    r = in_mouse(PDOS_SLOTS_IN_MOVE, (int16_t)(b->x + 10), row_y(b, 3), 0, name);
    CHECK(r == PDOS_SLOTS_GOING && b->sel == 3, "load: the highlight follows (%d)", b->sel);
    r = in_mouse(PDOS_SLOTS_IN_MOVE, 2, row_y(b, 3), 0, name);
    CHECK(r == PDOS_SLOTS_GOING && b->sel == -1, "load: off the box no row (%d)", b->sel);
    r = in_mouse(PDOS_SLOTS_IN_RELEASE, (int16_t)(b->x + 10), row_y(b, 2), 1, name);
    CHECK(r == PDOS_SLOTS_GOING && b->sel == 2, "load: a release with a button held goes on (%d)", b->sel);
    r = in_mouse(PDOS_SLOTS_IN_RELEASE, (int16_t)(b->x + 10), row_y(b, 2), 0, name);
    CHECK(r == PDOS_SLOTS_CHOSEN && strcmp(name, "OLD.SAV") == 0, "load: the release chooses item 2 (%s)", name);
    CHECK(!pdos_slots_live() && pdos_slots_shown() && in_key(PDOS_SLOTS_IN_DOWN, 0u, name) == PDOS_SLOTS_CANCEL,
          "load: no input after the result, the screen still shown");
    /* the chooser asked again (commdlg's loop): the screen again */
    CHECK(pdos_slots_open() == 1 && pdos_slots_live() && b->sel == 0, "load: shown again, item 0");
    (void)in_key(PDOS_SLOTS_IN_DOWN, 0u, name);
    r = in_key(PDOS_SLOTS_IN_CHOOSE, 0u, name);
    CHECK(r == PDOS_SLOTS_CHOSEN && strcmp(name, "BAD.SAV") == 0, "load: Return on a used slot (%s)", name);
    (void)pdos_slots_open();
    for (r = 0; r < 5; r++) {
        (void)in_key(PDOS_SLOTS_IN_DOWN, 0u, name);
    }
    r = in_key(PDOS_SLOTS_IN_CHOOSE, 0u, name);
    CHECK(r == PDOS_SLOTS_CANCEL, "load: an empty slot cancels");
    (void)pdos_slots_open();
    r = in_mouse(PDOS_SLOTS_IN_PRESS, (int16_t)(b->right + 4), row_y(b, 0), 0, name);
    r = in_mouse(PDOS_SLOTS_IN_RELEASE, (int16_t)(b->right + 4), row_y(b, 0), 0, name);
    CHECK(r == PDOS_SLOTS_CANCEL, "load: a release off the rows cancels");
    (void)pdos_slots_open();
    r = in_key(PDOS_SLOTS_IN_ESCAPE, 0u, name);
    CHECK(r == PDOS_SLOTS_CANCEL && b->sel == -1, "load: Escape cancels, the bar off");
    (void)pdos_slots_open();
    r = in_key(PDOS_SLOTS_IN_ALT_H, 0u, name);
    CHECK(r == PDOS_SLOTS_CHOSEN && strcmp(name, "NEW.SAV") == 0, "load: Alt+H chooses (%s)", name);
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, 0x11E00807u);
    CHECK(pdos_slots_pending() == PDOS_SLOTS_NONE && !pdos_slots_shown() &&
              !pdos_scene_is_ready(PDOS_SLOTS_ROW_LOAD) && m->page[0].px[0] == 15u,
          "load: the exit ends the view, the screen stays on page 0");
    CHECK(pdos_slots_open() == 0, "load: nothing pending after the exit");
    free_fakes();
}

static void test_save(void)
{
    PdosMach *m = pdos_mn();
    const PdosMenuBox *b = pdos_slots_box();
    const PdosSlot *s = pdos_slots_slots();
    char name[13];
    uint8_t *before = (uint8_t *)malloc(PDOS_SCR_W * PDOS_SCR_H);
    PdosDac dac0;
    uint32_t n0 = pdos_fx_count("border");
    int i, r, bad = 0;
    if (before == NULL) {
        CHECK(0, "save: memory");
        return;
    }
    for (i = 0; i < PDOS_SCR_W * PDOS_SCR_H; i++) {
        m->page[0].px[i] = (uint8_t)(i % 7);
    }
    memcpy(before, m->page[0].px, PDOS_SCR_W * PDOS_SCR_H);
    for (i = 0; i < 256; i++) {
        m->dac.v[i][0] = (uint8_t)(i & 0x3F);
        m->dac.v[i][1] = 1u;
        m->dac.v[i][2] = 2u;
        pdos_ma()->dac.v[i][0] = 3u;
        pdos_ma()->dac.v[i][1] = (uint8_t)(i & 0x3F);
        pdos_ma()->dac.v[i][2] = 4u;
    }
    dac0 = m->dac;
    g_nff = 0;
    add_fake("CIVIL0.SAV", 40u, 1, 0, 0);
    add_fake("GAME.SAV", 50u, 1, 2, 0);
    pdos_slots_set_query(fake_list, fake_read);
    probe(OBS_P_ShowSaveFileDialog, OBS_ENTER, 0x1198017Du);
    CHECK(pdos_slots_pending() == PDOS_SLOTS_SAVE && pdos_fx_count("border") == n0 + 1u,
          "save: pending, the border's instance started at the entry");
    CHECK(pdos_slots_open() == 1 && pdos_scene_is_ready(PDOS_SLOTS_ROW_SAVE), "save: drawn, row 29 ready");
    CHECK(memcmp(m->dac.v, pdos_ma()->dac.v, sizeof m->dac.v) == 0, "save: the play palette while shown");
    CHECK(b->y == PDOS_SLOTS_SAVE_Y && !b->framed && b->nitems == 10 && b->sel == 0,
          "save: the box at (48, 33), item 0 (%d %d)", b->y, b->sel);
    for (i = PDOS_SLOTS_IN_X; i < PDOS_SLOTS_IN_X + PDOS_SLOTS_IN_W; i++) {
        bad += m->page[0].px[PDOS_SLOTS_IN_Y * PDOS_SCR_W + i] != 15u;
        bad += m->page[0].px[(PDOS_SLOTS_IN_Y + PDOS_SLOTS_IN_H - 1) * PDOS_SCR_W + i] != 15u;
    }
    CHECK(bad == 0, "save: the inner fill in colour 15 (%d)", bad);
    bad = 0;
    for (i = 0; i < 8; i++) {
        bad += m->page[0].px[i * PDOS_SCR_W + 100] != 15u;
    }
    CHECK(bad > 0, "save: the border in rows 0..7");
    CHECK(strcmp(s[0].name, "GAME.SAV") == 0 && strcmp(s[1].name, "CIVIL0.SAV") == 0 && s[2].name[0] == '\0',
          "save: the slots");
    (void)in_key(PDOS_SLOTS_IN_DOWN, 0u, name);
    (void)in_key(PDOS_SLOTS_IN_DOWN, 0u, name);
    r = in_key(PDOS_SLOTS_IN_CHOOSE, 0u, name);
    CHECK(r == PDOS_SLOTS_CHOSEN && strcmp(name, "CIVIL1.SAV") == 0, "save: an empty slot: the first free (%s)", name);
    probe(OBS_P_ShowSaveFileDialog, OBS_EXIT, 0x1198017Du);
    CHECK(memcmp(m->page[0].px, before, PDOS_SCR_W * PDOS_SCR_H) == 0 &&
              memcmp(m->dac.v, dac0.v, sizeof dac0.v) == 0 && !pdos_scene_is_ready(PDOS_SLOTS_ROW_SAVE),
          "save: page 0 and the DAC restored at the exit");
    /* the file written: the highlight on it */
    add_fake("CIVIL1.SAV", 45u, 1, 1, 0);
    probe(OBS_P_ShowSaveFileDialog, OBS_ENTER, 0x1198017Du);
    CHECK(pdos_fx_count("border") == n0 + 2u, "save: one instance per entry");
    (void)pdos_slots_open();
    CHECK(strcmp(s[1].name, "CIVIL1.SAV") == 0 && b->sel == 1, "save: the highlight on the last file (%d)", b->sel);
    r = in_key(PDOS_SLOTS_IN_CHOOSE, 0u, name);
    CHECK(r == PDOS_SLOTS_CHOSEN && strcmp(name, "CIVIL1.SAV") == 0, "save: a used slot: its file (%s)", name);
    (void)pdos_slots_open();
    CHECK(b->sel == 1, "save: shown again on the same file");
    r = in_key(PDOS_SLOTS_IN_ESCAPE, 0u, name);
    CHECK(r == PDOS_SLOTS_CANCEL && b->sel == -1, "save: Escape cancels, the bar off");
    probe(OBS_P_ShowSaveFileDialog, OBS_EXIT, 0x1198017Du);
    probe(OBS_P_ShowSaveFileDialog, OBS_ENTER, 0x1198017Du);
    (void)pdos_slots_open();
    CHECK(b->sel == 1, "save: Escape kept the last file (E168)");
    probe(OBS_P_ShowSaveFileDialog, OBS_EXIT, 0x1198017Du);
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, 0x11E00807u);
    (void)pdos_slots_open();
    (void)in_key(PDOS_SLOTS_IN_ESCAPE, 0u, name);
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, 0x11E00807u);
    probe(OBS_P_ShowSaveFileDialog, OBS_ENTER, 0x1198017Du);
    (void)pdos_slots_open();
    CHECK(b->sel == 0, "save: Load's Escape cleared the last file (E168 = -1)");
    probe(OBS_P_ShowSaveFileDialog, OBS_EXIT, 0x1198017Du);
    probe(OBS_P_ShowSaveFileDialog, OBS_ENTER, 0x1198017Du);
    CHECK(pdos_fx_count("border") == n0 + 5u, "save: instances counted shown or not");
    probe(OBS_P_ShowSaveFileDialog, OBS_EXIT, 0x1198017Du);
    free(before);
    free_fakes();
}

/* a CIVILn.SAV that the folder's list left out is never the free name (an empty slot never replaces a file) */
static void test_unlisted(void)
{
    const PdosMenuBox *b = pdos_slots_box();
    char name[13];
    int r;
    g_nff = 0;
    add_fake("GAME.SAV", 50u, 1, 2, 0);
    add_fake("CIVIL0.SAV", 40u, 1, 0, 0);
    add_fake("CIVIL1.SAV", 30u, 1, 0, 0);
    g_ff[1].unlisted = 1;
    g_ff[2].unlisted = 1;
    pdos_slots_set_query(fake_list, fake_read);
    probe(OBS_P_ShowSaveFileDialog, OBS_ENTER, 0x1198017Du);
    (void)pdos_slots_open();
    CHECK(pdos_slots_slots()[1].name[0] == '\0' && b->nitems == 10, "unlisted: one listed file");
    (void)in_key(PDOS_SLOTS_IN_DOWN, 0u, name);
    r = in_key(PDOS_SLOTS_IN_CHOOSE, 0u, name);
    CHECK(r == PDOS_SLOTS_CHOSEN && strcmp(name, "CIVIL2.SAV") == 0,
          "unlisted: the empty slot skips the existing CIVIL0.SAV and CIVIL1.SAV (%s)", name);
    probe(OBS_P_ShowSaveFileDialog, OBS_EXIT, 0x1198017Du);
    free_fakes();
}

#if CIV_OBSERVER
static int ev_key(uint16_t type, uint16_t vk, uint16_t ch, char name[13])
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.vk = vk;
    e.ch = ch;
    return present_slots_event(&e, name);
}

static int ev_mouse(uint16_t type, int16_t x, int16_t y, uint16_t buttons, uint8_t frame, char name[13])
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.x = x;
    e.y = y;
    e.buttons = buttons;
    e.frame = frame;
    return present_slots_event(&e, name);
}

static void test_bridge(void)
{
    const PdosMenuBox *b = pdos_slots_box();
    char name[13];
    int r;
    g_nff = 0;
    add_fake("A.SAV", 3u, 1, 1, 0);
    add_fake("B.SAV", 2u, 1, 1, 0);
    add_fake("C.SAV", 1u, 1, 1, 0);
    pdos_slots_set_query(fake_list, fake_read);
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, 0x11E00807u);
    (void)pdos_slots_open();
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x28u, 0u, name) == PRESENT_SLOTS_GOING && b->sel == 1, "bridge: Down");
    CHECK(ev_key(HOST_EV_KEYUP, 0x28u, 0u, name) == PRESENT_SLOTS_GOING && b->sel == 1, "bridge: a release");
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x26u, 0u, name) == PRESENT_SLOTS_GOING && b->sel == 0, "bridge: Up");
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x10u, 0u, name) == PRESENT_SLOTS_GOING &&
              ev_key(HOST_EV_KEYDOWN, 0x11u, 0u, name) == PRESENT_SLOTS_GOING && b->sel == 0,
          "bridge: Shift and Ctrl ignored");
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x25u, 0u, name) == PRESENT_SLOTS_GOING && b->sel == 0,
          "bridge: Left (a scan code, hotkey byte 0) finds nothing");
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x12u, 0u, name) == PRESENT_SLOTS_GOING &&
              ev_key(HOST_EV_KEYDOWN, 0x56u, 0x8076u, name) == PRESENT_SLOTS_GOING && b->sel == 0,
          "bridge: Alt+V consumed");
    r = ev_key(HOST_EV_KEYDOWN, 0x48u, 0x8068u, name);
    CHECK(r == PRESENT_SLOTS_CHOSEN && strcmp(name, "A.SAV") == 0, "bridge: Alt+H chooses (%d)", r);
    (void)ev_key(HOST_EV_KEYUP, 0x12u, 0u, name);
    (void)pdos_slots_open();
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x48u, 0x8068u, name) == PRESENT_SLOTS_GOING, "bridge: H after Alt's release");
    r = ev_mouse(HOST_EV_LBUTTONDOWN, (int16_t)(b->x + 10), row_y(b, 2), 1u, (uint8_t)PI_FRAME_N, name);
    CHECK(r == PRESENT_SLOTS_GOING && b->sel == 2, "bridge: a press at an N point (%d)", b->sel);
    r = ev_mouse(HOST_EV_MOUSEMOVE, (int16_t)(b->x + 10), row_y(b, 2), 1u, (uint8_t)PI_FRAME_WINDOWS, name);
    CHECK(r == PRESENT_SLOTS_GOING && b->sel == -1, "bridge: another frame's point is no row (%d)", b->sel);
    r = ev_mouse(HOST_EV_RBUTTONDOWN, (int16_t)(b->x + 10), row_y(b, 1), 3u, (uint8_t)PI_FRAME_N, name);
    r = ev_mouse(HOST_EV_LBUTTONUP, (int16_t)(b->x + 10), row_y(b, 1), 2u, (uint8_t)PI_FRAME_N, name);
    CHECK(r == PRESENT_SLOTS_GOING && b->sel == 1, "bridge: the right button still held");
    r = ev_mouse(HOST_EV_RBUTTONUP, (int16_t)(b->x + 10), row_y(b, 1), 0u, (uint8_t)PI_FRAME_N, name);
    CHECK(r == PRESENT_SLOTS_CHOSEN && strcmp(name, "B.SAV") == 0, "bridge: the last release chooses (%s)", name);
    (void)pdos_slots_open();
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x0Du, 0u, name) == PRESENT_SLOTS_CHOSEN, "bridge: Return without its character");
    (void)pdos_slots_open();
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x20u, 0x8020u, name) == PRESENT_SLOTS_CHOSEN, "bridge: Space");
    (void)pdos_slots_open();
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x1Bu, 0x801Bu, name) == PRESENT_SLOTS_CANCELLED, "bridge: Escape");
    (void)pdos_slots_open();
    CHECK(ev_key(HOST_EV_QUIT, 0u, 0u, name) == PRESENT_SLOTS_CANCELLED, "bridge: a quit cancels");
    pdos_slots_close();
    CHECK(ev_key(HOST_EV_KEYDOWN, 0x28u, 0u, name) == PRESENT_SLOTS_CANCELLED, "bridge: closed");
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, 0x11E00807u);
    free_fakes();
}
#endif

/* ---- host_data_list (headless) ---------------------------------------------------------------------------------- */
static void put_file(const char *dir, const char *name)
{
    char p[1200];
    FILE *f;
    snprintf(p, sizeof p, "%s\\%s", dir, name);
    f = fopen(p, "wb");
    if (f != NULL) {
        fputs("x", f);
        fclose(f);
    }
}

static uint64_t time_of(const HostDataFile *l, int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++) {
        if (strcmp(l[i].name, name) == 0) {
            return l[i].mtime;
        }
    }
    return 0xFFFFFFFFu;
}

/* the data folder's own save (read only): the core's Windows layout described */
static void test_real(const char *gamedata)
{
    char p[1100];
    FILE *f;
    uint8_t *buf = (uint8_t *)malloc(PDOS_SLOTS_FILE_CAP);
    uint8_t *scratch = (uint8_t *)malloc(PDOS_SLOTS_IMAGE);
    size_t n = 0u;
    PdosSlotHeader h;
    uint8_t line[PDOS_SLOTS_LINE];
    snprintf(p, sizeof p, "%s\\CAE3540B.SAV", gamedata);
    f = fopen(p, "rb");
    if (f != NULL && buf != NULL) {
        n = fread(buf, 1u, PDOS_SLOTS_FILE_CAP, f);
    }
    if (f != NULL) {
        fclose(f);
    }
    memset(&h, 0, sizeof h);
    CHECK(n > 0u && scratch != NULL && pdos_slots_header(buf, n, scratch, &h) && !h.dos && h.leader[0] != 0u &&
              h.civ[0] != 0u && h.year >= -4000 && h.year <= 2100,
          "the data folder's CAE3540B.SAV described (%u bytes; human %d year %d difficulty %d)", (unsigned)n,
          h.human, h.year, h.difficulty);
    (void)pdos_slots_line(&h, NULL, line, sizeof line);
    CHECK(strstr((const char *)line, (const char *)h.leader) != NULL || h.leader[0] >= 0x80u,
          "its line names its leader");
    free(buf);
    free(scratch);
}

static void test_list(const char *outdir)
{
    char dir[1100];
    char sub[1200];
    HostDataFile l[16];
    int n, fid;
    snprintf(dir, sizeof dir, "%s\\slots-data", outdir);
    (void)_mkdir(dir);
    snprintf(sub, sizeof sub, "%s\\DIR.SAV", dir);
    (void)_mkdir(sub);
    {
        static const char *const mine[] = {"PLAIN.SAV", "lower.sav", "longname1.SAV", "OTHER.SVE", "WRIT1.SAV",
                                           "WRIT2.SAV", "REAL.SAV"};
        size_t k;
        for (k = 0u; k < sizeof mine / sizeof mine[0]; k++) {
            char p[1200];
            snprintf(p, sizeof p, "%s\\%s", dir, mine[k]);
            (void)remove(p);                       /* this test's own files of an earlier run */
        }
    }
    put_file(dir, "PLAIN.SAV");
    put_file(dir, "lower.sav");
    put_file(dir, "longname1.SAV");
    put_file(dir, "OTHER.SVE");
    hh_set_datadir(dir);
    hh_data_set_time(NULL, 0u);
    fid = host_file_open("WRIT1.SAV", HOST_OPEN_WRITE, 1, 1);
    if (fid >= 0) {
        (void)host_file_write(fid, "y", 1u);
        (void)host_file_close(fid);
    }
    fid = host_file_open("WRIT2.SAV", HOST_OPEN_WRITE, 1, 1);
    if (fid >= 0) {
        (void)host_file_close(fid);
    }
    fid = host_file_open("PLAIN.SAV", HOST_OPEN_READ, 0, 0);
    if (fid >= 0) {
        (void)host_file_close(fid);
    }
    n = host_data_list("SAV", l, 16);
    CHECK(n == 4, "list: four .SAV files (no directory, no long name, no other extension): %d", n);
    CHECK(time_of(l, n, "PLAIN.SAV") == 0u && time_of(l, n, "lower.sav") == 0u, "list: unwritten files at 0");
    CHECK(time_of(l, n, "WRIT2.SAV") > time_of(l, n, "WRIT1.SAV") && time_of(l, n, "WRIT1.SAV") > 0u,
          "list: the run's writes in order");
    hh_data_set_time("plain.sav", 99u);
    n = host_data_list("SAV", l, 16);
    CHECK(time_of(l, n, "PLAIN.SAV") == 99u, "list: hh_data_set_time");
    hh_data_set_time("PLAIN.SAV", 0u);
    n = host_data_list("SAV", l, 16);
    CHECK(time_of(l, n, "PLAIN.SAV") == 0u, "list: the time removed");
    CHECK(host_data_list("SAV", l, 2) == 2 && host_data_list("", l, 16) == 0 && host_data_list("SAV", NULL, 4) == 0,
          "list: max, no extension, no buffer");
    /* the view over the real back end: a described file and the name fallback */
    {
        uint8_t *img = image(-2, PDOS_SLOTS_IMAGE, 2, -1500, 1, "Rea", "Ls");
        uint8_t *enc = (uint8_t *)malloc(PDOS_SLOTS_IMAGE * 2u);
        char p[1200];
        FILE *f;
        snprintf(p, sizeof p, "%s\\REAL.SAV", dir);
        f = fopen(p, "wb");
        if (img != NULL && enc != NULL && f != NULL) {
            size_t k = rll(img, PDOS_SLOTS_IMAGE, enc);
            (void)fwrite(enc, 1u, k, f);
        }
        if (f != NULL) {
            fclose(f);
        }
        free(img);
        free(enc);
        hh_data_set_time("REAL.SAV", 1000u);
        pdos_slots_set_query(NULL, NULL);
        probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, 0x11E00807u);
        (void)pdos_slots_open();
        CHECK(strcmp(pdos_slots_slots()[0].name, "REAL.SAV") == 0 && pdos_slots_slots()[0].described &&
                  !pdos_slots_slots()[1].described && pdos_slots_slots()[1].name[0] != '\0',
              "list: the screen over host_data_list and host_data_read");
        probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, 0x11E00807u);
        hh_data_set_time(NULL, 0u);
    }
}

int main(int argc, char **argv)
{
    long live0;
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_slots <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    test_order();
    test_decode();
    test_header();
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_slots");
    }
    pdos_compose_reset();
    (void)pdos_page2_from_store(pdos_mn());
    pdos_scene_reset();
    pdos_fx_reset();
    live0 = hh_live_allocs;
    test_line();
    test_load();
    test_save();
    test_unlisted();
#if CIV_OBSERVER
    test_bridge();
#endif
    test_real(argv[1]);
    test_list(argv[2]);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    pdos_slots_set_query(NULL, NULL);
    pdos_compose_reset();
    pdos_assets_close();
    return pdos_check_finish("test_pdos_slots");
}
