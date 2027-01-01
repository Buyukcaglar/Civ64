/*
 * test_psnes_leader.c - the SNES graphics' leader audiences (OPT-GFX-SNES-05, fourth part;
 * docs/snes-graphics-record.md 29): a speech's rows (wrapped at 30 letters, its line breaks, a long word, the
 * options after the circle with their later lines indented, the disabled ones left out, no empty lines around the
 * text), its pages (five rows a page before the options, the options' window by the selection), the box written into
 * the machine (the tiles' letters, shadow and box, the chosen lines' palette, the quill hidden), what a press
 * means, the setup and the copy's run (the stop at the screen's end, the wait loop, the face's turn and the return to
 * the loop) and the bridge idle.
 * No byte of the cartridge is in the repository: the font's glyphs and the routines are written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_leader.h"
#include "../present/psnes_machine.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x130000u
#define FONT 0x120000u                  /* D2:0000 */
#define D0 0x100000u                    /* bank D0's place in the image */
#define MAP 0x10000u                    /* BG1's tile map in the work RAM (7F:0000) */
#define TILES 0x1000u

static PsnesMachine g_m;
static uint8_t *g_rom;

/* glyph code's column col: its stroke (plane 0) or shadow (plane 1) in rows t..b-1 */
static void glyph_col(unsigned code, unsigned col, int plane, int t, int b)
{
    unsigned top = (code / 16u) * 32u + code % 16u;
    int y;
    for (y = t; y < b; y++) {
        uint32_t o = FONT + (top + (unsigned)(y / 8) * 16u) * 16u + (uint32_t)(y % 8) * 2u + (uint32_t)plane;
        g_rom[o] |= (uint8_t)(0x80u >> col);
    }
}

static void model(PsnesDialogModel *t, const char *title, int n, const char *const *opt)
{
    int i;
    memset(t, 0, sizeof *t);
    t->hwnd = 0x1234u;
    strcpy(t->title, title);
    for (i = 0; i < n; i++) strcpy(t->option[i], opt[i]);
    t->n = n;
}

static void test_rows(void)
{
    static const char *const k_two[2] = {"No.", "All right, let's sign a treaty of peace with us."};
    static const char *const k_three[3] = {"No.", "Yes.", "Third"};
    PsnesDialogModel t;
    PsnesLeaderPage p;
    model(&t, "Will you sign a peace treaty with us?", 2, k_two);
    CHECK(psnes_leader_pages(&t, 0, 1, &p) == 1, "a short speech: one page");
    CHECK(p.rows == 5 && !p.more, "its rows: 2 of the text, 1 + 2 of the options (%d)", p.rows);
    CHECK(strcmp(p.row[0], "Will you sign a peace treaty") == 0, "broken at the last blank that fits ('%s')", p.row[0]);
    CHECK(strcmp(p.row[1], "with us?") == 0 && p.option[0] == -1 && p.option[1] == -1, "the text's second row");
    CHECK(strcmp(p.row[2], "\x01 No.") == 0 && p.option[2] == 0, "an option after the circle ('%s')", p.row[2]);
    CHECK(strcmp(p.row[3], "\x01 All right, let's sign a") == 0 && p.option[3] == 1, "a long option ('%s')",
          p.row[3]);
    CHECK(strcmp(p.row[4], "  treaty of peace with us.") == 0 && p.option[4] == 1,
          "its later line indented by two ('%s')", p.row[4]);

    model(&t, "\n\nFirst\nABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 end\n\n", 0, NULL);
    (void)psnes_leader_pages(&t, 0, -1, &p);
    CHECK(p.rows == 3 && strcmp(p.row[0], "First") == 0, "no empty rows before the text, its break kept");
    CHECK(strcmp(p.row[1], "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123") == 0 && strcmp(p.row[2], "456789 end") == 0,
          "a word longer than a row: at the letter ('%s' '%s')", p.row[1], p.row[2]);

    model(&t, "Pick", 3, k_three);
    t.disabled = 1u << 1;
    (void)psnes_leader_pages(&t, 0, 2, &p);
    CHECK(p.rows == 3 && p.option[1] == 0 && p.option[2] == 2 && strcmp(p.row[2], "\x01 Third") == 0,
          "a disabled option left out, the others keep their indices");
}

static void test_pages(void)
{
    static const char *const k_opts[7] = {"a", "b", "c", "d", "e", "f", "g"};
    static const char *const k_long[4] = {"aaaa bbbb cccc dddd eeee ffff gggg hhhh",
                                          "aaaa bbbb cccc dddd eeee ffff gggg", "aaaa bbbb cccc dddd eeee ffff gg",
                                          "aaaa bbbb cccc dddd eeee ffff g"};
    PsnesDialogModel t;
    PsnesLeaderPage p;
    int i;
    model(&t, "1\n2\n3\n4\n5\n6\n7\n8", 2, k_opts);
    CHECK(psnes_leader_pages(&t, 0, 0, &p) == 2, "8 rows and 2 options: two pages");
    CHECK(p.rows == 5 && p.more && strcmp(p.row[0], "1") == 0 && strcmp(p.row[4], "5") == 0,
          "the first page: five rows of the text, more follows");
    CHECK(psnes_leader_pages(&t, 1, 0, &p) == 2 && p.rows == 5 && !p.more, "the last page: five rows");
    CHECK(strcmp(p.row[0], "6") == 0 && strcmp(p.row[2], "8") == 0 && p.option[3] == 0 && p.option[4] == 1,
          "the text's last rows, then the options");
    (void)psnes_leader_pages(&t, 9, 0, &p);
    CHECK(strcmp(p.row[0], "6") == 0, "a later page clamped to the last");

    model(&t, "1\n2\n3\n4", 2, k_opts);
    CHECK(psnes_leader_pages(&t, 0, 0, &p) == 2 && p.rows == 4 && p.more, "4 rows and 2 options: the text first");
    (void)psnes_leader_pages(&t, 1, 0, &p);
    CHECK(p.rows == 5 && strcmp(p.row[0], "2") == 0 && strcmp(p.row[2], "4") == 0 && p.option[3] == 0,
          "then its last three rows again with the options");

    model(&t, "x\ny", 7, k_opts);
    CHECK(psnes_leader_pages(&t, 0, 0, &p) == 2 && p.more && p.rows == 2, "seven options: the text on its own page");
    (void)psnes_leader_pages(&t, 1, 0, &p);
    for (i = 0; i < 5; i++) CHECK(p.option[i] == i, "the first options while the first is chosen (row %d)", i);
    (void)psnes_leader_pages(&t, 1, 6, &p);
    CHECK(p.rows == 5 && p.option[0] == 2 && p.option[4] == 6, "the window moved to the chosen last option");
    model(&t, "", 7, k_opts);
    CHECK(psnes_leader_pages(&t, 0, 3, &p) == 1 && p.rows == 5 && p.option[0] == 0, "no text: the options only");

    model(&t, "", 4, k_long);
    (void)psnes_leader_pages(&t, 0, 0, &p);
    CHECK(p.rows == 5 && p.option[0] == 0 && p.option[1] == 0 && p.option[4] == 2, "options of two rows each");
    CHECK(strcmp(p.row[1], "  ffff gggg hhhh") == 0, "an option's second row ('%s')", p.row[1]);
    (void)psnes_leader_pages(&t, 0, 2, &p);
    CHECK(p.rows == 5 && p.option[0] == 1 && p.option[2] == 2 && p.option[3] == 2 && p.option[4] == 3,
          "the window from the option before the chosen one's");
    (void)psnes_leader_pages(&t, 0, 3, &p);
    CHECK(p.rows == 4 && p.option[0] == 2 && p.option[3] == 3, "the last options: from an option's first row");
}

static void test_write(void)
{
    static const char *const k_two[2] = {"A", "AA"};
    PsnesDialogModel t;
    PsnesLeaderPage p;
    unsigned tile0, tile_c, e;
    memset(g_rom, 0, ROM_SIZE);
    glyph_col(0x0Bu, 1u, 0, 3, 14);     /* 'A': its stroke in column 1, its shadow in column 2 */
    glyph_col(0x0Bu, 2u, 1, 3, 14);
    psnes_machine_reset(&g_m, g_rom, ROM_SIZE);
    model(&t, "A", 2, k_two);
    (void)psnes_leader_pages(&t, 0, 1, &p);
    psnes_leader_write(&g_m, g_rom, &p, 1);
    tile0 = TILES + 0x100u * 16u;       /* row 0's first letter: 'A' */
    CHECK(g_m.ppu.vram[tile0 + 0] == 0xFFFFu, "the box above the letter (colour 3: %04X)", g_m.ppu.vram[tile0]);
    CHECK(g_m.ppu.vram[tile0 + 3] == 0xBFDFu, "the letter's row: colour 1 in column 1, 2 in column 2 (%04X)",
          g_m.ppu.vram[tile0 + 3]);
    CHECK(g_m.ppu.vram[tile0 + 8 + 3] == 0, "planes 2 and 3 clear");
    tile_c = TILES + (0x100u + 2u * 30u) * 16u;     /* the circle on row 1, no glyph in this image: the box */
    CHECK(g_m.ppu.vram[tile_c + 3] == 0xFFFFu, "an unknown letter drawn as the box");
    e = g_m.wram[MAP + (17u * 32u + 1u) * 2u] | g_m.wram[MAP + (17u * 32u + 1u) * 2u + 1u] << 8;
    CHECK(e == 0x2100u, "row 0: tile 100h, palette 0, priority (%04X)", e);
    e = g_m.wram[MAP + (21u * 32u + 2u) * 2u] | g_m.wram[MAP + (21u * 32u + 2u) * 2u + 1u] << 8;
    CHECK(e == (0x2400u | (0x100u + 4u * 30u + 1u)), "the chosen option's row: palette 1 (%04X)", e);
    e = g_m.wram[MAP + (26u * 32u + 30u) * 2u] | g_m.wram[MAP + (26u * 32u + 30u) * 2u + 1u] << 8;
    CHECK(e == (0x2000u | (0x100u + 9u * 30u + 29u)), "the box's last tile (%04X)", e);
    CHECK(g_m.wram[0x9D] == 0u && g_m.wram[0x9E] == 0u && g_m.wram[0x9F] == 0xE0u,
          "the quill below the screen (the torch is the pointer: %u)", g_m.wram[0x9F]);
    psnes_leader_write(&g_m, g_rom, NULL, -1);
    CHECK(g_m.ppu.vram[tile0 + 3] == 0xFFFFu && g_m.wram[0x9F] == 0xE0u, "an empty box, the quill hidden");
    e = g_m.wram[MAP + (21u * 32u + 2u) * 2u + 1u];
    CHECK((e & 0x1Cu) == 0u, "no chosen line in an empty box");
    p.more = 1;
    psnes_leader_write(&g_m, g_rom, &p, 1);
    CHECK(g_m.wram[0x9F] == 0xE0u, "more follows: the quill still hidden");
}

static void test_hit(void)
{
    PsnesLeaderPage p;
    memset(&p, 0, sizeof p);
    p.rows = 3;
    p.option[0] = -1;
    p.option[1] = 4;
    p.option[2] = 4;
    CHECK(psnes_leader_hit(&p, 8, 151) == 4 && psnes_leader_hit(&p, 247, 182) == 4, "an option's rows");
    CHECK(psnes_leader_hit(&p, 100, 140) == PSNES_LEADER_HIT_BOX, "the text's row: the box");
    CHECK(psnes_leader_hit(&p, 100, 200) == PSNES_LEADER_HIT_BOX, "an empty row: the box");
    CHECK(psnes_leader_hit(&p, 7, 140) == PSNES_LEADER_HIT_OUT, "left of the box");
    CHECK(psnes_leader_hit(&p, 248, 140) == PSNES_LEADER_HIT_OUT, "right of it");
    CHECK(psnes_leader_hit(&p, 100, 134) == PSNES_LEADER_HIT_OUT, "above it");
    CHECK(psnes_leader_hit(&p, 100, 215) == PSNES_LEADER_HIT_OUT, "below it");
}

static void test_run(void)
{
    static const uint8_t k_loop[8] = {0xEA, 0xEA, 0xEA, 0xEA, 0xEA, 0xEA, 0x80, 0xF8};
    static const uint8_t k_turn[7] = {0xA9, 0xFF, 0x00, 0x8D, 0x20, 0x01, 0x60};
    static const uint8_t k_screen[7] = {0x9C, 0x20, 0x01, 0x5C, 0xAB, 0xBF, 0xD0};
    uint16_t s;
    memset(g_rom, 0, ROM_SIZE);
    g_rom[0xFFFC] = 0x00;               /* the reset at 00:8000: a branch to itself */
    g_rom[0xFFFD] = 0x80;
    g_rom[0x8000] = 0x80;
    g_rom[0x8001] = 0xFE;
    memcpy(g_rom + D0 + 0xBF6F, k_screen, sizeof k_screen); /* D0:BF6F: the face not hostile (D0:BF85), JML D0:BFAB */
    g_rom[D0 + 0xBFAB] = 0x80;
    g_rom[D0 + 0xBFAC] = 0xFE;
    memcpy(g_rom + D0 + 0xE469, k_loop, sizeof k_loop);     /* the loop: E469..E46F, a branch back */
    memcpy(g_rom + D0 + 0xEB1E, k_turn, sizeof k_turn);     /* the turn: 7E:0120 FFFFh, RTS */
    psnes_machine_reset(&g_m, g_rom, ROM_SIZE);
    CHECK(psnes_leader_setup(&g_m, 0) == 0 && psnes_leader_setup(&g_m, 15) == 0, "leaders 1..14 only");
    CHECK(psnes_leader_setup(&g_m, 13) == 1, "a leader");
    CHECK(g_m.wram[0x7621] == 13u, "civilization 1's leader");
    CHECK(g_m.wram[0x1E00] == 0xA9u && g_m.wram[0x1E01] == 1u && g_m.wram[0x1E03] == 0x22u &&
          g_m.wram[0x1E04] == 0x6Fu && g_m.wram[0x1E05] == 0xBFu && g_m.wram[0x1E06] == 0xD0u &&
          g_m.wram[0x1E07] == 0x80u && g_m.wram[0x1E08] == 0xFEu, "LDA #1, JSL D0:BF6F, a branch to itself");
    CHECK(g_m.cp.pbr == 0x7Eu && g_m.cp.pc == 0x1E00u && g_m.cp.e == 0 && g_m.cp.p == 0x04u, "the CPU at the call");
    g_m.stop_pc = PSNES_LEADER_READY;
    (void)psnes_machine_frame(&g_m, NULL);
    CHECK(g_m.stopped_at == 1 && g_m.cp.pbr == 0xD0u && g_m.cp.pc == 0xBFABu, "stopped at the screen's end");
    psnes_leader_wait(&g_m);
    CHECK(g_m.cp.pbr == 0xD0u && g_m.cp.pc == 0xE469u && g_m.stop_pc == 0u && g_m.stopped_at == 0,
          "the CPU to the wait loop, no stop");
    CHECK(psnes_leader_hostile(&g_m) == 0, "not hostile");
    g_m.stop_pc = PSNES_LEADER_WAIT;
    (void)psnes_machine_frame(&g_m, NULL);
    CHECK(g_m.stopped_at == 1 && g_m.cp.pc == 0xE46Fu, "stopped in the loop after its wait");
    s = g_m.cp.s;
    CHECK(psnes_leader_turn(&g_m) == 1, "the turn");
    CHECK(g_m.cp.pbr == 0xD0u && g_m.cp.pc == 0xEB1Eu && g_m.cp.s == (uint16_t)(s - 2u), "the CPU at D0:EB1E");
    CHECK(g_m.wram[s] == 0xE4u && g_m.wram[s - 1u] == 0x68u, "its return: the loop (E468 + 1)");
    CHECK(g_m.stop_pc == PSNES_LEADER_WAIT && g_m.stopped_at == 0, "the stop kept");
    (void)psnes_machine_frame(&g_m, NULL);
    CHECK(g_m.stopped_at == 1 && g_m.cp.pc == 0xE46Fu && g_m.cp.s == s, "back in the loop, the stack as before");
    CHECK(psnes_leader_hostile(&g_m) == 1, "hostile");
    g_m.cp.s = 0x2000u;
    CHECK(psnes_leader_turn(&g_m) == 0, "no turn with the stack out of the low work RAM");
}

static void test_tribes(void)
{
    static const int k_leader[16] = {0, 1, 2, 3, 4, 5, 6, 7, 0, 8, 9, 10, 11, 12, 13, 14};
    int i;
    for (i = 0; i < 16; i++)
        CHECK(psnes_leader_of_tribe(i) == k_leader[i], "tribe %d: leader %d", i, psnes_leader_of_tribe(i));
    CHECK(psnes_leader_of_tribe(-1) == 0 && psnes_leader_of_tribe(16) == 0, "no other tribe");
}

static void test_bridge(void)
{
    HostEvent e, out[4];
    uint32_t gen, speech;
    psnes_leader_reset();
    gen = psnes_leader_generation();
    speech = psnes_leader_speech();
    psnes_leader_reset();
    CHECK(psnes_leader_generation() == gen + 1u && psnes_leader_speech() == speech + 1u, "a reset: new generations");
    CHECK(psnes_leader_ready() == 0 && psnes_leader_model()->speech == 0, "idle: no screen, no speech");
    CHECK(psnes_leader_sel() == -1 && psnes_leader_paging() == 0 && psnes_leader_page() == 0, "idle: no selection");
    psnes_leader_next();
    CHECK(psnes_leader_page() == 0, "idle: no page turned");
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_LBUTTONDOWN;
    e.x = 100;
    e.y = 150;
    CHECK(psnes_leader_filter(&e, out, 4) == 0, "idle: a press, nothing");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_leader <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    test_rows();
    test_pages();
    test_write();
    test_hit();
    test_run();
    test_tribes();
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_leader");
}
