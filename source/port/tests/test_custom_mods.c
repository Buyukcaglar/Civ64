/*
 * test_custom_mods.c - the list of graphics mods and their identities (CUSTOM-01, CUSTOM-02; present/gmodlist.c,
 * docs/graphics-mods-record.md).
 *
 * Synthetic vectors (no game or mod byte): the identity's names (the last path component in ASCII lower case, other
 * bytes kept) and digests (FIPS 180-4 "abc"), a member given twice kept once, the identity of an opened mod (its
 * files' game spellings); the list: duplicates refused when the new identity is a subset of or equal to an entry's
 * ("This mod is already in the list as <entry name>."), a superset, another name and other bytes accepted, an empty
 * identity never a duplicate; paths compared ignoring ASCII case, separators and a trailing separator; the
 * selection (none, a bad index, removal before and of the selected entry); the deep copy; the file's text round trip
 * (UTF-8 paths, an entry without identity, the selection) and its tolerance (a byte-order mark, LF ends, comments,
 * unknown keys, a file= line before any mod=, bad hex, a selection out of range); MOD-04's graphics_mod migrated
 * into an absent list only.
 *
 * Opt-in (skipped when absent): the four CivWin community mods of _references\mods (read in place, never copied):
 * each identity is civdata4.rsc alone, the four differ, and each is refused a second time.
 *
 * Usage: test_custom_mods <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/gmod.h"
#include "../present/gmodlist.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

/* a digest whose bytes are all v (a stand-in member) */
static const uint8_t *fake(int v)
{
    static uint8_t s[8][32];
    memset(s[v & 7], v, 32u);
    return s[v & 7];
}

static void id_of(GmodId *id, const char *const *names, const int *vals, int n)
{
    int i;
    gmodid_init(id);
    for (i = 0; i < n; i++) {
        gmodid_add(id, names[i], fake(vals[i]));
    }
}

static int has(const GmodId *id, const char *name, const uint8_t *sha)
{
    uint32_t i;
    for (i = 0u; i < id->count; i++) {
        if (strcmp(id->items[i].name, name) == 0 && memcmp(id->items[i].sha, sha, 32u) == 0) {
            return 1;
        }
    }
    return 0;
}

static void digest(const char *s, uint8_t out[32])
{
    Sha256 c;
    sha256_init(&c);
    sha256_update(&c, (const uint8_t *)s, strlen(s));
    sha256_final(&c, out);
}

static void test_identity(void)
{
    static const char abc[] = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    GmodId id, a, b;
    Gmod *m;
    char hex[65], err[300];
    uint8_t sha[32], sha_abc[32];
    int i;
    gmodid_init(&id);
    gmodid_add_data(&id, "Mods/Sub\\CivData4.RSC", (const uint8_t *)"abc", 3u);
    for (i = 0; i < 32; i++) {
        snprintf(hex + 2 * i, 3, "%02x", id.count == 1u ? id.items[0].sha[i] : 0u);
    }
    CHECK(id.count == 1u && strcmp(id.items[0].name, "civdata4.rsc") == 0 && strcmp(hex, abc) == 0,
          "name: the last component in lower case, the SHA-256 of the bytes (%s %s)",
          id.count > 0u ? id.items[0].name : "-", hex);
    gmodid_add(&id, "C:SP256.PAL", fake(1));
    gmodid_add(&id, "pack/\xC3\x84RT.PNG", fake(2));
    gmodid_add(&id, "SP256.pal", fake(1));          /* the same member again */
    gmodid_add(&id, "sp256.pal", fake(3));          /* the same name, other bytes: another member */
    gmodid_sort(&id);
    CHECK(id.count == 4u && has(&id, "sp256.pal", fake(1)) && has(&id, "sp256.pal", fake(3)) &&
              has(&id, "\xC3\x84rt.png", fake(2)),
          "names: after ':' too, non-ASCII bytes kept, a repeat once (%u members)", (unsigned)id.count);
    gmodid_free(&id);
    /* MODERN-03c: a Modern pack's members by their paths (gmodid_add_path): '\' as '/', ASCII in lower case */
    gmodid_init(&id);
    gmodid_add_path(&id, "Sub\\Dir/B.PNG", fake(4));
    gmodid_add_path(&id, "b.png", fake(4));
    gmodid_add_path(&id, "sub/dir/b.png", fake(4));  /* the same member again */
    gmodid_sort(&id);
    CHECK(id.count == 2u && has(&id, "sub/dir/b.png", fake(4)) && has(&id, "b.png", fake(4)),
          "gmodid_add_path: the path kept with '/' in lower case, a repeat once (%u members)", (unsigned)id.count);
    gmodid_free(&id);
    /* subsets of unsorted identities */
    {
        static const char *const na[] = {"b", "a"}, *const nb[] = {"c", "a", "b", "a"};
        static const int va[] = {2, 1}, vb[] = {3, 1, 2, 1};
        id_of(&a, na, va, 2);
        id_of(&b, nb, vb, 4);
        CHECK(gmodid_subset(&a, &b) && !gmodid_subset(&b, &a) && gmodid_subset(&a, &a), "subset: a in b, b not in a");
        gmodid_sort(&b);
        CHECK(b.count == 3u, "sort: the repeat removed (%u)", (unsigned)b.count);
        gmodid_free(&a);
        gmodid_init(&a);
        CHECK(gmodid_subset(&a, &b) && !gmodid_subset(&b, &a), "subset: the empty identity is in every one");
        gmodid_free(&a);
        gmodid_free(&b);
    }
    /* an opened mod's identity: its files' game spellings in lower case */
    m = (Gmod *)host_alloc(sizeof *m);
    gmod_init(m);
    err[0] = '\0';
    CHECK(gmod_add(m, "Folder/CIVDATA4.RSC", (const uint8_t *)"abc", 3u, err, sizeof err) == 0 &&
              gmod_add(m, "sp256.pal", (const uint8_t *)"x", 1u, err, sizeof err) == 0 &&
              gmod_add(m, "readme.txt", (const uint8_t *)"r", 1u, err, sizeof err) == 0,
          "the mod's files (%s)", err);
    gmodid_init(&id);
    gmodid_of_gmod(&id, m);
    digest("x", sha);
    digest("abc", sha_abc);
    CHECK(id.count == 2u && id.sorted && has(&id, "civdata4.rsc", sha_abc) && has(&id, "sp256.pal", sha),
          "gmodid_of_gmod: civdata4.rsc and sp256.pal, the readme not a member (%u)", (unsigned)id.count);
    for (i = 0; i < (int)id.count; i++) {
        CHECK(strcmp(id.items[i].name, "civdata4.rsc") == 0 || strcmp(id.items[i].name, "sp256.pal") == 0,
              "gmodid_of_gmod: member %s", id.items[i].name);
    }
    gmodid_free(&id);
    gmod_free(m);
    host_free(m);
}

/* CUSTOM-03: an identity's kind (gmodid_kind): CivWin by civdata0..4.rsc, CivDOS by its picture and palette files,
   both, a Modern pack by its manifest.json whatever its other members, nothing for an empty or unknown identity */
static void test_kind(void)
{
    static const char *const win[] = {"civdata4.rsc"};
    static const char *const dos[] = {"sp256.pal", "readme.txt"};
    static const char *const both[] = {"civdata0.rsc", "sp256.pal"};
    static const char *const modern[] = {"terrain/grass.png", "manifest.json", "civdata4.rsc"};
    static const char *const other[] = {"civdata5.rsc", "readme.txt"};
    static const int vals[] = {1, 2, 3};
    GmodId id;
    id_of(&id, win, vals, 1);
    CHECK(gmodid_kind(&id) == GMODID_CIVWIN, "kind: civdata4.rsc is CivWin (%d)", gmodid_kind(&id));
    gmodid_free(&id);
    id_of(&id, dos, vals, 2);
    CHECK(gmodid_kind(&id) == GMODID_CIVDOS, "kind: sp256.pal is CivDOS (%d)", gmodid_kind(&id));
    gmodid_free(&id);
    id_of(&id, both, vals, 2);
    CHECK(gmodid_kind(&id) == (GMODID_CIVWIN | GMODID_CIVDOS), "kind: both (%d)", gmodid_kind(&id));
    gmodid_free(&id);
    id_of(&id, modern, vals, 3);
    CHECK(gmodid_kind(&id) == GMODID_MODERN, "kind: manifest.json is a Modern pack (%d)", gmodid_kind(&id));
    gmodid_free(&id);
    id_of(&id, other, vals, 2);
    CHECK(gmodid_kind(&id) == 0, "kind: civdata5.rsc and a readme are nothing (%d)", gmodid_kind(&id));
    gmodid_free(&id);
    gmodid_init(&id);
    CHECK(gmodid_kind(&id) == 0 && gmodid_kind(NULL) == 0, "kind: an empty identity and NULL are nothing");
    gmodid_free(&id);
}

static void test_duplicates(void)
{
    static const char *const nb[] = {"civdata4.rsc", "sp256.pal"};
    static const int vb[] = {1, 2};
    static const char *const nc[] = {"civdata4.rsc", "sp256.pal", "sp257.pic"};
    static const int vc[] = {1, 2, 3};
    static const char *const n1[] = {"civdata4.rsc"};
    static const int v1[] = {1}, v9[] = {5};
    static const char *const n3[] = {"civdata3.rsc"};
    GmodList l;
    GmodId a, b, c, d, e, none;
    char err[300];
    gmodlist_init(&l);
    id_of(&b, nb, vb, 2);
    id_of(&a, n1, v1, 1);
    id_of(&c, nc, vc, 3);
    id_of(&d, n3, v1, 1);                           /* the same bytes under another name */
    id_of(&e, n1, v9, 1);                           /* the same name, other bytes */
    gmodid_init(&none);
    CHECK(gmodlist_add(&l, "C:\\Mods\\b.zip", &b, err, sizeof err) == 0, "add b");
    err[0] = '\0';
    CHECK(gmodlist_add(&l, "C:\\Mods\\a", &a, err, sizeof err) == -1 &&
              strcmp(err, "This mod is already in the list as b.zip.") == 0,
          "a subset is refused (%s)", err);
    err[0] = '\0';
    CHECK(gmodlist_add(&l, "D:\\elsewhere\\copy of b\\", &b, err, sizeof err) == -1 &&
              strcmp(err, "This mod is already in the list as b.zip.") == 0,
          "an equal set at another path is refused (%s)", err);
    CHECK(gmodlist_add(&l, "C:\\Mods\\c", &c, err, sizeof err) == 1, "a superset is not refused (%s)", err);
    CHECK(gmodlist_add(&l, "C:\\Mods\\d", &d, err, sizeof err) == 2, "the same bytes under another name: added");
    CHECK(gmodlist_add(&l, "C:\\Mods\\e", &e, err, sizeof err) == 3, "the same name, other bytes: added");
    CHECK(gmodlist_find(&l, &a) == 0 && gmodlist_find(&l, &c) == 1 && gmodlist_find(&l, &none) == -1,
          "find: the first entry containing the identity; never the empty one");
    CHECK(gmodlist_add(&l, "C:\\Mods\\unknown", &none, err, sizeof err) == 4 &&
              gmodlist_add(&l, "C:\\Mods\\unknown2", NULL, err, sizeof err) == 5,
          "an empty identity is never a duplicate");
    CHECK(gmodlist_add(&l, "", &c, err, sizeof err) == -1 && l.count == 6u, "an empty path is refused");
    CHECK(l.selected == -1, "adding selects nothing");
    gmodlist_free(&l);
    /* an entry of unknown identity contains nothing */
    gmodlist_init(&l);
    (void)gmodlist_add(&l, "C:\\migrated", NULL, err, sizeof err);
    CHECK(gmodlist_add(&l, "C:\\Mods\\a", &a, err, sizeof err) == 1, "an entry without identity holds nothing");
    gmodlist_free(&l);
    gmodid_free(&a);
    gmodid_free(&b);
    gmodid_free(&c);
    gmodid_free(&d);
    gmodid_free(&e);
}

static void test_selection(void)
{
    GmodList l, k;
    char name[64];
    gmodlist_init(&l);
    (void)gmodlist_add(&l, "C:\\Mods\\One.zip", NULL, NULL, 0u);
    (void)gmodlist_add(&l, "C:/Mods/Two/", NULL, NULL, 0u);
    (void)gmodlist_add(&l, "C:\\Mods\\Three", NULL, NULL, 0u);
    CHECK(gmodlist_selected(&l) == NULL, "none selected at first");
    CHECK(gmodlist_select(&l, 2) == 0 && gmodlist_selected(&l) == &l.entries[2], "select 2");
    CHECK(gmodlist_select(&l, 3) == -1 && gmodlist_select(&l, -2) == -1 && l.selected == 2, "a bad index: unchanged");
    CHECK(gmodlist_remove(&l, 0) == 0 && l.selected == 1 && strcmp(gmodlist_selected(&l)->path, "C:\\Mods\\Three") == 0,
          "removing an earlier entry: the selection follows its entry");
    CHECK(gmodlist_remove(&l, 1) == 0 && l.selected == -1 && l.count == 1u, "removing the selected one: none");
    CHECK(gmodlist_remove(&l, 5) == -1, "removing a bad index");
    (void)gmodlist_add(&l, "C:\\Mods\\Three", NULL, NULL, 0u);
    CHECK(gmodlist_index_of_path(&l, "c:\\mods\\two") == 0 && gmodlist_index_of_path(&l, "C:\\MODS\\THREE\\") == 1 &&
              gmodlist_index_of_path(&l, "C:\\Mods\\Thre") == -1,
          "paths: ASCII case, '/' and '\\' alike, a trailing separator ignored");
    gmodlist_entry_name("C:\\Mods\\One.zip", name, sizeof name);
    CHECK(strcmp(name, "One.zip") == 0, "entry name of a ZIP (%s)", name);
    gmodlist_entry_name("C:/Mods/Two/", name, sizeof name);
    CHECK(strcmp(name, "Two") == 0, "entry name of a folder with a trailing separator (%s)", name);
    gmodlist_entry_name("plain", name, sizeof name);
    CHECK(strcmp(name, "plain") == 0, "entry name without a folder (%s)", name);
    CHECK(gmodlist_select(&l, -1) == 0 && gmodlist_selected(&l) == NULL, "select none");
    (void)gmodlist_select(&l, 1);
    gmodlist_init(&k);
    gmodlist_copy(&k, &l);
    (void)gmodlist_remove(&l, 1);
    CHECK(k.count == 2u && k.selected == 1 && strcmp(k.entries[1].path, "C:\\Mods\\Three") == 0 &&
              k.entries[1].path != NULL,
          "the copy is deep: unchanged by the original's removal");
    gmodlist_free(&k);
    gmodlist_free(&l);
}

static int same_list(const GmodList *x, const GmodList *y)
{
    uint32_t i, j;
    if (x->count != y->count || x->selected != y->selected) {
        return 0;
    }
    for (i = 0u; i < x->count; i++) {
        const GmodId *a = &x->entries[i].id, *b = &y->entries[i].id;
        if (strcmp(x->entries[i].path, y->entries[i].path) != 0 || a->count != b->count) {
            return 0;
        }
        for (j = 0u; j < a->count; j++) {
            if (strcmp(a->items[j].name, b->items[j].name) != 0 || memcmp(a->items[j].sha, b->items[j].sha, 32u) != 0) {
                return 0;
            }
        }
    }
    return 1;
}

static void test_file(void)
{
    static const char *const n0[] = {"civdata4.rsc"}, *const n1[] = {"sp257.pic", "SP256.PAL", "name with = and space"};
    static const int v0[] = {1}, v1[] = {3, 2, 4};
    GmodList l, r;
    GmodId a, b;
    char *text, *text2;
    uint32_t len = 0u, len2 = 0u;
    char buf[1200];
    gmodlist_init(&l);
    gmodlist_init(&r);
    id_of(&a, n0, v0, 1);
    id_of(&b, n1, v1, 3);
    (void)gmodlist_add(&l, "C:\\Mods\\DOS Tileset\\civdata4.zip", &a, NULL, 0u);
    (void)gmodlist_add(&l, "D:\\Mods\\\xC3\x9Cn\xC3\xAF" "code F\xC3\xB6lder", &b, NULL, 0u);
    (void)gmodlist_add(&l, "E:\\migrated", NULL, NULL, 0u);
    (void)gmodlist_select(&l, 1);
    text = gmodlist_format(&l, &len);
    CHECK(text != NULL && strlen(text) == len && strstr(text, "\r\nselected=2\r\n") != NULL &&
              strstr(text, "\r\nmod=E:\\migrated\r\n") != NULL && strstr(text, "version=1\r\n") != NULL,
          "format: selected counted from 1, CR LF lines");
    CHECK(strstr(text, "file=0101010101010101010101010101010101010101010101010101010101010101 civdata4.rsc\r\n") != NULL,
          "format: file=<sha256> <name>");
    gmodlist_parse(&r, text, len);
    CHECK(same_list(&l, &r), "round trip: paths, identities, the selection");
    text2 = gmodlist_format(&r, &len2);
    CHECK(len == len2 && memcmp(text, text2, len) == 0, "round trip: the same text again");
    host_free(text2);
    host_free(text);
    (void)gmodlist_select(&l, -1);
    text = gmodlist_format(&l, &len);
    gmodlist_parse(&r, text, len);
    CHECK(strstr(text, "\r\nselected=0\r\n") != NULL && r.selected == -1 && same_list(&l, &r), "round trip: none");
    host_free(text);
    /* tolerance */
    snprintf(buf, sizeof buf,
             "\xEF\xBB\xBF# a comment\nfile=%064d civdata4.rsc\nselected=2\ncolour=red\nmod=\nmod=C:\\a\n"
             "file=0202020202020202020202020202020202020202020202020202020202020202 sp256.pal\n"
             "file=zz02020202020202020202020202020202020202020202020202020202020202 bad.hex\n"
             "file=0202020202020202020202020202020202020202020202020202020202020202\n"
             "mod=C:\\b\nno equals sign\n",
             0);
    gmodlist_parse(&r, buf, strlen(buf));
    CHECK(r.count == 2u && r.selected == 1 && strcmp(r.entries[0].path, "C:\\a") == 0 &&
              r.entries[0].id.count == 1u && strcmp(r.entries[0].id.items[0].name, "sp256.pal") == 0 &&
              r.entries[1].id.count == 0u,
          "parse: a byte-order mark, LF ends, comments, unknown keys, an empty mod=, a file= line before any mod=, bad "
          "hex and a file= line without a name ignored (%u entries)",
          (unsigned)r.count);
    snprintf(buf, sizeof buf, "selected=7\r\nmod=C:\\a\r\nselected=x\r\n");
    gmodlist_parse(&r, buf, strlen(buf));
    CHECK(r.count == 1u && r.selected == -1, "parse: a selection out of range is none");
    gmodlist_parse(&r, "", 0u);
    CHECK(r.count == 0u && r.selected == -1, "parse: an empty file");
    gmodlist_free(&r);
    gmodlist_free(&l);
    gmodid_free(&a);
    gmodid_free(&b);
}

static void test_migration(void)
{
    GmodList l;
    GmodId a;
    static const char *const n0[] = {"civdata4.rsc"};
    static const int v0[] = {1};
    gmodlist_init(&l);
    CHECK(gmodlist_migrate(&l, 1, "C:\\old", NULL) == 0 && l.count == 0u, "migration: not into a list file that exists");
    CHECK(gmodlist_migrate(&l, 0, "", NULL) == 0 && gmodlist_migrate(&l, 0, NULL, NULL) == 0 && l.count == 0u,
          "migration: no old key");
    CHECK(gmodlist_migrate(&l, 0, "C:\\old\\mod.zip", NULL) == 1 && l.count == 1u && l.selected == 0 &&
              strcmp(l.entries[0].path, "C:\\old\\mod.zip") == 0 && l.entries[0].id.count == 0u,
          "migration: the first entry, selected, identity not known");
    CHECK(gmodlist_migrate(&l, 0, "C:\\other", NULL) == 0 && l.count == 1u, "migration: never into a list with entries");
    gmodlist_free(&l);
    id_of(&a, n0, v0, 1);
    CHECK(gmodlist_migrate(&l, 0, "C:\\old", &a) == 1 && l.entries[0].id.count == 1u, "migration: with an identity");
    gmodlist_free(&l);
    gmodid_free(&a);
}

/* ---- opt-in: the CivWin community mods of _references\mods ------------------------------------------------------ */
static void test_private(const char *gamedata)
{
    static const char *const win[] = {"civwin-dos-tileset-honza\\civdata4.zip",
                                      "civwin-dos-colours-lordhill\\DOSTileSetCivColours_v5.zip",
                                      "civwin-snes-lordhill\\CivWinSNES_WIP3A.zip",
                                      "civwin-counters-vaximillian\\CivWinCountersV3.zip"};
    GmodList l;
    char path[1400], err[600];
    int i, found = 0;
    gmodlist_init(&l);
    for (i = 0; i < 4; i++) {
        uint8_t *zip = NULL;
        uint32_t size = 0u;
        Gmod *m;
        GmodId id;
        snprintf(path, sizeof path, "%s\\..\\..\\..\\..\\_references\\mods\\%s", gamedata, win[i]);
        if (hh_read_file(path, &zip, &size) != 0) {
            printf("SKIP %s: not found\n", win[i]);
            continue;
        }
        found++;
        m = (Gmod *)host_alloc(sizeof *m);
        gmod_init(m);
        gmodid_init(&id);
        err[0] = '\0';
        if (gmod_add_zip(m, zip, size, err, sizeof err) == 0) {
            gmodid_of_gmod(&id, m);
        }
        free(zip);
        gmod_free(m);
        host_free(m);
        CHECK(id.count == 1u && strcmp(id.items[0].name, "civdata4.rsc") == 0, "%s: civdata4.rsc alone (%s)", win[i],
              err);
        CHECK(gmodlist_add(&l, path, &id, err, sizeof err) >= 0, "%s: added beside the others (%s)", win[i], err);
        err[0] = '\0';
        CHECK(gmodlist_add(&l, "C:\\again", &id, err, sizeof err) == -1 &&
                  strstr(err, "This mod is already in the list as ") == err,
              "%s: refused a second time (%s)", win[i], err);
        gmodid_free(&id);
    }
    if (found == 0) {
        printf("SKIP the community mods: none found\n");
    }
    gmodlist_free(&l);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    const char *gamedata = argc > 1 ? argv[1] : ".";
    test_identity();
    test_kind();
    test_duplicates();
    test_selection();
    test_file();
    test_migration();
    test_private(gamedata);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_custom_mods");
}
