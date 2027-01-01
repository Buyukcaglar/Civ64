"""ext_frames.py - the extension's 7.4 frame determinism (claude/port/docs/verify/ext-d1-draft-A.md 13.2;
extension D3): every registered profile's frame at each sample does not depend on which profile was
shown, nor on switching.

    C:/Python314/python -B ext_frames.py [Checked] [-j N]

Runs on S1 (`start`), S3 (gate3b's `s3`) and `birth`, built as ext_p0.py builds them, all with
--dos-data build\\dosdata --profile-samples 100 --presented 1:
  A   --graphics dos
  A2  A again (A')
  B   --switch-every 997
  C   --graphics windows
Checks (13.2): 1. the `sample` lines of profiles.log of A, A', B and C are identical; 2. presented.log
of A equals A''s; 3. the switch assertions of 13.1 hold for A (registered windows,dos, start dos,
refused 0) and B (refused 0, replaced 0, switches >= 1, switches + pending == requests); 4. the core
input is the same by construction (the same scripts, posted directly).  In D3 the DOS frame is the Windows
frame, so the checks hold trivially and exercise the mechanism.  And the D3 gate's dump check (13.4):
`start` with --dos-data build\\dosdata --graphics dos --dump-presented DIR writes tick-NNNNN.bmp,
24-bit or, from D4a, 8-bit for the DOS N frame (bit counts a subset of 8 and 24 with 24 present: the A frame
is always there), and no presented-NNNNN.bmp.
Run ids fr-<run>-<name>, outputs build/harness/<variant>/frames74/<run>/<name>.  Prints one line per
check and EXT_FRAMES_OK or EXT_FRAMES_FAILED=n.  Only claude/port/build is written.
"""
import concurrent.futures
import os
import pathlib
import shutil
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ext_p0      # noqa: E402

BUILD = ext_p0.BUILD
NAMES = ("start", "s3", "birth")
COMMON = ["--dos-data", str(ext_p0.DOSDATA), "--profile-samples", "100", "--presented", "1"]
RUNS = {"A": ["--graphics", "dos"], "A2": ["--graphics", "dos"], "B": ["--switch-every", "997"],
        "C": ["--graphics", "windows"]}

failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


def outdir(variant, which, name):
    return BUILD / "harness" / variant / "frames74" / which / name


def execute(variant, which, run, extra):
    r = "fr-%s-%s" % (which, run.name)
    out = outdir(variant, which, run.name)
    for d in (BUILD / "run" / r, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    args = [str(hostbin.program(BUILD, variant, "civ_harness")), "--gamedata", str(BUILD / "gamedata"),
            "--run", str(BUILD / "run" / r), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(run.ms), "--script", str(run.script),
            "--oob-allowlist", str(BUILD / "cache" / "oob-allowlist.txt")]
    if run.marks:
        args += ["--marks", str(HERE / "features.marks")]
    args += run.extra + COMMON + extra
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (run.name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return which, run.name, p.returncode


def lines(path, prefix=None):
    if not path.is_file():
        return None
    ls = path.read_text(encoding="utf-8", errors="replace").splitlines()
    return [l for l in ls if prefix is None or l.startswith(prefix)]


def bmp_bits(path):
    b = path.read_bytes()[:30]
    return b[28] | (b[29] << 8) if len(b) >= 30 and b[:2] == b"BM" else 0


def main():
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "Release", "Asan") else "Checked"
    j = max(1, (os.cpu_count() or 2) // 2)
    if len(argv) == 2 and argv[0] == "-j":
        j = max(1, int(argv[1]))
    elif argv:
        print(__doc__)
        return 2
    if not (ext_p0.DOSDATA / "CIV.EXE").exists():
        print("ext_frames.py: build\\dosdata\\CIV.EXE missing")
        return 2
    runs = {r.name: r for r in ext_p0.runs() if r.name in NAMES}
    dump = BUILD / "harness" / variant / "frames74" / "dump-presented"
    if dump.exists():
        shutil.rmtree(dump)
    jobs = [(w, runs[n], RUNS[w]) for n in NAMES for w in RUNS]
    jobs.append(("D", runs["start"], ["--graphics", "dos", "--dump-presented", str(dump)]))
    status = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=j) as ex:
        for which, name, rc in ex.map(lambda x: execute(variant, *x), jobs):
            status[(which, name)] = rc
    for n in NAMES:
        ok = all(status.get((w, n)) == 0 for w in RUNS)
        check(ok, "%s: runs A, A', B, C end without a fault or an unlisted record (exit %s)" % (
            n, ", ".join(str(status.get((w, n))) for w in RUNS)))
        samples = {w: lines(outdir(variant, w, n) / "profiles.log", "sample ") for w in RUNS}
        ref = samples["A"]
        same = ref is not None and len(ref) > 0 and all(samples[w] == ref for w in RUNS)
        diff = ""
        if not same and ref is not None:
            for w in RUNS:
                s = samples[w] or []
                for i in range(max(len(ref), len(s))):
                    a = ref[i] if i < len(ref) else "(none)"
                    b = s[i] if i < len(s) else "(none)"
                    if a != b:
                        diff = " (first difference, %s line %d: %s)" % (w, i + 1, b[:120])
                        break
                if diff:
                    break
        check(same, "%s: 1. the %d sample lines of A, A', B and C are identical, every registered "
              "profile's frame%s" % (n, len(ref or []), diff))
        pa = lines(outdir(variant, "A", n) / "presented.log")
        pa2 = lines(outdir(variant, "A2", n) / "presented.log")
        check(pa is not None and pa == pa2 and len(pa) > 1,
              "%s: 2. presented.log of A equals A' (%d lines)" % (n, len(pa or [])))
        why_a = ext_p0.switch_assertions("V1", outdir(variant, "A", n))
        why_b = ext_p0.switch_assertions("V2", outdir(variant, "B", n))
        check(why_a is None and why_b is None, "%s: 3. switch assertions A (start dos, registered "
              "windows,dos, refused 0) and B (refused 0, replaced 0, switches >= 1, switches + "
              "pending == requests)%s%s" % (n, "" if why_a is None else "; A: " + why_a,
                                  "" if why_b is None else "; B: " + why_b))
        pres = lines(outdir(variant, "A", n) / "presented.log", "presented ") or []
        ticks = len([l for l in pres if " tick " in l])
        cores = len([l for l in pres if " core_frame " in l])
        check(ticks > 0 and cores == 0, "%s: A shows the DOS profile through the tick only (%d tick "
              "shows, %d core shows)" % (n, ticks, cores))
    tick = sorted(dump.glob("tick-*.bmp")) if dump.exists() else []
    pres = sorted(dump.glob("presented-*.bmp")) if dump.exists() else []
    bits = sorted(set(bmp_bits(p) for p in tick))
    # D4a: the DOS profile's N frame (320x200) is 8-bit (present_shown_indexed), its A frame 24-bit; a run
    # that reaches a ready N scene dumps both forms, one that does not (D4a: no renderer is ready yet) only
    # 24-bit.  Any other bit count is a failure and the 24-bit A frames of the start-up are always there.
    check(status.get(("D", "start")) == 0 and len(tick) > 0 and 24 in bits and set(bits) <= {8, 24} and not pres,
          "dump check: start --graphics dos --dump-presented: %d tick-NNNNN.bmp, bit counts %s (24 present, "
          "8 allowed for the N frame), %d presented-NNNNN.bmp" % (len(tick), bits, len(pres)))
    print("EXT_FRAMES_OK" if failed == 0 else "EXT_FRAMES_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
