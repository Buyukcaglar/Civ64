"""ext_fce.py - extension FCE (docs/ext-FCE-record.md): Escape on the game's list and modal dialogs, a real key press in
host form (the 7.8 mode: the arrival stage, the filter stage and host_sync.c, as civ64's window procedure delivers it).
The original under Windows 3.1 ignores Escape there (IsDialogMessage sends WM_COMMAND IDCANCEL, 2, which no game
dialog has); the Windows graphics keep that.  In the DOS graphics the DOS adapter turns the press into the dialog's
own cancel character (WM_CHAR 1Bh posted for the dialog itself; pdos_fce.h), because the DOS screens leave with
Escape: Find City, the Civilopedia lists, the production list and the city name.

    C:/Python314/python -B ext_fce.py [Checked] [--harness EXE] [--root DIR] [--port DIR]

--harness: the civ_harness.exe (default build\\x64\\Checked\\civ_harness.exe); --root: the folder of the runs' data
folders and outputs (default build: build\\run\\fce-NAME, build\\harness\\Checked\\fce\\NAME); --port: the port folder
whose build folder holds the inputs (default this script's).  Reads build\\gamedata, build\\dosdata and
build\\cache\\oob-allowlist.txt only.

CAE3540B.SAV loaded from the title menu (load-save.script's first lines, core form), then (core form):
  findcity  Ctrl+F at 25,000 ms: dialog 131 (Find City); Escape at 26,000 ms; to 27,500 ms;
  pedia     Alt+P, u at 25,000 ms: Civilopedia > Military Units, dialog 130 with its list; Escape at 27,000 ms; to
            28,500 ms;
  prod      scenarios.py p4-city's clicks to Rome's city screen, the City menu's Change (c) at 42,600 ms: dialog 140
            (the production list); Escape at 45,000 ms; to 46,500 ms;
  name      the same clicks, the City menu's Rename City (r) at 42,600 ms: dialog 137 (the city name); Escape at
            45,000 ms; to 46,500 ms;
each in the Windows graphics (win: --dos-data build\\dosdata, the DOS profile registered and hidden) and the DOS graphics
(dos: --dos-data build\\dosdata --graphics dos).  The Escape is `hkey down 1B 01` and `hkey up 1B 01` 50 ms later.
Checks per run (events.log, coreinput.log, run.log):
  * the dialog opened (its `dialog` event, template 83, 82, 8C or 89, before the Escape) and the run ended at its time
    limit without a fault;
  * win: the core got the key (coreinput.log WM_KEYDOWN 1Bh, WM_KEYUP 1Bh), no WM_CHAR 1Bh, and the dialog is still
    shown at the end (the last `windows` event lists its window);
  * dos: the core got WM_CHAR 1Bh at the press's sync, then the release's WM_KEYUP 1Bh and no WM_KEYDOWN 1Bh, and the
    dialog closed (a `windows` event after the press without its window).
Prints one line per run and EXT_FCE_OK runs N or EXT_FCE_FAILED=n.
"""
import concurrent.futures
import pathlib
import re
import shutil
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
sys.path.insert(0, str(HERE))
import scriptgen   # noqa: E402

IN = BUILD                  # gamedata, dosdata and cache are read here (--port)
ESC = 0x1B


def prefix(s):
    scriptgen.load_save(s)


def findcity():
    s = scriptgen.Script("ext_fce.py findcity: CAE3540B.SAV loaded, Ctrl+F (Find City, dialog 131)")
    prefix(s)
    s.ctrl(25000, "F")
    return s, 26000, 27500, "83"


def pedia():
    s = scriptgen.Script("ext_fce.py pedia: CAE3540B.SAV loaded, Civilopedia > Military Units (dialog 130's list)")
    prefix(s)
    s.menu(25000, "P", "u")
    return s, 27000, 28500, "82"


def city_menu(s, letter):
    """scenarios.py p4-city's clicks to Rome's city screen, then the City menu's item `letter`"""
    s.click(25000, 80, 20, 0x2030)
    s.space(29000)
    s.click(32000, 378, 183)
    s.char(35000, 0x0D, "active")
    s.click(38000, 538, 248)
    s.click(42000, 549, 30)
    s.char(42600, letter, 0)


def prod():
    s = scriptgen.Script("ext_fce.py prod: CAE3540B.SAV loaded, scenarios.py p4-city's clicks to Rome's city\n"
                         "screen, City > Change Production (dialog 140)")
    prefix(s)
    city_menu(s, "c")
    return s, 45000, 46500, "8C"


def name():
    s = scriptgen.Script("ext_fce.py name: CAE3540B.SAV loaded, scenarios.py p4-city's clicks to Rome's city\n"
                         "screen, City > Rename City (dialog 137)")
    prefix(s)
    city_menu(s, "r")
    return s, 45000, 46500, "89"


SCENES = {"findcity": findcity, "pedia": pedia, "prod": prod, "name": name}


def execute(exe, root, variant, name, graphics):
    s, esc_ms, end_ms, tmpl = SCENES[name]()
    tag = "%s-%s" % (name, graphics)
    work = root / "harness" / variant / "fce"      # the scripts and host inputs beside the outputs
    work.mkdir(parents=True, exist_ok=True)
    script = work / (tag + ".script")
    s.write(script)
    host = work / (tag + ".hostinput")
    host.write_text("# ext_fce.py: Escape as a real key press (host form)\nat %d hkey down 1B 01\nat %d hkey up 1B 01\n"
                    % (esc_ms, esc_ms + 50), encoding="utf-8")
    run = root / "run" / ("fce-" + tag)
    out = root / "harness" / variant / "fce" / tag
    for d in (run, out):
        if d.exists():
            shutil.rmtree(d)
    out.mkdir(parents=True)
    run.parent.mkdir(parents=True, exist_ok=True)
    args = [str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(run), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(end_ms), "--script", str(script), "--host-input", str(host),
            "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"), "--file-answer", "CAE3540B.SAV",
            "--core-input-log", "1", "--dos-data", str(IN / "dosdata")]
    if graphics == "dos":
        args += ["--graphics", "dos"]
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (tag + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return name, graphics, esc_ms, tmpl, out, p.returncode


def read(path):
    return path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []


def check(name, graphics, esc_ms, tmpl, out, rc):
    """(ok, text)"""
    why = []
    esc_us = esc_ms * 1000
    dlg = None
    shown = []                                   # (virtual_us, set of windows) of the `windows` events
    for line in read(out / "events.log"):
        w = line.split()
        if len(w) > 7 and w[0] == "event":
            us = int(w[3])
            if w[6] == "dialog" and w[7] == tmpl and us < esc_us and dlg is None:
                dlg = w[8] if len(w) > 8 else None
            elif w[6] == "windows":
                rest = line.split(" windows ", 1)[1]
                shown.append((us, set(re.findall(r'(?:^| )([0-9A-F]{4}) "', rest))))
    result = next((l for l in read(out / "run.log") if l.startswith("result ")), "")
    if dlg is None:
        return False, "%s %s: no dialog %s event before %d ms (exit %d)" % (name, graphics, tmpl, esc_ms, rc)
    if " fault_kind 0 " not in result or "result WATCHDOG" not in result:
        why.append("the run did not end at its time limit without a fault: %s" % result.strip())
    posts = []
    for line in read(out / "coreinput.log"):
        w = line.split()
        if len(w) > 7 and w[0] == "post":
            posts.append((int(w[2]), int(w[4], 16), int(w[6], 16)))
    esc_posts = [(us, m) for us, m, wp in posts if wp == ESC and m in (0x0100, 0x0101, 0x0102)]
    after = [ws for us, ws in shown if us >= esc_us]
    last = shown[-1][1] if shown else set()
    if graphics == "win":
        if sorted(m for _us, m in esc_posts) != [0x0100, 0x0101]:
            why.append("Escape's posts %s (want WM_KEYDOWN and WM_KEYUP 1Bh only)" % esc_posts)
        if dlg not in last:
            why.append("the dialog %s is not shown at the end (the original keeps it open)" % dlg)
    else:
        if [m for _us, m in esc_posts] != [0x0102, 0x0101] or esc_posts[0][0] < esc_us:
            why.append("Escape's posts %s (want WM_CHAR 1Bh at the press, then WM_KEYUP 1Bh)" % esc_posts)
        if not any(dlg not in ws for ws in after):
            why.append("the dialog %s did not close after the press" % dlg)
    text = "%s %s: dialog %s window %s; Escape posts %s; windows after the press %d, the dialog shown at the end %s" % (
        name, graphics, tmpl, dlg, " ".join("%04X@%d" % (m, us // 1000) for us, m in esc_posts) or "none",
        len(after), dlg in last)
    return not why, text + ("" if not why else " -- " + "; ".join(why))


def main():
    global IN
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] == "Checked" else "Checked"
    exe = hostbin.program(BUILD, variant, "civ_harness")
    root = BUILD
    while argv:
        a = argv.pop(0)
        if a == "--harness" and argv:
            exe = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--root" and argv:
            root = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--port" and argv:
            IN = pathlib.Path(argv.pop(0)).resolve() / "build"
        else:
            print(__doc__)
            return 2
    if not (IN / "dosdata" / "CIV.EXE").exists():
        print("ext_fce.py: build\\dosdata\\CIV.EXE missing")
        return 2
    if not exe.is_file():
        print("ext_fce.py: %s missing" % exe)
        return 2
    jobs = [(n, g) for n in SCENES for g in ("win", "dos")]
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res = list(ex.map(lambda j: execute(exe, root, variant, j[0], j[1]), jobs))
    failed = 0
    for r in res:
        ok, text = check(*r)
        print(("PASS " if ok else "FAIL ") + text)
        failed += 0 if ok else 1
    if failed:
        print("EXT_FCE_FAILED=%d" % failed)
        return 1
    print("EXT_FCE_OK runs %d" % len(res))
    return 0


if __name__ == "__main__":
    sys.exit(main())
