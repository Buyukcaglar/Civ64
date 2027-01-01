/*
 * gdi_font.c - the raster-font engine of the Win16 emulation (portable C; prompt 5.5 "Text and
 * fonts"): AddFontResource, RemoveFontResource, EnumFontFamilies, CreateFontIndirect's face
 * matching, GetTextMetrics, GetTextExtent, TextOut and USER's DrawText.
 *
 * One engine for both builds.  It parses NE font files (FONT resources in FNT 2.0 or 3.0 format):
 * the program's civfonts.fon through AddFontResource (read from the virtual drive at run time),
 * and, for SYSTEM_FONT, the host's vgasys.fon (host_system_font).  Glyph bitmaps, advance widths
 * and the TEXTMETRIC fields come from the files.  Text is Windows-1252: each byte indexes a
 * glyph directly; a byte outside [first, last] draws the default character.
 *
 * Recorded rules (choices unless marked):
 *  - Enumeration (Q22): EnumFontFamilies(hdc, NULL, ...) calls the procedure once per face name,
 *    in face order: the system face first, then each added file's FONT resources in resource-
 *    table order (civfonts.fon: ids 200..215 (14 faces), then CIVTIMES10..CIVTIMES36).  With a
 *    family name it calls it for every face of that name.  The procedure receives a writable
 *    Win16 LOGFONT (50 bytes) and TEXTMETRIC (31 bytes) in the scratch selector, RASTER_FONTTYPE
 *    and lParam (pascal order), through the dispatch table; a 0 result stops the enumeration,
 *    whose result is the procedure's last result (0 when nothing was enumerated).
 *  - Enumerated LOGFONT: lfHeight = tmHeight, lfWidth = tmAveCharWidth, lfWeight, italic,
 *    underline, strike-out and charset from the file, lfOutPrecision OUT_STRING_PRECIS (1),
 *    lfClipPrecision CLIP_STROKE_PRECIS (2), lfQuality DRAFT_QUALITY (1), lfPitchAndFamily =
 *    family | (VARIABLE_PITCH 2 or FIXED_PITCH 1), lfFaceName.
 *  - Matching (CreateFontIndirect): the faces whose name equals lfFaceName (ignoring case); among
 *    them the cell height nearest |lfHeight| (a negative lfHeight asks for the character height
 *    cell - internal leading; 0 takes the first face of the name), ties to the smaller height; no
 *    face of that name: the system face.
 *  - TEXTMETRIC: tmDefaultChar and tmBreakChar are dfFirstChar + dfDefaultChar/dfBreakChar (the
 *    FNT fields are relative to the first character, platform fact (inferred), FNT format);
 *    tmOverhang 0; tmDigitizedAspectX/Y = dfHorizRes/dfVertRes.
 *  - TextOut: TA_LEFT/TA_RIGHT/TA_CENTER and TA_TOP/TA_BOTTOM/TA_BASELINE; TA_UPDATECP draws at
 *    the current position and moves it by the advance (left: +width, right: -width, centre: no
 *    move).  OPAQUE fills the text cell (advance x font height) with the background colour,
 *    TRANSPARENT leaves it.  A negative count draws nothing (H29, Q11) and GetTextExtent of a
 *    negative count measures nothing: no byte outside the string is read.
 *  - DrawText: n = -1 measures the string to its terminator.  DT_SINGLELINE lays out one line
 *    with DT_LEFT/DT_CENTER/DT_RIGHT and DT_TOP/DT_VCENTER/DT_BOTTOM; otherwise lines break at
 *    CR, LF and CR LF, top-aligned (DT_VCENTER needs DT_SINGLELINE).  Text is clipped to the
 *    rectangle unless DT_NOCLIP.  Unless DT_NOPREFIX, '&' is removed and underlines the next
 *    character (a 1-pixel row at the ascent, the row below the baseline), "&&" draws '&'.
 *    DT_CALCRECT sets the rectangle's right and bottom without drawing.  The result is the
 *    height of the text.
 *
 * Provenance face ids (MODERN-02a, docs/modern-provenance-design.md 3 GLYPH; prov.h).  GLYPH's 6-bit
 * face field is a small id given to each face when it is added, kept in the face (so RemoveFontResource's
 * compaction of the face table does not change it) and never reused until w16_font_reset: 0 the system
 * font's face (vgasys.fon; 0 stays reserved when there is none), then 1, 2, ... for the faces of the
 * files AddFontResource adds, in the order they are added (civ64: civfonts.fon's FONT resources in
 * resource-table order, ids 200..215 then CIVTIMES10..CIVTIMES36, so the ids are the same in every run);
 * 63 is the chrome's Chicago (W16_FONT_CHROME).  A face added when 62 ids are taken has none (0xFF) and
 * its glyph pixels record NONE.  w16_font_prov_face gives a face index's id.
 */
#include <string.h>

#include "civ_dispatch.h"
#include "dos.h"
#include "host.h"
#include "prov.h"
#include "queue.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define MAX_FILES 8
#define MAX_FACES 64
#define RASTER_FONTTYPE 1

typedef struct Face {
    const uint8_t *fnt;         /* the FNT resource (host copy owned by its file) */
    uint32_t len;
    int file;                   /* index into g_files, -1 for the system font */
    char name[32];
    uint16_t version;
    uint16_t points, vres, hres, ascent, int_lead, ext_lead, weight;
    uint8_t italic, underline, strike, charset, pitch_family;
    uint16_t pix_width, pix_height, avg_width, max_width;
    uint8_t first, last, dflt, brk;
    uint32_t table;             /* offset of the character table */
    uint32_t entry;             /* bytes per character-table entry: 4 (2.0) or 6 (3.0) */
    uint16_t res_id;            /* the FONT resource's id in its file (0x8000 cleared) */
    uint8_t prov_face;          /* MODERN-02a: GLYPH's face id (header "Provenance face ids") */
} Face;

typedef struct FontFile {
    int used;
    char name[16];              /* canonical 8.3 name */
    uint8_t *data;
    uint32_t size;
    int refs;
} FontFile;

static Face g_faces[MAX_FACES];
static int g_nfaces;
static FontFile g_files[MAX_FILES];
static int g_system_face = -1;
static Face g_chrome;           /* W16_FONT_CHROME: the System 7 chrome's Chicago (w16_chicago.c) */
static int g_chrome_ok;
static int g_prov_face_next;    /* MODERN-02a: the next added face's provenance id */

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int lower(int c)
{
    return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}

static int name_eq(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (lower((unsigned char)*a) != lower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == *b;
}

/* parse one FNT resource into *f; returns 0 */
static int parse_face(Face *f, const uint8_t *fnt, uint32_t len, int file)
{
    uint32_t faceoff;
    uint32_t i;
    if (len < 0x76u) {
        return -1;
    }
    memset(f, 0, sizeof *f);
    f->fnt = fnt;
    f->len = len;
    f->file = file;
    f->version = rd16(fnt);
    if (f->version != 0x0200u && f->version != 0x0300u) {
        return -1;
    }
    if (rd16(fnt + 0x42) & 1u) {
        return -1;              /* vector font */
    }
    f->points = rd16(fnt + 0x44);
    f->vres = rd16(fnt + 0x46);
    f->hres = rd16(fnt + 0x48);
    f->ascent = rd16(fnt + 0x4A);
    f->int_lead = rd16(fnt + 0x4C);
    f->ext_lead = rd16(fnt + 0x4E);
    f->italic = fnt[0x50];
    f->underline = fnt[0x51];
    f->strike = fnt[0x52];
    f->weight = rd16(fnt + 0x53);
    f->charset = fnt[0x55];
    f->pix_width = rd16(fnt + 0x56);
    f->pix_height = rd16(fnt + 0x58);
    f->pitch_family = fnt[0x5A];
    f->avg_width = rd16(fnt + 0x5B);
    f->max_width = rd16(fnt + 0x5D);
    f->first = fnt[0x5F];
    f->last = fnt[0x60];
    f->dflt = fnt[0x61];
    f->brk = fnt[0x62];
    faceoff = rd32(fnt + 0x69);
    f->table = f->version == 0x0200u ? 0x76u : 0x94u;
    f->entry = f->version == 0x0200u ? 4u : 6u;
    if (f->last < f->first ||
        f->table + f->entry * ((uint32_t)(f->last - f->first) + 2u) > len) {
        return -1;
    }
    for (i = 0; i < sizeof f->name - 1u && faceoff + i < len && fnt[faceoff + i] != 0u; i++) {
        f->name[i] = (char)fnt[faceoff + i];
    }
    f->name[i] = '\0';
    return 0;
}

/* parse one FNT resource into a new face; returns 0 */
static int add_face(const uint8_t *fnt, uint32_t len, int file)
{
    if (g_nfaces == MAX_FACES || parse_face(&g_faces[g_nfaces], fnt, len, file) != 0) {
        return -1;
    }
    /* MODERN-02a: ids in the order faces are added, never reused within a reset; 63 is the chrome's */
    if (g_prov_face_next < W16_PROV_FACE_CHROME) {
        g_faces[g_nfaces].prov_face = (uint8_t)g_prov_face_next++;
    } else {
        g_faces[g_nfaces].prov_face = (uint8_t)W16_PROV_FACE_NONE;
    }
    g_nfaces++;
    return 0;
}

/* the FONT resources of an NE font file, in resource-table order; returns the faces added */
static int add_ne_fonts(const uint8_t *d, uint32_t size, int file)
{
    uint32_t ne;
    uint32_t rsrc;
    uint32_t o;
    uint16_t shift;
    int added = 0;
    if (size < 0x40u) {
        return 0;
    }
    ne = rd32(d + 0x3C);
    if (ne + 0x40u > size || d[ne] != 'N' || d[ne + 1u] != 'E') {
        return 0;
    }
    rsrc = ne + rd16(d + ne + 0x24u);
    if (rsrc + 2u > size) {
        return 0;
    }
    shift = rd16(d + rsrc);
    o = rsrc + 2u;
    while (o + 8u <= size) {
        uint16_t tid = rd16(d + o);
        uint16_t cnt;
        uint16_t k;
        if (tid == 0u) {
            break;
        }
        cnt = rd16(d + o + 2u);
        o += 8u;
        for (k = 0; k < cnt && o + 12u <= size; k++) {
            uint32_t off = (uint32_t)rd16(d + o) << shift;
            uint32_t len = (uint32_t)rd16(d + o + 2u) << shift;
            if (tid == 0x8008u && off + len <= size && add_face(d + off, len, file) == 0) {
                g_faces[g_nfaces - 1].res_id = (uint16_t)(rd16(d + o + 6u) & 0x7FFFu);
                added++;
            }
            o += 12u;
        }
    }
    return added;
}

void w16_font_reset(void)
{
    int i;
    const uint8_t *sys;
    uint32_t sys_size = 0;
    for (i = 0; i < MAX_FILES; i++) {
        if (g_files[i].data != NULL) {
            host_free(g_files[i].data);
        }
    }
    memset(g_files, 0, sizeof g_files);
    memset(g_faces, 0, sizeof g_faces);
    g_nfaces = 0;
    g_system_face = -1;
    g_prov_face_next = 0;
    sys = host_system_font(&sys_size);
    if (sys != NULL && add_ne_fonts(sys, sys_size, -1) > 0) {
        g_system_face = 0;
    } else {
        host_log("w16: no system font (vgasys.fon); SYSTEM_FONT text uses the first added face");
    }
    if (g_prov_face_next < 1) {
        g_prov_face_next = 1;                 /* MODERN-02a: id 0 stays the system font's */
    }
    /* the chrome's own face: outside the game's enumeration and matching */
    g_chrome_ok = parse_face(&g_chrome, w16_chicago_fnt, w16_chicago_fnt_size, -1) == 0;
    g_chrome.prov_face = (uint8_t)W16_PROV_FACE_CHROME;
}

int w16_font_system_face(void)
{
    return g_system_face;
}

/* ---- AddFontResource / RemoveFontResource ------------------------------------------------- */

int16_t w16_AddFontResource(vptr_t lpszFilename)
{
    char name[16];
    int fid;
    int32_t size;
    int i;
    int slot = -1;
    int before;
    FontFile *ff;
    if (VM_SEL(lpszFilename) == 0u) {
        return 0;               /* a module handle in the low word: the program passes a name */
    }
    if (dos_canonical(lpszFilename, name, sizeof name) != 0) {
        return 0;
    }
    for (i = 0; i < MAX_FILES; i++) {
        if (g_files[i].used && strcmp(g_files[i].name, name) == 0) {
            int n = 0;
            int k;
            g_files[i].refs++;
            for (k = 0; k < g_nfaces; k++) {
                n += g_faces[k].file == i;
            }
            return (int16_t)n;
        }
        if (!g_files[i].used && slot < 0) {
            slot = i;
        }
    }
    if (slot < 0) {
        return 0;
    }
    fid = host_file_open(name, HOST_OPEN_READ, 0, 0);
    if (fid < 0) {
        return 0;
    }
    size = host_file_size(fid);
    ff = &g_files[slot];
    if (size <= 0) {
        (void)host_file_close(fid);
        return 0;
    }
    ff->data = (uint8_t *)host_alloc((size_t)size);
    if (host_file_read(fid, ff->data, (uint32_t)size) != size) {
        (void)host_file_close(fid);
        host_free(ff->data);
        ff->data = NULL;
        return 0;
    }
    (void)host_file_close(fid);
    ff->size = (uint32_t)size;
    before = g_nfaces;
    if (add_ne_fonts(ff->data, ff->size, slot) == 0) {
        host_free(ff->data);
        ff->data = NULL;
        return 0;
    }
    ff->used = 1;
    ff->refs = 1;
    strncpy(ff->name, name, sizeof ff->name - 1u);
    return (int16_t)(g_nfaces - before);
}

int16_t w16_RemoveFontResource(vptr_t lpszFile)
{
    char name[16];
    int i;
    if (VM_SEL(lpszFile) == 0u || dos_canonical(lpszFile, name, sizeof name) != 0) {
        return 0;
    }
    for (i = 0; i < MAX_FILES; i++) {
        if (g_files[i].used && strcmp(g_files[i].name, name) == 0) {
            int k;
            int j = 0;
            if (--g_files[i].refs > 0) {
                return 1;
            }
            /* drop the file's faces; fonts created from them keep their face index until a
             * later match (the program removes the file only at shutdown, 1008:0569) */
            for (k = 0; k < g_nfaces; k++) {
                if (g_faces[k].file != i) {
                    g_faces[j++] = g_faces[k];
                }
            }
            g_nfaces = j;
            if (g_system_face >= g_nfaces) {
                g_system_face = -1;
            }
            host_free(g_files[i].data);
            memset(&g_files[i], 0, sizeof g_files[i]);
            return 1;
        }
    }
    return 0;
}

/* ---- metrics ---------------------------------------------------------------------------------- */

static const Face *face(int i)
{
    if (i == W16_FONT_CHROME && g_chrome_ok) {
        return &g_chrome;
    }
    if (i < 0 || i >= g_nfaces) {
        i = g_system_face >= 0 ? g_system_face : 0;
    }
    if (i >= g_nfaces) {
        return NULL;
    }
    return &g_faces[i];
}

/* the character whose glyph draws c: c, or the default character for a byte outside [first, last] */
static uint8_t glyph_char(const Face *f, uint8_t c)
{
    if (c < f->first || c > f->last) {
        c = (uint8_t)(f->first + f->dflt);
        if (c < f->first || c > f->last) {
            c = f->first;
        }
    }
    return c;
}

static void glyph(const Face *f, uint8_t c, uint32_t *width, uint32_t *offset)
{
    uint32_t idx;
    const uint8_t *e;
    c = glyph_char(f, c);
    idx = (uint32_t)(c - f->first);
    e = f->fnt + f->table + f->entry * idx;
    *width = rd16(e);
    *offset = f->entry == 4u ? rd16(e + 2) : rd32(e + 2);
}

int32_t w16_font_width(int fi, const uint8_t *s, int n)
{
    const Face *f = face(fi);
    int32_t w = 0;
    int i;
    if (f == NULL) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        uint32_t cw;
        uint32_t off;
        glyph(f, s[i], &cw, &off);
        w += (int32_t)cw;
    }
    return w;
}

int16_t w16_font_height(int fi)
{
    const Face *f = face(fi);
    return f != NULL ? (int16_t)f->pix_height : 0;
}

uint16_t w16_font_res_id(int fi)
{
    const Face *f = face(fi);
    return f != NULL ? f->res_id : 0u;
}

int w16_font_prov_face(int fi)
{
    const Face *f = face(fi);
    return f != NULL ? (int)f->prov_face : W16_PROV_FACE_NONE;
}

int16_t w16_font_ascent(int fi)
{
    const Face *f = face(fi);
    return f != NULL ? (int16_t)f->ascent : 0;
}

int w16_font_prov_cell(uint32_t pface, uint8_t ch, int32_t *cw, int32_t *height, int32_t *ascent, uint16_t *res_id)
{
    const Face *f = NULL;
    uint32_t w;
    uint32_t off;
    int i;
    if (pface == W16_PROV_FACE_CHROME) {
        f = g_chrome_ok ? &g_chrome : NULL;
    }
    for (i = 0; f == NULL && i < g_nfaces; i++) {
        if (g_faces[i].prov_face == pface) {
            f = &g_faces[i];
        }
    }
    if (f == NULL) {
        return 0;
    }
    glyph(f, ch, &w, &off);
    *cw = (int32_t)w;
    *height = (int32_t)f->pix_height;
    *ascent = (int32_t)f->ascent;
    *res_id = f->res_id;
    return 1;
}

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

void w16_font_textmetric(int fi, uint8_t out[31])
{
    const Face *f = face(fi);
    memset(out, 0, 31u);
    if (f == NULL) {
        return;
    }
    put16(out + 0, f->pix_height);
    put16(out + 2, f->ascent);
    put16(out + 4, (uint32_t)(f->pix_height - f->ascent));
    put16(out + 6, f->int_lead);
    put16(out + 8, f->ext_lead);
    put16(out + 10, f->avg_width);
    put16(out + 12, f->max_width);
    put16(out + 14, f->weight);
    out[16] = f->italic;
    out[17] = f->underline;
    out[18] = f->strike;
    out[19] = f->first;
    out[20] = f->last;
    out[21] = (uint8_t)(f->first + f->dflt);
    out[22] = (uint8_t)(f->first + f->brk);
    out[23] = f->pitch_family;
    out[24] = f->charset;
    put16(out + 25, 0u);
    put16(out + 27, f->hres);
    put16(out + 29, f->vres);
}

void w16_font_logfont(int fi, uint8_t out[50])
{
    const Face *f = face(fi);
    size_t n;
    memset(out, 0, 50u);
    if (f == NULL) {
        return;
    }
    put16(out + 0, f->pix_height);
    put16(out + 2, f->avg_width);
    put16(out + 8, f->weight);
    out[10] = f->italic;
    out[11] = f->underline;
    out[12] = f->strike;
    out[13] = f->charset;
    out[14] = 1u;               /* OUT_STRING_PRECIS */
    out[15] = 2u;               /* CLIP_STROKE_PRECIS */
    out[16] = 1u;               /* DRAFT_QUALITY */
    out[17] = (uint8_t)((f->pitch_family & 0xF0u) | ((f->pitch_family & 1u) ? 2u : 1u));
    n = strlen(f->name);
    memcpy(out + 18, f->name, n < 31u ? n : 31u);
}

int w16_font_match(const uint8_t *lf)
{
    char want[33];
    int16_t h = (int16_t)rd16(lf);
    int best = -1;
    int32_t bestd = 0x7FFFFFFF;
    int i;
    memcpy(want, lf + 18, 32u);
    want[32] = '\0';
    for (i = 0; i < g_nfaces; i++) {
        const Face *f = &g_faces[i];
        int32_t have;
        int32_t d;
        if (!name_eq(f->name, want)) {
            continue;
        }
        if (h == 0) {
            return i;
        }
        have = h > 0 ? (int32_t)f->pix_height : (int32_t)f->pix_height - (int32_t)f->int_lead;
        d = have - (h > 0 ? h : -h);
        if (d < 0) {
            d = -d;
        }
        if (d < bestd || (d == bestd && best >= 0 && f->pix_height < g_faces[best].pix_height)) {
            bestd = d;
            best = i;
        }
    }
    return best >= 0 ? best : g_system_face;
}

int w16_font_face_of(uint16_t hfont)
{
    W16Obj *o = w16_obj_kind(hfont, GO_FONT);
    return o != NULL ? o->u.font.face : g_system_face;
}

/* ---- enumeration -------------------------------------------------------------------------------- */

int16_t w16_EnumFontFamilies(uint16_t hdc, vptr_t lpszFamily, vptr_t fntenmprc, int32_t lParam)
{
    char family[33];
    int16_t r = 0;
    int i;
    if (w16_dc(hdc) == NULL) {
        return 0;
    }
    family[0] = '\0';
    if (lpszFamily != 0u) {
        uint32_t k;
        for (k = 0; k < 32u; k++) {
            family[k] = (char)mem_rd8(fp_add(lpszFamily, k));
            if (family[k] == '\0') {
                break;
            }
        }
        family[32] = '\0';
    }
    for (i = 0; i < g_nfaces; i++) {
        int j;
        int dup = 0;
        uint32_t mark;
        vptr_t lf;
        vptr_t tm;
        uint8_t buf[50];
        uint16_t sp_before;
        if (lpszFamily != 0u) {
            if (!name_eq(g_faces[i].name, family)) {
                continue;
            }
        } else {
            for (j = 0; j < i; j++) {
                if (name_eq(g_faces[j].name, g_faces[i].name)) {
                    dup = 1;
                    break;
                }
            }
            if (dup) {
                continue;
            }
        }
        mark = w16_scratch_mark();
        lf = w16_scratch_alloc(50u);
        tm = w16_scratch_alloc(32u);
        if (lf == 0u || tm == 0u) {
            w16_scratch_release(mark);
            return r;
        }
        w16_font_logfont(i, buf);
        mem_write_bytes(lf, buf, 50u);
        w16_font_textmetric(i, buf);
        mem_write_bytes(tm, buf, 31u);
        sp_before = cpu.sp;
        stk_push32(lf);
        stk_push32(tm);
        stk_push16((uint16_t)RASTER_FONTTYPE);
        stk_push32((uint32_t)lParam);
        r = disp_call_FONTENUMPROC(fntenmprc, W16_RA_ENUMPROC, lf, tm, RASTER_FONTTYPE, lParam);
        if (cpu.sp != sp_before) {
            vm_fault(VM_FAULT_STACK, fntenmprc, "font enumeration procedure did not pop its 14 argument bytes");
        }
        w16_scratch_release(mark);
        if (r == 0) {
            break;
        }
    }
    return r;
}

/* ---- text output --------------------------------------------------------------------------------- */

static void grow(W16Rect *acc, int *set, int32_t l, int32_t t, int32_t r, int32_t b)
{
    if (l >= r || t >= b) {
        return;
    }
    if (!*set) {
        acc->l = (int16_t)l;
        acc->t = (int16_t)t;
        acc->r = (int16_t)r;
        acc->b = (int16_t)b;
        *set = 1;
        return;
    }
    if (l < acc->l) {
        acc->l = (int16_t)l;
    }
    if (t < acc->t) {
        acc->t = (int16_t)t;
    }
    if (r > acc->r) {
        acc->r = (int16_t)r;
    }
    if (b > acc->b) {
        acc->b = (int16_t)b;
    }
}

/* one pixel of value v; MODERN-02a: with the provenance word `pw` when the surface has a store */
static void put_px(W16Target *t, const W16Rect *lim, int32_t sx, int32_t sy, uint8_t v, uint32_t pw)
{
    if (sx < 0 || sy < 0 || sx >= t->s.w || sy >= t->s.h) {
        return;
    }
    if (lim != NULL && (sx < lim->l || sx >= lim->r || sy < lim->t || sy >= lim->b)) {
        return;
    }
    if (!rgn_has_point(&t->clip, sx, sy)) {
        return;
    }
    t->s.px[sy * t->s.stride + sx] = v;
    if (t->s.prov != NULL) {
        w16_prov_put(&t->s, sx, sy, pw);
    }
}

/* draw at logical top-left (x, y); `lim` (surface coordinates) clips further when not NULL.
 * Provenance (MODERN-02a, docs/modern-provenance-design.md 4 "GDI"; prov.h), only on a surface with a
 * store: a glyph pixel GLYPH(face, char, gx, gy) with the face's provenance id, the character whose
 * glyph is drawn (the default character for a byte outside the face's range: choice, the word names
 * what the pixel shows) and the pixel's column and row in the glyph cell; an opaque background
 * MATERIAL(bg); `below` NONE.  A face without an id or a cell position beyond GLYPH's fields (gx >= 32,
 * gy >= 64) records NONE. */
static int32_t draw_run(W16Target *t, int fi, int32_t x, int32_t y, const uint8_t *s, int n,
                        int opaque, uint8_t fg, uint8_t bg, const W16Rect *lim, W16Rect *changed,
                        int *set)
{
    const Face *f = face(fi);
    int32_t pen = x;
    int i;
    int prov = t->s.prov != NULL;            /* MODERN-02a: one test per run */
    uint32_t pbg = prov ? w16_prov_material(bg) : W16_PROV_NONE;
    if (f == NULL) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        uint32_t cw;
        uint32_t off;
        uint32_t row;
        uint32_t col;
        uint8_t ch = glyph_char(f, s[i]);
        int32_t cx0;
        int32_t cy0;
        int inside = 0;
        glyph(f, s[i], &cw, &off);
        /* MODERN-37: a glyph cell wholly on the surface, inside `lim` and inside one of the clip's rectangles passes
         * every test of put_px at each of its pixels: those tests are left out there (the same pixels and words) */
        cx0 = pen + t->ox;
        cy0 = y + t->oy;
        if (cx0 >= 0 && cy0 >= 0 && cx0 + (int32_t)cw <= t->s.w && cy0 + (int32_t)f->pix_height <= t->s.h &&
            (lim == NULL || (cx0 >= lim->l && cx0 + (int32_t)cw <= lim->r && cy0 >= lim->t &&
                             cy0 + (int32_t)f->pix_height <= lim->b))) {
            int k;
            for (k = 0; k < t->clip.n && !inside; k++) {
                const W16Rect *cr = &t->clip.r[k];
                inside = cx0 >= cr->l && cx0 + (int32_t)cw <= cr->r && cy0 >= cr->t &&
                         cy0 + (int32_t)f->pix_height <= cr->b;
            }
        }
        if (inside) {
            for (row = 0; row < f->pix_height; row++) {
                uint8_t *dst = t->s.px + (size_t)(cy0 + (int32_t)row) * (size_t)t->s.stride + (size_t)cx0;
                for (col = 0; col < cw; col++) {
                    uint32_t byte = off + (col >> 3) * f->pix_height + row;
                    int on = byte < f->len && (f->fnt[byte] & (0x80u >> (col & 7u))) != 0u;
                    if (on) {
                        dst[col] = fg;
                        if (prov) {
                            uint32_t pw = W16_PROV_NONE;
                            if (f->prov_face != W16_PROV_FACE_NONE && col < (uint32_t)W16_PROV_GLYPH_W &&
                                row < (uint32_t)W16_PROV_GLYPH_H) {
                                pw = w16_prov_glyph(f->prov_face, ch, col, row);
                            }
                            w16_prov_put(&t->s, cx0 + (int32_t)col, cy0 + (int32_t)row, pw);
                        }
                    } else if (opaque) {
                        dst[col] = bg;
                        if (prov) {
                            w16_prov_put(&t->s, cx0 + (int32_t)col, cy0 + (int32_t)row, pbg);
                        }
                    }
                }
            }
            grow(changed, set, pen + t->ox, y + t->oy, pen + (int32_t)cw + t->ox,
                 y + (int32_t)f->pix_height + t->oy);
            pen += (int32_t)cw;
            continue;
        }
        for (row = 0; row < f->pix_height; row++) {
            for (col = 0; col < cw; col++) {
                uint32_t byte = off + (col >> 3) * f->pix_height + row;
                int on = byte < f->len && (f->fnt[byte] & (0x80u >> (col & 7u))) != 0u;
                int32_t sx = pen + (int32_t)col + t->ox;
                int32_t sy = y + (int32_t)row + t->oy;
                if (on) {
                    uint32_t pw = W16_PROV_NONE;
                    if (prov && f->prov_face != W16_PROV_FACE_NONE && col < (uint32_t)W16_PROV_GLYPH_W &&
                        row < (uint32_t)W16_PROV_GLYPH_H) {
                        pw = w16_prov_glyph(f->prov_face, ch, col, row);
                    }
                    put_px(t, lim, sx, sy, fg, pw);
                } else if (opaque) {
                    put_px(t, lim, sx, sy, bg, pbg);
                }
            }
        }
        grow(changed, set, pen + t->ox, y + t->oy, pen + (int32_t)cw + t->ox,
             y + (int32_t)f->pix_height + t->oy);
        pen += (int32_t)cw;
    }
    return pen - x;
}

int32_t w16_font_text(W16Target *t, int fi, int32_t x, int32_t y, const uint8_t *s, int n,
                      int opaque, uint8_t fg, uint8_t bg, W16Rect *changed)
{
    int set = 0;
    int32_t w = draw_run(t, fi, x, y, s, n, opaque, fg, bg, NULL, changed, &set);
    if (!set) {
        changed->l = changed->t = changed->r = changed->b = 0;
    }
    return w;
}

#define TA_UPDATECP 1u
#define TA_RIGHT 2u
#define TA_CENTER 6u
#define TA_BOTTOM 8u
#define TA_BASELINE 24u

static void fetch(vptr_t p, uint8_t *buf, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        buf[i] = mem_rd8(fp_add(p, (uint32_t)i));
    }
}

int32_t w16_text_draw(W16Target *t, int fi, int32_t x, int32_t y, uint16_t align, const uint8_t *s,
                      int n, int opaque, uint8_t fg, uint8_t bg, int32_t *ax, int32_t *ay,
                      W16Rect *changed, int *set)
{
    int32_t w = w16_font_width(fi, s, n);
    uint16_t ha = (uint16_t)(align & TA_CENTER);
    if (ha == TA_RIGHT) {
        x -= w;
    } else if (ha == TA_CENTER) {
        x -= w / 2;
    }
    if ((align & TA_BASELINE) == TA_BASELINE) {
        y -= w16_font_ascent(fi);
    } else if (align & TA_BOTTOM) {
        y -= w16_font_height(fi);
    }
    *ax = x;
    *ay = y;
    (void)draw_run(t, fi, x, y, s, n, opaque, fg, bg, NULL, changed, set);
    return w;
}

int16_t w16_TextOut(uint16_t hdc, int16_t nXStart, int16_t nYStart, vptr_t lpszString, int16_t cbString)
{
    W16Target t;
    uint8_t buf[512];
    int n = cbString;
    int fi;
    int32_t w;
    int32_t x;
    int32_t y;
    uint8_t fg;
    uint8_t bg;
    W16Rect changed;
    int set = 0;
    uint16_t ha;
#if CIV_OBSERVER
    int32_t ref_x;
    int32_t ref_y;
#endif
    if (w16_dc_target(hdc, &t) != 0) {
        return 0;
    }
    if (n < 0) {
        n = 0;
    }
    if (n > (int)sizeof buf) {
        n = (int)sizeof buf;    /* choice: longer strings are cut (the program's are shorter) */
    }
    fetch(lpszString, buf, n);
    fi = w16_font_face_of(t.dc->font);
    x = (t.dc->align & TA_UPDATECP) ? t.dc->cur_x : nXStart;
    y = (t.dc->align & TA_UPDATECP) ? t.dc->cur_y : nYStart;
#if CIV_OBSERVER
    ref_x = x;
    ref_y = y;
#endif
    ha = (uint16_t)(t.dc->align & TA_CENTER);
    fg = t.s.mono ? w16_color_mono(t.dc, t.dc->text_color) : w16_color_phys(t.dc, t.dc->text_color);
    bg = t.s.mono ? w16_color_mono(t.dc, t.dc->bk_color) : w16_color_phys(t.dc, t.dc->bk_color);
    w = w16_text_draw(&t, fi, x, y, t.dc->align, buf, n, t.dc->bk_mode == 2, fg, bg, &x, &y,
                      &changed, &set);
    if (t.dc->align & TA_UPDATECP) {
        if (ha == TA_RIGHT) {
            t.dc->cur_x = (int16_t)(t.dc->cur_x - w);
        } else if (ha != TA_CENTER) {
            t.dc->cur_x = (int16_t)(t.dc->cur_x + w);
        }
    }
    if (set) {
        w16_target_done(&t, &changed);
    }
#if CIV_OBSERVER
    {
        ObsDraw o;
        w16_obs_draw_init(&o, OBS_OP_TEXTOUT, hdc, &t, set ? &changed : NULL);
        w16_obs_rect32(&o.rect, x, y, x + w, y + w16_font_height(fi));
        o.x = (int16_t)ref_x;               /* the reference point (cur_x/cur_y are int16_t) */
        o.y = (int16_t)ref_y;
        o.text_vptr = lpszString;
        o.text_len = (uint16_t)n;
        W16_OBS_DRAW(&o);
    }
#endif
    return 1;
}

uint32_t w16_GetTextExtent(uint16_t hdc, vptr_t lpszString, int16_t cbString)
{
    W16Dc *dc = w16_dc(hdc);
    uint8_t buf[512];
    int n = cbString;
    int fi;
    if (dc == NULL) {
        return 0u;
    }
    if (n < 0) {
        n = 0;
    }
    if (n > (int)sizeof buf) {
        n = (int)sizeof buf;
    }
    fetch(lpszString, buf, n);
    fi = w16_font_face_of(dc->font);
    return ((uint32_t)(uint16_t)w16_font_height(fi) << 16) | (uint16_t)w16_font_width(fi, buf, n);
}

int16_t w16_GetTextMetrics(uint16_t hdc, vptr_t lptm)
{
    W16Dc *dc = w16_dc(hdc);
    uint8_t buf[31];
    if (dc == NULL) {
        return 0;
    }
    w16_font_textmetric(w16_font_face_of(dc->font), buf);
    mem_write_bytes(lptm, buf, 31u);
    return 1;
}

/* ---- DrawText ------------------------------------------------------------------------------------ */

#define DT_CENTER 0x0001u
#define DT_RIGHT 0x0002u
#define DT_VCENTER 0x0004u
#define DT_BOTTOM 0x0008u
#define DT_SINGLELINE 0x0020u
#define DT_NOCLIP 0x0100u
#define DT_CALCRECT 0x0400u
#define DT_NOPREFIX 0x0800u

/* one line: prefix processing into out[], underline position (-1: none); returns its length */
static int prep_line(const uint8_t *s, int n, uint16_t fmt, uint8_t *out, int *uline)
{
    int i;
    int k = 0;
    *uline = -1;
    for (i = 0; i < n; i++) {
        if (!(fmt & DT_NOPREFIX) && s[i] == '&') {
            if (i + 1 < n && s[i + 1] == '&') {
                out[k++] = '&';
                i++;
            } else if (i + 1 < n) {
                *uline = k;
            }
            continue;
        }
        out[k++] = s[i];
    }
    return k;
}

int w16_text_box(W16Target *t, int fi, const uint8_t *text, int n, const W16Rect *prc, uint16_t fuFormat,
                 int opaque, uint8_t fg, uint8_t bg, int32_t *pmaxw, W16Rect *changed, int *pset)
{
    W16Rect rc = *prc;
    W16Rect lim;
    int16_t lh = w16_font_height(fi);
    int nlines = 0;
    int pos = 0;
    int32_t ytop;
    int32_t maxw = 0;
    int set = *pset;
    /* count lines */
    if (fuFormat & DT_SINGLELINE) {
        nlines = 1;
    } else {
        int i;
        nlines = 1;
        for (i = 0; i < n; i++) {
            if (text[i] == '\r' || text[i] == '\n') {
                if (text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') {
                    i++;
                }
                if (i + 1 < n) {
                    nlines++;
                }
            }
        }
    }
    ytop = rc.t;
    if (fuFormat & DT_SINGLELINE) {
        if (fuFormat & DT_VCENTER) {
            ytop = rc.t + ((int32_t)(rc.b - rc.t) - lh) / 2;
        } else if (fuFormat & DT_BOTTOM) {
            ytop = rc.b - lh;
        }
    }
    lim.l = (int16_t)(rc.l + t->ox);
    lim.t = (int16_t)(rc.t + t->oy);
    lim.r = (int16_t)(rc.r + t->ox);
    lim.b = (int16_t)(rc.b + t->oy);
    {
        int line;
        for (line = 0; line < nlines; line++) {
            uint8_t out[512];
            int end = pos;
            int len;
            int ul;
            int32_t w;
            int32_t x;
            int32_t y = ytop + (int32_t)line * lh;
            if (!(fuFormat & DT_SINGLELINE)) {
                while (end < n && text[end] != '\r' && text[end] != '\n') {
                    end++;
                }
            } else {
                end = n;
            }
            len = prep_line(text + pos, end - pos, fuFormat, out, &ul);
            w = w16_font_width(fi, out, len);
            if (w > maxw) {
                maxw = w;
            }
            x = rc.l;
            if (fuFormat & DT_CENTER) {
                x = rc.l + ((int32_t)(rc.r - rc.l) - w) / 2;
            } else if (fuFormat & DT_RIGHT) {
                x = rc.r - w;
            }
            if (!(fuFormat & DT_CALCRECT)) {
                (void)draw_run(t, fi, x, y, out, len, opaque, fg, bg,
                               (fuFormat & DT_NOCLIP) ? NULL : &lim, changed, &set);
                if (ul >= 0) {
                    int32_t ux = x + w16_font_width(fi, out, ul);
                    int32_t uw = w16_font_width(fi, out + ul, 1);
                    int32_t k;
                    for (k = 0; k < uw; k++) {
                        put_px(t, (fuFormat & DT_NOCLIP) ? NULL : &lim, ux + k + t->ox,
                               y + w16_font_ascent(fi) + t->oy, fg, w16_prov_material(fg));
                    }
                }
            }
            pos = end;
            if (pos < n && text[pos] == '\r') {
                pos++;
            }
            if (pos < n && text[pos] == '\n') {
                pos++;
            }
        }
    }
    *pmaxw = maxw;
    *pset = set;
    return nlines;
}

int16_t w16_DrawText(uint16_t hdc, vptr_t lpsz, int16_t cb, vptr_t lprc, uint16_t fuFormat)
{
    W16Target t;
    uint8_t text[512];
    int n = cb;
    W16Rect rc;
    int fi;
    int16_t lh;
    int nlines;
    uint8_t fg;
    uint8_t bg;
    W16Rect changed;
    int set = 0;
    int32_t maxw = 0;
    if (w16_dc_target(hdc, &t) != 0) {
        return 0;
    }
    if (n < 0) {
        n = 0;
        while (n < (int)sizeof text && mem_rd8(fp_add(lpsz, (uint32_t)n)) != 0u) {
            n++;
        }
    }
    if (n > (int)sizeof text) {
        n = (int)sizeof text;
    }
    fetch(lpsz, text, n);
    w16_rect_read(lprc, &rc);
    fi = w16_font_face_of(t.dc->font);
    lh = w16_font_height(fi);
    fg = t.s.mono ? w16_color_mono(t.dc, t.dc->text_color) : w16_color_phys(t.dc, t.dc->text_color);
    bg = t.s.mono ? w16_color_mono(t.dc, t.dc->bk_color) : w16_color_phys(t.dc, t.dc->bk_color);
    nlines = w16_text_box(&t, fi, text, n, &rc, fuFormat, t.dc->bk_mode == 2, fg, bg, &maxw,
                          &changed, &set);
    if (fuFormat & DT_CALCRECT) {
        rc.r = (int16_t)(rc.l + maxw);
        rc.b = (int16_t)(rc.t + (int32_t)nlines * lh);
        w16_rect_write(lprc, &rc);
    } else {
        if (set) {
            w16_target_done(&t, &changed);
        }
#if CIV_OBSERVER
        {                                     /* DT_CALCRECT draws nothing: no event */
            ObsDraw o;
            w16_obs_draw_init(&o, OBS_OP_DRAWTEXT, hdc, &t, set ? &changed : NULL);
            o.rect = rc;
            o.x = rc.l;
            o.y = rc.t;
            o.text_vptr = lpsz;
            o.text_len = (uint16_t)n;
            o.format = fuFormat;
            W16_OBS_DRAW(&o);
        }
#endif
    }
    return (int16_t)(nlines * lh);
}
