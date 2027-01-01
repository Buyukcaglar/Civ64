/*
 * psnes_slots.c - the SNES graphics' load and save pages (psnes_slots.h; docs/snes-graphics-record.md 36).
 *
 * The pure part lays the ten slots out in the edition's message box and takes the input; the bridge lists the
 * files (host_data_list, read only), describes them from their headers (pdos_slots_header) and keeps the page for
 * present/slots.c's modal loop.  Nothing of the core is read but the probes' ids and return addresses.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "input.h"
#include "psnes_names.h"
#include "psnes_slots.h"

#define TITLE_SAVE "Save Game"
#define TITLE_LOAD "Continue Game"
#define EMPTY "(Empty)"

/* Windows virtual keys (HostEvent.vk's low byte) */
#define VK_RETURN_ 0x0Du
#define VK_ESCAPE_ 0x1Bu
#define VK_SPACE_ 0x20u
#define VK_PRIOR_ 0x21u
#define VK_NEXT_ 0x22u
#define VK_END_ 0x23u
#define VK_HOME_ 0x24u
#define VK_UP_ 0x26u
#define VK_DOWN_ 0x28u

/* ---- the page (pure) ------------------------------------------------------------------------------------------- */
/* src (at most n bytes, to its NUL) folded to the font's characters onto out at *at, at most cap letters */
static void put_folded(const uint8_t *src, size_t n, char *out, size_t *at, size_t cap)
{
    size_t i;
    for (i = 0; i < n && src[i] != 0u && *at < cap; i++) {
        const char *f = pdos_fold_byte(src[i]);
        while (*f != '\0' && *at < cap) out[(*at)++] = *f++;
    }
}

/* a name of the header (the leader's, the civilization's) as put_folded, with the Zulus as the edition's Japanese
 * (record 42) */
static void put_name(const uint8_t *src, size_t n, char *out, size_t *at, size_t cap)
{
    char t[96];
    size_t i, w = 0;
    for (i = 0; i < n && src[i] != 0u; i++) {
        const char *f = pdos_fold_byte(src[i]);
        while (*f != '\0' && w + 1u < sizeof t) t[w++] = *f++;
    }
    t[w] = '\0';
    (void)psnes_names_swap(t, sizeof t);
    for (i = 0; t[i] != '\0' && *at < cap; i++) out[(*at)++] = t[i];
}

void psnes_slots_describe(const PdosSlotHeader *h, const char *file, char *out)
{
    char year[16];
    size_t at = 0, cap, ylen;
    int y;
    if (h == NULL) {
        size_t n = file != NULL ? strlen(file) : 0u;
        if (n == 0u) {
            memcpy(out, EMPTY, sizeof EMPTY);
            return;
        }
        put_folded((const uint8_t *)file, n, out, &at, PSNES_SLOTS_ROW);
        out[at] = '\0';
        return;
    }
    y = h->year < 0 ? -(int)h->year : (int)h->year;
    (void)snprintf(year, sizeof year, "%d %s", y, h->year < 0 ? "BC" : "AD");
    ylen = strlen(year);
    cap = PSNES_SLOTS_ROW - 1u - ylen;  /* the names, a blank at least, the year */
    put_name(h->leader, sizeof h->leader, out, &at, cap);
    if (at + 2u < cap) {
        out[at++] = ',';
        out[at++] = ' ';
        put_name(h->civ, sizeof h->civ, out, &at, cap);
    }
    while (at < PSNES_SLOTS_ROW - ylen) out[at++] = ' ';
    memcpy(out + at, year, ylen + 1u);
}

void psnes_slots_place(PsnesSlots *s, uint8_t frame, int32_t w, int32_t h)
{
    int32_t bw = PSNES_SLOTS_W < w ? PSNES_SLOTS_W : w, bh = PSNES_SLOTS_H < h ? PSNES_SLOTS_H : h;
    PresentRect r;
    r.l = (w - bw) / 2;
    r.t = (h - bh) / 2;
    r.r = r.l + bw;
    r.b = r.t + bh;
    if (s->placed && s->frame == frame && memcmp(&r, &s->box, sizeof r) == 0) return;
    s->box = r;
    s->frame = frame;
    s->placed = 1;
    s->generation++;
}

void psnes_slots_dialog(const PsnesSlots *s, PsnesDialogModel *d)
{
    const char *title = s->save ? TITLE_SAVE : TITLE_LOAD;
    int k;
    memset(d, 0, sizeof *d);
    d->hwnd = PSNES_SLOTS_HWND;
    d->kind = PSNES_DLG_MENU;
    d->box = s->box;
    d->nvis = 1;
    d->vis[0] = s->box;
    memcpy(d->title, title, strlen(title) + 1u);
    d->n = PDOS_SLOTS_N;
    d->cols = 1;
    d->sel = s->sel;
    for (k = 0; k < PDOS_SLOTS_N; k++) memcpy(d->option[k], s->row[k], sizeof s->row[k]);
}

int psnes_slots_hit(const PsnesSlots *s, const HostEvent *e)
{
    int32_t x = e->x, y = e->y, top;
    if (!s->placed || e->frame != s->frame) return PSNES_SLOTS_ELSEWHERE;
    if (x < s->box.l || x >= s->box.r || y < s->box.t || y >= s->box.b) return PSNES_SLOTS_OUT;
    top = s->box.t + PSNES_DLG_INSET + PSNES_DLG_LINE + PSNES_SLOTS_GAP;   /* the first row (psnes_dialog_layout) */
    if (x < s->box.l + PSNES_DLG_INSET || x >= s->box.r - PSNES_DLG_INSET || y < top ||
        y >= top + PDOS_SLOTS_N * PSNES_DLG_LINE || y >= s->box.b - PSNES_DLG_INSET)
        return PSNES_SLOTS_IN_BOX;
    return (int)((y - top) / PSNES_DLG_LINE);
}

static void select_row(PsnesSlots *s, int row)
{
    if (row < 0 || row >= PDOS_SLOTS_N || row == s->sel) return;
    s->sel = row;
    s->generation++;
}

static int choose(PsnesSlots *s, char name[13])
{
    if (s->file[s->sel][0] != '\0') memcpy(name, s->file[s->sel], 13);
    else if (s->save && s->free_name[0] != '\0') memcpy(name, s->free_name, 13);
    else return -1;                     /* Load: an empty slot cancels (as on the other ports' pages) */
    name[12] = '\0';
    return 1;
}

/* the next row after the selection whose first letter is ch (ASCII case ignored) */
static void seek(PsnesSlots *s, unsigned ch)
{
    int i;
    if (ch >= 'a' && ch <= 'z') ch -= 32u;
    for (i = 1; i <= PDOS_SLOTS_N; i++) {
        int k = (s->sel + i) % PDOS_SLOTS_N;
        unsigned c = (unsigned char)s->row[k][0];
        if (c >= 'a' && c <= 'z') c -= 32u;
        if (c == ch) {
            select_row(s, k);
            return;
        }
    }
}

int psnes_slots_step(PsnesSlots *s, const HostEvent *e, char name[13])
{
    unsigned vk = e->vk & 0xFFu;
    int row;
    switch (e->type) {
    case HOST_EV_KEYUP:
        s->keys[vk] = 0;
        return 0;
    case HOST_EV_KEYDOWN: {
        int repeat = s->keys[vk];
        s->keys[vk] = 1;
        if (vk == VK_UP_) select_row(s, s->sel - 1);
        else if (vk == VK_DOWN_) select_row(s, s->sel + 1);
        else if (repeat) return 0;      /* only the arrows repeat */
        else if (vk == VK_PRIOR_ || vk == VK_HOME_) select_row(s, 0);
        else if (vk == VK_NEXT_ || vk == VK_END_) select_row(s, PDOS_SLOTS_N - 1);
        else if (vk == VK_RETURN_ || vk == VK_SPACE_) return choose(s, name);
        else if (vk == VK_ESCAPE_) return -1;
        else if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) seek(s, vk);
        return 0;
    }
    case HOST_EV_LBUTTONDOWN:
    case HOST_EV_RBUTTONDOWN:
        row = psnes_slots_hit(s, e);
        if (s->mouse == 0) s->press = row;
        s->mouse |= e->type == HOST_EV_LBUTTONDOWN ? 1 : 2;
        select_row(s, row);
        return 0;
    case HOST_EV_MOUSEMOVE:
        if (s->mouse != 0 && s->press != PSNES_SLOTS_OUT) select_row(s, psnes_slots_hit(s, e));
        return 0;
    case HOST_EV_LBUTTONUP:
    case HOST_EV_RBUTTONUP: {
        int bit = e->type == HOST_EV_LBUTTONUP ? 1 : 2, held = s->mouse & bit, press = s->press;
        s->mouse &= ~bit;
        if (e->ch == PI_CH_CAPTURE_LOST) {
            s->mouse = 0;
            s->press = PSNES_SLOTS_ELSEWHERE;
            return 0;
        }
        if (!held || s->mouse != 0) return 0;
        s->press = PSNES_SLOTS_ELSEWHERE;
        row = psnes_slots_hit(s, e);
        if (row >= 0 && press != PSNES_SLOTS_OUT && press != PSNES_SLOTS_ELSEWHERE) {
            select_row(s, row);
            return choose(s, name);
        }
        if (row == PSNES_SLOTS_OUT && press == PSNES_SLOTS_OUT) return -1;
        return 0;
    }
    default:
        return 0;
    }
}

/* ---- the bridge ------------------------------------------------------------------------------------------------ */
static struct {
    PsnesSlots page;
    int pending, live, on_play;
    char last_name[13];                 /* the file last chosen on a slot page of this run */
} g;

void psnes_slots_reset(void)
{
    uint32_t generation = g.page.generation + 1u;
    memset(&g, 0, sizeof g);
    g.page.generation = generation;
}

void psnes_slots_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    int kind = p->id == OBS_P_LoadGameFromFileDialog && p->ra == PDOS_SLOTS_RA_LOAD   ? PSNES_SLOTS_LOAD
               : p->id == OBS_P_ShowSaveFileDialog && p->ra == PDOS_SLOTS_RA_SAVE ? PSNES_SLOTS_SAVE
                                                                                  : PSNES_SLOTS_NONE;
    if (kind == PSNES_SLOTS_NONE) return;
    g.pending = p->phase == OBS_ENTER ? kind : PSNES_SLOTS_NONE;
    g.live = 0;
#else
    (void)p;
#endif
}

int psnes_slots_pending(void)
{
    return g.pending;
}

int psnes_slots_open(void)
{
    static HostDataFile files[PDOS_SLOTS_FILES];
    HostDataFile slot[PDOS_SLOTS_N];
    PsnesSlots *s = &g.page;
    uint8_t *file, *scratch;
    uint32_t generation = s->generation + 1u;
    int n, i;
    if (g.pending == PSNES_SLOTS_NONE) return 0;
    file = (uint8_t *)host_alloc(PDOS_SLOTS_FILE_CAP);    /* never NULL (host.h) */
    scratch = (uint8_t *)host_alloc(PDOS_SLOTS_IMAGE);
    memset(s, 0, sizeof *s);
    s->generation = generation;
    s->save = g.pending == PSNES_SLOTS_SAVE;
    s->press = PSNES_SLOTS_ELSEWHERE;
    n = host_data_list("SAV", files, PDOS_SLOTS_FILES);
    if (n < 0) n = 0;
    if (n > PDOS_SLOTS_FILES) n = PDOS_SLOTS_FILES;
    if (!pdos_slots_free_name(files, n, s->free_name)) s->free_name[0] = '\0';
    memset(slot, 0, sizeof slot);
    (void)pdos_slots_order(files, n, slot);
    for (i = 0; i < PDOS_SLOTS_N; i++) {
        PdosSlotHeader h;
        uint32_t size = 0;
        memset(&h, 0, sizeof h);
        memcpy(s->file[i], slot[i].name, 13);
        s->file[i][12] = '\0';
        if (s->file[i][0] != '\0' && host_data_read(s->file[i], file, PDOS_SLOTS_FILE_CAP, &size) == HOST_DATA_OK &&
            pdos_slots_header(file, size, scratch, &h))
            psnes_slots_describe(&h, s->file[i], s->row[i]);
        else
            psnes_slots_describe(NULL, s->file[i], s->row[i]);
        if (s->save && g.last_name[0] != '\0' && strcmp(s->file[i], g.last_name) == 0) s->sel = i;
    }
    host_free(file);
    host_free(scratch);
    g.live = 1;
    return 1;
}

int psnes_slots_input(const HostEvent *e, char name[13])
{
    int r;
    if (!g.live) return -1;
    r = psnes_slots_step(&g.page, e, name);
    if (r == 1) memcpy(g.last_name, name, 13);
    else if (r < 0 && !g.page.save) g.last_name[0] = '\0';
    if (r != 0) g.live = 0;
    return r;
}

int psnes_slots_key_filter(const HostEvent *e)
{
    unsigned vk;
    if (e == NULL || (e->type != HOST_EV_KEYDOWN && e->type != HOST_EV_KEYUP)) return 0;
    vk = e->vk & 0xFFu;
    if (!g.page.keys[vk]) return 0;
    if (e->type == HOST_EV_KEYUP) g.page.keys[vk] = 0;
    return 1;
}

void psnes_slots_close(void)
{
    g.live = 0;
    g.page.mouse = 0;
    g.page.press = PSNES_SLOTS_ELSEWHERE;
}

int psnes_slots_live(void)
{
    return g.live;
}

PsnesSlots *psnes_slots_page(void)
{
    return &g.page;
}

void psnes_slots_on_play(int on)
{
    g.on_play = on;
}

int psnes_slots_play(int32_t w, int32_t h, PsnesDialogModel *d)
{
    if (!g.live || !g.on_play) return 0;
    psnes_slots_place(&g.page, PI_FRAME_WINDOWS, w, h);
    psnes_slots_dialog(&g.page, d);
    return 1;
}
