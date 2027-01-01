"""ext_mirror.py - the 7.5 mirror checks of extension M (claude/port/docs/verify/ext-d1-draft-D.md 10,
16.2; decision C2: the M gate's M1 checks key, render and settled), of extension D6a (M2: the map
display model and the present check, draft D 9, 10.1, 10.2) and of extension D6c (the DOS rule set's
dos-settled check, draft D 10.1, 14).

    C:/Python314/python -B ext_mirror.py [Checked] [--only NAME,...] [-j N]
                                         [--exe HARNESS] [--root DIR] [--port DIR] [--ref DIR]

Runs every row of scenarios.py's SCENARIOS, gate3b's S2, S2b, S2c and S3 (as ext_p0.py builds them)
and the soaks S4 (soak.script from CAE3540B.SAV) and S5 (soak-new.script from a new game), each until
the human civilization is destroyed, with `--mirror 2 --dos-data build\\dosdata` (extension D6a, draft D
10.2: the map display model runs in the DOS profile, the Windows rule set's shadows of P, S and Wn;
`--graphics windows`, the default start profile, writes profiles.log; the Checked harness, the Release
variant has no harness).  Run ids mirror-<name> (build/run), outputs build/harness/<variant>/mirror/<name>;
runs that read an earlier run's file (fame-reload, s2c) read this runner's own run, in a second wave.

Pass (7.5 literal, draft D 10.2): mirror.log's end line in every run with `mismatches 0`, `unexplained 0`
(the Windows rule set's events no macro, hook or rule explained, and the DrawTiles outside the contexts)
and `present_mismatched 0` (the Wn shadow equals the virtual screen over the client's visible region at
every core present, 10.1); in every run that reaches the map (a key or a settled check ran) at least one
check of each kind and one present check; profiles.log's end line with `refused 0` (the DOS profile is
registered, `registered windows,dos` in its start line, and no switch was refused).  Extension D6c: also
`dos_mismatched 0` (P_dos, the DOS rule set's shadow of the map port, at every DrawTilesToPort and
RedrawMapRect exit equals P_dos at the entry redrawn by the DOS rules, 10.1 dos-settled), `dos_unexplained 0`
(no event reached a DOS map shadow that the DOS rule set did not explain) and, in every run that reaches the
map, at least one dos-settled check.  P0 (7.3): where
ext_p0.py's Checked V0 output of the same run exists (test.cmd runs it first), run.log's frame, snapshot
and result lines and events.log equal it; for
the soaks, the frame lines and events.log equal uninit.py's runs of the same scripts when those exist
(test.cmd runs it first; its probes and dump step leave the core trace unchanged, rule 6.6).  Prints one
line per run with the counts and the coverage (distinct key and terrain pairs, unit marks and city states
drawn; present checks, the model's squares, units, label calls and DrawTile frames), the first mismatch
lines, then MIRROR_OK or MIRROR_FAILED=n.  Only claude/port/build (or --root) is written.
--exe, --root and --port (private runs) as ext_p0.py's: the harness, the directory that receives the
runs, outputs, saves and scripts, the port whose build/gamedata, build/dosdata and build/cache are read;
--ref: the directory whose harness/<variant>/p0/V0 and harness/game/uninit-* outputs are the P0
references (default: --root).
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
sys.path.insert(0, str(HERE))
import ext_p0      # noqa: E402

# the soaks (uninit.py's S4 and S5): runid suffix, script, virtual ms, options, uninit.py's run id
SOAKS = [("s4", "soak.script", 1500000, ["--file-answer", "CAE3540B.SAV"], "uninit-s4"),
         ("s5", "soak-new.script", 3000000, [], "uninit-s5")]
REF = None                            # the P0 references' root (--ref; default ext_p0.OUT)


def all_runs():
    out = ext_p0.runs()
    for name, script, ms, extra, _ref in SOAKS:
        out.append(ext_p0.Run(name, HERE / script, ms, list(extra), True, "soak"))
    return out


def outdir(variant, run):
    return ext_p0.OUT / "harness" / variant / "mirror" / run.name


def seeded(extra):
    out = []
    for a in extra:
        a = a.replace(str(BUILD / "run" / "p4-retire"), str(ext_p0.OUT / "run" / "mirror-retire"))
        a = a.replace(str(BUILD / "run" / "gate3b-s2b"), str(ext_p0.OUT / "run" / "mirror-s2b"))
        out.append(a)
    return out


def execute(variant, run):
    r = "mirror-" + run.name
    out = outdir(variant, run)
    for d in (ext_p0.OUT / "run" / r, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    (ext_p0.OUT / "run").mkdir(parents=True, exist_ok=True)
    exe = ext_p0.EXE if ext_p0.EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    args = [str(exe), "--gamedata", str(ext_p0.IN / "gamedata"),
            "--run", str(ext_p0.OUT / "run" / r), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(run.ms), "--script", str(run.script),
            "--oob-allowlist", str(ext_p0.IN / "cache" / "oob-allowlist.txt"),
            "--mirror", "2", "--dos-data", str(ext_p0.DOSDATA), "--graphics", "windows"]
    if run.marks and run.kind != "soak":
        args += ["--marks", str(HERE / "features.marks")]
    args += seeded(run.extra)
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (run.name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return run, p.returncode


def end_line(out):
    """mirror.log's end line as {word: int}, the mismatch lines, or (None, [])"""
    path = out / "mirror.log"
    if not path.is_file():
        return None, []
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    bad = [l for l in lines if " MISMATCH " in l or l.startswith("unexplained ")]
    end = next((l.split() for l in lines if l.startswith("end mirror ")), None)
    if end is None:
        return None, bad
    w = end[2:]
    counts = {}
    i = 0
    while i < len(w) - 1:
        if w[i] == "mismatched":
            counts["mk"], counts["mr"], counts["ms"] = int(w[i + 1]), int(w[i + 2]), int(w[i + 3])
            i += 4
            continue
        counts[w[i]] = int(w[i + 1])
        i += 2
    return counts, bad


def refused(out):
    """None when profiles.log (written for --graphics windows) shows the DOS profile registered and its end
    line `refused 0`, else the reason"""
    pr = ext_p0.profiles(out)
    if pr is None:
        return "no profiles.log"
    start, end = pr
    c = ext_p0.end_counts(end)
    if len(start) < 7 or start[6] != "windows,dos" or c.get("refused", -1) != 0:
        return "profiles.log start %s, end %s" % (" ".join(start), " ".join(end))
    return None


def p0_check(variant, run, out):
    """None when the core trace equals its reference, a reason, or "n/a" without one"""
    mine = ext_p0.base_trace(out)
    if mine is None:
        return "no run.log or events.log"
    if run.kind == "soak":
        ref_name = next(s[4] for s in SOAKS if s[0] == run.name)
        ref = ext_p0.base_trace(REF / "harness" / "game" / ref_name)
        if ref is None:
            return "n/a"
        mine = {"frames": mine["frames"], "state": [], "events": mine["events"]}
        ref = {"frames": ref["frames"], "state": [], "events": ref["events"]}
    else:
        ref = ext_p0.base_trace(REF / "harness" / variant / "p0" / "V0" / run.name)
        if ref is None:
            return "n/a"
    return ext_p0.first_difference(mine, ref)


def main(argv):
    global REF
    variant = "Checked"
    only = None
    jobs = 4
    ref = None
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--only" and i + 1 < len(argv):
            only = set(argv[i + 1].split(","))
            i += 2
        elif a == "-j" and i + 1 < len(argv):
            jobs = max(1, int(argv[i + 1]))
            i += 2
        elif a in ("--exe", "--root", "--port", "--ref") and i + 1 < len(argv):
            v = pathlib.Path(argv[i + 1]).resolve()
            if a == "--exe":
                ext_p0.EXE = v
            elif a == "--root":
                ext_p0.OUT = v
            elif a == "--port":
                ext_p0.IN = v / "build"
            else:
                ref = v
            i += 2
        elif a in ("Checked",):
            variant = a
            i += 1
        else:
            print("usage: ext_mirror.py [Checked] [--only NAME,...] [-j N] [--exe HARNESS] [--root DIR] "
                  "[--port DIR] [--ref DIR]")
            return 2
    ext_p0.DOSDATA = ext_p0.IN / "dosdata"
    ext_p0.P0 = ext_p0.OUT / "p0"
    ext_p0.SAVES = ext_p0.P0 / "saves"
    ext_p0.SCRIPTS = ext_p0.P0 / "scripts"
    ext_p0.VAR_OPTS = ext_p0.var_opts()
    REF = ref if ref is not None else ext_p0.OUT
    if not (ext_p0.DOSDATA / "CIV.EXE").exists():
        print("ext_mirror.py: build\\dosdata\\CIV.EXE missing (--mirror 2 runs in the DOS profile)")
        return 2
    ext_p0.edited_saves()
    runs = [r for r in all_runs() if only is None or r.name in only]
    first = [r for r in runs if r.name not in ext_p0.SECOND_WAVE]
    second = [r for r in runs if r.name in ext_p0.SECOND_WAVE]
    # the soaks are the longest: start them first
    first.sort(key=lambda r: 0 if r.kind == "soak" else 1)
    results = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        for wave in (first, second):
            results += list(pool.map(lambda r: execute(variant, r), wave))
    failed = 0
    totals = {"checks": 0, "key": 0, "render": 0, "settled": 0, "present": 0, "unexplained": 0,
              "present_mismatched": 0, "squares": 0, "unit_draws": 0, "tiles": 0, "tiles_outside": 0,
              "dos_settled": 0, "dos_mismatched": 0, "dos_skipped": 0, "dos_unexplained": 0,
              "dos_squares": 0, "dos_unit_draws": 0, "dos_label_calls": 0, "dos_tiles": 0}   # D6c
    for run, code in results:
        out = outdir(variant, run)
        c, bad = end_line(out)
        why = []
        if c is None:
            why.append("no end line in mirror.log (exit %d)" % code)
        else:
            for k in totals:
                totals[k] += c.get(k, 0)
            if c.get("mismatches", 1) != 0:
                why.append("mismatches %d" % c.get("mismatches", -1))
            if c.get("unexplained", 1) != 0:
                why.append("unexplained %d" % c.get("unexplained", -1))
            if c.get("present_mismatched", 1) != 0:
                why.append("present_mismatched %d" % c.get("present_mismatched", -1))
            if (c.get("key", 0) > 0 or c.get("settled", 0) > 0) and \
                    (c.get("key", 0) == 0 or c.get("render", 0) == 0 or c.get("settled", 0) == 0 or
                     c.get("present", 0) == 0 or c.get("dos_settled", 0) == 0):
                why.append("a kind without a check")
            # extension D6c: the DOS rule set (dos-settled, D 10.1) and its unexplained events
            if c.get("dos_mismatched", 1) != 0:
                why.append("dos_mismatched %d" % c.get("dos_mismatched", -1))
            if c.get("dos_unexplained", 1) != 0:
                why.append("dos_unexplained %d" % c.get("dos_unexplained", -1))
        rf = refused(out)
        if rf is not None:
            why.append(rf)
        p0 = p0_check(variant, run, out)
        if p0 not in (None, "n/a"):
            why.append("P0: " + p0)
        cov = "" if c is None else (
            "checks %d key %d render %d settled %d keys %d units %d cities %d present %d unexplained %d "
            "squares %d unit_draws %d label_calls %d tiles %d tiles_outside %d dos_settled %d dos_mismatched %d "
            "dos_skipped %d dos_unexplained %d dos_squares %d dos_unit_draws %d dos_tiles %d" % (
                c.get("checks", 0), c.get("key", 0), c.get("render", 0), c.get("settled", 0),
                c.get("keys", 0), c.get("units", 0), c.get("cities", 0), c.get("present", 0),
                c.get("unexplained", 0), c.get("squares", 0), c.get("unit_draws", 0),
                c.get("label_calls", 0), c.get("tiles", 0), c.get("tiles_outside", 0),
                c.get("dos_settled", 0), c.get("dos_mismatched", 0), c.get("dos_skipped", 0),
                c.get("dos_unexplained", 0), c.get("dos_squares", 0), c.get("dos_unit_draws", 0),
                c.get("dos_tiles", 0)))
        print("MIRROR %s %s exit %d %s p0 %s%s" % ("FAIL" if why else "ok", run.name, code, cov,
                                                 "equal" if p0 is None else p0[:60] if p0 == "n/a" else "DIFF",
                                                 (" : " + "; ".join(why)) if why else ""))
        for line in bad[:5]:
            print("    " + line)
        failed += 1 if why else 0
    print("MIRROR_TOTAL runs %d checks %d key %d render %d settled %d present %d present_mismatched %d "
          "unexplained %d squares %d unit_draws %d tiles %d tiles_outside %d dos_settled %d dos_mismatched %d "
          "dos_skipped %d dos_unexplained %d dos_squares %d dos_unit_draws %d dos_label_calls %d dos_tiles %d" % (
              len(results), totals["checks"], totals["key"], totals["render"], totals["settled"],
              totals["present"], totals["present_mismatched"], totals["unexplained"], totals["squares"],
              totals["unit_draws"], totals["tiles"], totals["tiles_outside"], totals["dos_settled"],
              totals["dos_mismatched"], totals["dos_skipped"], totals["dos_unexplained"], totals["dos_squares"],
              totals["dos_unit_draws"], totals["dos_label_calls"], totals["dos_tiles"]))
    if failed:
        print("MIRROR_FAILED=%d" % failed)
        return 1
    print("MIRROR_OK runs %d" % len(results))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
