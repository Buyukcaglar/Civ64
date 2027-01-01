"""ext_hskip.py - MODERN-37 item 1 (docs/modern-performance.md 18): while the Amiga, Atari ST and SNES graphics are
hidden they are not given the core's map-drawing probes (present.c g_hid_ids, about 160,000 for a redraw of a 2378 x
1492 map window at 1:1; civ64 under the host clock only).  Their listeners do nothing for those probes (the audit);
this test shows it by pixels: the skip forced under the headless clock (--hidden-skip 1) against the same run without
it (--hidden-skip -1), with a live switch to each of the three after map drawing.

    C:/Python314/python -B ext_hskip.py [Checked] [--harness EXE] [--root DIR] [--port DIR] [--data DIR]

--harness: the civ_harness.exe (default build\\x64\\Checked\\civ_harness.exe); --root: the folder of the runs' data
folders and outputs (default build: build\\run\\hskip-NAME, build\\harness\\Checked\\hskip\\NAME); --port: the port
folder whose build folder holds build\\gamedata (CAE3540B.SAV); --data: the folder holding Civ-Amiga.zip,
Civ-AtariST.zip and Civ-SNES.zip (default build\\user-builds\\final-20261104\\GameData).  Without those three files
it prints EXT_HSKIP_SKIPPED and exits 0.

The run (CAE3540B.SAV loaded from the title menu; then the Windows graphics): Rome's city screen opened and closed, a
World Map click (the game's view centred there: the whole map drawn), the map window's left scroll arrow clicked
twice, two units passed, the Amiga graphics shown and the Windows graphics again; a World Map click, the World menu
opened and closed, a scroll arrow click, two units passed, the Atari ST graphics and back; a World Map click, a scroll
arrow click, the last three units passed: End of Turn (the AI civs' turns; the Zulus' emissary not received), then
the next turn (3520 BC), the SNES graphics and back.
Checks:
  * each run ended at its time limit without a fault, with the three profiles registered (hidden-assets.log) and
    every switch made (profiles.log's switch lines: the same in both runs);
  * the skip ran: hidden-assets.log's `skipped N sites M`, more than 10,000 probes not delivered with --hidden-skip 1,
    more than 1,000 of them at MODERN-39's sites (present.c g_hid_at: ids the profiles name, skipped at the map
    drawing's own call sites only), none with -1; and the sequence was played: events.log's city screen (dialog 94 2032), World menu (popup 2026) and the
    emissary's dialog at End of Turn (dialog 88 203C), at least 8 map redraws (observer-probes.log RedrawMapWindow);
  * presented.log the same in both runs, line for line (every presented frame's number, time, profile, size and
    SHA-256 of its pixels), with at least 10 frames of each of the Amiga, Atari ST and SNES graphics;
  * P0: run.log's core frames and final snapshot, and events.log, the same in both runs.
Prints one line per check and EXT_HSKIP_OK checks N or EXT_HSKIP_FAILED=n.
"""
import concurrent.futures
import pathlib
import shutil
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
sys.path.insert(0, str(HERE))
import hostbin     # noqa: E402  (unit MAC0: the programs' place per host)
import scriptgen   # noqa: E402

IN = BUILD
DATA = BUILD / "user-builds" / "final-20261104" / "GameData"
FILES = {"amiga": "Civ-Amiga.zip", "atari": "Civ-AtariST.zip", "snes": "Civ-SNES.zip"}
END_MS = 70000
SNES_AT = 60000             # after the AI civs' turns
WORLD_MAP = 0x202E          # the World Map window (ext_zoom.py's clicks)
MAP = 0x2018                # the map window
ARROW = (178, 473)          # the map window's left scroll arrow (screen point; 640 x 480)


def script():
    s = scriptgen.Script("ext_hskip.py: CAE3540B.SAV loaded, map drawing, a live switch to Amiga, Atari ST and SNES\n"
                         "after each part (MODERN-37 item 1)")
    scriptgen.load_save(s)
    s.comment("Rome's city screen (city.script's square 538,248) and its Exit (Enter)")
    s.click(25000, 538, 248)
    s.enter(27000)
    s.comment("a World Map click (the game centres its view there), the map window's left scroll arrow twice, two "
              "units passed")
    s.click(28500, 105, 77, WORLD_MAP)
    s.click(29500, ARROW[0], ARROW[1])
    s.click(30500, ARROW[0], ARROW[1])
    s.space(31500, MAP)
    s.space(32500, MAP)
    s.comment("the Amiga graphics, then the Windows graphics again")
    s.at(33500, "profile amiga")
    s.at(35500, "profile windows")
    s.click(36500, 60, 40, WORLD_MAP)
    s.comment("the World menu opened and closed (Escape twice)")
    s.peek(37500, "W", MAP)
    s.click(40000, ARROW[0], ARROW[1])
    s.space(41000, MAP)
    s.space(42000, MAP)
    s.at(43000, "profile atarist")
    s.at(45000, "profile windows")
    s.click(46000, 140, 60, WORLD_MAP)
    s.click(47000, ARROW[0], ARROW[1])
    s.comment("the last three units passed: End of Turn (the AI civs' turns), then the SNES graphics and back")
    s.space(48000, MAP)
    s.space(49000, MAP)
    s.space(50000, MAP)
    s.comment("the Zulus' emissary (an AI civ's turn): not received (No, then OK)")
    s.click(52000, 244, 255)
    s.click(53000, 397, 293)
    s.at(SNES_AT, "profile snes")
    s.at(SNES_AT + 5000, "profile windows")
    return s


def execute(exe, root, variant, data, skip):
    tag = "skip" if skip > 0 else "noskip"
    work = root / "harness" / variant / "hskip"
    work.mkdir(parents=True, exist_ok=True)
    sc = work / "hskip.script"
    run = root / "run" / ("hskip-" + tag)
    out = work / tag
    for d in (run, out):
        if d.exists():
            shutil.rmtree(d)
    out.mkdir(parents=True)
    run.parent.mkdir(parents=True, exist_ok=True)
    args = [str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(run), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(END_MS), "--script", str(sc), "--presented", "1",
            "--file-answer", "CAE3540B.SAV", "--amiga-data", str(data / FILES["amiga"]),
            "--atari-data", str(data / FILES["atari"]), "--snes-data", str(data / FILES["snes"]),
            "--hidden-skip", str(skip)]
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (work / (tag + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return tag, out, p.returncode


def read(path):
    return path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []


def main():
    global IN
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] == "Checked" else "Checked"
    exe = hostbin.program(BUILD, variant, "civ_harness")
    root = BUILD
    data = DATA
    while argv:
        a = argv.pop(0)
        if a == "--harness" and argv:
            exe = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--root" and argv:
            root = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--port" and argv:
            IN = pathlib.Path(argv.pop(0)).resolve() / "build"
        elif a == "--data" and argv:
            data = pathlib.Path(argv.pop(0)).resolve()
        else:
            print(__doc__)
            return 2
    if not all((data / f).is_file() for f in FILES.values()):
        print("ext_hskip.py: %s does not hold %s" % (data, ", ".join(FILES.values())))
        print("EXT_HSKIP_SKIPPED")
        return 0
    if not (IN / "gamedata" / "CAE3540B.SAV").is_file():
        print("ext_hskip.py: build\\gamedata\\CAE3540B.SAV missing")
        return 2
    if not exe.is_file():
        print("ext_hskip.py: %s missing" % exe)
        return 2
    work = root / "harness" / variant / "hskip"
    work.mkdir(parents=True, exist_ok=True)
    script().write(work / "hskip.script")
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as ex:
        res = {r[0]: r for r in ex.map(lambda k: execute(exe, root, variant, data, k), (1, -1))}
    results = []
    for tag, out, rc in res.values():
        result = next((l for l in read(out / "run.log") if l.startswith("result ")), "")
        ok = " fault_kind 0 " in result and "result WATCHDOG" in result
        hid = read(out / "hidden-assets.log")
        want = "hidden amiga available atarist available snes available skip %d" % (1 if tag == "skip" else -1)
        ok = ok and bool(hid) and hid[0] == want
        results.append((ok, "%s: ended at its time limit without a fault (exit %d), %s" % (
            tag, rc, hid[0] if hid else "no hidden-assets.log")))
    a, b = res["skip"][1], res["noskip"][1]

    def skipped(out):
        line = next((l for l in read(out / "hidden-assets.log") if l.startswith("skipped ")), "skipped -1 sites -1")
        w = line.split()
        return int(w[1]), int(w[3]) if len(w) > 3 and w[2] == "sites" else -1
    (ka, sa_), (kb, sb_) = skipped(a), skipped(b)
    results.append((ka > 10000 and kb == 0 and sa_ > 1000 and sb_ == 0,
                    "the skip: %d probes not delivered with --hidden-skip 1 (%d of them at MODERN-39's sites), %d "
                    "(%d) with -1" % (ka, sa_, kb, sb_)))
    ev = read(a / "events.log")
    redraws = next((int(l.split()[l.split().index("enter") + 1]) for l in read(a / "observer-probes.log")
                    if " RedrawMapWindow " in l), 0)
    seq = [any(" dialog 94 2032 " in l for l in ev), any(" popup 2026 " in l for l in ev),
           any(" dialog 88 203C " in l for l in ev), redraws >= 8]
    results.append((all(seq), "the sequence: city screen %s, World menu %s, End of Turn's emissary %s, %d map "
                    "redraws" % (tuple("yes" if x else "NO" for x in seq[:3]) + (redraws,))))
    sa = [l for l in read(a / "profiles.log") if l.startswith("switch ")]
    sb = [l for l in read(b / "profiles.log") if l.startswith("switch ")]
    made = [l for l in sa if " refused " not in l]
    results.append((sa == sb and len(made) == 6 and len(made) == len(sa),
                    "profiles.log: %d and %d switches, %d made, %s" % (len(sa), len(sb), len(made),
                                                                      "the same" if sa == sb else "DIFFERENT")))
    pa, pb = read(a / "presented.log"), read(b / "presented.log")
    counts = {}
    for l in pa:
        w = l.split()
        if len(w) > 4 and w[0] == "presented" and "profile" in w:
            p = w[w.index("profile") + 1]
            counts[p] = counts.get(p, 0) + 1
    diff = next((i for i, (x, y) in enumerate(zip(pa, pb)) if x != y), None)
    ok = pa == pb and all(counts.get(p, 0) >= 10 for p in ("amiga", "atarist", "snes"))
    results.append((ok, "presented.log: %d and %d lines, %s; frames by profile %s" % (
        len(pa), len(pb), "the same" if pa == pb else "first difference at line %s" % (
            diff + 1 if diff is not None else min(len(pa), len(pb)) + 1),
        " ".join("%s %d" % kv for kv in sorted(counts.items())))))

    def core(out):
        return [l for l in read(out / "run.log") if l.startswith("frame ") or l.startswith("snapshot watchdog")]
    fa, fb = core(a), core(b)
    ea, eb = read(a / "events.log"), read(b / "events.log")
    ok = fa == fb and len(fa) > 1 and ea == eb
    results.append((ok, "P0: core frames %d and %d, events %d and %d, %s" % (
        len(fa), len(fb), len(ea), len(eb), "the same, the same final snapshot" if ok else "DIFFERENT")))
    failed = 0
    for ok, text in results:
        print(("PASS " if ok else "FAIL ") + text)
        failed += 0 if ok else 1
    if failed:
        print("EXT_HSKIP_FAILED=%d" % failed)
        return 1
    print("EXT_HSKIP_OK checks %d" % len(results))
    return 0


if __name__ == "__main__":
    sys.exit(main())
