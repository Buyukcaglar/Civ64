/* host_par.inc - MODERN-24 (docs/modern-performance.md 12; host.h host_par_*): the presentation's compose on several
 * threads, Win32.  A pool of threads started at the first host_par_run with more than one call: the caller and the
 * pool's threads take the calls 0 .. n - 1 in turn from one counter (each call once); host_par_run returns when every
 * call has returned and no pool thread is still looking for one, so the next run's calls are never taken by a thread of
 * the previous one.  The pool's threads wait on a condition variable between runs.  Included by host_win32.c.
 * MODERN-44 (F10 of docs/modern-performance-audit-20261108.md): the pool's size by the processors the process may run
 * on (its affinity), not the machine's; a run wakes only as many of the pool's threads as it can use and as the
 * process may run beside the caller (a slot count: the others go on waiting); the speed log's H and PW lines time the
 * caller's own calls and its waits (pspeed_par).  The pixels never depend on which thread takes a call or how many. */
#include "../../present/pspeed.h"               /* MODERN-44: pspeed_on, pspeed_par */
#define HP_MAX 32
static struct {
    int n;                                      /* the threads, the caller's included (0: not yet read) */
    int started;                                /* the pool's threads are running */
    SRWLOCK lk;
    CONDITION_VARIABLE go;                      /* a new run (gen) */
    CONDITION_VARIABLE done;                    /* left 0 and active 0 */
    uint32_t gen;
    void (*fn)(void *arg, int i);
    void *arg;
    LONG total;
    volatile LONG next;                         /* the next call to take */
    LONG left;                                  /* calls not yet returned (under lk) */
    int active;                                 /* pool threads taking calls (under lk) */
    int slots;                                  /* MODERN-44: the run's threads still to join it (under lk) */
} g_hp = {0, 0, SRWLOCK_INIT, CONDITION_VARIABLE_INIT, CONDITION_VARIABLE_INIT, 0u, NULL, NULL, 0, 0, 0, 0, 0};
static SRWLOCK g_hp_locks[HOST_PAR_LOCKS];      /* SRWLOCK_INIT is all zero */
static HANDLE g_hp_th[HP_MAX];                  /* MODERN-27: the pool's threads (hp_urge) */
static int g_hp_nth;
static int g_hp_cpus;                           /* MODERN-44: hp_cpus at the last run (the speed log) */

/* MODERN-27 (item 5): while the caller waits for the pool's calls, the pool's threads run above normal priority.  With
 * other processes keeping every processor busy, a band in progress waited tens of ms for a processor (the core's
 * waits for the pool up to 0.3 s); the threads' priority goes back to normal when the wait ends */
static void hp_urge(int on)
{
    int i;
    for (i = 0; i < g_hp_nth; i++) {
        (void)SetThreadPriority(g_hp_th[i], on ? THREAD_PRIORITY_ABOVE_NORMAL : THREAD_PRIORITY_NORMAL);
    }
}

/* MODERN-44 (F10): the logical processors the process may run on now: its affinity mask's (the audit's probes ran on
 * 12 of 16 with a pool sized for 16); the machine's active processors when the mask is unreadable (a process over
 * several processor groups: both masks 0) */
static int hp_cpus(void)
{
    DWORD_PTR pm = 0u;
    DWORD_PTR sm = 0u;
    int n = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm) && pm != 0u) {
        for (; pm != 0u; pm &= pm - 1u) {
            n++;
        }
    } else {
        n = (int)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    }
    return n < 1 ? 1 : n;
}

int host_par_threads(void)
{
    if (g_hp.n == 0) {
        char v[16];
        DWORD k = GetEnvironmentVariableA("CIV64_THREADS", v, (DWORD)sizeof v);
        /* MODERN-25: one processor fewer than there are, for the pack's image worker (below normal: with every
         * processor composing it decoded the water's frames 30 s late) and the game's own threads; MODERN-44 (F10):
         * of those the process may run on */
        int n = hp_cpus() - 1;
        if (k > 0u && k < (DWORD)sizeof v) {
            n = atoi(v);
        }
        g_hp.n = n < 1 ? 1 : (n > HP_MAX ? HP_MAX : n);
    }
    return g_hp.n;
}

/* MODERN-44 (F10): the pool's threads a run of `k` calls for them wakes: no more than there are, than the calls, or
 * than the processors the process may run on beside the caller's thread (which takes calls too, or runs the core
 * during a start); 0: none (the calls on the caller alone) */
static int hp_want(LONG k)
{
    int w = g_hp_nth;
    g_hp_cpus = hp_cpus();
    if (g_hp_cpus - 1 < w) {
        w = g_hp_cpus - 1;
    }
    if (k < (LONG)w) {
        w = (int)k;
    }
    return w > 0 ? w : 0;
}

/* MODERN-44 (F10): w of the pool's threads woken for the run just set (under lk, g_hp.slots w) */
static void hp_wake(int w)
{
    if (w >= g_hp_nth) {
        WakeAllConditionVariable(&g_hp.go);
        return;
    }
    while (w-- > 0) {
        WakeConditionVariable(&g_hp.go);
    }
}

/* the calls this thread takes and returns from; their count */
static LONG hp_take(void)
{
    LONG did = 0;
    for (;;) {
        LONG i = InterlockedIncrement(&g_hp.next) - 1;
        if (i >= g_hp.total) {
            return did;
        }
        g_hp.fn(g_hp.arg, (int)i);
        did++;
    }
}

static DWORD WINAPI hp_main(LPVOID unused)
{
    uint32_t seen = 0u;
    (void)unused;
    for (;;) {
        LONG did;
        AcquireSRWLockExclusive(&g_hp.lk);
        while (g_hp.gen == seen) {
            SleepConditionVariableSRW(&g_hp.go, &g_hp.lk, INFINITE, 0);
        }
        seen = g_hp.gen;
        if (g_hp.slots <= 0) {
            ReleaseSRWLockExclusive(&g_hp.lk);  /* MODERN-44 (F10): not one of this run's threads: waits again */
            continue;
        }
        g_hp.slots--;
        g_hp.active++;
        ReleaseSRWLockExclusive(&g_hp.lk);
        did = hp_take();
        AcquireSRWLockExclusive(&g_hp.lk);
        g_hp.active--;
        g_hp.left -= did;
        if (g_hp.left == 0 && g_hp.active == 0) {
            WakeAllConditionVariable(&g_hp.done);
        }
        ReleaseSRWLockExclusive(&g_hp.lk);
    }
}

static int g_hp_async;                          /* MODERN-26: a start's calls may still run (host_par_wait) */

/* the pool's threads, started at the first use: 1 when there are any */
static int hp_pool(void)
{
    if (!g_hp.started) {
        int i;
        int ok = 0;
        for (i = 0; i < g_hp.n - 1; i++) {
            HANDLE h = CreateThread(NULL, 0, hp_main, NULL, 0, NULL);
            if (h != NULL) {
                g_hp_th[g_hp_nth++] = h;        /* the thread runs until the process ends (MODERN-27: hp_urge) */
                ok++;
            }
        }
        g_hp.started = 1;
        if (ok == 0) {
            g_hp.n = 1;
        }
    }
    return g_hp.n > 1;
}

/* the last start's calls returned (MODERN-26: host_par_wait) */
static void hp_join(void)
{
    int urged = 0;
    AcquireSRWLockExclusive(&g_hp.lk);
    if (g_hp.left > 0 || g_hp.active > 0) {
        hp_urge(1);                             /* MODERN-27 */
        urged = 1;
    }
    while (g_hp.left > 0 || g_hp.active > 0) {
        SleepConditionVariableSRW(&g_hp.done, &g_hp.lk, INFINITE, 0);
    }
    ReleaseSRWLockExclusive(&g_hp.lk);
    if (urged) {
        hp_urge(0);
    }
    g_hp_async = 0;
}

void host_par_wait(void)
{
    uint64_t t0;
    if (!g_hp_async) {
        return;
    }
    if (!pspeed_on) {
        hp_join();
        return;
    }
    t0 = host_now_us();                         /* MODERN-44 (F12): the speed log's join */
    hp_join();
    pspeed_par(0u, host_now_us() - t0, 0, -1, g_hp_cpus);
}

/* MODERN-27 (host.h): the calls not yet taken left out of the run (the counter past them; the taken ones were
 * taken in order, 0 .. taken - 1) */
int host_par_stop(void)
{
    LONG o;
    LONG taken;
    if (!g_hp_async) {
        return -1;
    }
    o = InterlockedExchange(&g_hp.next, g_hp.total);
    taken = o < g_hp.total ? o : g_hp.total;
    AcquireSRWLockExclusive(&g_hp.lk);
    g_hp.left -= g_hp.total - taken;
    if (g_hp.left == 0 && g_hp.active == 0) {
        WakeAllConditionVariable(&g_hp.done);
    }
    ReleaseSRWLockExclusive(&g_hp.lk);
    return (int)taken;
}

int host_par_busy(void)
{
    int busy;
    if (!g_hp_async) {
        return 0;
    }
    AcquireSRWLockExclusive(&g_hp.lk);     /* (what the calls wrote is visible after it) */
    busy = g_hp.left > 0 || g_hp.active > 0;
    ReleaseSRWLockExclusive(&g_hp.lk);
    if (!busy) {
        g_hp_async = 0;
    }
    return busy;
}

/* MODERN-26 (host.h): a run whose calls the pool's threads alone take; MODERN-44 (F10): -1 too when the process may
 * run on one processor only (the caller then runs host_par_run: the calls on its own thread) */
int host_par_start(int n, void (*fn)(void *arg, int i), void *arg)
{
    int w;
    if (n <= 0 || fn == NULL || host_par_threads() <= 1 || !hp_pool()) {
        return -1;
    }
    w = hp_want((LONG)n);
    if (w == 0) {
        return -1;
    }
    if (g_hp_async) {
        hp_join();
    }
    AcquireSRWLockExclusive(&g_hp.lk);
    while (g_hp.active > 0) {
        SleepConditionVariableSRW(&g_hp.done, &g_hp.lk, INFINITE, 0);   /* (a thread of the last run still looking) */
    }
    g_hp.fn = fn;
    g_hp.arg = arg;
    g_hp.total = (LONG)n;
    g_hp.next = 0;
    g_hp.left = (LONG)n;
    g_hp.slots = w;                             /* MODERN-44 (F10) */
    g_hp.gen++;
    hp_wake(w);
    ReleaseSRWLockExclusive(&g_hp.lk);
    g_hp_async = 1;
    return 0;
}

void host_par_run(int n, void (*fn)(void *arg, int i), void *arg)
{
    int i;
    int w;
    int urged;
    int psp = pspeed_on;                        /* MODERN-44 (F12): the speed log's times */
    LONG did;
    uint64_t t0 = 0u;
    uint64_t t1 = 0u;
    uint64_t t2 = 0u;
    if (n <= 0 || fn == NULL) {
        return;
    }
    if (psp) {
        t0 = host_now_us();
    }
    if (g_hp_async) {
        hp_join();                              /* MODERN-26: a start's calls first */
    }
    w = n > 1 && host_par_threads() > 1 && hp_pool() ? hp_want((LONG)n - 1) : 0;
    if (w == 0) {
        if (psp) {
            t1 = host_now_us();
        }
        for (i = 0; i < n; i++) {
            fn(arg, i);
        }
        if (psp) {
            pspeed_par(host_now_us() - t1, t1 - t0, n, 0, g_hp_cpus);
        }
        return;
    }
    AcquireSRWLockExclusive(&g_hp.lk);
    while (g_hp.active > 0) {
        SleepConditionVariableSRW(&g_hp.done, &g_hp.lk, INFINITE, 0);   /* (a thread of the last run still looking) */
    }
    g_hp.fn = fn;
    g_hp.arg = arg;
    g_hp.total = (LONG)n;
    g_hp.next = 0;
    g_hp.left = (LONG)n;
    g_hp.slots = w;                             /* MODERN-44 (F10) */
    g_hp.gen++;
    hp_wake(w);
    ReleaseSRWLockExclusive(&g_hp.lk);
    if (psp) {
        t1 = host_now_us();
    }
    did = hp_take();
    if (psp) {
        t2 = host_now_us();
    }
    AcquireSRWLockExclusive(&g_hp.lk);
    g_hp.left -= did;
    urged = g_hp.left > 0 || g_hp.active > 0;
    if (urged) {
        hp_urge(1);                             /* MODERN-27: the calls the pool's threads still run */
    }
    while (g_hp.left > 0 || g_hp.active > 0) {
        SleepConditionVariableSRW(&g_hp.done, &g_hp.lk, INFINITE, 0);
    }
    ReleaseSRWLockExclusive(&g_hp.lk);
    if (urged) {
        hp_urge(0);
    }
    if (psp) {
        pspeed_par(t2 - t1, (t1 - t0) + (host_now_us() - t2), n, w, g_hp_cpus);
    }
}

void host_par_lock(int k)
{
    AcquireSRWLockExclusive(&g_hp_locks[(unsigned)k % HOST_PAR_LOCKS]);
}

void host_par_unlock(int k)
{
    ReleaseSRWLockExclusive(&g_hp_locks[(unsigned)k % HOST_PAR_LOCKS]);
}
