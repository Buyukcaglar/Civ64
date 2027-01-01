"""ext_continue.py - the Birth auto-continue in harness runs (extension D4b4; the user's direction of
2026-10-15 about 10:00 UTC, STATUS.md "User directions"; docs/ext-D4b4-record.md).

    C:/Python314/python -B ext_continue.py [Checked|CheckedNoObs] [--exe HARNESS] [--root DIR] [--port DIR]

When DOS Birth reaches its hand-over R:01A8:087C first and the DOS profile is visible, the presentation
gives the core its Birth skip (an Escape press and release, posted at the next input-taking sync) so that
the game setup follows without the black wait.  This is the user's exception to I1/T3: P0 is checked
against the recorded core input.  Every run is p4-birth's start (scenarios.py sc_birth: Enter at 22 s takes
Start a New Game; without a key the core's Birth movie plays to about 198 s), 185,000 virtual ms, with the
checkpoint `mz` at 1220:0256 (MenuZ after its FlushInputEvents at 1220:0248: the title menu's, then `mz-2`
the first setup page's):
  ref      no presentation option (the reference: the core still in Birth at the run's end)
  off      --dos-data, --graphics dos, --core-input-log 1, no --birth-continue (the harness's default)
  dos      --dos-data, --graphics dos, --birth-continue 1, --core-input-log 1
  win      the same with --graphics windows
  to_win   `dos` with `at 100000 profile windows` (before DOS Birth's hand-over)
  to_dos   `win` with `at 180000 profile dos` (after the hand-over, the core still in Birth)
  replay   the Windows profile alone (no DOS option), --host-input with `dos`'s skip as host lines at its
           sync N (`sync N hkey down 1B 01 ch 1B`, `sync N hkey up 1B 01`), --core-input-log 1
  user     the same with a player's natural release 50 ms later (`at <ms> hkey up 1B 01`)
Extension BS4 (docs/verify/BRIEF-bs.md D7, 5.2 test 8): with the Birth synchronisation active the skip is
produced at the DOS hand-over whichever profile is visible (both views end there):
  bs_win         `win` with --birth-sync 1 (the Windows profile visible, BS on, continue on)
  bs_win_replay  the Windows profile alone (no DOS option), --host-input with bs_win's skip at its sync
  nodos          --birth-sync 1 with `ON` and no --dos-data (the native Windows Birth)
  (`win` is test 8's `bs_off_win`: BS off, the Windows profile visible)
Checks:
  1. dos: one `autocontinue` line in coreinput.log, at or after the timeline.log `setup` step (R:01A8:087C,
     sequence 2) and within two tick periods of it, followed by exactly its two posts (WM_KEYDOWN 1Bh with
     the character 1Bh, WM_KEYUP 1Bh) at its time and nothing else; then the core's skip (SetGameCursor ra
     11E0:094E), its Birth end (DestroySequencePlayer ra 11E0:01E8) and its setup (RunNewGameSetup ra
     11E0:020A) within one second; the DOS profile shows the DOS setup page within one second (no black
     wait; extension D5c: timeline.log's `setup_page` step at the hand-over, and every DOS show from the
     hand-over on is the 320x200 N frame; before D5c the 640x480 A frame); presentation-diag.log
     `autocontinue 1`; `ref` has no setup before its end.
  2. replay equals dos (P0 against the recorded input): run.log's frame, snapshot and result lines,
     events.log, the coreinput.log posts and the exit status.
  3. user: the first setup page's MenuZ state (`mz-2`) and the final state equal dos's under the DESIGN.md 9
     mask (civ_harness --compare --mask), the frame lines and events.log are equal: no part of the produced
     skip reaches the setup.
  4. win and to_win (switched to Windows before the hand-over): nothing produced, the core outputs equal
     ref's; off (the harness default) as well.
  5. to_dos: one skip, at the first sync after the switch's tick (within two tick periods of the switch
     in profiles.log, after the hand-over), then the core's skip, Birth end and setup within one second.
  6. bs_win (BS4): the Birth synchronised (presentation-diag.log `bs enabled 1 starts 1 ... shows 1 ...
     fails 0`); one Birth skip, at the first sync after DOS Birth's hand-over, its two posts only, the same
     sync as dos's; the core's skip, Birth end and setup within one second; the view's end (`bs end` at the
     core's Birth end, `bs native` at the tick after it) within one second of the skip (no black wait); the
     core outputs and posts equal dos's; presentation-diag.log autocontinue 1.
  7. bs_win_replay equals bs_win (P0 against the recorded input), as in 2.
  8. nodos: nothing produced, no Birth synchronised (`bs enabled 1 starts 0 ... shows 0`), the core outputs
     equal ref's (the native Windows Birth).
CheckedNoObs: `--birth-continue 1` and `--birth-sync 1` exit 2 naming the option (CIV_OBSERVER 0).
--exe, --root and --port (private runs): the harness, the directory that receives the runs, outputs and
scripts (default build), the port whose build/gamedata, build/dosdata and build/cache are read.
Outputs build/harness/<variant>/continue/<run>; prints one line per check and EXT_CONTINUE_OK or
EXT_CONTINUE_FAILED=n.  Only claude/port/build is written.
"""
import concurrent.futures
import pathlib
import shutil
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
IN = BUILD                                 # build/gamedata, build/dosdata, build/cache are read here (--port)
OUT = BUILD                                # runs, outputs and scripts go here (--root)
EXE = None                                 # the harness (--exe; default build/x64/<variant>/civ_harness.exe)
DOSDATA = IN / "dosdata"
SCRIPTS = OUT / "continue" / "scripts"
MS = 185000
TICK_US = 16667                            # PRESENT_TICK_PERIOD_US (profile.h)
SKIP_KEYDOWN = "msg 0100 wparam 001B lparam 00010001 x 0 y 0 ch 1B"
SKIP_KEYUP = "msg 0101 wparam 001B lparam C0010001 x 0 y 0 ch 00"
BIRTH = "# ext_continue (p4-birth's start): Start a New Game (preselected: Enter), no key\nhwnd 2004\nat 22000 char 0D\n"
SCRIPT_TEXT = {"birth": BIRTH,
               "to_win": BIRTH + "at 100000 profile windows\n",
               "to_dos": BIRTH + "at 180000 profile dos\n"}
ON = ["--birth-continue", "1", "--core-input-log", "1", "--presented", "1"]
BS = ["--birth-sync", "1"]                 # extension BS4


def runs():
    """name: (script, options); the host-input runs (replay, user, bs_win_replay) are written from dos's and
    bs_win's coreinput.log"""
    dos = ["--dos-data", str(DOSDATA)]
    return {"ref": ("birth", []),
            "off": ("birth", dos + ["--graphics", "dos", "--core-input-log", "1"]),
            "dos": ("birth", dos + ["--graphics", "dos"] + ON),
            "win": ("birth", dos + ["--graphics", "windows"] + ON),
            "to_win": ("to_win", dos + ["--graphics", "dos"] + ON),
            "to_dos": ("to_dos", dos + ["--graphics", "windows"] + ON),
            "bs_win": ("birth", dos + ["--graphics", "windows"] + ON + BS),
            "nodos": ("birth", ON + BS)}


RUNS = runs()
SECOND = ("replay", "user", "bs_win_replay")

failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


def harness(variant):
    return EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")


def outdir(variant, name):
    return OUT / "harness" / variant / "continue" / name


def execute(variant, name, script, opts):
    r = OUT / "run" / ("ac-" + name)
    out = outdir(variant, name)
    for d in (r, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    r.parent.mkdir(parents=True, exist_ok=True)
    args = [str(harness(variant)), "--gamedata", str(IN / "gamedata"), "--run", str(r), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(MS), "--script", str(SCRIPTS / (script + ".script")),
            "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
            "--checkpoint", "mz=1220:0256"] + opts
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return name, p.returncode


def lines(path, prefix=None):
    if not path.is_file():
        return None
    ls = path.read_text(encoding="utf-8", errors="replace").splitlines()
    return [l for l in ls if prefix is None or l.startswith(prefix)]


def core_outputs(out):
    run = lines(out / "run.log")
    ev = lines(out / "events.log")
    if run is None or ev is None:
        return None
    return [l for l in run if l.startswith(("frame ", "snapshot ", "result "))], ev


def frames_events(out):
    co = core_outputs(out)
    return None if co is None else ([l for l in co[0] if l.startswith("frame ")], co[1])


def coreinput(out):
    """coreinput.log -> ([(us, sync)] autocontinue lines, [(us, rest)] posts), or None"""
    ls = lines(out / "coreinput.log")
    if ls is None:
        return None
    ac = []
    posts = []
    for l in ls:
        p = l.split()
        if len(p) == 5 and p[0] == "autocontinue" and p[1] == "virtual_us" and p[3] == "sync":
            ac.append((int(p[2]), int(p[4])))
        elif len(p) >= 3 and p[0] == "post" and p[1] == "virtual_us":
            posts.append((int(p[2]), " ".join(p[3:])))
    return ac, posts


def probes(out):
    """timeline.log `probe <name> enter|exit ra SSSS:OOOO us U` -> [(name, phase, ra, us)]"""
    res = []
    for l in lines(out / "timeline.log", "probe ") or []:
        p = l.split()
        if len(p) == 7:
            res.append((p[1], p[2], p[4], int(p[6])))
    return res


def first_probe(out, name, ra, after):
    return next((us for n, ph, r, us in probes(out) if n == name and ph == "enter" and r == ra and us >= after),
                None)


def step_us(out, seq, op):
    for l in lines(out / "timeline.log", "step ") or []:
        p = l.split()
        if len(p) >= 11 and p[1] == str(seq) and p[2] == op:
            return int(p[6])
    return None


def diag_count(out, name):
    for l in lines(out / "presentation-diag.log", "pdos ") or []:
        p = l.split()
        for i in range(1, len(p) - 1, 2):
            if p[i] == name:
                return int(p[i + 1])
    return None


def dos_shows(out, after):
    """presented.log: the DOS profile's shows at or after `after`, [(us, w, h)] (extension D5c)"""
    shows = []
    for l in lines(out / "presented.log", "presented ") or []:
        p = l.split()
        if "virtual_us" in p and "profile" in p and "w" in p and "h" in p:
            us = int(p[p.index("virtual_us") + 1])
            if us >= after and p[p.index("profile") + 1] == "dos":
                shows.append((us, int(p[p.index("w") + 1]), int(p[p.index("h") + 1])))
    return shows


def switch_us(out, to):
    for l in lines(out / "profiles.log", "switch ") or []:
        p = l.split()
        if len(p) >= 7 and p[3] == "from" and p[6] == to:
            return int(p[2])
    return None


def compare_masked(variant, a, b):
    p = subprocess.run([str(harness(variant)), "--compare", str(a), str(b), "--mask"], capture_output=True,
                       text=True, errors="replace")
    return "COMPARE EQUAL" in p.stdout, (p.stdout + p.stderr).strip().splitlines()[:3]


def diff_at(a, b):
    return next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), None if len(a) == len(b) else min(len(a), len(b)))


def check_skip_follows(out, name, t):
    """the core's skip, Birth end and setup after t, within one second: their times or None"""
    sk = first_probe(out, "SetGameCursor", "11E0:094E", t)
    be = first_probe(out, "DestroySequencePlayer", "11E0:01E8", t)
    su = first_probe(out, "RunNewGameSetup", "11E0:020A", t)
    ok = None not in (sk, be, su) and t <= sk <= be <= su < t + 1000000
    check(ok, "%s: then the core's Birth skip (SetGameCursor ra 11E0:094E) at %s us, its Birth end "
              "(DestroySequencePlayer ra 11E0:01E8) at %s us and its setup (RunNewGameSetup ra 11E0:020A) at %s us, "
              "within one second" % (name, sk, be, su))
    return su


def check_dos(variant):
    out = outdir(variant, "dos")
    ci = coreinput(out)
    setup = step_us(out, 2, "setup")
    end = step_us(out, 2, "story_end")
    if not check(ci is not None and setup is not None and end is not None,
                 "dos: coreinput.log and timeline.log (story_end, setup) written"):
        return None
    ac, posts = ci
    ok = len(ac) == 1 and setup <= ac[0][0] < setup + 2 * TICK_US
    check(ok, "dos: one Birth skip produced (%d), at %s us: the first sync after DOS Birth's hand-over "
              "R:01A8:087C at %d us (the story's end at %d us; T4's hold replaced)" % (
                  len(ac), ac[0][0] if ac else None, setup, end))
    if not ok:
        return None
    t = ac[0][0]
    check(posts == [(t, SKIP_KEYDOWN), (t, SKIP_KEYUP)],
          "dos: its posts are exactly an Escape press (WM_KEYDOWN 1Bh, character 1Bh) and release at that time, "
          "nothing else (%d posts)" % len(posts))
    su = check_skip_follows(out, "dos", t)
    # extension D5c: the DOS setup page (SETUP_PAGE, page 0 row 0) from the hand-over, and the core's setup is
    # still the 320x200 N frame (the setup page; before D5c the DOS view showed the 640x480 A frame there)
    sp = step_us(out, 2, "setup_page")
    shows = dos_shows(out, setup)
    other = [s for s in shows if s[1:] != (320, 200)]
    a = shows[0][0] if shows else None
    check(sp == setup and a is not None and a < setup + 1000000 and not other and su is not None,
          "dos: the DOS view follows the core into its setup: the DOS setup page (timeline.log setup_page at %s us, "
          "D5c) shown at %s us (no black wait); %d DOS shows from the hand-over, %d of them not the 320x200 N frame" % (
              sp, a, len(shows), len(other)))
    check(diag_count(out, "autocontinue") == 1, "dos: presentation-diag.log autocontinue %s" %
          diag_count(out, "autocontinue"))
    ref = outdir(variant, "ref")
    check(first_probe(ref, "RunNewGameSetup", "11E0:020A", 0) is None and
          not any(l.startswith("snapshot mz-2 ") for l in lines(ref / "run.log") or []),
          "ref: without the skip the core is still in its Birth movie at the run's end (%d ms)" % MS)
    return ac[0]


def check_replay(variant):
    a = outdir(variant, "dos")
    b = outdir(variant, "replay")
    ca, cb = core_outputs(a), core_outputs(b)
    ia, ib = coreinput(a), coreinput(b)
    ok = ca is not None and cb is not None and ia is not None and ib is not None
    if not check(ok, "replay: run.log, events.log and coreinput.log written"):
        return
    check(ca == cb and ia[1] == ib[1] and not ib[0],
          "replay: P0 against the recorded input: the Windows profile alone given dos's skip at the same sync has "
          "the same frame, snapshot and result lines (%d), events (%d) and posts (%d)%s" % (
              len(ca[0]), len(ca[1]), len(ia[1]),
              "" if ca == cb else "; first difference: run.log %s, events.log %s" % (
                  diff_at(ca[0], cb[0]), diff_at(ca[1], cb[1]))))


def check_user(variant):
    a = outdir(variant, "dos")
    b = outdir(variant, "user")
    ib = coreinput(b)
    if not check(ib is not None and len(ib[1]) == 2, "user: the player's press and release posted"):
        return
    ok1, t1 = compare_masked(variant, a / "mz-2.snap", b / "mz-2.snap")
    ok2, t2 = compare_masked(variant, a / "watchdog.snap", b / "watchdog.snap")
    fa, fb = frames_events(a), frames_events(b)
    check(ok1 and ok2 and fa is not None and fa == fb,
          "user: a player's natural Escape (released 50 ms later, at %d us): the first setup page's MenuZ state "
          "after its flush and the final state equal dos's under the DESIGN.md 9 mask, the frames and events are "
          "equal: no part of the produced skip reaches the setup (%s; %s)" % (
              ib[1][1][0], " ".join(t1), " ".join(t2)))


def check_nothing(variant, name):
    out = outdir(variant, name)
    ci = coreinput(out)
    ref = core_outputs(outdir(variant, "ref"))
    co = core_outputs(out)
    check(ci is not None and ci == ([], []) and co is not None and co == ref,
          "%s: nothing produced (coreinput.log %s) and the core outputs equal ref's (%s lines)" % (
              name, "empty" if ci == ([], []) else ci, len(co[0]) if co else None))


def check_to_win(variant):
    out = outdir(variant, "to_win")
    sw = switch_us(out, "windows")
    setup = step_us(out, 2, "setup")
    check(sw is not None and setup is not None and sw < setup,
          "to_win: switched to Windows at %s us, before DOS Birth's hand-over at %s us" % (sw, setup))
    check_nothing(variant, "to_win")


def check_to_dos(variant):
    out = outdir(variant, "to_dos")
    sw = switch_us(out, "dos")
    setup = step_us(out, 2, "setup")
    ci = coreinput(out)
    ok = sw is not None and setup is not None and ci is not None and setup < sw
    if not check(ok, "to_dos: the hidden DOS Birth's hand-over at %s us, the switch to DOS at %s us" % (setup, sw)):
        return
    ac, posts = ci
    ok = len(ac) == 1 and sw <= ac[0][0] < sw + 2 * TICK_US and posts == [(ac[0][0], SKIP_KEYDOWN),
                                                                          (ac[0][0], SKIP_KEYUP)]
    check(ok, "to_dos: one Birth skip at %s us, at the first sync after the switch's tick, its two posts only" % (
        ac[0][0] if ac else None))
    if ok:
        check_skip_follows(out, "to_dos", ac[0][0])


# ---- extension BS4 (BRIEF-bs.md D7, 5.2 test 8) ----------------------------------------------------------
def bs_diag(out):
    """presentation-diag.log's `bs enabled ...` line -> {field: value} or None"""
    for l in lines(out / "presentation-diag.log", "bs enabled ") or []:
        p = l.split()
        return {p[i]: p[i + 1] for i in range(1, len(p) - 1, 2)}
    return None


def bs_us(out, kind):
    """timeline.log's first `bs <kind> virtual_us U ...` line: U or None"""
    for l in lines(out / "timeline.log", "bs %s virtual_us " % kind) or []:
        return int(l.split()[3].rstrip(":"))
    return None


def check_bs_win(variant, dos_skip):
    out = outdir(variant, "bs_win")
    ci = coreinput(out)
    setup = step_us(out, 2, "setup")
    d = bs_diag(out)
    if not check(ci is not None and setup is not None and d is not None,
                 "bs_win: coreinput.log, timeline.log (setup) and presentation-diag.log written"):
        return None
    check(d.get("enabled") == "1" and d.get("starts") == "1" and d.get("offs") == "0" and d.get("shows") == "1" and
          d.get("fails") == "0", "bs_win: the Birth synchronised and shown, never off or failed (%s)" % (
              " ".join("%s %s" % kv for kv in d.items())))
    ac, posts = ci
    ok = (len(ac) == 1 and setup <= ac[0][0] < setup + 2 * TICK_US and
          posts == [(ac[0][0], SKIP_KEYDOWN), (ac[0][0], SKIP_KEYUP)])
    check(ok, "bs_win: D7: with the Windows profile visible and BS active, one Birth skip (%d) at %s us, the first "
              "sync after DOS Birth's hand-over at %d us, its two posts only; at dos's sync (%s, dos %s)" % (
                  len(ac), ac[0][0] if ac else None, setup, ac[0][1] if ac else None,
                  dos_skip[1] if dos_skip else None))
    if not ok:
        return None
    t = ac[0][0]
    check_skip_follows(out, "bs_win", t)
    be = first_probe(out, "DestroySequencePlayer", "11E0:01E8", t)
    end = bs_us(out, "end")
    nat = bs_us(out, "native")
    check(be is not None and end == be and nat is not None and be <= nat < be + 2 * TICK_US and nat < t + 1000000,
          "bs_win: the Windows view's end at the core's Birth end (`bs end` %s us, DestroySequencePlayer %s us), "
          "the virtual screen again at %s us, within one second of the skip (no black wait)" % (end, be, nat))
    check(diag_count(out, "autocontinue") == 1, "bs_win: presentation-diag.log autocontinue %s" %
          diag_count(out, "autocontinue"))
    ca, cb = core_outputs(outdir(variant, "dos")), core_outputs(out)
    cd = coreinput(outdir(variant, "dos"))
    check(dos_skip is not None and ac[0][1] == dos_skip[1] and ca is not None and ca == cb and cd is not None and
          cd[1] == posts, "bs_win: the same skip at the same sync as dos's: the core outputs (%s lines) and the "
                          "posts equal dos's" % (len(cb[0]) if cb else None))
    return ac[0]


def check_bs_replay(variant):
    a = outdir(variant, "bs_win")
    b = outdir(variant, "bs_win_replay")
    ca, cb = core_outputs(a), core_outputs(b)
    ia, ib = coreinput(a), coreinput(b)
    ok = ca is not None and cb is not None and ia is not None and ib is not None
    if not check(ok, "bs_win_replay: run.log, events.log and coreinput.log written"):
        return
    check(ca == cb and ia[1] == ib[1] and not ib[0],
          "bs_win_replay: P0 against the recorded input: the Windows profile alone given bs_win's skip at the same "
          "sync has the same frame, snapshot and result lines (%d), events (%d) and posts (%d)%s" % (
              len(ca[0]), len(ca[1]), len(ia[1]),
              "" if ca == cb else "; first difference: run.log %s, events.log %s" % (
                  diff_at(ca[0], cb[0]), diff_at(ca[1], cb[1]))))


def check_nodos(variant):
    out = outdir(variant, "nodos")
    d = bs_diag(out)
    check(d is not None and d.get("enabled") == "1" and d.get("starts") == "0" and d.get("shows") == "0",
          "nodos: no DOS data: no Birth synchronised (%s)" % (
              None if d is None else " ".join("%s %s" % kv for kv in d.items())))
    check_nothing(variant, "nodos")


def write_scripts():
    SCRIPTS.mkdir(parents=True, exist_ok=True)
    for name, text in SCRIPT_TEXT.items():
        (SCRIPTS / (name + ".script")).write_text(text, encoding="ascii")


def noobs(variant):
    out = outdir(variant, "refuse")
    out.parent.mkdir(parents=True, exist_ok=True)
    r = OUT / "run" / "ac-refuse"
    for opt in ("--birth-continue", "--birth-sync"):          # --birth-sync: extension BS4
        if r.exists():
            shutil.rmtree(r)
        p = subprocess.run([str(harness(variant)), "--gamedata", str(IN / "gamedata"), "--run", str(r), "--out",
                            str(out), "--core", "game", opt, "1"], capture_output=True, text=True,
                           errors="replace")
        check(p.returncode == 2 and opt in p.stderr and "CIV_OBSERVER 0" in p.stderr,
              "CheckedNoObs: %s 1 exits 2 naming the option (exit %d: %s)" % (
                  opt, p.returncode, p.stderr.strip()[:120]))


def main():
    global IN, OUT, EXE, DOSDATA, SCRIPTS, RUNS
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "CheckedNoObs", "Release", "Asan") else "Checked"
    while argv:
        a = argv.pop(0)
        if a in ("--exe", "--root", "--port") and argv:
            v = pathlib.Path(argv.pop(0)).resolve()
            if a == "--exe":
                EXE = v
            elif a == "--root":
                OUT = v
            else:
                IN = v / "build"
        else:
            print(__doc__)
            return 2
    DOSDATA = IN / "dosdata"
    SCRIPTS = OUT / "continue" / "scripts"
    RUNS = runs()
    if variant == "CheckedNoObs":
        noobs(variant)
    else:
        write_scripts()
        with concurrent.futures.ThreadPoolExecutor(max_workers=len(RUNS)) as ex:
            status = dict(ex.map(lambda n: execute(variant, n, RUNS[n][0], RUNS[n][1]), list(RUNS)))
        check(all(rc == 0 for rc in status.values()),
              "the runs %s reached their end (exit %s)" % (", ".join(RUNS), ", ".join(
                  "%s %s" % (n, status[n]) for n in RUNS)))
        skip = check_dos(variant)
        bs_skip = check_bs_win(variant, skip)
        if bs_skip is not None:
            hb = SCRIPTS / "bs_win_replay.hostinput"
            hb.write_text("# ext_continue bs_win_replay: bs_win's Birth skip as host lines at its sync\n"
                          "sync %d hkey down 1B 01 ch 1B\nsync %d hkey up 1B 01\n" % (bs_skip[1], bs_skip[1]),
                          encoding="ascii")
        if skip is not None:
            us, sync = skip
            hi = SCRIPTS / "replay.hostinput"
            hi.write_text("# ext_continue replay: dos's Birth skip as host lines at its sync\n"
                          "sync %d hkey down 1B 01 ch 1B\nsync %d hkey up 1B 01\n" % (sync, sync), encoding="ascii")
            hu = SCRIPTS / "user.hostinput"
            hu.write_text("# ext_continue user: a player's Escape at the same sync, released 50 ms later\n"
                          "sync %d hkey down 1B 01 ch 1B\nat %d hkey up 1B 01\n" % (sync, us // 1000 + 50),
                          encoding="ascii")
            second = {"replay": ["--host-input", str(hi), "--core-input-log", "1"],
                      "user": ["--host-input", str(hu), "--core-input-log", "1"]}
            if bs_skip is not None:
                second["bs_win_replay"] = ["--host-input", str(hb), "--core-input-log", "1"]
            names = [n for n in SECOND if n in second]
            with concurrent.futures.ThreadPoolExecutor(max_workers=len(names)) as ex:
                st2 = dict(ex.map(lambda n: execute(variant, n, "birth", second[n]), names))
            check(all(rc == 0 for rc in st2.values()),
                  "the runs %s reached their end (exit %s)" % (", ".join(names), ", ".join(
                      "%s %s" % (n, st2[n]) for n in names)))
            check_replay(variant)
            check_user(variant)
            if bs_skip is not None:
                check_bs_replay(variant)
        check_nothing(variant, "win")
        check_nothing(variant, "off")
        check_to_win(variant)
        check_to_dos(variant)
        check_nodos(variant)
    print("EXT_CONTINUE_OK" if failed == 0 else "EXT_CONTINUE_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
