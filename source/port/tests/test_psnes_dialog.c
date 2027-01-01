/*
 * test_psnes_dialog.c - the SNES graphics' message and choice boxes (OPT-GFX-SNES-05, first part;
 * docs/snes-graphics-record.md 26): the title's folding, its wrapping at the edition's advance and closed up, the
 * caption, the options' rows in one or two columns, the limit above the core's buttons, what a press means, the box
 * drawn in its visible parts (the frame, the letters, the chosen, disabled and plain options, the coin, the buttons),
 * the newspaper's box fitted to its headline (the edition's width, the window's, closed up for its height, drawn
 * there only), the other boxes' parts (a stack's rows after their icons, a list's rows to click, a message box's
 * third button) and the bridge idle.
 * No byte of the cartridge is in the repository: the font's glyphs are written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_dialog.h"
#include "../present/psnes_menu.h"
#include "../present/psnes_play.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x130000u
#define FONT 0x120000u
#define BACK 0x123456u                  /* the frame before the box */
#define W 200
#define H 120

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

static void build_font(void)
{
    glyph_col(0x0Bu, 1u, 0, 3, 14);     /* 'A': its stroke in column 1, its shadow in column 2 */
    glyph_col(0x0Bu, 2u, 1, 3, 14);
    glyph_col(0x4Du, 3u, 0, 4, 11);     /* the coin: a stroke in column 3 */
}

static uint32_t px_at(const PresentFrame *f, int32_t x, int32_t y)
{
    return f->px[(size_t)y * (size_t)f->w + (size_t)x] & 0xFFFFFFu;
}

static void clear(PresentFrame *f)
{
    int32_t i;
    for (i = 0; i < f->w * f->h; i++) f->px[i] = BACK;
}

static PresentRect rect(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect o;
    o.l = l;
    o.t = t;
    o.r = r;
    o.b = b;
    return o;
}

/* a box at (10, 10)-(190, 110) shown whole, its title t, n options "A" in cols columns */
static void model(PsnesDialogModel *m, const char *t, int n, int cols)
{
    int i;
    memset(m, 0, sizeof *m);
    m->hwnd = 0x1234u;
    m->box = rect(10, 10, 190, 110);
    m->nvis = 1;
    m->vis[0] = m->box;
    (void)psnes_dialog_fold(t, strlen(t), m->title, sizeof m->title);
    m->n = n;
    m->cols = cols;
    m->sel = -1;
    for (i = 0; i < n && i < PSNES_DLG_OPTIONS; i++) strcpy(m->option[i], "A");
}

static void button(PsnesDialogModel *m, int32_t l, int32_t t, const char *text)
{
    PsnesDialogButton *b = &m->but[m->nbut++];
    b->r = rect(l, t, l + 50, t + 20);
    strcpy(b->text, text);
}

static void test_fold(void)
{
    char out[16];
    CHECK(psnes_dialog_fold("A\r\nB\rC\nD", 8, out, sizeof out) == 7 && strcmp(out, "A\nB\nC\nD") == 0,
          "'\\r', '\\n' and \"\\r\\n\" one line break: %s", out);
    CHECK(psnes_dialog_fold("\xC6x\t", 3, out, sizeof out) == 4 && strcmp(out, "AEx ") == 0,
          "the rest folded as the DOS text's (C6h AE, a tab a blank): %s", out);
    CHECK(psnes_dialog_fold("ABCDEF", 2, out, sizeof out) == 2 && strcmp(out, "AB") == 0, "at most n bytes");
    CHECK(psnes_dialog_fold("AB\0CD", 5, out, sizeof out) == 2 && strcmp(out, "AB") == 0, "to the NUL");
    CHECK(psnes_dialog_fold("ABCDEF", 6, out, 4) == 3 && strcmp(out, "ABC") == 0, "cut at the buffer");
    CHECK(psnes_dialog_fold("x\xC6", 2, out, 3) == 1 && strcmp(out, "x") == 0, "a folded pair not split");
    out[0] = 'Z';
    CHECK(psnes_dialog_fold("AB", 2, out, 0) == 0 && out[0] == 'Z', "no buffer: nothing written");
}

static void test_layout(void)
{
    static PsnesDialogModel m;
    static PsnesDialogLayout l;
    model(&m, "AAAA AAAA AAAA AAAA AAAA AAAA", 2, 1);
    CHECK(psnes_dialog_layout(g_rom, &m, &l) == 1 && l.fits && !l.prop && l.x == 18 && l.right == 182 &&
              l.bottom == 102 && l.cap_y == -1,
          "the text one tile inside the box, at the edition's advance");
    CHECK(l.nlines == 2 && l.line[0].start == 0 && l.line[0].len == 19 && l.line[0].y == 18 &&
              l.line[1].start == 20 && l.line[1].len == 9 && l.line[1].y == 34,
          "the title wrapped at the last blank that fits (20 letters a line), the blank dropped");
    CHECK(l.opt[0].l == 18 && l.opt[0].t == 54 && l.opt[0].r == 182 && l.opt[0].b == 70 && l.opt[1].t == 70 &&
              l.opt[1].b == 86,
          "the options' rows after the title and a gap of four");
    strcpy(m.caption, "AA");
    (void)psnes_dialog_layout(g_rom, &m, &l);
    CHECK(l.cap_y == 18 && l.line[0].y == 34 && l.line[1].y == 50 && l.opt[0].t == 70, "the caption's line first");
    m.caption[0] = '\0';
    strcpy(m.title, "AA\nA");
    (void)psnes_dialog_layout(g_rom, &m, &l);
    CHECK(l.nlines == 2 && l.line[0].len == 2 && l.line[1].start == 3 && l.line[1].len == 1, "a line break");
    strcpy(m.title, "AAAAAAAAAAAAAAAAAAAAAAAAA");
    (void)psnes_dialog_layout(g_rom, &m, &l);
    CHECK(l.nlines == 2 && l.line[0].len == 20 && l.line[1].start == 20 && l.line[1].len == 5,
          "a word longer than a line broken at the letter");
    /* the core's button: the content above it; at the edition's advance it does not fit, closed up it does */
    model(&m, "AAAA AAAA AAAA AAAA AAAA AAAA", 2, 1);
    button(&m, 130, 84, "A");
    CHECK(psnes_dialog_layout(g_rom, &m, &l) == 1 && l.prop && l.bottom == 82 && l.nlines == 1 &&
              l.line[0].len == 29 && l.opt[0].t == 38 && l.opt[1].b == 70,
          "closed up: three pixels a letter, four a blank, the title on one line");
    model(&m, "A", 10, 1);
    button(&m, 130, 84, "A");
    CHECK(psnes_dialog_layout(g_rom, &m, &l) == 0 && !l.fits && l.prop && l.opt[9].t == 182,
          "too many options: laid out closed up, not fitting");
    model(&m, "A", 4, 2);
    (void)psnes_dialog_layout(g_rom, &m, &l);
    CHECK(l.opt[0].l == 18 && l.opt[0].r == 100 && l.opt[1].l == 100 && l.opt[1].t == 38 && l.opt[2].l == 18 &&
              l.opt[2].t == 54 && l.opt[3].l == 100 && l.opt[3].b == 70,
          "two columns: the options across, then down");
    model(&m, "", 1, 1);
    (void)psnes_dialog_layout(g_rom, &m, &l);
    CHECK(l.nlines == 0 && l.opt[0].t == 18, "no title: no gap before the options");
    model(&m, "A", 30, 9);
    (void)psnes_dialog_layout(g_rom, &m, &l);
    CHECK(l.opt[3].l == 141 && l.opt[4].l == 18 && l.opt[4].t == 54, "at most four columns, 24 options");
}

static void test_hit(void)
{
    static PsnesDialogModel m;
    model(&m, "A", 3, 1);
    button(&m, 130, 84, "A");
    m.disabled = 4u;
    CHECK(psnes_dialog_hit(g_rom, &m, 30, 45) == 0 && psnes_dialog_hit(g_rom, &m, 180, 61) == 1,
          "an option's row: its index");
    CHECK(psnes_dialog_hit(g_rom, &m, 30, 77) == PSNES_DLG_HIT_BOX, "a disabled option: the box");
    CHECK(psnes_dialog_hit(g_rom, &m, 30, 20) == PSNES_DLG_HIT_BOX && psnes_dialog_hit(g_rom, &m, 12, 45) ==
              PSNES_DLG_HIT_BOX,
          "the title and the frame: the box");
    CHECK(psnes_dialog_hit(g_rom, &m, 140, 90) == PSNES_DLG_HIT_BUTTON, "a core button");
    CHECK(psnes_dialog_hit(g_rom, &m, 5, 45) == PSNES_DLG_HIT_OUT && psnes_dialog_hit(g_rom, &m, 190, 45) ==
              PSNES_DLG_HIT_OUT,
          "outside");
    m.vis[0].r = 100;
    CHECK(psnes_dialog_hit(g_rom, &m, 150, 45) == PSNES_DLG_HIT_OUT && psnes_dialog_hit(g_rom, &m, 30, 45) == 0,
          "a hidden part of the box: outside");
    m.vis[0].r = 190;
    m.list = 1;
    CHECK(psnes_dialog_hit(g_rom, &m, 30, 45) == PSNES_DLG_HIT_BOX, "plain lines: no options to click");
    model(&m, "A", 10, 1);
    button(&m, 130, 84, "A");
    CHECK(psnes_dialog_hit(g_rom, &m, 30, 45) == 0 && psnes_dialog_hit(g_rom, &m, 30, 90) == PSNES_DLG_HIT_BOX,
          "an option below the content's limit: the box");
    m.hwnd = 0u;
    CHECK(psnes_dialog_hit(g_rom, &m, 30, 45) == PSNES_DLG_HIT_OUT, "no box");
}

static void test_draw(void)
{
    static PsnesDialogModel m;
    PresentFrame f;
    present_frame_init(&f, W, H);
    model(&m, "A", 2, 1);
    m.sel = 1;
    button(&m, 130, 84, "A");
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(px_at(&f, 10, 10) == 0u && px_at(&f, 11, 11) == PSNES_MENU_DARK && px_at(&f, 12, 12) == PSNES_MENU_SHADOW &&
              px_at(&f, 100, 10) == 0u && px_at(&f, 100, 12) == PSNES_MENU_SHADOW && px_at(&f, 100, 75) ==
              PSNES_MENU_FILL,
          "the edition's menu box over the dialog");
    CHECK(px_at(&f, 9, 9) == BACK && px_at(&f, 190, 60) == BACK && px_at(&f, 100, 110) == BACK, "nothing outside");
    CHECK(px_at(&f, 19, 21) == PSNES_MENU_INK && px_at(&f, 20, 21) == PSNES_MENU_SHADOW && px_at(&f, 18, 21) ==
              PSNES_MENU_FILL,
          "the title's letter in the font's stroke and shadow");
    CHECK(px_at(&f, 27, 41) == PSNES_MENU_INK && px_at(&f, 27, 57) == PSNES_MENU_RED && px_at(&f, 28, 57) ==
              PSNES_MENU_SHADOW,
          "the options indented, the chosen one red");
    CHECK(px_at(&f, 130, 84) == PSNES_MENU_SHADOW && px_at(&f, 178, 84) == PSNES_MENU_SHADOW &&
              px_at(&f, 130, 95) == PSNES_MENU_SHADOW && px_at(&f, 150, 103) == PSNES_MENU_DARKER &&
              px_at(&f, 179, 95) == PSNES_MENU_DARKER && px_at(&f, 135, 95) == PSNES_MENU_FILL,
          "the core's button raised at its place");
    CHECK(px_at(&f, 152, 89) == PSNES_MENU_INK && px_at(&f, 153, 89) == PSNES_MENU_SHADOW,
          "its label centred");
    m.but[0].pressed = 1;
    m.disabled = 1u;
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(px_at(&f, 152, 89) == PSNES_MENU_RED && px_at(&f, 27, 41) == PSNES_MENU_GRAY,
          "a pressed button's label red; a disabled option gray");
    m.list = 1;
    m.disabled = 0u;
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(px_at(&f, 19, 41) == PSNES_MENU_INK && px_at(&f, 19, 57) == PSNES_MENU_INK && px_at(&f, 27, 57) ==
              PSNES_MENU_FILL,
          "plain lines: not indented, none chosen");
    model(&m, "$", 0, 1);
    m.vis[0].r = 100;
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(px_at(&f, 21, 22) == PSNES_MENU_INK && px_at(&f, 22, 22) == PSNES_MENU_FILL, "the core's '$' the coin");
    CHECK(px_at(&f, 60, 60) == PSNES_MENU_FILL && px_at(&f, 150, 60) == BACK && px_at(&f, 150, 10) == BACK,
          "only the visible parts drawn");
    m.hwnd = 0u;
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(px_at(&f, 60, 60) == BACK, "no box: nothing drawn");
    present_frame_free(&f);
}

static void test_fit(void)
{
    static PsnesDialogModel m, o;
    PresentFrame f;
    model(&m, "AAAAAAAA AAAAAAAA AAAAAAAA", 0, 1);
    m.kind = PSNES_DLG_NEWS;
    psnes_dialog_fit(g_rom, &m, &o);
    CHECK(o.box.l == 24 && o.box.t == 36 && o.box.r == 176 && o.box.b == 84 && o.nvis == 1 && o.vis[0].l == 24 &&
              o.vis[0].b == 84 && o.kind == PSNES_DLG_NEWS && strcmp(o.title, m.title) == 0,
          "the headline's two lines in a box fitted to them in the middle of the window: %d %d %d %d", o.box.l,
          o.box.t, o.box.r, o.box.b);
    m.box = rect(0, 0, 400, 100);
    m.vis[0] = rect(0, 0, 100, 100);
    (void)psnes_dialog_fold("AAAA AAAA AAAA AAAA AAAA AAAA AAAA AAAA", 39u, m.title, sizeof m.title);
    psnes_dialog_fit(g_rom, &m, &o);
    CHECK(o.box.l == 76 && o.box.r == 324 && o.box.t == 26 && o.box.b == 74 && o.nvis == 1 && o.vis[0].l == 76 &&
              o.vis[0].r == 100,
          "a wide window: at most the edition's 30 letters a line; the visible part cut to the box");
    m.box = rect(0, 0, 200, 40);
    m.vis[0] = m.box;
    (void)psnes_dialog_fold("AAAAAAAA AAAAAAAA AAAAAAAA", 26u, m.title, sizeof m.title);
    psnes_dialog_fit(g_rom, &m, &o);
    CHECK(o.box.l == 52 && o.box.r == 148 && o.box.t == 4 && o.box.b == 36,
          "a low window: the letters closed up onto one line: %d %d %d %d", o.box.l, o.box.t, o.box.r, o.box.b);
    m.box = rect(0, 0, 20, 40);
    psnes_dialog_fit(g_rom, &m, &o);
    CHECK(o.box.l == 0 && o.box.r == 20 && o.box.b == 40, "too narrow: the window's box");
    model(&m, "AAAAAAAA AAAAAAAA AAAAAAAA", 0, 1);
    m.kind = PSNES_DLG_NEWS;
    psnes_dialog_fit(g_rom, &m, &o);
    present_frame_init(&f, W, H);
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &o, NULL);
    CHECK(px_at(&f, 24, 36) == 0u && px_at(&f, 26, 38) == PSNES_MENU_SHADOW && px_at(&f, 100, 60) ==
              PSNES_MENU_FILL && px_at(&f, 33, 47) == PSNES_MENU_INK && px_at(&f, 33, 63) == PSNES_MENU_INK,
          "the fitted box drawn with its two lines");
    CHECK(px_at(&f, 12, 12) == BACK && px_at(&f, 23, 60) == BACK && px_at(&f, 100, 35) == BACK && px_at(&f, 100, 84) ==
              BACK && px_at(&f, 176, 60) == BACK,
          "nothing of the window around it");
    present_frame_free(&f);
}

static void test_kinds(void)
{
    static PsnesDialogModel m;
    PresentFrame f;
    present_frame_init(&f, W, H);
    model(&m, "A", 2, 1);
    m.kind = PSNES_DLG_STACK;
    m.indent = 20;
    m.icon[0] = m.icon[1] = 0x0103;
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(px_at(&f, 47, 41) == PSNES_MENU_INK && px_at(&f, 27, 41) == PSNES_MENU_FILL && px_at(&f, 47, 57) ==
              PSNES_MENU_INK,
          "a stack's rows: the letters after the icon's place (no art: no icon)");
    CHECK(psnes_dialog_hit(g_rom, &m, 30, 45) == 0 && psnes_dialog_hit(g_rom, &m, 30, 61) == 1,
          "a stack's rows to click");
    model(&m, "A", 3, 1);
    m.kind = PSNES_DLG_LIST;
    m.sel = 2;
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(px_at(&f, 27, 73) == PSNES_MENU_RED && px_at(&f, 27, 57) == PSNES_MENU_INK &&
              psnes_dialog_hit(g_rom, &m, 30, 77) == 2,
          "a list's chosen row red, its rows to click");
    model(&m, "A", 5, 1);
    m.kind = PSNES_DLG_LIST;
    m.area = rect(20, 30, 120, 110);
    button(&m, 130, 84, "A");
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(px_at(&f, 29, 33) == PSNES_MENU_INK && px_at(&f, 29, 97) == PSNES_MENU_INK &&
              psnes_dialog_hit(g_rom, &m, 25, 97) == 4 && psnes_dialog_hit(g_rom, &m, 25, 33) == 0,
          "a list's rows in the core list's place, below the buttons' top");
    model(&m, "A", 0, 1);
    m.kind = PSNES_DLG_MSGBOX;
    button(&m, 20, 84, "A");
    button(&m, 75, 84, "A");
    button(&m, 130, 84, "A");
    clear(&f);
    psnes_dialog_draw(&f, g_rom, &m, NULL);
    CHECK(m.nbut == 3 && px_at(&f, 130, 84) == PSNES_MENU_SHADOW && px_at(&f, 179, 95) == PSNES_MENU_DARKER &&
              px_at(&f, 75, 84) == PSNES_MENU_SHADOW && psnes_dialog_hit(g_rom, &m, 150, 90) == PSNES_DLG_HIT_BUTTON,
          "a message box's three buttons");
    present_frame_free(&f);
}

static void test_bridge(void)
{
    static PsnesDialogModel m;
    HostEvent e, out[8];
    ObsEvent oe;
    psnes_dialog_reset();
    memset(&oe, 0, sizeof oe);
    oe.type = OBS_DLG_CREATE;
    oe.hwnd = 0x2222u;
    oe.u.create.tmpl = 148;
    psnes_dialog_event(&oe);
    memset(&m, 0x55, sizeof m);
    CHECK(psnes_dialog_read(g_rom, &m) == 0 && m.hwnd == 0u && m.sel == -1 && m.n == 0 && m.nbut == 0 && m.kind == 0,
          "no MenuZ, a dialog 148 with no newspaper: no box (cleared)");
    oe.hwnd = 0x2224u;
    oe.u.create.tmpl = 147;
    psnes_dialog_event(&oe);
    CHECK(psnes_dialog_read(g_rom, &m) == 0 && m.hwnd == 0u,
          "a discovery's dialog 147 with no such window in the core: no box");
    oe.type = OBS_WND_DESTROY;
    psnes_dialog_event(&oe);
    CHECK(psnes_dialog_read(g_rom, &m) == 0, "the discovery's window destroyed: no box");
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_LBUTTONDOWN;
    e.x = 30;
    e.y = 45;
    CHECK(psnes_dialog_owns(g_rom, &e) == 0 && psnes_dialog_filter(g_rom, &e, out, 8) == 0,
          "a press with no box: the core's");
    e.type = HOST_EV_LBUTTONUP;
    CHECK(psnes_dialog_owns(g_rom, &e) == 0 && psnes_dialog_filter(g_rom, &e, out, 8) == 0,
          "a release of no taken press: the core's");
    e.type = HOST_EV_KEYDOWN;
    CHECK(psnes_dialog_owns(g_rom, &e) == 0 && psnes_dialog_filter(g_rom, &e, out, 8) == 0, "keys: the core's");
}

/* text t in the font's codes at rom offset at, ended by end (FFh or FDh); the next offset */
static uint32_t put_text(uint32_t at, const char *t, uint8_t end)
{
    for (; *t != '\0'; t++) g_rom[at++] = (uint8_t)(*t == ' ' ? 0u : psnes_font_code(*t));
    g_rom[at++] = end;
    return at;
}

static void put_word(uint32_t at, uint32_t v)
{
    g_rom[at] = (uint8_t)v;
    g_rom[at + 1u] = (uint8_t)(v >> 8);
}

static void test_launch(void)
{
    static PsnesDialogModel m;
    uint32_t at;
    int i;
    /* C8:0000: the countries (word offsets in C8), C4:0A3E: the spaceship's texts (offsets in C4) */
    at = 0x080100u;
    for (i = 0; i < 14; i++) {
        put_word(0x080000u + 2u * (uint32_t)i, at & 0xFFFFu);
        at = put_text(at, i == 4 ? "America" : "Rome", 0xFFu);
    }
    at = 0x040B00u;
    put_word(0x040A3Eu, at & 0xFFFFu);
    at = put_text(at, " LAUNCH spaceship", 0xFFu);
    put_word(0x040A40u, at & 0xFFFFu);
    at = put_text(at, " Estimate arrival in", 0xFFu);
    put_word(0x040A48u, at & 0xFFFFu);
    at = put_text(at, "Confirm spaceship launch", 0xFFu);
    put_word(0x040A4Au, at & 0xFFFFu);
    at = put_text(at, "chance of success", 0xFFu);
    put_word(0x040A4Cu, at & 0xFFFFu);
    at = put_text(at, "No launch", 0xFDu);
    (void)put_text(at, "Launch CONFIRMED!", 0xFFu);

    memset(&m, 0, sizeof m);
    CHECK(psnes_dialog_launch(g_rom, &m, PSNES_DLG_SAY, 5, 2065) == 1 &&
          strcmp(m.title, "America LAUNCH spaceship\n Estimate arrival in 2065 AD") == 0,
          "the launch: the country of tribe 5, the edition's words and the arrival: '%s'", m.title);
    memset(&m, 0, sizeof m);
    CHECK(psnes_dialog_launch(g_rom, &m, PSNES_DLG_SAY, 0, 2065) == 0 && m.title[0] == '\0' &&
          psnes_dialog_launch(g_rom, &m, PSNES_DLG_SAY, 15, 2065) == 0 && m.title[0] == '\0',
          "the launch of no tribe: nothing written");
    m.n = 2;
    CHECK(psnes_dialog_launch(g_rom, &m, PSNES_DLG_ASK, 0, 78) == 1 &&
          strcmp(m.title, "Confirm spaceship launch\n78% chance of success") == 0 &&
          strcmp(m.option[0], "No launch") == 0 && strcmp(m.option[1], "Launch CONFIRMED!") == 0 && m.n == 2,
          "the question: its title with the chance, its two choices: '%s' '%s' '%s'", m.title, m.option[0],
          m.option[1]);
    memset(&m, 0, sizeof m);
    m.n = 1;
    CHECK(psnes_dialog_launch(g_rom, &m, PSNES_DLG_ASK, 0, 78) == 0 && m.title[0] == '\0',
          "the question with fewer than the core's two options: nothing written");
    CHECK(psnes_dialog_launch(NULL, &m, PSNES_DLG_SAY, 5, 2065) == 0 &&
          psnes_dialog_launch(g_rom, &m, 0, 5, 2065) == 0, "no cartridge, no kind: nothing");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_dialog <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    build_font();
    test_fold();
    test_layout();
    test_hit();
    test_draw();
    test_fit();
    test_kinds();
    test_bridge();
    test_launch();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_dialog");
}
