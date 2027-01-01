/*
 * test_pspeed44.c - MODERN-44 (F12 and F10 of docs/modern-performance-audit-20261108.md): the speed log's measurement
 * additions (present/pspeed.c) and the pool's processor cap (platform/win32/host_par.inc).
 *  - in_age: a press 2.5 s in Windows' queue: os= keeps the rule of a second (0 here), qd=2500.0 unclamped, qorg= the
 *    arrival's raw time (host time plus the paused time then) less 2.5 s, pause= the host's pauses since the arrival,
 *    qcore=/qshown=/qfin= on the raw clock; the existing fields unchanged in value and order.
 *  - in_held: while the map layer holds an incomplete picture (pspeed_map_held) the response's first show (total=) does
 *    not end it; done= at the first show without the hold; a hold through the 10 s give-up: done=? and qfin=?.
 *  - in_outcomes: no response within 10 s: "none" with qd=? (an unusable message time); dropped by the back end;
 *    no tracker slot: "lost"; pending at the log's close: "open"; the H line's pool and input-queue sums, a PW line.
 *  - par_cap (Win32): civ64.exe's pool (host_headless.c's copy of host_par.inc) of 8 threads: with the test process's
 *    affinity at 1 processor a run's 64 calls each run once, all on the caller's thread; at 2 processors on at most 2
 *    threads (one of the pool's woken, H wk=1 cpus=2); the affinity restored on every path; skipped (with a note) when
 *    the process may run on fewer than 2 processors.
 * Headless clock (host_sleep_until_us moves it); a fake paused clock (pspeed_host_clock).  Portable C apart from
 * par_cap.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/pspeed.h"
#include "headless/host_headless.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL line %d: ", __LINE__);                                                    \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

#define S_US 1000000u

static char g_path[1024];
static char *g_text;                     /* the log's text after its close */
static uint64_t g_pz;                    /* the fake host's paused time */

static uint64_t fake_paused(void)
{
    return g_pz;
}

static uint32_t fake_pauses(void)
{
    return 3u;
}

static void at(uint64_t us)
{
    host_sleep_until_us(us);             /* the headless clock: forward only */
}

static int log_open(const char *name, const char *dir)
{
    FILE *f;
    (void)snprintf(g_path, sizeof g_path, "%s/%s", dir, name);
    f = fopen(g_path, "wb");             /* (binary: the lines end in \n alone, as compared below) */
    CHECK(f != NULL, "cannot write %s", g_path);
    return f != NULL && pspeed_open(f, "test_pspeed44") == 0;
}

static void log_read(void)
{
    FILE *f;
    long n;
    pspeed_close();
    free(g_text);
    g_text = NULL;
    f = fopen(g_path, "rb");
    if (f == NULL) {
        CHECK(0, "cannot read %s", g_path);
        return;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    g_text = (char *)malloc((size_t)n + 1u);
    if (g_text != NULL) {
        size_t got = fread(g_text, 1u, (size_t)n, f);
        g_text[got] = '\0';
    }
    fclose(f);
}

/* the line beginning with `head`, copied into b (empty when none) */
static const char *line_of(const char *head, char *b, size_t n)
{
    const char *p = g_text;
    size_t hl = strlen(head);
    b[0] = '\0';
    while (p != NULL && *p != '\0') {
        const char *e = strchr(p, '\n');
        size_t len = e != NULL ? (size_t)(e - p) : strlen(p);
        if (len >= hl && strncmp(p, head, hl) == 0) {
            len = len < n - 1u ? len : n - 1u;
            memcpy(b, p, len);
            b[len] = '\0';
            return b;
        }
        p = e != NULL ? e + 1 : NULL;
    }
    return b;
}

static int count_of(const char *what)
{
    int c = 0;
    const char *p = g_text;
    while (p != NULL && (p = strstr(p, what)) != NULL) {
        c++;
        p += strlen(what);
    }
    return c;
}

static void in_tests(const char *dir)
{
    char b[512];
    int i;
    at(100u * S_US);
    pspeed_host_clock(fake_paused, fake_pauses);
    g_pz = 5u * S_US;
    if (!log_open("pspeed44-in.log", dir)) {
        return;
    }
    pspeed_poll(100u * S_US, 0u, 640, 480);              /* the first second begins */
    /* in_age: arrived at 101 s after 2.5 s in the queue (t_gen = the arrival: os 0), posted 1 ms later */
    at(101u * S_US);
    pspeed_input_aged(PSP_IN_CLICK, 101u * S_US, 101u * S_US, 101001000u, 2500000u, g_pz);
    at(101002000u);
    pspeed_tick_begin(10u);
    at(101100000u);
    pspeed_core_frame(11u);
    g_pz += 200000u;                                     /* a host pause of 0.2 s */
    at(101300000u);
    pspeed_shown(11u);
    /* in_held: arrived at 110 s after 50 ms; the layer holds at its first shows */
    at(110u * S_US);
    pspeed_input_aged(PSP_IN_CLICK, 109950000u, 110u * S_US, 110001000u, 50000u, g_pz);
    pspeed_tick_begin(11u);
    at(110100000u);
    pspeed_core_frame(12u);
    pspeed_map_held(1);
    at(110200000u);
    pspeed_shown(12u);
    at(110300000u);
    pspeed_shown(12u);
    pspeed_map_held(0);
    at(110500000u);
    pspeed_shown(12u);
    /* a hold through the give-up */
    at(120u * S_US);
    pspeed_input_aged(PSP_IN_KEY, 120u * S_US, 120u * S_US, 120001000u, 0u, g_pz);
    pspeed_tick_begin(12u);
    at(120100000u);
    pspeed_core_frame(13u);
    pspeed_map_held(1);
    at(120200000u);
    pspeed_shown(13u);
    at(130200000u);
    pspeed_poll(130200000u, 0u, 640, 480);               /* 10.199 s after its post: given up */
    pspeed_map_held(0);
    /* in_outcomes: no response (an unusable message time) */
    at(131u * S_US);
    pspeed_input_aged(PSP_IN_KEY, 131u * S_US, 131u * S_US, 131001000u, PSP_AGE_UNKNOWN, g_pz);
    pspeed_tick_begin(13u);
    at(141100000u);
    pspeed_poll(141100000u, 0u, 640, 480);
    pspeed_input_dropped(PSP_IN_KEY, 141100000u);
    /* the pool's sums and a long wait, the input-queue gaps (a wait on the queue not counted) */
    pspeed_par(1000u, 20000u, 32, 7, 16);
    pspeed_par(500u, 0u, 1, 0, 16);
    pspeed_par(0u, 2000u, 0, -1, 16);
    pspeed_pump(141200000u, 0);
    pspeed_pump(141500000u, 0);
    pspeed_pump(141900000u, 1);
    pspeed_pump(142000000u, 0);
    at(142200000u);
    pspeed_poll(142200000u, 0u, 640, 480);
    /* no tracker slot for the 65th; the 64 pending at the close */
    at(160u * S_US);
    for (i = 0; i < 65; i++) {
        pspeed_input_aged(PSP_IN_CLICK, 160u * S_US, 160u * S_US, 160001000u, 10000u, g_pz);
    }
    log_read();
    if (g_text == NULL) {
        return;
    }
    CHECK(strcmp(line_of("IN 1.000 click", b, sizeof b),
                 "IN 1.000 click total=300.0 first=300.0 os=0.0 poll=1.0 game=99.0 present=200.0 qd=2500.0"
                 " done=300.0 pause=200.0 qorg=103.500000 qcore=106.100000 qshown=106.500000 qfin=106.500000") == 0,
          "in_age: %s", b);
    CHECK(strcmp(line_of("IN 9.950 click", b, sizeof b),
                 "IN 9.950 click total=250.0 first=250.0 os=50.0 poll=1.0 game=99.0 present=100.0 qd=50.0"
                 " done=550.0 pause=0.0 qorg=115.150000 qcore=115.300000 qshown=115.400000 qfin=115.700000") == 0,
          "in_held: %s", b);
    CHECK(strcmp(line_of("IN 20.000 key", b, sizeof b),
                 "IN 20.000 key total=200.0 first=200.0 os=0.0 poll=1.0 game=99.0 present=100.0 qd=0.0 done=?"
                 " pause=0.0 qorg=125.200000 qcore=125.300000 qshown=125.400000 qfin=?") == 0,
          "in_held give-up: %s", b);
    CHECK(strcmp(line_of("IN 31.000 key", b, sizeof b), "IN 31.000 key none qd=? pause=0.0 qorg=?") == 0, "none: %s",
          b);
    CHECK(strcmp(line_of("IN 41.100 key", b, sizeof b), "IN 41.100 key dropped") == 0, "dropped: %s", b);
    CHECK(strcmp(line_of("IN 60.000 click lost", b, sizeof b), "IN 60.000 click lost qd=10.0") == 0, "lost: %s", b);
    CHECK(count_of("IN 60.000 click open qd=10.0 qorg=165.190000\n") == 64, "open: %d",
          count_of("IN 60.000 click open"));
    CHECK(strcmp(line_of("PW 41.100", b, sizeof b), "PW 41.100 20.0 take=1.0 n=32 w=7 of=run") == 0, "PW: %s", b);
    CHECK(count_of("\nPW ") == 1, "PW lines: %d", count_of("\nPW "));
    CHECK(strcmp(line_of("H 42.2", b, sizeof b),
                 "H 42.2 paused=5200.0 pauses=3 runs=1 solo=1 take=1.5 wait=20.0 joins=1 join=2.0 wmax=20.0 wk=7"
                 " cpus=16 pgap=300.0") == 0,
          "H: %s", b);
    CHECK(count_of("\nS ") == count_of("\nH "), "an H line after each S line: %d S, %d H", count_of("\nS "),
          count_of("\nH "));
}

#ifdef _WIN32
#define CAP_N 64
static volatile LONG g_calls[CAP_N];
static DWORD g_tid[CAP_N];

static void cap_fn(void *arg, int i)
{
    volatile int spin = 0;
    (void)arg;
    InterlockedIncrement(&g_calls[i]);
    g_tid[i] = GetCurrentThreadId();
    while (spin < 20000) {
        spin = spin + 1;                 /* long enough for the pool's threads to join */
    }
}

/* runs the 64 calls; each must run once: their distinct threads */
static int cap_run(const char *what)
{
    int i;
    int j;
    int distinct = 0;
    memset((void *)g_calls, 0, sizeof g_calls);
    memset(g_tid, 0, sizeof g_tid);
    host_par_run(CAP_N, cap_fn, NULL);
    for (i = 0; i < CAP_N; i++) {
        CHECK(g_calls[i] == 1, "%s: call %d ran %ld times", what, i, (long)g_calls[i]);
        for (j = 0; j < i && g_tid[j] != g_tid[i]; j++) {
        }
        distinct += j == i;
    }
    return distinct;
}

static void par_cap(const char *dir)
{
    HANDLE me = GetCurrentProcess();
    DWORD_PTR pm = 0u;
    DWORD_PTR sm = 0u;
    DWORD_PTR one;
    DWORD_PTR two;
    DWORD_PTR m;
    int cpus = 0;
    int d;
    char b[512];
    if (!GetProcessAffinityMask(me, &pm, &sm) || pm == 0u) {
        printf("test_pspeed44: par_cap skipped (the process's affinity mask unreadable)\n");
        return;
    }
    for (m = pm; m != 0u; m &= m - 1u) {
        cpus++;
    }
    if (cpus < 2) {
        printf("test_pspeed44: par_cap skipped (the process may run on %d processor)\n", cpus);
        return;
    }
    one = pm & (~pm + 1u);
    two = one | ((pm & ~one) & (~(pm & ~one) + 1u));
    host_headless_par(8);
    at(200u * S_US);
    if (!log_open("pspeed44-par.log", dir)) {
        host_headless_par(0);
        return;
    }
    pspeed_poll(200u * S_US, 0u, 640, 480);
    if (SetProcessAffinityMask(me, one)) {
        d = cap_run("1 processor");
        CHECK(d == 1, "1 processor: the calls on %d threads", d);
        CHECK(g_tid[0] == GetCurrentThreadId(), "1 processor: not on the caller's thread");
    } else {
        CHECK(0, "SetProcessAffinityMask(1) failed");
    }
    if (SetProcessAffinityMask(me, two)) {
        d = cap_run("2 processors");
        CHECK(d >= 1 && d <= 2, "2 processors: the calls on %d threads", d);
    } else {
        CHECK(0, "SetProcessAffinityMask(2) failed");
    }
    CHECK(SetProcessAffinityMask(me, pm), "the affinity not restored");   /* restored on every path */
    d = cap_run("the process's processors");
    CHECK(d >= 1 && d <= (cpus < 8 ? cpus : 8), "all processors: the calls on %d threads", d);
    at(201500000u);
    pspeed_poll(201500000u, 0u, 640, 480);
    host_headless_par(0);
    log_read();
    if (g_text == NULL) {
        return;
    }
    line_of("H 1.5", b, sizeof b);
    CHECK(strstr(b, " runs=2 solo=1 ") != NULL, "H runs: %s", b);
    CHECK(strstr(b, " cpus=") != NULL && strstr(b, " wk=") != NULL, "H wk/cpus: %s", b);
}
#endif

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: test_pspeed44 <gamedata> <outdir>\n");
        return 2;
    }
    in_tests(argv[2]);
#ifdef _WIN32
    par_cap(argv[2]);
#endif
    pspeed_host_clock(NULL, NULL);
    free(g_text);
    g_text = NULL;
    printf("test_pspeed44: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
