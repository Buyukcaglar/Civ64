/*
 * pdos_assets.c - the DOS asset store (pdos_assets.h; design ext-d1-draft-E.md E.4, E.10).
 *
 * Activation (E.4.2), all or nothing, the first failure freeing everything and being the result:
 *   1. no DOS source (host_dos_where empty): PDOS_E_NONE;
 *   2. each required file in pin order: read whole into a buffer of the pinned size, SHA-256 against
 *      the pin; CIV.EXE first, and CIV_UNP.EXE when CIV.EXE is missing (E.5.3); then a picture or palette of the
 *      active graphics mod in the original's place when it passes mod_overlay's checks (MOD-03, gmod.h);
 *   3. the program image: EXEPACK (or CIV_UNP.EXE's load module), the derived hashes, the overlays,
 *      the driver;
 *   4. every registered table resolved and validated (E.10);
 *   5. FONTS.CV and the texts;
 *   6. every picture and palette decoded, each raw buffer freed after its decode;
 *   7. the shape cut (E.9);
 *   8. PDOS_OK: from here nothing allocates, frees, reads a file or a clock.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "gmod.h"
#include "host.h"
#include "pbuilt.h"
#include "pdos_assets.h"
#include "pdos_tables.h"
#include "sha256.h"

#define MSG_MAX 768u

/* unit MACB3 (the user's direction of 2026-10-23): the program next to which the DOS files are looked for, as the
 * player sees it; the build gives it (build-mac.sh: "Civ64.app"), civ64.exe otherwise (build.cmd, unchanged) */
#ifndef CIV_PROGRAM_FILE
#define CIV_PROGRAM_FILE "civ64.exe"
#endif

/* the lookup of 2026-10-29 (docs/gamedata-record.md): the old names CivDos.zip, Civ-Dos.zip, Civ_Dos.zip and the
 * CivDos folder are not looked for any more */
static const char g_none_msg[] =
    "Civilization for DOS was not found (Civ-DOS.zip in the GameData folder beside " CIV_PROGRAM_FILE
    ", or --dos-data).";

static int g_status = PDOS_E_NONE;
static int g_failed = -1;
static int g_open;
static char g_message[MSG_MAX];
static uint32_t g_diag[PDOS_DIAG_COUNT];

static struct {
    uint8_t *raw[PDOS_F_COUNT];       /* the files kept raw (not pictures and palettes) */
    uint32_t raw_size[PDOS_F_COUNT];
    int exe_id;                       /* PDOS_F_CIV_EXE, or PDOS_F_CIV_UNP_EXE in its place */
    PdosImage img;
    PdosPic pic[PDOS_F_COUNT];
    uint8_t *px[PDOS_F_COUNT];
    PdosFontSet fonts;
    PdosLines lines[PDOS_F_COUNT];
    PdosSections sec[PDOS_F_COUNT];
    const uint8_t *tab[PDOS_T_COUNT];
    uint32_t tablen[PDOS_T_COUNT];
} g;

/* ---- diagnostics ------------------------------------------------------------------------------ */
static const char *const g_diag_names[PDOS_DIAG_COUNT] = {
    "dos_shape_uncut", "dos_shape_range", "dos_file", "dos_table", "dos_font", "dos_text",
    "dos_closed", "oob", "loop_cap", "no_memory", "shadow_full", "unexplained", "res_mismatch",
    "macro_config", "macro_full", "bracket_deep", "exit_orphan", "scene_deep", "scene_config",
    "font_unmapped", "w_over_n", "elem_full", "seq", "detached", "autocontinue",
    "adapt", "pend", "pair", "pend_cancel",
    "n_clip",                                   /* extension D5a (S4) */
    "setup_text_diff",                          /* extension D5c (B 11.5) */
    "colour_nearest", "prov_unknown"};          /* extension D6b (B 8.4, 8.5) */

/* ---- extension D5f: the counters by scene row (pdos_common.h, ruling 8) ---------------------------------------- */
typedef struct DiagRow {
    uint16_t row;
    uint32_t n[PDOS_DR_COUNT];
} DiagRow;
static DiagRow g_drow[PDOS_DIAG_ROWS];
static int g_ndrow;
static PdosDiagRowFn g_drow_fn;

void pdos_diag_set_row_fn(PdosDiagRowFn fn)
{
    g_drow_fn = fn;
}

static void row_note(int k)
{
    uint16_t row = g_drow_fn();
    int i;
    for (i = 0; i < g_ndrow && g_drow[i].row != row; i++) {
    }
    if (i == g_ndrow) {
        if (g_ndrow == PDOS_DIAG_ROWS) {
            for (i = 0; i < g_ndrow && g_drow[i].row != PDOS_DIAG_ROW_OTHER; i++) {
            }
            if (i == g_ndrow) {
                i = PDOS_DIAG_ROWS - 1;                 /* the last slot becomes "other" */
                g_drow[i].row = PDOS_DIAG_ROW_OTHER;
            }
        } else {
            memset(&g_drow[i], 0, sizeof g_drow[i]);
            g_drow[i].row = row;
            g_ndrow++;
        }
    }
    g_drow[i].n[k]++;
}

int pdos_diag_rows(void)
{
    return g_ndrow;
}

uint16_t pdos_diag_row_at(int i, uint32_t counts[PDOS_DR_COUNT])
{
    int k;
    for (k = 0; k < PDOS_DR_COUNT; k++) {
        counts[k] = i >= 0 && i < g_ndrow ? g_drow[i].n[k] : 0u;
    }
    return i >= 0 && i < g_ndrow ? g_drow[i].row : 0u;
}

const char *pdos_diag_row_name(int which)
{
    static const char *const names[PDOS_DR_COUNT] = {"unexplained", "w_over_n", "font_unmapped", "colour_nearest",
                                                     "prov_unknown"};
    return which >= 0 && which < PDOS_DR_COUNT ? names[which] : "";
}

void pdos_diag_note(int which)
{
    if (which >= 0 && which < PDOS_DIAG_COUNT) {
        g_diag[which]++;
        if (g_drow_fn != NULL) {
            if (which == PDOS_DIAG_UNEXPLAINED) {
                row_note(PDOS_DR_UNEXPLAINED);
            } else if (which == PDOS_DIAG_W_OVER_N) {
                row_note(PDOS_DR_W_OVER_N);
            } else if (which == PDOS_DIAG_FONT_UNMAPPED) {
                row_note(PDOS_DR_FONT_UNMAPPED);
            } else if (which == PDOS_DIAG_COLOUR_NEAREST) {
                row_note(PDOS_DR_COLOUR_NEAREST);       /* D6b's (8.4) */
            } else if (which == PDOS_DIAG_PROV_UNKNOWN) {
                row_note(PDOS_DR_PROV_UNKNOWN);         /* D6b's (8.5) */
            }
        }
    }
}

void pdos_diag_add(int which, uint32_t n)
{
    if (which >= 0 && which < PDOS_DIAG_COUNT) {
        g_diag[which] += n;
    }
}

uint32_t pdos_diag_count(int which)
{
    return which >= 0 && which < PDOS_DIAG_COUNT ? g_diag[which] : 0u;
}

const char *pdos_diag_name(int which)
{
    return which >= 0 && which < PDOS_DIAG_COUNT ? g_diag_names[which] : "";
}

void pdos_diag_reset(void)
{
    memset(g_diag, 0, sizeof g_diag);
    memset(g_drow, 0, sizeof g_drow);                   /* extension D5f */
    g_ndrow = 0;
}

const char *pdos_decode_reason(int d)
{
    static const char *const reasons[PDOS_D_COUNT] = {
        "decoded", "it is truncated", "an MZ header", "its EXEPACK data", "a picture chunk",
        "a picture size", "an LZW code", "the font layout", "a text record", "the shape cut"};
    return d >= 0 && d < PDOS_D_COUNT ? reasons[d] : "an unknown error";
}

/* ---- messages (E.4.3) ------------------------------------------------------------------------- */
static void cat(const char *s)
{
    size_t n = strlen(g_message), k = strlen(s);
    if (n + k >= MSG_MAX) {
        k = MSG_MAX - 1u - n;
    }
    memcpy(g_message + n, s, k);
    g_message[n + k] = '\0';
}

static void release(void)
{
    int i;
    pdos_shapes_close();
    for (i = 0; i < PDOS_F_COUNT; i++) {
        host_free(g.raw[i]);
        host_free(g.px[i]);
        pdos_lines_free(&g.lines[i]);
        pdos_sections_free(&g.sec[i]);
    }
    pdos_root_free(&g.img.root);
    memset(&g, 0, sizeof g);
}

static int fail(int status, int file_id, const char *detail)
{
    const char *where = host_dos_where();
    const char *name = file_id >= 0 && file_id < PDOS_F_COUNT ? pdos_pins[file_id].name : "?";
    release();
    g_status = status;
    g_failed = status == PDOS_E_NONE ? -1 : file_id;
    g_message[0] = '\0';
    if (where == NULL) {
        where = "";
    }
    switch (status) {
    case PDOS_E_NONE:
        cat(g_none_msg);
        break;
    case PDOS_E_BUILD:
        cat("This copy of civ64 was built without the DOS edition, so it has no DOS graphics.");
        break;
    case PDOS_E_MISSING:
        cat("The DOS graphics profile needs ");
        cat(name);
        cat(", which ");
        cat(where);
        cat(" does not hold.");
        break;
    case PDOS_E_SIZE:
    case PDOS_E_HASH:
        cat(name);
        cat(" in ");
        cat(where);
        cat(" is not the file civ64 knows (its size or SHA-256 differs).");
        break;
    case PDOS_E_READ:
        cat(name);
        cat(" in ");
        cat(where);
        cat(" cannot be read.");
        break;
    case PDOS_E_FORMAT:
        cat(name);
        cat(" in ");
        cat(where);
        cat(" cannot be decoded (");
        cat(detail);
        cat(").");
        break;
    default:                                   /* PDOS_E_REGISTRY: detail is "ID (reason)" */
        cat(name);
        cat(" in ");
        cat(where);
        cat(" does not hold the data table ");
        cat(detail);
        cat(".");
        break;
    }
    return status;
}

/* ---- activation --------------------------------------------------------------------------------- */
/* MOD-03 (docs/graphics-mods-record.md; plan D2): the active graphics mod's file for picture or palette pin id, in
 * place of the pinned original just read (g.raw[id]), when it decodes within the decoder's limits (pdos_pic.h) with
 * the original's geometry: a palette for a palette, the same width, height and pixel depth for a picture (so the
 * shape pages stay exactly 320 x 200 and TORCH.PIC its cut's size).  Otherwise the original stays, with a note.
 * Without an active mod (gmod_dos_file NULL) nothing is read or decoded. */
static void mod_overlay(int id)
{
    const PdosPin *p = &pdos_pins[id];
    const uint8_t *mod;
    uint32_t n = 0u;
    uint8_t *scratch;
    PdosPic a, b;
    int ra, rb;
    if ((p->kind != PDOS_K_PIC && p->kind != PDOS_K_PAL) || (mod = gmod_dos_file(id, &n)) == NULL) {
        return;
    }
    scratch = (uint8_t *)host_alloc(PDOS_PIC_MAX_PX);
    ra = pdos_pic_decode(g.raw[id], g.raw_size[id], &a, scratch);
    rb = pdos_pic_decode(mod, n, &b, scratch);
    host_free(scratch);
    if (rb != PDOS_D_OK) {
        gmod_note("The mod's ", p->name, " cannot be decoded; the original is used.");
    } else if (ra != PDOS_D_OK || a.w != b.w || a.h != b.h || a.x1 != b.x1 || (a.px == NULL) != (b.px == NULL)) {
        gmod_note("The mod's ", p->name, " does not have the original's size or kind; the original is used.");
    } else {
        host_free(g.raw[id]);
        g.raw[id] = (uint8_t *)host_alloc(n);
        memcpy(g.raw[id], mod, n);
        g.raw_size[id] = n;
    }
}

static int read_pinned(int id)
{
    const PdosPin *p = &pdos_pins[id];
    uint8_t *buf = (uint8_t *)host_alloc(p->size != 0u ? p->size : 1u);
    char hex[65];
    int r = host_dos_read(p->name, buf, p->size);
    if (r == HOST_DOS_OK) {
        sha256_hex(buf, p->size, hex);
        if (memcmp(hex, p->sha256, 64u) == 0) {
            g.raw[id] = buf;
            g.raw_size[id] = p->size;
            mod_overlay(id);                   /* MOD-03: after the original's own checks, as before */
            return PDOS_OK;
        }
    }
    host_free(buf);
    switch (r) {
    case HOST_DOS_OK:
        return PDOS_E_HASH;
    case HOST_DOS_NONE:
        return PDOS_E_NONE;
    case HOST_DOS_MISSING:
        return PDOS_E_MISSING;
    case HOST_DOS_SIZE:
        return PDOS_E_SIZE;
    default:
        return PDOS_E_READ;
    }
}

static int same_hash(const Sha256 *c0, const PdosPin *pin, uint32_t size)
{
    Sha256 c = *c0;
    uint8_t d[32];
    char hex[65];
    static const char digits[] = "0123456789abcdef";
    int i;
    sha256_final(&c, d);
    for (i = 0; i < 32; i++) {
        hex[2 * i] = digits[d[i] >> 4];
        hex[2 * i + 1] = digits[d[i] & 15u];
    }
    hex[64] = '\0';
    return size == pin->size && memcmp(hex, pin->sha256, 64u) == 0;
}

static int open_image(void)
{
    const uint8_t *exe = g.raw[g.exe_id];
    uint32_t n = g.raw_size[g.exe_id], i;
    Sha256 c;
    PdosMz mz;
    int r;
    r = g.exe_id == PDOS_F_CIV_EXE ? pdos_exepack(exe, n, &g.img.root)
                                   : pdos_unpacked(exe, n, &g.img.root);
    if (r != PDOS_D_OK) {
        return fail(PDOS_E_FORMAT, g.exe_id, pdos_decode_reason(r));
    }
    sha256_init(&c);
    sha256_update(&c, g.img.root.image, g.img.root.size);
    if (!same_hash(&c, &pdos_derived_root, g.img.root.size)) {
        return fail(PDOS_E_FORMAT, g.exe_id, "the unpacked image is not CIV_UNP.EXE's");
    }
    sha256_init(&c);
    for (i = 0u; i < g.img.root.nreloc; i++) {
        uint8_t b[4];
        b[0] = (uint8_t)(g.img.root.pairs[2u * i] & 0xFFu);
        b[1] = (uint8_t)(g.img.root.pairs[2u * i] >> 8);
        b[2] = (uint8_t)(g.img.root.pairs[2u * i + 1u] & 0xFFu);
        b[3] = (uint8_t)(g.img.root.pairs[2u * i + 1u] >> 8);
        sha256_update(&c, b, 4u);
    }
    if (!same_hash(&c, &pdos_derived_reloc, 4u * g.img.root.nreloc)) {
        return fail(PDOS_E_FORMAT, g.exe_id, "the relocations are not CIV_UNP.EXE's");
    }
    r = pdos_overlays(exe, n, g.img.root.file_end, g.img.ovl);
    if (r != PDOS_D_OK) {
        return fail(PDOS_E_FORMAT, g.exe_id, "its overlays");
    }
    g.img.exe = exe;
    g.img.exe_size = n;
    r = pdos_mz_parse(g.raw[PDOS_F_MGRAPHIC_EXE], g.raw_size[PDOS_F_MGRAPHIC_EXE], 0u, &mz);
    if (r != PDOS_D_OK) {
        return fail(PDOS_E_FORMAT, PDOS_F_MGRAPHIC_EXE, pdos_decode_reason(r));
    }
    g.img.drv_mz = mz;
    g.img.drv = g.raw[PDOS_F_MGRAPHIC_EXE] + mz.header;
    g.img.drv_size = mz.image_end - mz.header;
    return PDOS_OK;
}

static int open_tables(void)
{
    int t;
    for (t = 0; t < PDOS_T_COUNT; t++) {
        const char *reason;
        if (!pdos_table_resolve(&pdos_tables[t], &g.img, &g.tab[t], &g.tablen[t], &reason)) {
            char detail[160];
            detail[0] = '\0';
            strncat(detail, pdos_tables[t].id, 64u);
            strcat(detail, " (");
            strncat(detail, reason, 80u);
            strcat(detail, ")");
            return fail(PDOS_E_REGISTRY, g.exe_id, detail);
        }
    }
    return PDOS_OK;
}

static int open_fonts_texts(void)
{
    int i, r;
    r = pdos_font_parse(g.raw[PDOS_F_FONTS_CV], g.raw_size[PDOS_F_FONTS_CV], &g.fonts);
    if (r != PDOS_D_OK) {
        return fail(PDOS_E_FORMAT, PDOS_F_FONTS_CV, pdos_decode_reason(r));
    }
    for (i = 0; i < PDOS_F_COUNT; i++) {
        if (g.raw[i] == NULL) {
            continue;
        }
        if (pdos_pins[i].kind == PDOS_K_LINES) {
            r = pdos_lines_parse(g.raw[i], g.raw_size[i], &g.lines[i]);
        } else if (pdos_pins[i].kind == PDOS_K_SECTIONS) {
            r = pdos_sections_parse(g.raw[i], g.raw_size[i], &g.sec[i]);
        } else {
            continue;
        }
        if (r != PDOS_D_OK) {
            return fail(PDOS_E_FORMAT, i, pdos_decode_reason(r));
        }
    }
    return PDOS_OK;
}

static int open_pictures(void)
{
    uint8_t *scratch = (uint8_t *)host_alloc(PDOS_PIC_MAX_PX);
    int i;
    for (i = 0; i < PDOS_F_COUNT; i++) {
        int r;
        if (g.raw[i] == NULL || (pdos_pins[i].kind != PDOS_K_PIC && pdos_pins[i].kind != PDOS_K_PAL)) {
            continue;
        }
        r = pdos_pic_decode(g.raw[i], g.raw_size[i], &g.pic[i], scratch);
        if (r != PDOS_D_OK) {
            host_free(scratch);
            return fail(PDOS_E_FORMAT, i, pdos_decode_reason(r));
        }
        if (g.pic[i].px != NULL) {
            size_t n = (size_t)g.pic[i].w * g.pic[i].h;
            g.px[i] = (uint8_t *)host_alloc(n);
            memcpy(g.px[i], scratch, n);
            g.pic[i].px = g.px[i];
        }
        host_free(g.raw[i]);                   /* keep only decoded data (E.4.2 step 6) */
        g.raw[i] = NULL;
        g.raw_size[i] = 0u;
    }
    host_free(scratch);
    return PDOS_OK;
}

static const int src_id[PDOS_SRC_COUNT] = {PDOS_F_SP299_PIC, PDOS_F_TER257_PIC, PDOS_F_SP257_PIC,
                                          PDOS_F_SPRITES_PIC, PDOS_F_TORCH_PIC};

static void shape_args(const PdosPic *src[PDOS_SRC_COUNT], uint16_t main_colour[8], uint16_t second_colour[8])
{
    int i;
    for (i = 0; i < PDOS_SRC_COUNT; i++) {
        src[i] = &g.pic[src_id[i]];
    }
    for (i = 0; i < 8; i++) {
        main_colour[i] = pdos_le16(g.tab[PDOS_T_CIV_MAIN_COLOUR] + 2 * i);
        second_colour[i] = pdos_le16(g.tab[PDOS_T_CIV_SECOND_COLOUR] + 2 * i);
    }
}

/* MODERN-52 (pdos_assets.h) */
int pdos_assets_shape_args(const PdosPic *src[PDOS_SRC_COUNT], uint16_t main_colour[8], uint16_t second_colour[8])
{
    if (g_status != PDOS_OK) {
        return -1;
    }
    shape_args(src, main_colour, second_colour);
    return 0;
}

static int open_shapes(void)
{
    const PdosPic *src[PDOS_SRC_COUNT];
    uint16_t main_colour[8], second_colour[8];
    uint32_t bad = 0u, ncuts;
    const PdosCut *cuts = pdos_shapes_table(&ncuts);
    int r;
    shape_args(src, main_colour, second_colour);
    r = pdos_shapes_open(src, main_colour, second_colour, &bad);
    if (r == PDOS_D_OK) {
        cuts = pdos_shapes_table_ega(&ncuts);      /* OPT-GFX-EGA-04: the EGA path's set from the same pictures */
        r = pdos_shapes_open_ega(src, main_colour, second_colour, &bad);
    }
    if (r != PDOS_D_OK) {
        int id = PDOS_F_SP257_PIC;
        if (bad < ncuts && cuts[bad].kind != PDOS_CUT_COPY && cuts[bad].source < PDOS_SRC_COUNT) {
            id = src_id[cuts[bad].source];
        }
        return fail(PDOS_E_FORMAT, id, pdos_decode_reason(r));
    }
    return PDOS_OK;
}

int pdos_assets_open(void)
{
    const char *where;
    int i, st;
    pdos_assets_close();
    where = host_dos_where();
    if (where == NULL || where[0] == '\0') {
        return fail(PDOS_E_NONE, -1, NULL);
    }
    if ((pbuilt_editions() & PBUILT_DOS) == 0u) {
        return fail(PDOS_E_BUILD, -1, NULL);          /* the published source, built without the DOS edition */
    }
    g.exe_id = PDOS_F_CIV_EXE;
    for (i = 0; i < PDOS_F_COUNT; i++) {
        if (pdos_pins[i].use != PDOS_USE_REQ) {
            continue;
        }
        st = read_pinned(i);
        if (st == PDOS_E_MISSING && i == PDOS_F_CIV_EXE) {
            int alt = read_pinned(PDOS_F_CIV_UNP_EXE);   /* E.5.3 */
            if (alt == PDOS_OK) {
                g.exe_id = PDOS_F_CIV_UNP_EXE;
                continue;
            }
            if (alt != PDOS_E_MISSING) {
                return fail(alt, PDOS_F_CIV_UNP_EXE, NULL);
            }
        }
        if (st != PDOS_OK) {
            return fail(st, i, NULL);
        }
    }
    if ((st = open_image()) != PDOS_OK || (st = open_tables()) != PDOS_OK ||
        (st = open_fonts_texts()) != PDOS_OK || (st = open_pictures()) != PDOS_OK ||
        (st = open_shapes()) != PDOS_OK) {
        return st;
    }
    g_status = PDOS_OK;
    g_failed = -1;
    g_message[0] = '\0';
    g_open = 1;
    return PDOS_OK;
}

int pdos_assets_status(void)
{
    return g_status;
}

const char *pdos_assets_message(void)
{
    return g_status == PDOS_E_NONE ? g_none_msg : g_message;
}

int pdos_assets_failed_file(void)
{
    return g_failed;
}

void pdos_assets_close(void)
{
    release();
    g_open = 0;
    g_status = PDOS_E_NONE;
    g_failed = -1;
    g_message[0] = '\0';
}

/* ---- accessors -------------------------------------------------------------------------------- */
static int valid_id(int id)
{
    if (!g_open) {
        pdos_diag_note(PDOS_DIAG_CLOSED);
        return 0;
    }
    if (id < 0 || id >= PDOS_F_COUNT) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return 0;
    }
    return 1;
}

static int ascii_ieq(const char *a, const char *b)
{
    for (;; a++, b++) {
        char x = (*a >= 'a' && *a <= 'z') ? (char)(*a - 32) : *a;
        char y = (*b >= 'a' && *b <= 'z') ? (char)(*b - 32) : *b;
        if (x != y) {
            return 0;
        }
        if (x == '\0') {
            return 1;
        }
    }
}

int pdos_file_id(const char *name)
{
    int i;
    for (i = 0; name != NULL && i < PDOS_F_COUNT; i++) {
        if (ascii_ieq(pdos_pins[i].name, name)) {
            return i;
        }
    }
    pdos_diag_note(PDOS_DIAG_FILE);
    return -1;
}

const uint8_t *pdos_file(int file_id, uint32_t *len)
{
    *len = 0u;
    if (!valid_id(file_id)) {
        return NULL;
    }
    *len = g.raw_size[file_id];
    return g.raw[file_id];
}

const PdosPic *pdos_pic(int file_id)
{
    if (!valid_id(file_id)) {
        return NULL;
    }
    if (pdos_pins[file_id].kind != PDOS_K_PIC && pdos_pins[file_id].kind != PDOS_K_PAL) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return NULL;
    }
    return &g.pic[file_id];
}

/* OPT-GFX-PC98-03: the file id of a picture pdos_pic returned; -1 for any other */
int pdos_pic_file_id(const PdosPic *pic)
{
    int i;
    for (i = 0; pic != NULL && i < PDOS_F_COUNT; i++) {
        if (pic == &g.pic[i]) {
            return i;
        }
    }
    return -1;
}

int pdos_font_count(void)
{
    return g_open ? g.fonts.count : 0;
}

const PdosFont *pdos_font(int n)
{
    const PdosFont *f = g_open ? pdos_fontset_font(&g.fonts, n) : NULL;
    if (f == NULL) {
        pdos_diag_note(g_open ? PDOS_DIAG_FONT : PDOS_DIAG_CLOSED);
    }
    return f;
}

uint16_t pdos_font_row(int n, int code, int row)
{
    const PdosFont *f = pdos_font(n);
    if (f == NULL) {
        return 0u;
    }
    if (code < f->first || code > f->last || row < 0 || row >= (int)f->height + (int)f->extra) {
        pdos_diag_note(PDOS_DIAG_FONT);
        return 0u;
    }
    return pdos_fontset_row(&g.fonts, n, code, row);
}

int16_t pdos_font_advance(int n, int code)
{
    if (!g_open) {
        pdos_diag_note(PDOS_DIAG_CLOSED);
        return 0;
    }
    return pdos_fontset_advance(&g.fonts, n, code);     /* G#4's own 0 for invalid arguments */
}

uint8_t pdos_font_line_height(int n)
{
    if (!g_open) {
        pdos_diag_note(PDOS_DIAG_CLOSED);
        return 0u;
    }
    return pdos_fontset_line_height(&g.fonts, n);
}

uint32_t pdos_text_count(int file_id)
{
    if (!valid_id(file_id)) {
        return 0u;
    }
    if (pdos_pins[file_id].kind != PDOS_K_LINES) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return 0u;
    }
    return g.lines[file_id].count;
}

const uint8_t *pdos_text_line(int file_id, uint32_t i, uint32_t *len)
{
    *len = 0u;
    if (!valid_id(file_id)) {
        return NULL;
    }
    if (pdos_pins[file_id].kind != PDOS_K_LINES) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return NULL;
    }
    if (i >= g.lines[file_id].count) {
        pdos_diag_note(PDOS_DIAG_TEXT);
        return NULL;
    }
    *len = g.lines[file_id].rec[i].len;
    return g.lines[file_id].data + g.lines[file_id].rec[i].off;
}

int pdos_text_section(int file_id, const char *name, const uint8_t **text, uint32_t *len)
{
    if (text != NULL) {
        *text = NULL;
    }
    if (len != NULL) {
        *len = 0u;
    }
    if (!valid_id(file_id) || name == NULL) {
        return -1;
    }
    if (pdos_pins[file_id].kind != PDOS_K_SECTIONS) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return -1;
    }
    return pdos_sections_find(&g.sec[file_id], name, text, len);
}

const PdosSections *pdos_text_sections(int file_id)
{
    if (!valid_id(file_id) || pdos_pins[file_id].kind != PDOS_K_SECTIONS) {
        return NULL;
    }
    return &g.sec[file_id];
}

static int valid_table(int t)
{
    if (!g_open) {
        pdos_diag_note(PDOS_DIAG_CLOSED);
        return 0;
    }
    if (t < 0 || t >= PDOS_T_COUNT) {
        pdos_diag_note(PDOS_DIAG_TABLE);
        return 0;
    }
    return 1;
}

const uint8_t *pdos_table(int table_id, uint32_t *len)
{
    *len = 0u;
    if (!valid_table(table_id)) {
        return NULL;
    }
    *len = g.tablen[table_id];
    return g.tab[table_id];
}

uint8_t pdos_table_u8(int table_id, uint32_t i)
{
    if (!valid_table(table_id)) {
        return 0u;
    }
    if (i >= g.tablen[table_id]) {
        pdos_diag_note(PDOS_DIAG_TABLE);
        return 0u;
    }
    return g.tab[table_id][i];
}

uint16_t pdos_table_u16(int table_id, uint32_t i)
{
    const PdosTableDesc *d;
    if (!valid_table(table_id)) {
        return 0u;
    }
    d = &pdos_tables[table_id];
    if (i >= d->count || (uint64_t)d->stride * i + 2u > g.tablen[table_id]) {
        pdos_diag_note(PDOS_DIAG_TABLE);
        return 0u;
    }
    return pdos_le16(g.tab[table_id] + d->stride * i);
}

const uint8_t *pdos_table_str(int table_id, uint32_t i, uint32_t *len)
{
    const uint8_t *s;
    *len = 0u;
    if (!valid_table(table_id)) {
        return NULL;
    }
    s = pdos_table_string(&pdos_tables[table_id], &g.img, g.tab[table_id], i, len);
    if (s == NULL) {
        pdos_diag_note(PDOS_DIAG_TABLE);
    }
    return s;
}

const PdosImage *pdos_assets_image(void)
{
    return g_open ? &g.img : NULL;
}

int pdos_image_is_reloc(uint32_t linear)
{
    return g_open ? pdos_root_is_reloc(&g.img.root, linear) : 0;
}
