"""gate3b.py - the phase-3b scenario gate (prompt section 9; docs/phase-3b-acceptance.md).

    C:/Python314/python -B gate3b.py [VARIANT] [--record]   (default Checked; run after build.cmd)

Runs the four scripted headless scenarios through run-scenario.cmd with fresh run ids gate3b-s2,
gate3b-s2b, gate3b-s2c and gate3b-s3 (this script's own earlier run, output and frame folders of
those names are removed first) and checks:
 S2  load-save.script: CAE3540B.SAV loads, Ctrl+S saves SAVE1.SAV, turn 23 is played, turn 24
     begins, Ctrl+S saves SAVE2.SAV, turn 25 begins; savecheck.py passes for both saves (the file
     equals the RLLEncode model of the serialized image and decodes back to it: model,
     self-consistency).
 S2b save-stale.script: the 14,281-byte image saved over the 14,283-byte CAE3540B.SAV keeps the
     old file's last 2 bytes (no O_TRUNC, 10F8:0393), and its first 14,281 bytes equal S2's
     SAVE1.SAV.
 S2c load-stale.script: that file loads and is re-saved as RESAVE.SAV, equal to S2's SAVE1.SAV.
 S3  new-game.script: Start a New Game, world generation, Birth skip, setup, leader name, turn 1
     (Rome founded), then turns 2 to 5 each begin after one Space for the last unit (11F0:0EEA):
     g_gameTurn 0..4 and g_gameYear -4000, -3980, -3960, -3940, -3920 at 1088:000F.
Every run must end at its virtual-time watchdog without a fault and, in the checked build, without
an out-of-range record outside the allowlist (run-scenario.cmd exit status 0).
State at the checkpoints (prompt 4 item 4, DESIGN.md 7; phase 8 audit C1, C2):
 REF every checkpoint snapshot of the four runs (all images, the emulated stack and the global
     blocks, unmasked) has the SHA-256 recorded in gate3b-golden.txt, and no other snapshot
     exists (the reference is the port's own earlier run: model, self-consistency, not the
     original; --record writes the file from this run instead of checking it).
 REP S2 and S3 run a second time (run ids gate3b-s2-r, gate3b-s3-r): the same checkpoints with
     byte-identical snapshots (determinism across repeated runs).
Prints one line per check and GATE3B_OK or GATE3B_FAILED=n.  Only claude/port/build is written.
"""
import hashlib
import pathlib
import re
import shutil
import struct
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
LAYOUT = PORT / "core" / "gen" / "civ_layout.h"
RUN_SCENARIO = HERE / "run-scenario.cmd"
SAVECHECK = HERE / "savecheck.py"
GOLDEN = HERE / "gate3b-golden.txt"
REPEAT = ("gate3b-s2", "gate3b-s3")

SCENARIOS = [
    ("gate3b-s2", "load-save.script", 75000,
     ["--file-answer", "CAE3540B.SAV", "--file-answer", "SAVE1.SAV", "--file-answer", "SAVE2.SAV",
      "--checkpoint", "after-load=10F8:02AF", "--checkpoint", "before-save=10F8:0370",
      "--checkpoint", "turn=1088:000F"]),
    ("gate3b-s2b", "save-stale.script", 30000,
     ["--file-answer", "CAE3540B.SAV", "--file-answer", "CAE3540B.SAV",
      "--checkpoint", "before-save=10F8:0370"]),
    ("gate3b-s2c", "load-stale.script", 30000,
     ["--seed-file", str(BUILD / "run" / "gate3b-s2b" / "CAE3540B.SAV") + "=STALE.SAV",
      "--file-answer", "STALE.SAV", "--file-answer", "RESAVE.SAV",
      "--checkpoint", "after-load=10F8:02AF", "--checkpoint", "before-save=10F8:0370"]),
    ("gate3b-s3", "new-game.script", 72000,
     ["--checkpoint", "after-worldgen=11E0:01B2", "--checkpoint", "after-setup=10E8:1290",
      "--checkpoint", "turn=1088:000F", "--checkpoint", "space=11F0:0EEA"]),
]

failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


def quote(arg):
    return '"%s"' % arg if any(c in arg for c in ' ="') else arg


def run(variant, runid, script, ms, extra):
    for d in (BUILD / "run" / runid, BUILD / "harness" / "game" / runid, BUILD / "frames" / runid):
        if d.exists():
            shutil.rmtree(d)
    console = BUILD / "harness" / "game" / (runid + ".console.txt")
    if console.exists():
        console.unlink()
    if sys.platform == "darwin":   # unit MAC0: run-scenario.sh, the macOS twin, with an argument list
        r = subprocess.run([str(HERE / "run-scenario.sh"), variant, runid, script, str(ms)] + list(extra),
                           capture_output=True, text=True)
        return r.returncode
    line = " ".join([quote(str(RUN_SCENARIO)), variant, runid, script, str(ms)] +
                    [quote(a) for a in extra])
    r = subprocess.run('cmd /d /c "call %s"' % line, shell=False, capture_output=True, text=True)
    return r.returncode


def layout_va(name):
    m = re.search(r"#define VA_%s 0x([0-9A-Fa-f]+)u" % re.escape(name),
                  LAYOUT.read_text(encoding="utf-8"))
    return int(m.group(1), 16)


def snap_word(path, name):
    buf = path.read_bytes()
    count, = struct.unpack_from("<I", buf, 8)
    pos = 12
    va = layout_va(name)
    for _ in range(count):
        kind, sel, _alloc, _tile, n = struct.unpack_from("<5I", buf, pos)
        pos += 20
        if kind == 1 and sel == va >> 16:
            return struct.unpack_from("<h", buf, pos + (va & 0xFFFF))[0]
        pos += (n + 3) & ~3
    raise KeyError(name)


def result_line(runid):
    log = BUILD / "harness" / "game" / runid / "run.log"
    lines = [l for l in log.read_text(encoding="utf-8").splitlines() if l.startswith("result ")]
    return lines[-1] if lines else ""


def savecheck(snap, save):
    r = subprocess.run([sys.executable, "-B", str(SAVECHECK), str(snap), str(save)],
                       capture_output=True, text=True)
    return r.returncode == 0


def snapshots(runid):
    d = BUILD / "harness" / "game" / runid
    return {p.name: p.read_bytes() for p in sorted(d.glob("*.snap"))}


def state_checks(record):
    got = {}
    for runid, _script, _ms, _extra in SCENARIOS:
        for name, data in snapshots(runid).items():
            got[runid + "/" + name] = hashlib.sha256(data).hexdigest()
    if record:
        GOLDEN.write_text("# gate3b.py --record: SHA-256 of each checkpoint snapshot (model, self-consistency)\n" +
                          "".join("%s %s\n" % (h, k) for k, h in sorted(got.items())), encoding="utf-8")
        print("RECORDED %d snapshots in %s" % (len(got), GOLDEN.name))
    want = {}
    for line in GOLDEN.read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            h, k = line.split(" ", 1)
            want[k] = h
    for runid, _script, _ms, _extra in SCENARIOS:
        keys = sorted(k for k in set(want) | set(got) if k.startswith(runid + "/"))
        bad = [k for k in keys if want.get(k) != got.get(k)]
        check(keys and not bad, "REF %s: %d checkpoint snapshots equal the recorded reference%s"
              % (runid, len(keys), "" if not bad else " (differ or missing: %s)" % ", ".join(bad)))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    record = "--record" in sys.argv[1:]
    variant = args[0] if args else "Checked"
    runs = SCENARIOS + [(r + "-r", s, m, e) for r, s, m, e in SCENARIOS if r in REPEAT]
    for runid, script, ms, extra in runs:
        rc = run(variant, runid, script, ms, extra)
        res = result_line(runid)
        check(rc == 0 and res.startswith("result WATCHDOG") and " fault_kind 0 " in res,
              "%s: %s ends at the watchdog, no fault, no unlisted out-of-range record (exit %d)"
              % (runid, script, rc))
    out = BUILD / "harness" / "game"
    run_dir = BUILD / "run"
    # S2
    s2 = out / "gate3b-s2"
    names = ["after-load", "turn", "before-save", "turn-2", "turn-3", "before-save-2"]
    check(all((s2 / (n + ".snap")).exists() for n in names),
          "S2: checkpoints after-load, turn 23, save, turns 24 and 25, second save")
    check(savecheck(s2 / "before-save.snap", run_dir / "gate3b-s2" / "SAVE1.SAV"),
          "S2: SAVE1.SAV = RLLEncode(image) and decodes back (model, self-consistency)")
    check(savecheck(s2 / "before-save-2.snap", run_dir / "gate3b-s2" / "SAVE2.SAV"),
          "S2: SAVE2.SAV = RLLEncode(image) and decodes back (model, self-consistency)")
    # S2b
    save1 = (run_dir / "gate3b-s2" / "SAVE1.SAV").read_bytes()
    stale = (run_dir / "gate3b-s2b" / "CAE3540B.SAV").read_bytes()
    orig = (BUILD / "gamedata" / "CAE3540B.SAV").read_bytes()
    check(len(save1) == 14281 and len(stale) == len(orig) == 14283 and
          stale[:14281] == save1 and stale[14281:] == orig[14281:],
          "S2b: the save over CAE3540B.SAV keeps the old last 2 bytes (stale tail)")
    # S2c
    resave = (run_dir / "gate3b-s2c" / "RESAVE.SAV").read_bytes()
    check(resave == save1, "S2c: the stale file loads; RESAVE.SAV equals S2's SAVE1.SAV")
    # S3
    s3 = out / "gate3b-s3"
    check((s3 / "after-worldgen.snap").exists() and (s3 / "after-setup.snap").exists(),
          "S3: world generation and new-game setup checkpoints")
    turns = ["turn"] + ["turn-%d" % k for k in range(2, 6)]
    spaces = ["space"] + ["space-%d" % k for k in range(2, 5)]
    ok = all((s3 / (n + ".snap")).exists() for n in turns + spaces)
    if check(ok, "S3: turns 1 to 5 begin, each later one after one Space (11F0:0EEA)"):
        got = [(snap_word(s3 / (n + ".snap"), "g_gameTurn"),
                snap_word(s3 / (n + ".snap"), "g_gameYear")) for n in turns]
        want = [(k, -4000 + 20 * k) for k in range(5)]
        check(got == want and not (s3 / "turn-6.snap").exists(),
              "S3: g_gameTurn/g_gameYear %s" % got)
    # REF and REP
    state_checks(record)
    for runid in REPEAT:
        a, b = snapshots(runid), snapshots(runid + "-r")
        same = sorted(a) == sorted(b) and all(a[k] == b[k] for k in a)
        check(len(a) > 0 and same, "REP %s: a second run gives the same %d checkpoints, byte for byte"
              % (runid, len(a)))
    print("GATE3B_OK" if failed == 0 else "GATE3B_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
