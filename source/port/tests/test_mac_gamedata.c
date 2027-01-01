/*
 * test_mac_gamedata.c - headless test of GAMEDATA-61 on the Mac (macos/mac_locate.c: mac_data_import, the start-up
 * lookup with the migration of the Mac 1.2.5 state, the Options pick mac_locate_edition_choose; the twin of
 * tests/win32/test_gamedata_win32.c and test_locate.c).
 *
 * Everything is written under <outdir>/macgd (a fake application folder and per-user folders; never the player's
 * ~/Library/Application Support/civ64); the sources are only read: the Windows files of <gamedata> (build/gamedata),
 * the DOS files of build/dosdata (skipped when absent) and synthetic WAV files.  The dialogs are the test's hooks
 * (mac_locate_set_ui) and stubs of the macOS back end's hm_message_box / hm_pick.
 *
 * Usage: test_mac_gamedata <gamedata> <outdir>.  On other systems it only says SKIP.
 */
#include <stdio.h>

#if defined(__APPLE__)
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../macos/mac_cfg.c"
#include "../macos/mac_locate.c"

/* ---- the macOS back end's services mac_locate.c calls (host_macos.m), stubbed ---- */
static int g_boxes;                            /* hm_message_box calls (the Windows question) */
static int g_said;                             /* say() messages through the hook */
static char g_last_said[2048];
static char g_pick_path[MAC_PATH];             /* the next pick's answer; empty: Cancel */

int hm_message_box(const char *text, const char *caption, unsigned type)
{
    (void)text;
    (void)caption;
    (void)type;
    g_boxes++;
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

static const char *const g_names[HM_ALT_N] = {
    "airnuke.wav", "alex.wav",  "cannon.wav", "ceas.wav",   "eliz.wav",   "fred.wav",     "gand.wav",    "geng.wav",
    "hama.wav",    "linc.wav",  "lose2.wav",  "mao.wav",    "mont.wav",   "napo.wav",     "opening.wav", "rams.wav",
    "shak.wav",    "stal.wav",  "s_beep.wav", "s_land.wav", "s_nuke.wav", "they_die.wav", "we_die.wav",  "wintune.wav"};

const char *hm_alt_sound_name(int i)
{
    return i >= 0 && i < HM_ALT_N ? g_names[i] : NULL;
}

static int t_pick(const char *title, int kind, char out[MAC_PATH])
{
    (void)title;
    (void)kind;
    if (g_pick_path[0] == '\0') {
        return 0;
    }
    strcpy(out, g_pick_path);
    return 1;
}

static void t_say(const char *text)
{
    g_said++;
    snprintf(g_last_said, sizeof g_last_said, "%s", text);
}

/* ---- checks ---- */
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

static char g_out[MAC_PATH];
static char g_win[MAC_PATH];                   /* <gamedata> */
static char g_dos[MAC_PATH];                   /* build/dosdata, empty when absent */

static void pj(char out[MAC_PATH], const char *a, const char *b)
{
    snprintf(out, MAC_PATH, "%s/%s", a, b);
}

static void mkd(const char *p)
{
    (void)mkdir(p, 0755);
}

static void put(const char *p, const void *b, uint32_t n)
{
    FILE *f = fopen(p, "wb");
    if (f != NULL) {
        if (n > 0u) (void)fwrite(b, 1u, n, f);
        fclose(f);
    }
}

static uint8_t *slurp(const char *p, uint32_t *n)
{
    uint8_t *d = NULL;
    return read_file(p, 0x7FFFFFFFu, &d, n) == 0 ? d : NULL;
}

static void file_hash(const char *p, char hex[65])
{
    uint32_t n = 0u;
    uint8_t *d = slurp(p, &n);
    if (d == NULL) {
        strcpy(hex, "none");
        return;
    }
    sha256_hex(d, n, hex);
    free(d);
}

/* every regular file of `from` copied into `to` (made) */
static void copy_dir(const char *from, const char *to)
{
    DIR *d = opendir(from);
    struct dirent *e;
    mkd(to);
    if (d == NULL) return;
    while ((e = readdir(d)) != NULL) {
        char a[MAC_PATH], b[MAC_PATH];
        uint32_t n = 0u;
        uint8_t *x;
        pj(a, from, e->d_name);
        if (!is_file(a)) continue;
        pj(b, to, e->d_name);
        x = slurp(a, &n);
        if (x != NULL) put(b, x, n);
        free(x);
    }
    closedir(d);
}

/* the ZIP's entries: count, and whether `name` is one (ASCII case ignored) */
static int zip_count(const char *p, const char *name, int *has)
{
    uint32_t n = 0u;
    uint8_t *d = slurp(p, &n);
    ZipArchive z;
    char zerr[600];
    int c = -1;
    *has = 0;
    if (d != NULL && zip_open(&z, d, n, zerr, sizeof zerr) == 0) {
        c = (int)z.count;
        *has = name != NULL && zip_find(&z, name) >= 0;
        zip_close(&z);
    }
    free(d);
    return c;
}

static void where_in(MacWhere *w, const char *name)
{
    char base[MAC_PATH];
    memset(w, 0, sizeof *w);
    pj(base, g_out, name);
    mkd(base);
    pj(w->exe_dir, base, "app");
    pj(w->user_root, base, "user");
    mkd(w->exe_dir);
    mkd(w->user_root);
    w->quiet = 1;
}

static int imp(const MacWhere *w, int ed, const char *path, char out[MAC_PATH], int *copied, char *err)
{
    return mac_data_import(w, ed, path, out, copied, err, 1024u);
}

static void make_wav(const char *p, int valid)
{
    uint8_t b[64];
    memset(b, 0, sizeof b);
    memcpy(b, "RIFF", 4);
    b[4] = 56;
    memcpy(b + 8, "WAVE", 4);
    memcpy(b + 12, "fmt ", 4);
    b[16] = 16;
    b[20] = 1;                                 /* PCM */
    b[22] = valid ? 1 : 0;                     /* channels: 0 is not a sound */
    b[24] = 0x11;
    b[25] = 0x2B;                              /* 11025 Hz */
    memcpy(b + 36, "data", 4);
    b[40] = 20;
    put(p, b, sizeof b);
}

/* ---- per edition ---- */
static void test_windows(void)
{
    MacWhere w;
    char out[MAC_PATH], err[1024], h1[65], h2[65], p[MAC_PATH], partial[MAC_PATH];
    int copied = -1, has = 0, r;
    where_in(&w, "win");
    r = imp(&w, MAC_ED_WINDOWS, g_win, out, &copied, err);
    CHECK(r == 0 && copied == 1, "Windows: the folder copied (%d %d: %s)", r, copied, err);
    pj(p, w.user_root, "GameData/Civ-Windows.zip");
    CHECK(strcmp(out, p) == 0, "Windows: the archive is GameData/Civ-Windows.zip (%s)", out);
    CHECK(zip_count(out, "civ.exe", &has) == 30 && has, "Windows: 30 files with civ.exe at the root");
    CHECK(zip_count(out, "s_nuke.wav", &has) == 30 && !has, "Windows: no s_nuke.wav");
    CHECK(zip_count(out, "civ.prf", &has) == 30 && !has, "Windows: no civ.prf");
    CHECK(zip_count(out, "setup.exe", &has) == 30 && !has, "Windows: no setup.exe");
    pj(partial, w.user_root, "GameData/civ64-import-partial.zip");
    CHECK(!is_file(partial), "Windows: no partial file left");
    file_hash(out, h1);
    pj(p, g_win, "civ.exe");
    r = imp(&w, MAC_ED_WINDOWS, p, out, &copied, err);   /* the same files again (civ.exe of the folder) */
    file_hash(out, h2);
    CHECK(r == 0 && copied == 0 && strcmp(h1, h2) == 0, "Windows: the same files used again, unchanged");
    {
        char again[MAC_PATH];
        strcpy(again, out);
        r = imp(&w, MAC_ED_WINDOWS, again, out, &copied, err);
        CHECK(r == 0 && copied == 0 && strcmp(again, out) == 0, "Windows: the archive itself used in place");
    }
    if (g_dos[0] != '\0') {
        r = imp(&w, MAC_ED_WINDOWS, g_dos, out, &copied, err);
        file_hash(p, h2);
        pj(p, w.user_root, "GameData/Civ-Windows.zip");
        file_hash(p, h2);
        CHECK(r != 0 && strstr(err, "not the pinned version") != NULL && strcmp(h1, h2) == 0,
              "Windows: the DOS CIV.EXE refused, the archive unchanged (%s)", err);
    }
    pj(p, g_out, "no-such-folder");
    r = imp(&w, MAC_ED_WINDOWS, p, out, &copied, err);
    CHECK(r != 0 && strstr(err, "cannot be found") != NULL, "Windows: a missing path refused (%s)", err);
    CHECK(!is_file(partial), "Windows: no partial file after the refusals");
}

static void test_dos(void)
{
    MacWhere w;
    char out[MAC_PATH], err[1024], h1[65], h2[65];
    int copied = -1, has = 0, r;
    if (g_dos[0] == '\0') {
        printf("SKIP: build/dosdata absent: the DOS cases not run\n");
        return;
    }
    where_in(&w, "dos");
    r = imp(&w, MAC_ED_DOS, g_dos, out, &copied, err);
    CHECK(r == 0 && copied == 1, "DOS: the folder copied (%s)", err);
    CHECK(zip_count(out, "CIV.EXE", &has) > 150 && has, "DOS: every req file, CIV.EXE at the root");
    file_hash(out, h1);
    r = imp(&w, MAC_ED_DOS, g_dos, out, &copied, err);
    file_hash(out, h2);
    CHECK(r == 0 && copied == 0 && strcmp(h1, h2) == 0, "DOS: the same files used again");
    r = imp(&w, MAC_ED_DOS, g_win, out, &copied, err);
    CHECK(r != 0, "DOS: the Windows civ.exe refused (%s)", err);
}

static void test_music(char wavs[MAC_PATH])
{
    MacWhere w;
    char out[MAC_PATH], err[1024], p[MAC_PATH];
    int copied = -1, has = 0, r;
    where_in(&w, "music");
    pj(wavs, g_out, "music/wavs");
    mkd(wavs);
    pj(p, wavs, "opening.wav");
    make_wav(p, 1);
    pj(p, wavs, "Wintune.WAV");
    make_wav(p, 1);
    pj(p, wavs, "alex.wav");
    make_wav(p, 0);                            /* not a valid WAV: left out */
    pj(p, wavs, "notes.wav");
    make_wav(p, 1);                            /* not one of the 24 names: left out */
    r = imp(&w, MAC_ED_MUSIC, wavs, out, &copied, err);
    CHECK(r == 0 && copied == 1, "music: copied (%s)", err);
    CHECK(zip_count(out, "opening.wav", &has) == 2 && has, "music: the 2 valid WAVs of the 24 names");
    CHECK(zip_count(out, "alex.wav", &has) == 2 && !has, "music: the invalid WAV left out");
    pj(p, g_out, "music/empty");
    mkd(p);
    r = imp(&w, MAC_ED_MUSIC, p, out, &copied, err);
    CHECK(r != 0 && strstr(err, "none of the game's 24 sound files") != NULL, "music: a folder without them refused");
}

/* the first 1.3 start of a Mac 1.2.5 player: remembered windows_data / dos_data / music_data copied in silently */
static void test_migration(const char *wavs)
{
    static MacCfg cfg, again;
    static MacFound f;
    MacWhere w;
    char err[1024], p[MAC_PATH], q[MAC_PATH];
    int r;
    where_in(&w, "migrate");
    mac_cfg_load(&cfg, w.user_root);
    (void)mac_cfg_set(&cfg, "windows_data", g_win);
    if (g_dos[0] != '\0') (void)mac_cfg_set(&cfg, "dos_data", g_dos);
    (void)mac_cfg_set(&cfg, "dos_ask", "never");
    (void)mac_cfg_set(&cfg, "music_data", wavs);
    (void)mac_cfg_set(&cfg, "graphics", "dos");
    CHECK(mac_cfg_save(&cfg) == 0, "migration: civ64.cfg written");
    g_boxes = 0;
    r = mac_locate(NULL, NULL, &w, &cfg, &f, err, sizeof err);
    CHECK(r == 0, "migration: found (%s)", err);
    CHECK(g_boxes == 0, "migration: nothing asked");
    CHECK(f.win_src == MAC_SRC_ZIP, "migration: Windows from GameData (src %d)", f.win_src);
    pj(p, w.user_root, "CivWin");
    CHECK(strcmp(f.win_dir, p) == 0, "migration: the data directory is CivWin (%s)", f.win_dir);
    pj(q, p, "civ.exe");
    CHECK(is_file(q), "migration: civ.exe extracted into CivWin");
    pj(q, p, "civ.prf");
    CHECK(is_file(q), "migration: the old folder's civ.prf copied into CivWin");
    pj(q, w.user_root, "GameData/Civ-Windows.zip");
    CHECK(is_file(q), "migration: Civ-Windows.zip made");
    CHECK(mac_cfg_get(&cfg, "windows_data") == NULL && mac_cfg_get(&cfg, "music_data") == NULL,
          "migration: the location keys removed");
    if (g_dos[0] != '\0') {
        CHECK(f.dos_src == MAC_SRC_ZIP && f.dos_zip != NULL, "migration: DOS from GameData/Civ-DOS.zip");
        CHECK(mac_cfg_get(&cfg, "dos_data") == NULL, "migration: dos_data removed");
    }
    CHECK(f.ams_src == MAC_SRC_ZIP && f.ams_count == 2, "migration: music from CustomMusicSfx.zip (%d %d)", f.ams_src,
          f.ams_count);
    CHECK(mac_cfg_get(&cfg, "graphics") != NULL, "migration: other keys kept");
    mac_cfg_load(&again, w.user_root);
    CHECK(mac_cfg_get(&again, "windows_data") == NULL && mac_cfg_get(&again, "music_data") == NULL &&
              mac_cfg_get(&again, "graphics") != NULL,
          "migration: civ64.cfg saved without the location keys");
    mac_found_free(&f);
    /* the next start: GameData only */
    r = mac_locate(NULL, NULL, &w, &again, &f, err, sizeof err);
    CHECK(r == 0 && f.win_src == MAC_SRC_ZIP && f.ams_src == MAC_SRC_ZIP, "migration: the next start reads GameData");
    mac_found_free(&f);
}

/* 1.2.5's extracted CivWin (from a remembered ZIP since gone): copied in, the saves kept in place */
static void test_extracted(void)
{
    static MacCfg cfg;
    static MacFound f;
    MacWhere w;
    char err[1024], civwin[MAC_PATH], p[MAC_PATH];
    int r;
    where_in(&w, "extracted");
    pj(civwin, w.user_root, "CivWin");
    copy_dir(g_win, civwin);
    pj(p, civwin, "CIVIL7.SAV");
    put(p, "a save", 6u);
    mac_cfg_load(&cfg, w.user_root);
    (void)mac_cfg_set(&cfg, "windows_data", "/no/such/CivWin.zip");
    r = mac_locate(NULL, "none", &w, &cfg, &f, err, sizeof err);
    CHECK(r == 0 && f.win_src == MAC_SRC_ZIP && strcmp(f.win_dir, civwin) == 0,
          "1.2.5 CivWin: adopted (%d %d %s)", r, f.win_src, err);
    pj(p, w.user_root, "GameData/Civ-Windows.zip");
    CHECK(is_file(p), "1.2.5 CivWin: Civ-Windows.zip made");
    pj(p, civwin, "CIVIL7.SAV");
    CHECK(is_file(p), "1.2.5 CivWin: the save kept");
    mac_found_free(&f);
}

/* 1.2.5's CivWin.zip next to the application */
static void test_next_to_app(void)
{
    static MacCfg cfg;
    static MacFound f;
    MacWhere w;
    char err[1024], p[MAC_PATH], z[MAC_PATH];
    int copied = 0, r;
    where_in(&w, "nextto");
    {
        MacWhere src;
        where_in(&src, "nextto-src");
        r = imp(&src, MAC_ED_WINDOWS, g_win, z, &copied, err);
        CHECK(r == 0, "next to the app: a ZIP made (%s)", err);
    }
    pj(p, w.exe_dir, "CivWin.zip");
    {
        uint32_t n = 0u;
        uint8_t *d = slurp(z, &n);
        put(p, d, n);
        free(d);
    }
    mac_cfg_load(&cfg, w.user_root);
    r = mac_locate(NULL, "none", &w, &cfg, &f, err, sizeof err);
    pj(p, w.user_root, "GameData/Civ-Windows.zip");
    CHECK(r == 0 && f.win_src == MAC_SRC_ZIP && is_file(p), "next to the app: CivWin.zip copied into GameData");
    mac_found_free(&f);
}

static void test_nothing(void)
{
    static MacCfg cfg;
    static MacFound f;
    MacWhere w;
    char err[1024];
    int r;
    where_in(&w, "nothing");
    mac_cfg_load(&cfg, w.user_root);
    g_boxes = 0;
    r = mac_locate(NULL, NULL, &w, &cfg, &f, err, sizeof err);
    CHECK(r != 0 && strstr(err, "Civ-Windows.zip in the GameData folder") != NULL && g_boxes == 0,
          "nothing: quiet refusal naming GameData (%s)", err);
    mac_found_free(&f);
}

static void test_choose(void)
{
    static MacCfg cfg;
    MacWhere w;
    char p[MAC_PATH];
    int r;
    where_in(&w, "choose");
    mac_cfg_load(&cfg, w.user_root);
    (void)mac_cfg_set(&cfg, "windows_data", "/old/place");
    mac_locate_set_ui(t_pick, t_say);
    g_pick_path[0] = '\0';
    g_said = 0;
    r = mac_locate_edition_choose(MAC_ED_WINDOWS, &w, &cfg);
    pj(p, w.user_root, "GameData");
    CHECK(r == 0 && g_said == 0 && !is_dir(p), "choose: Cancel changes nothing");
    pj(g_pick_path, g_out, "no-such-file.zip");
    r = mac_locate_edition_choose(MAC_ED_AMIGA, &w, &cfg);
    CHECK(r == 0 && g_said == 1, "choose: a refused Amiga pick said once (%s)", g_last_said);
    g_said = 0;
    snprintf(g_pick_path, sizeof g_pick_path, "%s", g_win);
    r = mac_locate_edition_choose(MAC_ED_DOS, &w, &cfg);
    CHECK(r == 0 && g_said == 1, "choose: the Windows files refused as DOS, once (%s)", g_last_said);
    g_said = 0;
    r = mac_locate_edition_choose(MAC_ED_WINDOWS, &w, &cfg);
    CHECK(r == 1 && g_said == 1 && strstr(g_last_said, "copied into the GameData folder as Civ-Windows.zip") != NULL,
          "choose: Windows copied, one message (%s)", g_last_said);
    CHECK(mac_cfg_get(&cfg, "windows_data") == NULL, "choose: windows_data removed");
    g_said = 0;
    r = mac_locate_options_choose(0, &w, &cfg);
    CHECK(r == 1 && strstr(g_last_said, "already holds") != NULL, "choose: the same files again: already holds");
    mac_locate_set_ui(NULL, NULL);
}

static void test_ports(void)
{
    static MacCfg cfg;
    MacWhere w;
    MacAsset a;
    uint32_t n = 99u;
    uint8_t *rom;
    where_in(&w, "ports");
    mac_cfg_load(&cfg, w.user_root);
    memset(&a, 0, sizeof a);
    (void)mac_cfg_set(&cfg, "amiga_data", "none");
    CHECK(mac_asset_start(&w, &cfg, &a, NULL, "amiga_data", MAC_ED_AMIGA, "game", "amiga") == -1,
          "ports: amiga_data=none not opened");
    (void)mac_cfg_set(&cfg, "pc98_data", "/gone/pc98");
    CHECK(mac_pc98_start(&w, &cfg, &a) == 0 && mac_asset_read(&a, "YSOUND.CVL", NULL, 0u) < 0 &&
              mac_cfg_get(&cfg, "pc98_data") == NULL,
          "ports: a gone pc98_data removed, nothing to read");
    mac_asset_close(&a);
    rom = mac_snes_start(&w, &cfg, &n, NULL);
    CHECK(rom == NULL && n == 0u, "ports: no SNES image without data");
    free(rom);
}

int main(int argc, char **argv)
{
    char wavs[MAC_PATH], p[MAC_PATH];
    if (argc < 3 || full_path(argv[1], g_win) != 0) {
        printf("usage: test_mac_gamedata <gamedata> <outdir>\n");
        return 2;
    }
    pj(p, g_win, "civ.exe");
    if (!is_file(p)) {
        printf("SKIP: %s holds no civ.exe\n", g_win);
        return 0;
    }
    if (full_path(argv[2], p) != 0) {
        printf("the folder %s does not exist\n", argv[2]);
        return 2;
    }
    pj(g_out, p, "macgd");
    remove_tree(g_out);
    mkd(g_out);
    snprintf(p, sizeof p, "%s/../dosdata", g_win);
    if (full_path(p, g_dos) != 0 || !is_dir(g_dos)) g_dos[0] = '\0';
    test_windows();
    test_dos();
    test_music(wavs);
    test_migration(wavs);
    test_extracted();
    test_next_to_app();
    test_nothing();
    test_choose();
    test_ports();
    printf("%s test_mac_gamedata: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
#else
int main(void)
{
    printf("SKIP test_mac_gamedata: macOS only\n");
    return 0;
}
#endif
