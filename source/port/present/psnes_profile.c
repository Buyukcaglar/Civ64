/*
 * psnes_profile.c - the SNES graphics profile (psnes_profile.h; docs/snes-graphics-record.md 10, 11).
 *
 * Three copies of the cartridge run on psnes_machine.c. The intro runs from the reset at the core's intro start. The
 * preparation runs from the reset through the edition's title, menu and setup with a fixed joypad script, keeps the
 * picture unit at each of those screens (the templates) and stops at the start of its Birth; that state is kept too.
 * The Birth runs from the kept state after the core's setup (as the edition's, before its world: record 43), with the
 * chosen tribe and leader, to the start of the edition's world creation; the core's Birth before the setup is black
 * and passed over once its world is made. The menu and setup views are the templates with the core's entries
 * written into them, drawn by the picture unit.
 *
 * The core's scenes, menus, choices and names come from the Amiga profile's read-only bridge (pamiga_flow.h); the
 * input follows the Amiga profile's (pamiga_input.c): a choice is the core's own item clicked, then its OK.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "host.h"
#include "input.h"
#include "observe.h"
#include "pamiga_core.h"
#include "pamiga_flow.h"
#include "present.h"
#include "profile.h"
#include "psnes_audio.h"
#include "psnes_brief.h"
#include "psnes_city.h"
#include "psnes_cityview.h"
#include "psnes_dialog.h"
#include "psnes_leader.h"
#include "psnes_ending.h"
#include "psnes_names.h"
#include "psnes_scene.h"
#include "psnes_machine.h"
#include "psnes_map.h"
#include "psnes_play.h"
#include "psnes_name.h"
#include "psnes_pedia.h"
#include "psnes_pointer.h"
#include "psnes_quiz.h"
#include "psnes_production.h"
#include "psnes_profile.h"
#include "psnes_info.h"
#include "psnes_report.h"
#include "psnes_slots.h"
#include "psnes_status.h"
#include "w16_obs.h"

#define COPIER_HEADER 512u
#define MASTER_HZ 21477272u             /* the master clock (NTSC) */
#define FRAME_MASTER 357368u            /* master cycles a frame: 262 lines of 1364 */
#define BIRTH_ENTRY 0xC10E4Fu           /* the edition's Birth begins (after its setup) */
#define WORLD_ENTRY 0xCCA826u           /* its world creation begins: the Birth is over, the screen black */
#define PREP_LIMIT 2400u                /* frames: the preparation has failed beyond this */
#define PREP_SLICE 12u                  /* the preparation's frames a tick */
#define PREP_RUSH 240u                  /* the same while a Birth waits for it */
#define CATCH_UP 8u                     /* a running copy drops a delay of more frames than this */
#define CARET_US 500000u                /* the name page's caret blinks */
#define PENDING_US 5000000u             /* a queued menu choice expires */
#define ROWS 16                         /* the most rows of a page */
#define ROW_TEXT 28                     /* a row's text, NUL included */

enum { T_MENU = 0, T_DIFF, T_COMP, T_TRIBE, T_NAME, TEMPLATES };
#define PAGE_BRIEF TEMPLATES             /* the briefing: no template of its own, the tribe page's (psnes_brief.h) */
#define PAGE_SLOTS (TEMPLATES + 1)       /* the load page: the title menu's backdrop (psnes_slots.h) */
enum { PREP_RUN = 0, PREP_READY, PREP_FAILED };
enum { PREP_USER_NONE = 0, PREP_USER_SCENE, PREP_USER_LEADER, PREP_USER_ENDING };
enum { LEADER_SETUP = 0, LEADER_WAITING, LEADER_TURN, LEADER_TURNING };
enum { S_PRESS = 0, S_RELEASE, S_SNAP, S_ARM };

/* the preparation (record 11): at the machine's frame `frame`, before that frame runs */
typedef struct Step {
    uint16_t frame;
    uint8_t op;
    uint16_t arg;
} Step;
static const Step k_prep[] = {
    {400, S_PRESS, PSNES_PAD_START},   {404, S_RELEASE, 0},                  /* the startup to the title */
    {708, S_PRESS, PSNES_PAD_START},   {712, S_RELEASE, 0},                  /* the title to the menu */
    {866, S_SNAP, T_MENU},  {866, S_PRESS, PSNES_PAD_A},  {870, S_RELEASE, 0},   /* Game Start */
    {1024, S_SNAP, T_DIFF}, {1024, S_PRESS, PSNES_PAD_A}, {1028, S_RELEASE, 0},  /* Chieftain */
    {1182, S_SNAP, T_COMP}, {1182, S_PRESS, PSNES_PAD_A}, {1186, S_RELEASE, 0},  /* 7 civilizations */
    {1340, S_SNAP, T_TRIBE}, {1340, S_PRESS, PSNES_PAD_A}, {1344, S_RELEASE, 0}, /* Roman */
    {1498, S_SNAP, T_NAME}, {1498, S_PRESS, PSNES_PAD_A}, {1502, S_RELEASE, 0},  /* Caesar */
    {1502, S_ARM, 0}
};
#define PREP_STEPS (sizeof k_prep / sizeof k_prep[0])

/* a copy running at the edition's own pace from origin (the animation clock) */
typedef struct Run {
    PsnesMachine *m;
    uint64_t origin;
    uint32_t base;                      /* the machine's frame at origin */
} Run;

static struct {
    uint8_t *rom;                       /* the image without a copier header (owned) */
    uint32_t size;
    PsnesMachine *intro, *prep, *entry; /* the intro; the preparation, then each Birth; the Birth's start */
    PsnesPpu *tpl, *work;               /* the templates; the page being composed */
    PresentFrame frame;                 /* 256 x 224 */
    int prep_state;
    unsigned prep_next;                 /* the script's next step */
    unsigned tpl_ok;                    /* bit t: template t kept and recognised */
    Run intro_run, birth_run;
    int intro_on, intro_over, skip_intro;
    int birth_on, birth_over, birth_wait, skip_birth;
    int birth_new;                      /* 1 until the next briefing: its Birth not yet started */
    uint64_t intro_seen;                /* the core's intro start of the running copy */
    int view, full, shown, cursor_hidden;
    PsnesPointer pointer;               /* the edition's torch (psnes_pointer.h; ok 0: the game's cursor) */
    int pointer_frame;                  /* its picture issued (-1: none) */
    uint64_t now;                       /* the latest tick's animation time */
    PresentRect core_damage;
    PsnesMapArt *art;                   /* the map's squares and units (task -04; NULL: the core's map) */
    PsnesBlink blink;
    PsnesMove move;
    PsnesCityArt city_art;              /* the city page (task -04, sixth part; ok 0: the core's city window) */
    uint32_t city_drawn;                /* the city model's generation drawn into the frame */
    uint32_t build_drawn;               /* the build list's generation drawn into the frame */
    uint32_t name_drawn;                /* the city name page's generation drawn, its caret, its blink's origin */
    int name_caret;
    uint64_t name_origin;
    uint32_t cv_drawn;                  /* the city picture's generation composed, its brightness and box stage */
    int cv_bright, cv_stage;
    uint64_t cv_origin;
    PsnesReportArt report_art;          /* the advisor pages (task -05, second part; ok 0: the core's reports) */
    uint32_t report_drawn;              /* the report model's generation drawn into the frame */
    PsnesInfoArt info_art;              /* the World reports' pages (task -05, sixth part; ok 0: the core's) */
    uint32_t info_drawn;                /* the World report model's generation drawn into the frame */
    PsnesPediaArt pedia_art;            /* the Civilopedia's pages (task -05, eighth part; ok 0: the core's) */
    uint32_t pedia_drawn;               /* the Civilopedia model's generation drawn into the frame */
    uint32_t quiz_drawn;                /* the quiz model's */
    Run scene_run;                      /* a city scene on the preparation's machine (psnes_scene.h) */
    uint32_t scene_gen;                 /* the scene's generation started */
    int scene_ok, scene_pressed;        /* its machine runs; A pressed for the founding's second part */
    int prep_user;                      /* what the preparation's machine was last set up for (PREP_USER_*) */
    uint32_t scene_release;             /* the machine's frame that releases A */
    Run leader_run;                     /* a leader audience on the preparation's machine (psnes_leader.h) */
    uint32_t leader_gen;                /* the audience's generation started */
    int leader_ok, leader_stage;        /* its machine runs; LEADER_SETUP, _WAITING or _TURNING */
    uint32_t leader_speech;             /* the speech, page and selection written into the box (~0: none yet) */
    int leader_page, leader_sel;
    Run ending_run;                     /* an ending on the preparation's machine (psnes_ending.h) */
    uint32_t ending_gen;                /* the ending's generation started */
    int ending_ok, ending_press;        /* its machine runs; a press waiting to be its A */
    uint32_t ending_release;            /* the machine's frame that releases A */
    unsigned leader_vk;                 /* the key that turned a page: its characters are not the core's */
    unsigned quiz_vk;                   /* the key that paged the quiz's text: its characters are not the core's */
    unsigned brief_vk;                  /* the key that paged the briefing: its characters are not the core's */
    uint32_t brief_drawn;               /* the briefing's generation drawn into the frame */
    uint32_t slots_drawn;               /* the load page's generation drawn into the frame */
    uint16_t slots_active;              /* the core's active window while that page showed */
    /* the page: its rows, their texts and places, the selection */
    int page, rows, count, sel, seen;   /* count: the tribe page's rows a column */
    uint16_t page_dialog;
    char text[ROWS][ROW_TEXT];
    PresentRect rect[ROWS];
    char tribe_text[ROWS][ROW_TEXT];    /* the tribe page's items (0: Custom), for the name page's heading */
    int tribe_count;
    int drawn_page, drawn_sel, drawn_caret;
    uint32_t drawn_gen;
    uint64_t caret_origin;
} g;
static PamigaFlow g_flow;
static const char *const k_message = "The SNES files have not been located.";

static void advance(uint64_t now);

/* ---- the image ------------------------------------------------------------------------------------------------ */
static void free_all(void)
{
    if (g.rom != NULL) host_free(g.rom);
    if (g.intro != NULL) host_free(g.intro);
    if (g.prep != NULL) host_free(g.prep);
    if (g.entry != NULL) host_free(g.entry);
    if (g.tpl != NULL) host_free(g.tpl);
    if (g.work != NULL) host_free(g.work);
    if (g.art != NULL) host_free(g.art);
    if (g.frame.px != NULL) present_frame_free(&g.frame);
    psnes_play_free();
    memset(&g, 0, sizeof g);
}

int psnes_gfx_open(const uint8_t *image, size_t size)
{
    free_all();
    if (!psnes_audio_pinned(image, size)) return -1;
    if (size == PSNES_AUDIO_ROM_SIZE + COPIER_HEADER) {
        image += COPIER_HEADER;
        size -= COPIER_HEADER;
    }
    g.rom = host_alloc(size);
    memcpy(g.rom, image, size);
    g.size = (uint32_t)size;
    g.intro = host_alloc(sizeof *g.intro);
    g.prep = host_alloc(sizeof *g.prep);
    g.entry = host_alloc(sizeof *g.entry);
    g.tpl = host_alloc(TEMPLATES * sizeof *g.tpl);
    g.work = host_alloc(sizeof *g.work);
    present_frame_init(&g.frame, PSNES_PPU_W, PSNES_PPU_LINES);
    g.art = host_alloc(sizeof *g.art);
    if (!psnes_map_art_init(g.art, g.rom, g.size)) {
        host_free(g.art);
        g.art = NULL;
    }
    (void)psnes_city_art_init(&g.city_art, g.rom, g.size);
    (void)psnes_report_art_init(&g.report_art, g.rom, g.size);
    (void)psnes_info_art_init(&g.info_art, g.rom, g.size);
    g.info_art.world = g.art != NULL && g.art->world.ok ? &g.art->world : NULL;     /* the World Map's */
    (void)psnes_pedia_art_init(&g.pedia_art, g.rom, g.size);
    (void)psnes_pointer_init(&g.pointer, g.rom, g.size);
    psnes_names_init(g.rom);
    g.prep_state = PREP_FAILED;         /* started by the profile's reset */
    return 0;
}

void psnes_gfx_close(void)
{
    free_all();
}

int psnes_gfx_ready(void)
{
    return g.rom != NULL;
}

int psnes_gfx_prepared(void)
{
    if (g.rom == NULL || g.prep_state == PREP_FAILED) return -1;
    return g.prep_state == PREP_READY && g.tpl_ok == (1u << TEMPLATES) - 1u ? 1 : 0;
}

const char *psnes_message(void)
{
    return k_message;
}

/* ---- the copies ------------------------------------------------------------------------------------------------- */
static void whole(void)
{
    PresentRect r;
    r.l = r.t = 0;
    r.r = PSNES_PPU_W;
    r.b = PSNES_PPU_LINES;
    present_frame_damage(&g.frame, r);
}

static void show_ppu(const PsnesPpu *p)
{
    int y;
    for (y = 0; y < PSNES_PPU_LINES; y++) psnes_ppu_line(p, y + 1, g.frame.px + (size_t)y * PSNES_PPU_W);
    whole();
}

static void black(void)
{
    memset(g.frame.px, 0, (size_t)PSNES_PPU_W * PSNES_PPU_LINES * sizeof g.frame.px[0]);
    whole();
}

static void run_start(Run *r, PsnesMachine *m, uint64_t now)
{
    r->m = m;
    r->origin = now;
    r->base = m->frame;
}

/* the frames due by now (at most CATCH_UP: a longer delay moves the origin), the last drawn when draw is 1; a copy
 * stopped at its stop_pc runs no further */
static void run(Run *r, uint64_t now, int draw)
{
    uint64_t due;
    if (now < r->origin || r->m->stopped_at) return;
    due = r->base + (now - r->origin) * MASTER_HZ / ((uint64_t)FRAME_MASTER * 1000000u);
    if (due <= r->m->frame) return;
    if (due - r->m->frame > CATCH_UP) {
        r->origin = now;
        r->base = r->m->frame + 1u;
        due = r->base;
    }
    while (r->m->frame < due) {
        int last = (uint64_t)r->m->frame + 1u == due && draw;
        int ended = psnes_machine_frame(r->m, last ? g.frame.px : NULL);
        if (last) whole();
        if (!ended) break;
    }
}

static int template_ok(int t)
{
    const PsnesPpu *p = &g.tpl[t];
    if (p->inidisp != 0x0Fu) return 0;
    if (t == T_NAME) return p->oam[5 * 4 + 2] == 0xF1u && p->oam[6 * 4 + 2] == 0xF1u;
    return p->oam[2] == 0xEEu && p->oam[3] == 0x3Fu;   /* the quill */
}

/* up to `frames` frames of the preparation */
static void prep(unsigned frames)
{
    PsnesMachine *m = g.prep;
    while (frames-- > 0u && g.prep_state == PREP_RUN) {
        while (g.prep_next < PREP_STEPS && k_prep[g.prep_next].frame <= m->frame) {
            const Step *s = &k_prep[g.prep_next++];
            if (s->op == S_PRESS) m->pad = s->arg;
            else if (s->op == S_RELEASE) m->pad = 0;
            else if (s->op == S_ARM) m->stop_pc = BIRTH_ENTRY;
            else {
                g.tpl[s->arg] = m->ppu;
                if (template_ok(s->arg)) g.tpl_ok |= 1u << s->arg;
            }
        }
        if (m->frame > PREP_LIMIT) {
            g.prep_state = PREP_FAILED;
        } else if (!psnes_machine_frame(m, NULL)) {
            memcpy(g.entry, m, sizeof *m);
            g.entry->cp.bus = g.entry;
            g.entry->stopped_at = 0;
            g.prep_state = PREP_READY;
        }
    }
}

/* ---- the pages (record 11) -------------------------------------------------------------------------------------- */
static uint16_t *bg1_map(PsnesPpu *p)
{
    return p->vram + (((unsigned)p->bgsc[0] & 0xFCu) << 8 & 0x7C00u);
}

static uint32_t bg1_chars(const PsnesPpu *p)
{
    return ((uint32_t)p->bgnba[0] & 0x0Fu) << 12 & 0x7000u;
}

/* the list font's top tile of character c (the setup pages' 4-bit font; the bottom is 10h on), blank for others */
static unsigned list_tile(int c)
{
    if (c >= 'A' && c <= 'P') return 0x060u + (unsigned)(c - 'A');
    if (c >= 'Q' && c <= 'Z') return 0x080u + (unsigned)(c - 'Q');
    if (c >= 'a' && c <= 'f') return 0x08Au + (unsigned)(c - 'a');
    if (c >= 'g' && c <= 'v') return 0x0A0u + (unsigned)(c - 'g');
    if (c >= 'w' && c <= 'z') return 0x0C0u + (unsigned)(c - 'w');
    return 0x0C4u;
}

/* the text character at (x, y) and (x, y + 1) */
static void put_char(uint16_t *map, int x, int y, unsigned tile, unsigned attr)
{
    map[y * 32 + x] = (uint16_t)(tile | attr);
    map[(y + 1) * 32 + x] = (uint16_t)((tile + 0x10u) | attr);
}

static void place(PresentRect *r, int l, int t, int w, int h)
{
    r->l = l;
    r->t = t;
    r->r = l + w;
    r->b = t + h;
}

/* the template's quill below the picture: the SNES graphics' only pointer is the mouse's torch (cursor(), record 39) */
static void quill_hide(PsnesPpu *p)
{
    p->oam[1] = 0xE0u;
}

/* item i's window text: '&' marks removed ("&&" kept as '&'), folded (pdos_fold), outer blanks dropped */
static void item_text(int i, char *out)
{
    out[0] = 0;
#if CIV_OBSERVER
    {
        W16qWnd w;
        uint8_t raw[128], folded[128];
        size_t n = 0, k, a = 0, b;
        if (i < 0 || i >= 21 || g_flow.menu_item[i] == 0u || !w16q_wnd(g_flow.menu_item[i], &w)) return;
        for (k = 0; w.text[k] != 0 && n < sizeof raw - 1u; k++) {
            if (w.text[k] == '&' && w.text[k + 1] != '&') continue;
            if (w.text[k] == '&') k++;
            raw[n++] = (uint8_t)w.text[k];
        }
        raw[n] = 0;
        b = psnes_fold(raw, n, folded, sizeof folded);
        while (a < b && folded[a] == ' ') a++;
        while (b > a && folded[b - 1u] == ' ') b--;
        if (b - a > ROW_TEXT - 1u) b = a + ROW_TEXT - 1u;
        memcpy(out, folded + a, b - a);
        out[b - a] = 0;
    }
#else
    (void)i;
#endif
}

/* the core's menu as rows: the title menu's items, the difficulty's and competition's, the tribes (item 0, Custom,
 * has no row; count a column) */
static void read_rows(int page)
{
    int i, first = page == T_TRIBE ? 1 : 0, n = g_flow.menu_items - first;
    if (n > (page == T_TRIBE ? 14 : page == T_MENU ? 10 : 5)) n = page == T_TRIBE ? 14 : page == T_MENU ? 10 : 5;
    if (n < 0) n = 0;
    g.rows = n;
    for (i = 0; i < n; i++) item_text(i + first, g.text[i]);
    g.count = page == T_TRIBE ? (n + 1) / 2 : n;
    if (page == T_TRIBE) {
        for (i = 0; i <= n && i < ROWS; i++) item_text(i, g.tribe_text[i]);
        g.tribe_count = g.count;
    }
}

static void draw_menu(PsnesPpu *p)
{
    const PsnesPpu *d = &g.tpl[T_DIFF];
    uint16_t *map = bg1_map(p), clear = map[0];
    uint32_t src = bg1_chars(d) + 0x0600u, dst = bg1_chars(p) + 0x2600u;
    int n = g.rows, w = 1, i, x, y, x0, y0, bw, bh;
    /* the list font (tiles 60h..EFh of the setup pages) as BG1's tiles 260h.., the selection's colours */
    if (src + 0x900u <= 0x8000u && dst + 0x900u <= 0x8000u)
        memcpy(p->vram + dst, d->vram + src, 0x900u * sizeof p->vram[0]);
    memcpy(p->cgram + 32, d->cgram + 32, 16u * sizeof p->cgram[0]);
    for (i = 0; i < 1024; i++) map[i] = clear;
    for (i = 0; i < n; i++) {
        int len = (int)strlen(g.text[i]);
        if (len > w) w = len;
    }
    bw = w + 4;                         /* the frame, two columns (the edition's quill's), the text, the frame */
    bh = 2 * n + 2;
    x0 = (32 - bw) / 2;
    y0 = (28 - bh) / 2;
    for (y = 0; y < bh; y++)
        for (x = 0; x < bw; x++) {
            int edge_y = y == 0 || y == bh - 1, edge_x = x == 0 || x == bw - 1;
            unsigned e = edge_y ? (edge_x ? 0x010u : 0x011u) : edge_x ? 0x012u : 0x013u;
            if (x == bw - 1) e |= 0x4000u;
            if (y == bh - 1) e |= 0x8000u;
            map[(y0 + y) * 32 + x0 + x] = (uint16_t)(e | 0x2400u);
        }
    for (i = 0; i < n; i++) {
        unsigned attr = 0x2000u | (i == g.sel ? 2u : 1u) << 10;
        for (x = 0; g.text[i][x] != 0; x++)
            put_char(map, x0 + 3 + x, y0 + 1 + 2 * i, 0x200u + list_tile(g.text[i][x]), attr);
        place(&g.rect[i], x0 * 8, (y0 + 1 + 2 * i) * 8, bw * 8, 16);
    }
    quill_hide(p);
}

/* the difficulty and competition pages: the edition's own rows, the selection's in the red colours */
static void draw_pick(PsnesPpu *p, int page)
{
    uint16_t *map = bg1_map(p);
    int row0 = page == T_DIFF ? 7 : 12, qx = page == T_DIFF ? 144 : 112, col = qx / 8, l = col, r = col, k, x, y;
    while (l > 0 && (map[row0 * 32 + l] & 0x3FFu) != 0x012u) l--;
    while (r < 31 && (map[row0 * 32 + r] & 0x3FFu) != 0x012u) r++;
    for (k = 0; k < 5; k++)
        for (y = row0 + 2 * k; y < row0 + 2 * k + 2; y++)
            for (x = l + 1; x < r; x++) {
                unsigned e = map[y * 32 + x], pal = (e >> 10) & 7u;
                if (pal == 1u || pal == 2u) map[y * 32 + x] = (uint16_t)((e & ~0x1C00u) | (k == g.sel ? 2u : 1u) << 10);
            }
    for (k = 0; k < g.rows; k++) place(&g.rect[k], (l + 1) * 8, (row0 + 2 * k) * 8, (r - l - 1) * 8, 16);
    quill_hide(p);
}

/* the tribe page: the core's tribes in the edition's two columns (the first `count` items, then the rest) */
static void draw_tribe(PsnesPpu *p)
{
    uint16_t *map = bg1_map(p);
    unsigned pri = map[12 * 32 + 4] & 0x2000u;
    int c, r, x, count = g.count > 0 ? g.count : 1;
    for (c = 0; c < 2; c++)
        for (r = 0; r < 7; r++) {
            int k = c * count + r, live = r < count && k < g.rows, end = 0;
            unsigned attr = pri | (live && k == g.sel ? 2u : 1u) << 10;
            for (x = 0; x < 10; x++) {
                int ch = live && !end ? g.text[k][x] : 0;
                if (ch == 0) end = 1;
                put_char(map, 4 + 14 * c + x, 12 + 2 * r, list_tile(ch), attr);
            }
            if (live) place(&g.rect[k], (3 + 14 * c) * 8, (12 + 2 * r) * 8, 12 * 8, 16);
        }
    quill_hide(p);
}

/* the name page's heading (from its first cell, as the edition's leader name): the tribe's name (the custom one), the
 * Custom item's text while that is asked */
static void heading(char *out)
{
    const char *s = "";
    size_t n;
    if (g_flow.setup.step == PAMIGA_SETUP_TRIBE_NAME) s = g.tribe_text[0];
    else if (g_flow.custom) s = (const char *)g_flow.setup.tribe_name;
    else {
        int t = g_flow.setup.tribe, item = t <= 8 ? t : t - 8 + g.tribe_count;
        if (item >= 1 && item < ROWS) s = g.tribe_text[item];
    }
    n = strlen(s);
    if (n > 10u) n = 10u;
    memcpy(out, s, n);
    while (n > 0u && (out[n - 1u] == '.' || out[n - 1u] == ' ')) n--;
    out[n] = 0;
}

/* the edit text, the heading and the caret written into the template's copy p (psnes_name_text) */
static void draw_name(PsnesPpu *p, int caret_on)
{
    char head[12], edit[300];
    int caret = g_flow.setup.caret;
    size_t was;
    heading(head);
    /* the core's proposed leader (Shaka) as the edition's (record 42); the caret at its end stays at the end */
    (void)snprintf(edit, sizeof edit, "%s", (const char *)g_flow.setup.edit_text);
    was = strlen(edit);
    if (psnes_names_swap(edit, sizeof edit) != was && caret >= (int)was) caret = (int)strlen(edit);
    psnes_name_text(p, g.rom, g.size, edit, caret, head, caret_on);
    g.rows = 0;
}

/* the page of the core's current setup step, -1: none */
static int setup_page(void)
{
    if (g_flow.text_active && g_flow.text_ready) return T_NAME;
    if (!g_flow.menu_ready || g_flow.menu_kind != PAMIGA_MENU_SETUP) return -1;
    switch (g_flow.setup.step) {
    case PAMIGA_SETUP_DIFFICULTY: return T_DIFF;
    case PAMIGA_SETUP_COMPETITION: return T_COMP;
    case PAMIGA_SETUP_TRIBE: return T_TRIBE;
    default: return -1;
    }
}

/* the core's selection as a row of the page */
static int core_row(int page)
{
    return page == T_MENU ? g_flow.menu_selection : g_flow.setup.selection;
}

/* the page drawn again when its rows, the selection, the core's state or the caret changed */
static void compose(int page, uint64_t now, int force)
{
    int caret = 0, row;
    uint16_t dialog = page == T_NAME ? g_flow.edit_window : g_flow.menu_dialog;
    if (page != g.page || dialog != g.page_dialog) {
        g.page = page;
        g.page_dialog = dialog;
        g.seen = core_row(page);
        g.sel = g.seen > 0 ? g.seen : 0;
        force = 1;
    }
    row = core_row(page);
    if (row != g.seen) {
        g.seen = row;
        if (row >= 0) g.sel = row;
    }
    if (page == T_NAME) {
        if (g_flow.generation != g.drawn_gen) g.caret_origin = now;
        caret = g_flow.setup.caret_visible && now >= g.caret_origin && (now - g.caret_origin) / CARET_US % 2u == 0u;
    }
    if (!force && page == g.drawn_page && g.sel == g.drawn_sel && g_flow.generation == g.drawn_gen &&
        caret == g.drawn_caret)
        return;
    *g.work = g.tpl[page];
    if (page != T_NAME) {
        read_rows(page);
        if (g.sel >= g.rows) g.sel = g.rows > 0 ? g.rows - 1 : 0;
    }
    if (page == T_MENU) draw_menu(g.work);
    else if (page == T_TRIBE) draw_tribe(g.work);
    else if (page == T_NAME) draw_name(g.work, caret);
    else draw_pick(g.work, page);
    show_ppu(g.work);
    g.drawn_page = page;
    g.drawn_sel = g.sel;
    g.drawn_gen = g_flow.generation;
    g.drawn_caret = caret;
}

/* the briefing (psnes_brief.h): the tribe page with the core's level's portrait and its text, drawn again when its
 * page changes */
static void compose_brief(int force)
{
    if (g.page != PAGE_BRIEF || g.page_dialog != g_flow.brief_window) {
        g.page = PAGE_BRIEF;
        g.page_dialog = g_flow.brief_window;
        force = 1;
    }
    if (!force && g.drawn_page == PAGE_BRIEF && g.brief_drawn == psnes_brief_generation()) return;
    *g.work = g.tpl[T_TRIBE];
    (void)psnes_brief_page(g.work, &g.tpl[T_DIFF], psnes_brief_model()->level);
    g.rows = 0;
    show_ppu(g.work);
    psnes_brief_text(g.frame.px, g.rom, g.work, psnes_brief_model());
    g.brief_drawn = psnes_brief_generation();
    g.drawn_page = PAGE_BRIEF;
}

/* a slot page off the play frame (psnes_slots.h): the title menu's backdrop without its box and quill, the slots'
 * box over it, drawn again when the page changes */
static void compose_slots(int force)
{
    static PsnesDialogModel d;
    PsnesSlots *s = psnes_slots_page();
    uint16_t *map;
    int i;
    if (g.page != PAGE_SLOTS) {
        g.page = PAGE_SLOTS;
        g.page_dialog = 0u;
        force = 1;
    }
    psnes_slots_place(s, PI_FRAME_SNES, PSNES_PPU_W, PSNES_PPU_LINES);
    if (!force && g.drawn_page == PAGE_SLOTS && g.slots_drawn == s->generation) return;
    *g.work = g.tpl[T_MENU];
    map = bg1_map(g.work);
    for (i = 1; i < 1024; i++) map[i] = map[0];
    g.work->oam[1] = 0xE0u;             /* the quill below the picture */
    g.rows = 0;
    show_ppu(g.work);
    psnes_slots_dialog(s, &d);
    psnes_dialog_draw(&g.frame, g.rom, &d, NULL);
    g.slots_drawn = s->generation;
    g.drawn_page = PAGE_SLOTS;
}

int psnes_slots_page_ok(int save)
{
    if (g.rom == NULL) return 0;
    if (save && g_flow.scene == PAMIGA_CORE_PLAY && g.art != NULL && pwin_frame() != NULL) return 1;
    return (g.tpl_ok & 1u << T_MENU) != 0u;
}

/* ---- the profile ------------------------------------------------------------------------------------------------ */
static int available(const char **reason)
{
    if (reason != NULL) *reason = k_message;
    return g.rom != NULL;
}

static void reset(void)
{
    pamiga_flow_reset(&g_flow);
    psnes_status_clear();
    psnes_city_reset();
    psnes_production_reset();
    psnes_name_reset();
    psnes_cityview_reset();
    psnes_scene_reset();
    psnes_dialog_reset();
    psnes_report_reset();
    psnes_info_reset();
    psnes_pedia_reset();
    psnes_quiz_reset();
    psnes_brief_reset();
    psnes_slots_reset();
    psnes_leader_reset();
    psnes_ending_reset();
    g.scene_gen = 0;
    g.scene_ok = 0;
    g.leader_gen = 0;
    g.leader_ok = 0;
    g.ending_gen = 0;
    g.ending_ok = g.ending_press = 0;
    g.prep_user = PREP_USER_NONE;
    psnes_input_reset();
    if (g.rom == NULL) return;
    if (g.prep_state != PREP_READY) {
        psnes_machine_reset(g.prep, g.rom, g.size);
        g.prep_state = PREP_RUN;
        g.prep_next = 0;
        g.tpl_ok = 0;
    }
    g.intro_on = g.intro_over = g.skip_intro = 0;
    g.birth_on = g.birth_over = g.birth_wait = g.skip_birth = 0;
    g.view = PSNES_VIEW_CORE;
    g.full = 1;
    g.shown = 0;
    g.cursor_hidden = -1;
    g.pointer_frame = -1;
    memset(&g.core_damage, 0, sizeof g.core_damage);
    memset(&g.blink, 0, sizeof g.blink);
    memset(&g.move, 0, sizeof g.move);
    psnes_play_reset();
    g.page = g.drawn_page = -1;
    g.page_dialog = 0;
    g.rows = 0;
    black();
}

static void on_event(const ObsEvent *e)
{
    pamiga_flow_event(&g_flow, e);
    psnes_status_event(e);
    psnes_city_event(e);
    psnes_production_event(e);
    psnes_name_event(e);
    psnes_report_event(e);
    psnes_info_event(e);
    psnes_pedia_event(e);
    psnes_quiz_event(e);
    psnes_dialog_event(e);
}

static void on_probe(const ObsProbe *p)
{
    pamiga_flow_probe(&g_flow, p);
    psnes_status_probe(p);
    psnes_city_probe(p);
    psnes_production_probe(p);
    psnes_name_probe(p);
    psnes_cityview_probe(p);
    psnes_scene_probe(p);
    psnes_dialog_probe(p);
    psnes_report_probe(p);
    psnes_info_probe(p);
    psnes_pedia_probe(p);
    psnes_quiz_probe(p);
    psnes_slots_probe(p);
    psnes_leader_probe(p);
    psnes_ending_probe(p);
    psnes_names_probe(p);
#if CIV_OBSERVER
    if (p->id == OBS_P_BlinkActiveUnitUntilInput) {
        if (p->phase == OBS_ENTER) {
            g.blink.civ = w16q_arg16(p, 0);
            g.blink.unit = w16q_arg16(p, 1);
            g.blink.on = 1;
            g.blink.t0 = present_animation_time(p->t_us);
        } else if (p->phase == OBS_EXIT) {
            OBS_AT_EXIT(OBS_P_BlinkActiveUnitUntilInput);
            g.blink.on = 0;
        }
    }
    if (p->id == OBS_P_AnimateUnitMove) {
        if (p->phase == OBS_ENTER) {
            int civ = w16q_arg16(p, 0), unit = w16q_arg16(p, 1), dir = w16q_arg16(p, 2), okx = 1, oky = 1;
            memset(&g.move, 0, sizeof g.move);
            g.move.frame = -1;
            if (civ >= 0 && civ < 8 && unit >= 0 && unit < 128 && dir >= 0 && dir <= 8 &&
                w16q_read((vptr_t)(PA_g_units + 1536u * (unsigned)civ + 12u * (unsigned)unit), g.move.record, 12) ==
                    12) {
                int dx = (int16_t)w16q_rd16((vptr_t)(PA_g_dirDX + 2u * (unsigned)dir), &okx);
                int dy = (int16_t)w16q_rd16((vptr_t)(PA_g_dirDY + 2u * (unsigned)dir), &oky);
                if (okx && oky && g.move.record[1] < 80u && g.move.record[2] < 50u && g.move.record[3] < 28u &&
                    dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) {
                    g.move.active = 1;
                    g.move.civ = civ;
                    g.move.unit = unit;
                    g.move.dx = dx;
                    g.move.dy = dy;
                }
            }
        } else if (p->phase == OBS_EXIT) {
            OBS_AT_EXIT(OBS_P_AnimateUnitMove);
            g.move.active = 0;
        }
    }
    /* each step of the move: the offscreen port copied to the map window (11C0:2F65) */
    if (g.move.active && p->id == OBS_P_CopyPortToWindow && p->phase == OBS_EXIT && p->ra == 0x11C02F65u &&
        w16q_arg32(p, 0) == PA_g_offscreenPort && w16q_arg32(p, 2) == PA_g_mapWindowPort) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        if (g.move.frame < 8) g.move.frame++;
    }
#endif
}

static void on_core(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb, PresentRect r)
{
    (void)screen;
    (void)w;
    (void)h;
    (void)rgb;
    present_rect_union(&g.core_damage, &r);
}

/* the current scene's machine: started on a copy of the Birth's start once the preparation is ready (rushed
 * while it runs), 1 while it runs; 0 shows the core's scene */
static int scene_start(uint64_t now)
{
    if (g.scene_gen == psnes_scene_generation() && g.prep_user == PREP_USER_SCENE) return g.scene_ok;
    if (g.prep_state == PREP_RUN) prep(PREP_RUSH);
    if (g.prep_state == PREP_RUN) return 0;
    g.scene_gen = psnes_scene_generation();
    g.scene_ok = 0;
    if (g.prep_state != PREP_READY) return 0;
    memcpy(g.prep, g.entry, sizeof *g.prep);
    g.prep->cp.bus = g.prep;
    g.prep_user = PREP_USER_SCENE;
    if (!psnes_scene_setup(g.prep, psnes_scene_model())) return 0;
    g.prep->stop_pc = PSNES_SCENE_EXIT;
    g.prep->pad = 0;
    run_start(&g.scene_run, g.prep, now);
    g.scene_ok = 1;
    g.scene_pressed = 0;
    g.scene_release = 0;
    return 1;
}

/* the scene's frames due by now: A pressed once the core's founding has gone on to its city view while the
 * cartridge still shows the wagons (mode 4); the founding's first exit passed on to its second picture; any other
 * exit keeps the last frame (C1:39BD) */
static void scene_run(uint64_t now, int draw)
{
    PsnesMachine *m = g.prep;
    if (psnes_scene_second() && !g.scene_pressed && psnes_scene_mode(m) == 4) {
        m->pad = PSNES_PAD_A;
        g.scene_pressed = 1;
        g.scene_release = m->frame + 4u;
    }
    if (g.scene_release != 0u && m->frame >= g.scene_release) {
        m->pad = 0;
        g.scene_release = 0;
    }
    run(&g.scene_run, now, draw);
    if (m->stopped_at && psnes_scene_mode(m) == 4) {
        m->stop_pc = 0;
        (void)psnes_machine_frame(m, NULL);
        m->stop_pc = PSNES_SCENE_EXIT;
    }
}

/* the current audience's machine: started on a copy of the Birth's start once the preparation is ready (rushed
 * while it runs), 1 while it runs; 0 shows the core's screen */
static int leader_start(uint64_t now)
{
    const PsnesLeaderModel *lm = psnes_leader_model();
    if (g.leader_gen == psnes_leader_generation() && g.prep_user == PREP_USER_LEADER) return g.leader_ok;
    if (g.prep_state == PREP_RUN) prep(PREP_RUSH);
    if (g.prep_state == PREP_RUN) return 0;
    g.leader_gen = psnes_leader_generation();
    g.leader_ok = 0;
    if (g.prep_state != PREP_READY) return 0;
    memcpy(g.prep, g.entry, sizeof *g.prep);
    g.prep->cp.bus = g.prep;
    g.prep_user = PREP_USER_LEADER;
    if (!psnes_leader_setup(g.prep, lm->leader)) return 0;
    g.prep->stop_pc = PSNES_LEADER_READY;
    g.prep->pad = 0;
    run_start(&g.leader_run, g.prep, now);
    g.leader_ok = 1;
    g.leader_stage = LEADER_SETUP;
    return 1;
}

/* the audience's frames due by now: the screen set up (D0:BFAB), then the wait loop for good, the face turned
 * (from the loop, back to it) while it differs from the core's mood; the box written whenever the speech, its page
 * or the selection changes */
static void leader_run(uint64_t now, int draw)
{
    PsnesMachine *m = g.prep;
    const PsnesLeaderModel *lm = psnes_leader_model();
    int sel = psnes_leader_sel(), page = psnes_leader_page();
    if (m->stopped_at) {
        if (g.leader_stage == LEADER_SETUP) {
            psnes_leader_wait(m);
            g.leader_stage = LEADER_WAITING;
            g.leader_speech = ~0u;
        } else if (g.leader_stage == LEADER_TURN && psnes_leader_turn(m)) {
            g.leader_stage = LEADER_TURNING;
        } else {
            m->stop_pc = 0;             /* back at the loop: turned */
            m->stopped_at = 0;
            g.leader_stage = LEADER_WAITING;
        }
    }
    if (g.leader_stage == LEADER_WAITING && (psnes_leader_mood() == 2) != psnes_leader_hostile(m)) {
        m->stop_pc = PSNES_LEADER_WAIT;
        g.leader_stage = LEADER_TURN;
    }
    if (g.leader_stage != LEADER_SETUP &&
        (g.leader_speech != psnes_leader_speech() || g.leader_page != page || g.leader_sel != sel)) {
        PsnesLeaderPage pg;
        if (lm->speech) {
            (void)psnes_leader_pages(&lm->text, page, sel, &pg);
            psnes_leader_write(m, g.rom, &pg, sel);
        } else {
            psnes_leader_write(m, g.rom, NULL, -1);
        }
        g.leader_speech = psnes_leader_speech();
        g.leader_page = page;
        g.leader_sel = sel;
    }
    run(&g.leader_run, now, draw);
}

/* the current ending's machine: started on a copy of the Birth's start once the preparation is ready, 1 while it
 * runs; 0 leaves the core's */
static int ending_start(uint64_t now)
{
    const PsnesEndingIn *in = psnes_ending_model();
    if (g.ending_gen == psnes_ending_generation() && g.prep_user == PREP_USER_ENDING) return g.ending_ok;
    if (g.prep_state == PREP_RUN) prep(PREP_RUSH);
    if (g.prep_state == PREP_RUN) return 0;
    g.ending_gen = psnes_ending_generation();
    g.ending_ok = 0;
    if (g.prep_state != PREP_READY) return 0;
    memcpy(g.prep, g.entry, sizeof *g.prep);
    g.prep->cp.bus = g.prep;
    g.prep_user = PREP_USER_ENDING;
    if (!psnes_ending_setup(g.prep, in)) return 0;
    g.prep->stop_pc = psnes_ending_fill_at(in->kind) != 0u ? psnes_ending_fill_at(in->kind) : psnes_ending_done(in->kind);
    g.prep->pad = 0;
    run_start(&g.ending_run, g.prep, now);
    g.ending_ok = 1;
    g.ending_press = 0;
    g.ending_release = 0;
    return 1;
}

/* the ending's view: while the core's ending runs (the colony and the throne room keep their last frame for its
 * wait), and the archaeologists and the end of the rule until the cartridge's scene is over */
static int ending_view(uint64_t now)
{
    if (psnes_ending_ready() && ending_start(now))
        return !g.prep->stopped_at || psnes_ending_holds(psnes_ending_model()->kind);
    return g.ending_ok && g.prep_user == PREP_USER_ENDING && !g.prep->stopped_at;
}

/* the ending's frames due by now: a press is the cartridge's A for four frames */
static void ending_run(uint64_t now, int draw)
{
    PsnesMachine *m = g.prep;
    if (g.ending_press && g.ending_release == 0u && !m->stopped_at) {
        m->pad = PSNES_PAD_A;
        g.ending_release = m->frame + 4u;
    }
    g.ending_press = 0;
    if (g.ending_release != 0u && m->frame >= g.ending_release) {
        m->pad = 0;
        g.ending_release = 0;
    }
    run(&g.ending_run, now, draw);
    if (m->stopped_at && m->stop_pc != psnes_ending_done(psnes_ending_model()->kind)) {
        /* the palace's battery RAM loaded: the core's entries in its table, then on to the end */
        psnes_ending_fill(m, psnes_ending_model());
        m->stop_pc = psnes_ending_done(psnes_ending_model()->kind);
        m->stopped_at = 0;
        run(&g.ending_run, now, draw);
    }
    if (m->stopped_at) psnes_ending_over();
}

static void advance(uint64_t now)
{
    int next = PSNES_VIEW_CORE, shown = present_profile_visible() == PRESENT_PROFILE_SNES, page = -1;
    if (g.rom == NULL) return;
    now = present_animation_time(now);
    g.now = now;
    if (g_flow.scene != PAMIGA_CORE_BRIEFING) g.birth_new = 1;
    prep(g.birth_wait ? PREP_RUSH : PREP_SLICE);
    if (ending_view(now)) {
        next = PSNES_VIEW_ENDING;       /* its endings (record 37): before every other use of the machine */
    } else if (g_flow.scene == PAMIGA_CORE_INTRO || g_flow.scene == PAMIGA_CORE_TITLE) {
        int menu_ok = (g.tpl_ok & (1u << T_MENU | 1u << T_DIFF)) == (1u << T_MENU | 1u << T_DIFF);
        if (g_flow.scene == PAMIGA_CORE_INTRO && (!g.intro_on || g.intro_seen != g_flow.intro_start_us)) {
            psnes_machine_reset(g.intro, g.rom, g.size);
            run_start(&g.intro_run, g.intro, now);
            g.intro_on = 1;
            g.intro_over = g.skip_intro = 0;
            g.intro_seen = g_flow.intro_start_us;
        }
        if (!g.intro_on || g.skip_intro || g_flow.intro_skipped) g.intro_over = 1;
        if (!g.intro_over) {
            run(&g.intro_run, now, shown && g.view == PSNES_VIEW_INTRO);
            next = PSNES_VIEW_INTRO;
        } else if (g_flow.menu_active && g_flow.menu_kind == PAMIGA_MENU_OTHER) {
            next = PSNES_VIEW_CORE;
        } else if (g_flow.menu_ready && g_flow.menu_kind == PAMIGA_MENU_TITLE && menu_ok) {
            next = PSNES_VIEW_MENU;
            page = T_MENU;
        } else if ((g.view == PSNES_VIEW_INTRO || g.view == PSNES_VIEW_MENU || g.view == PSNES_VIEW_INFO) &&
                   g.prep_state != PREP_FAILED) {
            next = g.view;              /* held until the menu (the Hall of Fame's page too) */
        }
    } else if (g_flow.scene == PAMIGA_CORE_BIRTH || g_flow.scene == PAMIGA_CORE_SETUP) {
        /* the edition asks its setup before its Birth (the user's direction of 2026-11-02, record 43): the core's
         * Birth is black, passed over once its world is made (psnes_input_release); the edition's follows the setup */
        page = setup_page();
        if (page >= 0 && (g.tpl_ok & 1u << page))
            next = PSNES_VIEW_SETUP;
        else if (g_flow.scene == PAMIGA_CORE_BIRTH && g.prep_state != PREP_FAILED)
            next = PSNES_VIEW_BIRTH;    /* black */
        else if (g.view == PSNES_VIEW_SETUP && g_flow.scene == PAMIGA_CORE_SETUP)
            next = PSNES_VIEW_SETUP;    /* held between the pages: the last page stays */
        if (next != PSNES_VIEW_SETUP || !(g.tpl_ok & 1u << (page >= 0 ? page : 0))) page = -1;
        if (g_flow.menu_active && g_flow.menu_kind == PAMIGA_MENU_OTHER) next = PSNES_VIEW_CORE;
    } else if (g_flow.scene == PAMIGA_CORE_BRIEFING) {
        /* the edition's Birth after the setup, with the chosen tribe and leader, at its own pace from the briefing's
         * start (record 43); then the core's briefing (dialog 151) on the edition's tribe page (psnes_brief.h) */
        if (g.birth_new) {
            g.birth_new = 0;
            g.birth_on = g.birth_wait = 1;
            g.birth_over = g.skip_birth = 0;
        }
        if (g.birth_on && g.birth_wait && !g.birth_over) {
            prep(PREP_RUSH);
            if (g.prep_state == PREP_READY) {
                memcpy(g.prep, g.entry, sizeof *g.prep);
                g.prep->cp.bus = g.prep;
                g.prep_user = PREP_USER_NONE;
                (void)psnes_ending_birth(g.prep);   /* not known: the cartridge's own (Rome, Caesar) */
                g.prep->stop_pc = WORLD_ENTRY;
                run_start(&g.birth_run, g.prep, now);
                g.birth_wait = 0;
            } else if (g.prep_state == PREP_FAILED) {
                g.birth_over = 1;
            }
        }
        if (g.skip_birth) g.birth_over = 1;
        if (g.birth_on && !g.birth_over && !g.birth_wait) {
            run(&g.birth_run, now, shown && g.view == PSNES_VIEW_BIRTH);
            if (g.prep->stopped_at) g.birth_over = 1;
        }
        if (g.birth_on && !g.birth_over) {
            next = PSNES_VIEW_BIRTH;
        } else if ((g.tpl_ok & (1u << T_TRIBE | 1u << T_DIFF)) == (1u << T_TRIBE | 1u << T_DIFF) &&
                   psnes_brief_read(g_flow.brief_window)) {
            next = PSNES_VIEW_SETUP;
            page = PAGE_BRIEF;
        }
    } else if (g_flow.scene == PAMIGA_CORE_BRANCH) {
        /* the title's Hall of Fame (record 37), the title menu held while the core prepares it; a chosen game
         * loading: its load page stays until the game shows (or a window of the core's in front) */
        if (g.report_art.ok && psnes_info_ready() && psnes_info_drawable(psnes_info_model(), &g.info_art))
            next = PSNES_VIEW_INFO;
        else if (g.view == PSNES_VIEW_MENU && (g.page == PAGE_SLOTS || psnes_info_active())) next = PSNES_VIEW_MENU;
    } else if (g_flow.scene == PAMIGA_CORE_PLAY && g.art != NULL && pwin_frame() != NULL) {
        next = PSNES_VIEW_PLAY;         /* the map in the edition's squares (task -04); the rest the core's */
        if (psnes_scene_ready() && scene_start(now)) next = PSNES_VIEW_SCENE;       /* its city scenes */
        else if (psnes_leader_ready() && leader_start(now)) next = PSNES_VIEW_LEADER; /* its diplomacy screen */
        else if (psnes_cityview_ready()) next = PSNES_VIEW_CITYVIEW;                /* its city picture */
        else if (g.pedia_art.ok && g.report_art.ok && psnes_quiz_ready()) next = PSNES_VIEW_QUIZ;     /* the quiz */
        else if (g.pedia_art.ok && g.report_art.ok && psnes_pedia_ready()) next = PSNES_VIEW_PEDIA;   /* its pedia */
        else if (g.report_art.ok && psnes_report_ready()) next = PSNES_VIEW_REPORT;  /* its advisor pages */
        else if (g.report_art.ok && psnes_info_ready() && psnes_info_drawable(psnes_info_model(), &g.info_art))
            next = PSNES_VIEW_INFO;     /* its World pages */
        else if ((g.tpl_ok & 1u << T_NAME) && psnes_name_ready()) next = PSNES_VIEW_NAME;  /* its name page */
        else if (g.city_art.ok && psnes_production_ready()) next = PSNES_VIEW_BUILD;  /* its build list */
        else if (g.city_art.ok && psnes_city_ready()) next = PSNES_VIEW_CITY;     /* its city page */
    }
#if CIV_OBSERVER
    if (next == PSNES_VIEW_MENU || next == PSNES_VIEW_SETUP) {
        /* a window the pages do not show (a message, a dialog of the core's) is shown as the core draws it */
        uint16_t active = w16q_active(), edit_parent = 0;
        W16qWnd edit;
        if (g_flow.edit_window != 0u && w16q_wnd(g_flow.edit_window, &edit)) edit_parent = edit.parent;
        if (active != 0u && active != g_flow.movie_window && active != g_flow.menu_dialog && active != edit_parent &&
            active != g_flow.brief_window && !(g.page == PAGE_SLOTS && active == g.slots_active) &&
            !(g_flow.scene == PAMIGA_CORE_BRANCH && psnes_info_active()))
            next = PSNES_VIEW_CORE;
    }
#endif
    if (psnes_slots_live() && next != PSNES_VIEW_ENDING) {
        /* the core waits in its chooser: the save page over the play map, else on the title's backdrop */
        if (psnes_slots_page()->save && g_flow.scene == PAMIGA_CORE_PLAY && g.art != NULL && pwin_frame() != NULL) {
            next = PSNES_VIEW_PLAY;
            page = -1;
        } else if (g.tpl_ok & 1u << T_MENU) {
            next = PSNES_VIEW_MENU;
            page = PAGE_SLOTS;
#if CIV_OBSERVER
            g.slots_active = w16q_active();
#endif
        }
    }
    psnes_slots_on_play(psnes_slots_live() && next == PSNES_VIEW_PLAY);
    if (next != g.view || (shown && !g.shown)) {
        if (next == PSNES_VIEW_INTRO) show_ppu(&g.intro->ppu);
        else if (next == PSNES_VIEW_SCENE) {
            if (g.prep->frame == g.scene_run.base) black();     /* not yet run: the copy's screen is the setup's */
            else show_ppu(&g.prep->ppu);
        } else if (next == PSNES_VIEW_LEADER) {
            if (g.prep->frame == g.leader_run.base) black();
            else show_ppu(&g.prep->ppu);
        } else if (next == PSNES_VIEW_ENDING) {
            if (g.prep->frame == g.ending_run.base) black();
            else show_ppu(&g.prep->ppu);
        }
        else if (next == PSNES_VIEW_BIRTH) {
            if (g.birth_wait || g_flow.scene != PAMIGA_CORE_BRIEFING) black();   /* the core's Birth: black */
            else show_ppu(&g.prep->ppu);
        }
        g.full = 1;
    }
    if (next == PSNES_VIEW_MENU && page == PAGE_SLOTS)
        compose_slots(next != g.view || (shown && !g.shown));
    else if ((next == PSNES_VIEW_MENU || next == PSNES_VIEW_SETUP) && page == PAGE_BRIEF)
        compose_brief(next != g.view || (shown && !g.shown));
    else if ((next == PSNES_VIEW_MENU || next == PSNES_VIEW_SETUP) && page >= 0)
        compose(page, now, next != g.view || (shown && !g.shown));
    if (next == PSNES_VIEW_CITY &&
        (next != g.view || (shown && !g.shown) || g.city_drawn != psnes_city_generation())) {
        psnes_city_draw(g.frame.px, psnes_city_model(), &g.city_art, g.art);
        g.city_drawn = psnes_city_generation();
        g.full = 1;
    }
    if (next == PSNES_VIEW_REPORT &&
        (next != g.view || (shown && !g.shown) || g.report_drawn != psnes_report_generation())) {
        psnes_report_draw(g.frame.px, psnes_report_model(), &g.report_art, g.art);
        g.report_drawn = psnes_report_generation();
        g.full = 1;
    }
    if (next == PSNES_VIEW_INFO &&
        (next != g.view || (shown && !g.shown) || g.info_drawn != psnes_info_generation())) {
        psnes_info_world(g.art, g.blink.on ? g.blink.civ : -1, g.blink.unit);
        psnes_info_draw(g.frame.px, psnes_info_model(), &g.info_art, &g.report_art, &g.city_art);
        g.info_drawn = psnes_info_generation();
        g.full = 1;
    }
    if (next == PSNES_VIEW_PEDIA &&
        (next != g.view || (shown && !g.shown) || g.pedia_drawn != psnes_pedia_generation())) {
        psnes_pedia_draw(g.frame.px, psnes_pedia_model(), &g.pedia_art, &g.report_art, &g.city_art, g.art);
        g.pedia_drawn = psnes_pedia_generation();
        g.full = 1;
    }
    if (next == PSNES_VIEW_QUIZ &&
        (next != g.view || (shown && !g.shown) || g.quiz_drawn != psnes_quiz_generation())) {
        psnes_quiz_draw(g.frame.px, psnes_quiz_model(), &g.pedia_art, &g.report_art);
        g.quiz_drawn = psnes_quiz_generation();
        g.full = 1;
    }
    if (next == PSNES_VIEW_BUILD &&
        (next != g.view || (shown && !g.shown) || g.build_drawn != psnes_production_generation())) {
        psnes_build_draw(g.frame.px, psnes_production_list(), &g.city_art, g.art);
        g.build_drawn = psnes_production_generation();
        g.full = 1;
    }
    if (next == PSNES_VIEW_NAME) {
        int caret;
        if (next != g.view || g.name_drawn != psnes_name_generation()) g.name_origin = now;
        caret = now >= g.name_origin && (now - g.name_origin) / CARET_US % 2u == 0u;
        if (next != g.view || (shown && !g.shown) || g.name_drawn != psnes_name_generation() ||
            caret != g.name_caret) {
            *g.work = g.tpl[T_NAME];
            psnes_name_compose(g.work, g.rom, g.size, psnes_name_model(), caret);
            show_ppu(g.work);
            g.name_drawn = psnes_name_generation();
            g.name_caret = caret;
        }
    }
    if (next == PSNES_VIEW_SCENE) scene_run(now, shown && g.view == PSNES_VIEW_SCENE);
    if (next == PSNES_VIEW_LEADER) leader_run(now, shown && g.view == PSNES_VIEW_LEADER);
    if (next == PSNES_VIEW_ENDING) ending_run(now, shown && g.view == PSNES_VIEW_ENDING);
    if (next == PSNES_VIEW_CITYVIEW) {
        int bright, stage;
        if (next != g.view || g.cv_drawn != psnes_cityview_generation()) {
            g.cv_origin = now;
            g.cv_bright = g.cv_stage = -1;
            (void)psnes_cv_compose(g.work, g.rom, g.size, psnes_cityview_model(), 0);
            g.cv_drawn = psnes_cityview_generation();
        }
        psnes_cv_phase(now >= g.cv_origin ? now - g.cv_origin : 0u, &bright, &stage);
        if (bright != g.cv_bright || stage != g.cv_stage || (shown && !g.shown)) {
            /* the picture fades in, then the box grows from its centre (C1:408C, C1:3D13) */
            g.work->inidisp = (uint8_t)bright;
            if (stage != g.cv_stage) psnes_cv_box(g.work, g.rom, g.size, stage, psnes_cityview_model()->year);
            show_ppu(g.work);
            g.cv_bright = bright;
            g.cv_stage = stage;
        }
    }
    if (next == PSNES_VIEW_PLAY) {
        const PresentFrame *core = pwin_frame();
        if (g.view != PSNES_VIEW_PLAY) {
            psnes_play_reset();
            g.core_damage.l = g.core_damage.t = 0;
            g.core_damage.r = core->w;
            g.core_damage.b = core->h;
        }
        (void)psnes_play_update(g.art, g.rom, core, &g.core_damage, now, &g.blink, &g.move);
        memset(&g.core_damage, 0, sizeof g.core_damage);
    } else if (g.view == PSNES_VIEW_PLAY) {
        psnes_play_reset();             /* its mirror no longer shown (wl.c) */
    }
    g.view = next;
    g.shown = shown;
}

static int shows_core(void)
{
    return 0;
}

static const PresentFrame *peek(void)
{
    if (g.view == PSNES_VIEW_PLAY && psnes_play_frame() != NULL) return psnes_play_frame();
    return g.view == PSNES_VIEW_CORE || g.view == PSNES_VIEW_PLAY ? pwin_frame() : &g.frame;
}

static const PresentFrame *frame(PresentRect *damage)
{
    PresentFrame *play = psnes_play_frame();
    const PresentFrame *f;
    if (g.view == PSNES_VIEW_PLAY && play != NULL) {
        f = play;
        *damage = play->damage;
        memset(&play->damage, 0, sizeof play->damage);
    } else if (g.view == PSNES_VIEW_CORE || g.view == PSNES_VIEW_PLAY) {
        f = pwin_frame();
        *damage = g.core_damage;
        memset(&g.core_damage, 0, sizeof g.core_damage);
    } else {
        f = &g.frame;
        *damage = g.frame.damage;
        memset(&g.frame.damage, 0, sizeof g.frame.damage);
    }
    if (g.full) {
        damage->l = damage->t = 0;
        damage->r = f->w;
        damage->b = f->h;
        g.full = 0;
    }
    return f;
}

/* hidden in the intro, the Birth and the endings; the edition's torch (psnes_pointer.h) otherwise, at its own pace, the
 * only pointer of the SNES graphics (the user's direction of 2026-11-02, record 39); the game's cursor without it */
static int cursor(PresentCursor *out, int *changed)
{
    int hidden = g.view == PSNES_VIEW_INTRO || g.view == PSNES_VIEW_BIRTH || g.view == PSNES_VIEW_ENDING;
    int frame = hidden || !g.pointer.ok ? -1 : psnes_pointer_frame(g.now);
    *changed = hidden != g.cursor_hidden || frame != g.pointer_frame;
    g.cursor_hidden = hidden;
    g.pointer_frame = frame;
    memset(out, 0, sizeof *out);
    if (hidden) return 1;
    if (frame < 0) return 0;
    out->argb = g.pointer.argb[frame];
    out->w = out->h = PSNES_POINTER_SIZE;
    return 1;
}

static int indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb[768])
{
    (void)px;
    (void)w;
    (void)h;
    (void)rgb;
    return 0;
}

static uint8_t input_frame(void)
{
    return g.view == PSNES_VIEW_CORE || g.view == PSNES_VIEW_PLAY ? PI_FRAME_WINDOWS : PI_FRAME_SNES;
}

const PresentProfile psnes_profile = {
    "snes", available, reset, on_event, on_probe, on_core, advance, shows_core, frame, peek,
    cursor, indexed, input_frame, NULL, NULL
};

int psnes_view(void)
{
    return g.view;
}

int psnes_startup_frame(void)
{
    return g.view != PSNES_VIEW_CORE && g.view != PSNES_VIEW_PLAY;
}

/* ---- the input (the guarded sync; pamiga_input.c's rules) ---------------------------------------------------- */
#if CIV_OBSERVER
static uint8_t g_keys[256];             /* consumed until their key-up */
static uint8_t g_pass[256];             /* passed to the name page's EDIT until their key-up */
static uint16_t g_pass_window[256];
static struct {
    int mouse, drag, mouse_view;
    uint16_t mouse_dialog;
    int pending, choose, stage, kind, step;
    uint16_t dialog;
    uint32_t poll;
    uint64_t expires;
    int intro_sent, birth_sent;
} g_in;
#endif

void psnes_input_reset(void)
{
#if CIV_OBSERVER
    memset(g_keys, 0, sizeof g_keys);
    memset(g_pass, 0, sizeof g_pass);
    memset(g_pass_window, 0, sizeof g_pass_window);
    memset(&g_in, 0, sizeof g_in);
    g_in.drag = g_in.pending = -1;
#endif
}

/* MODERN-30: whether the message box over the core's dialog (psnes_dialog.h) may look at event e: a press only while
 * the SNES graphics show; a release always (it ends a press the box took).  The view follows the core while the
 * profile is hidden (O6), so without the first rule the hidden profile took every press inside a MenuZ box of the
 * Windows and Modern graphics but on a core button (the user's report of 2026-11-06: a click on an option did
 * nothing, from the build "snes-dialogs" of 2026-10-31 on) */
int psnes_dialog_input(int snes_visible, int view, const HostEvent *e)
{
    int up = e->type == HOST_EV_LBUTTONUP || e->type == HOST_EV_RBUTTONUP;
    return view == PSNES_VIEW_PLAY && e->frame != PI_FRAME_SNES && (up || snes_visible);
}

int psnes_input_owned(const HostEvent *e)
{
#if CIV_OBSERVER
    unsigned vk = e->vk & 255u;
    return ((e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP) && (g_keys[vk] || g_pass[vk])) ||
           (g_in.mouse && (e->type == HOST_EV_LBUTTONUP || e->type == HOST_EV_MOUSEMOVE)) ||
           (psnes_dialog_input(present_profile_visible() == PRESENT_PROFILE_SNES, g.view, e) &&
            psnes_dialog_owns(g.rom, e));
#else
    (void)e;
    return 0;
#endif
}

#if CIV_OBSERVER
static uint64_t now_us(void)
{
    return present_animation_time(w16q_now_us());
}

static int key(HostEvent *out, int max, unsigned vk, unsigned scan, unsigned ch)
{
    if (max < 2) return 0;
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;
    out[0].vk = (uint16_t)vk;
    out[0].scan = (uint16_t)scan;
    out[0].ch = (uint16_t)(0x8000u | ch);
    out[1] = out[0];
    out[1].type = HOST_EV_KEYUP;
    out[1].ch = 0;
    return 2;
}

static uint16_t control(uint16_t parent, unsigned id)
{
    uint16_t h;
    unsigned count = 0;
    for (h = w16q_wnd_first(parent); h != 0u && count++ < 128u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}

static int hit(int x, int y)
{
    int i;
    for (i = 0; i < g.rows; i++)
        if (x >= g.rect[i].l && x < g.rect[i].r && y >= g.rect[i].t && y < g.rect[i].b) return i;
    return -1;
}

static int core_item(int row)
{
    return row + (g.page == T_TRIBE ? 1 : 0);
}

static void queue(int item, int choose)
{
    g_in.pending = item;
    g_in.choose = choose;
    g_in.stage = 0;
    g_in.dialog = 0;
    g_in.kind = g.view == PSNES_VIEW_MENU ? PAMIGA_MENU_TITLE : PAMIGA_MENU_SETUP;
    g_in.step = g_flow.setup.step;
    g_in.expires = now_us() + PENDING_US;
    if (g_flow.menu_ready && g_flow.menu_kind == g_in.kind) g_in.dialog = g_flow.menu_dialog;
}

static int pick_page(void)
{
    return (g.view == PSNES_VIEW_MENU || g.view == PSNES_VIEW_SETUP) && g.page >= T_MENU && g.page <= T_TRIBE &&
           g.rows > 0;
}

static void pick_key(const HostEvent *e, HostEvent *out, int max, int *n)
{
    unsigned vk = e->vk & 255u;
    int row = g.sel, count = g.count > 0 ? g.count : 1;
    g_keys[vk] = 1;
    if (vk == 0x26u || vk == 0x28u || ((vk == 0x25u || vk == 0x27u) && g.page == T_TRIBE)) {
        if (vk == 0x26u) row--;
        else if (vk == 0x28u) row++;
        else if (vk == 0x25u && row >= count) row -= count;
        else if (vk == 0x27u && row + count < g.rows) row += count;
        if (row < 0) row = 0;
        if (row >= g.rows) row = g.rows - 1;
        g.sel = row;
        queue(core_item(row), 0);
    } else if (vk == 0x0Du || vk == 0x20u) {
        queue(core_item(row), 1);
    } else if (vk == 0x1Bu && g.view == PSNES_VIEW_SETUP) {
        if (g.page == T_TRIBE) queue(0, 1);   /* Custom */
        else {
            g_in.pending = -1;
            *n = core_click(control(g_flow.menu_dialog, 102), out, max);
        }
    } else if (e->ch != 0u) {
        int i, ch = (int)(e->ch & 127u);
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        for (i = 1; i <= g.rows; i++) {
            int r = (row + i) % g.rows, first = (uint8_t)g.text[r][0];
            if (first >= 'a' && first <= 'z') first -= 'a' - 'A';
            if (first != 0 && first == ch) {
                g.sel = r;
                queue(core_item(r), 1);
                break;
            }
        }
    }
}
#endif

int psnes_input_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    unsigned vk = e->vk & 255u;
    int n = 0, row;
    if (max < 1) return 0;
    if (e->type == HOST_EV_KEYUP && g_pass[vk]) {
        g_pass[vk] = 0;
        g_pass_window[vk] = 0;
        out[0] = *e;
        out[0].frame = 0;
        return 1;
    }
    if (e->type == HOST_EV_KEYDOWN && g_keys[vk]) return 0;
    if (e->type == HOST_EV_KEYUP && g_keys[vk]) {
        g_keys[vk] = 0;
        return 0;
    }
    if (e->type == HOST_EV_KEYDOWN && g_pass[vk]) {
        uint16_t origin = g_pass_window[vk];
        W16qWnd w;
        if (origin != 0u && ((g_flow.text_active && g_flow.edit_window == origin) || psnes_name_edit() == origin) &&
            w16q_focus() == origin &&
            w16q_wnd(origin, &w) && w.shown && w.enabled) {
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        return 0;
    }
    if (e->type == HOST_EV_LBUTTONUP && g_in.mouse) {
        g_in.mouse = 0;
        row = pick_page() ? hit(e->x, e->y) : -1;
        if (e->frame == PI_FRAME_SNES && e->ch != PI_CH_CAPTURE_LOST && g.view == g_in.mouse_view &&
            g_flow.menu_dialog == g_in.mouse_dialog && row >= 0 && g_in.drag >= 0)
            queue(core_item(row), 1);
        g_in.drag = -1;
        return 0;
    }
    if (psnes_dialog_input(present_profile_visible() == PRESENT_PROFILE_SNES, g.view, e)) {
        /* the message box over the core's dialog (psnes_dialog.h): an option's row clicks its control (MODERN-30:
         * a press only while the SNES graphics show) */
        n = psnes_dialog_filter(g.rom, e, out, max);
        if (n != 0) return n > 0 ? n : 0;
    }
    if (g_in.mouse && e->type == HOST_EV_MOUSEMOVE && e->frame != PI_FRAME_SNES) return 0;
    if (e->frame != PI_FRAME_SNES) {
        out[0] = *e;
        return 1;
    }
    if (e->type == HOST_EV_QUIT) {
        out[0] = *e;
        out[0].frame = 0;
        return 1;
    }
    if (g.view == PSNES_VIEW_INTRO || g.view == PSNES_VIEW_BIRTH) {
        if (e->type != HOST_EV_KEYDOWN && e->type != HOST_EV_LBUTTONDOWN) return 0;
        if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
            if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;
        } else {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        if (g.view == PSNES_VIEW_INTRO) {
            g.skip_intro = 1;
            /* at the core's menu already, the press only ends the edition's intro */
            if (g_flow.scene == PAMIGA_CORE_INTRO && !g_in.intro_sent) {
                g_in.intro_sent = 1;
                return key(out, max, 0x1Bu, 1u, 0x1Bu);
            }
            return 0;
        }
        if (g_flow.scene == PAMIGA_CORE_BIRTH && !g_flow.world_done) return 0;
        g.skip_birth = 1;   /* after the setup: the edition's Birth ends, the core is not pressed */
        if (g_flow.scene == PAMIGA_CORE_BIRTH && !g_in.birth_sent) {
            g_in.birth_sent = 1;
            return key(out, max, 0x1Bu, 1u, 0x1Bu);
        }
        return 0;
    }
    if (g.view == PSNES_VIEW_ENDING) {
        /* the cartridge's scene: a key or a press is its A while it runs; the core's wait is answered once it is
         * over (psnes_ending_release) */
        if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
            if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;
        } else if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        } else if (e->type != HOST_EV_RBUTTONDOWN) {
            return 0;
        }
        g.ending_press = 1;
        return 0;
    }
    if (g.view == PSNES_VIEW_REPORT) {
        if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
        } else if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        return psnes_report_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_INFO) {
        if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
        } else if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        return psnes_info_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_PEDIA) {
        if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
        } else if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        return psnes_pedia_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_QUIZ) {
        /* the quiz: while its text pages a key turns it (its repeats, release and characters taken); else the keys
         * go to the core's MenuZ or wait as they are; a press is psnes_quiz_filter's */
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR) {
            if (e->type == HOST_EV_CHAR && (psnes_quiz_paging() || (g.quiz_vk != 0u && g_keys[g.quiz_vk]))) return 0;
            if (e->type == HOST_EV_KEYDOWN && psnes_quiz_paging()) {
                g_keys[vk] = 1;
                if (vk != 0x10u && vk != 0x11u && vk != 0x12u && vk != 0x14u && vk != 0x90u) {
                    psnes_quiz_key(vk);
                    g.quiz_vk = vk;
                }
                return 0;
            }
            if (e->type == HOST_EV_KEYDOWN) g_pass[vk] = 1;
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        return psnes_quiz_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_CITY) {
        if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
        } else if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        return psnes_city_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_BUILD) {
        if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
        } else if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        return psnes_production_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_SCENE) {
        /* the core's scene waits for a key or a click: the keys go to it as they are (psnes_scene.h) */
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR) {
            if (e->type == HOST_EV_KEYDOWN) g_pass[vk] = 1;
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        return psnes_scene_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_LEADER) {
        /* the core's speech: its keys go to it as they are, except while a page of it follows (a key turns the
         * page; its repeats, release and characters are taken); a press is psnes_leader_filter's */
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR) {
            if (e->type == HOST_EV_CHAR && (psnes_leader_paging() || (g.leader_vk != 0u && g_keys[g.leader_vk])))
                return 0;
            if (e->type == HOST_EV_KEYDOWN && psnes_leader_paging()) {
                g_keys[vk] = 1;
                if (vk != 0x10u && vk != 0x11u && vk != 0x12u && vk != 0x14u && vk != 0x90u) {
                    psnes_leader_next();
                    g.leader_vk = vk;
                }
                return 0;
            }
            if (e->type == HOST_EV_KEYDOWN) g_pass[vk] = 1;
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        return psnes_leader_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_CITYVIEW) {
        /* the core's view waits for a character or a click (WaitForKeyOrClick 1038:0C1D): the keys go to it as
         * they are, a button is a character of the core's */
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR) {
            if (e->type == HOST_EV_KEYDOWN) g_pass[vk] = 1;
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        return psnes_cityview_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_NAME) {
        if (e->type == HOST_EV_KEYDOWN && vk == 0x1Bu) {
            g_keys[vk] = 1;
            return psnes_name_filter(e, out, max);
        }
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR) {
            /* the core's EDIT keeps its text, selection and limit: the keys go to it as they are */
            if (e->type == HOST_EV_KEYDOWN) {
                g_pass[vk] = 1;
                g_pass_window[vk] = psnes_name_edit();
            }
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        return psnes_name_filter(e, out, max);
    }
    if (g.view == PSNES_VIEW_SETUP && g.page == PAGE_BRIEF) {
        /* the briefing: a key or a press shows the next lines; after the last, once the core's wait has flushed its
         * input (10E8:1251), a key goes to it as it is and a press is its Return */
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR) {
            if (e->type == HOST_EV_CHAR &&
                (psnes_brief_more() || !g_flow.brief_ready || (g.brief_vk != 0u && g_keys[g.brief_vk])))
                return 0;
            if (e->type == HOST_EV_KEYDOWN && (psnes_brief_more() || !g_flow.brief_ready)) {
                g_keys[vk] = 1;
                if (vk != 0x10u && vk != 0x11u && vk != 0x12u && vk != 0x14u && vk != 0x90u) {
                    psnes_brief_next();
                    g.brief_vk = vk;
                }
                return 0;
            }
            if (e->type == HOST_EV_KEYDOWN) g_pass[vk] = 1;
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        if (e->type != HOST_EV_LBUTTONDOWN && e->type != HOST_EV_RBUTTONDOWN) return 0;
        if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.drag = -1;
        }
        if (psnes_brief_more()) {
            psnes_brief_next();
            return 0;
        }
        return g_flow.brief_ready ? key(out, max, 0x0Du, 0x1Cu, 0x0Du) : 0;
    }
    if (pick_page()) {
        if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            g_in.mouse_view = g.view;
            g_in.mouse_dialog = g_flow.menu_dialog;
            g_in.drag = hit(e->x, e->y);
            if (g_in.drag >= 0) g.sel = g_in.drag;
        } else if (e->type == HOST_EV_MOUSEMOVE) {
            row = hit(e->x, e->y);
            if (g_in.mouse && row >= 0) {
                g_in.drag = row;
                g.sel = row;
            }
        } else if (e->type == HOST_EV_KEYDOWN) {
            pick_key(e, out, max, &n);
        }
        return n;
    }
    if (g.view == PSNES_VIEW_SETUP && g.page == T_NAME && g_flow.text_active &&
        (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR)) {
        /* the core's EDIT keeps its text, selection and limit: the keys go to it as they are */
        if (e->type == HOST_EV_KEYDOWN) {
            g_pass[vk] = 1;
            g_pass_window[vk] = g_flow.edit_window;
        }
        out[0] = *e;
        out[0].frame = 0;
        return 1;
    }
    if (e->type == HOST_EV_KEYDOWN) g_keys[vk] = 1;
    return 0;
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}

int psnes_input_release(HostEvent *out, int max)
{
#if CIV_OBSERVER
    int n = psnes_ending_release(present_profile_visible() == PRESENT_PROFILE_SNES && g.view == PSNES_VIEW_ENDING,
                                 out, max);
    if (n != 0) return n;
    n = psnes_city_release(out, max);
    if (n != 0) return n;
    n = psnes_production_release(out, max);
    if (n != 0) return n;
    n = psnes_name_release(out, max);
    if (n != 0) return n;
    n = psnes_report_release(out, max);
    if (n != 0) return n;
    n = psnes_pedia_release(out, max);
    if (n != 0) return n;
    if (g_flow.scene != PAMIGA_CORE_BIRTH) g_in.birth_sent = 0;
    if (g_flow.scene == PAMIGA_CORE_BIRTH && g_flow.world_done && !g_flow.birth_skipped && !g_in.birth_sent &&
        present_profile_visible() == PRESENT_PROFILE_SNES && g.prep_state != PREP_FAILED) {
        /* the core's Birth passed over once its world is made: the edition's Birth follows the setup (record 43) */
        g_in.birth_sent = 1;
        return key(out, max, 0x1Bu, 1u, 0x1Bu);
    }
    if (g_in.pending < 0 || max < 3) return 0;
    /* a hidden profile, a changed scene or page, an old dialog: the queued choice is dropped */
    if (present_profile_visible() != PRESENT_PROFILE_SNES || g.view == PSNES_VIEW_CORE) {
        g_in.pending = -1;
        return 0;
    }
    if ((g_in.kind == PAMIGA_MENU_SETUP && (g_flow.scene != PAMIGA_CORE_SETUP || g_flow.setup.step != g_in.step)) ||
        (g_in.kind == PAMIGA_MENU_TITLE && g_flow.scene != PAMIGA_CORE_INTRO && g_flow.scene != PAMIGA_CORE_TITLE) ||
        now_us() >= g_in.expires || (g_in.dialog != 0u && g_flow.menu_dialog != g_in.dialog)) {
        g_in.pending = -1;
        return 0;
    }
    if (!g_flow.menu_ready || g_flow.menu_kind != g_in.kind) return 0;
    if (g_in.pending >= g_flow.menu_items || g_in.pending >= 21) {
        g_in.pending = -1;
        return 0;
    }
    if (g_in.stage == 0) {
        n = core_click(g_flow.menu_item[g_in.pending], out, max);
        if (n != 0) {
            g_in.dialog = g_flow.menu_dialog;
            g_in.poll = g_flow.menu_polls;
            g_in.stage = 1;
        }
        return n;
    }
    if (g_flow.menu_polls == g_in.poll || g_flow.menu_selection != g_in.pending) return 0;
    g_in.pending = -1;
    return g_in.choose ? core_click(control(g_flow.menu_dialog, 101), out, max) : 0;
#else
    (void)out;
    (void)max;
    return 0;
#endif
}
