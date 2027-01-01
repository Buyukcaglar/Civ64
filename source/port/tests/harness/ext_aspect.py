"""ext_aspect.py - "4:3 aspect ratio for 320 x 200 screens" in DOS flows (extension UX3; the user's direction
of 2026-10-16 about 10:21, STATUS.md "User directions"; docs/ext-UX3-record.md; extension UX5, the user's direction of
2026-10-16 about 19:39, docs/ext-UX5-record.md; extension UX5b, the user's revision of 2026-10-17 about 07:00, item 3,
docs/ext-UX5b-record.md).

    C:/Python314/python -B ext_aspect.py [Checked] [--exe HARNESS] [--root DIR] [--port DIR]

The 4:3 option is the default (civ64 and the harness).  Extension UX5 ("4:3 shall be applied to DOS intro and DOS
title screen also when selected"): with the DOS graphics only DOS Birth keeps square pixels whatever the option (its
story, its end fade and black hold, from its start to the setup page); every other 320x200 DOS screen follows the
option: the start-up's black, the credits, the panorama, the logo and title reveal, the title menu (after the intro and
after every return from a title branch, in either graphics), the title's branches (Customize World, the Hall of Fame,
Load), the outro, the setup pages and play.  UX3 kept the intro and the title box square, and D5P (b) made the box
drawn again follow the picture behind it; UX5 supersedes both.  Extension UX5b ("momentarily title screen is squashed
to square aspect and then switches to Birth scenes, this transition shall be seemless"): Birth is square from its first
picture (`show_picture`, O7:1A59, after O7:1A39 faded the title to black), not from its start; a Birth that the core's
Birth end abandons before its first picture is never square.  A switch of the option shows at once (present.c
present_set_options draws the whole client again at the new layout).  Every run is the DOS profile from the start
(--dos-data build\\dosdata --graphics dos --core-input-log 1) with DOS-form host lines (--host-input; X ends the DOS
intro at 1 s, as ext_timeline's custom run):
  fame        --host-size 1920x1080 --presented 2 (the harness default 4:3): v, Return (View Hall of Fame), X at
              8 s (back to the title), l, Return (Load a Saved Game, cancelled by the harness), n, Return (Start a
              New Game), X at 24 s (the Birth skip): the setup page; 32,000 virtual ms
  custom      --host-size 1920x1080 --presented 2: c, Return (Customize World), four Returns (its questions), X at
              21 s (the Birth skip): the setup page; 30,000 virtual ms
  fame_sq, custom_sq   the same with --aspect square
  fame640, fame640_sq  fame at the default 640x480 with --presented 1, 4:3 and square
  fame_win    (extension D5P) fame's start with a Windows-side return: v, Return (the DOS Hall of Fame), the profile
              chord at 7 s, X at 8 s in the Windows graphics (back to the title), the chord at 9 s (the DOS view: the
              title picture again), l, Return (Load cancelled), n, Return, X at 24 s; 32,000 virtual ms at 1920x1080,
              --presented 2
  intro       (extension UX5) the whole DOS intro with no key (the black and the credits, the panorama from about
              28 s, the logo from about 58 s, the title reveal and the box at about 68 s) and the player's switches of
              the 4:3 item (the harness's `policy` command, the system menu's present_set_options): square at 10 s,
              4:3 at 12 s (the credits), at 40 s and 42 s (the panorama), at 60 s and 62 s (the logo), at 70 s and
              71 s (the title box); n, Return at 72 s (Start a New Game), square at 78 s and 4:3 at 79 s in Birth, X at
              83 s (the Birth skip): the setup page; 92,000 virtual ms at 1920x1080, --presented 2
  intro_ref   intro's keys without the switches, --presented 1 (P0)
  earth_fade  (extension UX5b) X at 1 s, e, Return (Play on EARTH), X at 6.7 s: the core's Birth skip and end (about
              7.09 s) while O7:1A39 still fades the title to black (the first picture would come at about 7.19 s): DOS
              Birth abandoned before its first picture (C.8.8), the post-Birth fade of the title, the setup page;
              10,000 virtual ms at 1920x1080, --presented 2
  earth_fade_sq  the same with --aspect square
  fame_sw     (extension UX5b) fame's keys and the profile chord (Ctrl+Shift+Backspace) at 15.6 s and 15.9 s (Windows
              and back while O7:1A39 fades the title: the DOS title 4:3), 16.1 s and 16.5 s (back on Birth's first
              picture: square), 24.3 s and 24.8 s (Windows during the end fade, back on the setup page: 4:3); 32,000
              virtual ms at 1920x1080, --presented 2
Checks:
  1. every run reached its end (exit 0);
  2. fame, custom, fame_win, intro, earth_fade, fame_sw: every 320x200 show's layout (presented.log's `layout SWxSH at
     OX,OY pixel AN/AD`, --presented 2) is 4:3 (6/5: 4x5 blocks, 1280x1000 at 320,40) from the start, square (5x5
     blocks, 1600x1000 at 160,40) from Birth's first picture (UX5b: the first `show_picture` step, O7:1A59, after
     Birth's start `probe SeekSequence enter ra 11E0:01AA`; none for a Birth abandoned before it) to the setup page
     (`setup_page` at the hand-over R:01A8:087C), 4:3 from it; and (intro) square while the option is square; only at
     a switch of the option the shows within TOL_US (the relayout at the next tick) may still have the old layout (no
     tolerance at Birth's picture or the setup page); each 4:3 and square span has a show; every other show (the
     640x480 A frame; the Windows shows between the chords) square;
  3. fame, custom, fame_win, intro, earth_fade, fame_sw: every DOS pointer (`cursor ... pixels ... factors KXxKY`) is made at
     present_pointer_factors of the last shown layout (scale.c present_pointer_factors_of, recomputed here): 4x4
     square, 3x4 4:3; the 4:3 factors seen in each run, the square ones too in intro (the option's switches);
  4. fame_sq, custom_sq, earth_fade_sq: every show square;
  5. P0: the core outputs (run.log's frame, snapshot and result lines, events.log, coreinput.log) and the exit
     status of fame, fame_sq, fame640, fame640_sq, fame_win and fame_sw are equal, those of custom and custom_sq, those
     of intro and intro_ref, and those of earth_fade and earth_fade_sq (the switches are presentation only);
  6. fame640 and fame640_sq: presented.log byte-identical (at 640x480 integer no whole 6/5 pair exists: 4:3 and
     square both give the 2x2 image at 0,40; UX2's finding with the default 4:3);
  7. (D5P) the flows' `title_shape` steps, which name the picture behind the box drawn again (1 the title picture, 0
     the branch's own screen; since UX5 not its shape): fame 0, 0 (the DOS-side returns from the Hall of Fame and the
     cancelled Load), fame_sw the same, fame_win 1, 1 with one `title_picture` (the Windows-side return: the title
     picture), custom, intro and earth_fade none;
  8. (UX5) intro: the hand-over's title box (`title_box`, R:01A8:0494) is reached, and each switch of the option
     outside Birth is shown at once: the first show at or after the switch's time is a VIEW show within TICK_US, at
     the new option's layout; the switches inside Birth (after its first picture) leave it square;
  9. (UX5b) fame, custom, fame_win, intro, earth_fade, fame_sw: from each Birth's start to 1 s after its setup page,
     every 320x200 DOS show fits its content, with no tolerance: before Birth's first picture the screen Birth started
     over (the title, Customize World's screen, the post-Birth fade of an abandoned Birth) 4:3, from it to the setup
     page a Birth picture square, the setup page 4:3, a black frame (presented.log's sha256 of an all-zero 320x200
     frame) either; under the square option everything square; title, Birth (when pictured) and setup shows present,
     and exactly two changes of the shape (none when the Birth was abandoned before its first picture).  On the base
     the title's shows between Birth's start and its first picture are square (the squashed title).
--exe, --root and --port (private runs): the harness, the directory that receives the runs, outputs and scripts
(default build), the port whose build/gamedata, build/dosdata and build/cache are read.  Outputs
<root>/harness/<variant>/aspect/<run>; prints one line per check and EXT_ASPECT_OK or EXT_ASPECT_FAILED=n.  Only
the root is written.
"""
import concurrent.futures
import hashlib
import pathlib
import shutil
import struct
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
IN = BUILD                                 # build/gamedata, build/dosdata, build/cache are read here (--port)
OUT = BUILD                                # runs, outputs and scripts go here (--root)
EXE = None                                 # the harness (--exe; default build/x64/<variant>/civ_harness.exe)
TICK_US = 16667                            # PRESENT_TICK_PERIOD_US (profile.h)
TOL_US = 3 * TICK_US                       # a relayout at the next tick (present.c 5a), with a margin
HOST = (1920, 1080)
SQ = (1600, 1000, 160, 40)                 # 320x200 at 1920x1080, integer, square: 5x5
FT = (1280, 1000, 320, 40)                 # 4:3: 4x5 blocks (scale.c, the whole pair nearest 6/5)
# extension UX5b: presented.log's sha256 of an all-black 320x200 frame (harness.c frame_sha: W and H as 4-byte
# little-endian words, then each XRGB pixel as B, G, R, X: all zero)
BLACK_SHA = hashlib.sha256(struct.pack("<II", 320, 200) + bytes(320 * 200 * 4)).hexdigest()


CHORD = ["hkey down 11 1D ctrl", "hkey down 10 2A ctrl shift", "hkey down 08 0E ctrl shift ch 7F", "hkey up 08 0E",
         "hkey up 10 2A", "hkey up 11 1D"]          # the profile chord (Ctrl+Shift+Backspace), extension D5P


def keys(*pairs):
    """host-form DOS key lines: (ms, key) -> press at ms, release 50 ms later; (ms, "chord"): the profile chord's
    lines 10 ms apart"""
    k = {"X": ("58 2D ch 78", "58 2D"), "Return": ("0D 1C ch 0D", "0D 1C"), "c": ("43 2E ch 63", "43 2E"),
         "v": ("56 2F ch 76", "56 2F"), "l": ("4C 26 ch 6C", "4C 26"), "n": ("4E 31 ch 6E", "4E 31"),
         "e": ("45 12 ch 65", "45 12")}
    out = []
    for ms, name in pairs:
        if name == "chord":
            out += ["at %d %s" % (ms + 10 * j, f) for j, f in enumerate(CHORD)]
            continue
        out.append("at %d hkey down %s" % (ms, k[name][0]))
        out.append("at %d hkey up %s" % (ms + 50, k[name][1]))
    return "\n".join(out) + "\n"


# ---- extension UX5 (begin): the intro run's switches of the 4:3 item (ms, "square" | "4:3") and its keys ----
INTRO_SWITCHES = [(10000, "square"), (12000, "4:3"), (40000, "square"), (42000, "4:3"), (60000, "square"),
                  (62000, "4:3"), (70000, "square"), (71000, "4:3"), (78000, "square"), (79000, "4:3")]
INTRO_KEYS = keys((72000, "n"), (72500, "Return"), (83000, "X"))
# ---- extension UX5 (end) ----
# ---- extension UX5b (begin): fame's keys (X at 1 s, the Hall of Fame and back, Load cancelled, Start a New Game, the
# Birth skip at 24 s) ----
FAME_KEYS = ((1000, "X"), (5000, "v"), (5500, "Return"), (8000, "X"), (11000, "l"), (11500, "Return"), (14000, "n"),
             (14500, "Return"), (24000, "X"))
# ---- extension UX5b (end) ----

HOST_TEXT = {
    "fame": "# ext_aspect fame (UX3): X at 1 s, View Hall of Fame and back, Load cancelled, Start a New Game, the "
            "Birth skip\n" + keys(*FAME_KEYS),
    "custom": "# ext_aspect custom (UX3): X at 1 s, Customize World, four Returns, the Birth skip\n" +
              keys((1000, "X"), (5000, "c"), (5500, "Return"), (8000, "Return"), (9000, "Return"),
                   (10000, "Return"), (11000, "Return"), (21000, "X")),
    "fame_win": "# ext_aspect fame_win (D5P): X at 1 s, View Hall of Fame, the chord, X in the Windows graphics, the "
                "chord, Load cancelled, Start a New Game, the Birth skip\n" +
                keys((1000, "X"), (5000, "v"), (5500, "Return"), (7000, "chord"), (8000, "X"), (9000, "chord"),
                     (11000, "l"), (11500, "Return"), (14000, "n"), (14500, "Return"), (24000, "X")),
    "intro": "# ext_aspect intro (UX5): the whole DOS intro with the 4:3 item switched in the credits, the panorama, "
             "the logo, on the title box and in Birth; Start a New Game, the Birth skip\n" +
             "".join("at %d policy integer %s\n" % s for s in INTRO_SWITCHES) + INTRO_KEYS,
    "intro_ref": "# ext_aspect intro_ref (UX5): intro's keys without the switches (P0)\n" + INTRO_KEYS,
    # extension UX5b
    "earth_fade": "# ext_aspect earth_fade (UX5b): X at 1 s, Play on EARTH, X at 6.7 s: the core's Birth end while "
                  "DOS Birth fades the title to black, before its first picture\n" +
                  keys((1000, "X"), (5000, "e"), (5500, "Return"), (6700, "X")),
    "fame_sw": "# ext_aspect fame_sw (UX5b): fame's keys and the profile chord around Birth's first picture and its "
               "setup page\n" + keys(*sorted(FAME_KEYS + ((15600, "chord"), (15900, "chord"), (16100, "chord"),
                                                           (16500, "chord"), (24300, "chord"), (24800, "chord"))))}


def runs():
    big = ["--host-size", "%dx%d" % HOST, "--presented", "2"]
    return {"fame": ("fame", 32000, big), "fame_sq": ("fame", 32000, big + ["--aspect", "square"]),
            "custom": ("custom", 30000, big), "custom_sq": ("custom", 30000, big + ["--aspect", "square"]),
            "fame640": ("fame", 32000, ["--presented", "1"]),
            "fame640_sq": ("fame", 32000, ["--presented", "1", "--aspect", "square"]),
            "fame_win": ("fame_win", 32000, big),                       # extension D5P
            "intro": ("intro", 92000, big),                             # extension UX5
            "intro_ref": ("intro_ref", 92000, ["--presented", "1"]),    # extension UX5
            "earth_fade": ("earth_fade", 10000, big),                   # extension UX5b
            "earth_fade_sq": ("earth_fade", 10000, big + ["--aspect", "square"]),
            "fame_sw": ("fame_sw", 32000, big)}


RUNS = runs()
failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


def harness(variant):
    return EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")


def scripts():
    return OUT / "aspect" / "scripts"


def outdir(variant, name):
    return OUT / "harness" / variant / "aspect" / name


def execute(variant, name):
    script, ms, opts = RUNS[name]
    r = OUT / "run" / ("aspect-" + name)
    out = outdir(variant, name)
    for d in (r, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    r.parent.mkdir(parents=True, exist_ok=True)
    args = [str(harness(variant)), "--gamedata", str(IN / "gamedata"), "--run", str(r), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(ms), "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
            "--dos-data", str(IN / "dosdata"), "--graphics", "dos", "--core-input-log", "1",
            "--host-input", str(scripts() / (script + ".hostinput"))] + opts
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return name, p.returncode


def lines(path, prefix=None):
    if not path.is_file():
        return None
    ls = path.read_text(encoding="utf-8", errors="replace").splitlines()
    return [l for l in ls if prefix is None or l.startswith(prefix)]


def steps(out):
    """timeline.log `step <seq> <op> frame F us U dos ADDR arg A` -> [(op, us, arg)]"""
    res = []
    for l in lines(out / "timeline.log", "step ") or []:
        p = l.split()
        if len(p) >= 11 and p[3] == "frame" and p[5] == "us" and p[9] == "arg":
            res.append((p[2], int(p[6]), int(p[10])))
    return res


def birth_starts(out):
    return [int(l.split()[-1]) for l in lines(out / "timeline.log", "probe SeekSequence enter ra 11E0:01AA ") or []]


def shows(out):
    """presented.log's tick and view shows -> [(us, w, h, (sw, sh, ox, oy), (an, ad), kind, sha256)]; the layout None
    when the line has none"""
    res = []
    for l in lines(out / "presented.log", "presented ") or []:
        p = l.split()
        if len(p) < 11 or p[2] not in ("tick", "view"):
            continue
        lay = None
        pix = None
        if "layout" in p:
            i = p.index("layout")
            sw, sh = (int(v) for v in p[i + 1].split("x"))
            ox, oy = (int(v) for v in p[i + 3].split(","))
            lay = (sw, sh, ox, oy)
            pix = tuple(int(v) for v in p[i + 5].split("/"))
        res.append((int(p[4]), int(p[8]), int(p[10]), lay, pix, p[2], p[12] if len(p) > 12 else ""))
    return res


def switches(name):
    """the run's switches of the option: [(us, 'sq' | 'ft')] (extension UX5: the intro run's policy commands)"""
    return [(ms * 1000, "sq" if v == "square" else "ft") for ms, v in INTRO_SWITCHES] if name == "intro" else []


# ---- extension UX5b (begin) ----
def birth_spans(out):
    """[(start, picture, setup)] per Birth start (`probe SeekSequence enter ra 11E0:01AA`): its first `show_picture`
    step (O7:1A59) before its setup page and the next start, None when it has none (abandoned before it, C.8.8), and
    its first `setup_page` step (the hand-over R:01A8:087C), None when none"""
    bs = birth_starts(out)
    st = steps(out)
    pics = [us for op, us, _a in st if op == "show_picture"]
    sps = [us for op, us, _a in st if op == "setup_page"]
    res = []
    for i, b in enumerate(bs):
        nb = bs[i + 1] if i + 1 < len(bs) else None
        sp = next((u for u in sps if u >= b and (nb is None or u < nb)), None)
        pic = next((u for u in pics if u >= b and (sp is None or u < sp) and (nb is None or u < nb)), None)
        res.append((b, pic, sp))
    return res
# ---- extension UX5b (end) ----


def markers(out, name):
    """the expected shape's switches: [(us, 'sq' | 'ft', kind)] in time order (extension UX5): the option's state
    (4:3 at the start, then each switch; kind 'opt'), square from each Birth's first picture (UX5b; kind 'birth') to
    the next setup page (kind 'setup')"""
    ev = [(0, "opt", "ft")] + [(us, "opt", v) for us, v in switches(name)]
    ev += [(pic, "birth", None) for _b, pic, _sp in birth_spans(out) if pic is not None]
    ev += [(us, "setup", None) for op, us, _arg in steps(out) if op == "setup_page"]
    ev.sort(key=lambda e: e[0])
    opt = "ft"
    birth = False
    res = []
    for us, kind, v in ev:
        if kind == "opt":
            opt = v
        elif kind == "birth":
            birth = True
        else:
            birth = False
        want = "sq" if birth or opt == "sq" else "ft"
        if not res or res[-1][1] != want:
            res.append((us, want, kind))
    return res


def shape(lay, pix):
    if lay == SQ and pix == (1, 1):
        return "sq"
    if lay == FT and pix == (6, 5):
        return "ft"
    return None


def check_shapes(variant, name):
    out = outdir(variant, name)
    ss = shows(out)
    mk = markers(out, name)
    if not check(len(ss) > 0 and all(s[3] is not None for s in ss),
                 "%s: presented.log has the layout fields (--presented 2; %d shows)" % (name, len(ss))):
        return
    bad = []
    seen = {}
    other = [s for s in ss if (s[1], s[2]) != (320, 200)]
    for us, w, h, lay, pix, _kind, _sha in ss:
        if (w, h) != (320, 200):
            continue
        k = max(i for i in range(len(mk)) if mk[i][0] <= us)
        t, want, mkind = mk[k]
        prev = mk[k - 1][1] if k > 0 else want
        got = shape(lay, pix)
        ok = got == want or (mkind == "opt" and us - t <= TOL_US and got == prev)   # UX5b: no tolerance at Birth
        if got == want:
            seen[k] = want
        if not ok:
            bad.append((us, got, want, t))
    empty = [m for i, m in enumerate(mk) if seen.get(i) != m[1]]
    nsq = len([m for m in mk if m[1] == "sq"])
    pictured = any(pic is not None for _b, pic, _sp in birth_spans(out))     # UX5b: earth_fade has no square span
    check(len(bad) == 0 and len(empty) == 0 and nsq >= (1 if pictured or switches(name) else 0) and mk[0][1] == "ft",
          "%s: the 320x200 shows 4:3 (4x5 at 320,40, pixel 6/5) from the start (the intro, the title box, its branches "
          "and returns, the outro, Birth's fade of the title) and from the setup page, square (5x5 at 160,40) from "
          "Birth's first picture%s; switches %s; %d wrong (first %s), spans without a show %s" % (
              name, " and while the option is square" if switches(name) else "",
              " ".join("%s@%d" % (m[1], m[0]) for m in mk), len(bad), bad[0] if bad else "-", empty or "none"))
    check(all(s[4] == (1, 1) for s in other),
          "%s: the %d other shows (the 640x480 A frame) square" % (name, len(other)))


def cursor_factors_of(w, h, sw, sh):
    x = (2 * sw + w) // (2 * w)
    y = (2 * sh + h) // (2 * h)
    return max(1, min(16, x)), max(1, min(16, y))


def nearest_toward(num, den, toward):
    q = num // den
    r2 = 2 * (num - q * den)
    if r2 > den or (r2 == den and q < toward):
        q += 1
    return q


def pointer_factors(w, h, sw, sh):
    """scale.c present_pointer_factors_of: the visible layout v (w x h laid out sw x sh) and the Windows layout
    (640x480 at the host's integer factor)"""
    k = max(1, min(HOST[0] // 640, HOST[1] // 480))
    wx, wy = cursor_factors_of(640, 480, 640 * k, 480 * k)
    ux = wx
    uy = max(1, min(16, nearest_toward(wy * sh * w, h * sw, wy)))
    if (w, h) == (320, 200):
        bx, by = cursor_factors_of(w, h, sw, sh)
    else:
        bx, by = 2 * wx, 2 * wy
    return max(1, min(16, (bx + ux + 1) // 2)), max(1, min(16, (by + uy + 1) // 2))


def check_pointer(variant, name):
    out = outdir(variant, name)
    last = None
    n = 0
    bad = []
    got = set()
    for l in lines(out / "presented.log") or []:
        p = l.split()
        if l.startswith("presented ") and len(p) >= 11 and p[2] in ("tick", "view") and "layout" in p:
            i = p.index("layout")
            sw, sh = (int(v) for v in p[i + 1].split("x"))
            last = (int(p[8]), int(p[10]), sw, sh)
        elif l.startswith("cursor ") and " pixels " in l and "factors" in p and last is not None:
            kx, ky = (int(v) for v in p[p.index("factors") + 1].split("x"))
            want = pointer_factors(*last)
            n += 1
            got.add((kx, ky))
            if (kx, ky) != want:
                bad.append((p[2], (kx, ky), want))
    need = [(3, 4)] + ([(4, 4)] if switches(name) else [])
    check(n > 0 and len(bad) == 0 and all(f in got for f in need),
          "%s: every DOS pointer made at the shown layout's factors (%d pointers, factors %s, need %s; %d wrong, first "
          "%s)" % (name, n, " ".join("%dx%d" % f for f in sorted(got)), " ".join("%dx%d" % f for f in need), len(bad),
                   bad[0] if bad else "-"))


def check_square(variant, name):
    ss = shows(outdir(variant, name))
    wrong = [s for s in ss if s[4] != (1, 1) or ((s[1], s[2]) == (320, 200) and s[3] != SQ)]
    check(len(ss) > 0 and len(wrong) == 0,
          "%s: --aspect square: every show square (%d shows, %d not)" % (name, len(ss), len(wrong)))


def core(out):
    run = lines(out / "run.log")
    ev = lines(out / "events.log")
    ci = lines(out / "coreinput.log")
    if run is None or ev is None or ci is None:
        return None
    return [l for l in run if l.startswith(("frame ", "snapshot ", "result "))], ev, ci


def check_p0(variant, names, status):
    cs = [core(outdir(variant, n)) for n in names]
    ok = all(c is not None for c in cs) and all(c == cs[0] for c in cs[1:]) and \
        len(set(status[n] for n in names)) == 1
    check(ok, "P0: %s give equal core outputs (run.log frame/snapshot/result, events.log, coreinput.log) and exit "
              "status (%s frame lines)" % (", ".join(names), len(cs[0][0]) if cs and cs[0] is not None else "-"))


def check_identical(variant, a, b):
    pa = outdir(variant, a) / "presented.log"
    pb = outdir(variant, b) / "presented.log"
    ok = pa.is_file() and pb.is_file() and pa.read_bytes() == pb.read_bytes()
    check(ok, "%s and %s: presented.log byte-identical at 640x480 (4:3 and square both the 2x2 image at 0,40; %s "
              "bytes)" % (a, b, pa.stat().st_size if pa.is_file() else "-"))


def check_flow(variant, name):
    """the flow reached what it is for: the branch steps and the setup page"""
    st = steps(outdir(variant, name))
    ops = [s[0] for s in st]
    want = {"fame": ["fame", "title_redraw", "setup_page"], "custom": ["custom", "setup_page"],
            "fame_win": ["fame", "title_picture", "title_redraw", "setup_page"],
            "intro": ["title_box", "setup_page"],
            "earth_fade": ["title_chosen", "setup_page"],                       # extension UX5b
            "fame_sw": ["fame", "title_redraw", "show_picture", "setup_page"]}[name]
    chosen = [s[2] for s in st if s[0] == "title_chosen"]
    check(all(o in ops for o in want) and len(birth_starts(outdir(variant, name))) >= 1,
          "%s: the flow's steps %s and Birth's start present (title choices %s)" % (
              name, " ".join(want), " ".join(str(c) for c in chosen)))
    # extension D5P: the picture behind the box drawn again (since UX5 not its shape)
    shapes = [s[2] for s in st if s[0] == "title_shape"]
    pics = [s[2] for s in st if s[0] == "title_picture"]
    want_sh = {"fame": ([0, 0], []), "custom": ([], []), "fame_win": ([1, 1], [1]), "intro": ([], []),
               "earth_fade": ([], []), "fame_sw": ([0, 0], [])}[name]
    check((shapes, pics) == want_sh,
          "%s: D5P the title redraws' title_shape %s (want %s), title_picture %s (want %s)" % (
              name, shapes or "none", want_sh[0] or "none", pics or "none", want_sh[1] or "none"))


# ---- extension UX5 (begin) ----
def check_switches(variant, name):
    """each switch of the option is shown at once: the first show at or after it a VIEW show within TICK_US, at the
    new option's layout outside Birth, square inside it"""
    out = outdir(variant, name)
    ss = [s for s in shows(out) if (s[1], s[2]) == (320, 200)]
    spans = birth_spans(out)

    def in_birth(us):
        """from a Birth's first picture to its setup page (extension UX5b)"""
        return any(pic is not None and pic <= us and (sp is None or us < sp) for _b, pic, sp in spans)

    res = []
    bad = []
    for us, v in switches(name):
        nxt = [s for s in ss if s[0] >= us]
        want = "sq" if v == "sq" or in_birth(us) else "ft"
        got = shape(nxt[0][3], nxt[0][4]) if nxt else None
        res.append("%s@%d:%s%s" % (v, us, got, "(Birth)" if in_birth(us) else ""))
        if not nxt or nxt[0][5] != "view" or nxt[0][0] - us > TICK_US or got != want:
            bad.append((us, v, nxt[0][:1] + nxt[0][5:] if nxt else None, got, want))
    inb = len([1 for us, _v in switches(name) if in_birth(us)])
    check(len(bad) == 0 and inb == 2 and len(res) == len(INTRO_SWITCHES),
          "%s: each switch of the 4:3 item shown at once (a VIEW show within %d us at the new layout; %d in Birth stay "
          "square): %s; %d wrong (first %s)" % (name, TICK_US, inb, " ".join(res), len(bad), bad[0] if bad else "-"))
# ---- extension UX5 (end) ----


# ---- extension UX5b (begin) ----
def option_at(name, us):
    """the option's shapes allowed at us: the current one, and the previous one within TOL_US after a switch"""
    cur = "ft"
    prev = None
    for t, v in switches(name):
        if t <= us:
            prev = cur if us - t <= TOL_US else None
            cur = v
    return {cur} | ({prev} if prev is not None else set())


def check_seamless(variant, name):
    """check 9: from each Birth's start to 1 s after its setup page every 320x200 DOS show fits its content, with no
    tolerance: before Birth's first picture the screen it started over 4:3, from it to the setup page square, the setup
    page 4:3, a black frame either (under the square option everything square); the kinds present; the shape changes
    twice (none for a Birth abandoned before its first picture)"""
    out = outdir(variant, name)
    ss = [s for s in shows(out) if (s[1], s[2]) == (320, 200)]
    spans = birth_spans(out)
    n = {"title": 0, "Birth": 0, "setup": 0, "black": 0}
    bad = []
    desc = []
    ok_spans = len(spans) >= 1
    for b, pic, sp in spans:
        end = (sp if sp is not None else b) + 1000000
        sn = {"title": 0, "Birth": 0, "setup": 0, "black": 0}
        last = None
        changes = []
        for s in ss:
            us = s[0]
            if us < b or us > end:
                continue
            got = shape(s[3], s[4])
            if s[6] == BLACK_SHA:
                kind = "black"
            elif sp is not None and us >= sp:
                kind = "setup"
            elif pic is not None and us >= pic:
                kind = "Birth"
            else:
                kind = "title"
            sn[kind] += 1
            n[kind] += 1
            opts = option_at(name, us)
            if kind == "black":
                want = {"sq", "ft"}
            elif kind == "Birth":
                want = {"sq"}
            else:
                want = {"sq" if o == "sq" else "ft" for o in opts}
            if got not in want:
                bad.append((us, kind, got))
            if last is not None and got != last:
                changes.append("%s>%s@%d(%s)" % (last, got, us, kind))
            last = got
        need_changes = 0 if pic is None else 2
        ok_spans = ok_spans and sp is not None and sn["title"] > 0 and sn["setup"] > 0 and \
            (sn["Birth"] > 0) == (pic is not None) and len(changes) == need_changes
        desc.append("Birth %d picture %s setup %s: title %d, Birth %d, black %d, setup %d, changes %s" % (
            b, pic if pic is not None else "none (abandoned)", sp, sn["title"], sn["Birth"], sn["black"], sn["setup"],
            " ".join(changes) or "none"))
    check(ok_spans and len(bad) == 0,
          "%s: UX5b: every 320x200 show from Birth's start to its setup page fits its content (the title 4:3 until "
          "Birth's first picture, Birth square, the setup page 4:3, black either; no tolerance): %s; %d wrong (first %s)"
          % (name, "; ".join(desc) or "no Birth", len(bad), bad[0] if bad else "-"))
# ---- extension UX5b (end) ----


def main():
    global IN, OUT, EXE, RUNS
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "Asan") else "Checked"
    while argv:
        a = argv.pop(0)
        if a in ("--exe", "--root", "--port") and argv:
            v = pathlib.Path(argv.pop(0)).resolve()
            if a == "--exe":
                EXE = v
            elif a == "--root":
                OUT = v
            else:
                IN = v / "build"
        else:
            print(__doc__)
            return 2
    RUNS = runs()
    sd = scripts()
    sd.mkdir(parents=True, exist_ok=True)
    for n, t in HOST_TEXT.items():
        (sd / (n + ".hostinput")).write_text(t, encoding="ascii")
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(RUNS)) as ex:
        status = dict(ex.map(lambda n: execute(variant, n), list(RUNS)))
    check(all(rc == 0 for rc in status.values()),
          "the runs %s reached their end (exit %s)" % (", ".join(RUNS), ", ".join("%s %s" % (n, status[n])
                                                                                  for n in RUNS)))
    for n in ("fame", "custom", "fame_win", "intro", "earth_fade", "fame_sw"):
        check_flow(variant, n)
        check_shapes(variant, n)
        check_pointer(variant, n)
        check_seamless(variant, n)                  # extension UX5b
    check_switches(variant, "intro")
    for n in ("fame_sq", "custom_sq", "earth_fade_sq"):
        check_square(variant, n)
    check_p0(variant, ["fame", "fame_sq", "fame640", "fame640_sq", "fame_win", "fame_sw"], status)
    check_p0(variant, ["custom", "custom_sq"], status)
    check_p0(variant, ["intro", "intro_ref"], status)
    check_p0(variant, ["earth_fade", "earth_fade_sq"], status)  # extension UX5b
    check_identical(variant, "fame640", "fame640_sq")
    print("EXT_ASPECT_OK" if failed == 0 else "EXT_ASPECT_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
