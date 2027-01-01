/*
 * harness.h - the headless harness (DESIGN.md 9; prompt 7 "Harness"): runs core + rt + w16 with
 * the headless back end from the task entry to its end, with
 * - injected inputs: environment, virtual DOS date and time, GetTickCount's boot offset, and a
 *   script of keyboard/mouse events at virtual times;
 * - a step watchdog (statement markers and API calls, virtual time; checked build);
 * - snapshots at named checkpoint sites and at the end of the run (every data segment image,
 *   every block keyed by allocation id and labelled by the far-pointer global that points to it,
 *   the emulated stack, the registers, the clock and the queue), with SHA-256 hashes per record
 *   and per global, and a comparison with the DESIGN.md 9 mask;
 * - frame hashes (every present);
 * - an event trace (P4-8; DESIGN.md 9 "Event trace"): <outdir>/events.log records dialogs
 *   created from templates, menu and accelerator commands, sounds, changes of the set of visible
 *   top-level windows and the first hit of each marked statement, each with the first stable
 *   frame that follows it (a present not replaced for the stable time).
 * Back-end code (C library allowed).
 */
#ifndef CIV_HARNESS_H
#define CIV_HARNESS_H

#include <stdint.h>

#include "../../platform/w16/host.h"

#define HH_MAX_CHECKPOINTS 16
#define HH_MAX_ALLOW 16

typedef struct HhCheckpoint {
    const char *name;
    uint32_t site;                /* statement marker SSSS:OOOO */
} HhCheckpoint;

#define HH_MAX_PROBES 16
/* --probe NAME=SSSS:OOOO,DISP (checked build): at every hit of the statement marker, run.log gets
 * the word at 1420:(BP+DISP) and the last writer of each of its two bytes (vm_last_write), for
 * the rule 6.6 class (a) tests (tests/harness/uninit.py):
 *   probe NAME SSSS:OOOO hit N bp BBBB addr AAAA word WWWW stale S
 *         lo K SSSS:OOOO AGE A DIST SSSS:OOOO CALLS EXACT  hi (the same for the high byte)
 * S is 1 when both bytes were last written before the current frame's fr_enter; K the writer
 * kind (none/code/prolog/platform) and its site, AGE the steps since that write, A its
 * api_after, then the closest API call above the byte (vm.h VmWriteInfo: api_dist, api_site,
 * api_calls, api_exact). */
typedef struct HhProbe {
    const char *name;
    uint32_t site;
    int32_t disp;
} HhProbe;

#define HH_MAX_MARKS 1024
/* --mark NAME=SSSS:OOOO / --marks FILE: the first hit of the statement marker is an event
 * "mark" in events.log (a = the site, text = NAME); the hit counts are listed at the end */
typedef struct HhMark {
    const char *name;
    uint32_t site;
} HhMark;

typedef struct HhOptions {
    const char *gamedata;         /* verified data directory (read-only) */
    const char *rundir;           /* the run's directory: must not exist; created, gamedata copied */
    const char *outdir;           /* run.log and snapshots */
    uint16_t boot_units;          /* GetTickCount's boot offset in TickCount units (1/60 s) */
    int boot_ms_set;              /* --boot-ms (P4-9): boot_ms replaces boot_units' offset */
    uint32_t boot_ms;
    int datetime_set;
    HostDateTime datetime;        /* virtual DOS local date and time */
    const char *env;              /* environment block (NAME=value strings, final NUL); NULL: default */
    uint32_t env_len;
    uint64_t max_steps;           /* watchdog: markers + API calls (0: 2^32) */
    uint64_t max_virtual_ms;      /* watchdog: virtual time (0: none) */
    const char *script;           /* scripted input (NULL: none) */
    const char *seed_src;         /* --seed-file: a file written by an earlier port run, */
    const char *seed_name;        /* copied into the fresh run directory as this 8.3 name */
    HhCheckpoint checkpoints[HH_MAX_CHECKPOINTS];
    int ncheckpoints;
    HhProbe probes[HH_MAX_PROBES];
    int nprobes;
    HhMark marks[HH_MAX_MARKS];
    int nmarks;
    uint32_t stable_ms;           /* event trace: a present held this long is stable (0: 200) */
    int display16;                /* 1: `--display 16`, a 16-colour desktop (w16_caps_16_colours) */
    int fit_layout;               /* 1: `--fit-layout 1`, civ64's start-up layout (w16_fit_layout) */
    /* FIDELITY F105 (DESIGN.md 12.4): `--game-screen WxH|view`, the game screen (0 x 0 and 0: none,
     * the screen stays 640x480); `--layout-screen WxH`, the screen civ.prf's layout was written on
     * (w16_layout_screen_w/h; 0 x 0: 640x480) */
    int32_t game_w, game_h;
    int game_view;
    int32_t layout_w, layout_h;
    int black_desktop;            /* 1: `--desktop black`, civ64's black desktop (F107) */
    int hash_pictures;            /* 1: `--hash-pictures 1`, <outdir>/pictures.txt (harness.c) */
    /* extension S1 (DESIGN.md 12): the headless view (--host-size WxH, default 640x480), the
     * scaling options, and <outdir>/presented.log, the presented-frame trace (--presented 1) */
    int32_t host_w, host_h;
    int policy, filter, aspect;   /* present/scale.h PresentPolicy, PresentFilter, PresentAspect */
    int presented;
    int windowless;               /* extension WL: `--windowless 1`, the windowless play mode (present.h) */
    /* MODERN-02b/03 (present/pmod.h): `--prov 1` turns the provenance planes on before the core starts
     * (present_modern_prepare); `--dump-prov PREFIX` also writes, at every script line `at <ms> provdump NAME`
     * (else once at the run's end, NAME "end"), PREFIX-NAME.bmp (the screen's kinds image) and a HARNESS_PROV
     * line (stdout and <out>/prov.log) with the map client's verified rate; `--modern-pack PATH` loads a pack
     * (present_modern_set_pack) and turns Modern on.  None changes the core's run (P0). */
    int prov;
    const char *dump_prov;
    const char *modern_pack;
    int modern_defer;             /* MODERN-18: `--modern-defer 1` (present_set_modern_defer) */
    /* MODERN-04: `--review-sheet FILE.png`, a PNG contact sheet of the presented view at every provdump line (4 a
     * row, 480 x 360 each); with or without --modern-pack, so a scene list renders with and without the pack */
    const char *review_sheet;
    int stub_mode;               /* stub core only: HH_STUB_* */
    int stub_core;                /* 1: the phase-2 stub core's StubWinMain (`--core stub`);
                                     0: the translated game's WinMain */
    /* extension D2 (ext-d1-draft-E.md E.3.4): `--dos-data PATH`, the DOS source (a folder or a
     * ZIP; NULL: none), whose asset store is activated before vm_init with the result in
     * <outdir>/dos-assets.log; `--dos-inject NAME:missing|size|error|flip` (tests, repeatable) */
    const char *dos_data;
    struct {
        const char *name;
        int kind;                 /* HH_DOS_* (host_headless.h) */
    } dos_inject[8];
    int ndos_inject;
    /* extension D3a (ext-d1-draft-A.md 16, Open A5): `--probes 0` leaves the observer's probe
     * table empty for the wall-time comparison with and without it (informational); default:
     * obs_init's keys.  Ignored when the observer is compiled out (CIV_OBSERVER 0). */
    int no_probes;
    /* extension D3 (ext-d1-draft-A.md 12.2): `--graphics windows|dos` the start profile (-1: not
     * given, windows); `--switch-every MS` a toggle request at every multiple of MS virtual ms (0:
     * none); `--profile-samples MS` every registered profile's frame hash at the first tick at or
     * after every multiple of MS (0: none); `--dump-presented DIR` the frame dumps of 7.3 (NULL:
     * none).  Script lines `at <ms> profile|policy|hostsize ...` are the commands of 12.1. */
    int graphics;
    /* extension M (ext-d1-draft-D.md 13): `--zoom default|-7..+7`, the map zoom level requested
     * before the core starts (0: the default level, nothing requested) */
    int zoom;
    /* extension M (ext-d1-draft-D.md 10.2): `--mirror 1`, the mirror checks key, render and settled
     * into <outdir>/mirror.log (0: none); extension D6a: `--mirror 2` also the map display model's
     * Windows rule set and the present check (needs --dos-data) */
    int mirror;
    uint32_t switch_every_ms;
    uint32_t profile_samples_ms;
    const char *dump_presented;
    /* extension D6fS-a: `--tick-period-us US` the presentation tick's throttle, set after present_reset
     * (present_set_tick_clock): 0 none (PRESENT_TICK_EVERY: every tick with damage shows, so a frame the
     * throttle would skip is presented and, with --dump-presented, dumped), else the virtual clock with
     * period US; -1 (not given): the virtual 16,667 us.  It changes what is shown, not the core's run (P0) */
    long tick_period_us;
    /* extension D3 (ext-d1-draft-A.md 12.4): `--host-input FILE`, the 7.8 mode (NULL: none): its
     * host-form lines go through the arrival stage at VM_STEP_API (or at the n-th input-taking sync
     * for `sync <n>` lines) into the host ring, which the syncs post through the filter stage
     * (W16_TIMING_SCRIPT); <outdir>/hostinput.log records each line's arrival.  `--core-input-log 1`:
     * <outdir>/coreinput.log, every message host_sync.c posts (without --host-input it stays empty:
     * a script's hwnd-form input is posted at VM_STEP_API, not through the syncs).  Both need the
     * observer. */
    const char *host_input;
    int core_input_log;
    /* extension D4b2b2 (ext-d1-draft-C.md C.15.3, C-9): `--dos-watch F,F,...` (at most 16 frames): the
     * DOS profile's frame hash at t0 + pdos_frame_us(F) of the DOS intro, written to timeline.log as
     * `watch frame F us U sha256 SHA` (pdos_seq_set_watch; the presented N frame's hash, as the samples) */
    uint32_t dos_watch[16];
    int ndos_watch;
    /* extension D4b3 (C.15.3 `birth`): `--dos-birth-watch F,F,...` (at most 16 frames): the same at
     * t0 + pdos_frame_us(F) of DOS Birth (t0: its SeekSequence probe), written as
     * `bwatch frame F us U sha256 SHA` (pdos_seq_set_birth_watch) */
    uint32_t dos_bwatch[16];
    int ndos_bwatch;
    /* extension D4b4 (the user's direction of 2026-10-15): `--birth-continue 1`, the Birth auto-continue
     * on (pdos_seq_set_autocontinue; civ64's default; 0, the default here, keeps every earlier run's
     * input).  The syncs then take input as in the 7.8 mode (W16_TIMING_SCRIPT, also without
     * --host-input), where the produced skip is posted; with --core-input-log 1, coreinput.log gets
     *   autocontinue virtual_us US sync N
     * before the skip's two `post` lines (N: the input-taking syncs so far, the `sync <n>` that replays
     * it).  Needs the observer. */
    int birth_continue;
    /* extension BS (docs/verify/BRIEF-bs.md 5.2): `--bs-check 1`, BS1's asset checks (test 1), and
     * `--bs-mirror 1`, BS2's shadow mirror (test 2): the Birth's store (present/bs/pbs_assets.h) is
     * opened from the run directory before the core starts (<outdir>/bs-assets.log), the checks write
     * <outdir>/bs.log (present/bs/pbs_check.h).  Needs the observer. */
    int bs_check;
    int bs_mirror;
    /* extension BS3 (BRIEF-bs.md D6, 5.2 tests 4..7): `--birth-sync 1`, the Birth synchronisation on (civ64's
     * default; the harness's default 0 keeps every existing expectation): with the DOS profile registered,
     * the Windows Birth's store is opened before the core starts and the Windows profile shows the Birth
     * synchronised with DOS Birth; timeline.log gets the view's `bs ...` lines and, with --dos-birth-watch,
     * `bswatch frame F us U sha256 SHA` (the view's frame at each watched DOS Birth frame).  Without the DOS
     * profile it does nothing (presentation-diag.log `bs enabled 1 starts 0`).  Needs the observer. */
    int birth_sync;
    /* MODERN-37: `--amiga-data`, `--atari-data`, `--snes-data` the hidden profiles' sources (NULL: none, the profile
     * unregistered), opened before the observer; `--hidden-skip 1|-1` present_test_hidden_skip (0: not given) */
    const char *amiga_data;
    const char *atari_data;
    const char *snes_data;
    int hidden_skip;
} HhOptions;

enum HhStubMode { HH_STUB_NORMAL = 0, HH_STUB_HANG = 1, HH_STUB_INPUT = 2, HH_STUB_OOB = 3 };
extern int hh_stub_mode;          /* read by the stub core */

enum HhResult { HH_EXIT = 0, HH_FAULT = 1, HH_WATCHDOG = 2, HH_ERROR = 3 };

typedef struct HhReport {
    int result;                   /* enum HhResult */
    int exit_code;
    int fault_kind;
    uint32_t fault_address;
    uint32_t site;                /* the statement marker where the run stopped */
    uint64_t steps;
    uint64_t virtual_us;
    uint32_t boot_ms;
    uint32_t snapshots;
    uint32_t frames;
    uint32_t dropped_events;      /* script events that found the input queue full */
    char final_sha[65];           /* hash of the final snapshot file */
} HhReport;

int hh_run(const HhOptions *o, HhReport *r);
/* Writes <outdir>/<name>.snap and <name>.txt; *sha receives the .snap file's SHA-256. */
int hh_snapshot(const char *outdir, const char *name, char sha[65]);
/* An allowed difference for hh_compare: `len` bytes of a segment image from far address `va`. */
typedef struct HhAllow {
    uint32_t va;
    uint32_t len;
} HhAllow;

/* Compares two snapshot files: 0 when equal (under the mask when `mask`), 1 when they differ,
 * -1 on error.  The differences are printed as runs of bytes named through the layout headers'
 * globals (the narrowest global that contains them, with the offset into it).  *outside
 * receives the number of differing bytes outside the `nallow` allowed ranges; differing blocks,
 * missing records and size changes always count as outside. */
int hh_compare(const char *a, const char *b, int mask, const HhAllow *allow, uint32_t nallow,
               uint32_t *outside);

#endif /* CIV_HARNESS_H */
