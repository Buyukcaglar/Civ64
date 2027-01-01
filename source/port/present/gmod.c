/*
 * gmod.c - the graphics mod (gmod.h; MOD-01..03, docs/graphics-mods-record.md).  Portable C: <stdint.h>,
 * <stddef.h>, <string.h>, host.h and the readers named in gmod.h; no C library formatting.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "bs/pbs_assets.h"
#include "dos/pdos_registry.h"
#include "gmod.h"
#include "host.h"
#include "zip.h"

#define PIC_EARTH 137                         /* 'CvPc' 137: the EARTH map data, never replaced (0.2) */
#define PIC_SHEET 200                         /* 'CvPc' 200: the 1472 x 400 sprite sheet (0.2) */

static Gmod *g_active;
static char g_notes[GMOD_NOTES];

/* ---- text without the C library's formatting -------------------------------------------------------------------- */
static void cat(char *dst, size_t n, const char *s)
{
    size_t a, k;
    if (dst == NULL || n == 0u || s == NULL) {
        return;
    }
    a = strlen(dst);
    k = strlen(s);
    if (a + k >= n) {
        k = n - 1u - a;
    }
    memcpy(dst + a, s, k);
    dst[a + k] = '\0';
}

static void say(char *err, size_t n, const char *a, const char *b, const char *c)
{
    if (err != NULL && n > 0u) {
        err[0] = '\0';
        cat(err, n, a);
        cat(err, n, b);
        cat(err, n, c);
    }
}

static void num(char *out, uint32_t v)
{
    char b[12];
    int i = 11;
    b[i] = '\0';
    do {
        b[--i] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && i > 0);
    memcpy(out, b + i, (size_t)(12 - i));
}

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

static int ascii_ieq(const char *a, const char *b)
{
    for (; lower(*a) == lower(*b); a++, b++) {
        if (*a == '\0') {
            return 1;
        }
    }
    return 0;
}

/* ---- the notes -------------------------------------------------------------------------------------------------- */
void gmod_note(const char *a, const char *b, const char *c)
{
    char s[256] = "";
    cat(s, sizeof s, a);
    cat(s, sizeof s, b);
    cat(s, sizeof s, c);
    if (strstr(g_notes, s) != NULL) {
        return;                                 /* each once (a file opened again gives the same note) */
    }
    if (g_notes[0] != '\0') {
        cat(g_notes, sizeof g_notes, " ");
    }
    cat(g_notes, sizeof g_notes, s);
}

const char *gmod_notes(void)
{
    return g_notes;
}

void gmod_notes_clear(void)
{
    g_notes[0] = '\0';
}

void gmod_notes_set(const char *text)
{
    g_notes[0] = '\0';
    cat(g_notes, sizeof g_notes, text);
}

/* ---- the files (MOD-01) ----------------------------------------------------------------------------------------- */
int gmod_kind(const char *name, int *index)
{
    static const char win[] = "civdata0.rsc";
    int i;
    *index = -1;
    if (name == NULL) {
        return GMOD_NONE;
    }
    if (strlen(name) == sizeof win - 1u && name[7] >= '0' && name[7] <= '4') {
        char t[sizeof win];
        memcpy(t, name, sizeof win);
        t[7] = '0';
        if (ascii_ieq(t, win)) {
            *index = name[7] - '0';
            return GMOD_WIN;
        }
    }
    for (i = 0; i < PDOS_F_COUNT; i++) {
        if ((pdos_pins[i].kind == PDOS_K_PIC || pdos_pins[i].kind == PDOS_K_PAL) && ascii_ieq(pdos_pins[i].name, name)) {
            *index = i;
            return GMOD_DOS;
        }
    }
    return GMOD_NONE;
}

void gmod_init(Gmod *m)
{
    memset(m, 0, sizeof *m);
}

void gmod_free(Gmod *m)
{
    int i;
    if (m == NULL) {
        return;
    }
    for (i = 0; i < m->count; i++) {
        host_free(m->files[i].data);
    }
    for (i = 0; i < GMOD_WIN_FILES; i++) {
        rsc_free(&m->map[i]);
        host_free(m->ok[i]);
    }
    memset(m, 0, sizeof *m);
}

static const GmodFile *file_of(const Gmod *m, int kind, int index)
{
    int i;
    for (i = 0; m != NULL && i < m->count; i++) {
        if (m->files[i].kind == kind && m->files[i].index == index) {
            return &m->files[i];
        }
    }
    return NULL;
}

/* the file name's last component (after '/', '\' or ':') */
static const char *base_of(const char *name)
{
    const char *b = name;
    for (; *name != '\0'; name++) {
        if (*name == '/' || *name == '\\' || *name == ':') {
            b = name + 1;
        }
    }
    return b;
}

/* takes data (host_alloc) over, freeing it on a refusal */
static int add_owned(Gmod *m, const char *name, uint8_t *data, uint32_t size, char *err, size_t n)
{
    int index, kind = gmod_kind(base_of(name), &index);
    GmodFile *f;
    if (kind == GMOD_NONE) {
        host_free(data);
        m->ignored++;
        return 0;
    }
    if (file_of(m, kind, index) != NULL) {
        host_free(data);
        say(err, n, "The mod holds more than one ", base_of(name), ", so it is not clear which one to use.");
        return -1;
    }
    if (m->count >= GMOD_MAX_FILES) {
        host_free(data);
        say(err, n, "The mod holds too many files.", "", "");
        return -1;
    }
    f = &m->files[m->count];
    memset(f, 0, sizeof *f);
    if (kind == GMOD_WIN) {
        memcpy(f->name, "civdata0.rsc", 13u);
        f->name[7] = (char)('0' + index);
    } else {
        size_t k = strlen(pdos_pins[index].name);
        memcpy(f->name, pdos_pins[index].name, k < 12u ? k + 1u : 13u);
        f->name[12] = '\0';
    }
    f->kind = kind;
    f->index = index;
    f->data = data;
    f->size = size;
    m->count++;
    return 0;
}

int gmod_add(Gmod *m, const char *name, const uint8_t *data, uint32_t size, char *err, size_t n)
{
    int index;
    uint8_t *copy;
    if (gmod_kind(base_of(name), &index) == GMOD_NONE) {
        m->ignored++;
        return 0;
    }
    if (size == 0u || size > GMOD_FILE_MAX || data == NULL) {
        say(err, n, base_of(name), " in the mod is empty or too large.", "");
        return -1;
    }
    copy = (uint8_t *)host_alloc(size);
    memcpy(copy, data, size);
    return add_owned(m, name, copy, size, err, n);
}

int gmod_add_zip(Gmod *m, const uint8_t *zip, uint32_t size, char *err, size_t n)
{
    ZipArchive z;
    char zerr[600];
    uint32_t e;
    int r = 0;
    if (zip_open(&z, zip, size, zerr, sizeof zerr) != 0) {
        say(err, n, zerr, "", "");
        return -1;
    }
    for (e = 0u; e < z.count && r == 0; e++) {
        const ZipEntry *ze = &z.entries[e];
        int index;
        uint8_t *b;
        if (ze->is_dir) {
            continue;
        }
        if (gmod_kind(base_of(ze->name), &index) == GMOD_NONE) {
            m->ignored++;                       /* never extracted */
            continue;
        }
        if (ze->usize == 0u || ze->usize > GMOD_FILE_MAX) {
            say(err, n, base_of(ze->name), " in the mod is empty or too large.", "");
            r = -1;
            break;
        }
        b = (uint8_t *)host_alloc(ze->usize);
        if (zip_extract(&z, e, b, zerr, sizeof zerr) != 0) {
            host_free(b);
            say(err, n, zerr, "", "");
            r = -1;
            break;
        }
        r = add_owned(m, ze->name, b, ze->usize, err, n);
    }
    zip_close(&z);
    return r;
}

/* ---- the CivWin part's checks (MOD-02, D1) ---------------------------------------------------------------------- */
/* why the mod's resource r may not be used, or NULL */
static const char *refusal(const RscRef *r)
{
    PbsPic pic;
    int dec, sheet;
    if (memcmp(r->type, "CvPc", 4u) != 0) {
        return NULL;
    }
    if (r->id == PIC_EARTH) {
        return " is the EARTH map, which a mod never replaces";
    }
    dec = pbs_cvpc_decode(r->data, r->len, 0u, &pic);
    if (dec != PBS_DEC_OK) {
        return " does not decode";
    }
    sheet = pic.w == 1472u && pic.h == 400u;
    pbs_pic_free(&pic);
    if (r->id == PIC_SHEET && !sheet) {
        return " is not 1472 x 400";
    }
    return NULL;
}

static void note_ref(const char *file, const RscRef *r, const char *why, const char *after)
{
    char what[40] = "";
    char id[12];
    num(id, (uint32_t)(uint16_t)r->id);
    what[0] = r->type[0];
    what[1] = r->type[1];
    what[2] = r->type[2];
    what[3] = r->type[3];
    what[4] = ' ';
    what[5] = '\0';
    cat(what, sizeof what, id);
    {
        char s[200] = "";
        cat(s, sizeof s, " of the mod's ");
        cat(s, sizeof s, file);
        cat(s, sizeof s, why);
        gmod_note(what, s, after);
    }
}

int gmod_finish(Gmod *m, char *err, size_t n)
{
    int i;
    if (m->count == 0) {
        say(err, n, "This folder or ZIP holds no graphics mod: neither CivWin files (civdata0.rsc to civdata4.rsc) ",
            "nor CivDOS pictures or palettes (the DOS game's .PIC and .PAL names).", "");
        return -1;
    }
    for (i = 0; i < GMOD_WIN_FILES; i++) {
        const GmodFile *f = file_of(m, GMOD_WIN, i);
        uint32_t k;
        rsc_free(&m->map[i]);
        host_free(m->ok[i]);
        m->ok[i] = NULL;
        m->bad[i] = 0;
        if (f == NULL) {
            continue;
        }
        if (rsc_parse(f->data, f->size, &m->map[i]) != 0) {
            m->bad[i] = 1;
            gmod_note("The mod's ", f->name, " is not a resource file the game reads; the original is used.");
            continue;
        }
        m->ok[i] = (uint8_t *)host_alloc(m->map[i].count > 0u ? m->map[i].count : 1u);
        for (k = 0u; k < m->map[i].count; k++) {
            const RscRef *r = &m->map[i].refs[k];
            const char *why;
            if (rsc_find(&m->map[i], r->type, r->id) != (int)k) {
                continue;                       /* an earlier reference of the same id: never the core's */
            }
            why = refusal(r);
            if (why != NULL) {
                note_ref(f->name, r, why, "; the original is used.");
                continue;
            }
            m->ok[i][k] = 1u;
        }
    }
    return 0;
}

void gmod_describe(const Gmod *m, char *out, size_t n)
{
    int i, kind, any;
    if (out == NULL || n == 0u) {
        return;
    }
    out[0] = '\0';
    for (kind = GMOD_WIN; kind <= GMOD_DOS; kind++) {
        any = 0;
        for (i = 0; m != NULL && i < m->count; i++) {
            if (m->files[i].kind != kind) {
                continue;
            }
            if (!any) {
                cat(out, n, out[0] != '\0' ? " " : "");
                cat(out, n, kind == GMOD_WIN ? "CivWin: " : "CivDOS: ");
            } else {
                cat(out, n, ", ");
            }
            cat(out, n, m->files[i].name);
            any = 1;
        }
        if (any) {
            cat(out, n, ".");
        }
    }
}

/* ---- the run's mod ---------------------------------------------------------------------------------------------- */
void gmod_activate(Gmod *m)
{
    if (g_active != NULL && g_active != m) {
        gmod_free(g_active);
        host_free(g_active);
    }
    g_active = m;
}

const Gmod *gmod_active(void)
{
    return g_active;
}

int gmod_rsc_index(const char *name)
{
    int index;
    if (g_active == NULL || name == NULL || base_of(name) != name || gmod_kind(name, &index) != GMOD_WIN ||
        file_of(g_active, GMOD_WIN, index) == NULL || g_active->bad[index] || g_active->ok[index] == NULL) {
        return -1;
    }
    return index;
}

typedef struct MergeCtx {
    const Gmod *m;
    int index;
} MergeCtx;

static int merge_accept(void *ctx, const RscRef *r)
{
    const MergeCtx *c = (const MergeCtx *)ctx;
    const RscMap *map = &c->m->map[c->index];
    return r >= map->refs && r < map->refs + map->count && c->m->ok[c->index][r - map->refs] != 0u;
}

static void merge_too_big(void *ctx, const RscRef *r)
{
    const MergeCtx *c = (const MergeCtx *)ctx;
    note_ref(file_of(c->m, GMOD_WIN, c->index)->name, r, " does not fit the game's resource block",
             "; the original is used.");
}

int gmod_rsc_read(int index, const char *name, GmodReadFn plain, uint8_t **out, uint32_t *n)
{
    MergeCtx ctx;
    RscMergeOps ops;
    RscMap orig;
    uint8_t *o = NULL;
    uint32_t on = 0u, got = 0u;
    int r;
    *out = NULL;
    *n = 0u;
    if (gmod_rsc_index(name) != index || index < 0 || plain == NULL) {
        return 0;
    }
    r = plain(name, NULL, 0u, &on);
    if (r == HOST_DATA_SIZE || (r == HOST_DATA_OK && on == 0u)) {
        o = (uint8_t *)host_alloc(on > 0u ? on : 1u);
        if (on > 0u && (plain(name, o, on, &got) != HOST_DATA_OK || got != on)) {
            host_free(o);
            return 0;                           /* unreadable: the host's own path reports it */
        }
    } else if (r != HOST_DATA_MISSING) {
        return 0;
    }
    memset(&orig, 0, sizeof orig);
    if (o != NULL && rsc_parse(o, on, &orig) != 0) {
        host_free(o);
        gmod_note("The original ", file_of(g_active, GMOD_WIN, index)->name,
                  " cannot be read as a resource file, so the mod's is not merged.");
        return 0;
    }
    ctx.m = g_active;
    ctx.index = index;
    ops.accept = merge_accept;
    ops.too_big = merge_too_big;
    ops.ctx = &ctx;
    r = rsc_merge(&orig, &g_active->map[index], &ops, out, n);
    if (r < 0) {
        gmod_note("The mod's ", file_of(g_active, GMOD_WIN, index)->name,
                  " and the original hold too many resources together; the original is used.");
    }
    rsc_free(&orig);
    host_free(o);
    return r > 0 ? 1 : 0;
}

/* ---- the CivDOS part (MOD-03, D2) ------------------------------------------------------------------------------- */
const uint8_t *gmod_dos_file(int pin, uint32_t *size)
{
    const GmodFile *f = g_active != NULL ? file_of(g_active, GMOD_DOS, pin) : NULL;
    *size = f != NULL ? f->size : 0u;
    return f != NULL ? f->data : NULL;
}
