"""ext_p0.py - the extension's 7.3 P0 runner (claude/port/docs/verify/ext-d1-draft-A.md 13.1; extension
D3): the base trace of every scenario does not depend on the presentation.

    C:/Python314/python -B ext_p0.py [Checked|CheckedNoObs] [--vars V0,V1,...] [--only NAME,...] [-j N]
                                     [--g1] [--exe HARNESS] [--root DIR] [--port DIR]

Runs (13.1): every row of scenarios.py's SCENARIOS (its own builders, scripts, options and edited
saves; the edited saves are written to build/p0/saves) and gate3b's S2, S2b, S2c and S3 (its rows,
as run-scenario.cmd runs them).  S1 is the `start` scenario.  Run ids p0-<var>-<name> (build/run),
outputs build/harness/<variant>/p0/<var>/<name>; p4 and gate3b outputs are not touched.  The frame
dumps of scenarios.py and run-scenario.cmd (--dump-frames) are left out: they write files only.
Runs that read an earlier run's file (fame-reload: retire's FAMEHALL.CIV; s2c: s2b's CAE3540B.SAV)
read their own variation's run and go in a second wave.

Variations (Checked; every DOS variation with --dos-data build\\dosdata, RV1-5):
  V0  none (the reference; where a run is in ext-g1-baseline.txt it must also equal that, with
      the user-decided amendments of ext-g1-amend.txt applied as ext_g1.py check applies them)
  V1  --dos-data build\\dosdata --graphics dos
  V2  --dos-data build\\dosdata --switch-every 997
  V3  script commands every 1,499 ms cycling `policy fit sharp 4:3`, `policy integer`,
      `hostsize 1024x768`, `hostsize 1920x1080`, `hostsize 641x481`, `hostsize 800x600` (no run uses
      --game-screen view)
  V4  (extension M, ext-d1-draft-D.md 16.4) --host-size 1920x1440 and script commands every 1,301 ms
      cycling `zoom +1`, `zoom -1`, `zoom reset`, `zoom 0` (the Windows profile; the map layer drawn
      after the scaler)
  V4d (extension D6d, 16.4 from D6) V4 with --dos-data build\\dosdata --switch-every 997: the zoom in both
      profiles, switched (one variation for the DOS profile and the switching: the DOS layer is drawn half the
      time, every switch redraws the layer of the other profile)
  V6  --dos-data build\\dosdata --game-screen view --switch-every 997, on s3 and orders (at the
      default 640x480 view the game screen stays 640x480: equal to V0)
  V6w (extra) --host-size 1920x1080 --game-screen view with --dos-data build\\dosdata --switch-every
      997, against its own Windows-only reference V6r (the same without the DOS options): the game
      screen at a real game-screen size does not depend on the profile
  V7  (D3b2) --dos-data build\\dosdata and --host-input with the player's chords in host form (the 7.8
      mode, draft A 12.4): from 1,009 ms on, every 1,009 ms up to the watchdog, Ctrl+Shift+Backspace
      and Alt+Enter in turn (lines 10 ms apart, with a Backspace auto-repeat), through the arrival
      stage; the run's input syncs take host input through the filter stage (W16_TIMING_SCRIPT)
  V8  (extension BS3, docs/verify/BRIEF-bs.md 5.2 test 7) --dos-data build\\dosdata --birth-sync 1, the
      Windows profile visible, on the runs through Birth (birth, new, earth, custom, settlers: its whole
      length, its skip, EARTH, Customize, play after it): the Birth synchronisation does not change the core
  V8s (BS3) V8 with --switch-every 997
  V9  (extension WL, docs/ext-WL-record.md) --windowless 1 --host-size 1280x960: the windowless canvas from the
      start (the Windows profile), on every run (the canvas shows in play only)
  V9d (WL) V9 with --dos-data build\\dosdata --switch-every 997, on the play runs (V9P_RUNS)
  V9t (WL) --host-size 1920x1440 and script commands every 1,103 ms cycling `windowless on`, `zoom +1`,
      `windowless off`, `zoom reset` (the map layer on the canvas and the change both ways), on the play runs
CheckedNoObs (V5): the V0 options on the CheckedNoObs build, against the Checked V0 outputs of the
preceding `test.cmd checked` and against the baseline; and the CIV_OBSERVER=0 refusal of the zoom
(draft D 16.4): `--zoom +1` and a script's `zoom` command exit 2 naming the build; extension WL: so do
`--windowless 1` and a script's `windowless` command.

Compared for each run with its reference: run.log's `frame ` lines, `snapshot ` lines and `result `
line, the whole events.log and the exit status; the first differing line is printed.  Switch
assertions from profiles.log (RV1-5): V1 registered windows,dos, start profile dos, refused 0; V2, V6
V6w and V8s refused 0, replaced 0, switches >= 1 and switches + pending == requests; V4 no `zoom
refused` line in presented.log (and over all V4 runs, the layer drawn in at least one show); V4d as V2 and V4
(and over all V4d runs, the layer drawn in at least one show of each profile: presented.log `profile dos` and
`profile windows` lines with the zoom fields); V7 refused 0,
replaced 0, switches >= 1, switches + pending + withdrawn == requests, and in hostinput.log every
chord line put no event into the ring (`events 0`) and the profile commands equal requests +
withdrawn (each chord made one request or withdrew one); V8 and V8s: presentation-diag.log's `bs enabled
1 ... fails 0` line (the view never failed); V9, V9d and V9t (extension WL): presented.log's `wl shows S
pauses P arranges A mismatches 0` line and no show line with ` wl MISMATCH` (every shown canvas equals its
definition from the frame and the scene, wl.h pwl_check), V9d also V2's switch assertions, V9t also no `zoom
refused` line; over each variation's runs, the canvas shown in at least one run (V9t: with the map layer on it, a
show line with both the zoom and the wl fields).  The reference's
exit status is read from its <name>.exit file (written beside its output).  Presentation outputs are
not compared.  Prints one line per run and P0_OK or P0_FAILED=n.  Only claude/port/build is written.
Extension D5f (docs/verify/BRIEF-d5.md decision 7): six more runs, d5-goback, d5-tribe, d5-custom-cancel,
d5-custom-help, d5-load-cancel and d5-fame-new (d5_runs(): Go Back on the competition page, the Custom tribe
and its name pages, Customize World's Cancel, its help request, a cancelled Load, a new game after the Hall
of Fame), in V0, V1, V2 and V5 only; they are not in ext-g1-baseline.txt (G-1's 77 runs unchanged) and
runs() does not list them (ext_frames, ext_mirror and ext_zoom unchanged).  Decision 8, on V1 and V2:
presentation-diag.log's `pdos_rows` line (each counted unexplained, w_over_n, font_unmapped and, since
extension D6b, colour_nearest and prov_unknown event attributed to the scene row on top of the stack) has no
count for a D4, D5 or D6 row (GATE_ROWS) beyond ROW_ALLOW's recorded ones.  The scripts are core-form input, so
d5-goback and d5-custom-cancel reach the core's Go Back and Cancel buttons although the DOS view draws no such
row (the user direction of 2026-10-16: those choices are Windows-only there).  Extension D6g (BRIEF-d6.md
D6g): GATE_ROWS gains D6's rows (D6_ROWS: the play windows, the palette cycling, the menu bar, the play rows
132..140, the boxes that D6f places on the A canvas and the menu rows of play).
Extension D7o (BRIEF-d7.md D7o; decision 12; its `--g1` hunk, copied by unit D7g2 for rows 115 and 126..128):
g1_runs(), one run of each G-1 run that reaches a D7 key the scenarios miss (G1_RUNS: p4tests.py's p49-c2 and eight
of its findings scenarios with their edited saves and scripts, uninit.py's soaks S4 and S5), with --g1 only (D7o's
full runs; decision 13: test.cmd leaves them out), in V0 and V1 only (G1_VARS); V0 equals the G-1 baseline where the
run is in it (the p49 runs; the soaks are compared with uninit.py's runs by ext_mirror.py), V1 equals V0; they are not
in runs() (ext_frames, ext_mirror and ext_zoom unchanged).
Extension D7o (BRIEF-d7.md D7o; decisions 8 and 16; decision 12's `--g1` in the paragraph above): GATE_ROWS gains
D7's rows (D7_ROWS: every other row of DOS-PROFILE.md 1.1..1.5 but the class W rows W_ROWS, so every N, R and A row
is a gate row).  Decision 16 (7.10 reach), when V1 runs without --only: features.py --scenes --require-all over every
V1 output (features-V1.txt beside them): every FEATURES row reached in the DOS profile, the frame at its reaching event
the DOS form or class W (scenes.log).
--exe, --root and --port (private runs): the harness, the directory that receives the runs, outputs, saves
and scripts (default build), the port whose build/gamedata, build/dosdata and build/cache are read.
"""
import concurrent.futures
import hashlib
import os
import pathlib
import shutil
import subprocess
import sys
import threading
import time
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
sys.path.insert(0, str(HERE))
import ext_g1      # noqa: E402
import gate3b      # noqa: E402
import saveedit    # noqa: E402
import scenarios   # noqa: E402
from scriptgen import Script   # noqa: E402

IN = BUILD                            # build/gamedata, build/dosdata, build/cache are read here (--port)
OUT = BUILD                           # runs, outputs, saves and scripts go here (--root)
EXE = None                            # the harness (--exe; default build/x64/<variant>/civ_harness.exe)
DOSDATA = IN / "dosdata"
P0 = OUT / "p0"
SAVES = P0 / "saves"
SCRIPTS = P0 / "scripts"
BASELINE = HERE / "ext-g1-baseline.txt"
AMENDED = set()                       # baseline runs with an ext-g1-amend.txt line (baseline())
V3_CMDS = ["policy fit sharp 4:3", "policy integer", "hostsize 1024x768", "hostsize 1920x1080",
           "hostsize 641x481", "hostsize 800x600"]
V3_EVERY = 1499
V4_CMDS = ["zoom +1", "zoom -1", "zoom reset", "zoom 0"]
V4_EVERY = 1301
V9_CMDS = ["windowless on", "zoom +1", "windowless off", "zoom reset"]   # extension WL: V9t
V9_EVERY = 1103
V7_EVERY = 1009
V7_CHORDS = (["hkey down 11 1D ctrl", "hkey down 10 2A ctrl shift", "hkey down 08 0E ctrl shift ch 7F",
              "hkey down 08 0E ctrl shift repeat ch 7F", "hkey up 08 0E", "hkey up 10 2A",
              "hkey up 11 1D"],
             ["hkey down 12 38 alt", "hkey down 0D 1C alt ch 0D", "hkey up 0D 1C", "hkey up 12 38"])
PRES = ["--presented", "1"]           # presented.log: evidence of the shows, never compared


def var_opts():
    """the variations' options (DOSDATA as set)"""
    dos = ["--dos-data", str(DOSDATA)]
    return {
        "V0": [], "V1": dos + ["--graphics", "dos"] + PRES, "V2": dos + ["--switch-every", "997"] + PRES,
        "V3": PRES, "V4": ["--host-size", "1920x1440"] + PRES, "V5": [],
        "V4d": dos + ["--host-size", "1920x1440", "--switch-every", "997"] + PRES,   # extension D6d
        "V6": dos + ["--game-screen", "view", "--switch-every", "997"] + PRES,
        "V6r": ["--host-size", "1920x1080", "--game-screen", "view"],
        "V6w": ["--host-size", "1920x1080", "--game-screen", "view"] + dos + ["--switch-every", "997"] +
               PRES,
        "V7": dos + PRES,
        "V8": dos + ["--birth-sync", "1"] + PRES,                              # extension BS3
        "V8s": dos + ["--birth-sync", "1", "--switch-every", "997"] + PRES,
        "V9": ["--windowless", "1", "--host-size", "1280x960"] + PRES,          # extension WL
        "V9d": dos + ["--windowless", "1", "--host-size", "1280x960", "--switch-every", "997"] + PRES,
        "V9t": ["--host-size", "1920x1440"] + PRES,
    }


VAR_OPTS = var_opts()
V6_RUNS = ("s3", "orders")
V8_RUNS = ("birth", "new", "earth", "custom", "settlers")     # extension BS3: the runs through Birth
V9P_RUNS = ("load", "orders", "settlers", "city", "revolution", "arrival", "s3")   # extension WL: play runs
SECOND_WAVE = ("fame-reload", "s2c")
D5_VARS = ("V0", "V1", "V2", "V5")         # extension D5f: the variations of decision 7's runs
# extension D5f (decision 8): the scene rows of D4 and D5 (DOS-PROFILE.md 1.2: the intro, the title and its
# branches, Birth, dialogs 139, 143, 144, 148 and 151, the Hall of Fame at the end of a game, the help note)
# extension D6g (BRIEF-d6.md D6g; decision 8 of BRIEF-d5): D6's rows (DOS-PROFILE.md section 1): the map,
# world-map and status windows (96), the palette cycling (107), the menu bar (121), the play rows 132..140, the
# boxes D6f places on the A canvas (decision 1, ruling 1: the MenuZ boxes of dialogs 136 and 145, rows 14 and 22;
# the message boxes, 94 and 141) and the menu rows of play (30, 31, 33..66); the scene-specific boxes and the
# menus' screens (12, 13, 15, 17, 18, 32, 67..93) are D7's
D6_ROWS = (14, 22, 30, 31, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55,
           56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 94, 96, 107, 121, 132, 133, 134, 135, 136, 137, 138, 139, 140,
           141)
GATE_ROWS = (1, 2, 3, 4, 5, 6, 7, 8, 9, 16, 20, 21, 25, 27, 105, 116) + D6_ROWS
# extension D7o (BRIEF-d7.md D7o: "the counters 0 for every D7 row"): every other scene row of DOS-PROFILE.md
# 1.1..1.5 except the class W rows that are not D6's (W_ROWS: shown in the Windows form, the DOS rules' counters do not
# apply to them; D6's W rows 94 and 141 stay gate rows), so every N, R and A row is a gate row
W_ROWS = (10, 28, 95, 108, 125, 131)
D7_ROWS = tuple(r for r in range(1, 142) if r not in GATE_ROWS and r not in W_ROWS)
GATE_ROWS = GATE_ROWS + D7_ROWS
# extension D7o (decision 12): the G-1 runs that reach a D7 key the scenarios miss (the probe logs of the G-1 runs
# under build/harness/game against ext_p0's V0 outputs, 2026-10-18: ShowHistorianReport, the capture, disorder
# animations, SetGovernment, DiplomatEntersCity, TransferCityByRevolt, ProcessCityDisaster, StartCivilWar,
# HumanPlaceSpaceshipPart, LaunchSpaceship, ShowCivilizationDestroyed, WaitTicksOrInput), each in V0 and V1
G1_RUNS = ("p49-c2", "p49-find-capture", "p49-find-civilwar", "p49-find-diplomat", "p49-find-mercenary",
           "p49-find-riot", "p49-find-sabotage", "p49-find-space", "p49-find-unrest", "uninit-s4", "uninit-s5")
G1_VARS = ("V0", "V1")
WITH_G1 = False                       # --g1: decision 12's runs (D7o's full runs; test.cmd leaves them out, decision 13)
# uninit.py's soaks: run id, script, virtual ms, options (ext_mirror.py's SOAKS)
G1_SOAKS = {"uninit-s4": ("soak.script", 1500000, ["--file-answer", "CAE3540B.SAV"]),
            "uninit-s5": ("soak-new.script", 3000000, [])}
# (row, counter) -> (the reason a count is recorded instead of 0, the runs it covers or None: every run;
# extension D6g)
ROW_ALLOW = {
    # extension D7d: (14, "unexplained") in the run `city` removed: the city screen's owner `city`
    # (present/dos/pdos_scn_city.c) takes the city window's fills under dialog 136's box
}
# unit CY (claude/port/docs/ext-CY-record.md): test.cmd's parallel runner (tests/harness/testpar.py)
# sets CIV_TESTPAR=1 and may run ext_p0, ext_frames, ext_mirror and ext_zoom at the same time; all
# four write build/p0/scripts (runs()) and three build/p0/saves (edited_saves()) at their start,
# while the harness runs of the others read those files.  With CIV_TESTPAR=1 a file is written only
# when its bytes change, and then through a new file renamed over the old one, never truncated in
# place; the bytes are the same as Script.write's and saveedit.edit's.  Without it (test.cmd serial,
# a run by hand) the files are written as before.
CONCURRENT = os.environ.get("CIV_TESTPAR") == "1"


def put_file(path, data):
    """CONCURRENT: `path` holds `data` afterwards; replaced by a rename only when it differs (a
    rename refused while another section's run reads the file is retried after reading it again)"""
    path = pathlib.Path(path)
    for _attempt in range(100):
        try:
            if path.read_bytes() == data:
                return
        except FileNotFoundError:
            pass
        tmp = path.with_name("%s.%d-%d.tmp" % (path.name, os.getpid(), threading.get_ident()))
        tmp.write_bytes(data)
        try:
            os.replace(tmp, path)
            return
        except PermissionError:
            tmp.unlink()
            time.sleep(0.05)
    raise SystemExit("ext_p0.py: %s could not be replaced" % path)


def write_script(script, path):
    """Script.write(path), or (CONCURRENT) put_file with the same bytes"""
    if CONCURRENT:
        put_file(path, ("\n".join(script.lines) + "\n").encode("utf-8"))
    else:
        script.write(str(path))


class Run:
    """one scenario: its harness arguments without the run id, the outputs and the variation"""

    def __init__(self, name, script, ms, extra, marks, kind):
        self.name = name
        self.script = script
        self.ms = ms
        self.extra = extra
        self.marks = marks
        self.kind = kind          # "scenario" (scenarios.py) or "gate3b"

    def baseline_key(self):
        if self.kind in ("g1", "g1soak"):           # extension D7o: G-1's own run ids
            return "game/" + self.name if self.kind == "g1" else None
        return ("game/p4-" + self.name) if self.kind == "scenario" else ("game/gate3b-" + self.name)


def edited_saves():
    """scenarios.py's edited saves, written to build/p0/saves (each decodes back to its image)"""
    SAVES.mkdir(parents=True, exist_ok=True)
    for name, changes in scenarios.EDITS.items():
        if CONCURRENT:
            tmp = SAVES / ("%s.%d-%d.new" % (name, os.getpid(), threading.get_ident()))
            saveedit.edit(scenarios.SAVE, tmp, changes)
            data = tmp.read_bytes()
            tmp.unlink()
            put_file(SAVES / name, data)
        else:
            saveedit.edit(scenarios.SAVE, SAVES / name, changes)


def runs():
    """the matrix's runs (13.1): SCENARIOS, then gate3b's S2, S2b, S2c, S3"""
    SCRIPTS.mkdir(parents=True, exist_ok=True)
    out = []
    for name, builder, ms, extra, _want, _need in scenarios.SCENARIOS:
        if builder is None:
            path = SCRIPTS / (name + ".script")
            write_script(Script("p0-%s: no input" % name), path)
        elif isinstance(builder, str):
            path = HERE / builder
        else:
            s, ms = builder()
            path = SCRIPTS / (name + ".script")
            write_script(s, path)
        extra = [a.replace(str(scenarios.SAVES), str(SAVES)) for a in extra]
        out.append(Run(name, path, ms, extra, True, "scenario"))
    for runid, script, ms, extra in gate3b.SCENARIOS:
        out.append(Run(runid.replace("gate3b-", ""), HERE / script, ms, list(extra), False, "gate3b"))
    return out


def d5_script(name, header):
    s = Script("p0-%s (extension D5f, BRIEF-d5.md decision 7): %s" % (name, header))
    return s


def d5_runs():
    """extension D5f (decision 7): the coverage runs no scenario has; the click points are the virtual-screen
    points of the core's controls (as ext_adapt.py's Windows-form pairs click them)"""
    SCRIPTS.mkdir(parents=True, exist_ok=True)
    out = []
    # Go Back on the competition page (button 102), then the setup steps
    s = d5_script("d5-goback", "Start a New Game, the Birth skipped, Chieftain, then a click on Go Back\n"
                  "(button 102 of dialog 144's competition page: the difficulty page again), then the setup steps")
    s.char(22000, 0x0D, 0x2004)
    s.enter(24000)
    s.char(26000, 0x0D, "active")
    s.click(28000, 469, 319)
    out.append(("d5-goback", s, scenarios.setup_steps(s, 30000) + 2000))
    # the Custom tribe (item 0 "Custom.") and its tribe name page
    s = d5_script("d5-tribe", "Start a New Game, the Birth skipped, Chieftain, 7 civilizations, a click on\n"
                  "the tribe page's Custom. and Enter, a tribe name (A) and Enter, the leader name as offered,\n"
                  "dialog 151's key")
    s.char(22000, 0x0D, 0x2004)
    s.enter(24000)
    s.char(26000, 0x0D, "active")
    s.char(28000, 0x0D, "active")
    s.click(30000, 368, 140)
    s.char(30500, 0x0D, "active")
    s.char(32500, "A", 0)
    s.char(33000, 0x0D, 0)
    s.char(35500, 0x0D, 0)
    s.enter(38500)
    out.append(("d5-tribe", s, 42000))
    # Customize World's Cancel (button 0x66), then Quit
    s = d5_script("d5-custom-cancel", "Customize World ('c'), a click on dialog 143's Cancel (button 0x66):\n"
                  "the title again, then Quit")
    s.char(22000, "c", 0x2004)
    s.char(22500, 0x0D, 0x2004)
    s.click(25000, 540, 386)
    s.char(28000, "q", "active")
    s.char(28500, 0x0D, "active")
    out.append(("d5-custom-cancel", s, 32000))
    # Customize World's help (the first group's help region 0x326: dialog 135), a choice, Cancel, Quit
    s = d5_script("d5-custom-help", "Customize World ('c'), a click on the first group's help region\n"
                  "(ShowHelpNote: dialog 135), Enter closes it, a click on the first group's item, Cancel, Quit")
    s.char(22000, "c", 0x2004)
    s.char(22500, 0x0D, 0x2004)
    s.click(25000, 418, 120)
    s.enter(27000)
    s.click(29000, 198, 120)
    s.click(31000, 540, 386)
    s.char(34000, "q", "active")
    s.char(34500, 0x0D, "active")
    out.append(("d5-custom-help", s, 38000))
    # a cancelled Load (no --file-answer: the harness's Open dialog is cancelled), then Quit
    s = d5_script("d5-load-cancel", "Load a Saved Game ('l') with no file answer (the Open dialog cancelled):\n"
                  "the title again, then Quit")
    s.char(22000, "l", 0x2004)
    s.char(22500, 0x0D, 0x2004)
    s.char(26000, "q", "active")
    s.char(26500, 0x0D, "active")
    out.append(("d5-load-cancel", s, 30000))
    # a new game after the Hall of Fame
    s = d5_script("d5-fame-new", "View Hall of Fame ('v'), a key, then Start a New Game ('s'), the Birth\n"
                  "skipped, the setup steps")
    s.char(22000, "v", 0x2004)
    s.char(22500, 0x0D, 0x2004)
    s.space(25000)
    s.char(28000, "s", "active")
    s.char(28500, 0x0D, "active")
    s.enter(31000)
    out.append(("d5-fame-new", s, scenarios.setup_steps(s, 33000) + 2000))
    runs_ = []
    for name, s, ms in out:
        path = SCRIPTS / (name + ".script")
        write_script(s, path)
        runs_.append(Run(name, path, ms, [], True, "d5"))
    return runs_


def g1_save(name, edits):
    """extension D7o: an edited copy of build/gamedata's CAE3540B.SAV in build/p0/saves (as edited_saves())"""
    SAVES.mkdir(parents=True, exist_ok=True)
    src = IN / "gamedata" / "CAE3540B.SAV"
    if CONCURRENT:
        tmp = SAVES / ("%s.%d-%d.new" % (name, os.getpid(), threading.get_ident()))
        saveedit.edit(src, tmp, edits)
        data = tmp.read_bytes()
        tmp.unlink()
        put_file(SAVES / name, data)
    else:
        saveedit.edit(src, SAVES / name, edits)


def g1_c2_layout(variant):
    """extension D7o: p4tests.py's c2_layout in this runner's own run (p0-g1-c2-layout): g_spaceshipLayout's records
    from a checkpoint of the running game; None when the run gives none"""
    import p4tests                                  # noqa: E402 (the G-1 scenarios' builders)
    s = Script("p0-g1-c2-layout (extension D7o): Load a Saved Game; g_spaceshipLayout is read from a checkpoint")
    p4tests.load_save(s)
    path = SCRIPTS / "g1-c2-layout.script"
    write_script(s, path)
    out = OUT / "harness" / variant / "p0" / "g1-c2-layout"
    for d in (OUT / "run" / "p0-g1-c2-layout", out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)   # the first run of a fresh --root (the harness makes one level)
    exe = EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    subprocess.run([str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(OUT / "run" / "p0-g1-c2-layout"),
                    "--out", str(out), "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps",
                    "900000000", "--max-virtual-ms", "25000", "--script", str(path),
                    "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
                    "--checkpoint", "layout=10E8:2E7D", "--file-answer", "CAE3540B.SAV"],
                   capture_output=True, text=True, errors="replace")
    snap = out / "layout.snap"
    if not snap.is_file():
        return None
    seg = p4tests.snapshot(snap)[p4tests.va("g_spaceshipLayout") >> 16]
    layout = []
    for k in range(68):
        x, y, c = seg[k * 3], seg[k * 3 + 1], seg[k * 3 + 2]
        if x == 0xFF:
            break
        layout.append((x, y, c))
    return layout


def g1_runs(variant):
    """extension D7o (decision 12): the G-1 runs of G1_RUNS with p4tests.py's and uninit.py's scripts, saves,
    times and options (p4tests.run's, the run directory and output this runner's)"""
    import p4tests                                  # noqa: E402
    SCRIPTS.mkdir(parents=True, exist_ok=True)
    out = []
    find = {row[0]: row for row in p4tests.FIND_SCENARIOS}
    for rid in G1_RUNS:
        if rid in G1_SOAKS:
            script, ms, extra = G1_SOAKS[rid]
            out.append(Run(rid, HERE / script, ms, list(extra), True, "g1soak"))
            continue
        if rid == "p49-c2":
            layout = g1_c2_layout(variant)
            if layout is None:
                continue                            # reported as a missing run below
            name = "C2LAUNCH.SAV"
            g1_save(name, p4tests.c2_edits(layout, None))
            s = Script("%s: %s (P4-9, the C2 bytes): civ 3 completes a spaceship part; the AI launch "
                       "rule reads g_treasury[g_aliveCivsMask]" % (rid, name))
            p4tests.sc_find_turn(s)
            ms = 70000
            extra = ["--seed-file", str(SAVES / name) + "=" + name, "--file-answer", name,
                     "--checkpoint", "c2=1030:28A7"]
        else:
            _rid, name, edits, build, ms, _want, _fx, text = find[rid]
            g1_save(name, edits() if callable(edits) else edits)
            s = Script("%s: %s (P4-9 targeted findings scenario): %s" % (rid, name, text))
            build(s)
            extra = (["--seed-file", str(SAVES / name) + "=" + name, "--file-answer", name] +
                     p4tests.FIND_EXTRA.get(rid, []))
        path = SCRIPTS / ("g1-%s.script" % rid)
        write_script(s, path)
        out.append(Run(rid, path, ms, extra, True, "g1"))
    return out


def row_counts(out):
    """extension D5f (decision 8): presentation-diag.log's `pdos_rows` line -> {(row, counter): n}, or None"""
    path = out / "presentation-diag.log"
    if not path.is_file():
        return None
    line = next((l for l in path.read_text(encoding="utf-8").splitlines() if l.startswith("pdos_rows")), None)
    if line is None:
        return None
    p = line.split()[1:]
    got = {}
    for k in range(0, len(p) - 1, 2):
        row, _dot, counter = p[k][1:].partition(".")
        got[(int(row), counter)] = int(p[k + 1])
    return got


def span_rows():
    """extension D7o: the N rows of their function only (a probe of their own, no dialog template), from the scene
    table (present/dos/pdos_scene_tab.c)"""
    import re
    tab = (PORT / "present" / "dos" / "pdos_scene_tab.c").read_text(encoding="utf-8")
    return {int(m.group(1)) for m in re.finditer(
        r"ROW\( *(\d+), PDOS_N, (\w+), 0x[0-9A-F]+u, \w+, 0x[0-9A-F]+u, \w+, (\d+),", tab)
        if m.group(2) != "PDOS_NO_KEY" and int(m.group(3)) == 0}


SPAN_ROWS = None
SCRIPTED = {}                   # extension D7o: {run outdir name: {(row, counter): n}} of the class below


def scene_counts(out):
    """extension D7o: scenes.log's `count` lines (harness.c) -> {(row, counter): n} attributed as pdos_profile.c's
    diag_row does (the innermost row; row 25 counts for the row below it; while a report runs the innermost row that
    is neither 25 nor 98), except that a count of an N row of its function only that is not ready, with no row 25
    above it (its screen is not open: the ruling's class (a)), is no screen's (row 0); None without scenes.log.
    A w_over_n count whose line shows `in script S host H` with S > 0 and H 0 (a D7d follow-up, row 97) is the cause
    class "scripted w16 input": the window over the N scene was opened by input the scenario's script posted to w16
    after the last clean show, with no host-form line since the previous w_over_n count, so no host input made it
    (tests/test_input.c's D7o I-city vectors: no host input opens the City menu over the DOS city screen); such
    counts go to SCRIPTED[out.name], listed by the report and not counted; any other w_over_n count (host input, or
    no script input) stays counted"""
    global SPAN_ROWS
    SCRIPTED.pop(out.name, None)
    path = out / "scenes.log"
    if not path.is_file():
        return None
    if SPAN_ROWS is None:
        SPAN_ROWS = span_rows()
    got = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        w = line.split()
        if len(w) < 15 or w[0] != "count":
            continue
        stack = [] if w[14] == "-" else [x.split("/") for x in w[14].split(",")]
        rows = [int(x[0]) for x in stack]
        i = len(rows) - 1
        if rows and w[12] == "1":
            while i >= 0 and rows[i] in (25, 98):
                i -= 1
        elif len(rows) >= 2 and rows[-1] == 25:
            i = len(rows) - 2
        row = rows[i] if rows and i >= 0 else 0
        if (row in SPAN_ROWS and stack[i][2] == "0" and not any(int(x[0]) == 25 for x in stack[i + 1:])):
            row = 0                                     # class (a): the row's screen is not open
        if w[1] == "w_over_n" and "in" in w[15:]:
            k = w.index("in", 15)
            if w[k + 1] == "script" and w[k + 3] == "host" and int(w[k + 2]) > 0 and int(w[k + 4]) == 0:
                sc = SCRIPTED.setdefault(out.name, {})
                sc[(row, w[1])] = sc.get((row, w[1]), 0) + int(w[2])
                continue                                # the cause class "scripted w16 input"
        got[(row, w[1])] = got.get((row, w[1]), 0) + int(w[2])
    return got


def row_allowed(row, counter, run):
    """extension D6g: ROW_ALLOW records this count for this run"""
    a = ROW_ALLOW.get((row, counter))
    return a is not None and (a[1] is None or run in a[1])


def row_assertion(out):
    """decision 8: None, or the reason (a gate row with a count ROW_ALLOW does not record); extension D7o: the counts
    attributed from scenes.log when the run wrote one (scene_counts), else presentation-diag.log's `pdos_rows`"""
    got = scene_counts(out)
    if got is None:
        got = row_counts(out)
    if got is None:
        return "no `pdos_rows` line in presentation-diag.log"
    bad = ["r%d.%s %d" % (r, c, n) for (r, c), n in sorted(got.items()) if r in GATE_ROWS and
           not row_allowed(r, c, out.name)]
    return None if not bad else " ".join(bad)


def rid(var, run):
    return "p0-%s-%s" % (var, run.name)


def seeded(var, run, extra):
    """an earlier run's file read from this variation's own run"""
    out = []
    for a in extra:
        a = a.replace(str(BUILD / "run" / "p4-retire"), str(OUT / "run" / ("p0-%s-retire" % var)))
        a = a.replace(str(BUILD / "run" / "gate3b-s2b"), str(OUT / "run" / ("p0-%s-s2b" % var)))
        out.append(a)
    return out


def command_script(run, var, cmds, every):
    """the run's script with the variation's commands appended, every `every` ms up to its watchdog
    (V3: 1,499 ms, V4: 1,301 ms)"""
    lines = pathlib.Path(run.script).read_text(encoding="utf-8").splitlines()
    lines.append("# ext_p0.py %s: presentation commands (not input; draft A 12.1, D 13)" % var)
    t = every
    k = 0
    while t < run.ms:
        lines.append("at %d %s" % (t, cmds[k % len(cmds)]))
        t += every
        k += 1
    path = SCRIPTS / ("%s-%s.script" % (var, run.name))
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return path


def v3_script(run):
    return command_script(run, "V3", V3_CMDS, V3_EVERY)


def v4_script(run, var="V4"):
    return command_script(run, var, V4_CMDS, V4_EVERY)       # extension D6d: V4d's file of its own


def v7_input(run):
    """the run's V7 host input: the chords in turn from 1,009 ms on, every 1,009 ms up to its
    watchdog (draft A 12.4's host forms; the run's own script stays its input)"""
    lines = ["# ext_p0.py V7: the player's chords through the arrival stage (draft A 10.2, 12.4)"]
    t = V7_EVERY
    k = 0
    while t + 10 * len(V7_CHORDS[0]) < run.ms:
        for i, form in enumerate(V7_CHORDS[k % 2]):
            lines.append("at %d %s" % (t + 10 * i, form))
        t += V7_EVERY
        k += 1
    path = SCRIPTS / ("V7-%s.hostinput" % run.name)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return path


def outdir(variant, var, run):
    return OUT / "harness" / variant / "p0" / var / run.name


def execute(variant, var, run):
    """one harness run; returns (var, name, exit status, console text)"""
    r = rid(var, run)
    out = outdir(variant, var, run)
    for d in (OUT / "run" / r, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)
    script = (v3_script(run) if var == "V3" else v4_script(run, var) if var in ("V4", "V4d") else
              command_script(run, "V9t", V9_CMDS, V9_EVERY) if var == "V9t" else run.script)   # extension WL
    exe = EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    args = [str(exe), "--gamedata", str(IN / "gamedata"),
            "--run", str(OUT / "run" / r), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(run.ms), "--script", str(script),
            "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt")]
    if run.marks:
        args += ["--marks", str(HERE / "features.marks")]
    args += seeded(var, run, run.extra) + VAR_OPTS[var]
    if var == "V7":
        args += ["--host-input", str(v7_input(run))]
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (run.name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    (out.parent / (run.name + ".exit")).write_text("%d\n" % p.returncode, encoding="utf-8")
    return var, run.name, p.returncode


def exit_status(out):
    """the recorded exit status of the run whose output is `out`, or None"""
    path = out.parent / (out.name + ".exit")
    try:
        return int(path.read_text(encoding="utf-8").strip())
    except (OSError, ValueError):
        return None


def base_trace(out):
    """run.log's frame, snapshot and result lines and events.log, or None"""
    run_log = out / "run.log"
    ev = out / "events.log"
    if not run_log.is_file() or not ev.is_file():
        return None
    lines = run_log.read_text(encoding="utf-8", errors="replace").splitlines()
    return {"frames": [l for l in lines if l.startswith("frame ")],
            "state": [l for l in lines if l.startswith("snapshot ") or l.startswith("result ")],
            "events": ev.read_text(encoding="utf-8", errors="replace").splitlines()}


def digest(lines):
    h = hashlib.sha256()
    for line in lines:
        h.update(line.rstrip("\r\n").encode("utf-8"))
        h.update(b"\n")
    return h.hexdigest()


def baseline():
    rows = {}
    for line in BASELINE.read_text(encoding="utf-8").splitlines():
        if line.startswith("#") or not line.strip():
            continue
        p = line.split()
        rows[p[0]] = (p[2], p[5], p[7])
    # the amendments of ext-g1-amend.txt (a base-track change the user decided, e.g. RV4 P47-R2,
    # 2026-10-11): the amended hash replaces the baseline's; ext_g1.py check reports bad lines
    amend, _problems = ext_g1.load_amendments()
    for (rel, field), a in amend.items():
        sha = a[0]                     # (sha256, nframes, reason, only, rest): ext_g1.load_amendments
        if rel in rows:
            i = ext_g1.FIELDS.index(field)
            rows[rel] = rows[rel][:i] + (sha,) + rows[rel][i + 1:]
            AMENDED.add(rel)
    return rows


def first_difference(a, b):
    for what in ("frames", "state", "events"):
        x, y = a[what], b[what]
        for i in range(max(len(x), len(y))):
            u = x[i] if i < len(x) else "(none)"
            v = y[i] if i < len(y) else "(none)"
            if u != v:
                return "%s line %d: %s | %s" % (what, i + 1, v[:140], u[:140])
    return None


def profiles(out):
    """profiles.log: (start line words, end line words) or None"""
    path = out / "profiles.log"
    if not path.is_file():
        return None
    lines = path.read_text(encoding="utf-8").splitlines()
    start = next((l.split() for l in lines if l.startswith("start ")), [])
    end = next((l.split() for l in lines if l.startswith("end ")), [])
    return start, end


def end_counts(end):
    """end requests R switches S refused F pending P replaced Q"""
    try:
        return {end[i]: int(end[i + 1]) for i in range(1, len(end) - 1, 2)}
    except (ValueError, IndexError):
        return {}


def switch_assertions(var, out):
    """RV1-5 (13.1): None when they hold, else the reason"""
    pr = profiles(out)
    if pr is None:
        return "no profiles.log"
    start, end = pr
    c = end_counts(end)
    if not c or "refused" not in c:
        return "no end line"
    if var == "V1":
        ok = len(start) >= 7 and start[4] == "dos" and start[6] == "windows,dos" and c["refused"] == 0
        return None if ok else "start %s, end %s" % (" ".join(start), " ".join(end))
    withdrawn = c.get("withdrawn", -1) if var == "V7" else 0
    ok = (c["refused"] == 0 and c.get("switches", 0) >= 1 and c.get("replaced", -1) == 0 and
          c.get("switches", 0) + c.get("pending", 0) + withdrawn == c.get("requests", -1))
    if ok and var == "V7":
        return chord_assertions(out, c)
    return None if ok else "end %s" % " ".join(end)


def bs_assertion(out):
    """V8, V8s (extension BS3): presentation-diag.log's `bs ...` line: enabled, never failed; None or the
    reason"""
    path = out / "presentation-diag.log"
    if not path.is_file():
        return "no presentation-diag.log"
    line = next((l for l in path.read_text(encoding="utf-8").splitlines() if l.startswith("bs enabled ")), None)
    if line is None:
        return "no `bs enabled` line"
    p = line.split()
    ok = len(p) >= 13 and p[2] == "1" and p[11] == "fails" and p[12] == "0"
    return None if ok else line


def chord_assertions(out, c):
    """V7's hostinput.log: no chord line put an event into the ring; one request or withdrawal per
    profile chord"""
    path = out / "hostinput.log"
    if not path.is_file():
        return "no hostinput.log"
    lines = path.read_text(encoding="utf-8").splitlines()
    busy = [l for l in lines if " events 0 " not in l]
    profile = sum(1 for l in lines if l.endswith(" cmd profile"))
    if busy:
        return "a chord line delivered events: %s" % busy[0]
    if not lines or profile != c.get("requests", -1) + c.get("withdrawn", -1):
        return "hostinput.log lines %d, profile commands %d, requests %d, withdrawn %d" % (
            len(lines), profile, c.get("requests", -1), c.get("withdrawn", -1))
    return None


def zoom_shows(out):
    """V4's presented.log: (show lines with the zoom fields, `zoom refused` lines, extension D6d: those shows
    by profile {name: count}), or None"""
    path = out / "presented.log"
    if not path.is_file():
        return None
    lines = path.read_text(encoding="utf-8").splitlines()
    zl = [l.split() for l in lines if l.startswith("presented ") and " zoom " in l]
    shows = len(zl)
    refused = [l for l in lines if l.startswith("zoom refused")]
    by = {}
    for w in zl:
        p = w[w.index("profile") + 1] if "profile" in w[:-1] else "?"
        by[p] = by.get(p, 0) + 1
    return shows, refused, by


def wl_shows(out):
    """extension WL: presented.log -> (canvas shows, ` wl MISMATCH` shows, shows with the zoom and wl fields, the
    `wl shows ...` line's words or None), or None"""
    path = out / "presented.log"
    if not path.is_file():
        return None
    lines = path.read_text(encoding="utf-8").splitlines()
    shows = [l for l in lines if l.startswith("presented ") and " wl " in l]
    bad = [l for l in shows if " wl MISMATCH" in l]
    zoomed = [l for l in shows if " zoom " in l]
    end = next((l.split() for l in lines if l.startswith("wl shows ")), None)
    return len(shows), bad, len(zoomed), end


def wl_assertion(out):
    """extension WL: (None or the reason, canvas shows, shows with the map layer on the canvas)"""
    w = wl_shows(out)
    if w is None:
        return "no presented.log", 0, 0
    shows, bad, zoomed, end = w
    if end is None or len(end) < 9 or end[7] != "mismatches":
        return "no `wl shows` line", shows, zoomed
    if end[8] != "0" or bad:
        return "%s; %s" % (" ".join(end), bad[0] if bad else "-"), shows, zoomed
    return None, shows, zoomed


def refusal_checks(report):
    """the CIV_OBSERVER=0 build refuses the zoom (draft D 16.4): --zoom and the script command exit 2"""
    exe = str(EXE if EXE is not None else hostbin.program(BUILD, "CheckedNoObs", "civ_harness"))
    SCRIPTS.mkdir(parents=True, exist_ok=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)
    script = SCRIPTS / "V5-zoom.script"
    script.write_text("# ext_p0.py: the zoom command on CIV_OBSERVER 0\nat 100 zoom +1\n", encoding="utf-8")
    base = [exe, "--gamedata", str(IN / "gamedata"), "--run", str(OUT / "run" / "p0-V5-zoom"),
            "--out", str(OUT / "harness" / "CheckedNoObs" / "p0" / "V5-zoom"), "--core", "game",
            "--max-virtual-ms", "1000"]
    wl_script = SCRIPTS / "V5-windowless.script"            # extension WL
    wl_script.write_text("# ext_p0.py: the windowless command on CIV_OBSERVER 0\nat 100 windowless on\n",
                         encoding="utf-8")
    for what, extra in (("--zoom +1", ["--zoom", "+1"]), ("the zoom command", ["--script", str(script)]),
                        ("--windowless 1", ["--windowless", "1"]),
                        ("the windowless command", ["--script", str(wl_script)])):
        # a fresh run each time: the script is read after the run directory is prepared, so a refused
        # command leaves that directory behind (as any script error does)
        for d in (OUT / "run" / "p0-V5-zoom", OUT / "harness" / "CheckedNoObs" / "p0" / "V5-zoom"):
            if d.exists():
                shutil.rmtree(d)
        p = subprocess.run(base + extra, capture_output=True, text=True, errors="replace")
        text = (p.stdout + p.stderr).strip().replace("\n", " | ")
        report(p.returncode == 2 and "CIV_OBSERVER 0" in text,
               "V5 CIV_OBSERVER=0 refuses %s (exit %d: %s)" % (what, p.returncode, text[:120]))


def run_matrix(variant, wanted, j, only):
    """the runs of the variations, at most j at a time, second-wave runs after the first wave"""
    g1 = g1_runs(variant) if WITH_G1 and any(v in G1_VARS for v in wanted) else []
    all_runs = [r for r in runs() + d5_runs() + g1 if not only or r.name in only]
    jobs = []
    for var in wanted:
        for r in all_runs:
            if var in ("V6", "V6r", "V6w") and r.name not in V6_RUNS:
                continue
            if var in ("V8", "V8s") and r.name not in V8_RUNS:
                continue
            if var in ("V9d", "V9t") and r.name not in V9P_RUNS:
                continue                  # extension WL
            if r.kind == "d5" and var not in D5_VARS:
                continue                  # extension D5f: decision 7's runs in V0, V1, V2 and V5 only
            if r.kind in ("g1", "g1soak") and var not in G1_VARS:
                continue                  # extension D7o: decision 12's G-1 runs in V0 and V1 only
            jobs.append((var, r))
    status = {}
    for wave in (False, True):
        todo = [(v, r) for v, r in jobs if (r.name in SECOND_WAVE) == wave]
        with concurrent.futures.ThreadPoolExecutor(max_workers=j) as ex:
            for var, name, rc in ex.map(lambda vr: execute(variant, vr[0], vr[1]), todo):
                status[(var, name)] = rc
    return all_runs, status


def main():
    global IN, OUT, EXE, DOSDATA, P0, SAVES, SCRIPTS, VAR_OPTS, WITH_G1
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "CheckedNoObs", "Release", "Asan") else "Checked"
    wanted = ["V5"] if variant == "CheckedNoObs" else ["V0", "V1", "V2", "V3", "V4", "V4d", "V6", "V6r",
                                                       "V6w", "V7", "V8", "V8s", "V9", "V9d", "V9t"]
    only = set()
    j = max(1, (os.cpu_count() or 2) // 2)
    k = 0
    while k < len(argv):
        if argv[k] == "--vars" and k + 1 < len(argv):
            wanted = argv[k + 1].split(",")
            k += 2
        elif argv[k] == "--only" and k + 1 < len(argv):
            only = set(argv[k + 1].split(","))
            k += 2
        elif argv[k] == "-j" and k + 1 < len(argv):
            j = max(1, int(argv[k + 1]))
            k += 2
        elif argv[k] == "--g1":               # extension D7o
            WITH_G1 = True
            k += 1
        elif argv[k] in ("--exe", "--root", "--port") and k + 1 < len(argv):
            v = pathlib.Path(argv[k + 1]).resolve()
            if argv[k] == "--exe":
                EXE = v
            elif argv[k] == "--root":
                OUT = v
            else:
                IN = v / "build"
            k += 2
        else:
            print(__doc__)
            return 2
    DOSDATA = IN / "dosdata"
    P0 = OUT / "p0"
    SAVES = P0 / "saves"
    SCRIPTS = P0 / "scripts"
    VAR_OPTS = var_opts()
    if variant == "CheckedNoObs" and any(v != "V5" for v in wanted):
        print("ext_p0.py: the CheckedNoObs build runs V5 only")
        return 2
    if variant != "CheckedNoObs" and "V5" in wanted:
        print("ext_p0.py: V5 runs on the CheckedNoObs build (ext_p0.py CheckedNoObs)")
        return 2
    if not (DOSDATA / "CIV.EXE").exists():
        print("ext_p0.py: build\\dosdata\\CIV.EXE missing")
        return 2
    edited_saves()
    base = baseline()
    all_runs, status = run_matrix(variant, wanted, j, only)
    failed = 0
    n = 0

    def report(ok, text):
        nonlocal failed, n
        n += 1
        print(("PASS " if ok else "FAIL ") + text)
        if not ok:
            failed += 1

    if "V5" in wanted:
        refusal_checks(report)
    v4_drawn = 0
    v4d_drawn = {"dos": 0, "windows": 0}          # extension D6d
    wl_shown = {"V9": 0, "V9d": 0, "V9t": 0}      # extension WL: runs that showed the canvas
    wl_zoomed = 0                                 # extension WL: V9t runs with the map layer on the canvas
    for var in wanted:
        for r in all_runs:
            if (var, r.name) not in status:
                continue
            got = base_trace(outdir(variant, var, r))
            rc = status[(var, r.name)]
            label = "%s %s" % (var, r.name)
            if got is None:
                report(False, "%s: no run.log or events.log (exit %d)" % (label, rc))
                continue
            if var == "V0" or var == "V5":
                key = r.baseline_key()
                if key in base:
                    want = base[key]
                    have = (digest(got["frames"]), digest(got["state"]), digest(got["events"]))
                    bad = [w for w, x, y in zip(("frames", "state", "events"), want, have) if x != y]
                    report(not bad and rc == 0, "%s equals ext-g1-baseline %s%s%s (exit %d)" % (
                        label, key, " as amended (ext-g1-amend.txt)" if key in AMENDED else "",
                        "" if not bad else " (differs: %s)" % ", ".join(bad), rc))
            if var == "V0" or var == "V6r":
                continue
            ref_var = "V6r" if var == "V6w" else "V0"
            ref_variant = "Checked" if var == "V5" else variant
            ref = base_trace(outdir(ref_variant, ref_var, r))
            if ref is None:
                report(False, "%s: the reference %s/%s is missing" % (label, ref_variant, ref_var))
                continue
            ref_rc = exit_status(outdir(ref_variant, ref_var, r))
            diff = first_difference(ref, got)
            report(diff is None and rc == ref_rc,
                   "%s equals %s (frames %d, snapshot/result %d, events %d; exit %d)%s" % (
                       label, ref_var, len(got["frames"]), len(got["state"]), len(got["events"]), rc,
                       ("" if diff is None else ": first difference " + diff) +
                       ("" if rc == ref_rc else ": the reference exited %s" % ref_rc)))
            if var in ("V1", "V2", "V4d", "V6", "V6w", "V7", "V8s", "V9d"):
                why = switch_assertions(var, outdir(variant, var, r))
                report(why is None, "%s switch assertions (profiles.log)%s" % (
                    label, "" if why is None else ": " + why))
            if var in ("V1", "V2"):         # extension D5f: decision 8's counters by scene row
                why = row_assertion(outdir(variant, var, r))
                sc = SCRIPTED.get(outdir(variant, var, r).name)      # extension D7o: listed apart
                report(why is None, "%s the counters of every scene row 0 (D4..D7; presentation-diag.log "
                       "pdos_rows)%s%s" % (label, "" if why is None else ": " + why,
                                           "" if not sc else "; scripted w16 input (excluded): " + " ".join(
                                               "r%d.%s %d" % (rr, c, n) for (rr, c), n in sorted(sc.items()))))
            if var in ("V8", "V8s"):
                why = bs_assertion(outdir(variant, var, r))
                report(why is None, "%s the Birth synchronisation enabled, never failed (presentation-diag.log)%s" % (
                    label, "" if why is None else ": " + why))
            if var in ("V9", "V9d", "V9t"):       # extension WL
                why, shows, zoomed = wl_assertion(outdir(variant, var, r))
                wl_shown[var] += 1 if shows > 0 else 0
                wl_zoomed += 1 if var == "V9t" and zoomed > 0 else 0
                report(why is None, "%s windowless (presented.log): %d canvas shows (%d with the map layer), every "
                       "canvas as defined%s" % (label, shows, zoomed, "" if why is None else ": " + why))
            if var in ("V4", "V4d", "V9t"):
                z = zoom_shows(outdir(variant, var, r))
                if z is not None and z[0] > 0 and var == "V4":
                    v4_drawn += 1
                if z is not None and var == "V4d":       # extension D6d
                    v4d_drawn["dos"] += 1 if z[2].get("dos", 0) > 0 else 0
                    v4d_drawn["windows"] += 1 if z[2].get("windows", 0) > 0 else 0
                report(z is not None and not z[1], "%s zoom (presented.log): %s shows with the layer, "
                       "refused %s%s" % (label, "-" if z is None else z[0], "-" if z is None else len(z[1]),
                                         "" if z is None or not z[1] else ": " + z[1][0]))
    if WITH_G1:                                   # extension D7o: decision 12's runs all ran
        want_g1 = [n for n in G1_RUNS if not only or n in only]
        for var in [v for v in G1_VARS if v in wanted and v in ("V0", "V1")]:
            missing = [n for n in want_g1 if (var, n) not in status]
            report(not missing, "%s: decision 12's G-1 runs (%d)%s" % (
                var, len(want_g1), "" if not missing else ": missing " + ", ".join(missing)))
    if "V1" in wanted and not only:                # extension D7o: decision 16, 7.10 reach in the DOS profile
        dirs = sorted(str(outdir(variant, "V1", r)) for r in all_runs if ("V1", r.name) in status)
        listing = OUT / "harness" / variant / "p0" / "features-V1.txt"
        p = subprocess.run([sys.executable, "-B", str(HERE / "features.py"), str(HERE / "features.map")] + dirs +
                           ["--scenes", "--require-all", "--out", str(listing)],
                           capture_output=True, text=True, errors="replace")
        lines = p.stdout.splitlines()
        bad = [l for l in lines if l.endswith(" not reached") or (" scene " in l and not l.endswith(": dos")
                                                                 and not l.endswith(": W"))]
        for l in bad:
            print("  " + l[:240])
        report(p.returncode == 0 and bool(lines) and lines[-1].startswith("FEATURES_REACH_OK"),
               "V1 decision 16: every FEATURES row reached, its frame the DOS form or class W (%s; %s)" % (
                   lines[-1] if lines else "no output", next((l for l in lines if l.startswith("scene verdicts")),
                                                             "-")))
    if "V4" in wanted and any(v == "V4" for v, _n in status):
        report(v4_drawn >= 1, "V4: the map layer was drawn in %d runs" % v4_drawn)
    if "V4d" in wanted and any(v == "V4d" for v, _n in status):     # extension D6d
        report(v4d_drawn["dos"] >= 1 and v4d_drawn["windows"] >= 1,
               "V4d: the map layer was drawn in the DOS profile in %d runs, in the Windows profile in %d" % (
                   v4d_drawn["dos"], v4d_drawn["windows"]))
    for var in ("V9", "V9d", "V9t"):                 # extension WL
        if var in wanted and any(v == var for v, _n in status):
            report(wl_shown[var] >= 1, "%s: the windowless canvas was shown in %d runs" % (var, wl_shown[var]))
    if "V9t" in wanted and any(v == "V9t" for v, _n in status):
        report(wl_zoomed >= 1, "V9t: the map layer was drawn on the canvas in %d runs" % wl_zoomed)
    print("P0_OK checks %d" % n if failed == 0 else "P0_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
