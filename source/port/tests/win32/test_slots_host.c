/*
 * test_slots_host.c - the Win32 back end's host_data_list (platform/win32/host_win32.c; extension SL, the DOS
 * Save/Load slot screens; platform/w16/host.h): the top-level .SAV files of the data directory whose long name is a
 * plain 8.3 name (as host_data_read finds them), ASCII case ignored in the extension, with the file system's last
 * write times; directories, longer names and other extensions left out; max and the argument checks; and the
 * slot order of present/dos/pdos_scn_slots.c over those times (the ten newest, newest first).  Writes only under
 * <outdir>\win32-slots.  The modal slot screen itself (host_choose_file's loop) needs the DOS profile and a user:
 * user check SL-1..SL-6 (docs/ext-SL-record.md).
 * Usage: w32_test_slots_host <gamedata> <outdir>
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../platform/w16/host.h"
#include "../../platform/win32/host_win32.h"
#include "../../present/dos/pdos_scn_slots.h"

static int g_checks;
static int g_fail;

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL: ");                                                                 \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

/* a file of one byte with the last write time base + k seconds */
static void put(const char *dir, const char *name, int k)
{
    char p[1200];
    HANDLE h;
    snprintf(p, sizeof p, "%s\\%s", dir, name);
    h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        FILETIME ft;
        ULARGE_INTEGER u;
        DWORD w = 0;
        (void)WriteFile(h, "x", 1u, &w, NULL);
        u.QuadPart = 133000000000000000ull + (ULONGLONG)k * 10000000ull;   /* 2022, + k s */
        ft.dwLowDateTime = u.LowPart;
        ft.dwHighDateTime = u.HighPart;
        (void)SetFileTime(h, NULL, NULL, &ft);
        CloseHandle(h);
    }
}

static const HostDataFile *find(const HostDataFile *l, int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++) {
        if (strcmp(l[i].name, name) == 0) {
            return &l[i];
        }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    char dir[1100];
    char sub[1200];
    wchar_t wdir[1100];
    HostDataFile l[32];
    HostDataFile top[PDOS_SLOTS_N];
    int n, i, k;
    if (argc < 3) {
        fprintf(stderr, "usage: w32_test_slots_host <gamedata> <outdir>\n");
        return 2;
    }
    hw_set_quiet(1);
    snprintf(dir, sizeof dir, "%s\\win32-slots", argv[2]);
    (void)_mkdir(dir);
    {
        static const char *const old[] = {"A.SAV", "b.sav", "LONGNAME1.SAV", "OTHER.SVE", "C.SA", "SP ACE.SAV"};
        for (k = 0; k < (int)(sizeof old / sizeof old[0]); k++) {
            char p[1200];
            snprintf(p, sizeof p, "%s\\%s", dir, old[k]);
            (void)DeleteFileA(p);
        }
        for (k = 0; k < 12; k++) {
            char p[1200];
            snprintf(p, sizeof p, "%s\\S%02d.SAV", dir, k);
            (void)DeleteFileA(p);
        }
    }
    snprintf(sub, sizeof sub, "%s\\DIR.SAV", dir);
    (void)_mkdir(sub);
    put(dir, "A.SAV", 5);
    put(dir, "b.sav", 9);
    put(dir, "LONGNAME1.SAV", 50);
    put(dir, "OTHER.SVE", 60);
    put(dir, "C.SA", 70);
    put(dir, "SP ACE.SAV", 80);
    CHECK(host_data_list("SAV", l, 32) == 0, "no data directory: 0");
    MultiByteToWideChar(CP_ACP, 0, dir, -1, wdir, 1100);
    CHECK(hw_set_datadir(wdir) == 0, "data directory");
    n = host_data_list("SAV", l, 32);
    CHECK(n == 2 && find(l, n, "A.SAV") != NULL && find(l, n, "b.sav") != NULL,
          "two .SAV files (no directory, no long name, no other extension, no space): %d", n);
    CHECK(n == 2 && find(l, n, "b.sav")->mtime - find(l, n, "A.SAV")->mtime == 40000000ull,
          "the last write times in 100 ns units");
    CHECK(host_data_list("sav", l, 32) == 2, "the extension's case ignored");
    CHECK(host_data_list("SAV", l, 1) == 1 && host_data_list("SAV", l, 0) == 0 && host_data_list("SAV", NULL, 4) == 0 &&
              host_data_list("", l, 4) == 0 && host_data_list(NULL, l, 4) == 0 && host_data_list("SAVE", l, 4) == 0,
          "max and the arguments");
    for (k = 0; k < 12; k++) {
        char nm[13];
        snprintf(nm, sizeof nm, "S%02d.SAV", k);
        put(dir, nm, 100 + (k * 5) % 12);              /* times 100..111, each once */
    }
    n = host_data_list("SAV", l, 32);
    CHECK(n == 14, "fourteen files: %d", n);
    k = pdos_slots_order(l, n, top);
    CHECK(k == PDOS_SLOTS_N, "the ten newest: %d", k);
    for (i = 0; i < k; i++) {
        const HostDataFile *f = find(l, n, top[i].name);
        CHECK(f != NULL && (i == 0 || top[i].mtime < top[i - 1].mtime), "slot %d: %s", i, top[i].name);
    }
    {
        uint8_t b[4];
        uint32_t sz = 0u;
        CHECK(host_data_read(top[0].name, b, sizeof b, &sz) == HOST_DATA_OK && sz == 1u,
              "the newest is readable by host_data_read: %s", top[0].name);
    }
    printf("%s test_slots_host: %d checks, %d failed\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
