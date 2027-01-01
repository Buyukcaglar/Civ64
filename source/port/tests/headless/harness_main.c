/*
 * harness_main.c - the harness program (civ_harness.exe; see harness.h).
 *
 *   civ_harness --gamedata DIR --run DIR --out DIR [--boot-units N | --boot-ms N]
 *               [--datetime Y-M-D H:M:S]
 *               [--env NAME=value]... [--max-steps N] [--max-virtual-ms N] [--script FILE]
 *               [--file-answer NAME|-]... [--slot-input TOKENS]... [--checkpoint NAME=SSSS:OOOO]...
 *               [--probe NAME=SSSS:OOOO,DISP]... [--mark NAME=SSSS:OOOO]... [--marks FILE]
 *               [--stable-ms N] [--display 256|16] [--core game|stub]
 *               [--stub-mode normal|hang|input]
 *               [--expect EXIT|FAULT|WATCHDOG] [--expect-code N] [--expect-site SSSS:OOOO]
 *               [--expect-dropped N]
 *               [--dump-frames DIR [--dump-step N] [--dump-from N]]   (DIR under build\frames)
 *               [--oob-allowlist FILE]
 *   civ_harness --compare A.snap B.snap [--mask] [--expect-equal|--expect-differ|
 *               --expect-only GLOBAL[+OFF[:LEN]][,...]]
 *
 * Prints one summary line; with --expect* the exit status says whether the run matched (0) or
 * not (1); without, it is 0 after a run that reached its end and 2 on a harness error.
 * --expect-only: the snapshots differ, and only inside the named byte ranges of layout globals.
 * --seed-file SRC=NAME: SRC (a file written by an earlier port run, under build\) is copied into
 * the fresh run directory as NAME before the start; an existing NAME is refused.
 * --file-answer: the answers of the common file dialogs (COMMDLG Open / Save As), in order: an
 * 8.3 name in the run's data directory, or "-" for Cancel; with none left a dialog is cancelled.
 * --slot-input (extension SL): the DOS Save/Load slot screen's input tokens, comma-separated, in
 * order across the run's slot screens (host_headless.h hh_push_slot_input); while tokens are queued
 * a Load or Save Game chooser with the DOS graphics visible shows the slot screen instead of taking
 * a --file-answer.
 * --oob-allowlist (prompt 5.2 item 3, DESIGN.md 3.2): FILE lists one statement marker SSSS:OOOO
 * per line (`gen/oob_allowlist.py`: the statements that carry `OOB: findings` comments); after
 * the run every out-of-range record of the checked build whose site is not listed is printed as
 * HARNESS_OOB_UNLISTED and fails the run, as does a record that did not fit (vm_oob_lost).
 * --probe (checked build; harness.h HhProbe): at every hit of the statement marker, run.log gets
 * the word at 1420:(BP+DISP) (DISP signed, strtol base 0, e.g. -8 or -0x46) and its last writers.
 * --mark / --marks (P4-8, harness.h HhMark; at most 1024): the first hit of each statement marker
 * is an event of <out>/events.log; FILE has one "NAME SSSS:OOOO" per line ('#' lines skipped).
 * --boot-ms N (P4-9): GetTickCount's boot offset in milliseconds (0..2^32-1), for tests that need
 * an offset beyond --boot-units' 32,767 TickCount units, such as the TickCount wrap at 71,582,788
 * ms (findings H10); the last of --boot-units and --boot-ms counts.
 * --stable-ms: the event trace's stable time (default 200 ms of virtual time).
 * --display 16 (P4-8): GetDeviceCaps reports a 16-colour desktop (w16_int.h w16_caps_16_colours),
 * for the game's artwork conversion (dialog 666); 256, the default, is the recorded table.
 * --hash-pictures 1 (P4-9): <outdir>/pictures.txt, the SHA-256 of every picture that reaches
 * DitherPictureTo16Colors (harness.c hash_picture; with --display 16).
 * --fit-layout 1 (FIDELITY F103, F104): civ64's window fits (w16_int.h w16_fit_layout): the
 * start-up layout and the About box's size; without it both are the original's.
 * --game-screen WxH|view (FIDELITY F105, DESIGN.md 12.4): when the game opens its map window the
 * virtual screen takes that size (view: the --host-size view's at the current scale, as civ64);
 * without it the screen stays 640x480.  --layout-screen WxH: the screen civ.prf's layout was
 * written on (civ64.cfg layout_screen; without it 640x480), for F105's layout following.
 * --desktop gray|black (FIDELITY F24, F107): the emulated desktop's colour; gray (192,192,192), the
 * default, or civ64's black.
 * Extension S1 (DESIGN.md 12): --host-size WxH (the headless view, default 640x480),
 * --scale-mode integer|fit, --filter nearest|sharp, --aspect square|4:3|gameplay|both (A43), --presented 1
 * (<out>/presented.log: every present of present/ with the presented frame hash).  None of them
 * changes the core's run (invariant P0 of the extension prompt).
 * Extension D2 (ext-d1-draft-E.md E.3.4): --dos-data PATH (a folder or a ZIP of Civilization for
 * DOS, read only): the DOS asset store is activated before the emulation and its result written to
 * <out>/dos-assets.log; --dos-inject NAME:missing|size|error|flip (repeatable, tests) makes the
 * DOS read of NAME fail that way.  Neither changes the core's run (P0).  Extension D4b2b1: whenever
 * the DOS profile is registered (a working store) <out>/timeline.log holds the DOS timelines' steps
 * (`step <seq> <op> frame F us U dos ADDR arg A`) and the sequencer's probe hits (`probe <name>
 * enter|exit ra SSSS:OOOO us U`; ext-d1-draft-C.md C.15.3); no option, P0 unchanged.
 * Extension D3a (ext-d1-draft-A.md 16, Open A5): --probes 0 leaves the observer's probe table
 * empty (the wall-time comparison with and without it; informational).  The default installs
 * every key; neither changes the core's run (P0).
 * Extension D3 (ext-d1-draft-A.md 12): --graphics windows|dos (the start profile; dos without a
 * working DOS asset store exits 2), --switch-every MS (a profile toggle request at every multiple of
 * MS virtual ms), --profile-samples MS (every registered profile's frame hash at the first tick at
 * or after every multiple of MS) and the script's commands `at <ms> profile windows|dos|toggle`,
 * `at <ms> policy integer|fit [nearest|sharp] [square|4:3]`, `at <ms> hostsize WxH` write
 * <out>/profiles.log; --dump-presented DIR writes the frame dumps of 7.3 (presented-NNNNN.bmp,
 * tick-NNNNN.bmp).  The --aspect default is 4:3, civ64's (extension UX3, again as decision X3 had it;
 * UX2 had made it square; 4:3 acts on 320x200 frames only, and not on DOS Birth: profile.h square_only;
 * extension UX5: the DOS intro and title menu follow it).  Extension UX3: --presented 2 also gives every show line ` layout SWxSH at
 * OX,OY pixel AN/AD` (present_view_layout) and every cursor line ` factors KXxKY` (present_pointer_factors);
 * --presented 1 is unchanged.
 * Under CIV_OBSERVER 0 --graphics dos, --switch-every and the profile command exit 2.  None of them
 * changes the core's run (P0).
 * Extension M (ext-d1-draft-D.md 13): --zoom default|-7..+7 (the map zoom level from the start;
 * default and 0 are the same; -7 halves, +7 doubles; unit ZF) and the script
 * command `at <ms> zoom -7..+7|0|reset`; presented.log's
 * show lines gain `zoom L view CWxCH view_sha256 SHA` while the layer is drawn, `zoom refused
 * <reason>` lines, and --dump-presented view-NNNNN.bmp.  Under CIV_OBSERVER 0 both exit 2.  Neither
 * changes the core's run (P0).  --mirror 1 writes <out>/mirror.log (the key, render and settled checks,
 * draft D 10); extension D6a: --mirror 2 adds the map display model's Windows rule set and the present
 * check (M2) and needs --dos-data (exit 2 without it).  Neither changes the core's run (P0).
 * The 7.8 mode (ext-d1-draft-A.md 12.4): --host-input FILE feeds host-form lines (`at <ms>` or
 * `sync <n>`: hkey, hmouse, hwheel, hchar, hfocus, hcapture, hquit; and the commands) through the
 * presentation's arrival stage and posts them at the syncs through its filter stage, as civ64 does;
 * <out>/hostinput.log records each line's arrival.  --core-input-log 1 writes <out>/coreinput.log,
 * every message the syncs post.  Under CIV_OBSERVER 0 both exit 2.
 * Extension D4b2b2 (ext-d1-draft-C.md C.15.3): --dos-watch F,F,... writes the DOS profile's frame hash
 * at t0 + pdos_frame_us(F) of the DOS intro into <out>/timeline.log (`watch frame F us U sha256 SHA`);
 * extension D4b3: --dos-birth-watch F,F,... the same for DOS Birth (`bwatch frame F us U sha256 SHA`);
 * the script line `at <ms> burn <d>` advances the virtual clock by d ms at the first API step at or
 * after ms, with no presentation tick in between (a long CPU-bound gap, T6); run.log records it as
 * `burn virtual_us A to B`.  This changes the core's run (its clock): a burn run is its own scenario.
 * Extension D4b4 (the user's direction of 2026-10-15): --birth-continue 0|1 (default 0) turns the Birth
 * auto-continue on, civ64's default: with the DOS profile visible when DOS Birth's hand-over came first,
 * the presentation gives the core its Birth skip (an Escape press and release) at an input-taking sync,
 * which then take input as in the 7.8 mode; coreinput.log (--core-input-log 1) gets an `autocontinue
 * virtual_us US sync N` line.  This changes the core's run (one more input event).  Under CIV_OBSERVER 0
 * it exits 2.
 * Extension BS (docs/verify/BRIEF-bs.md 5.2): --bs-check 0|1 runs BS1's asset checks (test 1) and
 * --bs-mirror 0|1 BS2's shadow mirror (test 2): the Windows Birth's store is read from the run directory
 * before the core starts (<out>/bs-assets.log), the checks write <out>/bs.log.  Neither changes the
 * core's run (P0).  Under CIV_OBSERVER 0 both exit 2.
 * Extension BS3: --birth-sync 0|1 (default 0; civ64's default is on) turns the Birth synchronisation on:
 * with the DOS profile registered the Windows profile shows the Windows Birth at DOS Birth's pace
 * (present/bs/pbs_view.h); timeline.log gets its `bs` lines and, with --dos-birth-watch, `bswatch`
 * lines.  It does not change the core's run (P0).  Under CIV_OBSERVER 0 it exits 2.
 * MODERN-37: --amiga-data PATH and --atari-data PATH (a folder, or a ZIP holding `game` / `GAME.PRG`) and
 * --snes-data PATH (an .sfc/.smc image, or a ZIP holding one) open the Amiga, Atari ST and SNES graphics before
 * the observer starts, so that they are registered (hidden) and the script's `profile amiga|atarist|snes` can
 * show them; <out>/hidden-assets.log gets one line each.  --hidden-skip 1 makes the hidden profiles skip the map
 * drawing's probes under every clock (present_test_hidden_skip; civ64's rule is the host clock only), -1 never:
 * the test of the skip compares the two runs' presented frames.  None changes the core's run (P0).  Under
 * CIV_OBSERVER 0 they exit 2.
 * Extension D6fS-a: --tick-period-us US sets the presentation tick's throttle after present_reset: 0 none
 * (every tick with damage shows, so every frame the virtual 16,667 us period would skip is presented and,
 * with --dump-presented, dumped), else the virtual clock with period US.  It changes what is shown, not
 * the core's run (P0).
 * Extension WL (docs/ext-WL-record.md): --windowless 0|1 (default 0) turns the windowless play mode on from the start
 * (present.h present_set_windowless); the script command `windowless on|off` changes it at a time.  presented.log's
 * lines get ` wl CWxCH` while the canvas shows, ` wl MISMATCH` when it differs from its definition (wl.h pwl_check),
 * and a `wl shows S pauses P arranges A mismatches M` line before its end line.  It changes what is shown, not the
 * core's run (P0).  Under CIV_OBSERVER 0 --windowless 1 exits 2.
 * MODERN-02b/03 (present/pmod.h): --prov 1 turns the provenance planes on from the start; --dump-prov PREFIX
 * writes at every script line `at <ms> provdump NAME` (else at the run's end, NAME "end") PREFIX-NAME.bmp, the
 * screen's kinds image (NONE black, PIC green/red, TILE blue/magenta, GLYPH white, MATERIAL grey, CHROME yellow),
 * and a line `HARNESS_PROV NAME ...` (also <out>/prov.log) with the map client's counts and verified rates;
 * --modern-pack PATH loads a Modern pack and draws it.  None changes the core's run (P0); under CIV_OBSERVER 0
 * they exit 2.  With --dump-prov each provdump also writes PREFIX-NAME-view.bmp (the presented view) and a line
 * `HARNESS_MODERN NAME active A drawn D fallback F unverified U` (the compositor's host pixels since the last).
 * MODERN-04: --review-sheet FILE.png writes a PNG contact sheet of the presented view at every provdump line (with
 * or without --modern-pack: the review harness's scene list); the script lines `at <ms> crt|onetoone|modern on|off`
 * switch CRT scanlines, 1:1 pixels and Modern for the scenes that follow.
 * MODERN-18: --modern-defer 1 composes Modern's core frames in the tick's passes, as under the host clock (each pass
 * whole in one tick; present_set_modern_defer), and every provdump first ends a pass (present_flush_modern).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/gen/civ_layout.h"
#include "../../platform/w16/vm.h"
#include "../../present/profile.h"
#include "../../present/scale.h"
#include "harness.h"
#include "host_headless.h"
#include "../../present/map/pmap.h"

#define OOB_MAX_ALLOW 4096u
static uint32_t g_oob_allow[OOB_MAX_ALLOW];
static uint32_t g_noob_allow;

/* the allowlist file: SSSS:OOOO at the start of each line; '#' lines and other lines skipped */
static int load_oob_allowlist(const char *path)
{
    char line[256];
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "harness: cannot read %s\n", path);
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        unsigned sel, off;
        if (line[0] == '#' || sscanf(line, "%4x:%4x", &sel, &off) != 2) {
            continue;
        }
        if (g_noob_allow >= OOB_MAX_ALLOW) {
            fclose(f);
            fprintf(stderr, "harness: %s has more than %u sites\n", path, OOB_MAX_ALLOW);
            return -1;
        }
        g_oob_allow[g_noob_allow++] = ((uint32_t)sel << 16) | (uint32_t)off;
    }
    fclose(f);
    return 0;
}

/* the number of out-of-range records whose site is not in the allowlist (each printed), plus
 * the records that did not fit */
static uint32_t oob_unlisted(void)
{
    uint32_t i, k, n = 0u;
    for (i = 0; i < vm_oob_count; i++) {
        const VmOobHit *h = &vm_oob_hits[i];
        for (k = 0; k < g_noob_allow && g_oob_allow[k] != h->site; k++) {
        }
        if (k == g_noob_allow) {
            n++;
            printf("HARNESS_OOB_UNLISTED site %04X:%04X addr %08X obj %08X what %u index %u "
                   "count %u\n", (unsigned)(h->site >> 16), (unsigned)(h->site & 0xFFFFu),
                   (unsigned)h->addr, (unsigned)h->obj, (unsigned)h->what, (unsigned)h->index,
                   (unsigned)h->count);
        }
    }
    printf("HARNESS_OOB records %u lost %u unlisted %u (allowlist %u sites)\n",
           (unsigned)vm_oob_count, (unsigned)vm_oob_lost, (unsigned)n, (unsigned)g_noob_allow);
    return n + vm_oob_lost;
}

static const char *result_name(int r)
{
    return r == HH_EXIT ? "EXIT" : r == HH_FAULT ? "FAULT" : r == HH_WATCHDOG ? "WATCHDOG" : "ERROR";
}

/* day of the week, 0 = Sunday (Gregorian) */
static uint8_t day_of_week(unsigned y, unsigned m, unsigned d)
{
    static const unsigned t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3u) {
        y -= 1u;
    }
    return (uint8_t)((y + y / 4u - y / 100u + y / 400u + t[(m - 1u) % 12u] + d) % 7u);
}

static int parse_site(const char *s, uint32_t *site)
{
    unsigned sel;
    unsigned off;
    if (sscanf(s, "%x:%x", &sel, &off) != 2 || sel > 0xFFFFu || off > 0xFFFFu) {
        return -1;
    }
    *site = ((uint32_t)sel << 16) | off;
    return 0;
}

/* "GLOBAL[+OFF[:LEN]][,...]": byte ranges of layout globals (OFF and LEN as in strtoul base 0;
 * the default range is the whole global, or its rest after OFF) */
static int add_mark(HhOptions *o, const char *name, size_t n, const char *site)
{
    static char names[HH_MAX_MARKS][48];
    if (o->nmarks >= HH_MAX_MARKS || n == 0u || parse_site(site, &o->marks[o->nmarks].site) != 0) {
        return -1;
    }
    if (n >= sizeof names[0]) {
        n = sizeof names[0] - 1u;
    }
    memcpy(names[o->nmarks], name, n);
    names[o->nmarks][n] = '\0';
    o->marks[o->nmarks].name = names[o->nmarks];
    o->nmarks++;
    return 0;
}

/* --marks FILE: "NAME SSSS:OOOO" lines */
static int load_marks(HhOptions *o, const char *path)
{
    FILE *f = fopen(path, "r");
    char line[256];
    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char name[64];
        char site[32];
        if (line[0] == '#' || sscanf(line, "%63s %31s", name, site) != 2) {
            continue;
        }
        if (add_mark(o, name, strlen(name), site) != 0) {
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    return 0;
}

static int parse_allow(const char *spec, HhAllow *allow, uint32_t *nallow)
{
    char buf[256];
    char *item;
    char *next;
    if (strlen(spec) >= sizeof buf) {
        return -1;
    }
    strcpy(buf, spec);
    for (item = buf; item != NULL; item = next) {
        char *plus;
        char *colon;
        const CivGlobalDesc *g = NULL;
        unsigned long off = 0ul;
        unsigned long len;
        uint32_t k;
        next = strchr(item, ',');
        if (next != NULL) {
            *next++ = '\0';
        }
        plus = strchr(item, '+');
        colon = strchr(item, ':');
        if (plus != NULL) {
            *plus = '\0';
        }
        if (colon != NULL) {
            *colon = '\0';
        }
        for (k = 0u; k < civ_globals_count; k++) {
            if (strcmp(civ_globals[k].name, item) == 0) {
                g = &civ_globals[k];
                break;
            }
        }
        if (g == NULL || *nallow >= HH_MAX_ALLOW) {
            return -1;
        }
        if (plus != NULL) {
            off = strtoul(plus + 1, NULL, 0);
        }
        if (off >= g->size) {
            return -1;
        }
        len = (colon != NULL) ? strtoul(colon + 1, NULL, 0) : g->size - off;
        if (len == 0ul || len > g->size - off) {
            return -1;
        }
        allow[*nallow].va = g->va + (uint32_t)off;
        allow[*nallow].len = (uint32_t)len;
        (*nallow)++;
    }
    return 0;
}

int main(int argc, char **argv)
{
    HhOptions o;
    int zoom_given = 0;                       /* --zoom (refused under CIV_OBSERVER 0) */
    HhReport r;
    static char env[4096];
    uint32_t env_len = 0u;
    const char *expect = NULL;
    long expect_code = 0;
    int have_code = 0;
    uint32_t expect_site = 0u;
    int have_site = 0;
    long expect_dropped = 0;
    int have_dropped = 0;
    const char *oob_allow = NULL;
    int oob_fail = 0;
    int i;
    memset(&o, 0, sizeof o);
    if (argc >= 4 && strcmp(argv[1], "--compare") == 0) {
        static HhAllow allow[HH_MAX_ALLOW];
        uint32_t nallow = 0u;
        uint32_t outside = 0u;
        int only = 0;
        int mask = 0;
        int want = -1;
        int d;
        for (i = 4; i < argc; i++) {
            if (strcmp(argv[i], "--mask") == 0) {
                mask = 1;
            } else if (strcmp(argv[i], "--expect-equal") == 0) {
                want = 0;
            } else if (strcmp(argv[i], "--expect-differ") == 0) {
                want = 1;
            } else if (strcmp(argv[i], "--expect-only") == 0 && i + 1 < argc) {
                if (parse_allow(argv[++i], allow, &nallow) != 0) {
                    fprintf(stderr, "harness: --expect-only GLOBAL[+OFF[:LEN]][,...]\n");
                    return 2;
                }
                only = 1;
                want = 1;
            } else {
                fprintf(stderr, "harness: unknown compare option %s\n", argv[i]);
                return 2;
            }
        }
        d = hh_compare(argv[2], argv[3], mask, allow, nallow, &outside);
        printf("COMPARE %s%s", d < 0 ? "ERROR" : d ? "DIFFER" : "EQUAL", mask ? " (masked)" : "");
        if (only) {
            printf(", %u differing bytes outside the allowed ranges", (unsigned)outside);
        }
        printf("\n");
        if (d < 0) {
            return 2;
        }
        return ((want < 0 || want == d) && !(only && outside != 0u)) ? 0 : 1;
    }
    o.aspect = PRESENT_ASPECT_4_3;            /* extension UX3: civ64's default again (X3; UX2 had square) */
    o.graphics = -1;
    o.tick_period_us = -1;                    /* extension D6fS-a: the virtual 16,667 us */
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = (i + 1 < argc) ? argv[i + 1] : NULL;
        if (v == NULL) {
            fprintf(stderr, "harness: %s needs a value\n", a);
            return 2;
        }
        i++;
        if (strcmp(a, "--gamedata") == 0) {
            o.gamedata = v;
        } else if (strcmp(a, "--run") == 0) {
            o.rundir = v;
        } else if (strcmp(a, "--out") == 0) {
            o.outdir = v;
        } else if (strcmp(a, "--boot-units") == 0) {
            o.boot_units = (uint16_t)(strtoul(v, NULL, 0) & 0x7FFFu);
            o.boot_ms_set = 0;
        } else if (strcmp(a, "--boot-ms") == 0) {
            o.boot_ms = (uint32_t)strtoul(v, NULL, 0);
            o.boot_ms_set = 1;
        } else if (strcmp(a, "--datetime") == 0) {
            unsigned y, mo, d, h, mi, s;
            if (sscanf(v, "%u-%u-%u %u:%u:%u", &y, &mo, &d, &h, &mi, &s) != 6 || mo < 1u ||
                mo > 12u) {
                fprintf(stderr, "harness: --datetime \"YYYY-MM-DD HH:MM:SS\"\n");
                return 2;
            }
            o.datetime_set = 1;
            o.datetime.year = (uint16_t)y;
            o.datetime.month = (uint8_t)mo;
            o.datetime.day = (uint8_t)d;
            o.datetime.hour = (uint8_t)h;
            o.datetime.minute = (uint8_t)mi;
            o.datetime.second = (uint8_t)s;
            o.datetime.hundredths = 0u;
            o.datetime.dow = day_of_week(y, mo, d);
        } else if (strcmp(a, "--env") == 0) {
            size_t n = strlen(v) + 1u;
            if (env_len + n + 1u > sizeof env) {
                fprintf(stderr, "harness: environment too long\n");
                return 2;
            }
            memcpy(env + env_len, v, n);
            env_len += (uint32_t)n;
            env[env_len] = '\0';
            o.env = env;
            o.env_len = env_len + 1u;
        } else if (strcmp(a, "--max-steps") == 0) {
            o.max_steps = strtoull(v, NULL, 0);
        } else if (strcmp(a, "--max-virtual-ms") == 0) {
            o.max_virtual_ms = strtoull(v, NULL, 0);
        } else if (strcmp(a, "--dump-frames") == 0) {
            hh_dump_dir = v;
        } else if (strcmp(a, "--dump-step") == 0) {
            hh_dump_step = (uint32_t)strtoul(v, NULL, 0);
        } else if (strcmp(a, "--dump-from") == 0) {
            hh_dump_from = (uint32_t)strtoul(v, NULL, 0);
        } else if (strcmp(a, "--oob-allowlist") == 0) {
            oob_allow = v;
        } else if (strcmp(a, "--script") == 0) {
            o.script = v;
        } else if (strcmp(a, "--seed-file") == 0) {
            /* SRC=NAME: copy SRC (a file of an earlier port run) into the fresh run directory */
            static char src[1024];
            const char *eq = strchr(v, '=');
            size_t n = eq != NULL ? (size_t)(eq - v) : 0u;
            if (eq == NULL || n == 0u || n >= sizeof src || eq[1] == '\0' || strlen(eq + 1) > 12u ||
                strpbrk(eq + 1, "\\/:") != NULL) {
                fprintf(stderr, "harness: --seed-file SRC=NAME (NAME an 8.3 name)\n");
                return 2;
            }
            memcpy(src, v, n);
            src[n] = '\0';
            o.seed_src = src;
            o.seed_name = eq + 1;
        } else if (strcmp(a, "--file-answer") == 0) {
            /* the next answer of a common file dialog: an 8.3 name, or "-" to cancel */
            if (hh_push_file_answer(strcmp(v, "-") == 0 ? "" : v) != 0) {
                fprintf(stderr, "harness: --file-answer NAME (8.3, at most 16 answers)\n");
                return 2;
            }
        } else if (strcmp(a, "--slot-input") == 0) {
            /* extension SL: the DOS slot screen's input tokens (host_headless.h hh_push_slot_input) */
            if (hh_push_slot_input(v) != 0) {
                fprintf(stderr, "harness: --slot-input TOKEN[,TOKEN]... (see host_headless.h)\n");
                return 2;
            }
        } else if (strcmp(a, "--checkpoint") == 0) {
            const char *eq = strchr(v, '=');
            if (eq == NULL || o.ncheckpoints >= HH_MAX_CHECKPOINTS ||
                parse_site(eq + 1, &o.checkpoints[o.ncheckpoints].site) != 0) {
                fprintf(stderr, "harness: --checkpoint NAME=SSSS:OOOO\n");
                return 2;
            }
            {
                static char names[HH_MAX_CHECKPOINTS][64];
                size_t n = (size_t)(eq - v);
                if (n >= sizeof names[0]) {
                    n = sizeof names[0] - 1u;
                }
                memcpy(names[o.ncheckpoints], v, n);
                names[o.ncheckpoints][n] = '\0';
                o.checkpoints[o.ncheckpoints].name = names[o.ncheckpoints];
            }
            o.ncheckpoints++;
        } else if (strcmp(a, "--probe") == 0) {
            static char pnames[HH_MAX_PROBES][64];
            const char *eq = strchr(v, '=');
            const char *comma = eq != NULL ? strchr(eq, ',') : NULL;
            char *end = NULL;
            long disp = 0;
            size_t n;
            if (comma != NULL) {
                disp = strtol(comma + 1, &end, 0);
            }
            if (comma == NULL || o.nprobes >= HH_MAX_PROBES || end == comma + 1 || *end != '\0' ||
                disp < -0x8000L || disp > 0x7FFFL ||
                parse_site(eq + 1, &o.probes[o.nprobes].site) != 0) {
                fprintf(stderr, "harness: --probe NAME=SSSS:OOOO,DISP (at most %d)\n",
                        HH_MAX_PROBES);
                return 2;
            }
            n = (size_t)(eq - v);
            if (n >= sizeof pnames[0]) {
                n = sizeof pnames[0] - 1u;
            }
            memcpy(pnames[o.nprobes], v, n);
            pnames[o.nprobes][n] = '\0';
            o.probes[o.nprobes].name = pnames[o.nprobes];
            o.probes[o.nprobes].disp = (int32_t)disp;
            o.nprobes++;
        } else if (strcmp(a, "--mark") == 0) {
            const char *eq = strchr(v, '=');
            if (eq == NULL || add_mark(&o, v, (size_t)(eq - v), eq + 1) != 0) {
                fprintf(stderr, "harness: --mark NAME=SSSS:OOOO (at most %d)\n", HH_MAX_MARKS);
                return 2;
            }
        } else if (strcmp(a, "--marks") == 0) {
            if (load_marks(&o, v) != 0) {
                fprintf(stderr, "harness: --marks FILE: unreadable, or a bad line, or more than %d\n",
                        HH_MAX_MARKS);
                return 2;
            }
        } else if (strcmp(a, "--stable-ms") == 0) {
            o.stable_ms = (uint32_t)strtoul(v, NULL, 10);
        } else if (strcmp(a, "--hash-pictures") == 0) {
            o.hash_pictures = atoi(v) != 0;
        } else if (strcmp(a, "--host-size") == 0) {
            int w = 0;
            int h = 0;
            if (sscanf(v, "%dx%d", &w, &h) != 2 || w < 1 || h < 1 || w > 8192 || h > 8192) {
                fprintf(stderr, "harness: --host-size WxH (1..8192)\n");
                return 2;
            }
            o.host_w = w;
            o.host_h = h;
        } else if (strcmp(a, "--scale-mode") == 0) {
            o.policy = strcmp(v, "fit") == 0 ? PRESENT_FIT : PRESENT_INTEGER;
            if (strcmp(v, "fit") != 0 && strcmp(v, "integer") != 0) {
                fprintf(stderr, "harness: --scale-mode integer|fit\n");
                return 2;
            }
        } else if (strcmp(a, "--filter") == 0) {
            o.filter = strcmp(v, "sharp") == 0 ? PRESENT_SHARP : strcmp(v, "smooth") == 0 ? PRESENT_SMOOTH
                       : strcmp(v, "scalenx") == 0 ? PRESENT_SCALENX : PRESENT_NEAREST;   /* FILTER-65 */
            if (strcmp(v, "sharp") != 0 && strcmp(v, "nearest") != 0 && strcmp(v, "smooth") != 0 &&
                strcmp(v, "scalenx") != 0) {
                fprintf(stderr, "harness: --filter nearest|sharp|smooth|scalenx\n");
                return 2;
            }
        } else if (strcmp(a, "--aspect") == 0) {
            /* extension A43: gameplay and both add the DOS gameplay item's bit, as civ64's --aspect */
            o.aspect = strcmp(v, "4:3") == 0 ? PRESENT_ASPECT_4_3
                       : strcmp(v, "gameplay") == 0 ? PRESENT_ASPECT_PLAY
                       : strcmp(v, "both") == 0 ? (PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY) : PRESENT_SQUARE;
            if (strcmp(v, "4:3") != 0 && strcmp(v, "square") != 0 && strcmp(v, "gameplay") != 0 &&
                strcmp(v, "both") != 0) {
                fprintf(stderr, "harness: --aspect square|4:3|gameplay|both\n");
                return 2;
            }
        } else if (strcmp(a, "--presented") == 0) {
            o.presented = atoi(v) >= 2 ? 2 : atoi(v) != 0;   /* extension UX3: 2 adds the layout fields */
        } else if (strcmp(a, "--display") == 0) {
            if (strcmp(v, "16") == 0) {
                o.display16 = 1;
            } else if (strcmp(v, "256") == 0) {
                o.display16 = 0;
            } else {
                fprintf(stderr, "harness: --display 256|16\n");
                return 2;
            }
        } else if (strcmp(a, "--fit-layout") == 0) {
            o.fit_layout = atoi(v) != 0;
        } else if (strcmp(a, "--desktop") == 0) {
            if (strcmp(v, "black") == 0) {
                o.black_desktop = 1;
            } else if (strcmp(v, "gray") == 0) {
                o.black_desktop = 0;
            } else {
                fprintf(stderr, "harness: --desktop gray|black\n");
                return 2;
            }
        } else if (strcmp(a, "--game-screen") == 0 || strcmp(a, "--layout-screen") == 0) {
            int w = 0;
            int h = 0;
            int game = strcmp(a, "--game-screen") == 0;
            if (game && strcmp(v, "view") == 0) {
                o.game_view = 1;
            } else if (sscanf(v, "%dx%d", &w, &h) != 2 || w < 640 || h < 480 || w > 2726 ||
                       h > 1600) {
                fprintf(stderr, "harness: %s WxH (640..2726 x 480..1600)%s\n", a,
                        game ? " or view" : "");
                return 2;
            } else if (game) {
                o.game_w = w;
                o.game_h = h;
            } else {
                o.layout_w = w;
                o.layout_h = h;
            }
        } else if (strcmp(a, "--dos-data") == 0) {
            o.dos_data = v;
        } else if (strcmp(a, "--dos-inject") == 0) {
            static char names[8][16];
            const char *colon = strchr(v, ':');
            size_t len = colon != NULL ? (size_t)(colon - v) : 0u;
            int kind = colon == NULL ? 0 : strcmp(colon + 1, "missing") == 0 ? HH_DOS_MISSING :
                       strcmp(colon + 1, "size") == 0 ? HH_DOS_SIZE :
                       strcmp(colon + 1, "error") == 0 ? HH_DOS_ERROR :
                       strcmp(colon + 1, "flip") == 0 ? HH_DOS_FLIP : 0;
            if (kind == 0 || len == 0u || len > 12u || o.ndos_inject >= 8) {
                fprintf(stderr, "harness: --dos-inject NAME:missing|size|error|flip (at most 8)\n");
                return 2;
            }
            memcpy(names[o.ndos_inject], v, len);
            names[o.ndos_inject][len] = '\0';
            o.dos_inject[o.ndos_inject].name = names[o.ndos_inject];
            o.dos_inject[o.ndos_inject].kind = kind;
            o.ndos_inject++;
        } else if (strcmp(a, "--probes") == 0) {
            o.no_probes = atoi(v) == 0;
        } else if (strcmp(a, "--zoom") == 0) {
            o.zoom = strcmp(v, "default") == 0 || strcmp(v, "0") == 0 ? 0
                     : (v[0] == '-' || v[0] == '+') && v[1] >= '1' && v[1] <= '7' && v[2] == '\0'
                         ? (v[0] == '-' ? -(v[1] - '0') : v[1] - '0')
                         : -99;
            if (o.zoom == -99) {
                fprintf(stderr, "harness: --zoom default|0|-7..+7\n");
                return 2;
            }
            zoom_given = 1;
        } else if (strcmp(a, "--mirror") == 0) {
            /* draft D 10.2: 1 the M gate's checks; 2 also the map display model's Windows rule set and the
             * present check (extension D6a, M2), with the DOS profile (--dos-data, draft B B19) */
            if (strcmp(v, "1") != 0 && strcmp(v, "2") != 0) {
                fprintf(stderr, "harness: --mirror 1|2\n");
                return 2;
            }
            o.mirror = v[0] - '0';
        } else if (strcmp(a, "--graphics") == 0) {
            o.graphics = strcmp(v, "windows") == 0 ? PRESENT_PROFILE_WINDOWS
                         : strcmp(v, "dos") == 0   ? PRESENT_PROFILE_DOS
                         : strcmp(v, "modern") == 0 ? PRESENT_PROFILE_MODERN   /* MODERN-03c: needs --modern-pack */
                                                   : -2;
            if (o.graphics == -2) {
                fprintf(stderr, "harness: --graphics windows|dos|modern\n");
                return 2;
            }
        } else if (strcmp(a, "--switch-every") == 0 || strcmp(a, "--profile-samples") == 0) {
            char *end = NULL;
            unsigned long ms = strtoul(v, &end, 10);
            if (end == v || *end != '\0' || ms == 0u || ms > 86400000u) {
                fprintf(stderr, "harness: %s MS (1..86400000)\n", a);
                return 2;
            }
            if (a[2] == 's') {
                o.switch_every_ms = (uint32_t)ms;
            } else {
                o.profile_samples_ms = (uint32_t)ms;
            }
        } else if (strcmp(a, "--dump-presented") == 0) {
            o.dump_presented = v;
        } else if (strcmp(a, "--tick-period-us") == 0) {
            /* extension D6fS-a: the presentation tick's throttle (0: none) */
            char *end = NULL;
            unsigned long us = strtoul(v, &end, 10);
            if (end == v || *end != '\0' || us > 1000000u) {
                fprintf(stderr, "harness: --tick-period-us US (0..1000000)\n");
                return 2;
            }
            o.tick_period_us = (long)us;
        } else if (strcmp(a, "--host-input") == 0) {
            o.host_input = v;
        } else if (strcmp(a, "--dos-watch") == 0 || strcmp(a, "--dos-birth-watch") == 0) {
            const char *q = v;
            int birth = a[6] == 'b';                   /* --dos-birth-watch (extension D4b3) */
            uint32_t *fr = birth ? o.dos_bwatch : o.dos_watch;
            int *nf = birth ? &o.ndos_bwatch : &o.ndos_watch;
            *nf = 0;
            while (*q != '\0') {
                char *end = NULL;
                unsigned long f = strtoul(q, &end, 10);
                if (end == q || f > 1000000u || *nf >= 16 || (*end != ',' && *end != '\0')) {
                    fprintf(stderr, "harness: %s F,F,... (at most 16 frames)\n", a);
                    return 2;
                }
                fr[(*nf)++] = (uint32_t)f;
                q = *end == ',' ? end + 1 : end;
            }
        } else if (strcmp(a, "--core-input-log") == 0) {
            o.core_input_log = atoi(v) != 0;
        } else if (strcmp(a, "--birth-continue") == 0) {
            if (strcmp(v, "0") != 0 && strcmp(v, "1") != 0) {
                fprintf(stderr, "harness: --birth-continue 0|1\n");
                return 2;
            }
            o.birth_continue = v[0] == '1';
        } else if (strcmp(a, "--bs-check") == 0 || strcmp(a, "--bs-mirror") == 0) {
            /* extension BS (BRIEF-bs.md 5.2): test 1, test 2 */
            if (strcmp(v, "0") != 0 && strcmp(v, "1") != 0) {
                fprintf(stderr, "harness: %s 0|1\n", a);
                return 2;
            }
            if (a[5] == 'c') {
                o.bs_check = v[0] == '1';
            } else {
                o.bs_mirror = v[0] == '1';
            }
        } else if (strcmp(a, "--windowless") == 0) {
            /* extension WL (docs/ext-WL-record.md) */
            if (strcmp(v, "0") != 0 && strcmp(v, "1") != 0) {
                fprintf(stderr, "harness: --windowless 0|1\n");
                return 2;
            }
            o.windowless = v[0] == '1';
        } else if (strcmp(a, "--prov") == 0) {
            /* MODERN-02b: the provenance planes from the start */
            if (strcmp(v, "0") != 0 && strcmp(v, "1") != 0) {
                fprintf(stderr, "harness: --prov 0|1\n");
                return 2;
            }
            o.prov = v[0] == '1';
        } else if (strcmp(a, "--dump-prov") == 0) {
            o.dump_prov = v;                   /* MODERN-02b: kinds images and HARNESS_PROV lines */
            o.prov = 1;
        } else if (strcmp(a, "--review-sheet") == 0) {
            o.review_sheet = v;                /* MODERN-04: the contact sheet of the provdump views */
        } else if (strcmp(a, "--modern-pack") == 0) {
            o.modern_pack = v;                 /* MODERN-03a: a Modern pack, drawn */
            o.prov = 1;
        } else if (strcmp(a, "--modern-defer") == 0) {
            /* MODERN-18: Modern's core frames composed by the tick's passes (present_set_modern_defer) */
            if (strcmp(v, "0") != 0 && strcmp(v, "1") != 0) {
                fprintf(stderr, "harness: --modern-defer 0|1\n");
                return 2;
            }
            o.modern_defer = v[0] == '1';
        } else if (strcmp(a, "--birth-sync") == 0) {
            /* extension BS3 (BRIEF-bs.md D6) */
            if (strcmp(v, "0") != 0 && strcmp(v, "1") != 0) {
                fprintf(stderr, "harness: --birth-sync 0|1\n");
                return 2;
            }
            o.birth_sync = v[0] == '1';
        } else if (strcmp(a, "--amiga-data") == 0) {
            o.amiga_data = v;                 /* MODERN-37: the hidden profiles' sources */
        } else if (strcmp(a, "--atari-data") == 0) {
            o.atari_data = v;
        } else if (strcmp(a, "--snes-data") == 0) {
            o.snes_data = v;
        } else if (strcmp(a, "--hidden-skip") == 0) {
            /* MODERN-37: present_test_hidden_skip (1 under every clock, -1 never) */
            if (strcmp(v, "1") != 0 && strcmp(v, "-1") != 0) {
                fprintf(stderr, "harness: --hidden-skip 1|-1\n");
                return 2;
            }
            o.hidden_skip = v[0] == '1' ? 1 : -1;
        } else if (strcmp(a, "--core") == 0) {
            if (strcmp(v, "stub") == 0) {
                o.stub_core = 1;
            } else if (strcmp(v, "game") == 0) {
                o.stub_core = 0;
            } else {
                fprintf(stderr, "harness: --core game|stub\n");
                return 2;
            }
        } else if (strcmp(a, "--stub-mode") == 0) {
            o.stub_mode = strcmp(v, "hang") == 0 ? HH_STUB_HANG :
                          strcmp(v, "input") == 0 ? HH_STUB_INPUT :
                          strcmp(v, "oob") == 0 ? HH_STUB_OOB : HH_STUB_NORMAL;
        } else if (strcmp(a, "--expect") == 0) {
            expect = v;
        } else if (strcmp(a, "--expect-code") == 0) {
            expect_code = strtol(v, NULL, 0);
            have_code = 1;
        } else if (strcmp(a, "--expect-dropped") == 0) {
            expect_dropped = strtol(v, NULL, 0);
            have_dropped = 1;
        } else if (strcmp(a, "--expect-site") == 0) {
            if (parse_site(v, &expect_site) != 0) {
                fprintf(stderr, "harness: --expect-site SSSS:OOOO\n");
                return 2;
            }
            have_site = 1;
        } else {
            fprintf(stderr, "harness: unknown option %s\n", a);
            return 2;
        }
    }
    if (o.gamedata == NULL || o.rundir == NULL || o.outdir == NULL) {
        fprintf(stderr, "usage: civ_harness --gamedata DIR --run DIR --out DIR [options]\n");
        return 2;
    }
    (void)zoom_given;
    if (o.mirror == 2 && o.dos_data == NULL) {
        /* extension D6a: the shadow engine of the model runs inside the DOS profile (draft B B19) */
        fprintf(stderr, "harness: --mirror 2 needs --dos-data (the map model runs in the DOS profile)\n");
        return 2;
    }
#if !CIV_OBSERVER
    if (o.graphics == PRESENT_PROFILE_DOS || o.switch_every_ms != 0u || o.host_input != NULL ||
        o.core_input_log || zoom_given || o.mirror || o.birth_continue || o.bs_check || o.bs_mirror ||
        o.birth_sync || o.windowless || o.prov || o.amiga_data != NULL || o.atari_data != NULL ||
        o.snes_data != NULL || o.hidden_skip != 0) {
        fprintf(stderr, "harness: %s: not in this build (CIV_OBSERVER 0)\n",
                o.switch_every_ms != 0u ? "--switch-every"
                : o.host_input != NULL  ? "--host-input"
                : o.core_input_log      ? "--core-input-log"
                : zoom_given            ? "--zoom"
                : o.mirror              ? "--mirror"
                : o.birth_continue      ? "--birth-continue"
                : o.bs_check            ? "--bs-check"
                : o.bs_mirror           ? "--bs-mirror"
                : o.birth_sync          ? "--birth-sync"
                : o.windowless          ? "--windowless"
                : o.prov                ? "--prov/--dump-prov/--modern-pack"
                : o.graphics == PRESENT_PROFILE_DOS ? "--graphics dos"
                                        : "--amiga-data/--atari-data/--snes-data/--hidden-skip");
        return 2;                             /* draft A 9 */
    }
#endif
    if (oob_allow != NULL && load_oob_allowlist(oob_allow) != 0) {
        return 2;
    }
    if (hh_run(&o, &r) != 0) {
        printf("HARNESS ERROR\n");
        return 2;
    }
    printf("HARNESS %s code %d fault %d at %04X:%04X site %04X:%04X steps %llu virtual_us %llu "
           "boot_ms %u snapshots %u frames %u dropped %u final %s\n", result_name(r.result),
           r.exit_code, r.fault_kind, (unsigned)(r.fault_address >> 16),
           (unsigned)(r.fault_address & 0xFFFFu), (unsigned)(r.site >> 16),
           (unsigned)(r.site & 0xFFFFu), (unsigned long long)r.steps,
           (unsigned long long)r.virtual_us, (unsigned)r.boot_ms, (unsigned)r.snapshots,
           (unsigned)r.frames, (unsigned)r.dropped_events, r.final_sha[0] ? r.final_sha : "-");
    if (r.result == HH_FAULT && hh_fault_what[0] != '\0') {
        printf("HARNESS_FAULT_WHAT %s\n", hh_fault_what);
    }
    if (oob_allow != NULL && oob_unlisted() != 0u) {
        oob_fail = 1;
    }
    if (expect != NULL || have_code || have_site || have_dropped) {
        int ok = 1;
        if (have_dropped && (long)r.dropped_events != expect_dropped) {
            ok = 0;
        }
        if (expect != NULL && strcmp(expect, result_name(r.result)) != 0) {
            ok = 0;
        }
        if (have_code && (long)r.exit_code != expect_code) {
            ok = 0;
        }
        if (have_site && r.site != expect_site) {
            ok = 0;
        }
        if (oob_fail) {
            ok = 0;
        }
        printf("HARNESS_EXPECT %s\n", ok ? "MET" : "NOT MET");
        return ok ? 0 : 1;
    }
    return r.result == HH_ERROR ? 2 : oob_fail ? 1 : 0;
}
