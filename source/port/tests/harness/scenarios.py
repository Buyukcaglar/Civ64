"""scenarios.py - the phase-4 headless scenarios (P4-8): one or more per FEATURES.md group.

    C:/Python314/python -B tests/harness/scenarios.py [VARIANT] [NAME...]   (default Checked; all)

Each scenario writes its script (tests/harness/scriptgen.py; or uses a script file of this
folder), runs civ_harness.exe directly with a fresh run id p4-NAME (its earlier run, output and
frame folders are removed first), the feature marks (features.marks), the out-of-range allowlist
and stable-frame dumps (build/frames/p4-NAME/stable-*.bmp), and checks its result and the events
it must reach (events.log, harness.c "the event trace").  Then features.py writes
build/harness/features.txt over all p4-* outputs and the summary line gives the rows reached.
Prints one line per check and P4_SCENARIOS_OK or P4_SCENARIOS_FAILED=n.  Only claude/port/build
is written.  A reached row says nothing about its appearance (port output only).

Rows that a short run from the save cannot reach use edited copies of the run's save
(tests/harness/saveedit.py, written to build/p4/saves and seeded into the run directory): a
research completion (146/147 and the research menu 145), turn 49 (the quiz 149), a started
spaceship (506 and the spaceship screen), one civilization left besides the barbarians (the
conqueror ending, the replay menu and a replay file), a ship arriving (the arrival sequence), and
units changed in place: civ 1's three movable units made Settlers on polluted squares (306), or its
stacked unit in slot 1 made a Trireme (313; on land: only UpdateOrdersMenu's tests matter).
The edits are test input: the port's behaviour on them is not a statement about the original.

One row needs a 16-colour desktop: the artwork conversion (dialog 666).  Scenario display16 runs
the harness's test switch `--display 16` (GetDeviceCaps reports a planar VGA desktop; civ64 never
sets it), answers Yes to the conversion message box and lets the conversion finish.  Like the
edited saves, the switch is test input; what the port draws on that desktop is unverified.
"""
import hashlib
import pathlib
import shutil
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
sys.path.insert(0, str(HERE))
from scriptgen import Script, load_save    # noqa: E402
import saveedit                              # noqa: E402

SAVE = BUILD / "gamedata" / "CAE3540B.SAV"
SAVES = BUILD / "p4" / "saves"
# edited saves (saveedit field names; the save's human player is civ 1, checked in main)
EDITS = {
    "RESEARCH.SAV": [("civResearchProgress[1]", 0x4000)],
    "RESEARC2.SAV": [("civResearchProgress[1]", 0x4000), ("civKnownAdvances[1][3]", "|=0x40")],
    "QUIZ.SAV": [("gameTurn", 49)],
    "SHIP.SAV": [("spaceshipFlags", "|=0x200")],
    "CONQUEST.SAV": [("aliveCivsMask", 3)],
    "ARRIVAL.SAV": [("spaceshipFlags", "|=0x2"), ("spaceshipArrivalYear[1]", -3539 & 0xFFFF),
                    ("spaceshipLaunchYear[1]", -3560 & 0xFFFF)],
    # civ 1's slots 1..3 (types 3, 3, 6 at (66,11), (65,11), (66,11)) become Settlers (type 0); both
    # squares get the pollution bit (0x40: bit 2 of the high nibble at page (x, y+150)) in the real
    # and the human's known layers, and pollutedTileCount 2
    "POLLUTE.SAV": [("byte[%d]" % saveedit.unit_offset(1, k, 3), 0) for k in (1, 2, 3)] +
                   [("byte[%d]" % saveedit.page_offset(x + dx, 161), "|=0x4")
                    for x in (65, 66) for dx in (0, 80)] +
                   [("pollutedTileCount", 2)],
    # civ 1's slot 1 (stacked with slot 3: nextInStack 3 and 1) becomes a Trireme (type 16,
    # aiRole 5, capacity 2)
    "UNLOAD.SAV": [("byte[%d]" % saveedit.unit_offset(1, 1, 3), 16)],
}


def edited(name):
    """the harness arguments that seed the edited save NAME and answer the Open dialog with it"""
    return ["--seed-file", str(SAVES / name) + "=" + name, "--file-answer", name]

failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


def rsc_pictures(gamedata):
    """the CvPc ids of gamedata/civdata*.rsc, read as OpenResFile (1190:0000) reads a file: the map
    offset (BE32 at 4); at map + 24 the type-list offset (BE16); at the type list the type count - 1,
    then 8-byte entries (type, count - 1, reference-list offset from the type list); 12-byte
    references starting with the BE16 id"""
    ids = set()
    for f in sorted(pathlib.Path(gamedata).glob("civdata*.rsc")):
        b = f.read_bytes()
        map_off = int.from_bytes(b[4:8], "big")
        tl = map_off + int.from_bytes(b[map_off + 24:map_off + 26], "big")
        for k in range(int.from_bytes(b[tl:tl + 2], "big") + 1):
            e = tl + 2 + 8 * k
            if b[e:e + 4] == b"CvPc":
                ref = tl + int.from_bytes(b[e + 6:e + 8], "big")
                for r in range(int.from_bytes(b[e + 4:e + 6], "big") + 1):
                    ids.add(int.from_bytes(b[ref + 12 * r:ref + 12 * r + 2], "big", signed=True))
    return ids


# ---- scenario builders ------------------------------------------------------------------------

def sc_menus():
    s = Script("p4-menus: every MENU 128 command of the map window that the loaded save allows,\n"
               "chosen through the menu bar (Alt+letter, then the item's letter or arrows), each\n"
               "screen dismissed (feature-map recipes M1 and W)")
    load_save(s)
    t = 25000
    s.comment("Advisors 401..406 (Military: two pages; Intelligence: '1' then a key, two inputs,\n"
              "findings V26); keys as key presses: these loops read keys through IsKeyPending")
    for item, keys in [("c", ["sp"]), ("m", ["sp", "sp"]), ("i", ["1", "sp", "sp"]),
                       ("a", ["sp"]), ("t", ["sp"]), ("s", ["sp"])]:
        s.menu(t, "A", item)
        tt = t + 3000
        for k in keys:
            if k == "sp":
                s.space(tt)
            else:
                s.key(tt, k)
            tt += 2000
        t = tt + 1000
    s.comment("World 501..505 (506 is grayed without a spaceship)")
    for item in "wtcmd":
        s.menu(t, "W", item)
        s.space(t + 3000)
        t += 5000
    s.comment("Civilopedia 601: the list (dialog 130), Enter shows the selected entry in the dialog,\n"
              "Enter again returns to the list, Escape closes it; 602..606: the list, Escape")
    s.menu(t, "P", "c")
    s.char(t + 3000, 0x0D, "active")
    s.char(t + 6000, 0x0D, "active")
    s.char(t + 9000, 0x1B, "active")
    t += 12000
    for item in "aiutm":
        s.menu(t, "P", item)
        s.char(t + 3000, 0x1B, "active")
        t += 5000
    s.comment("File: Save (second --file-answer), Tax Rate and Luxuries Rate (MenuZ dialog 136:\n"
              "Enter keeps the preselected rate), Find City (dialog 131: Escape)")
    s.menu(t, "F", "s")
    t += 5000
    s.menu(t, "F", "t")
    s.char(t + 3000, 0x0D, "active")
    t += 5000
    s.menu(t, "F", "l")
    s.char(t + 3000, 0x0D, "active")
    t += 5000
    s.menu(t, "F", "f")
    s.char(t + 3000, 0x1B, "active")
    t += 5000
    s.comment("File > Options 105..112, each toggled twice (the cascade opens with 'o')")
    for o in "ianmuvxp":
        for _ in range(2):
            s.menu(t, "F", "o")
            s.char(t + 1000, o)
            t += 2500
    s.comment("Edit 201..205 (no effect in the original)")
    for item in "utcpl":
        s.menu(t, "E", item)
        t += 2500
    s.comment("Edit 208 Status and 207 Small Map (their labels change, so by arrows), each twice;\n"
              "a shown window becomes active, so a click on the map's caption activates the map\n"
              "again before the next command")
    for downs in (6, 5):
        for _ in range(2):
            s.menu(t, "E")
            for k in range(downs):
                s.vkey(t + 600 + 200 * k, 0x28, 0x150)
            s.vkey(t + 600 + 200 * downs, 0x0D, 0x1C)
            t += 3500
        s.click(t, 400, 10)
        t += 1500
    s.comment("Help: About (dialog 129; a key skips the movie, a key closes), Game Help (WinHelp:\n"
              "the port's message box that help is not available; Enter closes it)")
    s.menu(t, "H", "a")
    s.space(t + 3000)
    s.space(t + 6000)
    t += 9000
    s.menu(t, "H", "g")
    s.vkey(t + 1500, 0x0D, 0x1C)
    t += 3000
    s.comment("File > Quit: the question (MenuZ 136), Enter keeps playing (the first option)")
    s.menu(t, "F", "q")
    s.char(t + 3000, 0x0D, "active")
    t += 5000
    return s, t + 3000


def sc_fame_quit():
    s = Script("p4-fame-quit: View Hall of Fame from the title menu (no famehall.civ in a fresh run\n"
               "directory: five empty rows), a key returns to the title menu, then Quit")
    s.char(22000, "v", 0x2004)
    s.char(22500, 0x0D, 0x2004)
    s.space(25000)
    s.char(28000, "q", "active")
    s.char(28500, 0x0D, "active")
    return s, 32000


def setup_steps(s, t):
    """dialog 144's MenuZ steps from time t (as new-game.script): Chieftain, 7 civilizations, the
    Romans ('r'), the leader name accepted as offered (Enter to the EDIT), the introduction
    (dialog 151, a key)"""
    s.char(t, 0x0D, "active")
    s.char(t + 2000, 0x0D, "active")
    s.char(t + 4000, "r", "active")
    s.char(t + 4500, 0x0D, "active")
    s.char(t + 6500, 0x0D, 0)
    s.enter(t + 10000)
    return t + 14000


def sc_earth():
    s = Script("p4-earth: Play on EARTH ('p'): the EARTH map (GenerateWorldMap(1), picture 137), the\n"
               "Birth movie skipped by a key after world creation (about 23.2 s), the setup steps,\n"
               "turn 1")
    s.char(22000, "p", 0x2004)
    s.char(22500, 0x0D, 0x2004)
    s.enter(26000)
    return s, setup_steps(s, 28000)


def sc_custom():
    s = Script("p4-custom: Customize World ('c'): dialog 143 with its preselected parameters, Enter\n"
               "(WM_CHAR 13 to the dialog: OK), world creation, the Birth skipped, the setup steps,\n"
               "turn 1.  Never a key down of Enter or Escape there (feature map section 1)")
    s.char(22000, "c", 0x2004)
    s.char(22500, 0x0D, 0x2004)
    s.char(25000, 0x0D, "active")
    s.enter(30000)
    return s, setup_steps(s, 32000)


def sc_revolution():
    s = Script("p4-revolution: File > Revolution (113) on the loaded save: the REV question (MenuZ\n"
               "dialog 136), its second option ('2', Enter) starts the revolution: Anarchy and the\n"
               "newspaper (ShowNewspaper), dismissed by key presses")
    load_save(s)
    s.menu(25000, "F", "r")
    s.char(28000, "2", "active")
    s.char(28500, 0x0D, "active")
    for t in (32000, 36000, 40000):
        s.space(t)
    return s, 44000


def sc_retire():
    s = Script("p4-retire: File > Retire (114) on the loaded save: the quit question, 'y' (Yes, Quit)\n"
               "and Enter; the end sequence: power graph, score, rating, the Hall of Fame (the\n"
               "entry inserted), famehall.civ written (absent before: a fresh run directory), then\n"
               "the program exits.  A key press about every 3 s")
    load_save(s)
    s.menu(25000, "F", "e")
    s.char(28000, "y", "active")
    s.char(28500, 0x0D, "active")
    for t in range(32000, 50000, 3000):
        s.space(t)
    return s, 52000


def sc_fame_reload():
    s = Script("p4-fame-reload: the famehall.civ that p4-retire wrote, seeded into a fresh run directory\n"
               "(--seed-file): View Hall of Fame reads it (LoadHallOfFame) and shows the entry; a key\n"
               "returns to the title menu, then Quit")
    s.char(22000, "v", 0x2004)
    s.char(22500, 0x0D, 0x2004)
    s.space(25000)
    s.char(28000, "q", "active")
    s.char(28500, 0x0D, "active")
    return s, 32000


def new_game_prefix(s):
    """new-game.script up to turn 1 with the Chieftain note dismissed (40.0 s): the first of the
    two Settlers waits for orders"""
    for line in (HERE / "new-game.script").read_text(encoding="utf-8").splitlines():
        s.lines.append(line)
        if line.startswith("at 40050 keyup 0D 1C"):
            s.hwnd = 0
            return
    raise SystemExit("new-game.script: turn 1 line not found")


def load_save_prefix(s, last):
    """load-save.script (title menu, Load, Ctrl+S, turn 23 ended by Space presses and Enter, the
    Zulu audience) up to its line `last`"""
    for line in (HERE / "load-save.script").read_text(encoding="utf-8").splitlines():
        s.lines.append(line)
        if line.startswith(last):
            s.hwnd = None
            return
    raise SystemExit("load-save.script: %s not found" % last)


def research(header):
    s = Script(header + "\nload-save.script to turn 24; the first city pass completes the research: the\n"
               "discovery (the leader's theme; the prefix's last Enter goes to it), the advance's\n"
               "Civilopedia page, then the research menu (MenuZ 145): Enter each")
    load_save_prefix(s, "at 51000 char 0D")
    for t in (54000, 57000, 60000, 63000):
        s.char(t, 0x0D, "active")
    return s, 70000


def sc_research():
    return research("p4-research: RESEARCH.SAV (civResearchProgress[1] = 0x4000); the discovery is\n"
                    "dialog 146.")


def sc_research2():
    return research("p4-research2: RESEARC2.SAV (as RESEARCH.SAV, and advance 0x36 known: bit 6 of\n"
                    "civKnownAdvances[1][3]); the discovery is dialog 147.")


def sc_birth():
    s = Script("p4-birth: Start a New Game (preselected: Enter) and no key: the Birth movie plays to\n"
               "its end (the statement after its loop, 11E0:01DD, at about 198 s), then dialog 144")
    s.char(22000, 0x0D, 0x2004)
    return s, 205000


def sc_display16():
    s = Script("p4-display16: `--display 16`: WinMain's ConvertArtworkFor16ColorDisplay (10B8:0000)\n"
               "asks CONVERT CIVILIZATION ARTWORK? (a message box): Enter (raw input) is Yes; dialog\n"
               "666 converts the pictures into .16c files of the run directory (about 36 s), then the\n"
               "intro and the title menu (148)")
    s.vkey(1000, 0x0D, 0x1C, None, 0)
    return s, 60000


def sc_quiz():
    s = Script("p4-quiz: QUIZ.SAV (gameTurn 49): load-save.script; turn 50 begins with the quiz\n"
               "(RunCivilizationQuiz, MenuZ 149): Enter twice (two attempts), then Auto Save asks for\n"
               "a file (the third --file-answer)")
    load_save_prefix(s, "at 51000 char 0D")
    for t in (54000, 57000, 60000):
        s.char(t, 0x0D, "active")
    return s, 66000


def sc_spaceship():
    s = Script("p4-spaceship: SHIP.SAV (spaceshipFlags bit 9: civ 1 has started a ship, so 506 is\n"
               "enabled): World > Spaceships, 'Which nation?' (MenuZ 136) Enter, the spaceship screen\n"
               "(any key)")
    load_save(s)
    s.menu(25000, "W", "s")
    s.char(28000, 0x0D, "active")
    s.char(31000, 0x20, "active")
    s.char(34000, 0x20, "active")
    return s, 38000


def sc_conquest():
    s = Script("p4-conquest: CONQUEST.SAV (aliveCivsMask 3: only the barbarians and civ 1): Space for\n"
               "the units of turn 23; at its end the palace improvement (KNG PALACE MenuZ: Enter; section\n"
               "'1', style '1', a key), the newspaper, the conqueror ending (with its replay), the power\n"
               "graph, the replay menu: Quick Replay ('q', Enter; it ends by itself, then a key), Write\n"
               "Replay to Disk ('w', Enter; the second --file-answer), No replay ('n', Enter); the\n"
               "score, the rating, the Hall of Fame (famehall.civ written), then the program exits")
    load_save(s)
    for t in (25000, 26000, 27000, 28000):
        s.char(t, 0x20, 0x2018)
    s.char(30000, 0x0D, "active")
    s.key(32000, "1", True, 0)
    s.key(34000, "1", True, 0)
    s.space(36000)
    for t in (39000, 42000, 44000):
        s.space(t)
    s.char(46000, "q", "active")
    s.char(46500, 0x0D, "active")
    s.space(50000)
    s.char(52000, "w", "active")
    s.char(52500, 0x0D, "active")
    s.char(55000, "n", "active")
    s.char(55500, 0x0D, "active")
    for t in range(58000, 72000, 3000):
        s.space(t)
    return s, 80000


def sc_arrival():
    s = Script("p4-arrival: ARRIVAL.SAV (civ 1's ship launched, arriving in 3539 BC): load-save.script\n"
               "to turn 24, whose start shows the arrival (about 30 s, then a key), the newspaper,\n"
               "the end-game sequence (power graph, replay menu: a key takes No replay, score, rating,\n"
               "Hall of Fame) and the FAME question (a key: the first option quits).  Space every 3 s")
    load_save_prefix(s, "at 51000 char 0D")
    for t in range(54000, 150001, 3000):
        s.space(t)
    return s, 155000


def unit_order(header, downs):
    s = Script(header)
    load_save(s)
    s.menu(25000, "O", "w")
    t = s.peek(28000, "O")
    t = s.arrows(t, "O", downs)
    t = s.peek(t + 1000, "O")
    return s, t + 3000


def sc_pollution():
    return unit_order("p4-pollution: POLLUTE.SAV: the first unit waits ('w'); the next is Settlers on a\n"
                      "polluted square (the popup trace: 302..304 and 306 enabled): Clean Up Pollution\n"
                      "(306) by arrows", 5)


def sc_unload():
    return unit_order("p4-unload: UNLOAD.SAV: the first unit waits ('w'); the next is the Trireme in a\n"
                      "stack (313 enabled): Unload (313) by arrows wakes its stack", 12)


def sc_orders():
    s = Script("p4-orders: the Orders menu on the loaded save.  Its active units are land units that are\n"
               "not Settlers, off improved squares and outside cities (the popup trace: 301, 307 Fortify,\n"
               "308..310, 315, 316, 318 enabled).  Hide Units (a key brings the units back), Jump to\n"
               "Unit, GoTo twice (on, off), then No Orders, Sentry, Fortify and Disband each end one\n"
               "unit's moves; after the last the turn ends and the Zulu emissary's question (MenuZ\n"
               "136) waits.  The Orders popup is opened and closed after most commands (its trace)")
    load_save(s)
    t = 25000
    s.menu(t, "O", "e")
    s.space(t + 2500)
    t += 5000
    s.menu(t, "O", "j")
    t = s.peek(t + 3000, "O")
    s.menu(t, "O", "g")
    t += 2500
    s.menu(t, "O", "g")
    t = s.peek(t + 2500, "O")
    for item in "nsfd":
        s.menu(t, "O", item)
        t = s.peek(t + 3000, "O")
    return s, t + 3000


def sc_settlers():
    s = Script("p4-settlers: the Settlers' orders in a new game (new-game.script to turn 1).  Both\n"
               "Settlers stand on one square: the first waits (308), the second builds a road (303),\n"
               "the first irrigates (304); Space ends turn 1.  In turn 2 the road is done: the second\n"
               "founds the city there (302; the name dialog 137, the notes and the city screen take\n"
               "Enter).  The city square has a road and irrigation, so the first Settlers stop\n"
               "irrigating and are current in the city: Home City (312), Pillage (311: refused in a\n"
               "city, a note), Mines (305); Space ends the turn.  Arrows for the items whose labels\n"
               "UpdateOrdersMenu rewrites (ModifyMenu with STR# labels)")
    new_game_prefix(s)
    s.menu(41000, "O", "w")
    t = s.arrows(43500, "O", 2)
    t = s.arrows(t, "O", 3)
    s.space(t)
    t = s.arrows(t + 2500, "O", 1)
    for k in range(4):
        s.enter(t + 3000 * k + 1000)
    t = s.peek(t + 14000, "O")
    t = s.arrows(t, "O", 11)
    t = s.peek(t, "O")
    t = s.arrows(t, "O", 10)
    s.space(t + 1000)
    t = s.peek(t + 3000, "O")
    t = s.arrows(t, "O", 4)
    t = s.peek(t, "O")
    s.space(t)
    t = s.peek(t + 3000, "O")
    return s, t + 2000


def sc_city():
    s = Script("p4-city: clicks on the loaded save: the status window's client (the palace, any key\n"
               "returns), an own unit's square (the unit stack 141, Enter), Rome (the city screen).\n"
               "Then the City menu by mouse (its bar item at 549,30) and the item's letter: Auto\n"
               "Production twice (701), Change (702: dialog 140, Enter), View (704: the city view, a\n"
               "key), Rename (705: dialog 137, Enter), the three panels (706..708), Buy by arrows (703:\n"
               "its label from STR# 0x88 has no mnemonic; the question, Enter: No), Done (709)")
    load_save(s)
    s.click(25000, 80, 20, 0x2030)
    s.space(29000)
    s.click(32000, 378, 183)
    s.char(35000, 0x0D, "active")
    s.click(38000, 538, 248)
    t = 42000
    for item, keys in [("a", []), ("a", []), ("c", ["0d"]), ("v", ["space"]), ("r", ["enter"]),
                       ("g", []), ("h", []), ("m", []), ("buy", ["0d"]), ("d", [])]:
        s.click(t, 549, 30)
        if item == "buy":
            for k in range(3):
                s.vkey(t + 600 + 150 * k, 0x28, 0x150, None, 0)
            s.vkey(t + 1050, 0x0D, 0x1C, None, 0)
        else:
            s.char(t + 600, item, 0)
        tt = t + 3000
        for k in keys:
            if k == "0d":
                s.char(tt, 0x0D, "active")
            elif k == "enter":
                s.enter(tt)
            else:
                s.space(tt)
            tt += 3000
        t = tt + 1000
    return s, t + 3000


SCENARIOS = [
    # name, builder or script file, virtual ms, extra harness arguments, expected result,
    # required events [(kind, a)]
    ("start", None, 30000, [], "WATCHDOG",
     [("dialog", 148), ("dialog", 139), ("sound", "OPENING.WAV")]),
    ("load", "load-save.script", 75000,
     ["--file-answer", "CAE3540B.SAV", "--file-answer", "SAVE1.SAV", "--file-answer", "SAVE2.SAV"],
     "WATCHDOG", [("mark", "load-game"), ("dialog", 142), ("accel", 101)]),
    ("birth", sc_birth, None, [], "WATCHDOG",
     [("mark", "new-game"), ("mark", "birth"), ("mark", "birth-end"), ("dialog", 144)]),
    ("new", "new-game.script", 72000, [], "WATCHDOG",
     [("mark", "new-game"), ("dialog", 144), ("dialog", 151), ("dialog", 137), ("dialog", 135),
      ("mark", "city-screen")]),
    ("menus", sc_menus, None, ["--file-answer", "CAE3540B.SAV", "--file-answer", "SAVE1.SAV"],
     "WATCHDOG",
     [("menu", n) for n in list(range(401, 407)) + list(range(501, 506)) + list(range(601, 607)) +
      list(range(101, 113)) + [115] + list(range(201, 206)) + [207, 208, 801, 803]] +
     [("dialog", 130), ("dialog", 131), ("dialog", 136), ("dialog", 129)]),
    ("fame-quit", sc_fame_quit, None, [], "EXIT", [("mark", "hall-of-fame"), ("mark", "quit")]),
    ("earth", sc_earth, None, ["--hash-pictures", "1"], "WATCHDOG",
     [("mark", "earth"), ("dialog", 144), ("dialog", 151), ("mark", "palette-cycle")]),
    ("revolution", sc_revolution, None, ["--file-answer", "CAE3540B.SAV"], "WATCHDOG",
     [("menu", 113), ("dialog", 136), ("mark", "newspaper")]),
    ("retire", sc_retire, None, ["--file-answer", "CAE3540B.SAV"], "EXIT",
     [("menu", 114), ("mark", "end-game"), ("mark", "power-graph"), ("mark", "rating"),
      ("mark", "hall-of-fame"), ("mark", "fame-save"), ("mark", "quit")]),
    ("fame-reload", sc_fame_reload, None,
     ["--seed-file", str(BUILD / "run" / "p4-retire" / "FAMEHALL.CIV") + "=FAMEHALL.CIV"], "EXIT",
     [("mark", "fame-load"), ("mark", "hall-of-fame")]),
    ("custom", sc_custom, None, [], "WATCHDOG",
     [("dialog", 143), ("mark", "customize"), ("dialog", 144), ("dialog", 151)]),
    ("orders", sc_orders, None, ["--file-answer", "CAE3540B.SAV"], "WATCHDOG",
     [("menu", n) for n in (316, 315, 310, 301, 309, 307, 318)] + [("dialog", 136)]),
    ("settlers", sc_settlers, None, [], "WATCHDOG",
     [("menu", n) for n in (308, 303, 304, 302, 312, 311, 305)] +
     [("dialog", 137), ("dialog", 135), ("mark", "city-screen")]),
    ("research", sc_research, None, edited("RESEARCH.SAV") + ["--file-answer", "SAVE1.SAV"],
     "WATCHDOG", [("dialog", 146), ("mark", "civilopedia-one"), ("dialog", 145)]),
    ("research2", sc_research2, None, edited("RESEARC2.SAV") + ["--file-answer", "SAVE1.SAV"],
     "WATCHDOG", [("dialog", 147), ("dialog", 145)]),
    ("quiz", sc_quiz, None,
     edited("QUIZ.SAV") + ["--file-answer", "SAVE1.SAV", "--file-answer", "SAVE2.SAV"],
     "WATCHDOG", [("mark", "quiz"), ("dialog", 149)]),
    ("spaceship", sc_spaceship, None, edited("SHIP.SAV"), "WATCHDOG",
     [("menu", 506), ("mark", "spaceship"), ("dialog", 136), ("mark", "spaceship-screen")]),
    ("conquest", sc_conquest, None, edited("CONQUEST.SAV") + ["--file-answer", "REPLAY.REP"], "EXIT",
     [("mark", n) for n in ("palace-improve", "palace", "newspaper", "conqueror", "replay-play",
                            "end-game", "power-graph", "replay", "rating", "hall-of-fame",
                            "fame-save", "quit")]),
    ("arrival", sc_arrival, None,
     edited("ARRIVAL.SAV") + ["--file-answer", "SAVE1.SAV", "--file-answer", "ARRIVAL.REP"], "EXIT",
     [("mark", n) for n in ("arrival", "newspaper", "end-game", "replay", "fame-save", "quit")]),
    ("pollution", sc_pollution, None, edited("POLLUTE.SAV"), "WATCHDOG", [("menu", 306)]),
    ("unload", sc_unload, None, edited("UNLOAD.SAV"), "WATCHDOG", [("menu", 313)]),
    ("display16", sc_display16, None, ["--display", "16", "--hash-pictures", "1"], "WATCHDOG",
     [("dialog", 666), ("dialog", 148)]),
    ("city", sc_city, None, ["--file-answer", "CAE3540B.SAV"], "WATCHDOG",
     [("mark", "palace"), ("mark", "unit-stack"), ("dialog", 141), ("mark", "city-screen"),
      ("dialog", 140), ("mark", "city-view"), ("dialog", 137), ("dialog", 136)] +
     [("menu", n) for n in range(701, 710)]),
]


# ---- running ----------------------------------------------------------------------------------

def run(variant, name, script, ms, extra):
    rid = "p4-" + name
    for d in (BUILD / "run" / rid, BUILD / "harness" / "game" / rid, BUILD / "frames" / rid):
        if d.exists():
            shutil.rmtree(d)
    (BUILD / "frames" / rid).mkdir(parents=True)
    args = [str(hostbin.program(BUILD, variant, "civ_harness")), "--gamedata", str(BUILD / "gamedata"),
            "--run", str(BUILD / "run" / rid), "--out", str(BUILD / "harness" / "game" / rid),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(ms), "--dump-frames", str(BUILD / "frames" / rid),
            "--dump-from", "100000000", "--oob-allowlist", str(BUILD / "cache" / "oob-allowlist.txt"),
            "--marks", str(HERE / "features.marks")]
    if script is not None:
        args += ["--script", str(script)]
    r = subprocess.run(args + extra, capture_output=True, text=True, errors="replace")
    (BUILD / "harness" / "game" / (rid + ".console.txt")).write_text(r.stdout + r.stderr,
                                                                     encoding="utf-8")
    return r.returncode, rid


def events(rid):
    out = []
    path = BUILD / "harness" / "game" / rid / "events.log"
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        w = line.split(" ", 9)
        if w[0] == "event" and len(w) >= 9:
            out.append((w[6], int(w[7], 16), w[9] if len(w) > 9 else "-"))
    return out


def reached(evs, kind, a):
    for k, v, text in evs:
        if kind == "mark" and k == "mark" and text == a:
            return True
        if kind == "sound" and k == "sound" and text.upper() == str(a).upper():
            return True
        if kind == "menu" and k in ("menu", "accel") and v == a:
            return True
        if kind in ("dialog", "accel") and k == kind and v == a:
            return True
    return False


def result_line(rid):
    log = BUILD / "harness" / "game" / rid / "run.log"
    lines = [l for l in log.read_text(encoding="utf-8").splitlines() if l.startswith("result ")]
    return lines[-1] if lines else ""


def main():
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "CheckedNoObs", "Release", "Asan") else "Checked"
    only = set(argv)
    scripts = BUILD / "p4" / "scripts"
    scripts.mkdir(parents=True, exist_ok=True)
    image = saveedit.load(SAVE)
    check(saveedit.get(image, "humanPlayer") == 1 and saveedit.get(image, "gameTurn") == 23,
          "CAE3540B.SAV: human player civ 1, turn 23 (the edits below assume them)")
    for name, changes in EDITS.items():
        saveedit.edit(SAVE, SAVES / name, changes)
    print("PASS edited saves written to build/p4/saves: %s (each decodes back to its image)"
          % ", ".join(EDITS))
    rids = []
    for name, builder, ms, extra, want, need in SCENARIOS:
        rid = "p4-" + name
        rids.append(rid)
        if only and name not in only:
            continue
        if builder is None:
            path = scripts / (name + ".script")
            Script("p4-%s: no input" % name).write(str(path))
        elif isinstance(builder, str):
            path = HERE / builder
        else:
            s, ms = builder()
            path = scripts / (name + ".script")
            s.write(str(path))
        rc, rid = run(variant, name, path, ms, extra)
        res = result_line(rid)
        check(rc == 0 and res.startswith("result " + want) and " fault_kind 0 " in res,
              "%s: ends with %s, no fault, no unlisted out-of-range record (exit %d)"
              % (rid, want, rc))
        evs = events(rid)
        missing = [("%s %s" % (k, a)) for k, a in need if not reached(evs, k, a)]
        check(not missing, "%s: reaches %d required events%s" % (
            rid, len(need), "" if not missing else " (missing: %s)" % ", ".join(missing)))
    if not only or "retire" in only:
        fame = BUILD / "run" / "p4-retire" / "FAMEHALL.CIV"
        check(fame.exists() and fame.stat().st_size == 0x1D4,
              "p4-retire: famehall.civ absent at the start, written by SaveHallOfFame (0x1D4 bytes)")
    if not only or "fame-reload" in only:
        fame = BUILD / "run" / "p4-fame-reload" / "FAMEHALL.CIV"
        src = BUILD / "run" / "p4-retire" / "FAMEHALL.CIV"
        check(fame.exists() and src.exists() and fame.read_bytes() == src.read_bytes(),
              "p4-fame-reload: the seeded famehall.civ is read back and left unchanged")
    if not only or "conquest" in only:
        rep = BUILD / "run" / "p4-conquest" / "REPLAY.REP"
        check(rep.exists() and rep.stat().st_size > 4000 and b"\r" in rep.read_bytes()[:100],
              "p4-conquest: Write Replay to Disk wrote REPLAY.REP (the 80-column map lines end in CR)")
    if not only or "display16" in only:
        run16 = BUILD / "run" / "p4-display16"
        c16 = [p for p in run16.iterdir() if p.suffix.upper() == ".16C"] if run16.exists() else []
        check(len(c16) > 100 and (run16 / "D200.16C").exists(),
              "p4-display16: the conversion wrote %d .16c files, among them d200.16c (the marker "
              "ConvertArtworkFor16ColorDisplay tests)" % len(c16))
        # the conversions' hashes (port output: each is a picture decoded by the game's LZW
        # decoder and dithered to 16 colours, P4-9)
        (BUILD / "harness" / "pictures16.txt").write_text(
            "".join("%s %s\n" % (p.name.upper(), hashlib.sha256(p.read_bytes()).hexdigest())
                    for p in sorted(c16, key=lambda q: q.name.upper())), encoding="utf-8")
        # the decoder's own output (harness --hash-pictures: LoadGifPicture's pixels at
        # DitherPictureTo16Colors, before dithering): one hash per converted picture
        pics = BUILD / "harness" / "game" / "p4-display16" / "pictures.txt"
        lines = [l for l in (pics.read_text(encoding="utf-8").splitlines() if pics.exists() else [])
                 if l.startswith("picture ")]
        hashed = set(l.split()[1] for l in lines if " sha256 " in l)
        check(len(lines) == len(c16) and len(hashed) == len(c16),
              "p4-display16: the GIF-LZW decoder's output hashed for every converted picture "
              "(%d pictures, %d distinct ids; build/harness/game/p4-display16/pictures.txt)"
              % (len(lines), len(hashed)))
    if not only or ("display16" in only and "earth" in only):
        # prompt 7: "the picture/LZW decoder on every picture of the run's .rsc files (hashes
        # only)": the "decoded" lines (PicDecompress's output for each LoadGifPicture) of the
        # display16 run (the conversion) and the earth run (picture 137, the EARTH map that
        # GenerateWorldMap reads, 1028:0096), against the catalog of civdata*.rsc.  The decoder
        # adds its colorBase to every pixel, so a picture decoded with two bases has two hashes.
        cat = rsc_pictures(BUILD / "gamedata")
        dec = {}
        for r in ("p4-display16", "p4-earth"):
            f = BUILD / "harness" / "game" / r / "pictures.txt"
            for l in (f.read_text(encoding="utf-8").splitlines() if f.exists() else []):
                w = l.split()
                if w[0] == "decoded" and w[4] == "sha256" and len(w) == 8:
                    dec.setdefault((int(w[1]), int(w[7])), set()).add(w[5])
        ids = set(i for i, _ in dec)
        (BUILD / "harness" / "decoded.txt").write_text(
            "".join("%d base %d %s\n" % (k[0], k[1], " ".join(sorted(dec[k]))) for k in sorted(dec)),
            encoding="utf-8")
        check(cat <= ids and all(len(v) == 1 for v in dec.values()),
              "p4-display16, p4-earth: the decoder's output hashed for %d of the %d CvPc pictures "
              "of civdata*.rsc, one hash per picture and colorBase (build/harness/decoded.txt); "
              "not hashed: %s" % (len(cat & ids), len(cat),
                                  " ".join(str(i) for i in sorted(cat - ids)) or "none"))
    outs = [str(BUILD / "harness" / "game" / r) for r in rids
            if (BUILD / "harness" / "game" / r / "events.log").exists()]
    r = subprocess.run([sys.executable, "-B", str(HERE / "features.py"), str(HERE / "features.map")] +
                       outs + ["--out", str(BUILD / "harness" / "features.txt")],
                       capture_output=True, text=True)
    print(r.stdout.strip().splitlines()[-1] if r.stdout.strip() else "features.py failed")
    print("P4_SCENARIOS_OK" if failed == 0 else "P4_SCENARIOS_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
