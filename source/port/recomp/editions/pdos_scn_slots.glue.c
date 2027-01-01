/*
 * pdos_scn_slots.glue.c - the DOS Save/Load slot screens (extension SL; pdos_scn_slots.h; SCENES 7.2; DOS-PROFILE rows 4
 * and 29).  O11:0000 (Load) and O11:036A (Save) on page 0 of the N machine, from the ten newest .SAV files of the
 * data folder, DOS static content (SL_LOAD_HEAD, SL_SAVE_HEAD, SL_TEXT, FAME_RANKS) and R:1D05:0031's menu box.
 * Portable C (DESIGN.md 1).
 *
 * This is civ64's own part: which files the ten rows are, what a choice means, the screen's life.  The two screens, a
 * row's description and the keys are the program's own code, recompiled from the builder's CIV.EXE, on the PC-98 driver
 * the PC-98's screen from its OVL12, and the file's run-length decoding is the Windows program's (recomp/editions16.py;
 * pdos_scn_slots.spec.py).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_fx.h"
#include "pdos_mach.h"
#include "pdos_pal.h"
#include "pdos_rand.h"
#include "pdos_registry.h"
#include "pdos_scene.h"
#include "pdos_scn_slots.h"
#include "pdos_shapes98.h"
#include "pdos_ui.h"

/* the decoding's selectors: 64 KB tiles of the file and of the image, far above every DOS segment in use here */
#define DOSC_OWN_MEMORY 1
#include "../../recomp/dosc.h"

#define S_TILES 0xC000u
#define S_IMAGE 0xC000u
#define S_FILE 0xD000u
#define S_WORK 0xE000u
typedef struct Decode {
    const uint8_t *src;
    size_t n;
    uint8_t *dst;
    size_t cap;
    uint8_t work[256];
} Decode;

static inline uint32_t dosc_r8(const DosCpu *c, uint16_t seg, uint16_t off)
{
    const Decode *d;
    size_t at;
    if (seg < S_TILES) {
        return c->mem[dosc_lin(seg, off)];
    }
    d = (const Decode *)c->ctx;
    at = ((size_t)(seg & 0xFFFu) << 16) | off;
    if (seg >= S_WORK) {
        return d->work[off & 0xFFu];
    }
    if (seg >= S_FILE) {
        return at < d->n ? d->src[at] : 0u;
    }
    return at < d->cap ? d->dst[at] : 0u;
}

static inline void dosc_w8(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v)
{
    Decode *d;
    if (seg < S_TILES) {
        c->mem[dosc_lin(seg, off)] = v;
        return;
    }
    d = (Decode *)c->ctx;
    if (seg >= S_WORK) {
        d->work[off & 0xFFu] = v;
    } else if (seg < S_FILE && (((size_t)(seg & 0xFFFu) << 16) | off) < d->cap) {
        d->dst[((size_t)(seg & 0xFFFu) << 16) | off] = v;
    }
}

static inline uint32_t dosc_r16(const DosCpu *c, uint16_t seg, uint16_t off)
{
    return dosc_r8(c, seg, off) | (dosc_r8(c, seg, (uint16_t)(off + 1u)) << 8);
}

static inline void dosc_w16(DosCpu *c, uint16_t seg, uint16_t off, uint16_t v)
{
    dosc_w8(c, seg, off, (uint8_t)v);
    dosc_w8(c, seg, (uint16_t)(off + 1u), (uint8_t)(v >> 8));
}

#include "../../recomp/editions/pdos_scnrc.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)
SC_NO_PROGRAM(rc_slots)
SC_NO_PROGRAM(rc_slots_keys)
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
SC_NO_PROGRAM(rc_slots98)
static const uint8_t g_head98[1] = {0u};
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_WIN)
SC_NO_PROGRAM(rc_rll)
#endif
/*@RECOMP*/

#define EFFECT "border"              /* B 9.3: the ornamental border's tile choice (R:0866:260E via R:1DC4:005D) */
#define NLINES (1 + PDOS_SLOTS_N)    /* the header and the ten slots (DGROUP:BA06) */

typedef struct Slots {
    uint8_t pending;                 /* PDOS_SLOTS_LOAD / _SAVE between the chooser's entry and exit */
    uint8_t shown;                   /* drawn (pdos_slots_open) until the exit */
    uint8_t live;                    /* taking input: open until a result or pdos_slots_close */
    uint8_t track;                   /* a button press is tracked (R:1D05:0177: [bp-12h]) */
    uint8_t saved;                   /* Save: page 0 and the N DAC kept for the exit (R:0866:25B6) */
    uint16_t row;                    /* the row made ready */
    uint32_t ordinal;                /* the border's effect instance (Save's entry) */
    PdosMenuBox box;
    PdosSlot slot[PDOS_SLOTS_N];
    char free_name[13];              /* the first free CIVILn.SAV, "" none */
    uint8_t head[PDOS_SLOTS_LINE];
    char last[13];                   /* DGROUP:E168's slot as its file: the last chosen, "" for -1 */
    PdosDac dac;                     /* Save: the N DAC before the screen */
} Slots;

static Slots g;
static uint8_t g_page[4u * PDOS_PAGE_BYTES];       /* Save: page 0 before the screen (OPT-GFX-PC98-05: room for the
                                                      PC-98 driver's page of 640 x 400) */
static size_t g_page_n;                            /* its bytes kept (0: none) */
static HostDataFile g_files[PDOS_SLOTS_FILES];
static PdosSlotsListQ g_lq;
static PdosSlotsReadQ g_rq;
static int g_site_load = -1;         /* the OBS_CALLSITES rows of the two calls, -1: compare the return address */
static int g_site_save = -1;

void pdos_slots_set_query(PdosSlotsListQ list, PdosSlotsReadQ read)
{
    g_lq = list;
    g_rq = read;
}

void pdos_slots_reset(void)
{
    memset(&g, 0, sizeof g);
    g_site_load = -1;
    g_site_save = -1;
#if CIV_OBSERVER
    g_site_load = obs_callsite(OBS_PROBES[OBS_P_LoadGameFromFileDialog].addr, 0x11E00807u);
    g_site_save = obs_callsite(OBS_PROBES[OBS_P_ShowSaveFileDialog].addr, 0x1198017Du);
#endif
}

/* ---- the model ------------------------------------------------------------------------------------------------- */
static int lower(int c)
{
    return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}

/* ASCII case ignored */
static int icmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = lower((unsigned char)*a);
        int y = lower((unsigned char)*b);
        if (x != y || x == 0) {
            return x - y;
        }
    }
}

/* a before b: newer, then by name */
static int before(const HostDataFile *a, const HostDataFile *b)
{
    int c;
    if (a->mtime != b->mtime) {
        return a->mtime > b->mtime;
    }
    c = icmp(a->name, b->name);
    if (c != 0) {
        return c < 0;
    }
    return strcmp(a->name, b->name) < 0;
}

int pdos_slots_order(const HostDataFile *in, int n, HostDataFile out[PDOS_SLOTS_N])
{
    int k = 0;
    int i;
    for (i = 0; in != NULL && i < n; i++) {
        int pos = k;
        while (pos > 0 && before(&in[i], &out[pos - 1])) {
            pos--;
        }
        if (pos >= PDOS_SLOTS_N) {
            continue;
        }
        if (k < PDOS_SLOTS_N) {
            k++;
        }
        memmove(&out[pos + 1], &out[pos], (size_t)(k - 1 - pos) * sizeof out[0]);
        out[pos] = in[i];
        out[pos].name[12] = '\0';
    }
    return k;
}

int pdos_slots_free_name(const HostDataFile *in, int n, char out[13])
{
    int v;
    for (v = 0; v <= PDOS_SLOTS_FREE_MAX; v++) {
        char name[13];
        char dig[4];
        int nd = 0;
        int u = v;
        int i;
        int used = 0;
        do {
            dig[nd++] = (char)('0' + u % 10);
            u /= 10;
        } while (u != 0);
        memcpy(name, "CIVIL", 5u);
        for (i = 0; i < nd; i++) {
            name[5 + i] = dig[nd - 1 - i];
        }
        memcpy(name + 5 + nd, ".SAV", 5u);
        for (i = 0; in != NULL && i < n && !used; i++) {
            used = icmp(in[i].name, name) == 0;
        }
        if (!used) {
            memcpy(out, name, strlen(name) + 1u);
            return 1;
        }
    }
    out[0] = '\0';
    return 0;
}

#define D_BP 0x80u                   /* the decoding's frame in its work bytes; the capacity at D_CAP */
#define D_CAP 0xF0u

/* the file's end inside a run ends the decoding (findings C19: the core reads on) */
static int decode_hook(DosCpu *c, int kind, uint32_t v)
{
    if (kind == DOSC_PROBE) {
        size_t at = ((size_t)(dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x10u)) & 0xFFFu) << 16) |
                    dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x12u));
        return at >= ((const Decode *)c->ctx)->n ? DOSC_WAIT : 0;
    }
    if (kind != DOSC_FAR || v != 0x1100022Au) {     /* the file's copy aside: it is there already */
        return DOSC_WAIT;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

size_t pdos_slots_decode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap)
{
    DosCpu c;
    Decode d;
    if (n > 0xF000000u || cap > 0xF000000u) {
        return 0u;
    }
    memset(&c, 0, sizeof c);
    memset(&d, 0, sizeof d);
    d.src = src;
    d.n = n;
    d.dst = dst;
    d.cap = cap;
    c.ctx = &d;
    c.hook = decode_hook;
    c.ds = c.es = c.ss = S_WORK;
    c.bp = D_BP;
    c.sp = (uint16_t)(D_BP - 0x20u);
    dosc_w16(&c, S_WORK, D_BP + 8u, S_IMAGE);       /* RLLDecode(image, the file's length, &the capacity) */
    dosc_w16(&c, S_WORK, D_BP + 0x0Au, (uint16_t)n);
    dosc_w16(&c, S_WORK, D_BP + 0x0Cu, (uint16_t)(n >> 16));
    dosc_w16(&c, S_WORK, D_BP + 0x0Eu, D_CAP);
    dosc_w16(&c, S_WORK, D_BP + 0x10u, S_WORK);
    dosc_w16(&c, S_WORK, D_CAP, (uint16_t)cap);
    dosc_w16(&c, S_WORK, D_CAP + 2u, (uint16_t)(cap >> 16));
    dosc_w16(&c, S_WORK, D_BP - 0x14u, S_IMAGE);
    c.dx = S_FILE;                                  /* the copy's place as GlobalLock gives it */
    c.cs = 0x10F8u;
    c.ip = 0x0452u;
    (void)rc_rll(&c);
    return ((size_t)(dosc_r16(&c, S_WORK, D_BP - 0x14u) & 0xFFFu) << 16) | dosc_r16(&c, S_WORK, D_BP - 0x16u);
}

static int16_t le16(const uint8_t *b)
{
    return (int16_t)(uint16_t)((uint16_t)b[0] | (uint16_t)((uint16_t)b[1] << 8));
}

/* a name field: its bytes to the first NUL, at most the DOS field less its NUL */
static void name_of(uint8_t *dst, size_t width, const uint8_t *src, size_t field)
{
    size_t k = 0u;
    while (k + 1u < width && k < field && src[k] != 0u) {
        dst[k] = src[k];
        k++;
    }
    dst[k] = 0u;
}

int pdos_slots_header(const uint8_t *file, size_t n, uint8_t *scratch, PdosSlotHeader *h)
{
    const uint8_t *img = file;
    size_t len = n;
    if (h == NULL) {
        return 0;
    }
    memset(h, 0, sizeof *h);
    if (file == NULL) {
        return 0;
    }
    if (n != PDOS_SLOTS_IMAGE_DOS) {                              /* 10F8:00CA: a DOS image as it is */
        if (scratch == NULL) {
            return 0;
        }
        len = pdos_slots_decode(file, n, scratch, PDOS_SLOTS_IMAGE);
        img = scratch;
        if (len != PDOS_SLOTS_IMAGE && len != PDOS_SLOTS_IMAGE_W1 && len != PDOS_SLOTS_IMAGE_DOS) {
            return 0;                                             /* 10F8:00F8..0117: the core's error */
        }
    }
    if (le16(img) < 0) {                                          /* 10F8:091A..096F: the Windows version word */
        h->human = le16(img + 0x04);
        h->year = le16(img + 0x0A);
        h->difficulty = le16(img + 0x0C);
        if (h->human >= 0 && h->human < 8) {
            name_of(h->leader, PDOS_SLOTS_LEADER, img + 0x12 + 32 * h->human, 32u);
            name_of(h->civ, PDOS_SLOTS_CIV, img + 0x112 + 32 * h->human, 32u);
        }
    } else {                                                      /* the DOS layout (O11:014C..0263) */
        h->dos = 1u;
        h->human = le16(img + 0x02);
        h->year = le16(img + 0x08);
        h->difficulty = le16(img + 0x0A);
        if (h->human >= 0 && h->human < 8) {
            name_of(h->leader, PDOS_SLOTS_LEADER, img + 0x10 + PDOS_SLOTS_LEADER * h->human, PDOS_SLOTS_LEADER);
            name_of(h->civ, PDOS_SLOTS_CIV, img + 0x80 + PDOS_SLOTS_CIV * h->human, PDOS_SLOTS_CIV);
        }
    }
    return h->human >= 0 && h->human < 8 && h->difficulty >= 0 && h->difficulty < 5;
}

/* ---- a line ------------------------------------------------------------------------------------------------------ */
static size_t put(uint8_t *b, size_t o, size_t cap, const uint8_t *s, size_t n)
{
    if (s == NULL || cap == 0u) {
        return o;
    }
    while (n > 0u && s[n - 1u] == (uint8_t)'\n') {
        n--;                                                      /* the line feed ends the menu's line */
    }
    if (o + n > cap - 1u) {
        n = o < cap - 1u ? cap - 1u - o : 0u;
    }
    memcpy(b + o, s, n);
    b[o + n] = 0u;
    return o + n;
}

static size_t put_tab(uint8_t *b, size_t o, size_t cap, int table, uint32_t i)
{
    uint32_t len = 0u;
    const uint8_t *s = pdos_table_str(table, i, &len);
    return put(b, o, cap, s, (size_t)len);
}

/* ---- a row's description: O11:0103 reads it from the file ------------------------------------------------------- */
#define D_TEXT 0xBA06u
#define D_HUMAN 0x6822u
#define D_RANK 0x6824u
#define D_YEAR 0x6826u
#define D_NO_BORDER 0x681Au          /* the Load screen */
#define ROOM 0x400u                  /* of the text here */

typedef struct LineRun {
    const PdosSlotHeader *h;         /* NULL: there is no file */
    uint16_t name;                   /* the program's place of the name read last */
    uint8_t names, rank;
    uint8_t fold[3u * PDOS_SLOTS_LEADER + 1u];
} LineRun;

static int line_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    LineRun *l = (LineRun *)r->user;
    uint16_t to;
    if (kind != DOSC_FAR) {
        return SC_OTHER;
    }
    to = dosc_arg(c, kind, 1u);
    switch (v) {
    case 0x204517E2u:                               /* open(name, mode) */
        c->ax = l->h != NULL ? 1u : 0xFFFFu;
        break;
    case 0x20451768u:                               /* lseek, close */
    case 0x20451748u:
        break;
    case 0x20451986u:                               /* read(file, to, n): the header's fields by their places */
        if (to == D_HUMAN) {
            sc_set(r, to, l->h->human);
        } else if (to == D_YEAR) {
            sc_set(r, to, l->h->year);
        } else if (to == D_RANK) {
            l->rank = 1u;
            sc_set(r, to, l->h->difficulty >= 0 && l->h->difficulty < 5 ? l->h->difficulty : 0);
        } else {
            /* a core name, folded to DOS-drawable bytes (rule 8): it may grow, so it is put behind the text from here */
            const uint8_t *s = l->names++ == 0u ? l->h->leader : l->h->civ;
            (void)pdos_fold(s, strlen((const char *)s), l->fold, sizeof l->fold);
            l->name = to;
        }
        break;
    case 0x20451E22u:                               /* strcat */
        if (l->name != 0u && to == l->name) {
            size_t n = strlen((const char *)l->fold);
            while (n > 0u && l->fold[n - 1u] == (uint8_t)'\n') {
                n--;
            }
            sc_cat(r, dosc_arg(c, kind, 0u), l->fold, n);
        } else if (l->rank != 0u && (l->h->difficulty < 0 || l->h->difficulty >= 5)) {
            l->rank = 0u;                           /* no such rank: nothing */
        } else {
            l->rank = 0u;
            return SC_OTHER;
        }
        break;
    case 0x20452AC2u: {                             /* abs */
        int a = (int16_t)dosc_arg(c, kind, 0u);
        c->ax = (uint16_t)(unsigned)(a < 0 ? -a : a);
        break;
    }
    default:
        return SC_OTHER;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

size_t pdos_slots_line(const PdosSlotHeader *h, const char *name, uint8_t *buf, size_t cap)
{
    static const int a[3] = {(int)SC_STR, 1, 0};    /* the file's name (not read), describe it */
    LineRun l;
    ScRc r;
    size_t o = 0u;
    if (buf == NULL || cap == 0u) {
        return 0u;
    }
    buf[0] = 0u;
    if (h == NULL && name != NULL) {                /* no DOS counterpart */
        uint8_t f[3u * PDOS_SLOTS_LEADER + 1u];
        size_t n = pdos_fold((const uint8_t *)name, strlen(name), f, sizeof f);
        o = put_tab(buf, 0u, cap, PDOS_T_SL_TEXT, PDOS_SLT_SP1);
        return put(buf, o, cap, f, n);
    }
    memset(&l, 0, sizeof l);
    l.h = h;
    if (sc_begin(&r, NULL, NULL, 0, line_calls, &l)) {
        r.buf = D_TEXT;
        r.bufcap = ROOM;
        if (sc_call(&r, rc_slots, SC_DOVL, 0x0103u, 3, a) == DOSC_DONE) {
            o = put(buf, 0u, cap, sc_mem(&r, D_TEXT), strlen((const char *)sc_mem(&r, D_TEXT)));
        }
        sc_end(&r);
    }
    return o;
}

/* ---- the screen ------------------------------------------------------------------------------------------------ */
static int list_files(void)
{
    int n = g_lq != NULL ? g_lq("SAV", g_files, PDOS_SLOTS_FILES) : host_data_list("SAV", g_files, PDOS_SLOTS_FILES);
    return n < 0 ? 0 : (n > PDOS_SLOTS_FILES ? PDOS_SLOTS_FILES : n);
}

static int read_file(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size)
{
    return g_rq != NULL ? g_rq(name, buf, cap, size) : host_data_read(name, buf, cap, size);
}

/* a file of that name in the data folder (listed or not) */
static int present_file(const char *name)
{
    uint32_t size = 0u;
    return read_file(name, NULL, 0u, &size) != HOST_DATA_MISSING;
}

static void fill_slots(void)
{
    HostDataFile top[PDOS_SLOTS_N];
    int n = list_files();
    int k = pdos_slots_order(g_files, n, top);
    uint8_t *file = NULL;
    uint8_t *img = NULL;
    int i;
    memset(g.slot, 0, sizeof g.slot);
    (void)pdos_slots_free_name(g_files, n, g.free_name);
    /* more .SAV files than PDOS_SLOTS_FILES listed: a CIVILn.SAV the list left out is never taken as free (an
       empty slot never replaces a file) */
    while (g.free_name[0] != '\0' && n < PDOS_SLOTS_FILES && present_file(g.free_name)) {
        memset(&g_files[n], 0, sizeof g_files[n]);
        memcpy(g_files[n].name, g.free_name, sizeof g_files[n].name);
        n++;
        (void)pdos_slots_free_name(g_files, n, g.free_name);
    }
    if (g.free_name[0] != '\0' && present_file(g.free_name)) {
        g.free_name[0] = '\0';                                    /* none provably free: an empty slot cancels */
    }
    if (k > 0) {
        file = (uint8_t *)host_alloc(PDOS_SLOTS_FILE_CAP);
        img = (uint8_t *)host_alloc(PDOS_SLOTS_IMAGE);
    }
    for (i = 0; i < PDOS_SLOTS_N; i++) {
        PdosSlot *s = &g.slot[i];
        if (i >= k) {
            (void)pdos_slots_line(NULL, NULL, s->line, sizeof s->line);                /* " (EMPTY)" */
            continue;
        }
        memcpy(s->name, top[i].name, sizeof s->name);
        s->name[12] = '\0';
        {
            PdosSlotHeader h;
            uint32_t size = 0u;
            if (read_file(s->name, file, PDOS_SLOTS_FILE_CAP, &size) == HOST_DATA_OK &&
                pdos_slots_header(file, size, img, &h)) {
                s->described = 1u;
                (void)pdos_slots_line(&h, NULL, s->line, sizeof s->line);
            } else {
                (void)pdos_slots_line(NULL, s->name, s->line, sizeof s->line);
            }
        }
    }
    if (file != NULL) {
        host_free(file);
    }
    if (img != NULL) {
        host_free(img);
    }
}

/* the screen's end: Save's page 0 and DAC back (R:0866:25D7), the row no longer ready */
static void end_screen(void)
{
    if (g.saved) {
        PdosMach *m = pdos_mn();
        if (g_page_n != 0u && g_page_n == (size_t)m->page[0].stride * (size_t)m->page[0].h) {
            memcpy(m->page[0].px, g_page, g_page_n);
            pdos_surf_dirty(&m->page[0], 0, 0, m->page[0].w, m->page[0].h);
        }
        g_page_n = 0u;
        pdos_dac_copy_range(&m->dac, &g.dac, 0, 255);
        g.saved = 0u;
    }
    if (g.shown) {
        pdos_scene_set_ready(g.row, 0);
    }
    g.shown = 0u;
    g.live = 0u;
    g.track = 0u;
}

static int match(const ObsProbe *p, uint16_t key, uint32_t ra, int site)
{
    if (p->id != key) {
        return 0;
    }
    return site >= 0 ? p->site == site : p->ra == ra;
}

void pdos_slots_on_probe(const ObsProbe *p)
{
    uint8_t kind = PDOS_SLOTS_NONE;
    if (p == NULL) {
        return;
    }
    if (match(p, OBS_P_LoadGameFromFileDialog, PDOS_SLOTS_RA_LOAD, g_site_load)) {
        kind = PDOS_SLOTS_LOAD;
    } else if (match(p, OBS_P_ShowSaveFileDialog, PDOS_SLOTS_RA_SAVE, g_site_save)) {
        kind = PDOS_SLOTS_SAVE;
    }
    if (kind == PDOS_SLOTS_NONE) {
        return;
    }
    if (p->phase == OBS_ENTER) {
        if (g.pending != PDOS_SLOTS_NONE) {
            pdos_diag_note(PDOS_DIAG_SEQ);                        /* a second entry before the exit */
            end_screen();
        }
        g.pending = kind;
        if (kind == PDOS_SLOTS_SAVE) {
            g.ordinal = pdos_fx_start(EFFECT);                    /* RV2-18: a probe step, shown or not */
        }
    } else {
        OBS_AT_EXIT(OBS_P_LoadGameFromFileDialog);
        OBS_AT_EXIT(OBS_P_ShowSaveFileDialog);
        end_screen();                                             /* Load's screen stays on page 0 (the title box
                                                                     or SCENES 7.2's fill follows, pdos_seq.c) */
        g.pending = PDOS_SLOTS_NONE;
    }
}

int pdos_slots_pending(void)
{
    return g.pending;
}

typedef struct BoxAt {
    int16_t x, y;
} BoxAt;

static int open_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    if (kind != DOSC_FAR || v != 0x02380008u) {
        return SC_OTHER;
    }
    ((BoxAt *)r->user)->x = (int16_t)dosc_arg(c, kind, 1u);     /* box(text, x, y) */
    ((BoxAt *)r->user)->y = (int16_t)dosc_arg(c, kind, 2u);
    return DOSC_WAIT;
}

/* O11:0000's or 036A's screen on the current port, without the drives' question: the header and the list's place */
static int draw_screen(PdosMach *m, int save, BoxAt *at)
{
    PdosRand rng;
    ScRc r;
    int k;
    memset(at, 0, sizeof *at);
    g.head[0] = 0u;
    if (!sc_begin(&r, m, m->cur, 0, open_calls, at)) {
        return 0;
    }
    r.buf = D_TEXT;
    r.bufcap = ROOM;
    if (m->p98) {
        /* OPT-GFX-PC98-05: the PC-98's OVL12 1000:0642 (Load 001E, Save 03BC): its words and the whole screen filled,
           no border; the list at DOS's places doubled (1000:008C, 0428) */
        sc_edition(&r, 1);
        (void)sc_go(&r, rc_slots98, SC_NOVL, 0x0645u);
        sc_edition(&r, 0);
    } else {
        pdos_fx_rand(&rng, EFFECT, g.ordinal);
        r.rng = &rng;
        sc_set(&r, D_NO_BORDER, !save);
        (void)sc_go(&r, rc_slots, SC_DOVL, 0x0615u);
        if (save) {
            (void)sc_go(&r, rc_slots, SC_DOVL, 0x0754u);
        }
    }
    (void)sc_go(&r, rc_slots, SC_DOVL, save ? 0x0391u : 0x0029u);
    (void)put(g.head, 0u, sizeof g.head, sc_mem(&r, D_TEXT), strlen((const char *)sc_mem(&r, D_TEXT)));
    sc_setloc(&r, 6, -1);                           /* no slot named by the caller */
    k = sc_go(&r, rc_slots, SC_DOVL, save ? 0x03DEu : 0x0076u);
    sc_end(&r);
    return k == DOSC_WAIT;
}

int pdos_slots_open(void)
{
    PdosMach *m = pdos_mn();
    PdosPort *p = m->cur;
    uint16_t font = p->font;
    const uint8_t *lines[NLINES];
    BoxAt at;
    int save = g.pending == PDOS_SLOTS_SAVE;
    int sel = 0;
    int i;
    if (g.pending == PDOS_SLOTS_NONE) {
        return 0;
    }
    fill_slots();
    /* R:0866:25B6 (O11:037D): the screen kept.  OPT-GFX-PC98-05: on the PC-98 driver for Load too, since its OVL12
       loads BASE.PIC's palette first for both (root 1358:1E78 at 1000:0018, 03B1); a port choice restores the title's
       screen and palette when the list closes, where DOS leaves its screen under the title box */
    if ((save || m->p98) && !g.saved) {
        size_t n = (size_t)m->page[0].stride * (size_t)m->page[0].h;
        g_page_n = 0u;
        if (m->page[0].px != NULL && n <= sizeof g_page) {
            memcpy(g_page, m->page[0].px, n);
            g_page_n = n;
        }
        g.dac = m->dac;
        pdos_dac_copy_range(&m->dac, &pdos_ma()->dac, 0, 255);   /* the play palette (the DOS game's screen) */
        g.saved = 1u;
    }
    p->font = PDOS_SLOTS_FONT;
    (void)draw_screen(m, save, &at);
    if (m->p98 && (g.head[0] & 0x80u) != 0u) {
        /* OPT-GFX-PC98-05: DOS's colour byte becomes the PC-98's: that of its header D:411C (NGRAPHIC
           1000:1F82..1F0C: a byte F0h..FFh sets the colour to its low four bits) */
        g.head[0] = (uint8_t)(0x80u | (PDOS_P98_MAP_DAC + (g_head98[0] & 0x0Fu)));
    }
    lines[0] = g.head;
    for (i = 0; i < PDOS_SLOTS_N; i++) {
        lines[1 + i] = g.slot[i].line;
    }
    g.box.h8 = 0u;
    g.box.disabled = 0u;
    g.box.p98 = (uint8_t)(m->p98 ? PDOS_P98W_FILE : 0u);
    (void)pdos_menubox_layout(&g.box, m, p, lines, NLINES, at.x, at.y);
    pdos_menubox_draw(m, p, &g.box, lines);                                          /* O11:0087, O11:03F5 */
    if (save && g.last[0] != '\0') {
        for (i = 0; i < PDOS_SLOTS_N; i++) {
            if (g.slot[i].name[0] != '\0' && icmp(g.slot[i].name, g.last) == 0) {
                sel = i;                                          /* O11:03C8..03DB: DGROUP:2F9A from E168 */
            }
        }
    }
    if (sel >= g.box.nitems) {
        sel = g.box.nitems - 1;
    }
    pdos_menubox_select(p, &g.box, sel);
    p->font = font;
    g.row = save ? PDOS_SLOTS_ROW_SAVE : PDOS_SLOTS_ROW_LOAD;
    g.shown = 1u;
    g.live = 1u;
    g.track = 0u;
    pdos_scene_set_ready(g.row, 1);
    pdos_compose_note_n_drawn();
    return 1;
}

static void select_row(int row)
{
    if (row < 0 || row >= g.box.nitems) {
        row = -1;                                                 /* R:1D05:0217..0233 */
    }
    pdos_menubox_select(pdos_mn()->cur, &g.box, row);
}

/* the menu's result (R:1D05:0337..0346, 0450): Load O11:009A..00D6, Save O11:0405..0411 */
static int choose(int row, char name[13])
{
    const PdosSlot *s = (row >= 0 && row < PDOS_SLOTS_N) ? &g.slot[row] : NULL;
    g.live = 0u;
    g.track = 0u;
    if (g.pending == PDOS_SLOTS_LOAD) {
        if (s == NULL || s->name[0] == '\0') {
            g.last[0] = '\0';                                     /* E168 := -1: cancelled or an empty slot */
            return PDOS_SLOTS_CANCEL;
        }
        memcpy(name, s->name, 13u);
    } else {
        if (s == NULL) {
            return PDOS_SLOTS_CANCEL;                             /* O11:0405: -1, E168 kept */
        }
        if (s->name[0] != '\0') {
            memcpy(name, s->name, 13u);                           /* overwritten, no question (O11:036A) */
        } else if (g.free_name[0] != '\0') {
            memcpy(name, g.free_name, 13u);                       /* the user's direction: the first free CIVILn */
        } else {
            pdos_diag_note(PDOS_DIAG_FILE);                       /* CIVIL0..999.SAV all exist */
            return PDOS_SLOTS_CANCEL;
        }
    }
    name[12] = '\0';
    memcpy(g.last, name, 13u);
    return PDOS_SLOTS_CHOSEN;
}

/* a key in R:1D05:0031's loop, from its dispatch or its search for a letter: the row it leads to, -1 none; *done: the
 * menu ends with it */
static int key_row(uint16_t from, uint16_t key, int *done)
{
    ScRc r;
    int sel = g.box.sel;
    *done = 0;
    if (!sc_begin(&r, NULL, NULL, 0, NULL, NULL)) {
        return sel;
    }
    sc_setloc(&r, -2, sel);
    sc_setloc(&r, -4, sel);
    sc_setloc(&r, -6, key);
    sc_setloc(&r, -8, 0);
    sc_set(&r, 0xD208u, g.box.nitems);
    sc_set(&r, 0xB276u, 0);
    memset(sc_mem(&r, 0xDC4Au), 0xFF, PDOS_MENUBOX_KEYS);
    memcpy(sc_mem(&r, 0xDC4Au), g.box.key, sizeof g.box.key);
    r.c.ax = key;
    if (sc_go(&r, rc_slots_keys, 0x1D05u, from) == DOSC_STOP) {
        sel = sc_loc(&r, -4);
        *done = sc_loc(&r, -8) != 0;
    }
    sc_end(&r);
    return sel;
}

int pdos_slots_input(const PdosSlotsIn *in, char name[13])
{
    static const uint16_t keys[] = {0u, 0x4800u, 0x5000u, 0x0Du, 0x1Bu, 0x2300u, 0x2F00u};   /* IN_UP.., as R:1D05:0AC9 */
    int done = 0;
    int row;
    if (!g.live) {
        return PDOS_SLOTS_CANCEL;
    }
    if (in == NULL || name == NULL) {
        return PDOS_SLOTS_GOING;
    }
    switch (in->kind) {
    case PDOS_SLOTS_IN_UP:
    case PDOS_SLOTS_IN_DOWN:
    case PDOS_SLOTS_IN_CHOOSE:                                    /* Return, Space */
    case PDOS_SLOTS_IN_ESCAPE:
    case PDOS_SLOTS_IN_ALT_H:                                     /* the help flag, unread by O11 */
    case PDOS_SLOTS_IN_ALT_V:                                     /* DOS's sound flag */
    case PDOS_SLOTS_IN_HOTKEY:
        row = in->kind == PDOS_SLOTS_IN_HOTKEY ? key_row(0x03FDu, in->key, &done) : key_row(0x01EBu, keys[in->kind], &done);
        if (done) {
            if (in->kind == PDOS_SLOTS_IN_ESCAPE) {
                select_row(row);                                  /* none: the program takes the bar off before the end */
            }
            return choose(row, name);
        }
        select_row(row);
        break;
    case PDOS_SLOTS_IN_PRESS:
        g.track = 1u;                                             /* R:1D05:0177..0187 */
        select_row(pdos_menubox_row(&g.box, in->x, in->y, NULL));
        break;
    case PDOS_SLOTS_IN_MOVE:
        if (g.track) {
            select_row(pdos_menubox_row(&g.box, in->x, in->y, NULL));   /* R:1D05:018A..01BF */
        }
        break;
    case PDOS_SLOTS_IN_RELEASE:
        if (!g.track) {
            break;                                                /* no press on the screen (R:1D05:003E) */
        }
        row = pdos_menubox_row(&g.box, in->x, in->y, NULL);
        select_row(row);
        if (!in->held) {
            return choose(g.box.sel, name);                       /* R:1D05:01CD..01D9, 0337..0346 */
        }
        break;
    default:
        break;
    }
    return PDOS_SLOTS_GOING;
}

void pdos_slots_close(void)
{
    g.live = 0u;
    g.track = 0u;
}

int pdos_slots_live(void)
{
    return g.live;
}

int pdos_slots_shown(void)
{
    return g.shown;
}

const PdosSlot *pdos_slots_slots(void)
{
    return g.slot;
}

const PdosMenuBox *pdos_slots_box(void)
{
    return &g.box;
}
