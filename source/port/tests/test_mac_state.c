/*
 * test_mac_state.c - headless test of the pure parts of the Mac's Save States (macos/mac_state.c, FORUM-63 state63
 * on macOS; tests/win32/test_locate.c tests the Windows original's): the slots' file names, a saved game's line for
 * the menus (the suite's CAE3540B.SAV, Windows-1252 names as UTF-8; a file that is no save refused), the restore's
 * command line (the options dropped, macOS's own arguments dropped, the slot and the process id appended) and the
 * save request's steps.
 *
 * Usage: test_mac_state <gamedata> <outdir>.  On other systems it only says SKIP.
 */
#include <stdio.h>

#if defined(__APPLE__)
#include <stdlib.h>
#include <string.h>

#define MAC_STATE_PURE_ONLY 1
#include "../macos/mac_state.c"

static int g_fail;
static int g_checks;

static void check(int ok, const char *what)
{
    g_checks++;
    if (!ok) {
        g_fail++;
        printf("FAIL %s\n", what);
    }
}

static uint8_t *read_all(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long len;
    uint8_t *b;
    *n = 0u;
    if (f == NULL) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0 ||
        (b = (uint8_t *)malloc((size_t)len)) == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(b, 1u, (size_t)len, f) != (size_t)len) {
        free(b);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *n = (size_t)len;
    return b;
}

static int argv_is(char **got, int n, const char *const *want)
{
    int i;
    for (i = 0; i < n; i++) {
        if (want[i] == NULL || strcmp(got[i], want[i]) != 0) return 0;
    }
    return want[n] == NULL && got[n] == NULL;
}

int main(int argc, char **argv)
{
    char name[13];
    char line[200];
    char path[1024];
    size_t n = 0u;
    uint8_t *save;
    if (argc < 3) {
        printf("usage: test_mac_state <gamedata> <outdir>\n");
        return 2;
    }

    /* the files */
    check(mac_state_file(0, name) == 0 && strcmp(name, "STATE0.SAV") == 0, "file 0");
    check(mac_state_file(5, name) == 0 && strcmp(name, "STATE5.SAV") == 0, "file 5");
    check(mac_state_file(6, name) == -1 && name[0] == '\0', "file 6 refused");
    check(mac_state_file(-1, name) == -1, "file -1 refused");

    /* the menus' line */
    snprintf(path, sizeof path, "%s/CAE3540B.SAV", argv[1]);
    save = read_all(path, &n);
    if (save != NULL) {
        check(mac_state_describe(save, n, 2026, 11, 21, 9, 5, line, sizeof line) == 1, "describe a save");
        check(strstr(line, "3540 BC, saved 2026-11-21 09:05") != NULL, "describe: the year and the time");
        check(strstr(line, "Caesar") != NULL || strstr(line, "Roman") != NULL, "describe: the leader or the people");
        printf("described: %s\n", line);
        check(mac_state_describe(save, n / 2u, 2026, 1, 1, 0, 0, line, sizeof line) == 0 && line[0] == '\0',
              "describe: a cut file refused");
        free(save);
    } else {
        printf("note: %s not found; the save's line is not checked\n", path);
    }
    {
        uint8_t junk[64];
        memset(junk, 0x41, sizeof junk);
        check(mac_state_describe(junk, sizeof junk, 2026, 1, 1, 0, 0, line, sizeof line) == 0, "describe: junk refused");
        check(mac_state_describe(NULL, 0u, 2026, 1, 1, 0, 0, line, sizeof line) == 0, "describe: nothing refused");
    }
    {
        char out[64];
        from_1252("Ren\xE9\x80", 6u, out, sizeof out);
        check(strcmp(out, "Ren\xC3\xA9\xE2\x82\xAC") == 0, "Windows-1252 to UTF-8");
    }

    /* the restore's command line */
    {
        char *in[] = {"civ64", "-psn_0_12345", "--data", "/x y/CivWin", "-NSDocumentRevisionsDebugMode", "YES",
                      "--graphics", "dos", "--fullscreen", "--filter", "smooth", "--zoom", "+1", "--crt", "1",
                      "--state-load", "3", "--state-from", "77", NULL};
        char *out[64];
        char num[2][24];
        static const char *const want_all[] = {"/A/civ64", "--data", "/x y/CivWin", "--graphics", "dos", "--zoom", "+1",
                                               "--crt", "1", "--state-load", "2", "--state-from", "4242", NULL};
        static const char *const want_drop[] = {"/A/civ64", "--data", "/x y/CivWin", "--state-load", "5",
                                                "--state-from", "9", NULL};
        int k = mac_state_argv(19, in, "/A/civ64", 0u, 2, 4242L, out, 64, num);
        check(k == 13 && argv_is(out, k, want_all), "argv: kept options");
        k = mac_state_argv(19, in, "/A/civ64",
                           MAC_STATE_DROP_GRAPHICS | MAC_STATE_DROP_ZOOM | MAC_STATE_DROP_CRT, 5, 9L, out, 64, num);
        check(k == 7 && argv_is(out, k, want_drop), "argv: dropped options");
        check(mac_state_argv(19, in, "/A/civ64", 0u, 6, 1L, out, 64, num) == -1, "argv: slot 6 refused");
        check(mac_state_argv(19, in, "/A/civ64", 0u, 1, 1L, out, 8, num) == -1, "argv: too many");
    }

    /* the save request's steps */
    {
        MacStateSave s;
        memset(&s, 0, sizeof s);
        check(mac_state_save_ask(&s, 0, 0u) == 0, "ask: slot 0 refused");
        check(mac_state_save_ask(&s, 2, 100u) == 1 && s.stage == MAC_STATE_ASKED && s.slot == 2, "ask");
        check(mac_state_save_ask(&s, 3, 100u) == 0, "ask: one at a time");
        check(mac_state_save_chooser(&s, 110u) == -1, "chooser: the player's own while asked");
        s.stage = MAC_STATE_SENT;
        s.at = 200u;
        check(mac_state_save_tick(&s, 200u + MAC_STATE_SENT_MS - 1u) == 0, "tick: in time");
        check(mac_state_save_chooser(&s, 300u) == 1 && s.stage == MAC_STATE_WRITING, "chooser: the request's");
        check(mac_state_save_tick(&s, 300u + MAC_STATE_WRITE_MS) == 2 && s.stage == MAC_STATE_IDLE, "tick: no file");
        check(mac_state_save_ask(&s, 1, 1000u) == 1, "ask again");
        s.stage = MAC_STATE_SENT;
        s.at = 1000u;
        check(mac_state_save_tick(&s, 1000u + MAC_STATE_SENT_MS) == 1 && s.stage == MAC_STATE_LATE, "tick: late");
        check(mac_state_save_chooser(&s, 9000u) == 0 && s.stage == MAC_STATE_IDLE, "chooser: a late one cancelled");
        s.stage = MAC_STATE_LATE;
        s.at = 0u;
        check(mac_state_save_tick(&s, MAC_STATE_LATE_MS) == 0 && s.stage == MAC_STATE_IDLE, "tick: late expires");
    }

    printf("%s test_mac_state: %d checks, %d failed\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

#else
int main(void)
{
    printf("SKIP test_mac_state: macOS only\n");
    return 0;
}
#endif
