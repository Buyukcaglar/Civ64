"""ext_dbl.py - extension DBL (docs/ext-DBL-record.md): in the DOS graphics the active unit's blink (its square on the
map and its small-map pixel) and "End of Turn"'s blink run on the DOS game's own clock, R:0866:0AD6's 10 VGA frames a
phase (20 frames a cycle: 285.35 ms at 17,024 PIT clocks a frame, a phase 142.68 ms), instead of the core's
TickCount() % 60 (a second, half shown), which the Windows graphics keep.  The user's revision items of 2026-10-17
"DOS units blinks at slightly faster rate" and "End of turn blinks at slightly faster rate" ("I meant 'the real DOS
game blinks faster'").

    C:/Python314/python -B ext_dbl.py [Checked] [--harness EXE] [--root DIR] [--port DIR] [--keep]

--harness: the civ_harness.exe (default build\\x64\\Checked\\civ_harness.exe); --root: the folder of the runs' data
folders and outputs (default build: build\\run\\dbl-NAME, build\\harness\\Checked\\dbl\\NAME); --port: the port folder
whose build folder holds the inputs (default this script's); --keep: the frame dumps are kept (else deleted after the
checks).  Reads build\\gamedata (CAE3540B.SAV, an edited copy written beside the outputs) and build\\dosdata only.

Runs (CAE3540B.SAV loaded from the title menu, load-save.script's first lines; then no input, the game blinks):
  unit-dos  the DOS graphics to 29,000 ms: civ 1's first unit blinks from about 24.9 s (--dump-presented);
  unit-win  the Windows graphics (the DOS profile registered and hidden) to 29,000 ms (--dump-frames from core frame
            490, about 23 s: the core's frames, which the Windows graphics show);
  eot-dos   CAE3540B.SAV with gameOptions |= 4 (End of Turn), a space for each unit that asks (27,000..33,000 ms),
            then "End of Turn" blinks from about 33.1 s; the DOS graphics to 36,000 ms.
Checks:
  * unit-dos: the unit's square (the frame's 448..512 x 224..288) and the small map's square (64..96 x 64..96) show
    exactly two pictures from the blink's first change on, change at the same shows, at least 20 times; every
    interval but the first is 142.68 ms within 22 ms (a show waits for the next tick), every two intervals 285.35 ms
    within 22 ms, and their mean 142.68 ms within 2 ms (on the base: about 500 ms, the core's);
  * eot-dos: "End of Turn" (0..160 x 256..288) likewise, at least 16 changes;
  * unit-win: after the blink's start the core frames change only at the core's blink, every interval 440..560 ms
    (30 TickCount ticks, GetTickCount's 55 ms steps), at least 6: the Windows graphics keep the core's blink;
  * P0: unit-dos and unit-win have the same core frames (run.log's `frame` lines) and the same final snapshot.
Prints one line per check and EXT_DBL_OK checks N or EXT_DBL_FAILED=n.
"""
import concurrent.futures
import pathlib
import shutil
import struct
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
sys.path.insert(0, str(HERE))
import saveedit    # noqa: E402
import scriptgen   # noqa: E402

IN = BUILD                  # gamedata and dosdata are read here (--port)
PHASE_MS = 20 * 17024 / 1193182 * 1000.0 / 2      # 142.676 ms: 10 frames of 17,024 PIT clocks
CYCLE_MS = 2 * PHASE_MS                           # 285.352 ms
TOL_MS = 22.0                                     # a show waits for the next tick
MEAN_TOL_MS = 2.0
SQUARE = (448, 224, 512, 288)                     # the unit's square in the DOS frame (640 x 480)
SMALL = (64, 64, 96, 96)                          # its small-map square
EOT = (0, 256, 160, 288)                          # "End of Turn" in the unit panel
WIN_FROM = 490                                    # the first core frame dumped (about 23 s)


def unit_script():
    s = scriptgen.Script("ext_dbl.py unit: CAE3540B.SAV loaded, then no input (civ 1's first unit blinks)")
    scriptgen.load_save(s)
    return s


def eot_script():
    s = scriptgen.Script("ext_dbl.py eot: EOT.SAV (CAE3540B.SAV, gameOptions |= 4) loaded, a space for each unit\n"
                         "that asks, then no input (\"End of Turn\" blinks)")
    scriptgen.load_save(s)
    for t in range(27000, 33001, 1000):
        s.char(t, 0x20, 0x2018)
    return s


RUNS = {
    "unit-dos": (unit_script, 29000, "dos"),
    "unit-win": (unit_script, 29000, "win"),
    "eot-dos": (eot_script, 36000, "dos"),
}


def execute(exe, root, variant, tag):
    builder, end_ms, graphics = RUNS[tag]
    work = root / "harness" / variant / "dbl"
    work.mkdir(parents=True, exist_ok=True)
    script = work / (tag + ".script")
    builder().write(script)
    run = root / "run" / ("dbl-" + tag)
    out = work / tag
    dump = work / (tag + "-dump")
    for d in (run, out, dump):
        if d.exists():
            shutil.rmtree(d)
    out.mkdir(parents=True)
    dump.mkdir(parents=True)
    run.parent.mkdir(parents=True, exist_ok=True)
    args = [str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(run), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(end_ms), "--script", str(script), "--dos-data", str(IN / "dosdata"),
            "--presented", "1"]
    if tag.startswith("eot"):
        save = work / "EOT.SAV"
        saveedit.edit(IN / "gamedata" / "CAE3540B.SAV", save, [("gameOptions", "|=4")])
        args += ["--seed-file", "%s=EOT.SAV" % save, "--file-answer", "EOT.SAV"]
    else:
        args += ["--file-answer", "CAE3540B.SAV"]
    if graphics == "dos":
        args += ["--graphics", "dos", "--dump-presented", str(dump)]
    else:
        args += ["--dump-frames", str(dump), "--dump-from", str(WIN_FROM)]
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (work / (tag + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return tag, out, dump, p.returncode


def read(path):
    return path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []


def bmp_rect(path, rect):
    """the rectangle's pixel bytes of an 8- or 24-bit BMP (top-down rows), or None outside the picture"""
    b = path.read_bytes()
    off = struct.unpack_from("<I", b, 10)[0]
    w, h = struct.unpack_from("<ii", b, 18)
    bpp = struct.unpack_from("<H", b, 28)[0] // 8
    flip = h > 0
    h = abs(h)
    l, t, r, bt = rect
    if r > w or bt > h:
        return None
    stride = (w * bpp + 3) & ~3
    rows = []
    for y in range(t, bt):
        sy = h - 1 - y if flip else y
        rows.append(b[off + sy * stride + l * bpp: off + sy * stride + r * bpp])
    return b"".join(rows)


def bmp_pixels(path):
    """the pixel bytes of a BMP (the palette left out: a palette step changes no index)"""
    b = path.read_bytes()
    return b[struct.unpack_from("<I", b, 10)[0]:]


def tick_shows(out):
    """[(virtual_us, dump index)] of the TICK and VIEW shows (presented.log; --dump-presented's numbering)"""
    res = []
    for line in read(out / "presented.log"):
        w = line.split()
        if len(w) > 4 and w[0] == "presented" and w[2] in ("tick", "view"):
            res.append((int(w[4]), len(res) + 1))
    return res


def toggles(out, dump, rects):
    """the shows [(virtual ms, [the rectangles' pixels])] and, per rectangle, the virtual ms of the shows at which it
    changed (frames too small for the first rectangle, the title and Birth, are left out)"""
    seq = []
    for us, k in tick_shows(out):
        p = dump / ("tick-%05d.bmp" % k)
        if p.is_file():
            cur = [bmp_rect(p, r) for r in rects]
            if cur[0] is not None:
                seq.append((us / 1000.0, cur))
    changes = [[] for _ in rects]
    prev = None
    for ms, cur in seq:
        if prev is not None:
            for i in range(len(rects)):
                if cur[i] != prev[i]:
                    changes[i].append(ms)
        prev = cur
    return seq, changes


def phase_check(name, out, dump, rects, least):
    seq, changes = toggles(out, dump, rects)
    ch = changes[0]
    if len(ch) < 2:
        return False, "%s: the rectangle %s changed %d times" % (name, rects[0], len(ch))
    # the blink: the longest tail of changes after which the rectangle shows two pictures only (its first change
    # may be the drawing that precedes the blink: the square with its unit, the panel)
    start = None
    pics = set()
    for i in range(len(ch) - 1, -1, -1):
        pics_i = {cur[0] for ms, cur in seq if ms >= ch[i]}
        if len(pics_i) > 2:
            break
        start = i
        pics = pics_i
    why = []
    run = ch[start:] if start is not None else []
    iv = [(a, b - a) for a, b in zip(run, run[1:])]
    # whole phases only: the intervals that begin a cycle or more after the first change (the first phase A was
    # shown from the blink's start, before the first show of it)
    body = [v for a, v in iv if a >= run[0] + CYCLE_MS - TOL_MS] if run else []
    mean = sum(body) / len(body) if body else 0.0
    if len(run) < least:
        why.append("%d changes of two pictures (want at least %d)" % (len(run), least))
    bad = [round(v, 2) for v in body if abs(v - PHASE_MS) > TOL_MS]
    if bad:
        why.append("intervals off %.2f ms by more than %.0f: %s" % (PHASE_MS, TOL_MS, bad[:8]))
    pairs = [a + b for a, b in zip(body, body[1:])]
    badp = [round(v, 2) for v in pairs if abs(v - CYCLE_MS) > TOL_MS]
    if badp:
        why.append("cycles off %.2f ms by more than %.0f: %s" % (CYCLE_MS, TOL_MS, badp[:8]))
    if not body or abs(mean - PHASE_MS) > MEAN_TOL_MS:
        why.append("mean interval %.3f ms (want %.3f within %.0f)" % (mean, PHASE_MS, MEAN_TOL_MS))
    if len(pics) != 2:
        why.append("%d pictures after the blink's start (want 2)" % len(pics))
    for i, r in enumerate(rects[1:], 1):
        other = [ms for ms in changes[i] if ms >= run[1]] if len(run) > 1 else []
        if other != run[1:]:
            why.append("the rectangle %s changed at other shows (%d against %d)" % (r, len(other), len(run) - 1))
    text = "%s: %d changes from %.1f ms, two pictures %s, mean %.3f ms, min %.2f max %.2f" % (
        name, len(run), run[0] if run else 0.0, len(pics) == 2, mean, min(body) if body else 0.0,
        max(body) if body else 0.0)
    return not why, text + ("" if not why else " -- " + "; ".join(why))


def win_check(out, dump):
    times = {}
    for line in read(out / "presented.log"):
        w = line.split()
        if len(w) > 5 and w[0] == "presented" and w[2] == "core_frame":
            times[int(w[3])] = int(w[5]) / 1000.0
    frames = sorted(dump.glob("frame-*.bmp"))
    ch = []
    prev = None
    for p in frames:
        k = int(p.stem.split("-")[1])
        cur = bmp_pixels(p)
        if prev is not None and cur != prev and k in times:
            ch.append(times[k])
        prev = cur
    # the blink: the changes after the last one that another follows within 300 ms (the map and the panel are drawn
    # just before it)
    last = max((i for i in range(len(ch) - 1) if ch[i + 1] - ch[i] < 300.0), default=None)
    blink = ch[last + 1:] if last is not None else ch
    iv = [b - a for a, b in zip(blink, blink[1:])]
    why = []
    if len(iv) < 6:
        why.append("%d intervals (want at least 6)" % len(iv))
    bad = [round(v, 2) for v in iv if not 440.0 <= v <= 560.0]
    if bad:
        why.append("intervals outside 440..560 ms: %s" % bad[:8])
    text = "unit-win: %d core-frame changes from %.1f ms, intervals %s" % (
        len(blink), blink[0] if blink else 0.0, " ".join("%.1f" % v for v in iv[:10]))
    return not why, text + ("" if not why else " -- " + "; ".join(why))


def p0_check(a, b):
    def core(out):
        return [l for l in read(out / "run.log") if l.startswith("frame ") or l.startswith("snapshot watchdog")]
    fa, fb = core(a), core(b)
    ok = fa == fb and len(fa) > 1
    return ok, "P0: unit-dos and unit-win core frames %d and %d, %s" % (
        len(fa), len(fb), "the same, the same final snapshot" if ok else "DIFFERENT")


def main():
    global IN
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] == "Checked" else "Checked"
    exe = hostbin.program(BUILD, variant, "civ_harness")
    root = BUILD
    keep = False
    while argv:
        a = argv.pop(0)
        if a == "--harness" and argv:
            exe = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--root" and argv:
            root = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--port" and argv:
            IN = pathlib.Path(argv.pop(0)).resolve() / "build"
        elif a == "--keep":
            keep = True
        else:
            print(__doc__)
            return 2
    if not (IN / "dosdata" / "CIV.EXE").exists():
        print("ext_dbl.py: build\\dosdata\\CIV.EXE missing")
        return 2
    if not exe.is_file():
        print("ext_dbl.py: %s missing" % exe)
        return 2
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as ex:
        res = {r[0]: r for r in ex.map(lambda t: execute(exe, root, variant, t), RUNS)}
    results = []
    for tag, out, _dump, rc in res.values():
        result = next((l for l in read(out / "run.log") if l.startswith("result ")), "")
        if " fault_kind 0 " not in result or "result WATCHDOG" not in result:
            results.append((False, "%s: the run did not end at its time limit without a fault (exit %d): %s" % (
                tag, rc, result.strip())))
    results.append(phase_check("unit-dos", res["unit-dos"][1], res["unit-dos"][2], [SQUARE, SMALL], 20))
    results.append(phase_check("eot-dos", res["eot-dos"][1], res["eot-dos"][2], [EOT], 16))
    results.append(win_check(res["unit-win"][1], res["unit-win"][2]))
    results.append(p0_check(res["unit-dos"][1], res["unit-win"][1]))
    if not keep:
        for _tag, _out, dump, _rc in res.values():
            shutil.rmtree(dump, ignore_errors=True)
    failed = 0
    for ok, text in results:
        print(("PASS " if ok else "FAIL ") + text)
        failed += 0 if ok else 1
    if failed:
        print("EXT_DBL_FAILED=%d" % failed)
        return 1
    print("EXT_DBL_OK checks %d" % len(results))
    return 0


if __name__ == "__main__":
    sys.exit(main())
