"""ext_zoom.py - the zoomed frames of extension M in the Windows profile and, from extension D6d, in the DOS
profile and with profile switches (claude/port/docs/verify/ext-d1-draft-D.md 16.3; Z-1, Z-2 determinism, 7.4,
A-6, RV1-5).

    C:/Python314/python -B ext_zoom.py [Checked] [--update] [--only NAME,...] [--profiles win,dos,sw]
                                      [--sizes WxH,...] [-j N] [--exe HARNESS] [--root DIR] [--port DIR]

Runs scenarios.py's `new` (new-game.script), `load` (load-save.script) and `orders` (unit orders by
input: the map after moves; scenarios.py has no row named `input`) and the soak S4 (soak.script from
CAE3540B.SAV) at the named host sizes and policies
    640x480 integer (k = 1), 1280x960 integer (k = 2), 1920x1440 integer (k = 3, the user's case),
    2560x1600 fit sharp, 1366x768 fit nearest
with `--zoom -1` and `--zoom +1` from the start (--presented 1, --profile-samples 5000); the soak (392.5 s of
virtual time, minutes per run) at 1920x1440 only.  For each combination (extension D6d):
  win  the Windows profile, twice: a without the DOS profile (the goldens' run, as before D6d), b with
       --dos-data build\\dosdata (the DOS profile registered, hidden);
  dos  the DOS profile shown (--dos-data build\\dosdata --graphics dos): a at every size of the three scenarios
       (its goldens), b as well at 1920x1440 (the determinism of the DOS layer's shows, Z-2); not the soak;
  sw   --dos-data build\\dosdata --switch-every 997, once, at 1920x1440 (the three scenarios and the soak).
The DOS profile's soak is the sw run's (its layer samples against win b's, below); the matrix keeps the section's
cost at about 1.6 times D6c's (ext-D6d-record.md "Tests").
Run ids zoom-<scenario>-<size>-<policy>-<level>-<a|b> (win), zoomdos-...-<a|b> and zoomsw-...-a (build/run),
outputs build/harness/<variant>/zoom/<the run id without its zoom prefix, dos- and sw- prefixed>.

Checks per combination:
  * determinism (Z-2, 7.4): the win runs' presented.log shows carry the same zoom fields (`zoom L view CWxCH
    view_sha256 SHA`) at the same virtual times, the same sequence (so the hidden DOS profile changes nothing
    shown); the same for the two dos runs;
  * the layer was drawn (at least one show with zoom fields) in each, and no `zoom refused` line;
  * the goldens (tests/harness/ext-zoom-golden.txt): at each sample time (every 5,000 ms of virtual
    time from 5,000 ms to the run's end) the view_sha256 of the last zoomed show at or before it,
    as `scenario size policy level ms sha` (the Windows profile, run a) and `dos scenario size policy level ms
    sha` (the DOS profile, run a).  The goldens are presentation hashes, never core fixtures (base prompt 2.3).
    --update writes them (after a review of the run);
  * the profile switches (RV1-5, the dos and sw runs): profiles.log has no `refused` switch; the sw run made at
    least one switch, the dos runs started in the DOS profile;
  * the layer samples (7.4, A-6): profiles.log's `map windows SHA` and `map dos SHA` at each sample time are the
    same in win b, dos a and sw (and `map windows` in win a): the Windows layer and the DOS layer do not depend on
    which profile was shown, with or without switching.  Every compared run has the same sample times, and the
    sw run has at least one sample with both maps.
Extension MZ (the user's report of 2026-10-16: at -1 the game's centring left the unit off the centre after a visit
near a pole; ext-MZ-record.md): two runs per profile (win: the Windows profile; dos: --dos-data build\\dosdata and
the profile chord at 40,000 ms, in play) of S3 (new-game.script) in host form at 1920x1440 with --zoom -1 and, in
turn 2, ring clicks at the client's bottom (59,400 and 60,100 ms: the game centres its view near the south pole), at
its top (60,800 ms: back to mid-latitudes), S3's Space (61,000 ms: the next unit) and the key C (61,500 ms):
  centre-pole  to 60,500 ms: the pole rule 11.2 (the layer's bottom at the south pole; the view's centre south of
               the client's centre by the rows the rule refuses);
  centre-mid   to 62,000 ms: the view's centre, in mid-latitudes, at the client's centre within the even origin's
               one world pixel (before MZ the layer kept the pole visit's offset: four squares south).
Checked from presentation-diag.log (`map`, `view`, `layer`, `origin`, ring_press, ring_refused); the two profiles'
geometries equal (7.4); the dos runs switched (profiles.log, no refusal).  One `ZOOM centre` line per run.
Extension MZW (the user's request of 2026-10-16: the World Map's rectangle follows the zoom level; ext-MZW-record.md):
the same runs check the World Map's last patch (presentation-diag.log `smrect`, `smframe`, `smimage` and the smrect_
counts): its rectangle is the layer's area (origin, Wl x Hl) on the World Map's image framed as the core frames its
view, it contains the core's frame (-1: larger), the core's frame was hidden and the border drawn, no pixel unknown,
no frame size refused.
Extension MZI (the user's report of 2026-10-16: at +1 the game's centring left the Cavalry of MZTEST.SAV 3.4 squares east
and 1.9 south of the centre; ext-MZI-record.md): MZTEST.SAV made again from CAE3540B.SAV (saveedit, MZI_EDITS: the decoded
images equal), loaded from the title menu, at 1920x1440 in the Windows profile (win) and in the DOS profile from the start
(dos: --dos-data build\\dosdata --graphics dos).  The keys runs: one wheel step in at 25,500 ms near the client's top
(the layer around the pointer), then w, c (core-form key presses) from 26,000 ms; the clicks runs: --zoom +1, World Map
clicks that centre the game's view on column 0 (the view crosses the date line) and on column 91 (= 11; the request's
column beyond the wrap):
  wheel      to 25,900 ms: the wheel's anchor holds (the Militia more than a square from the client's centre);
  c          to 26,900 ms: C on the Militia (the game's view does not move): its square at the client's centre;
  legion2    to 29,900 ms: w to Legion 2 (41,24, one column inside the game's view; the game does not recentre): the
             edge limit, the layer at the game view's west edge with the unit one square inside it, centred vertically;
  cavalry    to 31,900 ms: the game centres on the Cavalry (13,43): its square at the client's centre;
  dateline   to 25,900 ms: the requested square 80,25 (column 0) at the client's centre, the layer across the date line;
  dateline2  to 26,900 ms: the requested square 91,37 at the client's centre (the copy nearest to the view, column 11).
"At the client's centre": the square's centre within one world pixel of it (presentation-diag.log `view`, `layer`,
`origin`, `centre_view`, `centre_unit`); the layer inside the game's view; the two profiles' geometries equal.  One
`ZOOM mzi` line per run.
Extension MZS (the user's MZW-8 report of 2026-10-16: an open menu at -1 and +1 cast a black block over the map;
ext-MZS-record.md): with civ64's own layout (--fit-layout 1, F103: the map client 168,40 453 x 421, whose port bitmap is
454 x 421; the default harness layout hid the defect), MZTEST.SAV loaded from the title menu at 1920x1440 with --zoom -1
and --zoom +1, in the Windows profile (win) and the DOS profile from the start (dos), --dump-presented: the Advisors
menu (Alt+A at 25,600 ms, Escape twice from 26,800 ms), then Find City (Ctrl+F, dialog 131, at 28,000 ms; closed at
29,200 ms by a click on its Cancel button, 422,364: Escape does not close that list dialog).  Each sample, the last
zoomed view (view-N.bmp) in its window: menu (25,900..26,800 ms), menu-closed (27,300..28,000), dialog (28,000..29,200:
the modal dialog stops the map's animation, so this is the view that drew it), dialog-closed (29,500..30,500), at or
after the popup's or the dialog's event for the first and third, has no 32 x 32 host-pixel square inside the
layer (presentation-diag.log `layer`) of black pixels that none of the views of 24,600..25,600 ms (before the menu)
shows black: the defect's block (the layer drawing M's covered pixels black at the zoom's scale and place) is such a
square; the menu's shadow, text, outlines, the units' blinking and the ocean's twinkles are not.  Also: the popup and
dialog 131 events in their windows and the dialog's window gone after the click (events.log `windows`), the map
client and level (presentation-diag.log), the dos runs
started in the DOS profile.  One `ZOOM mzs` line per run; the dumps are deleted, but the samples of a failed run.
Extension D6e (draft D 2 and 5.8 "not zoomed", 19's rule coverage; ext-D6e-record.md): the DOS profile's small
map is not zoomed.  profiles.log's `smmap SHA` (the DOS small map's model: one DOS colour per square, without the
frame's outline or MZW's zoom area) at each sample time is the same in every run of a combination that has it (win
b, dos a and b, sw: whichever profile is shown) and the same at -1 as at +1 (the same scenario, size, policy,
profile and copy, at the same sample times: the core's run does not depend on the level, P0).  One `ZOOM not
zoomed` line when a pair differs; the ZOOM_OK line counts the pairs and their samples.
Prints one line per combination, then ZOOM_OK or ZOOM_FAILED=n.  Only claude/port/build (and, with
--update, the golden file) is written.  --profiles: the profiles run (default all three; the goldens of a
profile not run are kept by --update); --sizes: the host sizes run (default all; --update then needs them all).  --exe, --root and --port (private runs): the harness, the directory that
receives the runs, outputs, saves and scripts (default build), the port whose build/gamedata, build/dosdata and
build/cache are read (as ext_p0.py's).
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
import ext_p0      # noqa: E402

GOLDEN = HERE / "ext-zoom-golden.txt"
SIZES = [("640x480", "integer", []), ("1280x960", "integer", []), ("1920x1440", "integer", []),
         ("2560x1600", "fit-sharp", ["--scale-mode", "fit", "--filter", "sharp"]),
         ("1366x768", "fit-nearest", ["--scale-mode", "fit", "--filter", "nearest"])]
LEVELS = ["-7", "+7"]   # half and double (unit ZF: the levels between since 2026-12-22)
SCENARIOS = ["new", "load", "orders"]
SOAK = ("s4", "soak.script", 1500000, ["--file-answer", "CAE3540B.SAV"])
SAMPLE_MS = 5000
SOAK_SIZE = "1920x1440"     # the soak at the user's case only (a soak run takes minutes)
# ---- extension D6d: the profiles of a combination, their copies and options ----
PROFILES = ("win", "dos", "sw")
SWITCH_MS = "997"
IN = BUILD                  # gamedata, dosdata and cache are read here (--port)
OUT = BUILD                 # runs and outputs go here (--root)
EXE = None                  # the harness (--exe)


def copies(prof, run, size):
    """[(copy, options)] of a profile in the combination of run and size (DOSDATA as set; the matrix above)"""
    dos = ["--dos-data", str(IN / "dosdata")]
    soak = run.kind == "soak"
    if prof == "win":
        return [("a", []), ("b", dos)]
    if prof == "dos":
        if soak:
            return []
        g = dos + ["--graphics", "dos"]
        return [("a", g), ("b", g)] if size == SOAK_SIZE else [("a", g)]
    return [("a", dos + ["--switch-every", SWITCH_MS])] if size == SOAK_SIZE else []
# ---- end of extension D6d ----


def runs():
    by_name = {r.name: r for r in ext_p0.runs()}
    out = [by_name[n] for n in SCENARIOS]
    name, script, ms, extra = SOAK
    out.append(ext_p0.Run(name, HERE / script, ms, list(extra), False, "soak"))
    return out


def tag(run, size, policy, level, copy, prof="win"):
    t = "%s-%s-%s-%s-%s" % (run.name, size, policy, "m1" if level == "-7" else "p1", copy)
    return t if prof == "win" else "%s-%s" % (prof, t)


def execute(variant, run, size, policy, popts, level, copy, prof="win", popt=()):
    t = tag(run, size, policy, level, copy, prof)
    out = OUT / "harness" / variant / "zoom" / t
    rid = ("zoom-" + t) if prof == "win" else ("zoom" + t)
    for d in (OUT / "run" / rid, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)
    exe = EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    args = [str(exe), "--gamedata", str(IN / "gamedata"),
            "--run", str(OUT / "run" / rid), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(run.ms), "--script", str(run.script),
            "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
            "--host-size", size, "--presented", "1", "--zoom", level,
            "--profile-samples", str(SAMPLE_MS)] + popts + list(popt)
    args += [a.replace(str(ext_p0.scenarios.SAVES), str(ext_p0.SAVES)) for a in run.extra]
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (t + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return out, p.returncode


def zoom_shows(out):
    """[(virtual_us, zoom fields)] of presented.log's shows, and the `zoom refused` count"""
    path = out / "presented.log"
    if not path.is_file():
        return None, 0
    shows, refused = [], 0
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("zoom refused"):
            refused += 1
            continue
        if not line.startswith("presented ") or " zoom " not in line:
            continue
        w = line.split()
        us = int(w[w.index("virtual_us") + 1])
        shows.append((us, " ".join(w[w.index("zoom"):])))
    return shows, refused


def samples(shows, end_ms):
    out = []
    t = SAMPLE_MS
    i = 0
    last = None
    while t <= end_ms:
        while i < len(shows) and shows[i][0] <= t * 1000:
            last = shows[i][1].split()[-1]
            i += 1
        if last is not None:
            out.append((t, last))
        t += SAMPLE_MS
    return out


# ---- extension D6d: profiles.log ----
def profiles(out):
    """profiles.log: ({virtual_us: {profile: map sha}}, refused switches, switches, the start profile or None)"""
    path = out / "profiles.log"
    maps, refused, switches, start = {}, 0, 0, None
    if not path.is_file():
        return None, 0, 0, None
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == "sample":
            m = {}
            i = 0
            while i + 2 < len(w):
                if w[i] == "map":
                    m[w[i + 1]] = w[i + 2]
                    i += 3
                else:
                    i += 1
            if "smmap" in w[:-1]:                 # extension D6e: the DOS small map's model
                m["smmap"] = w[w.index("smmap") + 1]
            maps[int(w[3])] = m
        elif w[0] == "switch" and "refused" in w:
            refused += 1
        elif w[0] == "switch" and "from" in w:
            switches += 1
        elif w[0] == "start" and "profile" in w[:-1]:
            start = w[w.index("profile") + 1]
    return maps, refused, switches, start


def compare_maps(named):
    """[why] when the named runs' map samples differ: the same sample times, equal hashes for each profile both
    have"""
    why = []
    ref_name, ref = named[0]
    for name, m in named[1:]:
        if sorted(m) != sorted(ref):
            why.append("samples %s %d vs %s %d" % (ref_name, len(ref), name, len(m)))
            continue
        for t in sorted(ref):
            for prof in ("windows", "dos", "smmap"):      # extension D6e: smmap, the DOS small map's model
                if prof in ref[t] and prof in m[t] and ref[t][prof] != m[t][prof]:
                    why.append("map %s at %d ms: %s differs from %s" % (prof, t // 1000, name, ref_name))
                    break
            else:
                continue
            break
    return why
# ---- end of extension D6d ----


# ---- extension MZ: the view's centre at the client's centre at -1 after the game's centring ----
MZ_SIZE = "1920x1440"                   # k = 3, offset 0: virtual (x, y) is host (3x, 3y)
MZ_K = 3
MZ_MAP = (171, 40, 624, 427)            # S3's map client in play (virtual screen; presentation-diag.log `map`)
MZ_WORLD_H = 1600                       # 50 rows of 32 world pixels
MZ_RUNS = [("pole", 60500), ("mid", 62000)]
MZ_CHORD = ["hkey down 11 1D ctrl", "hkey down 10 2A ctrl shift", "hkey down 08 0E ctrl shift ch 7F",
            "hkey up 08 0E", "hkey up 10 2A", "hkey up 11 1D"]


def mz_input(path, end_ms, dos):
    """S3's lines in host form up to end_ms, the ring clicks and C (and the profile chord for dos)"""
    rows = []
    for raw in (HERE / "new-game.script").read_text(encoding="utf-8").splitlines():
        w = raw.split()
        if not w or w[0].startswith("#") or w[0] == "hwnd" or int(w[1]) > end_ms:
            continue
        t = int(w[1])
        if w[2] == "keydown":
            rows.append((t, 0, "hkey down %s %s ch %s" % (w[3], w[4], w[5])))
        elif w[2] == "keyup":
            rows.append((t, 0, "hkey up %s %s" % (w[3], w[4])))
        else:
            rows.append((t, 0, "hchar %s" % w[3]))
    cx, cy, cw, ch = MZ_MAP
    top = (MZ_K * (cx + cw // 2), MZ_K * (cy + 10))
    bottom = (MZ_K * (cx + cw // 2), MZ_K * (cy + ch - 10))
    for t, pt in ((59400, bottom), (60100, bottom), (60800, top)):
        if t <= end_ms:
            rows += [(t, 1, "hmouse ldown %d %d" % pt), (t, 2, "hmouse lup %d %d" % pt)]
    if end_ms >= 61550:
        rows += [(61500, 1, "hkey down 43 2E ch 63"), (61550, 1, "hkey up 43 2E")]
    if dos:
        rows += [(40000 + 10 * i, 1, f) for i, f in enumerate(MZ_CHORD)]
    rows.sort()
    path.write_text("# ext_zoom.py: extension MZ's centring run (S3 in host form, ring clicks, C)\n" +
                    "".join("at %d %s\n" % (t, f) for t, _o, f in rows), encoding="utf-8")


def mz_execute(variant, name, end_ms, prof):
    t = "centre-%s-%s" % (name, prof)
    out = OUT / "harness" / variant / "zoom" / t
    rid = "zoom" + t
    for d in (OUT / "run" / rid, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)
    hi = out.parent / (t + ".hostinput")
    mz_input(hi, end_ms, prof == "dos")
    exe = EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    args = [str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(OUT / "run" / rid), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(end_ms), "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
            "--host-input", str(hi), "--host-size", MZ_SIZE, "--presented", "1", "--zoom", "-7"]
    if prof == "dos":
        args += ["--dos-data", str(IN / "dosdata")]
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (t + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return out, p.returncode


def mz_geometry(out):
    """presentation-diag.log's map-layer line as {name: [values]}"""
    path = out / "presentation-diag.log"
    line = ""
    if path.is_file():
        line = next((ln for ln in path.read_text(encoding="utf-8").splitlines() if ln.startswith("pmap ")), "")
    d, key = {}, None
    for w in line.split()[1:]:
        try:
            v = int(w)
        except ValueError:
            key = w
            d[key] = []
            continue
        if key is not None:
            d[key].append(v)
    return d


def mz_check(name, prof, out, code):
    """(why, text, the geometry compared across profiles)"""
    d = mz_geometry(out)
    why = []
    lv = d.get("level_plus7", [7])[0] - 7
    view, layer, org, mp = d.get("view", []), d.get("layer", []), d.get("origin", []), d.get("map", [])
    if lv != -7 or len(view) != 4 or len(layer) != 4 or len(org) != 2 or layer[2] <= layer[0]:
        return ["no -1 layer (exit %d, level %d)" % (code, lv)], "", None
    if tuple(mp) != MZ_MAP:
        why.append("the map client %s is not %s (the clicks' points)" % (mp, MZ_MAP))
    presses = {"pole": 2, "mid": 3}[name]
    if d.get("ring_press") != [presses] or d.get("ring_refused") != [0]:
        why.append("ring_press %s ring_refused %s (want %d, 0)" % (d.get("ring_press"), d.get("ring_refused"),
                                                                    presses))
    hl = (layer[3] - layer[1]) * 2 // MZ_K
    wl = (layer[2] - layer[0]) * 2 // MZ_K
    vcx2 = 2 * view[0] + view[2]                # doubled: the view's centre, world pixels
    vcy2 = 2 * view[1] + view[3]
    offx2 = vcx2 - (2 * org[0] + wl)            # doubled: the view's centre less the client's centre
    offy2 = vcy2 - (2 * org[1] + hl)
    if name == "pole":
        if org[1] + hl != MZ_WORLD_H or vcy2 <= 2 * MZ_WORLD_H - hl or offy2 <= 0:
            why.append("not the pole rule at the south pole (origin y %d, Hl %d, view centre y %.1f)" % (
                org[1], hl, vcy2 / 2.0))
    else:
        if not hl <= vcy2 <= 2 * MZ_WORLD_H - hl:
            why.append("the view's centre y %.1f is not in mid-latitudes [%d, %d]" % (vcy2 / 2.0, hl // 2,
                                                                                    MZ_WORLD_H - hl // 2))
        if abs(offx2) > 2 or abs(offy2) > 2:
            why.append("the view's centre is %.1f, %.1f world pixels from the client's centre" % (offx2 / 2.0,
                                                                                                offy2 / 2.0))
    if prof == "dos":
        _maps, refused, switches, _start = profiles(out)
        if refused or switches < 1:
            why.append("profiles.log: %d switches, %d refused" % (switches, refused))
    mzw_why, mzw_text = mzw_check(d, org, wl, hl)     # extension MZW
    why += mzw_why
    text = "view %s origin %s Hl %d: the view's centre %+.1f, %+.1f world pixels from the client's centre%s" % (
        view, org, hl, offx2 / 2.0, offy2 / 2.0, mzw_text)
    return why, text, (tuple(view), tuple(org), tuple(layer), tuple(d.get("smrect", [])))
# ---- end of extension MZ ----


# ---- extension MZW: the World Map's rectangle at -1 (pmap_smrect.c) ----
def mzw_check(d, org, wl, hl):
    """([why], text): the World Map's last patch drew the layer's area [org, org + (wl, hl)) on its image (smimage:
    ox, oy, scale; world pixel X at ox + X s / 32, rows clipped to the world's 50, the whole width beyond 80 columns)
    as FrameRect (l, t, r + 2, b + 2), larger than the core's frame (smframe), the core's frame hidden"""
    rect, frame, img = d.get("smrect", []), d.get("smframe", []), d.get("smimage", [])
    if len(rect) != 4 or len(frame) != 4 or len(img) != 3 or img[2] not in (1, 2):
        return ["no World Map rectangle in presentation-diag.log"], ""
    ox, oy, sc = img
    left = ox + (org[0] * sc) // 32
    right = ox - (-(org[0] + wl) * sc) // 32
    top = max(oy, oy + (org[1] * sc) // 32)
    bottom = min(oy + 50 * sc, oy - (-(org[1] + hl) * sc) // 32)
    if right - left > 80 * sc:
        left, right = ox, ox + 80 * sc
    want = [left, top, right + 2, bottom + 2]
    core = [frame[0], frame[1], frame[2] + 2, frame[3] + 2]
    why = []
    if rect != want:
        why.append("the World Map's rectangle %s is not the layer's area %s" % (rect, want))
    if not (rect[0] <= core[0] and rect[1] <= core[1] and rect[2] >= core[2] and rect[3] >= core[3]):
        why.append("the World Map's rectangle %s does not contain the core's frame %s" % (rect, core))
    n = {k: d.get(k, [0])[0] for k in ("smrect_patches", "smrect_unknown", "smrect_no_screen", "smrect_ink",
                                       "smrect_hidden")}
    if n["smrect_patches"] < 1 or n["smrect_unknown"] or n["smrect_no_screen"] or n["smrect_ink"] < 1 or \
            n["smrect_hidden"] < 1:
        why.append("World Map patches %(smrect_patches)d unknown %(smrect_unknown)d no_screen "
                   "%(smrect_no_screen)d ink %(smrect_ink)d hidden %(smrect_hidden)d" % n)
    return why, "; World Map rectangle %s around the core's frame %s (scale %d, %d border and %d hidden pixels)" % (
        rect, core, sc, n["smrect_ink"], n["smrect_hidden"])
# ---- end of extension MZW ----


# ---- extension MZI: the game's centring at +1 (the user's MZTEST.SAV; ext-MZI-record.md) ----
MZI_SIZE = "1920x1440"                  # k = 3, offset 0; the map client MZ_MAP (171, 40, 624, 427) in play
MZI_K = 3
MZI_WORLD_W = 2560
MZI_SAVE = "MZTEST.SAV"
# the user's MZTEST.SAV as edits of CAE3540B.SAV (the decoded images equal): the Romans' (civ 1) Militia slot 0 at
# 68,13 (moves 0), Legions slot 1 at 49,25 and slot 2 at 41,24, Cavalry slot 3 at 13,43; the whole map revealed to civ 1
MZI_EDITS = ([("byte[0x%X]" % a, v) for a, v in ((0x16EA, 2), (0x1706, 2), (0x1722, 1), (0x173E, 2), (0x175A, 1))] +
             [("byte[0x%X]" % (0x289A + 0x600 + 12 * slot + field), v) for slot, field, v in (
                 (1, 0, 0), (1, 1, 49), (1, 2, 25), (1, 9, 2), (1, 10, 255), (2, 1, 41), (2, 2, 24), (2, 9, 2),
                 (3, 0, 0), (3, 1, 13), (3, 2, 43), (3, 9, 2), (3, 10, 255))] +
             [("byte[0x%X]" % a, v) for a, v in ((0xB75B, 1), (0xB75C, 1), (0xC783, 9), (0xC8CB, 9), (0xDF27, 9),
                                                 (0x13546, 11), (0x13547, 8), (0x14F67, 11), (0x151DF, 11),
                                                 (0x155A3, 11))] +
             [("byte[0x%X]" % (0x589A + i), "|=2") for i in range(4000)])
MZI_W = ("keydown 57 11 77", "keyup 57 11")            # w (wait: the next unit)
MZI_C = ("keydown 43 2E 63", "keyup 43 2E")            # c (centre on the active unit)
MZI_KEYS = [(26000, MZI_C), (27000, MZI_W), (28000, MZI_C), (29000, MZI_W), (30000, MZI_W), (31000, MZI_C)]
MZI_WHEEL = (25500, 20)                 # the wheel in at 25,500 ms, 20 virtual rows below the client's top
MZI_CLICKS = [(25000, (105, 77)), (26000, (103, 77))]   # World Map client points: column 0 (80), then 11
# name: (end ms, kind, the square the client's centre must show or the check)
MZI_RUNS = [("wheel", 25900, "keys", (68, 13)), ("c", 26900, "keys", (68, 13)), ("legion2", 29900, "keys", (41, 24)),
            ("cavalry", 31900, "keys", (13, 43)), ("dateline", 25900, "clicks", (80, 25)),
            ("dateline2", 26900, "clicks", (91, 37))]


def mzi_save(variant):
    """the MZTEST.SAV equivalent (saveedit, under the runs' root); its path"""
    import saveedit
    path = OUT / "harness" / variant / "zoom" / "mzi-saves" / MZI_SAVE
    saveedit.edit(IN / "gamedata" / "CAE3540B.SAV", path, MZI_EDITS)
    return path


def mzi_execute(variant, name, end_ms, kind, prof, save):
    t = "mzi-%s-%s" % (name, prof)
    out = OUT / "harness" / variant / "zoom" / t
    rid = "zoom" + t
    for d in (OUT / "run" / rid, out):
        if d.exists():
            shutil.rmtree(d)
    out.mkdir(parents=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)
    rows = ["# ext_zoom.py: extension MZI's run (MZTEST.SAV loaded from the title menu)", "hwnd 2004",
            "at 22000 char 6C", "at 22500 char 0D"]
    if kind == "clicks":
        rows.append("hwnd 202E")
        rows += ["at %d %s %d %d" % (ms + d, ev, x, y) for ms, (x, y) in MZI_CLICKS if ms + 50 <= end_ms
                 for d, ev in ((0, "ldown"), (50, "lup"))]
    else:
        rows.append("hwnd 0")
        rows += ["at %d %s" % (ms + d, k) for ms, keys in MZI_KEYS if ms + 50 <= end_ms for d, k in zip((0, 50), keys)]
    sp = out.parent / (t + ".script")
    sp.write_text("\n".join(rows) + "\n", encoding="utf-8")
    exe = EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    args = [str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(OUT / "run" / rid), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(end_ms), "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
            "--script", str(sp), "--seed-file", "%s=%s" % (save, MZI_SAVE), "--file-answer", MZI_SAVE,
            "--host-size", MZI_SIZE, "--presented", "1"]
    if kind == "keys":
        hi = out.parent / (t + ".hostinput")
        # seven notches (840): the double level +7 in one anchored request (unit ZF, one step a notch)
        hi.write_text("at %d hwheel 840 %d %d\n" % (MZI_WHEEL[0], MZI_K * (MZ_MAP[0] + MZ_MAP[2] // 2),
                                                     MZI_K * (MZ_MAP[1] + MZI_WHEEL[1])), encoding="utf-8")
        args += ["--host-input", str(hi)]
    else:
        args += ["--zoom", "+7"]
    if prof == "dos":
        args += ["--dos-data", str(IN / "dosdata"), "--graphics", "dos"]
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (t + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return out, p.returncode


def mzi_check(name, kind, square, prof, out, code, views):
    """(why, text, the geometry compared across profiles); views: {name: view} of this profile's runs"""
    d = mz_geometry(out)
    lv = d.get("level_plus7", [7])[0] - 7
    view, layer, org = d.get("view", []), d.get("layer", []), d.get("origin", [])
    if lv != 7 or len(view) != 4 or len(layer) != 4 or len(org) != 2 or layer[2] <= layer[0]:
        return ["no +1 layer (exit %d, level %d)" % (code, lv)], "", None
    why = []
    if tuple(d.get("map", [])) != MZ_MAP:
        why.append("the map client %s is not %s" % (d.get("map"), MZ_MAP))
    hw, hh = layer[2] - layer[0], layer[3] - layer[1]
    sx, sy = 640.0 / (2 * 640 * MZI_K), 480.0 / (2 * 480 * MZI_K)    # +1: world pixels per host pixel
    wl, hl = -(-hw // (2 * MZI_K)), -(-hh // (2 * MZI_K))
    ccx, ccy = org[0] + hw * sx / 2, org[1] + hh * sy / 2    # the client's centre, world pixels
    col, row = square
    ux = 32 * col + 16
    while ux < ccx - MZI_WORLD_W / 2:                       # the copy nearest to the client's centre
        ux += MZI_WORLD_W
    while ux >= ccx + MZI_WORLD_W / 2:
        ux -= MZI_WORLD_W
    offx, offy = ux - ccx, 32 * row + 16 - ccy
    if not (view[0] <= org[0] and org[0] + wl <= view[0] + view[2] + 1 and view[1] <= org[1] and
            org[1] + hl <= view[1] + view[3] + 1):
        why.append("the layer %s + %dx%d is not inside the game's view %s" % (org, wl, hl, view))
    cv, cu = d.get("centre_view", [0])[0], d.get("centre_unit", [0])[0]
    if name == "wheel":
        if abs(offy) <= 32:
            why.append("the wheel's anchor did not hold (the unit %.1f world pixels from the client's centre)" % offy)
    elif name == "legion2":
        # the edge limit: the layer at the game view's west edge, the unit one square inside it; centred vertically
        if org[0] != view[0] or 32 * col - org[0] != 32 or abs(offy) > 1 or cu < 1:
            why.append("not the edge limit at the game view's west edge (origin %s, view %s, %+.1f, %+.1f, centre_unit "
                       "%d)" % (org, view, offx, offy, cu))
    else:
        if abs(offx) > 1 or abs(offy) > 1:
            why.append("the square %d,%d is %+.1f, %+.1f world pixels from the client's centre" % (col, row, offx, offy))
        if cv < 1:
            why.append("centre_view %d (no centring on the game's request)" % cv)
    if name == "c" and views.get("wheel") is not None and tuple(view) != views["wheel"]:
        why.append("the game's view moved at C (%s, was %s)" % (view, views["wheel"]))
    if name == "dateline" and view[0] + view[2] <= MZI_WORLD_W:
        why.append("the game's view %s does not cross the date line" % view)
    if prof == "dos":
        _maps, refused, switches, start = profiles(out)
        if refused or start not in (None, "dos"):
            why.append("profiles.log: refused %d, started in %s" % (refused, start))
    text = "view %s origin %s: square %d,%d %+.1f, %+.1f world pixels from the client's centre (%+.2f, %+.2f squares)" \
        " centre_view %d centre_unit %d" % (view, org, col, row, offx, offy, offx / 32, offy / 32, cv, cu)
    return why, text, (tuple(view), tuple(org), tuple(layer))
# ---- end of extension MZI ----


# ---- extension MZS: menus and dialogs over the layer with civ64's layout (ext-MZS-record.md) ----
MZS_SIZE = "1920x1440"                  # k = 3, civ64's layout: the map client 168,40 453 x 421 (host 504..1863)
MZS_MAP = (168, 40, 453, 421)
MZS_LEVELS = ("-7", "+7")
MZS_END = 30500
MZS_PRE = (24600, 25600)                # the views before the menu: the black they show
MZS_MENU = (25600, 26800)               # Alt+A (the Advisors menu), Escape twice from 26,800 ms
MZS_DIALOG = (28000, 29200)             # Ctrl+F (Find City, dialog 131), its Cancel button clicked at 29,200 ms
MZS_SAMPLES = [("menu", 25900, 26800), ("menu-closed", 27300, 28000), ("dialog", 28000, 29200),
               ("dialog-closed", 29500, 30500)]
MZS_SQUARE = 32                         # host pixels (a power of 2): a new black square this size is the defect's block
MZS_ESC = ("keydown 1B 01", "keyup 1B 01")
MZS_KEYS = [(MZS_MENU[0], ("keydown 12 38", "keydown 41 1E 61", "keyup 41 1E", "keyup 12 38")),
            (MZS_MENU[1], MZS_ESC), (MZS_MENU[1] + 300, MZS_ESC),
            (MZS_DIALOG[0], ("keydown 11 1D", "keydown 46 21", "keyup 46 21", "keyup 11 1D")),
            (MZS_DIALOG[1], ("ldown 422 364", "lup 422 364"))]       # Cancel (Escape does not close the dialog)
MZS_ZERO1 = bytes([1] + [0] * 255)      # bytes.translate: 0 -> 1, every other value -> 0


def mzs_tag(level, prof):
    return "mzs-%s-%s" % ("m1" if level == "-7" else "p1", prof)


def mzs_execute(variant, level, prof, save):
    t = mzs_tag(level, prof)
    out = OUT / "harness" / variant / "zoom" / t
    rid = "zoom" + t
    for d in (OUT / "run" / rid, out):
        if d.exists():
            shutil.rmtree(d)
    (out / "dump").mkdir(parents=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)
    rows = ["# ext_zoom.py: extension MZS's run (MZTEST.SAV loaded from the title menu; the Advisors menu, Find City)",
            "hwnd 2004", "at 22000 char 6C", "at 22500 char 0D", "hwnd 0"]
    rows += ["at %d %s" % (ms + 50 * i, k) for ms, keys in MZS_KEYS for i, k in enumerate(keys)]
    sp = out.parent / (t + ".script")
    sp.write_text("\n".join(rows) + "\n", encoding="utf-8")
    exe = EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    args = [str(exe), "--gamedata", str(IN / "gamedata"), "--run", str(OUT / "run" / rid), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(MZS_END), "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt"),
            "--script", str(sp), "--seed-file", "%s=%s" % (save, MZI_SAVE), "--file-answer", MZI_SAVE,
            "--host-size", MZS_SIZE, "--presented", "1", "--zoom", level, "--fit-layout", "1",
            "--dump-presented", str(out / "dump")]
    if prof == "dos":
        args += ["--dos-data", str(IN / "dosdata"), "--graphics", "dos"]
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (t + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return out, p.returncode


def mzs_views(out):
    """[(virtual ms, view-N.bmp)] of the zoomed shows (presented.log's lines with view_sha256, in order)"""
    path = out / "presented.log"
    views = []
    if not path.is_file():
        return views
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("presented ") and " view_sha256 " in line:
            w = line.split()
            views.append((int(w[w.index("virtual_us") + 1]) // 1000,
                          out / "dump" / ("view-%05d.bmp" % (len(views) + 1))))
    return views


def mzs_black(path, rect):
    """the rows of rect (host l, t, r, b) of a 24-bit view dump: per row an int with byte 1 at each black pixel"""
    d = path.read_bytes()
    off = struct.unpack_from("<I", d, 10)[0]
    w, h = struct.unpack_from("<ii", d, 18)
    if struct.unpack_from("<H", d, 28)[0] != 24:
        raise ValueError("%s: not 24-bit" % path.name)
    stride = (3 * w + 3) & ~3
    l, t, r, b = rect
    rows = []
    for y in range(t, b):
        o = off + stride * ((abs(h) - 1 - y) if h > 0 else y) + 3 * l
        px = d[o:o + 3 * (r - l)]
        rows.append(int.from_bytes(px[0::3].translate(MZS_ZERO1), "little") &
                    int.from_bytes(px[1::3].translate(MZS_ZERO1), "little") &
                    int.from_bytes(px[2::3].translate(MZS_ZERO1), "little"))
    return rows


def mzs_square(rows, n):
    """the top-left (x, y) of the first n x n square (n a power of 2) of set pixels in rows, or None"""
    k = 1
    while k < n:                        # a pixel stays set when the k after it are set
        rows = [x & (x >> (8 * k)) for x in rows]
        k *= 2
    k = 1
    while k < n:
        rows = [rows[i] & rows[i + k] for i in range(len(rows) - k)]
        k *= 2
    for y, x in enumerate(rows):
        if x:
            return ((x & -x).bit_length() - 1) // 8, y
    return None


def mzs_check(level, prof, out, code):
    """(why, text) of a run"""
    why = []
    d = mz_geometry(out)
    lv = d.get("level_plus7", [7])[0] - 7
    layer = d.get("layer", [])
    if tuple(d.get("map", [])) != MZS_MAP:
        why.append("the map client %s is not civ64's %s" % (d.get("map"), MZS_MAP))
    if lv != int(level) or len(layer) != 4 or layer[2] <= layer[0]:
        return why + ["no %s layer (exit %d, level %d)" % (level, code, lv)], ""
    evs = []
    path = out / "events.log"
    if path.is_file():
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            w = line.split()
            if len(w) > 6 and w[0] == "event":
                evs.append((int(w[3]) // 1000, w[6], w[7] if len(w) > 7 else ""))
    opened = {"menu": next((e[0] for e in evs if e[1] == "popup" and MZS_MENU[0] <= e[0] < MZS_MENU[1]), None),
              "dialog": next((e[0] for e in evs if e[1] == "dialog" and e[2] == "83" and
                              MZS_DIALOG[0] <= e[0] < MZS_DIALOG[1]), None)}
    if opened["menu"] is None:
        why.append("no popup event in %d..%d ms (the Advisors menu)" % MZS_MENU)
    if opened["dialog"] is None:
        why.append("no dialog 83 event in %d..%d ms (Find City)" % MZS_DIALOG)
    if not any(e[1] == "windows" and MZS_DIALOG[1] <= e[0] < MZS_END for e in evs):
        why.append("no windows event after the click on Cancel (the dialog not closed)")
    if prof == "dos":
        _maps, refused, _switches, start = profiles(out)
        if refused or start not in (None, "dos"):
            why.append("profiles.log: refused %d, started in %s" % (refused, start))
    views = mzs_views(out)
    rect = tuple(layer)
    pre = [v for ms, v in views if MZS_PRE[0] <= ms < MZS_PRE[1]]
    keep = []
    found = []
    if len(pre) < 2:
        why.append("%d views before the menu (at least 2)" % len(pre))
    else:
        union = None
        for v in pre:
            rows = mzs_black(v, rect)
            union = rows if union is None else [a | b for a, b in zip(union, rows)]
        for name, lo, hi in MZS_SAMPLES:
            inside = [(ms, v) for ms, v in views if lo <= ms < hi]
            if not inside:
                why.append("no view in %s's %d..%d ms" % (name, lo, hi))
                continue
            ms, v = inside[-1]
            if name in opened and (opened[name] is None or ms < opened[name]):
                why.append("%s: the sample %s (%d ms) is not after its event" % (name, v.name, ms))
            sq = mzs_square([b & ~u for b, u in zip(mzs_black(v, rect), union)], MZS_SQUARE)
            found.append("%s %s" % (name, v.stem))
            if sq is not None:
                why.append("%s (%s, %d ms): a new black %d x %d square at host %d,%d" % (
                    name, v.name, ms, MZS_SQUARE, MZS_SQUARE, rect[0] + sq[0], rect[1] + sq[1]))
                keep.append(v)
        keep += pre[-1:] if keep else []
    for f in sorted((out / "dump").glob("*.bmp")) if (out / "dump").is_dir() else []:
        if f not in keep:
            f.unlink()
    text = "map %s layer %s: %d views, before the menu %d; %s" % (d.get("map"), layer, len(views), len(pre),
                                                                  ", ".join(found))
    return why, text
# ---- end of extension MZS ----


def main(argv):
    global IN, OUT, EXE
    variant = "Checked"
    update = False
    only = None
    profs = list(PROFILES)
    sizes = None
    jobs = 8
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--update":
            update = True
            i += 1
        elif a == "--only":
            only = set(argv[i + 1].split(","))
            i += 2
        elif a == "--profiles":
            profs = [p for p in PROFILES if p in argv[i + 1].split(",")]
            i += 2
        elif a == "--sizes":
            sizes = set(argv[i + 1].split(","))
            i += 2
        elif a == "-j":
            jobs = int(argv[i + 1])
            i += 2
        elif a in ("--exe", "--root", "--port") and i + 1 < len(argv):
            v = pathlib.Path(argv[i + 1]).resolve()
            if a == "--exe":
                EXE = v
            elif a == "--root":
                OUT = v
            else:
                IN = v / "build"
            i += 2
        elif a == "Checked":
            variant = a
            i += 1
        else:
            print("usage: ext_zoom.py [Checked] [--update] [--only NAME,...] [--profiles win,dos,sw] [--sizes WxH,...] "
                  "[-j N] [--exe HARNESS] [--root DIR] [--port DIR]")
            return 2
    if update and (only is not None or sizes is not None):
        print("ext_zoom.py: --update writes every golden: no --only or --sizes")
        return 2
    ext_p0.IN = IN                       # ext_p0's saves and scripts under the same root
    ext_p0.OUT = OUT
    ext_p0.P0 = OUT / "p0"
    ext_p0.SAVES = ext_p0.P0 / "saves"
    ext_p0.SCRIPTS = ext_p0.P0 / "scripts"
    ext_p0.edited_saves()
    if any(p != "win" for p in profs) and not (IN / "dosdata" / "CIV.EXE").exists():
        print("ext_zoom.py: build\\dosdata\\CIV.EXE missing (the DOS runs, RV1-5)")
        return 2
    combos = [(r, s, p, o, lv) for r in runs() if only is None or r.name in only
              for s, p, o in SIZES for lv in LEVELS
              if (r.kind != "soak" or s == SOAK_SIZE) and (sizes is None or s in sizes)]
    jobs_list = [(c, prof, copy, popt) for c in combos for prof in profs
                 for copy, popt in copies(prof, c[0], c[1])]
    jobs_list.sort(key=lambda j: 0 if j[0][0].kind == "soak" else 1)
    # extension MZ: the centring runs (with --only: when `centre` is named; the win and dos profiles as run)
    mz_jobs = [(n, ms, prof) for n, ms in MZ_RUNS for prof in ("win", "dos") if prof in profs]
    if (only is not None and "centre" not in only) or (sizes is not None and MZ_SIZE not in sizes):
        mz_jobs = []
    # extension MZI: the centring runs at +1 (with --only: when `mzi` is named; the win and dos profiles as run)
    mzi_jobs = [(n, ms, k, sq, prof) for n, ms, k, sq in MZI_RUNS for prof in ("win", "dos") if prof in profs]
    if (only is not None and "mzi" not in only) or (sizes is not None and MZI_SIZE not in sizes):
        mzi_jobs = []
    # extension MZS: the menu and dialog runs with civ64's layout (with --only: when `mzs` is named)
    mzs_jobs = [(lv, prof) for lv in MZS_LEVELS for prof in ("win", "dos") if prof in profs]
    if (only is not None and "mzs" not in only) or (sizes is not None and MZS_SIZE not in sizes):
        mzs_jobs = []
    mzi_path = mzi_save(variant) if mzi_jobs or mzs_jobs else None
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        mz_futs = [pool.submit(mz_execute, variant, n, ms, prof) for n, ms, prof in mz_jobs]
        mzi_futs = [pool.submit(mzi_execute, variant, n, ms, k, prof, mzi_path) for n, ms, k, _sq, prof in mzi_jobs]
        mzs_futs = [pool.submit(mzs_execute, variant, lv, prof, mzi_path) for lv, prof in mzs_jobs]
        results = list(pool.map(lambda j: execute(variant, j[0][0], j[0][1], j[0][2], j[0][3],
                                                  j[0][4], j[2], j[1], j[3]), jobs_list))
        mz_results = [f.result() for f in mz_futs]
        mzi_results = [f.result() for f in mzi_futs]
        mzs_results = [f.result() for f in mzs_futs]
    done = {(j[0][0].name, j[0][1], j[0][2], j[0][4], j[1], j[2]): res for j, res in zip(jobs_list, results)}
    golden = {}
    lines_kept = {"win": [], "dos": []}
    if GOLDEN.is_file():
        for line in GOLDEN.read_text(encoding="utf-8").splitlines():
            if line.strip() and not line.startswith("#"):
                w = line.split()
                key = tuple(w[:6]) if w[0] == "dos" else ("win",) + tuple(w[:5])
                golden[key] = w[-1]
                lines_kept[key[0]].append(line)
    new_golden = []
    failed = 0
    nsamples = 0
    ncmp = 0
    smm = {}                                 # extension D6e: (scenario, size, policy, copy, level) -> {us: sha}
    for r, s, p, _o, lv in combos:
        why = []
        shows = {}
        maps = []
        for prof in profs:
            outs = [(copy, done[(r.name, s, p, lv, prof, copy)]) for copy, _ in copies(prof, r, s)]
            got = [(copy, out, code) + zoom_shows(out) + profiles(out) for copy, (out, code) in outs]
            for copy, out, code, sh, ref, mp, refused, switches, start in got:
                label = "%s %s" % (prof, copy)
                if sh is None:
                    why.append("%s: no presented.log (exit %d)" % (label, code))
                    continue
                if not sh:
                    why.append("%s: the layer was never drawn" % label)
                if ref:
                    why.append("%s: zoom refused %d" % (label, ref))
                if mp is None:
                    why.append("%s: no profiles.log" % label)
                    continue
                if refused:
                    why.append("%s: %d switches refused" % (label, refused))
                if prof == "sw" and switches < 1:
                    why.append("%s: no switch" % label)
                if prof == "dos" and start not in (None, "dos"):
                    why.append("%s: started in %s" % (label, start))
                if not (prof == "win" and copy == "a"):
                    maps.append(("%s-%s" % (prof, copy), mp))
                elif mp:
                    maps.append(("win-a", {t: ({"windows": m["windows"]} if "windows" in m else {}) for t, m in mp.items()}))
                shows[(prof, copy)] = sh
            if len(outs) == 2 and (prof, "a") in shows and (prof, "b") in shows and \
                    shows[(prof, "a")] != shows[(prof, "b")]:
                sa, sb = shows[(prof, "a")], shows[(prof, "b")]
                k = next((i for i in range(min(len(sa), len(sb))) if sa[i] != sb[i]), min(len(sa), len(sb)))
                why.append("%s runs differ at zoomed show %d of %d/%d" % (prof, k + 1, len(sa), len(sb)))
            if prof in ("win", "dos") and shows.get((prof, "a")):
                sa = shows[(prof, "a")]
                for t, sha in samples(sa, sa[-1][0] // 1000):
                    key = (prof, r.name, s, p, lv, str(t))
                    new_golden.append((prof, " ".join(key[1:] if prof == "win" else key) + " " + sha))
                    nsamples += 1
                    if not update and golden.get(key) != sha:
                        why.append("golden %s %s ms: %s" % (prof, t, "missing" if key not in golden else "differs"))
                        break
        for name, mp in maps:                # extension D6e: the small map's model by run
            got_sm = {t: m["smmap"] for t, m in mp.items() if "smmap" in m}
            if got_sm:
                smm[(r.name, s, p, name, lv)] = got_sm
        if len(maps) > 1:
            why += compare_maps(maps)
            ncmp += 1
            if any(name == "sw-a" for name, _mp in maps) and \
                    not any("windows" in m and "dos" in m for name, mp in maps if name == "sw-a" for m in mp.values()):
                why.append("sw: no sample with both maps")
        print("ZOOM %s %s %s %s %s shows %s samples %d%s" % (
            "FAIL" if why else "ok", r.name, s, p, lv,
            "/".join("%s %d" % (k[0], len(v)) for k, v in sorted(shows.items()) if k[1] == "a"),
            len([1 for name, mp in maps if name == maps[0][0] for _ in mp]) if maps else 0,
            (" : " + "; ".join(why)) if why else ""))
        failed += 1 if why else 0
    mz_geo = {}
    for (n, _ms, prof), (out, code) in zip(mz_jobs, mz_results):
        why, text, geo = mz_check(n, prof, out, code)
        mz_geo.setdefault(n, []).append((prof, geo))
        print("ZOOM centre %s %s %s %s%s" % ("FAIL" if why else "ok", n, prof, text,
                                              (" : " + "; ".join(why)) if why else ""))
        failed += 1 if why else 0
    for n, got in sorted(mz_geo.items()):
        if len(got) == 2 and got[0][1] != got[1][1]:
            print("ZOOM centre FAIL %s: the win and dos geometries differ (%s; %s)" % (n, got[0][1], got[1][1]))
            failed += 1
    # extension MZI: each run's centring, then the two profiles' geometries equal (7.4)
    mzi_views = {}
    for (n, _ms, _k, _sq, prof), (out, _code) in zip(mzi_jobs, mzi_results):
        mzi_views.setdefault(prof, {})[n] = tuple(mz_geometry(out).get("view", [])) or None
    mzi_geo = {}
    for (n, _ms, k, sq, prof), (out, code) in zip(mzi_jobs, mzi_results):
        why, text, geo = mzi_check(n, k, sq, prof, out, code, mzi_views[prof])
        mzi_geo.setdefault(n, []).append((prof, geo))
        print("ZOOM mzi %s %s %s %s%s" % ("FAIL" if why else "ok", n, prof, text, (" : " + "; ".join(why)) if why else ""))
        failed += 1 if why else 0
    for n, got in sorted(mzi_geo.items()):
        if len(got) == 2 and got[0][1] != got[1][1]:
            print("ZOOM mzi FAIL %s: the win and dos geometries differ (%s; %s)" % (n, got[0][1], got[1][1]))
            failed += 1
    # extension MZS: no new black square in the layer under the menu and the dialog, nor after they closed
    for (lv, prof), (out, code) in zip(mzs_jobs, mzs_results):
        why, text = mzs_check(lv, prof, out, code)
        print("ZOOM mzs %s %s %s %s%s" % ("FAIL" if why else "ok", lv, prof, text,
                                           (" : " + "; ".join(why)) if why else ""))
        failed += 1 if why else 0
    # ---- extension D6e: the DOS small map is not zoomed (the same model at -1 as at +1) ----
    nz_pairs = 0
    nz_samples = 0
    for key in sorted(k for k in smm if k[4] == "-7"):
        other = key[:4] + ("+7",)
        if other not in smm:
            continue
        a, b = smm[key], smm[other]
        common = sorted(set(a) & set(b))
        bad = [t for t in common if a[t] != b[t]]
        nz_pairs += 1
        nz_samples += len(common)
        if bad or not common:
            print("ZOOM not zoomed FAIL %s %s %s %s: %s" % (key[0], key[1], key[2], key[3],
                  "no common sample" if not common else "the small map differs at %d ms (-1/+1)" % (bad[0] // 1000)))
            failed += 1
    if any(p != "win" for p in profs) and combos and nz_pairs == 0:
        print("ZOOM not zoomed FAIL: no pair of runs with the DOS small map's samples")
        failed += 1
    # ---- end of extension D6e ----
    if update and not failed:
        lines = []
        for prof in ("win", "dos"):          # the Windows lines first, each in the combinations' order
            lines += [ln for pr, ln in new_golden if pr == prof] if prof in profs else lines_kept[prof]
        GOLDEN.write_text("# ext_zoom.py goldens (claude/port/docs/verify/ext-d1-draft-D.md 16.3): scenario, "
                          "host size, policy, level, virtual ms, the view_sha256 of the last zoomed show at\n"
                          "# or before it (presented.log).  Presentation hashes, never core fixtures.  "
                          "Written by ext_zoom.py --update.\n"
                          "# Extension D6d: lines starting `dos` are the DOS profile's (run dos a).\n" +
                          "\n".join(lines) + "\n", encoding="utf-8")
        print("ZOOM_GOLDEN written %d samples" % (len(lines)))
    if failed:
        print("ZOOM_FAILED=%d" % failed)
        return 1
    print("ZOOM_OK combinations %d runs %d samples %d map comparisons %d centre runs %d mzi runs %d mzs runs %d"
          " not zoomed %d/%d" % (len(combos), len(jobs_list), nsamples, ncmp, len(mz_jobs), len(mzi_jobs),
                                 len(mzs_jobs), nz_pairs, nz_samples))     # extension D6e: not zoomed
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
