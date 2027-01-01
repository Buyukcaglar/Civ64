/* host_par_posix.inc - MODERN-24/26/27/44 (docs/modern-performance.md 12; host.h host_par_*) on POSIX threads: the
 * twin of platform/win32/host_par.inc for macOS (macOS 1.3), line for line.  A pool of threads started at the first
 * run with more than one call: the caller and the pool's threads take the calls 0 .. n - 1 in turn from one counter
 * (each call once); host_par_run returns when every call has returned and no pool thread is still looking for one.
 * The pool's threads wait on a condition variable between runs.  The pixels never depend on which thread takes a call
 * or how many.  Included by host_macos.m and, for test_pmod's real threads, by tests/headless/host_headless.c
 * (which renames the functions as it does host_par.inc's on Windows).
 *
 * Differences from the Win32 pool: pthread mutex and condition variables for the SRW lock and condition variables;
 * C11 atomics for the Interlocked counter; the processors are hw.activecpu (macOS has no affinity masks); MODERN-27's
 * urge raises the pool's threads' SCHED_OTHER priority by 4 while the caller waits (THREAD_PRIORITY_ABOVE_NORMAL). */
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include "../../present/pspeed.h"               /* MODERN-44: pspeed_on, pspeed_par */
#define HP_MAX 32
static struct {
    int n;                                      /* the threads, the caller's included (0: not yet read) */
    int started;                                /* the pool's threads are running */
    pthread_mutex_t lk;
    pthread_cond_t go;                          /* a new run (gen) */
    pthread_cond_t done;                        /* left 0 and active 0 */
    uint32_t gen;
    void (*fn)(void *arg, int i);
    void *arg;
    long total;
    atomic_long next;                           /* the next call to take */
    long left;                                  /* calls not yet returned (under lk) */
    int active;                                 /* pool threads taking calls (under lk) */
    int slots;                                  /* MODERN-44: the run's threads still to join it (under lk) */
} g_hp = {0, 0, PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER, 0u, NULL, NULL, 0, 0,
          0, 0, 0};
static pthread_mutex_t g_hp_locks[HOST_PAR_LOCKS];
static pthread_once_t g_hp_locks_once = PTHREAD_ONCE_INIT;
static pthread_t g_hp_th[HP_MAX];               /* MODERN-27: the pool's threads (hp_urge) */
static int g_hp_prio[HP_MAX];                   /* their normal SCHED_OTHER priority */
static int g_hp_nth;
static int g_hp_cpus;                           /* MODERN-44: hp_cpus at the last run (the speed log) */

static void hp_locks_init(void)
{
    int i;
    for (i = 0; i < HOST_PAR_LOCKS; i++) {
        (void)pthread_mutex_init(&g_hp_locks[i], NULL);
    }
}

/* MODERN-27 (item 5): while the caller waits for the pool's calls, the pool's threads run above normal priority */
static void hp_urge(int on)
{
    int i;
    int hi = sched_get_priority_max(SCHED_OTHER);
    for (i = 0; i < g_hp_nth; i++) {
        struct sched_param sp;
        int p = g_hp_prio[i] + (on ? 4 : 0);
        sp.sched_priority = p > hi ? hi : p;
        (void)pthread_setschedparam(g_hp_th[i], SCHED_OTHER, &sp);
    }
}

/* MODERN-44 (F10): the logical processors the process may run on now (macOS: the active ones) */
static int hp_cpus(void)
{
    int n = 0;
    size_t sz = sizeof n;
    if (sysctlbyname("hw.activecpu", &n, &sz, NULL, 0) != 0) {
        n = (int)sysconf(_SC_NPROCESSORS_ONLN);
    }
    return n < 1 ? 1 : n;
}

int host_par_threads(void)
{
    if (g_hp.n == 0) {
        const char *v = getenv("CIV64_THREADS");
        /* MODERN-25: one processor fewer than there are, for the pack's image worker and the game's own threads */
        int n = hp_cpus() - 1;
        if (v != NULL && v[0] != '\0') {
            n = atoi(v);
        }
        g_hp.n = n < 1 ? 1 : (n > HP_MAX ? HP_MAX : n);
    }
    return g_hp.n;
}

/* MODERN-44 (F10): the pool's threads a run of `k` calls for them wakes; 0: none (the calls on the caller alone) */
static int hp_want(long k)
{
    int w = g_hp_nth;
    g_hp_cpus = hp_cpus();
    if (g_hp_cpus - 1 < w) {
        w = g_hp_cpus - 1;
    }
    if (k < (long)w) {
        w = (int)k;
    }
    return w > 0 ? w : 0;
}

/* MODERN-44 (F10): w of the pool's threads woken for the run just set (under lk, g_hp.slots w) */
static void hp_wake(int w)
{
    if (w >= g_hp_nth) {
        (void)pthread_cond_broadcast(&g_hp.go);
        return;
    }
    while (w-- > 0) {
        (void)pthread_cond_signal(&g_hp.go);
    }
}

/* the calls this thread takes and returns from; their count */
static long hp_take(void)
{
    long did = 0;
    for (;;) {
        long i = atomic_fetch_add(&g_hp.next, 1);
        if (i >= g_hp.total) {
            return did;
        }
        g_hp.fn(g_hp.arg, (int)i);
        did++;
    }
}

static void *hp_main(void *unused)
{
    uint32_t seen = 0u;
    (void)unused;
    for (;;) {
        long did;
        (void)pthread_mutex_lock(&g_hp.lk);
        while (g_hp.gen == seen) {
            (void)pthread_cond_wait(&g_hp.go, &g_hp.lk);
        }
        seen = g_hp.gen;
        if (g_hp.slots <= 0) {
            (void)pthread_mutex_unlock(&g_hp.lk);   /* MODERN-44 (F10): not one of this run's threads: waits again */
            continue;
        }
        g_hp.slots--;
        g_hp.active++;
        (void)pthread_mutex_unlock(&g_hp.lk);
        did = hp_take();
        (void)pthread_mutex_lock(&g_hp.lk);
        g_hp.active--;
        g_hp.left -= did;
        if (g_hp.left == 0 && g_hp.active == 0) {
            (void)pthread_cond_broadcast(&g_hp.done);
        }
        (void)pthread_mutex_unlock(&g_hp.lk);
    }
    return NULL;
}

static int g_hp_async;                          /* MODERN-26: a start's calls may still run (host_par_wait) */

/* the pool's threads, started at the first use: 1 when there are any */
static int hp_pool(void)
{
    if (!g_hp.started) {
        int i;
        int ok = 0;
        for (i = 0; i < g_hp.n - 1; i++) {
            pthread_t t;
            if (pthread_create(&t, NULL, hp_main, NULL) == 0) {
                struct sched_param sp;
                int pol = SCHED_OTHER;
                (void)pthread_detach(t);        /* the thread runs until the process ends */
                g_hp_prio[g_hp_nth] = pthread_getschedparam(t, &pol, &sp) == 0 ? sp.sched_priority
                                                                               : sched_get_priority_min(SCHED_OTHER);
                g_hp_th[g_hp_nth++] = t;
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
    (void)pthread_mutex_lock(&g_hp.lk);
    if (g_hp.left > 0 || g_hp.active > 0) {
        hp_urge(1);                             /* MODERN-27 */
        urged = 1;
    }
    while (g_hp.left > 0 || g_hp.active > 0) {
        (void)pthread_cond_wait(&g_hp.done, &g_hp.lk);
    }
    (void)pthread_mutex_unlock(&g_hp.lk);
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

/* MODERN-27 (host.h): the calls not yet taken left out of the run (the counter past them) */
int host_par_stop(void)
{
    long o;
    long taken;
    if (!g_hp_async) {
        return -1;
    }
    o = atomic_exchange(&g_hp.next, g_hp.total);
    taken = o < g_hp.total ? o : g_hp.total;
    (void)pthread_mutex_lock(&g_hp.lk);
    g_hp.left -= g_hp.total - taken;
    if (g_hp.left == 0 && g_hp.active == 0) {
        (void)pthread_cond_broadcast(&g_hp.done);
    }
    (void)pthread_mutex_unlock(&g_hp.lk);
    return (int)taken;
}

int host_par_busy(void)
{
    int busy;
    if (!g_hp_async) {
        return 0;
    }
    (void)pthread_mutex_lock(&g_hp.lk);         /* (what the calls wrote is visible after it) */
    busy = g_hp.left > 0 || g_hp.active > 0;
    (void)pthread_mutex_unlock(&g_hp.lk);
    if (!busy) {
        g_hp_async = 0;
    }
    return busy;
}

/* MODERN-26 (host.h): a run whose calls the pool's threads alone take; -1 when there is no pool */
int host_par_start(int n, void (*fn)(void *arg, int i), void *arg)
{
    int w;
    if (n <= 0 || fn == NULL || host_par_threads() <= 1 || !hp_pool()) {
        return -1;
    }
    w = hp_want((long)n);
    if (w == 0) {
        return -1;
    }
    if (g_hp_async) {
        hp_join();
    }
    (void)pthread_mutex_lock(&g_hp.lk);
    while (g_hp.active > 0) {
        (void)pthread_cond_wait(&g_hp.done, &g_hp.lk);   /* (a thread of the last run still looking) */
    }
    g_hp.fn = fn;
    g_hp.arg = arg;
    g_hp.total = (long)n;
    atomic_store(&g_hp.next, 0);
    g_hp.left = (long)n;
    g_hp.slots = w;                             /* MODERN-44 (F10) */
    g_hp.gen++;
    hp_wake(w);
    (void)pthread_mutex_unlock(&g_hp.lk);
    g_hp_async = 1;
    return 0;
}

void host_par_run(int n, void (*fn)(void *arg, int i), void *arg)
{
    int i;
    int w;
    int urged;
    int psp = pspeed_on;                        /* MODERN-44 (F12): the speed log's times */
    long did;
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
    w = n > 1 && host_par_threads() > 1 && hp_pool() ? hp_want((long)n - 1) : 0;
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
    (void)pthread_mutex_lock(&g_hp.lk);
    while (g_hp.active > 0) {
        (void)pthread_cond_wait(&g_hp.done, &g_hp.lk);   /* (a thread of the last run still looking) */
    }
    g_hp.fn = fn;
    g_hp.arg = arg;
    g_hp.total = (long)n;
    atomic_store(&g_hp.next, 0);
    g_hp.left = (long)n;
    g_hp.slots = w;                             /* MODERN-44 (F10) */
    g_hp.gen++;
    hp_wake(w);
    (void)pthread_mutex_unlock(&g_hp.lk);
    if (psp) {
        t1 = host_now_us();
    }
    did = hp_take();
    if (psp) {
        t2 = host_now_us();
    }
    (void)pthread_mutex_lock(&g_hp.lk);
    g_hp.left -= did;
    urged = g_hp.left > 0 || g_hp.active > 0;
    if (urged) {
        hp_urge(1);                             /* MODERN-27: the calls the pool's threads still run */
    }
    while (g_hp.left > 0 || g_hp.active > 0) {
        (void)pthread_cond_wait(&g_hp.done, &g_hp.lk);
    }
    (void)pthread_mutex_unlock(&g_hp.lk);
    if (urged) {
        hp_urge(0);
    }
    if (psp) {
        pspeed_par(t2 - t1, (t1 - t0) + (host_now_us() - t2), n, w, g_hp_cpus);
    }
}

void host_par_lock(int k)
{
    (void)pthread_once(&g_hp_locks_once, hp_locks_init);
    (void)pthread_mutex_lock(&g_hp_locks[(unsigned)k % HOST_PAR_LOCKS]);
}

void host_par_unlock(int k)
{
    (void)pthread_mutex_unlock(&g_hp_locks[(unsigned)k % HOST_PAR_LOCKS]);
}
