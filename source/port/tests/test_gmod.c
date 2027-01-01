/*
 * test_gmod.c - the graphics mod (MOD-01..03; present/gmod.c, res/rscmerge.c, the headless host's merged CivData
 * files and the DOS store's mod pictures; docs/graphics-mods-record.md).
 *
 * Synthetic vectors (no game or mod byte): Mac resource files built here (names, attributes, a type in two type
 * entries, a later reference of the same id), the merge's order and its refusals through the accept callback, the
 * size limit giving up the last accepted resource, malformed maps; the mod's files by name (CivWin, CivDOS,
 * duplicates, an empty source) and the CivWin checks on 'CvPc' pictures built with tests/pbs_testdata.h (137
 * refused, 200 not 1472 x 400 refused, a picture that does not decode refused, a 1472 x 400 sheet accepted); the
 * headless host serving the merged civdataN.rsc through host_file_open and host_data_read, a file the mod refuses
 * whole, a mod-only file, and nothing changed without a mod.
 *
 * With the DOS copy (<gamedata>\..\dosdata, read at run time, nothing of it stored): a mod's SP257.PIC replaced by the
 * copy's TER257.PIC bytes is used; a truncated one and a palette in a picture's place are refused with a note, the
 * original kept.  Opt-in (skipped when absent): the five community mods of _references\mods (never copied) are read
 * from their ZIPs, merged with the user's CivData files and, for the CivDOS mod, opened by the DOS store.
 *
 * Usage: test_gmod <gamedata> <outdir>
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/bs/pbs_assets.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_pic.h"
#include "../present/gmod.h"
#include "../res/rscmerge.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pbs_testdata.h"

/* ---- a resource file builder: every field the merge carries ------------------------------------------------------ */
typedef struct TRes {
    const char *type;
    int16_t id;
    const char *name;                   /* NULL: no name */
    uint8_t attr;
    const void *data;
    uint32_t len;
    int grp;                            /* the type entry (0, 1, ...); one type may have several */
} TRes;

/* the file of n resources in out (cap bytes): its length */
static uint32_t build(uint8_t *out, uint32_t cap, const TRes *r, int n)
{
    uint32_t p = 256u, map, refs_at, names_at, nn = 0u, doff[64];
    int ng = 0, g, i, k = 0;
    memset(out, 0, cap);
    for (i = 0; i < n; i++) {
        doff[i] = p - 256u;
        wbe32(out + p, r[i].len);
        memcpy(out + p + 4u, r[i].data, r[i].len);
        p += 4u + r[i].len;
        ng = r[i].grp + 1 > ng ? r[i].grp + 1 : ng;
    }
    map = p;
    refs_at = 0x1Eu + 8u * (uint32_t)ng;
    names_at = refs_at + 12u * (uint32_t)n;
    wbe16(out + map + 0x16u, 0x0080u);
    wbe16(out + map + 0x18u, 0x1Cu);
    wbe16(out + map + 0x1Au, names_at);
    wbe16(out + map + 0x1Cu, (uint32_t)(ng - 1));
    for (g = 0; g < ng; g++) {
        uint8_t *te = out + map + 0x1Eu + 8u * (uint32_t)g;
        uint32_t first = refs_at + 12u * (uint32_t)k;
        int cnt = 0;
        for (i = 0; i < n; i++) {
            uint8_t *f;
            if (r[i].grp != g) {
                continue;
            }
            f = out + map + refs_at + 12u * (uint32_t)k;
            memcpy(te, r[i].type, 4u);
            wbe16(f, (uint16_t)r[i].id);
            if (r[i].name != NULL) {
                size_t ln = strlen(r[i].name);
                wbe16(f + 2u, nn);
                out[map + names_at + nn] = (uint8_t)ln;
                memcpy(out + map + names_at + nn + 1u, r[i].name, ln);
                nn += 1u + (uint32_t)ln;
            } else {
                wbe16(f + 2u, 0xFFFFu);
            }
            f[4] = r[i].attr;
            f[5] = (uint8_t)(doff[i] >> 16);
            f[6] = (uint8_t)(doff[i] >> 8);
            f[7] = (uint8_t)doff[i];
            k++;
            cnt++;
        }
        wbe16(te + 4u, (uint32_t)(cnt - 1));
        wbe16(te + 6u, first - 0x1Cu);
    }
    wbe32(out, 256u);
    wbe32(out + 4, map);
    wbe32(out + 8, map - 256u);
    wbe32(out + 12, names_at + nn);
    return map + names_at + nn;
}

static int is_ref(const RscRef *e, const char *type, int16_t id, const char *data, const char *name, uint8_t attr)
{
    size_t dl = strlen(data);
    return memcmp(e->type, type, 4u) == 0 && e->id == id && e->len == dl && memcmp(e->data, data, dl) == 0 &&
           e->attr == attr &&
           (name == NULL ? e->name_len == -1
                         : e->name_len == (int16_t)strlen(name) && memcmp(e->name, name, strlen(name)) == 0);
}

static int count_types(const RscMap *m)
{
    uint32_t i, n = 0u;
    for (i = 0u; i < m->count; i++) {
        n = m->refs[i].tix + 1u > n ? m->refs[i].tix + 1u : n;
    }
    return (int)n;
}

/* ---- rscmerge ---------------------------------------------------------------------------------------------------- */
typedef struct Seen {
    int refused_id;                     /* accept says no to this id */
    int too_big[8];
    int ntoo_big;
} Seen;

static int accept_cb(void *ctx, const RscRef *r)
{
    return r->id != ((Seen *)ctx)->refused_id;
}

static void too_big_cb(void *ctx, const RscRef *r)
{
    Seen *s = (Seen *)ctx;
    if (s->ntoo_big < 8) {
        s->too_big[s->ntoo_big++] = r->id;
    }
}

static void test_parse(void)
{
    static uint8_t f[4096];
    const TRes r[] = {{"TEXT", 1, "One", 0x20, "a", 1, 0}, {"TEXT", 2, NULL, 0, "bb", 2, 0},
                      {"STR#", 5, "Five", 0x10, "s5", 2, 1}};
    RscMap m;
    uint32_t n = build(f, sizeof f, r, 3);
    CHECK(rsc_parse(f, n, &m) == 0 && m.count == 3u && m.map_attr == 0x0080u, "parse: three references");
    CHECK(m.count == 3u && is_ref(&m.refs[0], "TEXT", 1, "a", "One", 0x20) && is_ref(&m.refs[1], "TEXT", 2, "bb", NULL, 0) &&
              is_ref(&m.refs[2], "STR#", 5, "s5", "Five", 0x10) && m.refs[2].tix == 1u,
          "parse: types, ids, data, names, attributes");
    CHECK(rsc_find(&m, "TEXT", 2) == 1 && rsc_find(&m, "TEXT", 3) == -1 && rsc_find(&m, "STR#", 1) == -1, "rsc_find");
    rsc_free(&m);
    CHECK(rsc_parse(f, 20u, &m) == -1 && m.count == 0u, "parse: a truncated file is refused");
    CHECK(rsc_parse(f, n - 1u, &m) == -1, "parse: a name past the end is refused");
    {
        uint32_t map = 256u + 5u + 6u + 6u;
        uint8_t keep[2];
        memcpy(keep, f + map + 0x1Eu + 16u + 2u, 2u);
        wbe16(f + map + 0x1Eu + 16u + 2u, 0x9000u);    /* a negative name offset other than -1 */
        CHECK(rsc_parse(f, n, &m) == -1, "parse: a negative name offset is refused");
        memcpy(f + map + 0x1Eu + 16u + 2u, keep, 2u);
        wbe32(f + 256u, 0x7FFFFFF0u);                   /* the first resource's length past the file */
        CHECK(rsc_parse(f, n, &m) == -1, "parse: data past the file is refused");
    }
}

static void test_merge(void)
{
    static uint8_t fo[4096], fm[4096];
    const TRes o[] = {{"TEXT", 1, "One", 0x20, "a", 1, 0}, {"TEXT", 2, "Two", 0x30, "bb", 2, 0},
                      {"STR#", 5, NULL, 0, "s5", 2, 1}, {"TEXT", 3, NULL, 0, "ccc", 3, 2}};
    const TRes d[] = {{"TEXT", 2, NULL, 0, "old", 3, 0},       {"TEXT", 2, "Ignored", 0x40, "MOD2", 4, 0},
                      {"TEXT", 9, NULL, 0, "nine", 4, 0},      {"TEXT", 7, NULL, 0, "seven", 5, 0},
                      {"NEWT", 1, "Nw", 0x08, "x", 1, 1},     {"STR#", 6, NULL, 0, "s6", 2, 2}};
    RscMap mo, mm, out;
    RscMergeOps ops;
    Seen seen;
    uint8_t *img = NULL;
    uint32_t len = 0u;
    int used;
    long live = hh_live_allocs;
    (void)rsc_parse(fo, build(fo, sizeof fo, o, 4), &mo);
    (void)rsc_parse(fm, build(fm, sizeof fm, d, 6), &mm);
    memset(&seen, 0, sizeof seen);
    seen.refused_id = 7;
    ops.accept = accept_cb;
    ops.too_big = too_big_cb;
    ops.ctx = &seen;
    used = rsc_merge(&mo, &mm, &ops, &img, &len);
    CHECK(used == 4 && img != NULL, "merge: four resources of the mod used (%d)", used);
    if (img != NULL && rsc_parse(img, len, &out) == 0) {
        CHECK(out.count == 7u && count_types(&out) == 4, "merge: 7 references in 4 type entries (%u, %d)",
              (unsigned)out.count, count_types(&out));
        CHECK(out.count == 7u && is_ref(&out.refs[0], "TEXT", 1, "a", "One", 0x20) &&
                  is_ref(&out.refs[1], "TEXT", 2, "MOD2", "Two", 0x30) && is_ref(&out.refs[2], "STR#", 5, "s5", NULL, 0) &&
                  is_ref(&out.refs[3], "STR#", 6, "s6", NULL, 0) && is_ref(&out.refs[4], "TEXT", 3, "ccc", NULL, 0) &&
                  is_ref(&out.refs[5], "TEXT", 9, "nine", NULL, 0) && is_ref(&out.refs[6], "NEWT", 1, "x", "Nw", 0x08),
              "merge: the original's order; a replaced resource keeps the original's name and attributes, the mod's "
              "last reference of an id wins; mod-only resources after the type's last entry; new types last");
        CHECK(rsc_find(&out, "TEXT", 7) == -1 && out.map_attr == 0x0080u, "merge: the refused resource is not there");
        rsc_free(&out);
    } else {
        CHECK(0, "merge: the merged file parses");
    }
    host_free(img);
    /* nothing accepted: the original as it is */
    seen.refused_id = -1;
    {
        const TRes only[] = {{"TEXT", 7, NULL, 0, "seven", 5, 0}};
        RscMap m7;
        static uint8_t f7[1024];
        seen.refused_id = 7;
        (void)rsc_parse(f7, build(f7, sizeof f7, only, 1), &m7);
        img = (uint8_t *)1;
        CHECK(rsc_merge(&mo, &m7, &ops, &img, &len) == 0 && img == NULL && len == 0u, "merge: nothing used gives 0");
        CHECK(rsc_merge(&mo, NULL, NULL, &img, &len) == 0 && img == NULL, "merge: no mod gives 0");
        rsc_free(&m7);
    }
    /* the size limit: the last accepted resource given up first */
    {
        uint32_t big = RSC_IMAGE_MAX - 380u;        /* the mod file fits (45 bytes under), the merge not (47 over) */
        uint8_t *bigdata = (uint8_t *)calloc(big, 1u);
        uint8_t *fb = (uint8_t *)malloc(RSC_IMAGE_MAX + 1024u);
        RscMap mb;
        TRes b[2] = {{"TEXT", 20, NULL, 0, "small", 5, 0}, {"TEXT", 21, NULL, 0, NULL, 0, 0}};
        b[1].data = bigdata;
        b[1].len = big;
        memset(&seen, 0, sizeof seen);
        seen.refused_id = -1;
        if (bigdata != NULL && fb != NULL && rsc_parse(fb, build(fb, RSC_IMAGE_MAX + 1024u, b, 2), &mb) == 0) {
            used = rsc_merge(&mo, &mb, &ops, &img, &len);
            CHECK(used == 1 && seen.ntoo_big == 1 && seen.too_big[0] == 21 && len <= RSC_IMAGE_MAX,
                  "merge: TEXT 21 does not fit and is given up (%d, %d)", used, seen.ntoo_big);
            if (img != NULL && rsc_parse(img, len, &out) == 0) {
                CHECK(rsc_find(&out, "TEXT", 20) >= 0 && rsc_find(&out, "TEXT", 21) < 0, "merge: TEXT 20 kept");
                rsc_free(&out);
            }
            host_free(img);
            rsc_free(&mb);
        } else {
            CHECK(0, "merge: the large mod file is built");
        }
        free(bigdata);
        free(fb);
    }
    rsc_free(&mo);
    rsc_free(&mm);
    CHECK(hh_live_allocs == live, "merge: no allocation left (%ld)", hh_live_allocs - live);
}

/* ---- the mod's files and its CivWin checks ------------------------------------------------------------------------ */
/* a w x h 'CvPc' picture of pixel value v (4 colours); malloc */
static uint8_t *picture(int w, int h, int v, uint32_t *len)
{
    static Lzw z;
    size_t n = (size_t)w * (size_t)h;
    uint8_t *px = (uint8_t *)malloc(n), *r;
    size_t i;
    for (i = 0u; i < n; i++) {
        px[i] = (uint8_t)(((uint32_t)v + (((uint32_t)i * 2654435761u) >> 13)) & 3u);   /* short strings, as in art */
    }
    lzw_init(&z, 2);
    lzw_encode(&z, px, n);
    r = cvpc(&z, w, h, 4, 255, len);
    lzw_free(&z);
    free(px);
    return r;
}

static void test_files(void)
{
    Gmod *m = (Gmod *)malloc(sizeof *m);
    char err[400], text[400];
    int index;
    static const uint8_t one[1] = {1};
    CHECK(gmod_kind("CIVDATA4.RSC", &index) == GMOD_WIN && index == 4, "kind: CIVDATA4.RSC");
    CHECK(gmod_kind("civdata0.rsc", &index) == GMOD_WIN && index == 0, "kind: civdata0.rsc");
    CHECK(gmod_kind("civdata5.rsc", &index) == GMOD_NONE && gmod_kind("civdata4.rs", &index) == GMOD_NONE,
          "kind: other civdata names");
    CHECK(gmod_kind("sp257.pic", &index) == GMOD_DOS && index == pdos_file_id("SP257.PIC"), "kind: sp257.pic");
    CHECK(gmod_kind("SP256.PAL", &index) == GMOD_DOS, "kind: SP256.PAL");
    CHECK(gmod_kind("CIV.EXE", &index) == GMOD_NONE && gmod_kind("FONTS.CV", &index) == GMOD_NONE &&
              gmod_kind("readme.txt", &index) == GMOD_NONE,
          "kind: an EXE, the fonts and other files are never the mod's");
    if (m == NULL) {
        CHECK(0, "files: memory");
        return;
    }
    gmod_init(m);
    CHECK(gmod_finish(m, err, sizeof err) == -1 && strstr(err, "holds no graphics mod") != NULL,
          "files: an empty source is refused (%s)", err);
    CHECK(gmod_add(m, "docs\\readme.txt", one, 1u, err, sizeof err) == 0 && m->ignored == 1 && m->count == 0,
          "files: a readme is ignored");
    CHECK(gmod_finish(m, err, sizeof err) == -1, "files: a source of other files only is refused");
    CHECK(gmod_add(m, "a/sp256.pal", one, 1u, err, sizeof err) == 0 && m->count == 1, "files: a palette");
    CHECK(gmod_add(m, "b\\SP256.PAL", one, 1u, err, sizeof err) == -1 && strstr(err, "more than one SP256.PAL"),
          "files: the same name twice is refused (%s)", err);
    CHECK(gmod_add(m, "SP257.PIC", one, 0u, err, sizeof err) == -1, "files: an empty file is refused");
    CHECK(gmod_finish(m, err, sizeof err) == 0, "files: a CivDOS part alone is a mod");
    gmod_describe(m, text, sizeof text);
    CHECK(strcmp(text, "CivDOS: SP256.PAL.") == 0, "files: described (%s)", text);
    gmod_free(m);
    free(m);
}

static void write_file(const char *dir, const char *name, const uint8_t *b, uint32_t n)
{
    char path[1200];
    FILE *f;
    snprintf(path, sizeof path, "%s\\%s", dir, name);
    f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(b, 1u, n, f);
        fclose(f);
    }
}

/* the whole file `name` through host_file_open (READ): malloc, or NULL */
static uint8_t *open_read(const char *name, uint32_t *n)
{
    int fid = host_file_open(name, HOST_OPEN_READ, 0, 0);
    int32_t size;
    uint8_t *b;
    if (fid < 0) {
        return NULL;
    }
    size = host_file_size(fid);
    b = (uint8_t *)malloc(size > 0 ? (size_t)size : 1u);
    if (b == NULL || size < 0 || host_file_seek(fid, 0, 0) != 0 || host_file_read(fid, b, (uint32_t)size) != size) {
        free(b);
        (void)host_file_close(fid);
        return NULL;
    }
    (void)host_file_close(fid);
    *n = (uint32_t)size;
    return b;
}

static void test_civwin(const char *outdir, const char *gamedata)
{
    static uint8_t fo4[8192], fo1[4096], fm4[700000], fm1[4096], fm2[1024];
    char dir[1100], err[400], text[400];
    uint32_t lsheet, ltiny, ltiny2, n4o, n1o, n, size = 0u;
    uint8_t *sheet = picture(1472, 400, 1, &lsheet);
    uint8_t *tiny = picture(4, 2, 2, &ltiny);
    uint8_t *tiny2 = picture(4, 2, 3, &ltiny2);
    uint8_t *got, *got2;
    long live = hh_live_allocs;
    Gmod *m = (Gmod *)host_alloc(sizeof *m);
    RscMap mg;
    snprintf(dir, sizeof dir, "%s\\gmod-data", outdir);
    (void)_mkdir(dir);
    {
        PbsPic pic = {0};
        int dec = pbs_cvpc_decode(sheet, lsheet, 0u, &pic);
        CHECK(dec == PBS_DEC_OK && pic.w == 1472u && pic.h == 400u, "civwin: the synthetic sheet decodes (%d)", dec);
        if (dec == PBS_DEC_OK) {
            pbs_pic_free(&pic);
        }
    }
    {
        /* the "originals" of this test: civdata4.rsc and civdata1.rsc; civdata2.rsc and civdata3.rsc absent */
        const TRes o4[] = {{"CvPc", 200, NULL, 0, NULL, 0, 0}, {"CvPc", 201, NULL, 0, NULL, 0, 0},
                           {"TEXT", 1, "Orig", 0, "orig", 4, 1}};
        const TRes o1[] = {{"CvPc", 200, NULL, 0, NULL, 0, 0}};
        const TRes d4[] = {{"CvPc", 200, NULL, 0, NULL, 0, 0}, {"CvPc", 137, NULL, 0, NULL, 0, 0},
                           {"CvPc", 202, NULL, 0, NULL, 0, 0}, {"CvPc", 203, NULL, 0, NULL, 0, 0}};
        const TRes d1[] = {{"CvPc", 200, NULL, 0, NULL, 0, 0}};
        const TRes d2[] = {{"TEXT", 5, NULL, 0, "only", 4, 0}};
        TRes t4[3], t1[1], u4[4], u1[1];
        memcpy(t4, o4, sizeof o4);
        memcpy(t1, o1, sizeof o1);
        memcpy(u4, d4, sizeof d4);
        memcpy(u1, d1, sizeof d1);
        t4[0].data = tiny; t4[0].len = ltiny;           /* the original's own 200 is never checked */
        t4[1].data = tiny; t4[1].len = ltiny;
        t1[0].data = tiny; t1[0].len = ltiny;
        u4[0].data = sheet; u4[0].len = lsheet;         /* 1472 x 400: used */
        u4[1].data = tiny2; u4[1].len = ltiny2;         /* 137: refused */
        u4[2].data = tiny2; u4[2].len = ltiny2 - 6u;    /* does not decode: refused */
        u4[3].data = tiny2; u4[3].len = ltiny2;         /* a new picture: used */
        u1[0].data = tiny2; u1[0].len = ltiny2;         /* 200 of 4 x 2: refused */
        n4o = build(fo4, sizeof fo4, t4, 3);
        n1o = build(fo1, sizeof fo1, t1, 1);
        write_file(dir, "civdata4.rsc", fo4, n4o);
        write_file(dir, "civdata1.rsc", fo1, n1o);
        gmod_init(m);
        gmod_notes_clear();
        n = build(fm4, sizeof fm4, u4, 4);
        CHECK(gmod_add(m, "mod/CivData4.RSC", fm4, n, err, sizeof err) == 0 &&
                  gmod_add(m, "mod/civdata1.rsc", fm1, build(fm1, sizeof fm1, u1, 1), err, sizeof err) == 0 &&
                  gmod_add(m, "mod/civdata2.rsc", fm2, build(fm2, sizeof fm2, d2, 1), err, sizeof err) == 0 &&
                  gmod_add(m, "mod/civdata3.rsc", (const uint8_t *)"not a resource file at all", 26u, err,
                           sizeof err) == 0,
              "civwin: four files added (%s)", err);
    }
    CHECK(gmod_finish(m, err, sizeof err) == 0, "civwin: the mod is accepted (%s)", err);
    CHECK(strstr(gmod_notes(), "CvPc 137 of the mod's civdata4.rsc is the EARTH map") != NULL &&
              strstr(gmod_notes(), "CvPc 202 of the mod's civdata4.rsc does not decode") != NULL &&
              strstr(gmod_notes(), "CvPc 200 of the mod's civdata1.rsc is not 1472 x 400") != NULL &&
              strstr(gmod_notes(), "civdata3.rsc is not a resource file") != NULL &&
              strstr(gmod_notes(), "CvPc 200 of the mod's civdata4") == NULL && strstr(gmod_notes(), "203") == NULL,
          "civwin: the notes (%s)", gmod_notes());
    gmod_describe(m, text, sizeof text);
    CHECK(strcmp(text, "CivWin: civdata4.rsc, civdata1.rsc, civdata2.rsc, civdata3.rsc.") == 0, "civwin: %s", text);
    /* no active mod: nothing changes */
    hh_set_datadir(dir);
    CHECK(gmod_rsc_index("CIVDATA4.RSC") == -1, "civwin: no index without an active mod");
    got = open_read("CIVDATA4.RSC", &n);
    CHECK(got != NULL && n == n4o && memcmp(got, fo4, n) == 0, "civwin: without a mod the original is read");
    free(got);
    gmod_activate(m);
    CHECK(gmod_active() == m && gmod_rsc_index("CIVDATA4.RSC") == 4 && gmod_rsc_index("civdata1.rsc") == 1 &&
              gmod_rsc_index("CIVDATA3.RSC") == -1 && gmod_rsc_index("CIVDATA0.RSC") == -1 &&
              gmod_rsc_index("SUB\\CIVDATA4.RSC") == -1,
          "civwin: the indexes (a file read as no resource file is never served)");
    got = open_read("CIVDATA4.RSC", &n);
    if (got != NULL && rsc_parse(got, n, &mg) == 0) {
        int k200 = rsc_find(&mg, "CvPc", 200), k201 = rsc_find(&mg, "CvPc", 201), k203 = rsc_find(&mg, "CvPc", 203);
        CHECK(mg.count == 4u && k200 == 0 && k201 == 1 && k203 == 2 && rsc_find(&mg, "CvPc", 137) < 0 &&
                  rsc_find(&mg, "CvPc", 202) < 0 && is_ref(&mg.refs[3], "TEXT", 1, "orig", "Orig", 0),
              "civwin: the merged civdata4.rsc (%u references)", (unsigned)mg.count);
        CHECK(k200 == 0 && mg.refs[0].len == lsheet && memcmp(mg.refs[0].data, sheet, lsheet) == 0,
              "civwin: CvPc 200 is the mod's sheet");
        CHECK(k201 == 1 && mg.refs[1].len == ltiny && memcmp(mg.refs[1].data, tiny, ltiny) == 0,
              "civwin: CvPc 201 is the original's");
        rsc_free(&mg);
        CHECK(host_data_read("CIVDATA4.RSC", NULL, 0u, &size) == HOST_DATA_SIZE && size == n,
              "civwin: host_data_read gives the merged size (%u)", (unsigned)size);
        got2 = (uint8_t *)malloc(n);
        CHECK(got2 != NULL && host_data_read("CIVDATA4.RSC", got2, n, &size) == HOST_DATA_OK && size == n &&
                  memcmp(got, got2, n) == 0,
              "civwin: host_data_read gives the merged bytes");
        free(got2);
        {
            int fid = host_file_open("CIVDATA4.RSC", HOST_OPEN_READ, 0, 0);
            uint8_t b[8];
            CHECK(fid >= 0 && host_file_write(fid, "x", 1u) == -1 && host_file_seek(fid, 4, 0) == 4 &&
                      host_file_read(fid, b, 4u) == 4 && memcmp(b, got + 4, 4u) == 0 &&
                      host_file_seek(fid, -2, 2) == (int32_t)n - 2 && host_file_read(fid, b, 8u) == 2,
                  "civwin: the merged file is read only, seeks and reads");
            CHECK(fid >= 0 && host_file_close(fid) == 0, "civwin: closed");
        }
    } else {
        CHECK(0, "civwin: the merged civdata4.rsc opens and parses");
    }
    free(got);
    got = open_read("CIVDATA1.RSC", &n);
    CHECK(got != NULL && n == n1o && memcmp(got, fo1, n) == 0, "civwin: every resource refused: the original");
    free(got);
    got = open_read("CIVDATA2.RSC", &n);
    if (got != NULL && rsc_parse(got, n, &mg) == 0) {
        CHECK(mg.count == 1u && is_ref(&mg.refs[0], "TEXT", 5, "only", NULL, 0), "civwin: a mod-only civdata2.rsc");
        rsc_free(&mg);
    } else {
        CHECK(0, "civwin: the mod-only civdata2.rsc opens");
    }
    free(got);
    CHECK(host_file_open("CIVDATA3.RSC", HOST_OPEN_READ, 0, 0) < 0, "civwin: the refused civdata3.rsc stays missing");
    gmod_activate(NULL);
    got = open_read("CIVDATA4.RSC", &n);
    CHECK(got != NULL && n == n4o && memcmp(got, fo4, n) == 0 && gmod_active() == NULL,
          "civwin: the mod removed, the original again");
    free(got);
    gmod_notes_clear();
    hh_set_datadir(gamedata);
    free(sheet);
    free(tiny);
    free(tiny2);
    CHECK(hh_live_allocs == live, "civwin: the mod freed (%ld)", hh_live_allocs - live);
}

/* ---- the CivDOS part with the DOS copy ---------------------------------------------------------------------------- */
static uint32_t px_sum(const PdosPic *p)
{
    uint32_t s = 2166136261u, i;
    for (i = 0u; p != NULL && p->px != NULL && i < (uint32_t)p->w * p->h; i++) {
        s = (s ^ p->px[i]) * 16777619u;
    }
    return s;
}

/* opens the store with a mod of one file `as` of the bytes b (NULL: no mod): 1, and SP257.PIC's checksum */
static int store_with(const char *dosdir, const char *as, const uint8_t *b, uint32_t n, uint32_t *sum)
{
    int st;
    if (b != NULL) {
        Gmod *m = (Gmod *)host_alloc(sizeof *m);
        char err[300];
        gmod_init(m);
        if (gmod_add(m, as, b, n, err, sizeof err) != 0 || gmod_finish(m, err, sizeof err) != 0) {
            gmod_free(m);
            host_free(m);
            return 0;
        }
        gmod_activate(m);
    }
    gmod_notes_clear();
    (void)hh_set_dos_source(dosdir);
    st = pdos_assets_open();
    *sum = st == PDOS_OK ? px_sum(pdos_pic(pdos_file_id("SP257.PIC"))) : 0u;
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    gmod_activate(NULL);
    return st == PDOS_OK;
}

static void test_civdos(const char *dosdir)
{
    char path[1200];
    uint8_t *ter = NULL, *pal = NULL;
    uint32_t nter = 0u, npal = 0u, orig = 0u, ter_sum = 0u, sum = 0u;
    long live = hh_live_allocs;
    snprintf(path, sizeof path, "%s\\CIV.EXE", dosdir);
    {
        FILE *f = fopen(path, "rb");
        if (f == NULL) {
            printf("SKIP the CivDOS part: %s not found\n", path);
            return;
        }
        fclose(f);
    }
    snprintf(path, sizeof path, "%s\\TER257.PIC", dosdir);
    if (hh_read_file(path, &ter, &nter) != 0) {
        CHECK(0, "civdos: %s", path);
        return;
    }
    snprintf(path, sizeof path, "%s\\SP256.PAL", dosdir);
    if (hh_read_file(path, &pal, &npal) != 0) {
        free(ter);
        CHECK(0, "civdos: %s", path);
        return;
    }
    CHECK(store_with(dosdir, NULL, NULL, 0u, &orig), "civdos: the store opens without a mod");
    (void)hh_set_dos_source(dosdir);
    if (pdos_assets_open() == PDOS_OK) {
        ter_sum = px_sum(pdos_pic(pdos_file_id("TER257.PIC")));
    }
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    CHECK(store_with(dosdir, "x\\sp257.pic", ter, nter, &sum) && sum == ter_sum && sum != orig &&
              gmod_notes()[0] == '\0',
          "civdos: the mod's SP257.PIC (TER257.PIC's bytes) is used (%s)", gmod_notes());
    CHECK(store_with(dosdir, "SP257.PIC", ter, nter / 2u, &sum) && sum == orig &&
              strstr(gmod_notes(), "The mod's SP257.PIC cannot be decoded; the original is used.") != NULL,
          "civdos: a truncated SP257.PIC is refused (%s)", gmod_notes());
    CHECK(store_with(dosdir, "SP257.PIC", pal, npal, &sum) && sum == orig &&
              strstr(gmod_notes(), "SP257.PIC does not have the original's size or kind") != NULL,
          "civdos: a palette as SP257.PIC is refused (%s)", gmod_notes());
    CHECK(store_with(dosdir, "SP256.PAL", ter, nter, &sum) && sum == orig &&
              strstr(gmod_notes(), "SP256.PAL does not have the original's size or kind") != NULL,
          "civdos: a picture as SP256.PAL is refused (%s)", gmod_notes());
    gmod_notes_clear();
    free(ter);
    free(pal);
    CHECK(hh_live_allocs == live, "civdos: no allocation left (%ld)", hh_live_allocs - live);
}

/* ---- opt-in: the community mods of _references\mods (read in place, never copied) --------------------------------- */
static Gmod *mod_zip(const char *path, char *err, size_t n)
{
    uint8_t *zip = NULL;
    uint32_t size = 0u;
    Gmod *m;
    if (hh_read_file(path, &zip, &size) != 0) {
        return NULL;
    }
    m = (Gmod *)host_alloc(sizeof *m);
    gmod_init(m);
    if (gmod_add_zip(m, zip, size, err, n) != 0 || gmod_finish(m, err, n) != 0) {
        gmod_free(m);
        host_free(m);
        m = NULL;
    }
    free(zip);
    return m;
}

static void test_private(const char *gamedata, const char *dosdir)
{
    static const char *const win[] = {"civwin-dos-tileset-honza\\civdata4.zip",
                                      "civwin-dos-colours-lordhill\\DOSTileSetCivColours_v5.zip",
                                      "civwin-snes-lordhill\\CivWinSNES_WIP3A.zip",
                                      "civwin-counters-vaximillian\\CivWinCountersV3.zip"};
    char path[1400], err[600], text[600], orig_path[1200];
    uint8_t *orig = NULL;
    uint32_t norig = 0u, i, plain_sum = 0u, sum = 0u;
    RscMap mo;
    long live = hh_live_allocs;
    snprintf(orig_path, sizeof orig_path, "%s\\civdata4.rsc", gamedata);
    if (hh_read_file(orig_path, &orig, &norig) != 0 || rsc_parse(orig, norig, &mo) != 0) {
        printf("SKIP the community mods: %s not found\n", orig_path);
        free(orig);
        return;
    }
    hh_set_datadir(gamedata);
    for (i = 0u; i < sizeof win / sizeof win[0]; i++) {
        Gmod *m;
        RscMap mg;
        uint8_t *got;
        uint32_t n = 0u;
        snprintf(path, sizeof path, "%s\\..\\..\\..\\..\\_references\\mods\\%s", gamedata, win[i]);
        err[0] = '\0';
        gmod_notes_clear();
        m = mod_zip(path, err, sizeof err);
        if (m == NULL && err[0] == '\0') {
            printf("SKIP %s: not found\n", win[i]);
            continue;
        }
        CHECK(m != NULL, "%s: accepted (%s)", win[i], err);
        if (m == NULL) {
            continue;
        }
        gmod_describe(m, text, sizeof text);
        printf("%s: %s %s\n", win[i], text, gmod_notes());
        CHECK(strstr(text, "civdata4.rsc") != NULL && gmod_notes()[0] == '\0', "%s: civdata4.rsc, no note", win[i]);
        gmod_activate(m);
        got = open_read("CIVDATA4.RSC", &n);
        if (got != NULL && rsc_parse(got, n, &mg) == 0) {
            int k = rsc_find(&mg, "CvPc", 200), j = rsc_find(&m->map[4], "CvPc", 200);
            PbsPic pic = {0};
            int dec = k >= 0 ? pbs_cvpc_decode(mg.refs[k].data, mg.refs[k].len, 0u, &pic) : -1;
            CHECK(k >= 0 && j >= 0 && mg.refs[k].len == m->map[4].refs[j].len &&
                      memcmp(mg.refs[k].data, m->map[4].refs[j].data, mg.refs[k].len) == 0,
                  "%s: CvPc 200 is the mod's", win[i]);
            CHECK(dec == PBS_DEC_OK && pic.w == 1472u && pic.h == 400u, "%s: it decodes 1472 x 400", win[i]);
            if (dec == PBS_DEC_OK) {
                pbs_pic_free(&pic);
            }
            CHECK(mg.count == mo.count && n <= RSC_IMAGE_MAX, "%s: %u references as the original's %u, %u bytes",
                  win[i], (unsigned)mg.count, (unsigned)mo.count, (unsigned)n);
            rsc_free(&mg);
        } else {
            CHECK(0, "%s: the merged civdata4.rsc opens and parses", win[i]);
        }
        free(got);
        gmod_activate(NULL);
    }
    rsc_free(&mo);
    free(orig);
    /* the CivDOS mod */
    snprintf(path, sizeof path, "%s\\..\\..\\..\\..\\_references\\mods\\civdos-snes-lordhill\\CivDOS_SNES_Wip2.zip",
             gamedata);
    {
        char exe[1200];
        FILE *f;
        Gmod *m;
        snprintf(exe, sizeof exe, "%s\\CIV.EXE", dosdir);
        f = fopen(exe, "rb");
        if (f == NULL) {
            printf("SKIP the CivDOS mod: no DOS copy\n");
        } else {
            fclose(f);
            err[0] = '\0';
            m = mod_zip(path, err, sizeof err);
            if (m == NULL && err[0] == '\0') {
                printf("SKIP the CivDOS mod: not found\n");
            } else if (m == NULL) {
                CHECK(0, "the CivDOS mod: accepted (%s)", err);
            } else {
                gmod_describe(m, text, sizeof text);
                printf("CivDOS_SNES_Wip2.zip: %s\n", text);
                CHECK(strstr(text, "CivDOS: ") != NULL && strstr(text, "SP257.PIC") != NULL, "the CivDOS mod: %s", text);
                (void)hh_set_dos_source(dosdir);
                if (pdos_assets_open() == PDOS_OK) {
                    plain_sum = px_sum(pdos_pic(pdos_file_id("SP257.PIC")));
                }
                pdos_assets_close();
                gmod_activate(m);
                gmod_notes_clear();
                CHECK(pdos_assets_open() == PDOS_OK, "the CivDOS mod: the store opens (%s)", pdos_assets_message());
                sum = px_sum(pdos_pic(pdos_file_id("SP257.PIC")));
                printf("the CivDOS mod: notes \"%s\"\n", gmod_notes());
                CHECK(sum != plain_sum && gmod_notes()[0] == '\0', "the CivDOS mod: SP257.PIC is the mod's");
                pdos_assets_close();
                (void)hh_set_dos_source(NULL);
                gmod_activate(NULL);
            }
        }
    }
    gmod_notes_clear();
    CHECK(hh_live_allocs == live, "community mods: no allocation left (%ld)", hh_live_allocs - live);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    char dos[1100], full[1100];
    const char *gamedata = argc > 1 ? argv[1] : ".";
    const char *outdir = argc > 2 ? argv[2] : ".";
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", gamedata);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    test_parse();
    test_merge();
    test_files();
    test_civwin(outdir, gamedata);
    test_civdos(dos);
    test_private(gamedata, dos);
    CHECK(gmod_active() == NULL, "no mod at the end");
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_gmod");
}
