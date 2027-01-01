/*
 * test_single.c - Win32-headless test of extension SI, civ64 runs as a single instance (win64/civ64_start.h,
 * civ64_single_instance; the user's direction of 2026-10-16 about 19:44 UTC and the orchestrator's ruling on the
 * game's own refusal box):
 *  - the decision with recorded operations: the first start; a second start of the same program (the game's
 *    refusal box with the holder's published text and caption and the stop icon, then the activation; its
 *    window at once, later, never, hidden only; the texts late or never); of another program file (civ64's box
 *    naming the holder's folder in place of the game's box, then the activation); the other civ64 closed while
 *    a box is open; the holder's program unknown; the holder not yet published; the holder ending during the
 *    wait; no lock possible; --multi-instance (exempt);
 *  - civ64's box text (civ64_si_text), the command line's --multi-instance (civ64_parse_args), civ64's own
 *    lock names;
 *  - the game's refusal text and caption read from the loaded civ.exe of <gamedata> (civ64_si_game_texts):
 *    their lengths and SHA-256 only (the port's sources hold no text of the original);
 *  - the Win32 operations across real processes: this program started again as children (CREATE_NO_WINDOW;
 *    each "civ64" child's frame is a Civ64Host window that is never shown; holders publish test texts) under a
 *    lock name of this run only, never civ64's own, so that a civ64 the user has open is neither seen nor
 *    disturbed.  In the children the activation and the boxes are recorded into their result files, not done:
 *    no window comes to the front and no box is shown.  Cases: a second start shows the holder's texts as the
 *    game's box and finds the holder's frame (code 0); a copy of this program in another folder shows civ64's
 *    box naming the holder's folder; an exempt start runs beside the holder and publishes nothing; the holder
 *    killed (as a crash), then ended normally: the next start runs each time; a holder whose frame and texts
 *    come late, and one without a frame: the bounded wait.
 *
 * Usage: w32_test_single <gamedata> <outdir>   (gamedata's civ.exe is read; files under <outdir>\single)
 *        w32_test_single --si-child <lock> <resultfile> <mode>   (this test's own children)
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../../platform/w16/host.h"
#include "../../platform/w16/ne.h"
#include "../../platform/w16/sha256.h"
#include "../../platform/w16/vm.h"
#include "../../platform/win32/host_win32.h"
#include "../../win64/civ64_start.h"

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

/* ---- the decision with recorded operations ------------------------------------------------------ */

#define WINDOW ((void *)(uintptr_t)0x5A5Au)
#define FT_TEXT L"test refusal text"           /* the holder's published texts in these cases */
#define FT_CAPTION L"test caption"
#define BOX_GAME (MB_OK | MB_ICONHAND)         /* the game's own box */
#define BOX_CIV64 (MB_OK | MB_ICONINFORMATION) /* civ64's box naming another folder */

typedef struct Fake {
    /* the script */
    int acquire_at;          /* the acquire call (from 1) that gives 1; 0: never */
    int acquire_fail;        /* every acquire gives -1 */
    int acquire_after_tell;  /* acquire gives 1 once a box was shown */
    int owner_from;          /* owner gives owner_result from this call on (from 1); 0: never */
    int owner_result;        /* 1 (with its path) or 2 (without) */
    const wchar_t *path;
    int same;
    int texts_from;          /* the holder's texts published from this owner call on; 0: never */
    int find_from;           /* find gives WINDOW from this call on (from 1); 0: never */
    int find_visible;
    /* the record */
    int acquires;
    int owners;
    int sames;
    int finds;
    int tells;
    int activates;
    int sleeps;
    unsigned slept;
    unsigned long find_pid;
    void *activated;
    unsigned type;
    wchar_t told[2048];
    wchar_t caption[64];
    char log[512];
    size_t n;
} Fake;

static void note(Fake *f, char c)
{
    if (f->n + 1u < sizeof f->log) {
        f->log[f->n++] = c;
        f->log[f->n] = '\0';
    }
}

static int f_acquire(void *ctx)
{
    Fake *f = (Fake *)ctx;
    f->acquires++;
    note(f, 'A');
    if (f->acquire_fail) {
        return -1;
    }
    if (f->acquire_after_tell && f->tells > 0) {
        return 1;
    }
    return f->acquire_at != 0 && f->acquires >= f->acquire_at ? 1 : 0;
}

static int f_owner(void *ctx, Civ64SiHolder *h)
{
    Fake *f = (Fake *)ctx;
    f->owners++;
    note(f, 'O');
    if (f->owner_from == 0 || f->owners < f->owner_from) {
        return 0;
    }
    h->pid = 4242u;
    if (f->owner_result == 1) {
        wcsncpy(h->path, f->path, CIV64_SI_PATH - 1);
        h->path[CIV64_SI_PATH - 1] = L'\0';
    }
    if (f->texts_from != 0 && f->owners >= f->texts_from) {
        wcscpy(h->text, FT_TEXT);
        wcscpy(h->caption, FT_CAPTION);
    }
    return f->owner_result;
}

static int f_same(void *ctx, const wchar_t *path)
{
    Fake *f = (Fake *)ctx;
    f->sames++;
    note(f, 'S');
    return wcscmp(path, f->path) == 0 ? f->same : -99;
}

static void *f_find(void *ctx, unsigned long pid, int *visible)
{
    Fake *f = (Fake *)ctx;
    f->finds++;
    f->find_pid = pid;
    note(f, 'F');
    if (f->find_from == 0 || f->finds < f->find_from) {
        *visible = 0;
        return NULL;
    }
    *visible = f->find_visible;
    return WINDOW;
}

static void f_activate(void *ctx, void *w)
{
    Fake *f = (Fake *)ctx;
    f->activates++;
    f->activated = w;
    note(f, 'W');
}

static void f_tell(void *ctx, const wchar_t *text, const wchar_t *caption, unsigned type)
{
    Fake *f = (Fake *)ctx;
    f->tells++;
    f->type = type;
    wcsncpy(f->told, text, 2047);
    f->told[2047] = L'\0';
    wcsncpy(f->caption, caption, 63);
    f->caption[63] = L'\0';
    note(f, 'T');
}

static void f_sleep(void *ctx, unsigned ms)
{
    Fake *f = (Fake *)ctx;
    f->sleeps++;
    f->slept += ms;
    note(f, 'z');
}

static void fake_ops(Civ64SiOps *o, Fake *f)
{
    memset(o, 0, sizeof *o);
    o->ctx = f;
    o->wait_ms = CIV64_SI_WAIT_MS;
    o->step_ms = CIV64_SI_STEP_MS;
    o->acquire = f_acquire;
    o->owner = f_owner;
    o->same_program = f_same;
    o->find = f_find;
    o->activate = f_activate;
    o->tell = f_tell;
    o->sleep = f_sleep;
}

/* a fresh script: another civ64 holds the lock, published with its path and its texts, the same program, its
 * visible window at once */
static void second(Fake *f)
{
    memset(f, 0, sizeof *f);
    f->owner_from = 1;
    f->owner_result = 1;
    f->path = L"C:\\Users\\player\\civ64\\build\\user-builds\\mz\\civ64.exe";
    f->same = 1;
    f->texts_from = 1;
    f->find_from = 1;
    f->find_visible = 1;
}

static int game_box(const Fake *f)
{
    return f->tells == 1 && f->type == BOX_GAME && wcscmp(f->told, FT_TEXT) == 0 &&
           wcscmp(f->caption, FT_CAPTION) == 0;
}

static void test_decision(void)
{
    Civ64SiOps o;
    Fake f;
    int r;
    const unsigned steps = CIV64_SI_WAIT_MS / CIV64_SI_STEP_MS;

    CHECK(CIV64_SI_WAIT_MS == 5000u && CIV64_SI_STEP_MS == 100u, "the bounded wait: 5000 ms in steps of 100 ms");
    CHECK(BOX_GAME == 0x10u, "the game's box: MB_OK with the stop icon (MB_ICONHAND, 0x10, as 1008:007E)");

    /* the first start */
    memset(&f, 0, sizeof f);
    f.acquire_at = 1;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_RUN && strcmp(f.log, "A") == 0,
          "first start: the lock taken, the run goes on, nothing else (log %s)", f.log);

    /* --multi-instance: the lock is neither taken nor read */
    second(&f);
    fake_ops(&o, &f);
    r = civ64_single_instance(1, &o);
    CHECK(r == CIV64_SI_RUN && f.n == 0u,
          "--multi-instance beside a running civ64: runs, no operation at all (log %s)", f.log);
    CHECK(civ64_single_instance(0, NULL) == CIV64_SI_RUN, "no operations: runs");

    /* no lock can be made: never blocked */
    second(&f);
    f.acquire_fail = 1;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_RUN && strcmp(f.log, "A") == 0, "no lock possible: runs (log %s)", f.log);

    /* a second start of the same program: the game's box, then the running civ64's window */
    second(&f);
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && strcmp(f.log, "AOSTAOFW") == 0 && game_box(&f) && f.activated == WINDOW &&
              f.find_pid == 4242u && f.sleeps == 0,
          "second start, same program: the game's box (its text, caption, stop icon), then the window (log %s)",
          f.log);

    /* another program file: civ64's box naming the holder's folder, in place of the game's box */
    second(&f);
    f.same = 0;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && strcmp(f.log, "AOSTAOFW") == 0 && f.tells == 1 && f.type == BOX_CIV64 &&
              wcscmp(f.caption, HOST_CAPTIONW) == 0 && wcsstr(f.told, FT_TEXT) == NULL && f.activated == WINDOW,
          "second start, another program file: civ64's box only (one box), then the window (log %s)", f.log);
    CHECK(wcsstr(f.told, L"already running") != NULL &&
              wcsstr(f.told, L"\n\nC:\\Users\\player\\civ64\\build\\user-builds\\mz\n\n") != NULL &&
              wcsstr(f.told, L"civ64.exe") == NULL && wcsstr(f.told, L"Close that civ64") != NULL,
          "civ64's box names the running civ64's folder (not its program file): %ls", f.told);

    /* closed while a box is open: this start runs */
    second(&f);
    f.acquire_after_tell = 1;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_RUN && strcmp(f.log, "AOSTA") == 0 && game_box(&f) && f.activates == 0,
          "the running civ64 closed before the game's box's OK: this start runs (log %s)", f.log);
    second(&f);
    f.same = 0;
    f.acquire_after_tell = 1;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_RUN && strcmp(f.log, "AOSTA") == 0 && f.type == BOX_CIV64 && f.activates == 0,
          "the other folder's civ64 closed before civ64's box's OK: this copy runs (log %s)", f.log);

    /* its program cannot be read: the game's box (no folder to name), the activation */
    second(&f);
    f.owner_result = 2;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && strcmp(f.log, "AOTAOFW") == 0 && f.sames == 0 && game_box(&f),
          "the holder's program unknown: the game's box, the activation (log %s)", f.log);

    /* the texts come late: the box when they come, then the window */
    second(&f);
    f.texts_from = 4;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && strcmp(f.log, "AOSFzAOFzAOFzAOTAOFW") == 0 && game_box(&f) && f.sames == 1,
          "the holder's texts late: waited for, the box, then the window (log %s)", f.log);

    /* the texts never come (the holder still at its start-up questions): no box; the window after the wait */
    second(&f);
    f.texts_from = 0;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && f.tells == 0 && f.sleeps == (int)steps && f.activates == 1 &&
              f.activated == WINDOW,
          "the holder's texts never published: no box, its window after the whole wait (waits %d)", f.sleeps);

    /* no window yet: found at the 8th look, after 7 waits */
    second(&f);
    f.find_from = 8;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && f.finds == 8 && f.sleeps == 7 && f.slept == 700u && f.activates == 1 &&
              f.activated == WINDOW && game_box(&f),
          "no window yet: the box, then looked for every 100 ms, activated when it comes (finds %d, waits %d)",
          f.finds, f.sleeps);

    /* never a window: ends after the bounded wait, nothing activated */
    second(&f);
    f.find_from = 0;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && f.sleeps == (int)steps && f.slept == CIV64_SI_WAIT_MS &&
              f.finds == (int)steps + 1 && f.activates == 0 && game_box(&f),
          "never a window: the box, ends after %u ms (waits %d, finds %d), nothing activated", f.slept, f.sleeps,
          f.finds);

    /* only a hidden frame (still starting): the whole wait, then that frame */
    second(&f);
    f.find_visible = 0;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && f.sleeps == (int)steps && f.activates == 1 && f.activated == WINDOW,
          "a hidden frame only: activated after the whole wait (waits %d)", f.sleeps);

    /* the holder publishes itself late: the 4th look */
    second(&f);
    f.owner_from = 4;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && strcmp(f.log, "AOzAOzAOzAOSTAOFW") == 0 && game_box(&f),
          "the holder published late: waited for, the box, then the window (log %s)", f.log);

    /* the holder never published: ends after the wait, no box, nothing activated */
    second(&f);
    f.owner_from = 0;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && f.sleeps == (int)steps && f.finds == 0 && f.sames == 0 && f.tells == 0 &&
              f.activates == 0,
          "the holder never published: ends after the wait (waits %d)", f.sleeps);

    /* the holder ends during the wait (after the box): the 5th try takes the lock and this start runs */
    second(&f);
    f.find_from = 0;
    f.acquire_at = 5;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_RUN && strcmp(f.log, "AOSTAOFzAOFzAOFzA") == 0 && f.activates == 0,
          "the running civ64 ends while the start waits: this start runs (log %s)", f.log);

    /* the box is shown once only, also while waiting for the window */
    second(&f);
    f.same = 0;
    f.find_from = 3;
    fake_ops(&o, &f);
    r = civ64_single_instance(0, &o);
    CHECK(r == CIV64_SI_EXIT && f.tells == 1 && f.sames == 1 && f.sleeps == 2 && f.activates == 1,
          "another program file and no window yet: one box, then the wait (log %s)", f.log);
}

static void test_text(void)
{
    wchar_t t[512];
    wchar_t small[10];
    civ64_si_text(L"D:\\games\\civ64\\civ64.exe", t, 512);
    CHECK(wcsstr(t, L"\n\nD:\\games\\civ64\n\n") != NULL, "text: the folder without the program's name: %ls", t);
    civ64_si_text(L"E:\\civ64.exe", t, 512);
    CHECK(wcsstr(t, L"\n\nE:\\\n\n") != NULL, "text: a drive's root keeps its backslash: %ls", t);
    civ64_si_text(NULL, t, 512);
    CHECK(wcsstr(t, L"already running") != NULL, "text: no path");
    small[9] = L'#';
    civ64_si_text(L"C:\\a\\civ64.exe", small, 10);
    CHECK(small[9] == L'\0' && wcslen(small) == 9u, "text: cut to the buffer");
}

static int parse(Civ64Options *o, const wchar_t *a1, const wchar_t *a2, const wchar_t *a3, const wchar_t *a4)
{
    char err[1024];
    wchar_t *argv[5];
    int argc = 1;
    argv[0] = L"civ64.exe";
    if (a1 != NULL) {
        argv[argc++] = (wchar_t *)a1;
    }
    if (a2 != NULL) {
        argv[argc++] = (wchar_t *)a2;
    }
    if (a3 != NULL) {
        argv[argc++] = (wchar_t *)a3;
    }
    if (a4 != NULL) {
        argv[argc++] = (wchar_t *)a4;
    }
    return civ64_parse_args(argc, argv, o, err, sizeof err);
}

static void test_switch(void)
{
    Civ64Options o;
    Civ64SiOps ops;
    static Civ64SiWin32 st;
    CHECK(wcscmp(CIV64_SI_SWITCH, L"--multi-instance") == 0, "the switch is --multi-instance");
    CHECK(parse(&o, NULL, NULL, NULL, NULL) == 0 && o.multi_instance == 0, "no options: not exempt");
    CHECK(parse(&o, L"--multi-instance", NULL, NULL, NULL) == 0 && o.multi_instance == 1,
          "--multi-instance: exempt");
    CHECK(parse(&o, L"--data", L"D:\\civ", L"--multi-instance", L"--fullscreen") == 0 && o.multi_instance == 1 &&
              wcscmp(o.data, L"D:\\civ") == 0 && o.fullscreen == 1,
          "--multi-instance among other options");
    CHECK(parse(&o, L"--data", L"--multi-instance", NULL, NULL) == 0 && o.multi_instance == 0 &&
              wcscmp(o.data, L"--multi-instance") == 0,
          "--multi-instance as --data's value is that value, not the switch");
    CHECK(parse(&o, L"--multi-instance", L"1", NULL, NULL) != 0, "--multi-instance takes no value");
    CHECK(parse(&o, L"--Multi-Instance", NULL, NULL, NULL) != 0, "--Multi-Instance: not an option");
    /* civ64's own lock: its names only (never taken here) */
    civ64_si_win32(&ops, &st, NULL);
    CHECK(wcsncmp(st.lock, L"Local\\civ64.single-instance.{", 29) == 0 && wcslen(st.lock) == 66u &&
              wcsncmp(st.block, st.lock, wcslen(st.lock)) == 0 && wcscmp(st.block + wcslen(st.lock), L".owner") == 0,
          "civ64's lock: %ls, its block %ls", st.lock, st.block);
    CHECK(ops.wait_ms == CIV64_SI_WAIT_MS && ops.step_ms == CIV64_SI_STEP_MS && ops.acquire != NULL &&
              ops.owner != NULL && ops.same_program != NULL && ops.find != NULL && ops.activate != NULL &&
              ops.tell != NULL && ops.sleep != NULL && st.mutex == NULL && st.map == NULL,
          "the Win32 operations: every operation, the bounded wait, nothing taken yet");
    civ64_si_publish_texts(&st, "x", "y");     /* not the holder: nothing */
    CHECK(st.mutex == NULL && st.map == NULL, "texts published without the lock: nothing made");
}

/* ---- the game's refusal from the loaded civ.exe ------------------------------------------------- */

static void test_game_texts(const char *gamedata)
{
    static NeFile ne;
    static uint8_t *data;
    char path[1100];
    char t[CIV64_SI_TEXT];
    char c[CIV64_SI_CAPTION];
    char ht[65];
    char hc[65];
    FILE *f;
    long n = 0;
    int loaded = 0;
    snprintf(path, sizeof path, "%s\\civ.exe", gamedata);
    f = fopen(path, "rb");
    if (f != NULL) {
        (void)fseek(f, 0, SEEK_END);
        n = ftell(f);
        (void)fseek(f, 0, SEEK_SET);
        data = (uint8_t *)malloc((size_t)(n > 0 ? n : 1));
        loaded = data != NULL && n == (long)CIV_EXE_SIZE && fread(data, 1, (size_t)n, f) == (size_t)n;
        fclose(f);
    }
    if (loaded) {
        vm_init();
        loaded = ne_parse(&ne, data, (uint32_t)n) == 0 && ne_load(&ne) == 0;
    }
    CHECK(loaded, "civ.exe of %s loaded", gamedata);
    if (!loaded) {
        return;
    }
    CHECK(civ64_si_game_texts(t, c) == 0 && strlen(t) == 31u && strlen(c) == 18u,
          "the game's refusal from its DGROUP (DS:0056, DS:0076): 31 and 18 characters");
    sha256_hex((const uint8_t *)t, strlen(t), ht);
    sha256_hex((const uint8_t *)c, strlen(c), hc);
    CHECK(strcmp(ht, "97a1cb54b44534dfbccdbb841558ea9c8ebef17eb09c22222bb5c237c47f80ea") == 0 &&
              strcmp(hc, "b3e67cdaa6158731f7d432428f04fd6a2f35e369eccd734c59df8642f61ce463") == 0,
          "the game's refusal text and caption are WinMain's (SHA-256 %s, %s)", ht, hc);
}

/* ---- the Win32 operations across processes ---------------------------------------------------------- */

#define CHILD_WAIT_MS 1500u
#define CHILD_STEP_MS 50u

typedef struct ChildRec {
    void *activated;
    int tells;
    unsigned type;
    wchar_t told[1024];
    wchar_t caption[64];
} ChildRec;

static ChildRec g_rec;
static Civ64SiOps g_real;

static void rec_activate(void *ctx, void *w)
{
    (void)ctx;
    g_rec.activated = w;
}

static void rec_tell(void *ctx, const wchar_t *text, const wchar_t *caption, unsigned type)
{
    (void)ctx;
    g_rec.tells++;
    g_rec.type = type;
    wcsncpy(g_rec.told, text, 1023);
    g_rec.told[1023] = L'\0';
    wcsncpy(g_rec.caption, caption, 63);
    g_rec.caption[63] = L'\0';
}

static void put_result(const wchar_t *file, const wchar_t *text)
{
    wchar_t tmp[CIV64_SI_PATH];
    FILE *f;
    swprintf(tmp, CIV64_SI_PATH, L"%ls.tmp", file);
    f = _wfopen(tmp, L"wb");
    if (f == NULL) {
        return;
    }
    fputws(text, f);
    fclose(f);
    (void)MoveFileExW(tmp, file, MOVEFILE_REPLACE_EXISTING);
}

/* modes: own (the decision, then a frame and its texts when it runs), exempt (the same with --multi-instance;
 * its texts are not published: it holds no lock), late (the result at once without a frame, the frame and the
 * texts 300 ms later, the frame's handle in <result>.frame), nowin (its texts, no frame); one that runs keeps
 * its frame until <result>.stop exists (then it ends normally) or 30 s have passed */
static int child(const wchar_t *lock, const wchar_t *result, const wchar_t *mode)
{
    static Civ64SiWin32 st;
    wchar_t text[1600];
    wchar_t stop[CIV64_SI_PATH];
    HWND frame = NULL;
    int r;
    int i;
    hw_set_quiet(1);
    civ64_si_win32(&g_real, &st, lock);
    g_real.wait_ms = CHILD_WAIT_MS;
    g_real.step_ms = CHILD_STEP_MS;
    g_real.activate = rec_activate;            /* recorded: nothing comes to the front */
    g_real.tell = rec_tell;                    /* recorded: no box */
    r = civ64_single_instance(wcscmp(mode, L"exempt") == 0, &g_real);
    if (r == CIV64_SI_EXIT) {
        swprintf(text, 1600, L"exit %llu told %d type %u |%ls|%ls|", (unsigned long long)(uintptr_t)g_rec.activated,
                 g_rec.tells, g_rec.type, g_rec.caption, g_rec.told);
        put_result(result, text);
        return 0;
    }
    if (wcscmp(mode, L"late") == 0) {
        swprintf(text, 1600, L"run 0 %lu", (unsigned long)GetCurrentProcessId());
        put_result(result, text);              /* the lock is held, no frame and no texts yet */
        Sleep(300u);
    }
    if (wcscmp(mode, L"nowin") != 0) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = L"Civ64Host";
        (void)RegisterClassW(&wc);
        /* never shown (no WS_VISIBLE, no ShowWindow) */
        frame = CreateWindowExW(0, L"Civ64Host", L"si test", WS_OVERLAPPEDWINDOW, 0, 0, 200, 200, NULL, NULL,
                                wc.hInstance, NULL);
    }
    /* as civ64 after ne_load: the texts (test ones here); an exempt start holds no lock: nothing */
    civ64_si_publish_texts(&st, wcscmp(mode, L"exempt") == 0 ? "exempt text" : "si test refusal",
                           wcscmp(mode, L"exempt") == 0 ? "exempt caption" : "si test caption");
    swprintf(text, 1600, L"run %llu %lu", (unsigned long long)(uintptr_t)frame, (unsigned long)GetCurrentProcessId());
    if (wcscmp(mode, L"late") == 0) {
        swprintf(stop, CIV64_SI_PATH, L"%ls.frame", result);
        put_result(stop, text);
    } else {
        put_result(result, text);
    }
    swprintf(stop, CIV64_SI_PATH, L"%ls.stop", result);
    for (i = 0; i < 600; i++) {
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&m);
        }
        if (GetFileAttributesW(stop) != INVALID_FILE_ATTRIBUTES) {
            break;
        }
        Sleep(50u);
    }
    if (frame != NULL) {
        DestroyWindow(frame);
    }
    return 0;                                  /* a normal end: the lock goes with the process */
}

static wchar_t g_self[CIV64_SI_PATH];
static wchar_t g_dir[CIV64_SI_PATH];
static wchar_t g_lock[96];
static HANDLE g_procs[16];
static int g_nprocs;

static HANDLE spawn(const wchar_t *exe, const wchar_t *result, const wchar_t *mode)
{
    wchar_t cmd[3 * CIV64_SI_PATH];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    (void)DeleteFileW(result);
    swprintf(cmd, 3 * CIV64_SI_PATH, L"\"%ls\" --si-child %ls \"%ls\" %ls", exe, g_lock, result, mode);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return NULL;
    }
    CloseHandle(pi.hThread);
    if (g_nprocs < 16) {
        g_procs[g_nprocs++] = pi.hProcess;
    }
    return pi.hProcess;
}

/* the child's result line, waited for up to 10 s */
static int result_of(const wchar_t *file, wchar_t *out, size_t n)
{
    int i;
    for (i = 0; i < 200; i++) {
        FILE *f = _wfopen(file, L"rb");
        if (f != NULL) {
            size_t got;
            got = fread(out, sizeof(wchar_t), n - 1u, f);
            fclose(f);
            out[got] = L'\0';
            return 0;
        }
        Sleep(50u);
    }
    out[0] = L'\0';
    return -1;
}

static int ended(HANDLE p, DWORD *code)
{
    *code = 0xFFFFFFFFu;
    if (p == NULL || WaitForSingleObject(p, 10000u) != WAIT_OBJECT_0) {
        return 0;
    }
    (void)GetExitCodeProcess(p, code);
    return 1;
}

static void file_in(wchar_t *out, const wchar_t *name)
{
    swprintf(out, CIV64_SI_PATH, L"%ls\\%ls", g_dir, name);
}

/* an ended second start's result: the window it activated, its box's type, and whether the line holds the
 * holder's test texts as the game's box */
static int second_result(const wchar_t *file, unsigned long long *hx, unsigned *type, int *told, wchar_t *line)
{
    *hx = 0u;
    *type = 0u;
    *told = -1;
    return result_of(file, line, 1600) == 0 && swscanf(line, L"exit %llu told %d type %u", hx, told, type) == 3;
}

static void test_processes(const char *outdir)
{
    static const wchar_t game[] = L"|si test caption|si test refusal|";
    static const wchar_t civ64[] = L"|" HOST_CAPTIONW L"|civ64 is already running";
    wchar_t od[CIV64_SI_PATH];
    wchar_t ra[CIV64_SI_PATH], rb[CIV64_SI_PATH], rc[CIV64_SI_PATH], rd[CIV64_SI_PATH];
    wchar_t re[CIV64_SI_PATH], rf[CIV64_SI_PATH], rg[CIV64_SI_PATH], stop[CIV64_SI_PATH];
    wchar_t copydir[CIV64_SI_PATH], copy[CIV64_SI_PATH], selfdir[CIV64_SI_PATH];
    wchar_t line[1600];
    unsigned long long ha = 0u, hd = 0u, hx = 0u;
    unsigned long pa = 0u;
    unsigned type = 0u;
    int told = -1;
    HANDLE a, b, c, d, e;
    DWORD code;
    DWORD t0;
    int i;
    wchar_t *slash;

    (void)MultiByteToWideChar(CP_ACP, 0, outdir, -1, od, CIV64_SI_PATH);
    swprintf(g_dir, CIV64_SI_PATH, L"%ls\\single", od);
    (void)CreateDirectoryW(g_dir, NULL);
    swprintf(g_lock, 96, L"civ64.si-test.%lu.%lu", (unsigned long)GetCurrentProcessId(),
             (unsigned long)GetTickCount());
    CHECK(wcsstr(g_lock, L"single-instance") == NULL, "the children's lock is never civ64's own: %ls", g_lock);
    (void)GetModuleFileNameW(NULL, g_self, CIV64_SI_PATH);
    wcscpy(selfdir, g_self);
    slash = wcsrchr(selfdir, L'\\');
    if (slash != NULL) {
        *slash = L'\0';
    }
    file_in(ra, L"a.txt");
    file_in(rb, L"b.txt");
    file_in(rc, L"c.txt");
    file_in(rd, L"d.txt");
    file_in(re, L"e.txt");
    file_in(rf, L"f.txt");
    file_in(rg, L"g.txt");

    /* A: the first start holds the lock, has its frame and has published its texts */
    a = spawn(g_self, ra, L"own");
    CHECK(a != NULL && result_of(ra, line, 1600) == 0 && swscanf(line, L"run %llu %lu", &ha, &pa) == 2 && ha != 0u,
          "A, the first start: runs with its frame (%ls)", line);

    /* B: the same program again: the game's box with A's texts, then A's frame (hidden: after the wait), code 0 */
    b = spawn(g_self, rb, L"own");
    CHECK(ended(b, &code) && code == 0u && second_result(rb, &hx, &type, &told, line) && hx == ha && told == 1 &&
              type == (MB_OK | MB_ICONHAND) && wcsstr(line, game) != NULL,
          "B, the same program while A runs: the game's box with A's texts, then A's frame, exit code %lu (%ls)",
          (unsigned long)code, line);

    /* C: a copy of this program in another folder: civ64's box names A's folder (and no game's box) */
    swprintf(copydir, CIV64_SI_PATH, L"%ls\\copy", g_dir);
    (void)CreateDirectoryW(copydir, NULL);
    swprintf(copy, CIV64_SI_PATH, L"%ls\\w32_test_single.exe", copydir);
    if (CopyFileW(g_self, copy, FALSE)) {
        c = spawn(copy, rc, L"own");
        CHECK(ended(c, &code) && code == 0u && second_result(rc, &hx, &type, &told, line) && hx == ha &&
                  told == 1 && type == (MB_OK | MB_ICONINFORMATION) && wcsstr(line, civ64) != NULL &&
                  wcsstr(line, selfdir) != NULL && wcsstr(line, copydir) == NULL && wcsstr(line, game) == NULL,
              "C, another program file while A runs: civ64's box names A's folder, then A's frame (%ls)", line);
    } else {
        CHECK(0, "the copy of this program cannot be made");
    }

    /* D: --multi-instance runs beside A and publishes nothing; a later start still finds A and A's texts */
    d = spawn(g_self, rd, L"exempt");
    CHECK(d != NULL && result_of(rd, line, 1600) == 0 && swscanf(line, L"run %llu", &hd) == 1 && hd != 0u &&
              hd != ha,
          "D, --multi-instance while A runs: runs with its own frame (%ls)", line);
    b = spawn(g_self, rb, L"own");
    CHECK(ended(b, &code) && code == 0u && second_result(rb, &hx, &type, &told, line) && hx == ha &&
              wcsstr(line, game) != NULL,
          "a start while A and the exempt D run: A's texts and A's frame (%ls)", line);
    if (d != NULL) {
        (void)TerminateProcess(d, 9u);
        (void)WaitForSingleObject(d, 5000u);
    }

    /* A killed (as a crash): the next start runs */
    if (a != NULL) {
        (void)TerminateProcess(a, 9u);
        (void)WaitForSingleObject(a, 5000u);
    }
    e = spawn(g_self, re, L"own");
    CHECK(e != NULL && result_of(re, line, 1600) == 0 && wcsncmp(line, L"run ", 4) == 0,
          "after A was killed: the next start runs (%ls)", line);

    /* E ends normally: the next start runs */
    swprintf(stop, CIV64_SI_PATH, L"%ls.stop", re);
    put_result(stop, L"stop");
    CHECK(ended(e, &code) && code == 0u, "E ends normally (code %lu)", (unsigned long)code);
    (void)DeleteFileW(stop);
    a = spawn(g_self, rf, L"late");
    CHECK(a != NULL && result_of(rf, line, 1600) == 0 && wcsncmp(line, L"run 0 ", 6) == 0,
          "after E ended normally: the next start (F) runs, no frame and no texts yet (%ls)", line);

    /* B at once, while F has neither: the game's box when the texts come, then F's frame */
    b = spawn(g_self, rb, L"own");
    swprintf(stop, CIV64_SI_PATH, L"%ls.frame", rf);
    CHECK(ended(b, &code) && code == 0u && second_result(rb, &hx, &type, &told, line) && told == 1 &&
              wcsstr(line, game) != NULL && result_of(stop, line, 1600) == 0 &&
              swscanf(line, L"run %llu", &ha) == 1 && ha != 0u && hx == ha,
          "a start while the holder has no frame and no texts yet: the box and the frame that come (%llu, %llu)",
          hx, ha);
    (void)DeleteFileW(stop);
    if (a != NULL) {
        (void)TerminateProcess(a, 9u);
        (void)WaitForSingleObject(a, 5000u);
    }

    /* a holder without a frame: the box, then the start ends after the bounded wait, nothing activated */
    a = spawn(g_self, rg, L"nowin");
    CHECK(a != NULL && result_of(rg, line, 1600) == 0 && wcsncmp(line, L"run 0 ", 6) == 0,
          "a holder without a frame (%ls)", line);
    t0 = GetTickCount();
    b = spawn(g_self, rb, L"own");
    CHECK(ended(b, &code) && code == 0u && GetTickCount() - t0 >= CHILD_WAIT_MS &&
              second_result(rb, &hx, &type, &told, line) && hx == 0u && told == 1 && wcsstr(line, game) != NULL,
          "a start while the holder has no window: the box, ends after the bounded wait (%lu ms), nothing "
          "activated (%ls)",
          (unsigned long)(GetTickCount() - t0), line);

    /* no child left */
    for (i = 0; i < g_nprocs; i++) {
        if (WaitForSingleObject(g_procs[i], 0u) == WAIT_TIMEOUT) {
            (void)TerminateProcess(g_procs[i], 9u);
            (void)WaitForSingleObject(g_procs[i], 5000u);
        }
        CloseHandle(g_procs[i]);
    }
    g_nprocs = 0;
    (void)DeleteFileW(copy);
    (void)RemoveDirectoryW(copydir);
    for (i = 0; i < 7; i++) {
        const wchar_t *rs[7] = {ra, rb, rc, rd, re, rf, rg};
        (void)DeleteFileW(rs[i]);
    }
    (void)RemoveDirectoryW(g_dir);
}

int main(int argc, char **argv)
{
    if (argc == 5 && strcmp(argv[1], "--si-child") == 0) {
        wchar_t lock[96];
        wchar_t result[CIV64_SI_PATH];
        wchar_t mode[16];
        (void)MultiByteToWideChar(CP_ACP, 0, argv[2], -1, lock, 96);
        (void)MultiByteToWideChar(CP_ACP, 0, argv[3], -1, result, CIV64_SI_PATH);
        (void)MultiByteToWideChar(CP_ACP, 0, argv[4], -1, mode, 16);
        return child(lock, result, mode);
    }
    if (argc < 3) {
        printf("usage: w32_test_single <gamedata> <outdir>\n");
        return 2;
    }
    hw_set_quiet(1);
    test_decision();
    test_text();
    test_switch();
    test_game_texts(argv[1]);
    test_processes(argv[2]);
    printf("%s test_single: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
