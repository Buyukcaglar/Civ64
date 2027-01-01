"""ext_tld.py - extension TLD (docs/ext-TLD-record.md; the user's report of 2026-10-16, "Windows mode, Load a Saved
Game has adverse effect on the title menu."): the game's current picture behind the host's file dialog.  After the
title menu's Load a Saved Game the game closes the menu, erases its area and redraws the title picture (11E0:0740 ..
11E0:07D7, RedrawSequenceWindow), then asks GetOpenFileName (1130:0107): w16 had presented only the erase's first
part (the forced present of SetGodPaletteFromHandle: the menu area black inside a light-gray L of its frame) when the
host's dialog blocked the game thread.  Since TLD commdlg.c shows the pending output first (w16_present_view: the
presentation only; no present: the frame trace, the counts and the throttle unchanged), as the original's screen.

    C:/Python314/python -B ext_tld.py [Checked|Release] [--harness EXE] [--root DIR]

--harness: the civ_harness.exe (default build\\x64\\VARIANT\\civ_harness.exe); --root: the folder of the runs' data
folders, outputs and input files (default build: build\\run\\tld-NAME, build\\harness\\VARIANT\\tld\\NAME,
build\\harness\\VARIANT\\tld; there also w-quiz's script and QUIZ.SAV).  Reads build\\gamedata, build\\dosdata,
build\\cache\\oob-allowlist.txt and tests\\harness\\load-save.script only.

The runs (--presented 1; the headless host's console line at each file dialog
`[chooser] open|save virtual_us US profile P shown N SHA windows_frame current|STALE|none`).  The title's Load as
ext_slots.py's (ext_adapt.py's D5f title path in host form, 30,000 ms, checkpoints title-choice, after-load 10F8:02AF):
  w-cancel     the Windows graphics (4:3), the title's L and Return, the dialog cancelled
  w-square     as w-cancel with --aspect square
  w-load       as w-cancel with the answer CAE3540B.SAV
  d-switch     the DOS graphics, the profile chord on DOS's slot screen, the answer CAE3540B.SAV (ext_slots.py's
               l-dos-switch: the Windows graphics and their file dialog for the same GetOpenFileName)
  d-escape     the DOS graphics, Escape on the slot screen (no host dialog)
and gate3b's S2 (load-save.script in core form, 75,000 ms, its checkpoints):
  w-save       the Windows graphics, the Load and the two in-game Save Game dialogs answered CAE3540B.SAV,
               CIVIL0.SAV, CIVIL1.SAV
and scenarios.py's quiz (QUIZ.SAV: CAE3540B.SAV at gameTurn 49; load-save.script to 51,000 ms, then Enter at 54,000,
57,000 and 60,000 ms; 66,000 ms):
  w-quiz       the Windows graphics: turn 50 begins with the quiz (MenuZ 149), answered twice, then Auto Save's dialog
               (GetSaveFileName at 60,000 ms) right after the quiz box closed
Checks: in w-cancel the title menu as first shown (M: the show before the L key) and the title picture shown just
before it (P: the picture without the menu); at the title's dialog of w-cancel, w-square, w-load, d-switch and w-save
the shown Windows frame is current (the virtual screen's RGB) and is P, the menu's whole area redrawn (the original's
screen); after w-cancel's Cancel the first show unlike P is M (the menu whole, the original's selection Start a New
Game: 11E0:067A); w-square's show lines equal w-cancel's; w-load, d-switch and w-save reach after-load; at w-save's
two Save Game dialogs the shown frame is current with nothing pending (the only core show sharing its core frame
number, the title's, is the shown pending output); at w-quiz's three dialogs the shown frame is current, at Auto
Save's after the quiz the shown pending output (before TLD the closed quiz box stayed behind that dialog);
d-escape shows its slot screen, no host dialog and no core show (the DOS graphics show through their ticks).
Prints one line per check and EXT_TLD_OK or EXT_TLD_FAILED=n.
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
import saveedit    # noqa: E402
import scenarios   # noqa: E402

DOSDATA = BUILD / "dosdata"
LOAD_MS = 30000
SAVE_MS = 75000
LOAD_CP = ["--checkpoint", "title-choice=11E0:0735", "--checkpoint", "after-load=10F8:02AF"]
SAVE_CP = ["--checkpoint", "after-load=10F8:02AF", "--checkpoint", "before-save=10F8:0370",
           "--checkpoint", "turn=1088:000F"]
KEY_US = 24500000            # ext_adapt.D_LOAD_W: the title menu's L at 24,500 ms, Return at 25,000 ms
ANSWER = ["--file-answer", "CAE3540B.SAV"]
# name: (form, graphics, harness options)
RUNS = {
    "w-cancel": ("win", "windows", []),
    "w-square": ("win", "windows", ["--aspect", "square"]),
    "w-load": ("win", "windows", ANSWER),
    "d-switch": ("dos", "dos", ["--slot-input", "switch"] + ANSWER),
    "d-escape": ("dos", "dos", ["--slot-input", "escape"]),
    "w-save": ("script", "windows", ANSWER + ["--file-answer", "CIVIL0.SAV", "--file-answer", "CIVIL1.SAV"]),
    "w-quiz": ("quiz", "windows", ["--file-answer", "QUIZ.SAV", "--file-answer", "SAVE1.SAV",
                                   "--file-answer", "SAVE2.SAV"]),
}
QUIZ_MS = 66000              # scenarios.py sc_quiz
QUIZ_SAVE_US = 60000000      # Auto Save's dialog: the third Enter (60,000 ms) ends the quiz


def execute(exe, root, variant, name, inputs):
    form, graphics, opts = RUNS[name]
    run = root / "run" / ("tld-" + name)
    out = root / "harness" / variant / "tld" / name
    for d in (run, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    run.parent.mkdir(parents=True, exist_ok=True)
    args = [str(exe), "--gamedata", str(BUILD / "gamedata"), "--run", str(run), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(SAVE_MS if form == "script" else QUIZ_MS if form == "quiz" else LOAD_MS),
            "--oob-allowlist", str(BUILD / "cache" / "oob-allowlist.txt"),
            "--dos-data", str(DOSDATA), "--graphics", graphics, "--presented", "1"]
    if form == "script":
        args += ["--script", str(PORT / "tests" / "harness" / "load-save.script")] + SAVE_CP
    elif form == "quiz":
        args += ["--script", str(inputs["quiz"][0]), "--seed-file", "%s=QUIZ.SAV" % inputs["quiz"][1]]
    else:
        args += ["--host-input", str(inputs[form])] + LOAD_CP
    args += opts
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    console = p.stdout + p.stderr
    (out.parent / (name + ".console.txt")).write_text(console, encoding="utf-8")
    return name, out, p.returncode, console


def shows(out):
    """presented.log's show lines: [(index, kind, virtual_us, sha, line, core frame number or None)]"""
    path = out / "presented.log"
    rows = []
    if not path.is_file():
        return rows
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        w = line.split()
        if len(w) < 6 or w[0] != "presented" or "sha256" not in w:
            continue
        rows.append((int(w[1]), w[2], int(w[w.index("virtual_us") + 1]), w[w.index("sha256") + 1], line,
                     int(w[3]) if w[2] == "core_frame" else None))
    return rows


def chooser(console):
    """the [chooser] lines: [{"save", "us", "profile", "shown", "sha", "frame"}]"""
    rows = []
    for line in console.splitlines():
        w = line.split()
        if len(w) == 11 and w[0] == "[chooser]":
            rows.append({"save": w[1] == "save", "us": int(w[3]), "profile": w[5], "shown": int(w[7]),
                         "sha": w[8], "frame": w[10]})
    return rows


def describe(ch):
    return "; ".join("%s %s shown %d %s windows_frame %s" % ("save" if x["save"] else "open", x["profile"],
                                                             x["shown"], x["sha"][:16], x["frame"])
                     for x in ch) or "no [chooser] line"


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
        print("ext_tld.py: build\\dosdata\\CIV.EXE missing")
        return 2
    if not exe.is_file():
        print("ext_tld.py: %s missing" % exe)
        return 2
    work = root / "harness" / variant / "tld"
    work.mkdir(parents=True, exist_ok=True)
    inputs = {}
    for form, lines in (("dos", ext_adapt.D_LOAD), ("win", ext_adapt.D_LOAD_W)):
        inputs[form] = work / ("load-%s.hostinput" % form)
        ext_adapt.d_write(inputs[form], lines, "Load in %s form" % form)
    quiz, _ms = scenarios.sc_quiz()
    inputs["quiz"] = (work / "quiz.script", work / "QUIZ.SAV")
    quiz.write(str(inputs["quiz"][0]))
    saveedit.edit(scenarios.SAVE, inputs["quiz"][1], scenarios.EDITS["QUIZ.SAV"])
    with concurrent.futures.ThreadPoolExecutor(max_workers=7) as ex:
        res = {r[0]: r for r in ex.map(lambda n: execute(exe, root, variant, n, inputs), RUNS)}
    failed = 0

    def report(ok, text):
        nonlocal failed
        print(("PASS " if ok else "FAIL ") + text)
        if not ok:
            failed += 1

    def snap(name, s):
        return (res[name][1] / (s + ".snap")).is_file()

    # M and P from w-cancel's shows
    sw = shows(res["w-cancel"][1])
    before = [r for r in sw if r[2] < KEY_US]
    m_sha = before[-1][3] if before else None
    first_m = next((i for i, r in enumerate(sw) if r[3] == m_sha), None)
    p_sha = sw[first_m - 1][3] if first_m else None
    report(m_sha is not None and p_sha is not None and p_sha != m_sha and sw[first_m - 1][1] == "core_frame",
           "w-cancel: the title menu as first shown M %s (show %s) and the picture shown before it P %s" % (
               (m_sha or "-")[:16], sw[first_m][0] if first_m is not None else "-", (p_sha or "-")[:16]))
    for name in ("w-cancel", "w-square", "w-load", "d-switch", "w-save", "w-quiz"):
        _n, out, rc, console = res[name]
        ch = chooser(console)
        c = ch[0] if len(ch) == (3 if name in ("w-save", "w-quiz") else 1) else None
        report(c is not None and not c["save"] and c["profile"] == "windows" and c["frame"] == "current" and
               c["sha"] == p_sha,
               "%s: at the title's file dialog the Windows frame is current and shown, the title picture P with the "
               "menu's area redrawn (%s; exit %d)" % (name, describe(ch[:1]), rc))
        s = shows(out)
        bad = [r[0] for r in s if "relation MISMATCH" in r[4]]
        report(not bad, "%s: every core show the virtual screen's RGB (relation mismatches %d)" % (name, len(bad)))
    # after Cancel
    ch = chooser(res["w-cancel"][3])
    after = None
    if len(ch) == 1:
        after = next((r for r in sw if r[0] > ch[0]["shown"] and r[3] != p_sha), None)
    report(after is not None and after[3] == m_sha and not snap("w-cancel", "after-load") and
           snap("w-cancel", "title-choice"),
           "w-cancel: after Cancel the first show unlike P is the title menu M, whole, Start a New Game selected "
           "(show %s %s); no after-load" % (after[0] if after else "-", after[3][:16] if after else "-"))
    sq = [r[1:4] for r in shows(res["w-square"][1])]
    report(sq == [r[1:4] for r in sw] and len(sq) > 0,
           "w-square: the show lines (kind, virtual time, frame) equal w-cancel's (%d)" % len(sq))
    for name in ("w-load", "d-switch"):
        report(snap(name, "title-choice") and snap(name, "after-load"),
               "%s: reached title-choice and after-load (exit %d)" % (name, res[name][2]))
    # the in-game Save Game dialogs: current, nothing pending (one core frame number shown twice: the title's)
    _n, out, rc, console = res["w-save"]
    ch = chooser(console)
    s = shows(out)
    nums = [r[5] for r in s if r[5] is not None]
    twice = sorted(set(n for n in nums if nums.count(n) > 1))
    title = [r[5] for r in s if ch and r[0] == ch[0]["shown"]]
    report(len(ch) == 3 and [x["save"] for x in ch] == [False, True, True] and
           all(x["frame"] == "current" and x["profile"] == "windows" for x in ch) and twice == title and
           all(snap("w-save", n) for n in ("after-load", "before-save", "turn")),
           "w-save: the Load and two Save Game dialogs over the current frame (%s); core frame numbers shown twice "
           "%s (the title's %s); after-load, before-save, turn reached (exit %d)" % (
               describe(ch), twice or "none", title or "-", rc))
    # Auto Save's dialog right after the quiz box closed: the shown frame the pending output
    _n, out, rc, console = res["w-quiz"]
    ch = chooser(console)
    s = shows(out)
    nums = [r[5] for r in s if r[5] is not None]
    twice = sorted(set(n for n in nums if nums.count(n) > 1))
    flushed = [r[5] for x in ch for r in s if r[0] == x["shown"] and nums.count(r[5]) > 1]
    report(len(ch) == 3 and [x["save"] for x in ch] == [False, True, True] and
           all(x["frame"] == "current" and x["profile"] == "windows" for x in ch) and
           ch[2]["us"] >= QUIZ_SAVE_US and flushed == twice and len(twice) == 2,
           "w-quiz: Auto Save's dialog after the quiz over the current frame (%s); the pending output shown at the "
           "title's and Auto Save's dialogs (core frame numbers shown twice %s, at the dialogs %s; exit %d)" % (
               describe(ch), twice or "none", flushed or "-", rc))
    _n, out, rc, console = res["d-escape"]
    slots = [l.strip() for l in console.splitlines() if l.startswith("[slot screen]")]
    cores = [r for r in shows(out) if r[1] == "core_frame"]
    report(slots == ["[slot screen] open: shown", "[slot screen] open: cancelled"] and not chooser(console) and
           not cores and snap("d-escape", "title-choice") and not snap("d-escape", "after-load"),
           "d-escape: the slot screen (%s), no host dialog, no core show (%d), no after-load (exit %d)" % (
               "; ".join(slots) or "none", len(cores), rc))
    print("EXT_TLD_OK" if failed == 0 else "EXT_TLD_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
