"""ext_wl.py - extension WL's input pairs (claude/port/docs/ext-WL-record.md; docs/verify/BRIEF-wl.md 12): host input
made at the windowless canvas's points gives the core exactly what the same actions at the windowed points give.

    C:/Python314/python -B ext_wl.py [Checked] [--only wl-win,wl-dos] [--exe HARNESS] [--root DIR] [--port DIR]

Two pairs, each of a windowed run (A) and a windowless run (B, --windowless 1), both at --host-size 1280x960 with
--dos-data build\\dosdata --core-input-log 1 --presented 1 and --host-input (the 7.8 mode, W16_TIMING_SCRIPT): gate3b
S3's host lines (ext_adapt.py host_form) before T0 = 55,500 ms (turn 1, in play, no dialog: D6f's T), then the case's
mouse actions, 66,000 ms in all; the DOS pair adds the profile chord at 40,000 ms in both runs (the DOS graphics in
play from then on, as D6f's runs).
  wl-win  the Windows graphics: clicks on the Help title of the map window's menu bar (the bar piece B, WL2), on the
          Game Help item of its popup (a float), on the OK button of the message box it opens (a float), on the World
          Map (W) twice (the second in its west part), on the Status window (S), a press and release in a gap of the
          canvas (B only: not delivered, F100), left clicks on two squares of the play map (M: one west of the view's
          centre), a drag from the map whose move and release lie over the World Map's piece (its latched part: the
          move and the release through M's translation)
  wl-dos  the DOS graphics: clicks on the DOS bar's GAME zone (B), on the drop-down's row 1 (Luxuries, command 103; a
          float), on the luxuries box's row 0 (a float), then wl-win's World Map, Status, gap, play map and drag actions
A's points are the frame points on A's layout (the 640x480 frame at k = 2: 2x + 1); B's are the canvas points of the
same frame points through the part that shows them (pwl's arrangement), on the canvas's layout; B's gap point is a
canvas point no part shows, and the drag's move and release are the centre of W's canvas rectangle, A's the frame point
B's latched press maps it to (through M's translation, clamped to the frame).  The points come from B's own facts:
presented.log's `wl` lines (harness.c wl_facts: the arrangement in force at each action's time, the bar's titles, the
popup's items, the windows' buttons) and, in the DOS graphics, presentation-diag's `preskin` places (the DOS bar, the
drop-down's and the box's rows).  B runs again with the points its last run's facts give until they no longer change
(an action whose target is not yet in the facts ends the plan there), at most 7 times; A runs with the final plan.
Compared: coreinput.log (every message the syncs posted, with its virtual time and point), run.log's `frame`,
`snapshot` and `result` lines, events.log and the exit status; the DOS pair also adapt.log's `decide` lines (the DOS
filter stage's decisions, their syncs and rows).  Asserted besides: every action resolved on the part it is meant for
(B's canvas shown at its time), the gap's two lines `events 0` in B's hostinput.log while every other action line put
its event into the ring, B's presented.log `wl shows S pauses 0 arranges A mismatches 0` with S > 0 and (the user's
direction of 2026-10-18 about 06:20 UTC: without scroll bars the play map jumps by a World Map click and by a left click
on the play map) the game's view (`wl view`) moved at both World Map clicks and both play-map clicks, westward at the
west ones.
Prints PASS/FAIL lines and WL_PAIRS_OK checks n or WL_PAIRS_FAILED=n.  Only claude/port/build (or --root) is written.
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
import ext_adapt   # noqa: E402  (host_form, s3_row, trace, first_difference, host_rows, preskin, f6_row, f6_zone)

IN = BUILD                                # build/gamedata, build/dosdata, build/cache are read here (--port)
OUT = BUILD                               # runs, outputs and input files go here (--root)
EXE = None                                # the harness (--exe; default build/x64/<variant>/civ_harness.exe)
T0 = 55500                                # ext_adapt.py D6F_T: in play, no dialog
MS = 66000
SWITCH_MS = 40000                         # ext_adapt.py D6D_SWITCH_MS: the DOS pair's profile chord
HOST = ["--host-size", "1280x960", "--presented", "1"]
FRAME_W, FRAME_H = 640, 480
A_K = 2                                   # A's layout: the 640x480 frame at 1280x960, k = 2, offset 0
TAIL = [(58500, "worldmap", "click", ("frame", (83, 73)), ("piece", 1)),
        (59500, "worldmap-west", "click", ("frame", (20, 73)), ("piece", 1)),
        (60500, "status", "click", ("frame", (83, 300)), ("piece", 2)),
        (61500, "gap", "gap", None, None),
        (62500, "map-west", "click", ("frame", (190, 250)), ("piece", 0)),
        (63500, "map", "click", ("frame", (560, 120)), ("piece", 0)),
        (64500, "drag", "drag", ("frame", (300, 330)), ("piece", 0))]
# the user's direction of 2026-10-18 about 06:20 UTC: the play map jumps by a World Map click and by a left click on the
# play map; these actions must move the game's view (`wl view`), the -west ones to the west
JUMPS = {"worldmap": 0, "worldmap-west": -1, "map-west": -1, "map": 0}
CASES = {
    "wl-win": (False, [(T0, "help-title", "click", ("title", -1), ("piece", 3)),
                       (T0 + 800, "game-help", "click", ("item", "game"), ("float", None)),
                       (T0 + 1800, "ok", "click", ("button", 1), ("float", None))] + TAIL),
    "wl-dos": (True, [(T0, "game-zone", "click", ("dos_zone", 20), ("piece", 3)),
                      (T0 + 800, "lux-row", "click", ("dos_row", "drop_", 1), ("float", None)),
                      (T0 + 1800, "lux-box", "click", ("dos_row", "abox_", 0), ("float", None))] + TAIL),
}
ITERATIONS = 7


def inside(r, p):
    return r[0] <= p[0] < r[2] and r[1] <= p[1] < r[3]


def move(r, dx, dy):
    return (r[0] + dx, r[1] + dy, r[2] + dx, r[3] + dy)


def centre(r):
    return ((r[0] + r[2]) // 2, (r[1] + r[3]) // 2)


def facts(out):
    """presented.log's `wl` lines: {what: [(us, words)]} in file order"""
    d = {"arrange": [], "bar": [], "popup": [], "windows": [], "view": []}
    path = out / "presented.log"
    if path.is_file():
        for l in path.read_text(encoding="utf-8", errors="replace").splitlines():
            w = l.split()
            if len(w) >= 4 and w[0] == "wl" and w[1] in d and w[2] == "us":
                d[w[1]].append((int(w[3]), w[4:]))
    return d


def before(seq, us):
    """the last line of seq written before virtual time us, or None"""
    got = None
    for u, w in seq:
        if u >= us:
            break
        got = w
    return got


def parse_arrange(w):
    """a `wl arrange` line's words -> dict (harness.c wl_facts)"""
    k = [0]

    def word():
        k[0] += 1
        return w[k[0] - 1]

    def num():
        return int(word())

    def rect():
        return (num(), num(), num(), num())

    def rects(n):
        return [rect() for _ in range(max(n, 0))]

    a = {}
    while k[0] < len(w):
        key = word()
        if key in ("showing", "active", "paused", "left"):
            a[key] = num()
        elif key == "canvas":
            a["cw"], a["ch"] = num(), num()
        elif key == "layout":
            a["layout"] = tuple(num() for _ in range(6))        # w h kx ky ox oy
        elif key == "piece":
            i, on, src, dx, dy = num(), num(), rect(), num(), num()
            _c = word()
            client = rect()
            _v = word()
            nvis = num()
            a.setdefault("pieces", {})[i] = {"on": on, "src": src, "d": (dx, dy), "client": client, "nvis": nvis,
                                             "vis": rects(nvis)}
        elif key == "barpiece":                # extension WL2: the bar piece B (3) and S's inserted rows
            on, src, dx, dy = num(), rect(), num(), num()
            a.setdefault("pieces", {})[3] = {"on": on, "src": src, "d": (dx, dy), "client": src, "nvis": 0,
                                             "vis": []}
            _s = word()
            a["s_cut"], a["s_ext"] = num(), num()
        elif key == "bar":
            a["bar"] = rect()
            _v = word()
            a["nbarvis"] = num()
            a["barvis"] = rects(a["nbarvis"])
        elif key == "floats":
            a["floats"] = [{"src": rect(), "anchor": num(), "d": (num(), num())} for _ in range(num())]
        else:
            raise ValueError("wl arrange: unexpected %r" % key)
    return a


def piece_shows(a, k, f):
    """wl.c piece_shows: frame point f in piece k's visible parts"""
    p = a["pieces"][k]
    if k == 3:                                 # extension WL2: the bar piece
        return (a["nbarvis"] < 0 and inside(a["bar"], f)) or any(inside(r, f) for r in a["barvis"])
    if p["nvis"] < 0 and inside(p["client"], f):
        return True
    return any(inside(r, f) for r in p["vis"])


def piece_cv(a, k):
    """wl.c piece_cv (extension WL2): S with its inserted rows, the bar across the canvas"""
    p = a["pieces"][k]
    c = move(p["src"], *p["d"])
    if k == 2:
        c = (c[0], c[1], c[2], c[3] + a.get("s_ext", 0))
    elif k == 3:
        c = (0, c[1], a["cw"], c[3])
    return c


def cv_to_frame(a, k, c):
    """wl.c cv_to_frame (extension WL2)"""
    p = a["pieces"][k]
    fx, fy = c[0] - p["d"][0], c[1] - p["d"][1]
    cut, ext = a.get("s_cut", 0), a.get("s_ext", 0)
    if k == 2 and ext > 0 and fy >= cut:
        fy = fy - ext if fy - ext >= cut else cut - 32 + (fy - cut) % 32
    elif k == 3 and fx >= p["src"][2]:
        fx = p["src"][2] - 1
    return fx, fy


def part_of_frame(a, f):
    """the part showing frame point f: the topmost float holding it, else the piece whose visible parts hold it"""
    for i in reversed(range(len(a["floats"]))):
        if inside(a["floats"][i]["src"], f):
            return ("float", i)
    for k in range(4):
        p = a["pieces"].get(k)
        if p and p["on"] and inside(p["src"], f) and piece_shows(a, k, f):
            return ("piece", k)
    return None


def part_of_canvas(a, c):
    """wl.c pwl_point's choice for canvas point c: the topmost float, else the piece (None: a gap)"""
    for i in reversed(range(len(a["floats"]))):
        fl = a["floats"][i]
        if inside(move(fl["src"], *fl["d"]), c):
            return ("float", i)
    for k in range(4):
        p = a["pieces"].get(k)
        if p and p["on"] and inside(piece_cv(a, k), c):
            f = cv_to_frame(a, k, c)
            return ("piece", k) if piece_shows(a, k, f) else None
    return None


def shift(a, part, f=None):
    if part[0] == "float":
        return a["floats"][part[1]]["d"]
    d = a["pieces"][part[1]]["d"]
    if part[1] == 2 and f is not None and a.get("s_ext", 0) > 0 and f[1] >= a.get("s_cut", 0):
        d = (d[0], d[1] + a["s_ext"])         # extension WL2: S's rows below the cut
    return d


def on_layout(a, p):
    """the host pixel whose point on the shown frame's layout is p (the middle of its k x k square)"""
    _w, _h, kx, ky, ox, oy = a["layout"]
    return ox + kx * p[0] + kx // 2, oy + ky * p[1] + ky // 2


def a_host(f):
    return A_K * f[0] + A_K // 2, A_K * f[1] + A_K // 2


def target_point(fx, target, t):
    """the frame point of an action's target in the facts in force at t (ms), or (None, the reason)"""
    us = t * 1000
    kind = target[0]
    if kind == "frame":
        return target[1], None
    if kind == "title":
        w = before(fx["bar"], us)
        if not w or len(w) < 2 or int(w[1]) < 1:
            return None, "no menu bar"
        n = int(w[1])
        i = target[1] % n
        r = tuple(int(x) for x in w[2 + 4 * i:6 + 4 * i])
        return centre(r), None
    if kind == "item":
        w = before(fx["popup"], us)
        if not w:
            return None, "no popup open"
        for j in range(len(w) - 7):
            if w[j] == "item" and target[1] in w[j + 3].lower():
                return centre(tuple(int(x) for x in w[j + 4:j + 8])), None
        return None, "no item %r in the popup" % target[1]
    if kind == "button":
        w = before(fx["windows"], us)
        for j in range(len(w or []) - 5):
            if w[j] == "button" and int(w[j + 1]) == target[1]:
                return centre(tuple(int(x) for x in w[j + 2:j + 6])), None
        return None, "no button %d shown" % target[1]
    one = fx.get("preskin", {})
    if kind == "dos_zone":
        if one.get("bar_on") != 1:
            return None, "no DOS bar"
        return ext_adapt.f6_zone(one, target[1]), None
    if kind == "dos_row":
        p = target[1]
        if one.get(p + "h", 0) <= 0:
            return None, "no %s places" % p
        if p == "drop_" and one.get("drop_rows") not in (9, 10):
            return None, "the drop-down is not GAME's (%s rows)" % one.get("drop_rows")
        if p == "abox_" and one.get("abox_pair") != 4:
            return None, "the A box is not the luxuries box (pairing %s)" % one.get("abox_pair")
        return ext_adapt.f6_row(one, p, target[2]), None
    return None, "unknown target %r" % (target,)


def gap_point(a):
    """a canvas point no part shows, with its neighbours 4 pixels away; the bottom left first.  Where the canvas has
    no such gap (E5 staging: at the harness's layout the column is 443 rows of M's 445), a point of the layout's
    black border above the canvas (or left of it), outside the canvas: a press there is not delivered either (F100)"""
    for y in range(a["ch"] - 5, 4, -8):
        for x in range(5, a["cw"] - 5, 8):
            if all(part_of_canvas(a, (x + u, y + v)) is None for u in (-4, 0, 4) for v in (-4, 0, 4)):
                return (x, y)
    _w, _h, kx, ky, ox, oy = a["layout"]
    if oy >= 4 * ky:
        return (a["cw"] // 2, -(oy // ky) // 2)
    if ox >= 4 * kx:
        return (-(ox // kx) // 2, a["ch"] // 2)
    return None


def plan(fx, actions):
    """(A's lines, B's lines, [(name, part, frame point, canvas point)], B's gap line indexes, the first reason an
    action could not be made or None); the lines are (t, form); an unresolved action ends the plan"""
    a_lines, b_lines, made, gaps = [], [], [], []
    for t, name, kind, target, want in actions:
        w = before(fx["arrange"], t * 1000)
        if w is None:
            return a_lines, b_lines, made, gaps, "%s: no arrangement before %d ms" % (name, t)
        a = parse_arrange(w)
        showing = a.get("showing") == 1
        if kind == "gap":
            g = gap_point(a) if showing else None
            if g is None:
                return a_lines, b_lines, made, gaps, "%s: no gap on the canvas (showing %d)" % (name, showing)
            h = on_layout(a, g)
            gaps += [len(b_lines), len(b_lines) + 1]
            b_lines += [(t, "hmouse ldown %d %d" % h), (t + 50, "hmouse lup %d %d" % h)]
            made.append((name, None, None, g))
            continue
        f, why = target_point(fx, target, t)
        if f is None:
            return a_lines, b_lines, made, gaps, "%s: %s" % (name, why)
        part = part_of_frame(a, f) if showing else ("frame", 0)
        if part is None:
            return a_lines, b_lines, made, gaps, "%s: frame point %s not on the canvas" % (name, f)
        if showing:
            d = shift(a, part, f)
            c = (f[0] + d[0], f[1] + d[1])
            if part_of_canvas(a, c) != part:
                return a_lines, b_lines, made, gaps, "%s: canvas point %s covered (%s)" % (name, c,
                                                                                         part_of_canvas(a, c))
        else:
            c = f
        hb, ha = on_layout(a, c), a_host(f)
        if kind == "click":
            a_lines += [(t, "hmouse move %d %d" % ha), (t, "hmouse ldown %d %d" % ha), (t + 50, "hmouse lup %d %d" % ha)]
            b_lines += [(t, "hmouse move %d %d" % hb), (t, "hmouse ldown %d %d" % hb), (t + 50, "hmouse lup %d %d" % hb)]
            made.append((name, part, f, c))
        else:                                  # the drag: its move and release over W's piece, through the press's part
            if not showing:
                return a_lines, b_lines, made, gaps, "%s: the canvas not shown" % name
            pw = a["pieces"][1]
            c2 = centre(move(pw["src"], *pw["d"]))
            if part_of_canvas(a, c2) != ("piece", 1):
                return a_lines, b_lines, made, gaps, "%s: W's centre %s not W's on the canvas" % (name, c2)
            f2 = (min(max(c2[0] - d[0], 0), FRAME_W - 1), min(max(c2[1] - d[1], 0), FRAME_H - 1))
            ha2, hb2 = a_host(f2), on_layout(a, c2)
            a_lines += [(t, "hmouse move %d %d" % ha), (t, "hmouse ldown %d %d" % ha),
                        (t + 100, "hmouse move %d %d" % ha2), (t + 200, "hmouse lup %d %d" % ha2)]
            b_lines += [(t, "hmouse move %d %d" % hb), (t, "hmouse ldown %d %d" % hb),
                        (t + 100, "hmouse move %d %d" % hb2), (t + 200, "hmouse lup %d %d" % hb2)]
            made.append((name, part, f, c, f2, c2))
        if want is not None and (part[0] != want[0] or (want[1] is not None and part[1] != want[1])):
            return a_lines, b_lines, made, gaps, "%s: on %s, meant for %s" % (name, part, want)
    return a_lines, b_lines, made, gaps, None


def route(dos):
    """S3's host lines before T0 (and the DOS pair's profile chord): [(t, form)]"""
    script, _ms, extra = ext_adapt.s3_row()
    lines = [(t, f) for t, f in ext_adapt.host_form(script) if t < T0]
    if dos:
        lines += [(SWITCH_MS + 10 * j, f) for j, f in enumerate(ext_adapt.PROFILE)]
    return sorted(lines, key=lambda x: x[0]), extra


def write_input(path, lines, title):
    """the host-input file (stable time order); returns the file line of each line, by its index"""
    order = sorted(range(len(lines)), key=lambda i: lines[i][0])
    text = ["# ext_wl.py: %s" % title] + ["at %d %s" % lines[i] for i in order]
    path.write_text("\n".join(text) + "\n", encoding="utf-8")
    return {i: 2 + k for k, i in enumerate(order)}


def execute(variant, name, host_input, extra, windowless):
    run = OUT / "run" / ("wl-" + name)
    out = OUT / "harness" / variant / "wl" / name
    for d in (run, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)
    exe = EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    args = [str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(run), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(MS), "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
            "--dos-data", str(IN / "dosdata"), "--core-input-log", "1", "--host-input", str(host_input)]
    args += HOST + extra + (["--windowless", "1"] if windowless else [])
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return out, p.returncode


def decides(out):
    """adapt.log's decide lines"""
    path = out / "adapt.log"
    if not path.is_file():
        return []
    return [l for l in path.read_text(encoding="utf-8", errors="replace").splitlines() if l.startswith("decide ")]


def wl_end(out):
    path = out / "presented.log"
    if not path.is_file():
        return None
    return next((l.split() for l in path.read_text(encoding="utf-8", errors="replace").splitlines()
                 if l.startswith("wl shows ")), None)


def all_facts(out):
    fx = facts(out)
    fx["preskin"] = {k: v[0] for k, v in ext_adapt.preskin(out).items() if v}
    return fx


def run_case(variant, name):
    """B until its plan is a fixed point, then A: (the result dict)"""
    dos, actions = CASES[name]
    base, extra = route(dos)
    work = OUT / "wl"
    work.mkdir(parents=True, exist_ok=True)
    fx = {"arrange": [], "bar": [], "popup": [], "windows": [], "view": [], "preskin": {}}
    used = None
    history = []
    fixed = False
    for it in range(ITERATIONS + 1):
        a_lines, b_lines, made, gaps, why = plan(fx, actions)
        key = (b_lines, a_lines)
        if used is not None and key == used[0]:
            fixed = True                       # the last run's facts give the points it ran with
            break
        if it == ITERATIONS:
            break
        path = work / ("%s-b.hostinput" % name)
        nums = write_input(path, base + b_lines, "%s B (--windowless 1), iteration %d" % (name, it))
        b_out, rc_b = execute(variant, name + "-b", path, extra, True)
        history.append((it, len(made), why))
        used = (key, made, gaps, why, nums, len(base), b_out, rc_b)
        fx = all_facts(b_out)
    if not fixed or why is not None:
        return {"name": name, "converged": False, "history": history, "why": why, "made": made}
    (b_lines, a_lines), made, gaps, why, nums, nbase, b_out, rc_b = used
    path = work / ("%s-a.hostinput" % name)
    write_input(path, base + a_lines, "%s A (windowed)" % name)
    a_out, rc_a = execute(variant, name + "-a", path, extra, False)
    return {"name": name, "converged": True, "history": history, "why": why, "made": made, "gaps": gaps,
            "nums": nums, "nbase": nbase, "nb": len(b_lines), "a": (a_out, rc_a), "b": (b_out, rc_b), "dos": dos,
            "fx": fx}


def main():
    global IN, OUT, EXE
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "Release") else "Checked"
    only = list(CASES)
    k = 0
    while k < len(argv):
        if argv[k] == "--only" and k + 1 < len(argv):
            only = [c for c in argv[k + 1].split(",") if c in CASES]
            k += 2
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
    if not (IN / "dosdata" / "CIV.EXE").exists():
        print("ext_wl.py: build\\dosdata\\CIV.EXE missing")
        return 2
    failed = 0
    n = 0

    def report(ok, text):
        nonlocal failed, n
        n += 1
        print(("PASS " if ok else "FAIL ") + text)
        if not ok:
            failed += 1

    with concurrent.futures.ThreadPoolExecutor(max_workers=len(only)) as ex:
        results = list(ex.map(lambda c: run_case(variant, c), only))
    for r in results:
        name = r["name"]
        hist = ", ".join("%d: %d actions%s" % (i, m, "" if w is None else " (" + w + ")") for i, m, w in r["history"])
        report(r["converged"] and r["why"] is None and len(r["made"]) == len(CASES[name][1]),
               "%s: B's points a fixed point of its own facts, every action made (runs %s)%s" % (
                   name, hist, "" if r["why"] is None else ": " + r["why"]))
        if not r["converged"]:
            continue
        desc = []
        for m in r["made"]:
            if m[1] is None:
                desc.append("%s canvas %s" % (m[0], m[3]))
            elif len(m) == 6:
                desc.append("%s %s frame %s canvas %s, to canvas %s (frame %s)" % (m[0], m[1], m[2], m[3], m[5], m[4]))
            else:
                desc.append("%s %s frame %s canvas %s" % (m[0], m[1], m[2], m[3]))
        report(True, "%s: the actions: %s" % (name, "; ".join(desc)))
        (a_out, rc_a), (b_out, rc_b) = r["a"], r["b"]
        ta, tb = ext_adapt.trace(a_out), ext_adapt.trace(b_out)
        diff = ext_adapt.first_difference(ta, tb) if ta is not None and tb is not None else "no trace"
        report(diff is None and rc_a == rc_b and rc_a == 0,
               "%s: B (windowless) equals A (windowed): coreinput %d, frames %d, snapshot/result %d, events %d; exit %d, "
               "%d%s" % (name, len((ta or {}).get("coreinput", [])), len((ta or {}).get("frames", [])),
                         len((ta or {}).get("state", [])), len((ta or {}).get("events", [])), rc_a, rc_b,
                         "" if diff is None else ": first difference " + diff))
        mouse = [l for l in (ta or {}).get("coreinput", []) if len(l.split()) > 4 and l.split()[4] in
                 ("0200", "0201", "0202") and int(l.split()[2]) >= T0 * 1000]
        report(len(mouse) > 0, "%s: A's actions posted %d mouse messages from T0 (compared above)" % (name, len(mouse)))
        if r["dos"]:
            da, db = decides(a_out), decides(b_out)
            report(da == db and len(da) > 0, "%s: adapt.log's decisions equal (%d)%s" % (
                name, len(da), "" if da == db else ": first difference %s | %s" % next(
                    ((x, y) for x, y in zip(da + ["(none)"] * len(db), db + ["(none)"] * len(da)) if x != y),
                    ("-", "-"))))
        rows = {line: ev for line, _form, ev, _cmd in ext_adapt.host_rows(b_out)}
        nb0 = r["nbase"]
        gap_lines = [r["nums"][nb0 + g] for g in r["gaps"]]
        act_lines = [r["nums"][nb0 + i] for i in range(r["nb"]) if i not in r["gaps"]]
        report(all(rows.get(l) == 0 for l in gap_lines) and all(rows.get(l, 0) >= 1 for l in act_lines),
               "%s: B's gap press and release put no event into the ring (lines %s: %s), every other action line did "
               "(%d lines)" % (name, gap_lines, [rows.get(l) for l in gap_lines], len(act_lines)))
        # the user's direction of 2026-10-18 about 06:20 UTC: the World Map click and the left click on the play map
        # jump the play map (B's `wl view` before the action and 900 ms after it; A's equal core outputs above)
        acts = {a[1]: a[0] for a in CASES[name][1]}
        jumps = []
        ok = True
        for act, west in JUMPS.items():
            t = acts[act]
            v0 = before(r["fx"]["view"], t * 1000)
            v1 = before(r["fx"]["view"], (t + 900) * 1000)
            if not v0 or not v1 or v0[9] != "1" or v1[9] != "1":
                ok = False
                jumps.append("%s: no view" % act)
                continue
            dx = (int(v1[1]) - int(v0[1])) % 2560
            dx = dx - 2560 if dx >= 1280 else dx
            dy = int(v1[3]) - int(v0[3])
            ok = ok and (dx, dy) != (0, 0) and (west == 0 or dx < 0)
            jumps.append("%s %+d,%+d" % (act, dx, dy))
        report(ok, "%s: the play map jumped at the World Map clicks and the left clicks on the play map (B's view, "
               "world pixels: %s)" % (name, "; ".join(jumps)))
        e = wl_end(b_out)
        ok = e is not None and len(e) >= 9 and int(e[2]) > 0 and e[4] == "0" and e[8] == "0"
        report(ok, "%s: B's canvas shown, never paused, every canvas as defined (%s)" % (
            name, " ".join(e) if e else "no `wl shows` line"))
    print("WL_PAIRS_OK checks %d" % n if failed == 0 else "WL_PAIRS_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
