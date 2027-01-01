/*
 * test_psnes_slots.c - the SNES graphics' load and save pages (OPT-GFX-SNES-05, eleventh part;
 * docs/snes-graphics-record.md 36): a slot's row (the names and the year at the right end, the names cut to keep
 * the year, a file's name, an empty slot), the box's place (centred, kept inside a small frame), its model for
 * psnes_dialog_draw (the title, the ten rows, the selection) with the rows where psnes_dialog_layout puts them, the
 * hits (a row, the box, outside, another frame), the input (the keys, the letters, the choice of a used slot, Load's
 * empty slot, Save's free name, Escape, a press and release on a row, the selection following a held button, a click
 * outside, a lost capture) and the bridge (the files of a data folder listed and described, the probes' kinds).
 * No byte of the cartridge is in the repository: the images are written here.
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/input.h"
#include "../present/psnes_slots.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x130000u

static uint8_t *g_rom;

static PdosSlotHeader header(int year, const char *leader, const char *civ)
{
    PdosSlotHeader h;
    memset(&h, 0, sizeof h);
    h.year = (int16_t)year;
    memcpy(h.leader, leader, strlen(leader) < sizeof h.leader ? strlen(leader) : sizeof h.leader - 1u);
    memcpy(h.civ, civ, strlen(civ) < sizeof h.civ ? strlen(civ) : sizeof h.civ - 1u);
    return h;
}

static void test_describe(void)
{
    char row[PSNES_SLOTS_ROW + 1];
    PdosSlotHeader h = header(-4000, "Caesar", "Romans");
    psnes_slots_describe(&h, "A.SAV", row);
    CHECK(strcmp(row, "Caesar, Romans      4000 BC") == 0 && strlen(row) == PSNES_SLOTS_ROW,
          "a row: the names, the year at the right end ('%s')", row);
    h = header(1990, "Lincoln", "Americans");
    psnes_slots_describe(&h, "A.SAV", row);
    CHECK(strcmp(row, "Lincoln, Americans  1990 AD") == 0, "a year AD ('%s')", row);
    h = header(-50, "Abcdefghijklm", "Nopqrstuvwx");
    psnes_slots_describe(&h, NULL, row);
    CHECK(strcmp(row, "Abcdefghijklm, Nopqrs 50 BC") == 0, "long names cut to keep the year and a blank ('%s')",
          row);
    CHECK(strlen(row) == PSNES_SLOTS_ROW && row[PSNES_SLOTS_ROW - 6] == ' ', "the cut row's length and blank");
    psnes_slots_describe(NULL, "PLAIN.SAV", row);
    CHECK(strcmp(row, "PLAIN.SAV") == 0, "a file the core would reject: its name ('%s')", row);
    psnes_slots_describe(NULL, "", row);
    CHECK(strcmp(row, "(Empty)") == 0, "an empty slot");
    psnes_slots_describe(NULL, NULL, row);
    CHECK(strcmp(row, "(Empty)") == 0, "an empty slot without a name");
}

static void fill(PsnesSlots *s, int save)
{
    int k;
    memset(s, 0, sizeof *s);
    s->save = save;
    s->press = PSNES_SLOTS_ELSEWHERE;
    for (k = 0; k < PDOS_SLOTS_N; k++) {
        if (k < 6) {
            snprintf(s->file[k], sizeof s->file[k], "F%d.SAV", k);
            snprintf(s->row[k], sizeof s->row[k], "%c%d row", "CABCDE"[k], k);
        } else {
            memcpy(s->row[k], "(Empty)", 8);
        }
    }
    memcpy(s->free_name, "CIVIL3.SAV", 11);
}

static HostEvent ev(int type, unsigned vk, int x, int y, uint8_t frame)
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = (uint16_t)type;
    e.vk = (uint16_t)vk;
    e.x = (int16_t)x;
    e.y = (int16_t)y;
    e.frame = frame;
    return e;
}

static void test_place(void)
{
    static PsnesSlots s;
    static PsnesDialogModel d;
    PsnesDialogLayout l;
    uint32_t gen;
    int k, ok = 1;
    fill(&s, 1);
    s.sel = 4;
    gen = s.generation;
    psnes_slots_place(&s, PI_FRAME_SNES, 256, 224);
    CHECK(s.placed && s.frame == PI_FRAME_SNES && s.box.l == 8 && s.box.r == 248 && s.box.t == 14 &&
          s.box.b == 210 && s.generation != gen,
          "the box centred on the page (%d %d %d %d)", (int)s.box.l, (int)s.box.t, (int)s.box.r, (int)s.box.b);
    gen = s.generation;
    psnes_slots_place(&s, PI_FRAME_SNES, 256, 224);
    CHECK(s.generation == gen, "the same place: the page unchanged");
    psnes_slots_place(&s, PI_FRAME_WINDOWS, 1024, 768);
    CHECK(s.frame == PI_FRAME_WINDOWS && s.box.l == 392 && s.box.t == 286 && s.box.r == 632 && s.box.b == 482 &&
          s.generation != gen, "the box centred over a play frame");
    psnes_slots_place(&s, PI_FRAME_WINDOWS, 200, 100);
    CHECK(s.box.l == 0 && s.box.t == 0 && s.box.r == 200 && s.box.b == 100, "the box kept inside a small frame");
    psnes_slots_place(&s, PI_FRAME_SNES, 256, 224);
    psnes_slots_dialog(&s, &d);
    CHECK(d.hwnd == PSNES_SLOTS_HWND && d.kind == PSNES_DLG_MENU && d.nvis == 1 &&
          memcmp(&d.vis[0], &s.box, sizeof s.box) == 0 && memcmp(&d.box, &s.box, sizeof s.box) == 0 &&
          strcmp(d.title, "Save Game") == 0 && d.n == PDOS_SLOTS_N && d.cols == 1 && d.sel == 4 && d.nbut == 0,
          "the box's model: no core window, the title, the rows, the selection");
    for (k = 0; k < PDOS_SLOTS_N; k++)
        if (strcmp(d.option[k], s.row[k]) != 0) ok = 0;
    CHECK(ok, "the rows as the options");
    CHECK(psnes_dialog_layout(g_rom, &d, &l) && !l.prop && l.nlines == 1, "the box fits its rows, the letters apart");
    for (k = 0; k < PDOS_SLOTS_N; k++) {
        HostEvent e = ev(HOST_EV_MOUSEMOVE, 0, (l.opt[k].l + l.opt[k].r) / 2, l.opt[k].t, PI_FRAME_SNES);
        HostEvent b = ev(HOST_EV_MOUSEMOVE, 0, l.opt[k].l, l.opt[k].b - 1, PI_FRAME_SNES);
        if (psnes_slots_hit(&s, &e) != k || psnes_slots_hit(&s, &b) != k) ok = 0;
    }
    CHECK(ok && l.opt[0].t == s.box.t + PSNES_DLG_INSET + PSNES_DLG_LINE + PSNES_SLOTS_GAP &&
          l.opt[PDOS_SLOTS_N - 1].b <= l.bottom, "each row's hit where the layout puts it");
    fill(&s, 0);
    psnes_slots_place(&s, PI_FRAME_SNES, 256, 224);
    psnes_slots_dialog(&s, &d);
    CHECK(strcmp(d.title, "Continue Game") == 0, "Load's title");
}

static void test_hit(void)
{
    static PsnesSlots s;
    HostEvent e;
    fill(&s, 0);
    e = ev(HOST_EV_MOUSEMOVE, 0, 100, 100, PI_FRAME_SNES);
    CHECK(psnes_slots_hit(&s, &e) == PSNES_SLOTS_ELSEWHERE, "no place: no hit");
    psnes_slots_place(&s, PI_FRAME_SNES, 256, 224);
    e = ev(HOST_EV_MOUSEMOVE, 0, 100, 30, PI_FRAME_SNES);
    CHECK(psnes_slots_hit(&s, &e) == PSNES_SLOTS_IN_BOX, "the title's line: the box");
    e = ev(HOST_EV_MOUSEMOVE, 0, 10, 100, PI_FRAME_SNES);
    CHECK(psnes_slots_hit(&s, &e) == PSNES_SLOTS_IN_BOX, "the box's edge: the box");
    e = ev(HOST_EV_MOUSEMOVE, 0, 4, 100, PI_FRAME_SNES);
    CHECK(psnes_slots_hit(&s, &e) == PSNES_SLOTS_OUT, "left of the box: outside");
    e = ev(HOST_EV_MOUSEMOVE, 0, 100, 215, PI_FRAME_SNES);
    CHECK(psnes_slots_hit(&s, &e) == PSNES_SLOTS_OUT, "below the box: outside");
    e = ev(HOST_EV_MOUSEMOVE, 0, 100, 100, PI_FRAME_WINDOWS);
    CHECK(psnes_slots_hit(&s, &e) == PSNES_SLOTS_ELSEWHERE, "a point of another frame");
}

/* the centre of row k on the 256 x 224 page */
static int row_y(int k)
{
    return 14 + PSNES_DLG_INSET + PSNES_DLG_LINE + PSNES_SLOTS_GAP + 16 * k + 8;
}

static int key(PsnesSlots *s, unsigned vk, char name[13])
{
    HostEvent e = ev(HOST_EV_KEYDOWN, vk, 0, 0, PI_FRAME_SNES);
    int r = psnes_slots_step(s, &e, name);
    e.type = HOST_EV_KEYUP;
    (void)psnes_slots_step(s, &e, name);
    return r;
}

static void test_keys(void)
{
    static PsnesSlots s;
    char name[13];
    HostEvent e;
    uint32_t gen;
    fill(&s, 0);
    psnes_slots_place(&s, PI_FRAME_SNES, 256, 224);
    gen = s.generation;
    CHECK(key(&s, 0x26u, name) == 0 && s.sel == 0 && s.generation == gen, "Up on the first row: nothing");
    CHECK(key(&s, 0x28u, name) == 0 && s.sel == 1 && s.generation != gen, "Down");
    e = ev(HOST_EV_KEYDOWN, 0x28u, 0, 0, PI_FRAME_SNES);
    (void)psnes_slots_step(&s, &e, name);
    (void)psnes_slots_step(&s, &e, name);
    CHECK(s.sel == 3 && s.keys[0x28], "Down repeating while held");
    e.type = HOST_EV_KEYUP;
    (void)psnes_slots_step(&s, &e, name);
    CHECK(!s.keys[0x28], "its release");
    CHECK(key(&s, 0x23u, name) == 0 && s.sel == 9, "End: the last row");
    CHECK(key(&s, 0x28u, name) == 0 && s.sel == 9, "Down on the last row: nothing");
    CHECK(key(&s, 0x24u, name) == 0 && s.sel == 0, "Home: the first row");
    CHECK(key(&s, 0x22u, name) == 0 && s.sel == 9 && key(&s, 0x21u, name) == 0 && s.sel == 0, "Page Down, Page Up");
    CHECK(key(&s, 'C', name) == 0 && s.sel == 3 && key(&s, 'C', name) == 0 && s.sel == 0,
          "a letter: the next row starting with it, round to the first");
    CHECK(key(&s, 'Z', name) == 0 && s.sel == 0, "a letter no row starts with");
    s.sel = 2;
    memset(name, 0, sizeof name);
    CHECK(key(&s, 0x0Du, name) == 1 && strcmp(name, "F2.SAV") == 0, "Return on a used slot: its file");
    s.sel = 7;
    CHECK(key(&s, 0x20u, name) == -1, "Load: Space on an empty slot cancels");
    CHECK(key(&s, 0x1Bu, name) == -1, "Escape cancels");
    fill(&s, 1);
    s.sel = 7;
    CHECK(key(&s, 0x0Du, name) == 1 && strcmp(name, "CIVIL3.SAV") == 0, "Save: an empty slot, the free name");
    s.sel = 1;
    CHECK(key(&s, 0x0Du, name) == 1 && strcmp(name, "F1.SAV") == 0, "Save: a used slot, its file");
    s.free_name[0] = '\0';
    s.sel = 8;
    CHECK(key(&s, 0x0Du, name) == -1, "Save: an empty slot without a free name cancels");
    e = ev(HOST_EV_KEYDOWN, 0x41u, 0, 0, PI_FRAME_SNES);
    (void)psnes_slots_step(&s, &e, name);
    CHECK(s.keys[0x41] && psnes_slots_step(&s, &e, name) == 0, "a letter's repeat taken, nothing done");
}

static void test_mouse(void)
{
    static PsnesSlots s;
    char name[13];
    HostEvent e;
    fill(&s, 0);
    psnes_slots_place(&s, PI_FRAME_SNES, 256, 224);
    e = ev(HOST_EV_LBUTTONDOWN, 0, 100, row_y(3), PI_FRAME_SNES);
    CHECK(psnes_slots_step(&s, &e, name) == 0 && s.sel == 3 && s.mouse == 1 && s.press == 3, "a press on row 3");
    e = ev(HOST_EV_MOUSEMOVE, 0, 100, row_y(5), PI_FRAME_SNES);
    CHECK(psnes_slots_step(&s, &e, name) == 0 && s.sel == 5, "the selection follows the held button");
    e = ev(HOST_EV_LBUTTONUP, 0, 100, row_y(5), PI_FRAME_SNES);
    memset(name, 0, sizeof name);
    CHECK(psnes_slots_step(&s, &e, name) == 1 && strcmp(name, "F5.SAV") == 0 && s.mouse == 0,
          "the release on row 5 chooses it");
    e = ev(HOST_EV_MOUSEMOVE, 0, 100, row_y(1), PI_FRAME_SNES);
    CHECK(psnes_slots_step(&s, &e, name) == 0 && s.sel == 5, "no button: the pointer moves nothing");
    e = ev(HOST_EV_LBUTTONDOWN, 0, 2, 2, PI_FRAME_SNES);
    (void)psnes_slots_step(&s, &e, name);
    e = ev(HOST_EV_LBUTTONUP, 0, 3, 3, PI_FRAME_SNES);
    CHECK(psnes_slots_step(&s, &e, name) == -1, "a press and release outside the box cancels");
    e = ev(HOST_EV_LBUTTONDOWN, 0, 2, 2, PI_FRAME_SNES);
    (void)psnes_slots_step(&s, &e, name);
    e = ev(HOST_EV_LBUTTONUP, 0, 100, row_y(2), PI_FRAME_SNES);
    CHECK(psnes_slots_step(&s, &e, name) == 0 && s.sel == 5, "a press outside, a release on a row: nothing");
    e = ev(HOST_EV_RBUTTONDOWN, 0, 100, row_y(2), PI_FRAME_SNES);
    (void)psnes_slots_step(&s, &e, name);
    e = ev(HOST_EV_RBUTTONUP, 0, 2, 2, PI_FRAME_SNES);
    CHECK(psnes_slots_step(&s, &e, name) == 0 && s.sel == 2, "a press on a row, a release outside: nothing");
    e = ev(HOST_EV_LBUTTONDOWN, 0, 100, row_y(4), PI_FRAME_SNES);
    (void)psnes_slots_step(&s, &e, name);
    e = ev(HOST_EV_LBUTTONUP, 0, 100, row_y(4), PI_FRAME_SNES);
    e.ch = PI_CH_CAPTURE_LOST;
    CHECK(psnes_slots_step(&s, &e, name) == 0 && s.mouse == 0 && s.sel == 4, "a lost capture chooses nothing");
    e = ev(HOST_EV_LBUTTONUP, 0, 100, row_y(4), PI_FRAME_SNES);
    CHECK(psnes_slots_step(&s, &e, name) == 0, "a release without its press: nothing");
    e = ev(HOST_EV_LBUTTONDOWN, 0, 100, row_y(8), PI_FRAME_SNES);
    (void)psnes_slots_step(&s, &e, name);
    e = ev(HOST_EV_LBUTTONUP, 0, 100, row_y(8), PI_FRAME_SNES);
    CHECK(psnes_slots_step(&s, &e, name) == -1, "Load: a click on an empty slot cancels");
}

#if CIV_OBSERVER
static void wr16(uint8_t *b, unsigned at, int v)
{
    b[at] = (uint8_t)(v & 0xFF);
    b[at + 1u] = (uint8_t)((v >> 8) & 0xFF);
}

/* a raw DOS image (18DE0h bytes, read as it is): human 1 */
static void put_save(const char *dir, const char *name, int year, const char *leader, const char *civ)
{
    char p[1200];
    uint8_t *b = (uint8_t *)calloc(1u, PDOS_SLOTS_IMAGE_DOS);
    FILE *f;
    if (b == NULL) return;
    wr16(b, 0x00u, 7);
    wr16(b, 0x02u, 1);
    wr16(b, 0x08u, year);
    wr16(b, 0x0Au, 2);
    memcpy(b + 0x10 + 14, leader, strlen(leader));
    memcpy(b + 0x80 + 12, civ, strlen(civ));
    snprintf(p, sizeof p, "%s\\%s", dir, name);
    f = fopen(p, "wb");
    if (f != NULL) {
        (void)fwrite(b, 1u, PDOS_SLOTS_IMAGE_DOS, f);
        fclose(f);
    }
    free(b);
}

static ObsProbe probe(int id, uint32_t ra, int phase)
{
    ObsProbe p;
    memset(&p, 0, sizeof p);
    p.id = (uint16_t)id;
    p.ra = ra;
    p.phase = (uint8_t)phase;
    return p;
}

static void test_bridge(const char *outdir)
{
    char dir[1100], p[1200], name[13];
    PsnesDialogModel d;
    ObsProbe pr;
    HostEvent e;
    FILE *f;
    PsnesSlots *s;
    snprintf(dir, sizeof dir, "%s\\psnes-slots", outdir);
    (void)_mkdir(dir);
    put_save(dir, "ROME.SAV", -3000, "Caesar", "Romans");
    put_save(dir, "AZTEC.SAV", 1500, "Montezuma", "Aztecs");
    snprintf(p, sizeof p, "%s\\JUNK.SAV", dir);
    f = fopen(p, "wb");
    if (f != NULL) {
        fputs("x", f);
        fclose(f);
    }
    hh_set_datadir(dir);
    hh_data_set_time(NULL, 0u);
    hh_data_set_time("ROME.SAV", 300u);
    hh_data_set_time("AZTEC.SAV", 200u);
    hh_data_set_time("JUNK.SAV", 100u);
    psnes_slots_reset();
    CHECK(psnes_slots_pending() == PSNES_SLOTS_NONE && !psnes_slots_open() && !psnes_slots_live(),
          "no chooser: nothing to open");
    pr = probe(OBS_P_ShowSaveFileDialog, 0x118000ACu, OBS_ENTER);
    psnes_slots_probe(&pr);
    CHECK(psnes_slots_pending() == PSNES_SLOTS_NONE, "the replay's chooser stays the host's");
    pr = probe(OBS_P_LoadGameFromFileDialog, PDOS_SLOTS_RA_LOAD, OBS_ENTER);
    psnes_slots_probe(&pr);
    CHECK(psnes_slots_pending() == PSNES_SLOTS_LOAD && psnes_slots_open() && psnes_slots_live(),
          "Load a Saved Game's chooser: the load page");
    s = psnes_slots_page();
    CHECK(!s->save && s->sel == 0 && strcmp(s->file[0], "ROME.SAV") == 0 && strcmp(s->file[1], "AZTEC.SAV") == 0 &&
          strcmp(s->file[2], "JUNK.SAV") == 0 && s->file[3][0] == '\0',
          "the files newest first (%s %s %s)", s->file[0], s->file[1], s->file[2]);
    CHECK(strcmp(s->row[0], "Caesar, Romans      3000 BC") == 0 &&
          strcmp(s->row[1], "Montezuma, Aztecs   1500 AD") == 0 && strcmp(s->row[2], "JUNK.SAV") == 0 &&
          strcmp(s->row[3], "(Empty)") == 0,
          "described from their headers ('%s' '%s')", s->row[0], s->row[1]);
    CHECK(!psnes_slots_play(1024, 768, &d), "not on the play frame unless the profile says so");
    psnes_slots_on_play(1);
    CHECK(psnes_slots_play(1024, 768, &d) && d.hwnd == PSNES_SLOTS_HWND && d.box.l == 392 &&
          s->frame == PI_FRAME_WINDOWS, "on the play frame: the box over it");
    psnes_slots_on_play(0);
    e = ev(HOST_EV_KEYDOWN, 0x28u, 0, 0, PI_FRAME_WINDOWS);
    CHECK(psnes_slots_input(&e, name) == 0 && s->sel == 1, "the bridge's input");
    e = ev(HOST_EV_KEYDOWN, 0x0Du, 0, 0, PI_FRAME_WINDOWS);
    CHECK(psnes_slots_input(&e, name) == 1 && strcmp(name, "AZTEC.SAV") == 0 && !psnes_slots_live(),
          "chosen: the file, the page closed");
    e.type = HOST_EV_KEYUP;
    CHECK(psnes_slots_key_filter(&e) && !psnes_slots_key_filter(&e), "the choosing key's release taken once");
    pr.phase = OBS_EXIT;
    psnes_slots_probe(&pr);
    pr = probe(OBS_P_ShowSaveFileDialog, PDOS_SLOTS_RA_SAVE, OBS_ENTER);
    psnes_slots_probe(&pr);
    CHECK(psnes_slots_pending() == PSNES_SLOTS_SAVE && psnes_slots_open() && s->save && s->sel == 1 &&
          strcmp(s->free_name, "CIVIL0.SAV") == 0, "Save Game's chooser: the save page, on the file last chosen");
    psnes_slots_close();
    CHECK(!psnes_slots_live() && psnes_slots_input(&e, name) == -1, "closed: no input");
    pr.phase = OBS_EXIT;
    psnes_slots_probe(&pr);
    CHECK(psnes_slots_pending() == PSNES_SLOTS_NONE, "the chooser's exit");
    psnes_slots_reset();
    hh_data_set_time(NULL, 0u);
    snprintf(p, sizeof p, "%s\\ROME.SAV", dir);
    (void)remove(p);
    snprintf(p, sizeof p, "%s\\AZTEC.SAV", dir);
    (void)remove(p);
    snprintf(p, sizeof p, "%s\\JUNK.SAV", dir);
    (void)remove(p);
}
#endif

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_slots <gamedata> <outdir>\n");
        return 2;
    }
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    test_describe();
    test_place();
    test_hit();
    test_keys();
    test_mouse();
#if CIV_OBSERVER
    test_bridge(argv[2]);
#else
    (void)argv;
#endif
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_slots");
}
