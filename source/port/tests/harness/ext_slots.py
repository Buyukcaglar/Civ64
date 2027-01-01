"""ext_slots.py - extension SL (docs/ext-SL-record.md; the user's direction of 2026-10-16, checklist D5-20): Load a
Saved Game and Save Game in the DOS graphics show DOS's slot screen (SCENES 7.2: O11:0000 Load, O11:036A Save) with
the ten newest .SAV files of the data folder instead of the host's file dialog; the 8.3 name chosen goes to the core
as the dialog's answer (P0).  The harness shows the screen only while --slot-input tokens are queued (else the
--file-answer answers apply, as before SL).

    C:/Python314/python -B ext_slots.py [Checked|Release] [--harness EXE] [--root DIR]

--harness: the civ_harness.exe (default build\\x64\\VARIANT\\civ_harness.exe); --root: the folder of the runs' data
folders, outputs and input files (default build: build\\run\\slots-NAME, build\\harness\\VARIANT\\slots\\NAME,
build\\slots).  Reads build\\gamedata, build\\dosdata and build\\cache\\oob-allowlist.txt only.

Load (ext_adapt.py's D5f title path in host form, 30,000 ms, checkpoints title-choice, after-load 10F8:02AF): the DOS
intro ended by a consumed X, the DOS title box's hotkey l and Return, then the slot screen (one save, CAE3540B.SAV, in
the run's data folder: slot 0; slots 1..9 empty):
  l-dos-slot     --slot-input return                  } each equal to l-win-files (the Windows title's L, Return and
  l-dos-mouse    a press and release on slot 0's row  } the file dialog's answer CAE3540B.SAV) and to l-dos-files
  l-dos-switch   the profile chord on the slot screen }  (the DOS path with the answer and no token: no slot screen):
                 (the Windows graphics: the answer     }  coreinput.log, run.log's frame/snapshot/result lines,
                 applies to the same dialog)           }  events.log, the exit status; both reach after-load
  l-dos-escape   --slot-input escape                  } each equal to l-win-cancel (no answer: the dialog
  l-dos-empty    Down, Return (an empty slot)         }  cancelled, the title again)
Save in play (gate3b's S2, load-save.script in core form, 75,000 ms, its checkpoints; two Save Game dialogs, Ctrl+S
at 25,050 and 62,050 ms):
  s-dos-slots    return (Load: CAE3540B.SAV), down, return (Save: slot 1 empty: CIVIL0.SAV), down, down, return
                 (Save: CIVIL0.SAV newest in slot 0 and highlighted, CAE3540B.SAV in slot 1, slot 2 empty: CIVIL1.SAV)
                 <-> s-dos-files and s-win-files (the answers CAE3540B.SAV, CIVIL0.SAV, CIVIL1.SAV)
  s-dos-over     return, down, return, return (the second Save on the highlighted CIVIL0.SAV: overwritten, no question)
                 <-> s-win-over (CAE3540B.SAV, CIVIL0.SAV, CIVIL0.SAV)
  s-dos-escape   return, escape (the first Save cancelled), down, return (CAE3540B.SAV still highlighted: slot 1,
                 CIVIL0.SAV) <-> s-win-escape (CAE3540B.SAV, a cancel, CIVIL0.SAV)
Compared as l-* (the script's input reaches the core without the host's syncs: coreinput.log empty in both), and
the saved files' bytes; asserted besides: the slot screens'
console lines (shown, chosen NAME, cancelled, switched) and the file dialogs' answers used, and every run's
checkpoints.  Prints one line per check and EXT_SLOTS_OK or EXT_SLOTS_FAILED=n.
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
import ext_adapt   # noqa: E402

DOSDATA = BUILD / "dosdata"
LOAD_MS = 30000
SAVE_MS = 75000
LOAD_CP = ["--checkpoint", "title-choice=11E0:0735", "--checkpoint", "after-load=10F8:02AF"]
SAVE_CP = ["--checkpoint", "after-load=10F8:02AF", "--checkpoint", "before-save=10F8:0370",
           "--checkpoint", "turn=1088:000F"]
# slot 0's row on the Load screen: the box at (48, 65), the header on line 0, 8-pixel lines (R:1D05:018A..019E)
SLOT0 = (60, 65 + 4 + 8 * 1 + 4)


def files(*names):
    out = []
    for n in names:
        out += ["--file-answer", n]
    return out


def slots(tokens):
    return ["--slot-input", tokens]


SHOWN_OPEN = "[slot screen] open: shown"
SHOWN_SAVE = "[slot screen] save: shown"
# name: (form, ms, graphics, harness options, the slot screens' console lines)
RUNS = {
    "l-dos-slot": ("dos", LOAD_MS, "dos", slots("return"),
                   [SHOWN_OPEN, "[slot screen] open: chosen CAE3540B.SAV"]),
    "l-dos-mouse": ("dos", LOAD_MS, "dos", slots("press:%d:%d,release:%d:%d" % (SLOT0 + SLOT0)),
                    [SHOWN_OPEN, "[slot screen] open: chosen CAE3540B.SAV"]),
    "l-dos-switch": ("dos", LOAD_MS, "dos", slots("switch") + files("CAE3540B.SAV"),
                     [SHOWN_OPEN, "[slot screen] open: switched to the Windows graphics"]),
    "l-dos-files": ("dos", LOAD_MS, "dos", files("CAE3540B.SAV"), []),
    "l-win-files": ("win", LOAD_MS, "windows", files("CAE3540B.SAV"), []),
    "l-dos-escape": ("dos", LOAD_MS, "dos", slots("escape"), [SHOWN_OPEN, "[slot screen] open: cancelled"]),
    "l-dos-empty": ("dos", LOAD_MS, "dos", slots("down,return"), [SHOWN_OPEN, "[slot screen] open: cancelled"]),
    "l-win-cancel": ("win", LOAD_MS, "windows", [], []),
    "s-dos-slots": ("script", SAVE_MS, "dos", slots("return,down,return,down,down,return"),
                    [SHOWN_OPEN, "[slot screen] open: chosen CAE3540B.SAV", SHOWN_SAVE,
                     "[slot screen] save: chosen CIVIL0.SAV", SHOWN_SAVE, "[slot screen] save: chosen CIVIL1.SAV"]),
    "s-dos-files": ("script", SAVE_MS, "dos", files("CAE3540B.SAV", "CIVIL0.SAV", "CIVIL1.SAV"), []),
    "s-win-files": ("script", SAVE_MS, "windows", files("CAE3540B.SAV", "CIVIL0.SAV", "CIVIL1.SAV"), []),
    "s-dos-over": ("script", SAVE_MS, "dos", slots("return,down,return,return"),
                   [SHOWN_OPEN, "[slot screen] open: chosen CAE3540B.SAV", SHOWN_SAVE,
                    "[slot screen] save: chosen CIVIL0.SAV", SHOWN_SAVE, "[slot screen] save: chosen CIVIL0.SAV"]),
    "s-win-over": ("script", SAVE_MS, "windows", files("CAE3540B.SAV", "CIVIL0.SAV", "CIVIL0.SAV"), []),
    "s-dos-escape": ("script", SAVE_MS, "dos", slots("return,escape,down,return"),
                     [SHOWN_OPEN, "[slot screen] open: chosen CAE3540B.SAV", SHOWN_SAVE,
                      "[slot screen] save: cancelled", SHOWN_SAVE, "[slot screen] save: chosen CIVIL0.SAV"]),
    "s-win-escape": ("script", SAVE_MS, "windows", files("CAE3540B.SAV", "-", "CIVIL0.SAV"), []),
}
# (run, its reference, the saved files compared, the checkpoints both reach)
PAIRS = [("l-dos-slot", "l-win-files", [], ["title-choice", "after-load"]),
         ("l-dos-mouse", "l-win-files", [], ["title-choice", "after-load"]),
         ("l-dos-switch", "l-win-files", [], ["title-choice", "after-load"]),
         ("l-dos-files", "l-win-files", [], ["title-choice", "after-load"]),
         ("l-dos-escape", "l-win-cancel", [], ["title-choice"]),
         ("l-dos-empty", "l-win-cancel", [], ["title-choice"]),
         ("s-dos-slots", "s-dos-files", ["CIVIL0.SAV", "CIVIL1.SAV"], ["after-load", "before-save", "turn"]),
         ("s-dos-slots", "s-win-files", ["CIVIL0.SAV", "CIVIL1.SAV"], ["after-load", "before-save", "turn"]),
         ("s-dos-over", "s-win-over", ["CIVIL0.SAV"], ["after-load", "before-save", "turn"]),
         ("s-dos-escape", "s-win-escape", ["CIVIL0.SAV"], ["after-load", "before-save", "turn"])]
# a run's own answers and outcomes besides its console lines
FILE_LINES = {"l-dos-switch": 1, "l-dos-files": 1, "l-win-files": 1, "l-win-cancel": 1, "s-dos-files": 3,
              "s-win-files": 3, "s-win-over": 3, "s-win-escape": 3}
ABSENT = {"l-dos-escape": ["after-load"], "l-dos-empty": ["after-load"], "l-win-cancel": ["after-load"],
          "s-dos-escape": [], "s-win-escape": []}


def load_input(work, form):
    path = work / ("load-%s.hostinput" % form)
    ext_adapt.d_write(path, ext_adapt.D_LOAD if form == "dos" else ext_adapt.D_LOAD_W, "Load in %s form" % form)
    return path


def execute(exe, root, variant, name, spec, inputs):
    form, ms, graphics, opts, _lines = spec
    run = root / "run" / ("slots-" + name)
    out = root / "harness" / variant / "slots" / name
    for d in (run, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    run.parent.mkdir(parents=True, exist_ok=True)
    args = [str(exe), "--gamedata", str(BUILD / "gamedata"), "--run", str(run), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(ms), "--oob-allowlist", str(BUILD / "cache" / "oob-allowlist.txt"),
            "--dos-data", str(DOSDATA), "--core-input-log", "1", "--graphics", graphics]
    if form == "script":
        args += ["--script", str(HERE / "load-save.script")] + SAVE_CP
    else:
        args += ["--host-input", str(inputs[form])] + LOAD_CP
    args += opts
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    console = p.stdout + p.stderr
    (out.parent / (name + ".console.txt")).write_text(console, encoding="utf-8")
    return name, run, out, p.returncode, console


def main():
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "Release") else "Checked"
    exe = hostbin.program(BUILD, variant, "civ_harness")
    root = BUILD
    while argv:
        a = argv.pop(0)
        if a == "--harness" and argv:
            exe = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--root" and argv:
            root = pathlib.Path(argv.pop(0)).resolve()
        else:
            print(__doc__)
            return 2
    if not (DOSDATA / "CIV.EXE").exists():
        print("ext_slots.py: build\\dosdata\\CIV.EXE missing")
        return 2
    if not exe.is_file():
        print("ext_slots.py: %s missing" % exe)
        return 2
    work = root / "slots"
    work.mkdir(parents=True, exist_ok=True)
    inputs = {"dos": load_input(work, "dos"), "win": load_input(work, "win")}
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res = {r[0]: r for r in ex.map(lambda kv: execute(exe, root, variant, kv[0], kv[1], inputs), RUNS.items())}
    failed = 0
    n = 0

    def report(ok, text):
        nonlocal failed, n
        n += 1
        print(("PASS " if ok else "FAIL ") + text)
        if not ok:
            failed += 1

    for name, spec in RUNS.items():
        _n, _run, out, rc, console = res[name]
        got = [l.strip() for l in console.splitlines() if l.startswith("[slot screen]")]
        nfile = len([l for l in console.splitlines() if l.startswith("[file dialog]") and "overwrite" not in l])
        ok = got == spec[4] and nfile == FILE_LINES.get(name, 0)
        report(ok, "%s: the slot screens %s; file dialog answers used %d (exit %d)" % (
            name, "; ".join(got) or "(none)", nfile, rc))
        if name == "l-dos-switch":
            pl = (out / "profiles.log").read_text(encoding="utf-8").splitlines() \
                if (out / "profiles.log").is_file() else []
            sw = [l for l in pl if l.startswith("switch ") and l.endswith(" from dos to windows")]
            report(len(sw) == 1 and any(l.startswith("end ") and " refused 0 " in l for l in pl),
                   "%s: profiles.log: one switch from dos to windows on the slot screen, refused 0" % name)
        absent = ABSENT.get(name)
        if absent:
            report(not any((out / (s + ".snap")).is_file() for s in absent),
                   "%s: no %s (the dialog cancelled)" % (name, ", ".join(absent)))
    for a_name, b_name, saved, snaps in PAIRS:
        _a, a_run, a_out, a_rc, _c = res[a_name]
        _b, b_run, b_out, b_rc, _d = res[b_name]
        a = ext_adapt.trace(a_out)
        b = ext_adapt.trace(b_out)
        if a is None or b is None:
            report(False, "%s / %s: run.log, events.log or coreinput.log missing (exit %d, %d)" % (
                a_name, b_name, a_rc, b_rc))
            continue
        diff = ext_adapt.first_difference(a, b)
        hosted = RUNS[a_name][0] != "script"     # load-save.script posts to the core directly: no coreinput.log
        report(diff is None and a_rc == b_rc and (len(a["coreinput"]) > 0) == hosted,
               "%s equals %s (coreinput %d, frames %d, snapshot/result %d, events %d; exit %d)%s" % (
                   a_name, b_name, len(a["coreinput"]), len(a["frames"]), len(a["state"]), len(a["events"]), a_rc,
                   "" if diff is None else ": first difference " + diff))
        missing = [s for s in snaps for o in (a_out, b_out) if not (o / (s + ".snap")).is_file()]
        report(not missing, "%s, %s: both reached %s%s" % (a_name, b_name, ", ".join(snaps),
                                                        "; missing " + " ".join(missing) if missing else ""))
        for f in saved:
            x, y = a_run / f, b_run / f
            same = x.is_file() and y.is_file() and x.read_bytes() == y.read_bytes()
            report(same, "%s, %s: %s %s" % (a_name, b_name, f, "equal (%d bytes)" % x.stat().st_size if same
                                             else "missing or different"))
    print("EXT_SLOTS_OK" if failed == 0 else "EXT_SLOTS_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
