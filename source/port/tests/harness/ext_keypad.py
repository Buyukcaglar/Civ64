"""ext_keypad.py - KEYPAD-NAV (a player's report: the numeric keypad moves the units on the map but not the highlight
of the setup lists, of Diplomacy's choices and of the other popups, where only the dedicated arrow keys do; a keypad
Enter after a keypad arrow that did nothing then confirmed the wrong choice).  The keypad's navigation keys (8 2 4 6,
7 1 9 3) are real key presses in host form (the 7.8 mode: the arrival stage, host_sync.c's take_input with
pi_keypad_nav, the filter stage, the emulated queue), in the three forms a host gives:
  pad   the digit's key with its character (a Mac always; Windows with Num Lock on): VK_NUMPAD2 50h '2'
  off   the navigation key with the keypad's scan code (Windows with Num Lock off): VK_DOWN 50h
  ded   the dedicated key (the reference): VK_DOWN 150h
and none (the scene without those presses) and row (the main row's digit key, for the text fields).

    /usr/bin/python3 -B ext_keypad.py [Checked] [--harness EXE] [--root DIR] [--port DIR] [--jobs N] [--only SCENE,...]

--harness: the civ_harness (default the Checked build's); --root: the folder of the runs' data folders and outputs
(default build: build/run/kp-NAME, build/harness/Checked/keypad/NAME); --port: the port folder whose build folder
holds the inputs (default this script's).  Reads build/gamedata, build/dosdata and build/cache/oob-allowlist.txt only.

Scenes where the keypad must navigate (each in the Windows and the DOS graphics unless said; the keys in host form):
  setup      Start a New Game from the title menu (DOS: Down, Up on the title box first), the difficulty list: Down
             twice, Return; the competition list: Up, Return; the tribe list: Down, Return
  custom     (DOS) Customize World from the title box: the four questions, Down / Up on each, Return
  diplomacy  CAE3540B.SAV loaded (load-save.script's lines in core form), Shaka's audience: the treaty's menu box at
             42 s: Down, Up, Down, Return
  findcity   (Windows; in the DOS graphics the arrows move nothing there) CAE3540B.SAV loaded, Ctrl+F (dialog 131's
             list box): Down twice, End, Home, PgDn, PgUp, Down, Return
  prod       Rome's city screen, City > Change (dialog 140's list box): Down twice, Up, PgDn, Return
  menubar    CAE3540B.SAV loaded, Alt+A (the Advisors menu): Down twice, Right, Left, Down, Return
  slots      (DOS, the Load slot screen, --slot-input) the keypad's 2 then Return: the empty slot 1
Checks there: the pad and the off run each equal the ded run (coreinput.log, run.log's frame, snapshot and result
lines, events.log, presented.log's pictures as shown; in the DOS graphics adapt.log's decisions too), and the ded run
differs from the none run (the keys do move something in that scene); slots: the pad2 run equals the down run and
differs from the return run.  The Windows graphics' own menu boxes (setup and diplomacy there) are not changed: the
game reads the keypad's 8 and 2 itself, as the original did; checked there: the pad and the off run have the ded
run's frames, events and pictures, and the game got the keypad's digit keys (VK_NUMPAD2 '2' ...).
Scenes where the keypad must stay what it was:
  name       a new game (new-game.script's lines in core form), the Settlers' b, the city name's text field (dialog
             137): the keypad's 2 8 4 typed: the frames and pictures of the row run (the name 284), not the ded
             run's; the game got the keypad's keys with their characters; Windows graphics: the off run's frames too
             (the game's own Num Lock gives the digits)
  leader     (DOS) the setup's leader name page: the keypad's 2 8 typed, as the row run
  map        a new game, the Settlers waiting for orders: the keypad's 6 then 2: the game gets VK_NUMPAD6 '6' and
             VK_NUMPAD2 '2' (pad and off the same posts), and the frames differ from the none run (the unit moved)
  city       (Windows) a new game, Rome's city screen: the keypad's 2 reaches the game as VK_NUMPAD2 '2' (the city
             screen's digits are its specialists)
Every run must end at its time limit without a fault.  Prints one line per check and EXT_KEYPAD_OK runs N checks M or
EXT_KEYPAD_FAILED=n.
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
import scriptgen   # noqa: E402

IN = BUILD                  # gamedata, dosdata and cache are read here (--port)

# the keypad's navigation keys: digit -> (scan code, the dedicated key's virtual key)
PAD = {7: (0x47, 0x24), 8: (0x48, 0x26), 9: (0x49, 0x21), 4: (0x4B, 0x25), 6: (0x4D, 0x27), 1: (0x4F, 0x23),
       2: (0x50, 0x28), 3: (0x51, 0x22)}
ROW_SCAN = {1: 0x02, 2: 0x03, 3: 0x04, 4: 0x05, 5: 0x06, 6: 0x07, 7: 0x08, 8: 0x09, 9: 0x0A}
KEYS = {"Return": ("hkey down 0D 1C ch 0D", "hkey up 0D 1C"), "X": ("hkey down 58 2D ch 78", "hkey up 58 2D"),
        "c": ("hkey down 43 2E ch 63", "hkey up 43 2E"), "l": ("hkey down 4C 26 ch 6C", "hkey up 4C 26"),
        "r": ("hkey down 52 13 ch 72", "hkey up 52 13")}
WM_KEYDOWN, WM_KEYUP = 0x0100, 0x0101


def key(t, k):
    """a key of KEYS: its press at t, its release 50 ms later"""
    return [(t, KEYS[k][0]), (t + 50, KEYS[k][1])]


def nav(form, t, d):
    """the keypad's digit d in a host's form, pressed at t and released 50 ms later"""
    sc, vk = PAD[d]
    if form == "pad":
        return [(t, "hkey down %02X %02X ch %02X" % (0x60 + d, sc, 0x30 + d)),
                (t + 50, "hkey up %02X %02X" % (0x60 + d, sc))]
    if form == "off":
        return [(t, "hkey down %02X %02X" % (vk, sc)), (t + 50, "hkey up %02X %02X" % (vk, sc))]
    if form == "ded":
        return [(t, "hkey down %02X %03X" % (vk, 0x100 | sc)), (t + 50, "hkey up %02X %03X" % (vk, 0x100 | sc))]
    if form == "row":
        return [(t, "hkey down %02X %02X ch %02X" % (0x30 + d, ROW_SCAN[d], 0x30 + d)),
                (t + 50, "hkey up %02X %02X" % (0x30 + d, ROW_SCAN[d]))]
    return []                                    # none


def navs(form, presses):
    out = []
    for t, d in presses:
        out += nav(form, t, d)
    return out


# ---- the scenes: (script or None, the host's lines, the time limit in ms, harness options) --------------------------
def new_game(s, upto):
    """new-game.script's lines (core form) up to the step `upto`"""
    s.char(22000, 0x0D, 0x2004)                  # the title menu: Start a New Game
    s.vkey(24000, 0x0D, 0x1C, 0x0D, 0)           # skips the Birth movie
    s.char(26000, 0x0D, 0x2018)                  # Chieftain
    s.char(28000, 0x0D, 0x2018)                  # 7 civilizations
    s.char(30000, "r", 0x2018)                   # Romans
    s.char(30500, 0x0D, 0x2018)
    s.char(33500, 0x0D, 0)                       # the leader's name as suggested
    s.vkey(36000, 0x0D, 0x1C, 0x0D, 0)           # dialog 151
    s.vkey(40000, 0x0D, 0x1C, 0x0D, 0)           # turn 1's note
    if upto == "orders":
        return
    s.vkey(42000, 0x42, 0x30, 0x62, 0)           # b: the city name's dialog 137
    if upto == "name":
        return
    s.vkey(45000, 0x0D, 0x1C, 0x0D, 0)
    s.vkey(48000, 0x0D, 0x1C, 0x0D, 0)
    s.vkey(52000, 0x0D, 0x1C, 0x0D, 0)           # Rome's city screen from about 52.2 s


def audience(s):
    """load-save.script's lines (core form) to Shaka's treaty offer"""
    scriptgen.load_save(s)
    s.ctrl(25000, "S", 0x2018)                   # Save Game: the second file answer
    for t in range(27000, 33000, 1000):
        s.char(t, " ", 0x2018)
    s.char(33000, 0x0D, 0x2018)
    s.vkey(40000, 0x0D, 0x1C, None, 0)           # the audience's first message


def city_menu(s, letter):
    """scenarios.py p4-city's clicks to Rome's city screen, then the City menu's item `letter` (ext_fce.py)"""
    s.click(25000, 80, 20, 0x2030)
    s.space(29000)
    s.click(32000, 378, 183)
    s.char(35000, 0x0D, "active")
    s.click(38000, 538, 248)
    s.click(42000, 549, 30)
    s.char(42600, letter, 0)


def sc_setup(form, graphics):
    if graphics == "dos":
        host = key(22000, "X") + navs(form, [(23000, 2), (23500, 8)]) + key(24500, "Return") + key(34000, "X") + \
            navs(form, [(38000, 2), (38300, 2)]) + key(39000, "Return") + navs(form, [(41000, 8)]) + \
            key(41500, "Return") + navs(form, [(43500, 2)]) + key(44000, "Return")
        return None, host, 46000, []
    host = key(22000, "Return") + key(24000, "Return") + navs(form, [(26000, 2), (26300, 2)]) + key(27000, "Return") + \
        navs(form, [(28000, 8)]) + key(28500, "Return") + navs(form, [(29500, 2)]) + key(30000, "Return")
    return None, host, 32000, []


def sc_custom(form, _graphics):
    host = key(22000, "X") + key(24500, "c") + key(25000, "Return") + navs(form, [(27000, 2)]) + \
        key(27500, "Return") + navs(form, [(28500, 2), (28800, 2)]) + key(29300, "Return") + \
        navs(form, [(30300, 8)]) + key(30800, "Return") + navs(form, [(31800, 2)]) + key(32300, "Return")
    return None, host, 35000, []


def sc_diplomacy(form, _graphics):
    s = scriptgen.Script("ext_keypad.py diplomacy: load-save.script's lines to Shaka's treaty offer; its menu box by\n"
                         "the host's keys")
    audience(s)
    for t in (46000, 48000, 50000):
        s.char(t, 0x0D, 0x2040)
    host = navs(form, [(42000, 2), (42400, 8), (42800, 2)]) + key(43500, "Return")
    return s, host, 52000, ["--file-answer", "CAE3540B.SAV", "--file-answer", "CIVIL0.SAV"]


def sc_findcity(form, _graphics):
    s = scriptgen.Script("ext_keypad.py findcity: CAE3540B.SAV loaded, Ctrl+F (Find City, dialog 131)")
    scriptgen.load_save(s)
    s.ctrl(25000, "F")
    host = navs(form, [(26000, 2), (26300, 2), (26600, 1), (26900, 7), (27200, 3), (27500, 9), (27800, 2)]) + \
        key(28300, "Return")
    return s, host, 30000, ["--file-answer", "CAE3540B.SAV"]


def sc_prod(form, _graphics):
    s = scriptgen.Script("ext_keypad.py prod: CAE3540B.SAV loaded, scenarios.py p4-city's clicks to Rome's city\n"
                         "screen, City > Change Production (dialog 140)")
    scriptgen.load_save(s)
    city_menu(s, "c")
    host = navs(form, [(44000, 2), (44300, 2), (44600, 8), (44900, 3)]) + key(45500, "Return")
    return s, host, 47500, ["--file-answer", "CAE3540B.SAV"]


def sc_menubar(form, _graphics):
    s = scriptgen.Script("ext_keypad.py menubar: CAE3540B.SAV loaded, Alt+A (the Advisors menu's popup)")
    scriptgen.load_save(s)
    s.menu(25000, "A")
    host = navs(form, [(26000, 2), (26300, 2), (26600, 6), (26900, 4), (27200, 2)]) + key(27700, "Return")
    return s, host, 30000, ["--file-answer", "CAE3540B.SAV"]


def sc_name(form, _graphics):
    s = scriptgen.Script("ext_keypad.py name: new-game.script's lines to the first city's name (dialog 137's EDIT)")
    new_game(s, "name")
    s.vkey(45000, 0x0D, 0x1C, 0x0D, 0)
    s.vkey(48000, 0x0D, 0x1C, 0x0D, 0)
    host = navs(form, [(43500, 2), (43800, 8), (44100, 4)])
    return s, host, 50000, []


def sc_leader(form, _graphics):
    host = key(22000, "X") + key(24500, "Return") + key(34000, "X") + key(38000, "Return") + key(40000, "Return") + \
        key(42000, "Return") + navs(form, [(44000, 2), (44300, 8)]) + key(45000, "Return")
    return None, host, 48000, []


def sc_map(form, _graphics):
    s = scriptgen.Script("ext_keypad.py map: new-game.script's lines to the Settlers' orders")
    new_game(s, "orders")
    host = navs(form, [(42000, 6), (42800, 2)])
    return s, host, 45000, []


def sc_city(form, _graphics):
    s = scriptgen.Script("ext_keypad.py city: new-game.script's lines to Rome's city screen")
    new_game(s, "city")
    s.vkey(55000, 0x0D, 0x1C, 0x0D, 0)
    host = navs(form, [(53500, 2)])
    return s, host, 56500, []


# scene: (its function, the kind of its checks per graphics, the forms run)
SCENES = {
    "setup": (sc_setup, {"win": "menuz", "dos": "nav"}, ("pad", "off", "ded", "none")),
    "custom": (sc_custom, {"dos": "nav"}, ("pad", "off", "ded", "none")),
    "diplomacy": (sc_diplomacy, {"win": "menuz", "dos": "nav"}, ("pad", "off", "ded", "none")),
    "findcity": (sc_findcity, {"win": "nav"}, ("pad", "off", "ded", "none")),
    "prod": (sc_prod, {"win": "nav", "dos": "nav"}, ("pad", "off", "ded", "none")),
    "menubar": (sc_menubar, {"win": "nav", "dos": "nav"}, ("pad", "off", "ded", "none")),
    "name": (sc_name, {"win": "text", "dos": "text"}, ("pad", "off", "row", "ded")),
    "leader": (sc_leader, {"dos": "text"}, ("pad", "row", "ded")),
    "map": (sc_map, {"win": "map", "dos": "map"}, ("pad", "off", "none")),
    "city": (sc_city, {"win": "city"}, ("pad",)),
}
# the Load slot screen (ext_slots.py's l-dos-empty): the title box's l and Return, then the tokens
SLOTS = {"pad2": "pad2,return", "down": "down,return", "return": "return"}
SLOT_MS = 30000


def execute(exe, root, variant, tag, graphics, script, host, ms, opts):
    work = root / "harness" / variant / "keypad"   # the scripts and host inputs beside the outputs
    work.mkdir(parents=True, exist_ok=True)
    run = root / "run" / ("kp-" + tag)
    out = work / tag
    for d in (run, out):
        if d.exists():
            shutil.rmtree(d)
    run.parent.mkdir(parents=True, exist_ok=True)
    args = [str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(run), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(ms), "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
            "--core-input-log", "1", "--dos-data", str(IN / "dosdata"), "--host-size", "1280x960",
            "--presented", "1"]
    if script is not None:
        path = work / (tag + ".script")
        script.write(path)
        args += ["--script", str(path)]
    hpath = work / (tag + ".hostinput")
    lines = ["# ext_keypad.py %s: the host's keys (host form)" % tag] + \
        ["at %d %s" % l for l in sorted(host, key=lambda l: l[0])]
    hpath.write_text("\n".join(lines) + "\n", encoding="utf-8")
    args += ["--host-input", str(hpath)]
    if graphics == "dos":
        args += ["--graphics", "dos"]
    args += opts
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    console = p.stdout + p.stderr
    (work / (tag + ".console.txt")).write_text(console, encoding="utf-8")
    return tag, out, p.returncode, console


def read(path):
    return path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []


def trace(out):
    """the compared lines (ext_adapt.py's trace, and adapt.log's decisions)"""
    run_log = read(out / "run.log")
    return {"coreinput": read(out / "coreinput.log"),
            "frames": [l for l in run_log if l.startswith("frame ")],
            "state": [l for l in run_log if l.startswith("snapshot ") or l.startswith("result ")],
            "events": read(out / "events.log"),
            "adapt": [l for l in read(out / "adapt.log") if l.startswith("decide ")],
            "shown": [l for l in read(out / "presented.log") if l.startswith("presented ")]}


def first_difference(a, b, parts):
    for what in parts:
        x, y = a[what], b[what]
        for i in range(max(len(x), len(y))):
            u = x[i] if i < len(x) else "(none)"
            v = y[i] if i < len(y) else "(none)"
            if u != v:
                return "%s line %d: %s | %s" % (what, i + 1, u[:110], v[:110])
    return None


def posts(tr):
    """coreinput.log's posts: (message, wParam, character)"""
    out = []
    for line in tr["coreinput"]:
        w = line.split()
        if len(w) > 7 and w[0] == "post":
            out.append((int(w[4], 16), int(w[6], 16), int(w[w.index("ch") + 1], 16) if "ch" in w else 0))
    return out


def ended(tr):
    result = tr["state"][-1] if tr["state"] else ""
    return result.startswith("result WATCHDOG") and " fault_kind 0 " in result


def main():
    global IN
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] == "Checked" else "Checked"
    exe = hostbin.program(BUILD, variant, "civ_harness")
    root = BUILD
    jobs_n = 4
    only = None
    while argv:
        a = argv.pop(0)
        if a == "--harness" and argv:
            exe = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--root" and argv:
            root = pathlib.Path(argv.pop(0)).resolve()
        elif a == "--port" and argv:
            IN = pathlib.Path(argv.pop(0)).resolve() / "build"
        elif a == "--jobs" and argv:
            jobs_n = max(1, int(argv.pop(0)))
        elif a == "--only" and argv:
            only = set(argv.pop(0).split(","))
        else:
            print(__doc__)
            return 2
    if not (IN / "dosdata" / "CIV.EXE").exists():
        print("ext_keypad.py: build/dosdata/CIV.EXE missing")
        return 2
    if not exe.is_file():
        print("ext_keypad.py: %s missing" % exe)
        return 2
    jobs = []
    hosts = {}
    for name, (fn, kinds, forms) in SCENES.items():
        if only is not None and name not in only:
            continue
        for g in kinds:
            for f in forms:
                script, host, ms, opts = fn(f, g)
                jobs.append(("%s-%s-%s" % (name, g, f), g, script, host, ms, opts))
                hosts["%s-%s-%s" % (name, g, f)] = host
    if only is None or "slots" in only:
        for f, tokens in SLOTS.items():
            jobs.append(("slots-dos-" + f, "dos", None, key(22000, "X") + key(24500, "l") + key(25000, "Return"),
                         SLOT_MS, ["--slot-input", tokens]))
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs_n) as ex:
        res = {r[0]: r for r in ex.map(lambda j: execute(exe, root, variant, *j), jobs)}
    tr = {tag: trace(r[1]) for tag, r in res.items()}
    failed = 0
    n = 0

    def report(ok, text):
        nonlocal failed, n
        n += 1
        print(("PASS " if ok else "FAIL ") + text)
        if not ok:
            failed += 1

    def same(a, b, parts):
        d = first_difference(tr[a], tr[b], parts)
        return d is None and res[a][2] == res[b][2], "" if d is None else ": first difference " + d

    for tag in res:
        result = tr[tag]["state"][-1] if tr[tag]["state"] else "(no result line)"
        report(ended(tr[tag]), "%s: ended at its time limit without a fault (exit %d)%s" % (
            tag, res[tag][2], "" if ended(tr[tag]) else ": " + result[:160]))
    for name, (_fn, kinds, forms) in SCENES.items():
        if only is not None and name not in only:
            continue
        for g, kind in kinds.items():
            t = "%s-%s-" % (name, g)
            parts = ("coreinput", "frames", "state", "events", "shown") + (("adapt",) if g == "dos" else ())
            if kind == "menuz":
                # the Windows graphics' own menu box: the game reads the keypad's 8 and 2 itself (the original)
                for f in ("pad", "off"):
                    ok, why = same(t + f, t + "ded", ("frames", "events", "shown"))
                    report(ok and len(tr[t + f]["shown"]) > 0,
                           "%s%s moves the menu box as %sded does (frames %d, events %d, shown %d)%s" % (
                               t, f, t, len(tr[t + f]["frames"]), len(tr[t + f]["events"]), len(tr[t + f]["shown"]),
                               why))
                want = [(WM_KEYDOWN, int(w[2], 16), int(w[5], 16)) for w in
                        (l[1].split() for l in sorted(hosts[t + "pad"], key=lambda l: l[0]))
                        if w[:2] == ["hkey", "down"] and 0x60 <= int(w[2], 16) <= 0x69]
                got = [p for p in posts(tr[t + "pad"]) if p[0] == WM_KEYDOWN and 0x60 <= p[1] <= 0x69]
                report(got == want and len(want) > 0,
                       "%spad: the game's own menu box got the keypad's digits, as the original: %s" % (
                           t, " ".join("%04X/%02X" % (p[1], p[2]) for p in got) or "none"))
                d = first_difference(tr[t + "ded"], tr[t + "none"], ("frames", "state", "shown"))
                report(d is not None, "%sded differs from %snone (the dedicated keys move something here)%s" % (
                    t, t, "" if d is None else ": first " + d[:90]))
            elif kind == "nav":
                for f in ("pad", "off"):
                    ok, why = same(t + f, t + "ded", parts)
                    report(ok and len(tr[t + f]["shown"]) > 0,
                           "%s%s equals %sded (coreinput %d, frames %d, events %d, shown %d, adapt decisions %d)%s" % (
                               t, f, t, len(tr[t + f]["coreinput"]), len(tr[t + f]["frames"]),
                               len(tr[t + f]["events"]), len(tr[t + f]["shown"]), len(tr[t + f]["adapt"]), why))
                d = first_difference(tr[t + "ded"], tr[t + "none"], ("frames", "state", "shown"))
                report(d is not None, "%sded differs from %snone (the dedicated keys move something here)%s" % (
                    t, t, "" if d is None else ": first " + d[:90]))
            elif kind == "text":
                ok, why = same(t + "pad", t + "row", ("frames", "shown"))
                report(ok, "%spad equals %srow in frames (the digits typed; frames %d)%s" % (
                    t, t, len(tr[t + "pad"]["frames"]), why))
                d = first_difference(tr[t + "pad"], tr[t + "ded"], ("frames", "shown"))
                report(d is not None, "%spad differs from %sded (no arrow keys in a text field)" % (t, t))
                want = [(WM_KEYDOWN, 0x60 + dg, 0x30 + dg) for dg in ((2, 8, 4) if name == "name" else (2, 8))]
                got = [p for p in posts(tr[t + "pad"]) if p[0] == WM_KEYDOWN and 0x60 <= p[1] <= 0x69]
                report(got == want, "%spad: the game got the keypad's keys with their characters: %s" % (
                    t, " ".join("%04X/%02X" % (p[1], p[2]) for p in got) or "none"))
                if "off" in forms and g == "win":
                    ok, why = same(t + "off", t + "pad", ("frames", "shown"))
                    report(ok, "%soff equals %spad in frames%s" % (t, t, why))
            elif kind == "map":
                want = [(WM_KEYDOWN, 0x66, 0x36), (WM_KEYUP, 0x66, 0), (WM_KEYDOWN, 0x62, 0x32), (WM_KEYUP, 0x62, 0)]
                for f in ("pad", "off"):
                    got = [p for p in posts(tr[t + f]) if p[0] in (WM_KEYDOWN, WM_KEYUP)]
                    report(got == want, "%s%s: the game got VK_NUMPAD6 '6' and VK_NUMPAD2 '2', presses and releases: %s"
                           % (t, f, " ".join("%04X:%04X/%02X" % p for p in got) or "none"))
                ok, why = same(t + "off", t + "pad", ("frames", "state", "events", "shown"))
                report(ok, "%soff equals %spad in frames, state, events and pictures shown%s" % (t, t, why))
                d = first_difference(tr[t + "pad"], tr[t + "none"], ("frames", "state", "shown"))
                report(d is not None, "%spad differs from %snone (the unit moved)" % (t, t))
            elif kind == "city":
                got = [p for p in posts(tr[t + "pad"]) if p[0] in (WM_KEYDOWN, WM_KEYUP)]
                report(got == [(WM_KEYDOWN, 0x62, 0x32), (WM_KEYUP, 0x62, 0)],
                       "%spad: the city screen got VK_NUMPAD2 '2': %s" % (
                           t, " ".join("%04X:%04X/%02X" % p for p in got) or "none"))
    if only is None or "slots" in only:
        lines = {f: [l.strip() for l in res["slots-dos-" + f][3].splitlines() if l.startswith("[slot screen]")]
                 for f in SLOTS}
        ok, why = same("slots-dos-pad2", "slots-dos-down", ("coreinput", "frames", "state", "events", "shown"))
        report(ok and lines["pad2"] == lines["down"] and lines["pad2"][-1:] == ["[slot screen] open: cancelled"],
               "slots-dos-pad2 equals slots-dos-down (the keypad's 2 moves to the empty slot 1: %s)%s" % (
                   "; ".join(lines["pad2"]) or "(no slot screen)", why))
        report(lines["return"][-1:] == ["[slot screen] open: chosen CAE3540B.SAV"] and lines["pad2"] != lines["return"],
               "slots-dos-return chooses slot 0 (%s), not what slots-dos-pad2 does" % (
                   "; ".join(lines["return"]) or "(no slot screen)"))
    if failed:
        print("EXT_KEYPAD_FAILED=%d" % failed)
        return 1
    print("EXT_KEYPAD_OK runs %d checks %d" % (len(res), n))
    return 0


if __name__ == "__main__":
    sys.exit(main())
