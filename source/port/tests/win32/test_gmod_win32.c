/*
 * test_gmod_win32.c - Win32-headless test of the graphics mod's Windows parts (MOD-01, MOD-02; win64/civ64_locate.h
 * civ64_mod_open, platform/win32/host_win32.c host_file_open and host_data_read; docs/graphics-mods-record.md).
 *
 * Synthetic files only, written under <outdir>\gmod-w32: a mod folder found by name at any depth (a readme ignored),
 * a file of the folder given in its place, the same name in two folders refused, a folder without a mod refused, a
 * missing path refused; a data directory whose civdata4.rsc the host serves merged with an active mod (read only,
 * host_data_read the same bytes) and as it is again without the mod.  CUSTOM-01, CUSTOM-02: the list's file in a
 * per-user folder of the test (absent, saved, read back with an identity, no .tmp left), MOD-04's graphics_mod migrated
 * from a civ64.cfg written there (the key gone at the next save, never migrated into a list that exists), identities
 * by civ64_mod_identity: a CivDOS folder, a Modern pack's folder, a file of it and the same pack as a stored ZIP (equal
 * identities; the ZIP refused beside the folder), a ZIP whose manifest.json lacks the Modern marker (its CivWin file),
 * no mod and a missing path refused.  Opt-in (skipped when absent): a community mod's ZIP of _references\mods read in
 * place by civ64_mod_open and civ64_mod_identity.
 *
 * Usage: w32_test_gmod_win32 <gamedata> <outdir>
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../../platform/w16/host.h"
#include "../../platform/w16/sha256.h"
#include "../../platform/win32/host_win32.h"
#include "../../present/gmod.h"
#include "../../present/gmodlist.h"
#include "../../res/rscmerge.h"
#include "../../res/zip.h"
#include "../../win64/civ64_locate.h"
#include "../pbs_testdata.h"

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

static void put(const wchar_t *dir, const wchar_t *name, const void *b, DWORD n)
{
    wchar_t p[CIV64_PATH];
    HANDLE h;
    DWORD w = 0;
    swprintf(p, CIV64_PATH, L"%ls\\%ls", dir, name);
    h = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        (void)WriteFile(h, b, n, &w, NULL);
        CloseHandle(h);
    }
}

static void dir(const wchar_t *a, const wchar_t *b, wchar_t out[CIV64_PATH])
{
    swprintf(out, CIV64_PATH, L"%ls\\%ls", a, b);
    (void)CreateDirectoryW(out, NULL);
}

static int opens(const wchar_t *path, char *text, size_t n, char *err, size_t en)
{
    Gmod *m = (Gmod *)host_alloc(sizeof *m);
    int r;
    gmod_init(m);
    err[0] = '\0';
    r = civ64_mod_open(path, m, err, en);
    text[0] = '\0';
    if (r == 0) {
        gmod_describe(m, text, n);
    }
    gmod_free(m);
    host_free(m);
    return r;
}

static void test_open(const wchar_t *root, const char *gamedata)
{
    wchar_t m1[CIV64_PATH], deep[CIV64_PATH], m2[CIV64_PATH], a[CIV64_PATH], b[CIV64_PATH], m3[CIV64_PATH];
    wchar_t p[CIV64_PATH];
    char text[400], err[400], zip[1200];
    static const char readme[] = "a readme";
    dir(root, L"m1", m1);
    dir(m1, L"sub", p);
    dir(p, L"deeper", deep);
    put(m1, L"readme.txt", readme, sizeof readme - 1u);
    put(deep, L"sp256.pal", "x", 1u);
    CHECK(opens(m1, text, sizeof text, err, sizeof err) == 0 && strcmp(text, "CivDOS: SP256.PAL.") == 0,
          "folder: a palette two folders down is found (%s%s)", text, err);
    swprintf(p, CIV64_PATH, L"%ls\\readme.txt", m1);
    CHECK(opens(p, text, sizeof text, err, sizeof err) == 0 && strcmp(text, "CivDOS: SP256.PAL.") == 0,
          "folder: a file of the folder stands for its folder (%s%s)", text, err);
    dir(root, L"m2", m2);
    dir(m2, L"a", a);
    dir(m2, L"b", b);
    put(a, L"SP257.PIC", "x", 1u);
    put(b, L"sp257.pic", "y", 1u);
    CHECK(opens(m2, text, sizeof text, err, sizeof err) == -1 && (strstr(err, "more than one SP257.PIC") != NULL || strstr(err, "more than one sp257.pic") != NULL),
          "folder: the same name twice is refused (%s)", err);
    dir(root, L"m3", m3);
    put(m3, L"readme.txt", readme, sizeof readme - 1u);
    CHECK(opens(m3, text, sizeof text, err, sizeof err) == -1 && strstr(err, "holds no graphics mod") != NULL,
          "folder: no mod file is refused (%s)", err);
    swprintf(p, CIV64_PATH, L"%ls\\missing", root);
    CHECK(opens(p, text, sizeof text, err, sizeof err) == -1 && err[0] != '\0', "a missing path is refused (%s)", err);
    snprintf(zip, sizeof zip, "%s\\..\\..\\..\\..\\_references\\mods\\civwin-dos-tileset-honza\\civdata4.zip", gamedata);
    if (GetFileAttributesA(zip) == INVALID_FILE_ATTRIBUTES) {
        printf("SKIP the community mod ZIP: %s not found\n", zip);
    } else {
        MultiByteToWideChar(CP_ACP, 0, zip, -1, p, CIV64_PATH);
        CHECK(opens(p, text, sizeof text, err, sizeof err) == 0 && strcmp(text, "CivWin: civdata4.rsc.") == 0,
              "a community mod's ZIP (%s%s)", text, err);
    }
}

/* the whole file through host_file_open (READ): malloc, or NULL */
static uint8_t *read_all(const char *name, uint32_t *n)
{
    int fid = host_file_open(name, HOST_OPEN_READ, 0, 0);
    int32_t size;
    uint8_t *b;
    if (fid < 0) {
        return NULL;
    }
    size = host_file_size(fid);
    b = (uint8_t *)malloc(size > 0 ? (size_t)size : 1u);
    if (b == NULL || size < 0 || host_file_read(fid, b, (uint32_t)size) != size) {
        free(b);
        (void)host_file_close(fid);
        return NULL;
    }
    CHECK(host_file_write(fid, "x", 1u) < 0 || gmod_active() == NULL, "the merged file is read only");
    (void)host_file_close(fid);
    *n = (uint32_t)size;
    return b;
}

static void test_serve(const wchar_t *root)
{
    static uint8_t fo[1024], fm[1024];
    const Res o[] = {{"TEXT", 1, (const uint8_t *)"orig", 4u}, {"STR#", 3, (const uint8_t *)"s3", 2u}};
    const Res d[] = {{"TEXT", 1, (const uint8_t *)"mod!", 4u}, {"TEXT", 2, (const uint8_t *)"new", 3u}};
    wchar_t data[CIV64_PATH];
    uint32_t no = rsc_build(fo, o, 2), nm = rsc_build(fm, d, 2), n = 0u, size = 0u;
    uint8_t *got, *got2;
    char err[300];
    Gmod *m = (Gmod *)host_alloc(sizeof *m);
    RscMap mg;
    dir(root, L"data", data);
    put(data, L"CIVDATA4.RSC", fo, no);
    CHECK(hw_set_datadir(data) == 0, "the data directory");
    gmod_init(m);
    CHECK(gmod_add(m, "civdata4.rsc", fm, nm, err, sizeof err) == 0 && gmod_finish(m, err, sizeof err) == 0,
          "the mod (%s)", err);
    got = read_all("civdata4.rsc", &n);
    CHECK(got != NULL && n == no && memcmp(got, fo, no) == 0, "without an active mod: the original");
    free(got);
    gmod_activate(m);
    got = read_all("civdata4.rsc", &n);
    if (got != NULL && rsc_parse(got, n, &mg) == 0) {
        int k1 = rsc_find(&mg, "TEXT", 1), k2 = rsc_find(&mg, "TEXT", 2), k3 = rsc_find(&mg, "STR#", 3);
        CHECK(mg.count == 3u && k1 >= 0 && k2 >= 0 && k3 >= 0 && memcmp(mg.refs[k1].data, "mod!", 4u) == 0 &&
                  memcmp(mg.refs[k2].data, "new", 3u) == 0 && memcmp(mg.refs[k3].data, "s3", 2u) == 0,
              "with the mod: TEXT 1 the mod's, TEXT 2 added, STR# 3 the original's");
        rsc_free(&mg);
        got2 = (uint8_t *)malloc(n);
        CHECK(host_data_read("CIVDATA4.RSC", NULL, 0u, &size) == HOST_DATA_SIZE && size == n && got2 != NULL &&
                  host_data_read("CIVDATA4.RSC", got2, n, &size) == HOST_DATA_OK && memcmp(got, got2, n) == 0,
              "host_data_read: the same merged bytes");
        free(got2);
    } else {
        CHECK(0, "with the mod: civdata4.rsc opens and parses");
    }
    free(got);
    gmod_activate(NULL);
    got = read_all("CIVDATA4.RSC", &n);
    CHECK(got != NULL && n == no && memcmp(got, fo, no) == 0, "the mod removed: the original again");
    free(got);
}

/* ---- CUSTOM-01, CUSTOM-02: the list's file, the migration of graphics_mod, identities of folders and ZIPs ---- */
static void le16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void le32(uint8_t *p, uint32_t v)
{
    le16(p, v);
    le16(p + 2, v >> 16);
}

/* a ZIP of n stored entries into out: its length */
static uint32_t stored_zip(uint8_t *out, const char *const *names, const char *const *data, int n)
{
    uint32_t p = 0u, cd, off[16], crc[16], len[16];
    int i;
    for (i = 0; i < n; i++) {
        uint32_t nl = (uint32_t)strlen(names[i]);
        len[i] = (uint32_t)strlen(data[i]);
        crc[i] = zip_crc32(0u, (const uint8_t *)data[i], len[i]);
        off[i] = p;
        memset(out + p, 0, 30u);
        le32(out + p, 0x04034B50u);
        le16(out + p + 4, 20u);
        le16(out + p + 12, 0x21u);
        le32(out + p + 14, crc[i]);
        le32(out + p + 18, len[i]);
        le32(out + p + 22, len[i]);
        le16(out + p + 26, nl);
        memcpy(out + p + 30, names[i], nl);
        memcpy(out + p + 30 + nl, data[i], len[i]);
        p += 30u + nl + len[i];
    }
    cd = p;
    for (i = 0; i < n; i++) {
        uint32_t nl = (uint32_t)strlen(names[i]);
        memset(out + p, 0, 46u);
        le32(out + p, 0x02014B50u);
        le16(out + p + 4, 20u);
        le16(out + p + 6, 20u);
        le16(out + p + 14, 0x21u);
        le32(out + p + 16, crc[i]);
        le32(out + p + 20, len[i]);
        le32(out + p + 24, len[i]);
        le16(out + p + 28, nl);
        le32(out + p + 42, off[i]);
        memcpy(out + p + 46, names[i], nl);
        p += 46u + nl;
    }
    memset(out + p, 0, 22u);
    le32(out + p, 0x06054B50u);
    le16(out + p + 8, (uint32_t)n);
    le16(out + p + 10, (uint32_t)n);
    le32(out + p + 12, p - cd);
    le32(out + p + 16, cd);
    return p + 22u;
}

static void sha_of(const char *s, uint8_t out[32])
{
    Sha256 c;
    sha256_init(&c);
    sha256_update(&c, (const uint8_t *)s, strlen(s));
    sha256_final(&c, out);
}

static int has(const GmodId *id, const char *name, const char *data)
{
    uint8_t sha[32];
    uint32_t i;
    sha_of(data, sha);
    for (i = 0u; i < id->count; i++) {
        if (strcmp(id->items[i].name, name) == 0 && memcmp(id->items[i].sha, sha, 32u) == 0) {
            return 1;
        }
    }
    return 0;
}

static void test_list(const wchar_t *root)
{
    static Civ64Cfg cfg;
    wchar_t users[CIV64_PATH], p[CIV64_PATH], m1[CIV64_PATH];
    char m1u[CIV64_PATH * 3], line[CIV64_PATH * 3 + 32], err[300];
    GmodList l, r;
    GmodId id;
    FILE *f;
    dir(root, L"user", users);
    swprintf(p, CIV64_PATH, L"%ls\\graphics-mods.cfg", users);
    (void)DeleteFileW(p);
    swprintf(p, CIV64_PATH, L"%ls\\civ64.cfg", users);
    (void)DeleteFileW(p);
    gmodlist_init(&l);
    gmodlist_init(&r);
    CHECK(civ64_mods_load(users, &l) == 0 && l.count == 0u, "no list file: absent, empty");
    CHECK(civ64_mods_save(L"", &l) == -1, "no per-user folder: not saved");
    /* the migration of MOD-04's graphics_mod (the folder m1 of test_open) */
    swprintf(m1, CIV64_PATH, L"%ls\\m1", root);
    CHECK(civ64_mods_utf8(m1, m1u, sizeof m1u) == 0, "the path in UTF-8");
    snprintf(line, sizeof line, "graphics_mod=%s\r\nwheel_zoom=0\r\n", m1u);
    f = _wfopen(p, L"wb");
    if (f != NULL) {
        fputs(line, f);
        fclose(f);
    }
    civ64_cfg_load(&cfg, users);
    CHECK(civ64_mods_start(users, &cfg, &l) == 1 && l.count == 1u && l.selected == 0 &&
              strcmp(l.entries[0].path, m1u) == 0 && l.entries[0].id.count == 0u,
          "migration: graphics_mod is the first entry, selected");
    CHECK(civ64_cfg_get(&cfg, "graphics_mod") == NULL && civ64_cfg_get(&cfg, "wheel_zoom") != NULL,
          "migration: the old key gone from the settings in memory, the others kept");
    CHECK(civ64_cfg_save(&cfg) == 0, "civ64.cfg saved");
    civ64_cfg_load(&cfg, users);
    CHECK(civ64_cfg_get(&cfg, "graphics_mod") == NULL && civ64_cfg_get(&cfg, "wheel_zoom") != NULL,
          "migration: the next save of civ64.cfg has no graphics_mod");
    CHECK(civ64_mods_load(users, &r) == 1 && r.count == 1u && r.selected == 0 && strcmp(r.entries[0].path, m1u) == 0,
          "migration: the list file written");
    /* a list file that exists: never migrated again */
    (void)civ64_cfg_set(&cfg, "graphics_mod", L"C:\\another");
    CHECK(civ64_mods_start(users, &cfg, &l) == 0 && l.count == 1u && civ64_cfg_get(&cfg, "graphics_mod") != NULL,
          "a list file that exists: graphics_mod not migrated");
    /* the identity, stored and read back */
    gmodid_init(&id);
    err[0] = '\0';
    CHECK(civ64_mod_identity(m1, &id, err, sizeof err) == 0 && id.count == 1u && has(&id, "sp256.pal", "x"),
          "identity of a CivDOS folder: sp256.pal alone, the readme not a member (%s)", err);
    CHECK(gmodlist_set_id(&l, 0, &id) == 0 && civ64_mods_save(users, &l) == 0 && civ64_mods_load(users, &r) == 1 &&
              r.entries[0].id.count == 1u && has(&r.entries[0].id, "sp256.pal", "x"),
          "the identity through the file");
    swprintf(p, CIV64_PATH, L"%ls\\graphics-mods.cfg.tmp", users);
    CHECK(GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES, "no .tmp file left");
    gmodid_free(&id);
    gmodlist_free(&l);
    gmodlist_free(&r);
}

static void test_identity(const wchar_t *root, const char *gamedata)
{
    static const char *const names[] = {"pack/manifest.json", "pack/A.png", "pack/sub/b.PNG", "pack/readme.txt"};
    static const char *const data[] = {"{\"format\": \"civ64-modern-pack\", \"version\": 1, \"assets\": [{\"id\": \"a\", "
                                       "\"pic\": 1, \"file\": \"A.png\"}, {\"id\": \"b\", \"pic\": 2, \"file\": \"sub/b.PNG\"}, "
                                       "{\"id\": \"m\", \"pic\": 3, \"file\": \"missing.png\"}]}",
                                       "A", "B", "r"};
    static const char *const plain_names[] = {"MANIFEST.JSON", "civdata4.rsc"};
    static const char *const plain_data[] = {"{\"format\": \"something else\"}", "w"};
    static uint8_t zip[4096];
    wchar_t pack[CIV64_PATH], sub[CIV64_PATH], p[CIV64_PATH], plain[CIV64_PATH];
    char err[600], zpath[1200];
    GmodId a, b;
    GmodList l;
    uint32_t n;
    dir(root, L"pack", pack);
    dir(pack, L"sub", sub);
    put(pack, L"manifest.json", data[0], (DWORD)strlen(data[0]));
    put(pack, L"A.png", "A", 1u);
    put(sub, L"b.PNG", "B", 1u);
    put(pack, L"readme.txt", "r", 1u);
    gmodid_init(&a);
    gmodid_init(&b);
    err[0] = '\0';
    /* MODERN-03c: manifest.json and the files it references (pmod_manifest_files), by their paths in lower case; the
     * readme is no member, a missing referenced file is left out */
    CHECK(civ64_mod_identity(pack, &a, err, sizeof err) == 0 && a.count == 3u && has(&a, "manifest.json", data[0]) &&
              has(&a, "a.png", "A") && has(&a, "sub/b.png", "B") && !has(&a, "readme.txt", "r"),
          "a Modern pack's folder: manifest.json and its referenced files, paths in lower case (%u; %s)",
          (unsigned)a.count, err);
    put(pack, L"readme.txt", "changed", 7u);
    CHECK(civ64_mod_identity(pack, &b, err, sizeof err) == 0 && gmodid_subset(&a, &b) && gmodid_subset(&b, &a),
          "a file the manifest does not reference changes nothing");
    put(sub, L"b.PNG", "C", 1u);
    CHECK(civ64_mod_identity(pack, &b, err, sizeof err) == 0 && !gmodid_subset(&a, &b),
          "a referenced file changed: another identity");
    put(sub, L"b.PNG", "B", 1u);
    put(pack, L"readme.txt", "r", 1u);
    swprintf(p, CIV64_PATH, L"%ls\\A.png", pack);
    CHECK(civ64_mod_identity(p, &b, err, sizeof err) == 0 && gmodid_subset(&a, &b) && gmodid_subset(&b, &a),
          "a file of the pack's folder stands for its folder");
    n = stored_zip(zip, names, data, 4);
    put(root, L"pack.zip", zip, n);
    swprintf(p, CIV64_PATH, L"%ls\\pack.zip", root);
    err[0] = '\0';
    CHECK(civ64_mod_identity(p, &b, err, sizeof err) == 0 && gmodid_subset(&a, &b) && gmodid_subset(&b, &a),
          "the same pack as a ZIP: the same identity (%u; %s)", (unsigned)b.count, err);
    gmodlist_init(&l);
    {
        char u[CIV64_PATH * 3];
        (void)civ64_mods_utf8(pack, u, sizeof u);
        CHECK(gmodlist_add(&l, u, &a, err, sizeof err) == 0, "the pack's folder added");
        err[0] = '\0';
        CHECK(gmodlist_add(&l, "C:\\pack.zip", &b, err, sizeof err) == -1 &&
                  strcmp(err, "This mod is already in the list as pack.") == 0,
              "its ZIP refused (%s)", err);
    }
    gmodlist_free(&l);
    /* a manifest.json without the marker: not a Modern pack, so the CivWin file is the identity */
    n = stored_zip(zip, plain_names, plain_data, 2);
    put(root, L"plain.zip", zip, n);
    swprintf(plain, CIV64_PATH, L"%ls\\plain.zip", root);
    err[0] = '\0';
    CHECK(civ64_mod_identity(plain, &b, err, sizeof err) == 0 && b.count == 1u && has(&b, "civdata4.rsc", "w"),
          "a ZIP whose manifest.json is not a Modern pack's: its CivWin file (%u; %s)", (unsigned)b.count, err);
    swprintf(p, CIV64_PATH, L"%ls\\m3", root);
    CHECK(civ64_mod_identity(p, &b, err, sizeof err) == -1 && strstr(err, "holds no graphics mod") != NULL &&
              b.count == 0u,
          "no mod: refused, the identity empty (%s)", err);
    swprintf(p, CIV64_PATH, L"%ls\\missing", root);
    CHECK(civ64_mod_identity(p, &b, err, sizeof err) == -1 && b.count == 0u, "a missing path (%s)", err);
    snprintf(zpath, sizeof zpath, "%s\\..\\..\\..\\..\\_references\\mods\\civwin-dos-tileset-honza\\civdata4.zip",
             gamedata);
    if (GetFileAttributesA(zpath) == INVALID_FILE_ATTRIBUTES) {
        printf("SKIP the community mod ZIP's identity: not found\n");
    } else {
        MultiByteToWideChar(CP_ACP, 0, zpath, -1, p, CIV64_PATH);
        CHECK(civ64_mod_identity(p, &b, err, sizeof err) == 0 && b.count == 1u &&
                  strcmp(b.items[0].name, "civdata4.rsc") == 0,
              "a community mod's ZIP: civdata4.rsc (%s)", err);
    }
    gmodid_free(&a);
    gmodid_free(&b);
}

/* CUSTOM-03: where a Custom entry's Modern pack is opened from (civ64_mod_pack_root): a ZIP itself; a folder, or a file
   in it, the folder of its shallowest manifest.json holding the marker; none without one.  civ64_narrow_path: the
   path pmod's narrow API opens.  Runs after test_identity (its pack folder and ZIP). */
static void test_pack_root(const wchar_t *root)
{
    static const char marked[] = "{\"format\": \"civ64-modern-pack\", \"version\": 1}";
    wchar_t outer[CIV64_PATH], inner[CIV64_PATH], p[CIV64_PATH], got[CIV64_PATH], want[CIV64_PATH];
    char narrow[CIV64_PATH * 2], expect[CIV64_PATH * 2];
    swprintf(p, CIV64_PATH, L"%ls\\pack.zip", root);
    CHECK(civ64_mod_pack_root(p, got) == 0 && wcscmp(got, p) == 0, "a ZIP: itself (%ls)", got);
    swprintf(want, CIV64_PATH, L"%ls\\pack", root);
    CHECK(civ64_mod_pack_root(want, got) == 0 && wcscmp(got, want) == 0, "a pack's folder: itself (%ls)", got);
    swprintf(p, CIV64_PATH, L"%ls\\pack\\manifest.json", root);
    CHECK(civ64_mod_pack_root(p, got) == 0 && wcscmp(got, want) == 0, "its manifest.json: its folder (%ls)", got);
    swprintf(p, CIV64_PATH, L"%ls\\pack\\sub\\b.PNG", root);
    CHECK(civ64_mod_pack_root(p, got) == -1, "a file in a subfolder: its folder holds no manifest.json, none");
    dir(root, L"outer", outer);
    dir(outer, L"Civ-Modern", inner);
    put(inner, L"manifest.json", marked, (DWORD)strlen(marked));
    CHECK(civ64_mod_pack_root(outer, got) == 0 && wcscmp(got, inner) == 0,
          "a folder holding the pack one level down: the pack's folder (%ls)", got);
    put(outer, L"readme.txt", "r", 1u);
    swprintf(p, CIV64_PATH, L"%ls\\readme.txt", outer);
    CHECK(civ64_mod_pack_root(p, got) == 0 && wcscmp(got, inner) == 0, "a file beside it: the same (%ls)", got);
    swprintf(p, CIV64_PATH, L"%ls\\m3", root);
    (void)CreateDirectoryW(p, NULL);
    CHECK(civ64_mod_pack_root(p, got) == -1 && got[0] == 0, "a folder without a pack: none");
    swprintf(p, CIV64_PATH, L"%ls\\missing", root);
    CHECK(civ64_mod_pack_root(p, got) == -1 && civ64_mod_pack_root(L"", got) == -1, "a missing or empty path: none");
    CHECK(civ64_narrow_path(inner, narrow, sizeof narrow) == 0 &&
              WideCharToMultiByte(CP_ACP, 0, inner, -1, expect, (int)sizeof expect, NULL, NULL) > 0 &&
              strcmp(narrow, expect) == 0,
          "civ64_narrow_path: an ASCII path as it is (%s)", narrow);
    CHECK(civ64_narrow_path(inner, narrow, 0u) == -1 && civ64_narrow_path(NULL, narrow, sizeof narrow) == -1,
          "civ64_narrow_path: no room or no path refused");
}

/* MODERN-59: civ64_mod_import copies a mod into GameData as one archive.  Runs after test_pack_root (its pack folder,
 * pack.zip, plain.zip and the CivDOS folder m1). */
static int same(const GmodId *a, const GmodId *b)
{
    return a->count > 0u && gmodid_subset(a, b) && gmodid_subset(b, a);
}

static int imports(const Civ64Where *w, const wchar_t *src, wchar_t out[CIV64_PATH], wchar_t rel[CIV64_PATH],
                   int *copied, GmodId *id, char *err, size_t n)
{
    GmodId got;
    int r;
    gmodid_free(id);
    gmodid_init(id);
    err[0] = '\0';
    if (civ64_mod_identity(src, id, err, n) != 0) return -2;
    r = civ64_mod_import(w, src, id, out, rel, copied, err, n);
    if (r != 0) return r;
    gmodid_init(&got);
    r = civ64_mod_identity(out, &got, err, n) == 0 && same(&got, id) ? 0 : -3;   /* the archive holds the same mod */
    gmodid_free(&got);
    return r;
}

static void test_import(const wchar_t *root, const char *gamedata)
{
    static const char *const other_names[] = {"civdata4.rsc"};
    static const char *const other_data[] = {"another"};
    static uint8_t zip[1024];
    static const char *const community[] = {"civwin-dos-tileset-honza\\civdata4.zip",
                                            "civwin-dos-colours-lordhill\\DOSTileSetCivColours_v5.zip",
                                            "civwin-snes-lordhill\\CivWinSNES_WIP3A.zip",
                                            "civwin-counters-vaximillian\\CivWinCountersV3.zip"};
    Civ64Where w;
    wchar_t p[CIV64_PATH], out[CIV64_PATH], rel[CIV64_PATH], first[CIV64_PATH], o2[CIV64_PATH];
    char err[600];
    GmodId id;
    int copied = -1, i;
    uint32_t n;
    memset(&w, 0, sizeof w);
    dir(root, L"exe", w.exe_dir);
    w.quiet = 1;
    gmodid_init(&id);
    {
        /* a fresh GameData (an earlier run's archives removed) */
        WIN32_FIND_DATAW fd;
        HANDLE h;
        swprintf(p, CIV64_PATH, L"%ls\\GameData\\*", w.exe_dir);
        h = FindFirstFileW(p, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    swprintf(p, CIV64_PATH, L"%ls\\GameData\\%ls", w.exe_dir, fd.cFileName);
                    (void)DeleteFileW(p);
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    /* a Modern pack's folder: Civ-Modern.zip, made with the GameData folder */
    swprintf(p, CIV64_PATH, L"%ls\\pack", root);
    CHECK(imports(&w, p, out, rel, &copied, &id, err, sizeof err) == 0 && copied == 1 &&
              wcscmp(rel, L"GameData\\Civ-Modern.zip") == 0,
          "a Modern pack's folder: copied as GameData\\Civ-Modern.zip (%ls; %s)", rel, err);
    wcscpy(first, out);
    /* the same pack as a ZIP: the archive there is used again */
    swprintf(p, CIV64_PATH, L"%ls\\pack.zip", root);
    CHECK(imports(&w, p, out, rel, &copied, &id, err, sizeof err) == 0 && copied == 0 && wcscmp(out, first) == 0,
          "the same pack's ZIP: the GameData archive used again (%ls; %s)", rel, err);
    /* a CivDOS mod's folder, then a file of it */
    swprintf(p, CIV64_PATH, L"%ls\\m1", root);
    CHECK(imports(&w, p, out, rel, &copied, &id, err, sizeof err) == 0 && copied == 1 &&
              wcscmp(rel, L"GameData\\Mod-m1.zip") == 0,
          "a CivDOS mod's folder: one archive Mod-m1.zip (%ls; %s)", rel, err);
    swprintf(p, CIV64_PATH, L"%ls\\m1\\readme.txt", root);
    CHECK(imports(&w, p, out, rel, &copied, &id, err, sizeof err) == 0 && copied == 0 &&
              wcscmp(rel, L"GameData\\Mod-m1.zip") == 0,
          "a file of that folder: the same archive (%ls; %s)", rel, err);
    /* a CivWin mod's ZIP: copied as it is */
    swprintf(p, CIV64_PATH, L"%ls\\plain.zip", root);
    CHECK(imports(&w, p, out, rel, &copied, &id, err, sizeof err) == 0 && copied == 1 &&
              wcscmp(rel, L"GameData\\Mod-plain.zip") == 0,
          "a CivWin mod's ZIP: copied as Mod-plain.zip (%ls; %s)", rel, err);
    {
        HANDLE a = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        HANDLE b = CreateFileW(out, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        LARGE_INTEGER sa, sb;
        CHECK(a != INVALID_HANDLE_VALUE && b != INVALID_HANDLE_VALUE && GetFileSizeEx(a, &sa) && GetFileSizeEx(b, &sb) &&
                  sa.QuadPart == sb.QuadPart,
              "the ZIP's copy has its size");
        if (a != INVALID_HANDLE_VALUE) CloseHandle(a);
        if (b != INVALID_HANDLE_VALUE) CloseHandle(b);
    }
    /* another mod of the same name: " (2)" */
    dir(root, L"other", o2);
    n = stored_zip(zip, other_names, other_data, 1);
    put(o2, L"plain.zip", zip, n);
    swprintf(p, CIV64_PATH, L"%ls\\plain.zip", o2);
    CHECK(imports(&w, p, out, rel, &copied, &id, err, sizeof err) == 0 && copied == 1 &&
              wcscmp(rel, L"GameData\\Mod-plain (2).zip") == 0,
          "another mod of the same name: Mod-plain (2).zip (%ls; %s)", rel, err);
    /* a ZIP already in GameData: used where it is */
    wcscpy(p, out);
    CHECK(imports(&w, p, out, rel, &copied, &id, err, sizeof err) == 0 && copied == 0 && wcscmp(out, p) == 0 &&
              wcscmp(rel, L"GameData\\Mod-plain (2).zip") == 0,
          "an archive in GameData: used where it is (%ls; %s)", rel, err);
    /* nothing half-written is left */
    swprintf(p, CIV64_PATH, L"%ls\\GameData\\civ64-import-partial.zip", w.exe_dir);
    CHECK(GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES, "no temporary file is left in GameData");
    /* a missing path */
    swprintf(p, CIV64_PATH, L"%ls\\missing.zip", root);
    err[0] = '\0';
    CHECK(civ64_mod_import(&w, p, &id, out, rel, &copied, err, sizeof err) == -1 || copied == 0,
          "a missing mod is not imported (%s)", err);
    /* opt-in: the community mods of _references\mods, each one archive */
    for (i = 0; i < 4; i++) {
        char z[1200];
        snprintf(z, sizeof z, "%s\\..\\..\\..\\..\\_references\\mods\\%s", gamedata, community[i]);
        if (GetFileAttributesA(z) == INVALID_FILE_ATTRIBUTES) {
            printf("SKIP the community mod %s: not found\n", community[i]);
            continue;
        }
        MultiByteToWideChar(CP_ACP, 0, z, -1, p, CIV64_PATH);
        CHECK(imports(&w, p, out, rel, &copied, &id, err, sizeof err) == 0 && copied == 1 &&
                  wcsncmp(rel, L"GameData\\Mod-", 13) == 0,
              "community mod %s: one archive in GameData (%ls; %s)", community[i], rel, err);
    }
    gmodid_free(&id);
}

int main(int argc, char **argv)
{
    wchar_t out[CIV64_PATH], root[CIV64_PATH];
    if (argc < 3) {
        printf("usage: w32_test_gmod_win32 <gamedata> <outdir>\n");
        return 2;
    }
    hw_set_quiet(1);
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, out, CIV64_PATH);
    dir(out, L"gmod-w32", root);
    test_open(root, argv[1]);
    test_serve(root);
    test_list(root);
    test_identity(root, argv[1]);
    test_pack_root(root);                      /* CUSTOM-03 */
    test_import(root, argv[1]);                /* MODERN-59 */
    printf("%s test_gmod_win32: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
