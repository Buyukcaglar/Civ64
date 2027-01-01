/*
 * test_mac_mods.c - headless test of the Mac's list of graphics mods (macos/mac_mods.c; CUSTOM-01/02, MODERN-57/59):
 * graphics-mods.cfg written byte for byte as present/gmodlist.c formats it (the file civ64.exe writes, so one file
 * serves both systems), a file in civ64.exe's spelling read back (CR LF, "GameData\..." entries) and written again
 * unchanged, MOD-04's graphics_mod migrated once, relative entries resolved under the per-user folder, GameData's
 * Civ-Modern found, and "Add Mod…"'s data path for a synthetic Modern pack folder: its identity (mac_mod_identity),
 * the copy into GameData (mac_mod_import), the list's entry, the saved list read back and the pack's root found again.
 *
 * Everything is written under <outdir>/macmods (never the player's ~/Library/Application Support/civ64); <gamedata>
 * is not read (the argument is taken for the suite's calling convention).
 *
 * Usage: test_mac_mods <gamedata> <outdir>.  On other systems it only says SKIP.
 */
#include <stdio.h>

#if defined(__APPLE__)
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../macos/mac_cfg.c"
#include "../macos/mac_locate.c"
#include "../macos/mac_mods.c"

/* ---- the macOS back end's services mac_locate.c calls (host_macos.m), stubbed ---- */
int hm_message_box(const char *text, const char *caption, unsigned type)
{
    (void)text;
    (void)caption;
    (void)type;
    return HM_IDCANCEL;
}

int hm_pick(const char *title, int kind, char *out, size_t n)
{
    (void)title;
    (void)kind;
    (void)out;
    (void)n;
    return 0;
}

const char *hm_alt_sound_name(int i)
{
    (void)i;
    return NULL;
}

static int g_checks;
static int g_fail;

static void check(int ok, const char *what)
{
    g_checks++;
    if (!ok) {
        g_fail++;
        printf("FAIL: %s\n", what);
    }
}

static void tree_remove(const char *p)
{
    struct stat st;
    if (lstat(p, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(p);
        struct dirent *e;
        char c[MAC_PATH];
        while (d != NULL && (e = readdir(d)) != NULL) {
            if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
            snprintf(c, sizeof c, "%s/%s", p, e->d_name);
            tree_remove(c);
        }
        if (d != NULL) closedir(d);
        (void)rmdir(p);
    } else {
        (void)unlink(p);
    }
}

static void put(const char *p, const char *text, size_t n)
{
    FILE *f = fopen(p, "wb");
    if (f != NULL) {
        if (n > 0u) (void)fwrite(text, 1u, n, f);
        fclose(f);
    }
}

/* the file's bytes (malloc'd, *n), NULL when unreadable */
static char *get(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    char *b;
    long len;
    *n = 0u;
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (char *)malloc((size_t)len + 1u);
    if (b != NULL && fread(b, 1u, (size_t)len, f) == (size_t)len) {
        *n = (size_t)len;
    } else {
        free(b);
        b = NULL;
    }
    fclose(f);
    return b;
}

static const char g_header[] =
    "# civ64 graphics mods (CUSTOM-01, docs/graphics-mods-record.md), written by civ64: selected= the entry used (1..; "
    "0 none),\r\n# one mod= line per entry and its identity's file= lines (SHA-256, name) after it\r\nversion=1\r\n";

/* a list saved and read back: the bytes are gmodlist_format's, the entries the same */
static void test_round_trip(const char *root)
{
    GmodList l, back;
    GmodId id;
    uint8_t sha[32];
    char p[MAC_PATH], err[200];
    char *text, *file;
    uint32_t tlen = 0u;
    size_t flen = 0u;
    int i;
    gmodlist_init(&l);
    gmodlist_init(&back);
    check(mac_mods_load(root, &back) == 0, "no file yet: load gives 0");
    gmodid_init(&id);
    for (i = 0; i < 32; i++) sha[i] = (uint8_t)i;
    gmodid_add(&id, "civdata4.rsc", sha);
    check(gmodlist_add(&l, "GameData/Mod-Tiles.zip", &id, err, sizeof err) == 0, "entry 1 added");
    gmodid_free(&id);
    gmodid_init(&id);
    for (i = 0; i < 32; i++) sha[i] = (uint8_t)(255 - i);
    gmodid_add_path(&id, "manifest.json", sha);
    check(gmodlist_add(&l, "/Users/someone/Packs/Civ Modern \xC3\xA9t\xC3\xA9", &id, err, sizeof err) == 1,
          "entry 2 added (a UTF-8 absolute path)");
    gmodid_free(&id);
    check(gmodlist_select(&l, 1) == 0, "entry 2 selected");
    check(mac_mods_save(root, &l) == 0, "the list saved");
    check(mac_mods_file(root, p) == 0, "the list's file name");
    text = gmodlist_format(&l, &tlen);
    file = get(p, &flen);
    check(file != NULL && flen == tlen && memcmp(file, text, tlen) == 0, "the file is gmodlist_format's bytes");
    check(file != NULL && flen > sizeof g_header - 1u && memcmp(file, g_header, sizeof g_header - 1u) == 0,
          "the file starts with civ64.exe's header, CR LF lines");
    free(file);
    host_free(text);
    snprintf(p, sizeof p, "%s/graphics-mods.cfg.tmp", root);
    check(access(p, F_OK) != 0, "no temporary file left");
    check(mac_mods_load(root, &back) == 1, "the list read back");
    check(back.count == 2u && back.selected == 1, "two entries, the second selected");
    check(back.count == 2u && strcmp(back.entries[0].path, l.entries[0].path) == 0 &&
          strcmp(back.entries[1].path, l.entries[1].path) == 0, "the paths kept");
    check(back.count == 2u && gmodid_kind(&back.entries[0].id) == GMODID_CIVWIN &&
          gmodid_kind(&back.entries[1].id) == GMODID_MODERN, "the identities' kinds kept");
    check(back.count == 2u && gmodid_subset(&back.entries[1].id, &l.entries[1].id) &&
          gmodid_subset(&l.entries[1].id, &back.entries[1].id), "the identity kept");
    gmodlist_free(&l);
    gmodlist_free(&back);
}

/* a file civ64.exe wrote (a relative "GameData\..." entry, LF-free CR LF lines) read and written again unchanged */
static void test_windows_file(const char *root)
{
    static const char tail[] =
        "selected=1\r\nmod=GameData\\Civ-Modern.zip\r\n"
        "file=00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff manifest.json\r\n"
        "file=ffeeddccbbaa99887766554433221100ffeeddccbbaa99887766554433221100 grass.png\r\n"
        "mod=C:\\Users\\Player\\Mods\\Tiles.zip\r\n"
        "file=0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f0f civdata4.rsc\r\n";
    char text[2048], p[MAC_PATH], want[MAC_PATH];
    char *file = NULL;
    size_t n, flen = 0u;
    GmodList l;
    gmodlist_init(&l);
    n = (size_t)snprintf(text, sizeof text, "%s%s", g_header, tail);
    check(mac_mods_file(root, p) == 0, "the list's file name");
    put(p, text, n);
    check(mac_mods_load(root, &l) == 1, "civ64.exe's file read");
    check(l.count == 2u && l.selected == 0, "its two entries, the first selected");
    check(l.count == 2u && gmodid_kind(&l.entries[0].id) == GMODID_MODERN, "the first a Modern pack");
    check(l.count == 2u && mac_mods_path(root, l.entries[0].path, p) == 0 &&
          snprintf(want, sizeof want, "%s/GameData/Civ-Modern.zip", root) > 0 && strcmp(p, want) == 0,
          "its relative entry resolved under the per-user folder ('\\' as '/')");
    check(mac_mods_save(root, &l) == 0, "written again");
    check(mac_mods_file(root, p) == 0 && (file = get(p, &flen)) != NULL, "read again");
    check(file != NULL && flen == n && memcmp(file, text, n) == 0, "byte for byte as civ64.exe wrote it");
    free(file);
    gmodlist_free(&l);
}

/* MOD-04's graphics_mod migrated once */
static void test_migration(const char *root)
{
    MacCfg cfg;
    GmodList l;
    char p[MAC_PATH];
    gmodlist_init(&l);
    check(mac_mods_file(root, p) == 0 && (unlink(p) == 0 || 1), "no list");
    mac_cfg_load(&cfg, root);
    check(mac_cfg_set(&cfg, "graphics_mod", "/Volumes/Mods/OldMod.zip") == 0, "the old key set");
    check(mac_mods_start(root, &cfg, &l) == 1, "migrated");
    check(l.count == 1u && l.selected == 0 && strcmp(l.entries[0].path, "/Volumes/Mods/OldMod.zip") == 0,
          "the old mod the first entry, selected");
    check(mac_cfg_get(&cfg, "graphics_mod") == NULL, "the key removed");
    check(access(p, F_OK) == 0, "the list saved");
    check(mac_cfg_set(&cfg, "graphics_mod", "/Volumes/Mods/Other.zip") == 0, "the key again");
    check(mac_mods_start(root, &cfg, &l) == 0 && l.count == 1u, "a list present: not migrated again");
    gmodlist_free(&l);
    (void)unlink(p);
}

static void test_paths(const char *root)
{
    char out[MAC_PATH], want[MAC_PATH];
    check(mac_mods_path(root, "/abs/olute.zip", out) == 0 && strcmp(out, "/abs/olute.zip") == 0, "absolute as it is");
    check(mac_mods_path(root, "", out) != 0 && out[0] == '\0', "empty refused");
    check(mac_mods_path("", "GameData/x.zip", out) != 0, "relative without a per-user folder refused");
    check(mac_mods_file("", out) != 0, "no per-user folder: no list file");
    snprintf(want, sizeof want, "%s/GameData/Mod-x.zip", root);
    check(mac_mods_entry(root, want, out) == 0 && strcmp(out, "GameData/Mod-x.zip") == 0, "GameData's file: relative");
    check(mac_mods_entry(root, "/elsewhere/Mod-x.zip", out) == 0 && strcmp(out, "/elsewhere/Mod-x.zip") == 0,
          "another file: absolute");
}

/* "Add Mod…"'s data path with a Modern pack's folder, and GameData's Civ-Modern found afterwards */
static void test_add_modern(const char *out_dir, const char *root)
{
    static const char manifest[] = "{ \"format\": \"civ64-modern-pack\", \"version\": 1, \"name\": \"Synthetic\" }\n";
    char src[MAC_PATH], p[MAC_PATH], full[MAC_PATH], rel[MAC_PATH], err[600], found[MAC_PATH], pack[MAC_PATH];
    MacWhere w;
    GmodId id;
    GmodList l, back;
    int copied = -1, at;
    memset(&w, 0, sizeof w);
    snprintf(w.user_root, sizeof w.user_root, "%s", root);
    w.quiet = 1;
    snprintf(src, sizeof src, "%s/source-pack", out_dir);
    (void)mkdir(src, 0755);
    snprintf(p, sizeof p, "%s/Inner", src);
    (void)mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/Inner/manifest.json", src);
    put(p, manifest, sizeof manifest - 1u);
    snprintf(p, sizeof p, "%s/Inner/readme.txt", src);
    put(p, "not referenced\n", 15u);
    check(mac_modern_pack(root, found) == 0, "no GameData pack yet");
    gmodid_init(&id);
    err[0] = '\0';
    check(mac_mod_identity(src, &id, err, sizeof err) == 0, "the pack's identity");
    if (err[0] != '\0') printf("  (%s)\n", err);
    check((gmodid_kind(&id) & GMODID_MODERN) != 0, "a Modern pack");
    check(mac_mod_pack_root(src, pack) == 0 && strstr(pack, "/Inner") != NULL, "its root: the manifest's folder");
    err[0] = '\0';
    check(mac_mod_import(&w, src, &id, full, rel, &copied, err, sizeof err) == 0, "copied into GameData");
    if (err[0] != '\0') printf("  (%s)\n", err);
    check(copied == 1 && strcmp(rel, "GameData/Civ-Modern.zip") == 0, "as GameData/Civ-Modern.zip");
    gmodlist_init(&l);
    gmodlist_init(&back);
    at = gmodlist_add(&l, rel, &id, err, sizeof err);
    check(at == 0 && gmodlist_select(&l, at) == 0 && mac_mods_save(root, &l) == 0, "the entry listed and saved");
    check(mac_mods_load(root, &back) == 1 && back.count == 1u && back.selected == 0, "read back");
    check(back.count == 1u && mac_mods_path(root, back.entries[0].path, p) == 0 && strcmp(p, full) == 0,
          "the entry resolves to the archive");
    check(back.count == 1u && mac_mod_pack_root(p, pack) == 0 && strcmp(pack, full) == 0, "the archive is the pack");
    check(mac_modern_pack(root, found) == 1 && strcmp(found, full) == 0, "GameData's Civ-Modern found");
    check(mac_mods_entry(root, found, p) == 0 && strcmp(p, rel) == 0, "its entry is the import's");
    {
        GmodId again;
        gmodid_init(&again);
        check(mac_mod_identity(full, &again, err, sizeof err) == 0 && gmodlist_find(&back, &again) == 0,
              "the archive's identity is the listed one (a second Add finds it)");
        gmodid_free(&again);
    }
    gmodid_free(&id);
    gmodlist_free(&l);
    gmodlist_free(&back);
}

int main(int argc, char **argv)
{
    char out[MAC_PATH], root[MAC_PATH];
    if (argc < 3 || realpath(argv[2], out) == NULL) {
        printf("usage: test_mac_mods <gamedata> <outdir>\n");
        return 2;
    }
    strncat(out, "/macmods", sizeof out - strlen(out) - 1u);
    tree_remove(out);
    (void)mkdir(out, 0755);
    snprintf(root, sizeof root, "%s/user", out);
    (void)mkdir(root, 0755);
    test_round_trip(root);
    test_windows_file(root);
    test_migration(root);
    test_paths(root);
    test_add_modern(out, root);
    printf("%s test_mac_mods: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
#else
int main(void)
{
    printf("SKIP test_mac_mods: macOS only\n");
    return 0;
}
#endif
