"""p4tests.py - the phase-4 tests of prompt section 7 that the scenarios do not already give (P4-9).

    C:/Python314/python -B tests/harness/p4tests.py [VARIANT] [NAME...]   (default Checked; all)

Each test runs civ_harness.exe with the translated game in a fresh run directory p49-NAME (its
earlier run, output and frame folders are removed first) and checks what the run left: its result,
the event trace (events.log), its snapshots and files.  Prints one line per check and
P4_TESTS_OK or P4_TESTS_FAILED=n.  Only claude/port/build is written.

  fonts     prompt 5.5's font index test: after start-up, g_civFonts (1420:5484) holds the 14
            faces of civfonts.fon's FONT resources 200..215 at indices 0..13 (resource-table
            order) and the family CIVTIMES10, 12, 14, 18, 24, 30, 36 at 14..20 (the prompt's
            "heights 10 .. 36" are these point sizes: the files' tmHeight is 11, 12, 15, 18, 24,
            34, 38, checked as well); index 16, the face of the dialogs' controls, is CIVTIMES14
            (harness fonts.txt).
  boot      seeding with several boot offsets (--boot-units 0, 1, 0x1234, 0x7FFF): at 11E8:0423,
            after SeedRandomFromClock (11C8:0000), g_randomSeed (13C0:0000) is TickCount() &
            0x7FFF (0 becomes 1), TickCount computed from the clock model (DESIGN.md 6) at the
            virtual time of the call (the mark at 11E8:041E); after srand(time()) (11E8:0436) the
            rand state g_randSeed (1420:4EE0) is the same for every offset; each run reaches the
            title menu (dialog 139).
  wrap      a scenario that crosses the TickCount wrap (findings H10): with --boot-ms 5,000 ms
            below 71,582,788 ms, GetTickCount * 60 overflows during the intro, whose timed wait
            (a TickCount spin that reads no input) then waits for a TickCount 19.9 hours away:
            nothing more is presented, Space does not end it, and the watchdog stops the run
            inside TickCount (1100:02EB); with the wrap at 100 s the title menu is reached.
  findcity  the Find City order (ShowFindCityDialog 1068:004C: qsort with CompareCStrPtrsNoCase,
            stricmp): an edited save names the human's visible cities with '[', '\\', ']', '^',
            '_', '`' and bytes >= 0x80; the list's items ("lbitem" events) come in Borland
            stricmp order (only 'a'..'z' folded, bytes unsigned).  The five items fit one page:
            the stable frame of the open dialog shows the list's border and no scroll bar
            (RV4 P47-R2, user decision 2026-10-11).
  listbar   the list dialogs' frames after their opening paints (RV4 P47-R2, user decision
            2026-10-11; w16 port choice, FIDELITY F80): Find City with 30 items (FINDBAR.SAV, 25
            visible cities added) shows the list's border and its vertical scroll bar; the
            Civilopedia's Complete list (its stable frame, and again after the list's hide/show
            on Enter as a guard that does not depend on rule 1) shows the border and the
            horizontal bar; the Military Units list (fits
            one page) shows the border and no bar.  The frames are read from --dump-frames
            BMPs (pixel rules in list_rect/find_bar, port model, not observations).  P47b:
            p49-findcity-bar stops at its virtual-time limit, not at the step watchdog (rule
            2, review finding 2); p49-findcity-resize grows the host view while Find City is
            open (--game-screen view, F110): the dialog's loop gets the moved Status window's
            WM_PAINT without dispatching it, and still takes the Enter character and closes
            (queue.c's undispatched-WM_PAINT rule, review finding 1).
  prf      civ.prf: read at start-up (LoadPreferences 1008:0B4A: g_gameOptions from the file's
            word at +0x18), written at exit (SavePreferences 1008:0BBF): Sound toggled (109),
            File > Quit, the file then holds the window rectangles and the new options; again
            with --fit-layout 1 (FIDELITY F103, civ64's start-up layout): the default layout
            (PARITY-WM, F361, the user's decision of 2026-11-25: gamedata's civ.prf holds a Status
            window larger than the game's own 166 x 332, so it is replaced, superseding MODERN-28
            X2's followed layout for it); again with --game-screen 960x540 (F105): one switch when
            the map window opens, civ.prf holds that screen's default layout, every present keeps
            the RGB relation.
  c1        the C1 bytes (findings C1): InitGameColorTables's store at 10E8:2E72 writes
            12D8:460E..4615, past the 0x4610-byte segment; the snapshot's 12D8 image admits them
            and holds palette entries (bestEntry + 0x0B) there, g_messageTimerId (460E) included.
  c2        the C2 bytes (findings C2): civ 3 completes a spaceship part into a grid built so that
            the estimate is 66 % and the earlier launch triggers fail (g_spaceshipLayout is read
            from the running game); the AI launch rule reads g_treasury[g_aliveCivsMask]: with the
            save's mask 0xBF the word at 12D8:45C2 decides the launch; with 0xFF the read of
            12D8:4642 lies beyond the 0x4620-byte segment and the fault policy stops the run.
  findings  targeted scenarios for G and C findings that the other runs do not reach (findcov.py):
            edited copies of CAE3540B.SAV (build/p4/saves) set up the case, a short script
            plays it, and the check is that the finding's statements ran (findmarks.py marks)
            and, where the snapshot shows it, the documented effect: G2 (capture clears
            improvements 17..21), G4, G5, G9, G10 (the Caravan deleted), G12 (no Palace bit),
            G13 (no AI Diplomat), G16 (g_civContactTurn[human] = -1), G19 (replay event 13 with
            destroyer 0 for a starved civ and for a civ without cities or Settlers), G33
            (g_activeUnits off by one either way after a bribe), G53 (Triremes in column 0 are
            kept), G6 (the defection scan stops at the rioting city), G31 (the price is paid,
            no diplomacy flag changes), G44 (the charge ignores 100 stored shields), C6 (the
            uprising's status OR lands in free city slot 127), G21, G22, G34, G35 (nine of
            its twelve statements, 11A0:066D's stale city index among them), G48, G56, G57,
            G58, C4, C7; the
            statements of G8, G39 (capture), G67 (DestroyCity after the famine), G60
            (ResolveCombat) and G55 (the Fighter's sight) run on the way, their effects not shown.
            G6, C7 and G44 use a crowded world (crowd()) and virtual dates that steer the
            random city picks (srand(time()) at start-up seeds the stream).

Expected values come from the recovered C and the port's own models (model, self-consistency):
nothing here is an observation of the original.
"""
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
sys.path.insert(0, str(HERE))
from scriptgen import Script, load_save    # noqa: E402
import saveedit                              # noqa: E402

LAYOUT = (PORT / "core" / "gen" / "civ_layout.h").read_text(encoding="utf-8")
SAVE = BUILD / "gamedata" / "CAE3540B.SAV"
SAVES = BUILD / "p4" / "saves"
failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


def va(name):
    return int(re.search(r"#define VA_%s 0x([0-9A-Fa-f]+)u" % re.escape(name), LAYOUT).group(1), 16)


def run(variant, rid, script, ms, extra):
    for d in (BUILD / "run" / rid, BUILD / "harness" / "game" / rid, BUILD / "frames" / rid):
        if d.exists():
            shutil.rmtree(d)
    if "--dump-frames" in extra:
        (BUILD / "frames" / rid).mkdir(parents=True)
    args = [str(hostbin.program(BUILD, variant, "civ_harness")), "--gamedata", str(BUILD / "gamedata"),
            "--run", str(BUILD / "run" / rid), "--out", str(BUILD / "harness" / "game" / rid),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(ms), "--oob-allowlist", str(BUILD / "cache" / "oob-allowlist.txt"),
            "--marks", str(HERE / "features.marks")]
    if script is not None:
        path = BUILD / "p4" / "scripts" / (rid + ".script")
        path.parent.mkdir(parents=True, exist_ok=True)
        script.write(str(path))
        args += ["--script", str(path)]
    r = subprocess.run(args + extra, capture_output=True, text=True, errors="replace")
    (BUILD / "harness" / "game" / (rid + ".console.txt")).write_text(r.stdout + r.stderr,
                                                                     encoding="utf-8")
    out = BUILD / "harness" / "game" / rid
    res = [l for l in (out / "run.log").read_text(encoding="utf-8").splitlines()
           if l.startswith("result ")]
    return r.returncode, (res[-1] if res else ""), out


def ends(rid, rc, res, want):
    return check(rc == 0 and res.startswith("result " + want) and " fault_kind 0 " in res,
                 "%s: ends with %s, no fault, no unlisted out-of-range record (exit %d)"
                 % (rid, want, rc))


def vt_limit(rid, res, ms):
    """the run stopped at its --max-virtual-ms limit, not at the step watchdog (whose result is a
    WATCHDOG as well: a loop that never advances the virtual clock, P47b)"""
    m = re.search(r" steps (\d+) virtual_us (\d+)", res)
    steps, vus = (int(m.group(1)), int(m.group(2))) if m else (0, 0)
    return check(m is not None and vus >= ms * 1000 and steps < 900000000,
                 "%s: stopped at its virtual-time limit of %d ms (virtual_us %d), not at the step "
                 "watchdog (steps %d)" % (rid, ms, vus, steps))


def events(out):
    evs = []
    for line in (out / "events.log").read_text(encoding="utf-8", errors="replace").splitlines():
        w = line.split(" ", 9)
        if w[0] == "event" and len(w) >= 9:
            evs.append((w[6], int(w[7], 16), int(w[8], 16), w[9] if len(w) > 9 else "-",
                        int(w[3])))
    return evs


def snapshot(path):
    """{selector: bytes} of the segment images (kind 1) of a harness snapshot"""
    buf = path.read_bytes()
    assert buf[:8] == b"CIVSNAP1", path
    (count,) = struct.unpack_from("<I", buf, 8)
    pos = 12
    segs = {}
    for _ in range(count):
        kind, sel, alloc, tile, n = struct.unpack_from("<5I", buf, pos)
        pos += 20
        if kind == 1:
            segs[sel] = buf[pos:pos + n]
        pos += (n + 3) & ~3
    return segs


def word(segs, address, signed=False):
    seg = segs[address >> 16]
    return struct.unpack_from("<h" if signed else "<H", seg, address & 0xFFFF)[0]


# ---- fonts -------------------------------------------------------------------------------------

def font_resources(path):
    """the FONT resource ids (type 0x8008) of an NE file, in resource-table order"""
    d = path.read_bytes()
    ne = struct.unpack_from("<I", d, 0x3C)[0]
    rsrc = ne + struct.unpack_from("<H", d, ne + 0x24)[0]
    o = rsrc + 2
    ids = []
    while True:
        tid, cnt = struct.unpack_from("<HH", d, o)
        if tid == 0:
            break
        o += 8
        for _ in range(cnt):
            if tid == 0x8008:
                ids.append(struct.unpack_from("<H", d, o + 6)[0] & 0x7FFF)
            o += 12
    return ids


def t_fonts(variant):
    rc, res, out = run(variant, "p49-fonts", None, 25000, [])
    ends("p49-fonts", rc, res, "WATCHDOG")
    fonts = {}
    for line in (out / "fonts.txt").read_text(encoding="utf-8").splitlines():
        w = line.split()
        i = int(w[1])
        if len(w) >= 8 and w[3] == "res":
            fonts[i] = (int(w[4]), int(w[6]), " ".join(w[8:]))
        else:
            fonts[i] = None
    ids = font_resources(BUILD / "gamedata" / "civfonts.fon")
    low = [r for r in ids if 200 <= r <= 215]
    check(len(low) == 14, "civfonts.fon: 14 FONT resources with ids 200..215 (%s)" % low)
    got = [fonts.get(i)[0] if fonts.get(i) else None for i in range(14)]
    check(got == low, "g_civFonts 0..13: the faces of FONT resources %s in resource-table order "
          "(got %s)" % (low, got))
    fam = [fonts.get(i) for i in range(14, 21)]
    ok = all(f is not None for f in fam)
    heights = [f[1] for f in fam] if ok else None
    names = set(f[2] for f in fam) if ok else None
    sizes = [10, 12, 14, 18, 24, 30, 36]
    check(ok and [f[2] for f in fam] == ["CIVTIMES%d" % n for n in sizes] and
          heights == [11, 12, 15, 18, 24, 34, 38],
          "g_civFonts 14..20: the family CIVTIMES10 .. CIVTIMES36 in size order, tmHeight "
          "11, 12, 15, 18, 24, 34, 38 from the files (got %s, %s)" % ([f[2] for f in fam] if ok else None, heights))
    check(ok and fonts[16][2] == "CIVTIMES14", "g_civFonts 16, the dialog-control face: CIVTIMES14")
    check(all(fonts.get(i) is None for i in range(21, 30)), "g_civFonts 21..29: empty (21 faces "
          "kept by EnumFunc)")


# ---- boot offsets ------------------------------------------------------------------------------

def tick_count(boot_ms, us):
    """TickCount (1100:02E1) at virtual time us: GetTickCount * 60 / 1000 in 32 bits (DESIGN.md 6)"""
    ticks = us * 1193182 // 65536000000
    gtc = (boot_ms + ticks * 54925 // 1000) & 0xFFFFFFFF
    return ((gtc * 60) & 0xFFFFFFFF) // 1000


def t_boot(variant):
    states = []
    for u in (0, 1, 0x1234, 0x7FFF):
        rid = "p49-boot-%04x" % u
        rc, res, out = run(variant, rid, None, 25000,
                           ["--boot-units", str(u), "--checkpoint", "seeded=11E8:0423",
                            "--checkpoint", "srand=11E8:0436", "--mark", "seed-call=11E8:041E"])
        ends(rid, rc, res, "WATCHDOG")
        log = (out / "run.log").read_text(encoding="utf-8")
        boot_ms = int(re.search(r"boot_units \d+ boot_ms (\d+)", log).group(1))
        check(boot_ms == (u * 1000 + 59) // 60, "%s: boot_ms %d = (u * 1000 + 59) / 60" % (rid, boot_ms))
        evs = events(out)
        us = [e for e in evs if e[0] == "mark"]
        lines = (out / "events.log").read_text(encoding="utf-8").splitlines()
        call_us = None
        for l in lines:
            w = l.split()
            if w[0] == "event" and w[6] == "mark" and l.endswith(" seed-call"):
                call_us = int(w[3])
        seeded = snapshot(out / "seeded.snap")
        seed = word(seeded, va("g_randomSeed"))
        want = tick_count(boot_ms, call_us) & 0x7FFF if call_us is not None else None
        if want == 0:
            want = 1
        check(call_us is not None and seed == want,
              "%s: g_randomSeed %04X = TickCount() & 0x7FFF at %s us (%s)"
              % (rid, seed, call_us, "%04X" % want if want is not None else "-"))
        sr = snapshot(out / "srand.snap")
        states.append((word(sr, va("g_randSeed")), word(sr, va("g_randSeed") + 2)))
        check(any(e[0] == "dialog" and e[1] == 139 for e in evs), "%s: reaches the title menu "
              "(dialog 139)" % rid)
    check(len(set(states)) == 1, "srand(time()) gives the same rand state for every boot offset "
          "(%s)" % ["%04X%04X" % (b, a) for a, b in states])


# ---- the TickCount wrap ------------------------------------------------------------------------

WRAP_MS = 71582788           # GetTickCount * 60 reaches 2^32 (findings H10)


def t_wrap(variant):
    """the wrap 5 s into the intro: the intro's timed wait (a TickCount spin without input) waits
    for a TickCount 19.9 hours away, so nothing is presented after the wrap, a key does not end
    it, and the run ends at the watchdog inside TickCount (1100:02EB); the control run, with the
    wrap at 100 s, reaches the title menu"""
    for rid, boot, script in (("p49-wrap", WRAP_MS - 5000, None),
                              ("p49-wrap-key", WRAP_MS - 5000, "key"),
                              ("p49-wrap-late", WRAP_MS - 100000, None)):
        s = None
        if script == "key":
            s = Script("p49-wrap-key: the TickCount wrap at 5 s; Space at 10 s")
            s.space(10000)
        rc, res, out = run(variant, rid, s, 40000, ["--boot-ms", str(boot)])
        log = (out / "run.log").read_text(encoding="utf-8")
        check(("boot_ms %d" % boot) in log, "%s: boot_ms %d (the wrap at %d ms)"
              % (rid, boot, WRAP_MS - boot))
        frames = [int(l.split()[3]) for l in log.splitlines() if l.startswith("frame ")]
        menu = any(e[0] == "dialog" and e[1] == 139 for e in events(out))
        if rid == "p49-wrap-late":
            ends(rid, rc, res, "WATCHDOG")
            check(menu, "%s: the title menu is reached" % rid)
        else:
            check(rc == 0 and res.startswith("result WATCHDOG") and " site 1100:02EB " in res and
                  " fault_kind 0 " in res, "%s: the watchdog stops it inside TickCount (1100:02EB)"
                  % rid)
            check(not menu and frames and max(frames) < 5000000, "%s: no present after the wrap "
                  "(the last at %d us) and no title menu" % (rid, max(frames) if frames else -1))


# ---- the list dialogs' frames (RV4 P47-R2) -------------------------------------------------------
# Frame pixels come from the stable-frame dumps (--dump-frames with --dump-from beyond the run, as
# scenarios.py: build/frames/RUN/stable-NNNNN.bmp, and final.bmp, the last present).  The list box's
# frame is the window manager's non-client drawing (user_wnd.c nc_paint, draw_scroll_bar): a black
# one-pixel border; a standard bar has a black line next to the client area, arrow buttons 15
# pixels long with a black triangle, each closed by a black line, and the track between.

BLACK = (0, 0, 0)
HILITE = (0, 0, 128)            # COLOR_HIGHLIGHT: the selected item (user_listbox.c)


def dump_stable(rid):
    """harness arguments that write the run's stable frames (and final.bmp) to build/frames/RID"""
    return ["--dump-frames", str(BUILD / "frames" / rid), "--dump-from", "100000000"]


class Frame:
    """an 8-bit BMP as hh_write_bmp writes it (bottom-up rows, 256-entry palette); each pixel is
    classed as black (k), the highlight (h) or other (.)"""

    def __init__(self, path):
        d = path.read_bytes()
        off = struct.unpack_from("<I", d, 10)[0]
        self.w, self.h = struct.unpack_from("<ii", d, 18)
        assert struct.unpack_from("<H", d, 28)[0] == 8, path
        pal = [(d[54 + 4 * i + 2], d[54 + 4 * i + 1], d[54 + 4 * i]) for i in range(256)]
        table = bytes(ord("k") if c == BLACK else ord("h") if c == HILITE else ord(".") for c in pal)
        stride = (self.w + 3) & ~3
        self.rows = [d[off + (self.h - 1 - y) * stride:off + (self.h - 1 - y) * stride + self.w]
                     .translate(table) for y in range(self.h)]

    def cls(self, x, y):
        return self.rows[y][x] if 0 <= x < self.w and 0 <= y < self.h else 0

    def black(self, x, y):
        return self.cls(x, y) == ord("k")

    def hline(self, y, x0, x1):
        """the pixels x0..x1 of row y are all black"""
        return 0 <= y < self.h and 0 <= x0 <= x1 < self.w and \
            self.rows[y][x0:x1 + 1].count(b"k") == x1 + 1 - x0

    def vline(self, x, y0, y1):
        return y0 <= y1 and all(self.black(x, y) for y in range(y0, y1 + 1))


def list_rect(f):
    """the list box's window rectangle (l, t, r, b inclusive): the black border corner whose client
    starts with the selected item's highlight (client pixel (1, 1); the dotted focus rectangle
    leaves it), whose client pixel (0, 0) is not black and whose pixel (3, 3) from the corner is not
    black (the dialog frame's 2-pixel band and inner black line give black there); None when no
    such corner exists.  The right and bottom edges are the last black column and row of the border
    lines whose inner neighbour is not black (the Civilopedia's own QdFrameRect frame lies one
    pixel outside the list, 1098:19A3, 1A3C)"""
    for y in range(f.h - 42):
        row = f.rows[y + 2]
        x2 = row.find(b"h")
        while x2 >= 0:
            x = x2 - 2
            x2 = row.find(b"h", x2 + 1)
            if not (x >= 0 and f.black(x, y) and not f.black(x + 1, y + 1) and
                    not f.black(x + 3, y + 3) and f.hline(y, x, x + 40) and f.vline(x, y, y + 40)):
                continue
            r = x
            while f.black(r + 1, y):
                r += 1
            while r > x and not (f.black(r, y + 1) and not f.black(r - 1, y + 1)):
                r -= 1
            b = y
            while f.black(x, b + 1):
                b += 1
            while b > y and not (f.black(x + 1, b) and not f.black(x + 1, b - 1)):
                b -= 1
            return (x, y, r, b)
    return None


def find_bar(f, rect, vert):
    """the standard scroll bar inside rect (l, t, r, b), as its line next to the client area:
    vertical: (x, top, bottom) of the black column; horizontal: (y, left, right) of the black row;
    None when absent"""
    l, t, r, b = rect
    if vert:
        for x in range(l + 1, r):
            y0 = t + 1
            y1 = b - 1
            if (f.vline(x, y0, y1) and x + 16 <= r and f.hline(y0 + 15, x, x + 15) and
                    f.hline(y1 - 15, x, x + 15) and
                    any(f.black(xx, yy) for xx in range(x + 2, x + 15) for yy in range(y0 + 1, y0 + 14))):
                return (x, y0, y1)
    else:
        for y in range(t + 1, b):
            x0 = l + 1
            x1 = r - 1
            if (f.hline(y, x0, x1) and y + 16 <= b and f.vline(x0 + 15, y, y + 15) and
                    f.vline(x1 - 15, y, y + 15) and
                    any(f.black(xx, yy) for xx in range(x0 + 1, x0 + 14) for yy in range(y + 2, y + 15))):
                return (y, x0, x1)
    return None


def stable_of(out, rid, dialog):
    """the first stable frame after dialog DIALOG opened (its event's stable line), as a Frame"""
    lines = (out / "events.log").read_text(encoding="utf-8", errors="replace").splitlines()
    ev = None
    for line in lines:
        w = line.split()
        if w[0] == "event" and len(w) > 8 and w[6] == "dialog" and int(w[7], 16) == dialog:
            ev = w[1]
            break
    for line in lines:
        w = line.split()
        if ev is not None and w[0] == "stable" and w[1] == ev:
            path = BUILD / "frames" / rid / ("stable-%05d.bmp" % int(w[3]))
            return Frame(path) if path.exists() else None
    return None


def list_frame_check(rid, out, dialog, bar, why, frame=None, when="opened"):
    """RV4 P47-R2 (the user's decision of 2026-10-11): after the opening paints the list shows its
    border, and its scroll bar if and only if the items need more than one page; bar: "v", "h" or
    None"""
    f = frame if frame is not None else stable_of(out, rid, dialog)
    if not check(f is not None, "%s: the frame after dialog %d %s was dumped" % (rid, dialog, when)):
        return
    rect = list_rect(f)
    l, t, r, b = rect if rect is not None else (0, 0, 0, 0)
    check(rect is not None and r - l > 60 and b - t > 60 and f.hline(t, l, r) and f.hline(b, l, r) and
          f.vline(l, t, b) and f.vline(r, t, b),
          "%s: dialog %d %s: the list's black border is drawn around it (%s)" % (rid, dialog, when, rect))
    if rect is None:
        return
    v = find_bar(f, rect, True)
    h = find_bar(f, rect, False)
    if bar is None:
        check(v is None and h is None, "%s: dialog %d %s: no scroll bar (%s)" % (rid, dialog, when, why))
    else:
        got = v if bar == "v" else h
        other = h if bar == "v" else v
        check(got is not None and other is None,
              "%s: dialog %d %s: the %s scroll bar is drawn: its line, arrows with black triangles "
              "(%s; line %s)" % (rid, dialog, when, "vertical" if bar == "v" else "horizontal", why, got))


def t_listbar(variant):
    """RV4 P47-R2: Find City with more cities than rows (a vertical bar), the Civilopedia's complete
    list (a horizontal bar, also after the hide and show around a selection) and its Military Units
    list, whose items fit (no bar); p49-findcity checks Find City with items that fit"""
    image = saveedit.load(SAVE)
    human = saveedit.get(image, "humanPlayer")
    edits = []
    # 25 more cities of civ 2 (slots 5..29, names 200..224) in a block of the map, every square
    # visible to the human, and the save's own cities visible too: 30 items, more than the rows
    for k in range(25):
        x, y = 30 + k % 5, 20 + k // 5
        edits += new_city(5 + k, x, y, 2, 1, 200 + k, "Town%02d" % k)
        edits.append(("byte[%d]" % (VISIBILITY + x * 50 + y), "|=0x%X" % (1 << human)))
    for i in range(128):
        c = CITIES + i * 28
        if image[c + 6] != 0xFF:
            edits.append(("byte[%d]" % (VISIBILITY + image[c + 4] * 50 + image[c + 5]),
                          "|=0x%X" % (1 << human)))
    SAVES.mkdir(parents=True, exist_ok=True)
    saveedit.edit(SAVE, SAVES / "FINDBAR.SAV", edits)
    s = Script("p49-findcity-bar: FINDBAR.SAV (25 cities added, every city visible to the human;\n"
               "RV4 P47-R2): Load a Saved Game, then Find City (Ctrl+F, dialog 131): 30 items, more\n"
               "than its rows; Escape closes it")
    load_save(s)
    s.ctrl(25000, "F")
    s.vkey(28000, 0x1B, 0x01, None, 0)
    rid = "p49-findcity-bar"
    rc, res, out = run(variant, rid, s, 31000,
                       ["--seed-file", str(SAVES / "FINDBAR.SAV") + "=FINDBAR.SAV",
                        "--file-answer", "FINDBAR.SAV"] + dump_stable(rid))
    ends(rid, rc, res, "WATCHDOG")
    # P47b (review finding 2 of P47-R2): before rule 2 the bar's exposure stalled the dialog's loop
    # (1098:1BEE) and this run stopped at the step watchdog with the virtual clock standing still
    vt_limit(rid, res, 31000)
    n = len([e for e in events(out) if e[0] == "lbitem"])
    check(n == 30, "%s: 30 items in the list (%d)" % (rid, n))
    list_frame_check(rid, out, 131, "v", "30 items, more than a page")
    # P47b (review finding 1 of P47-R2): the host view grows to 1024x768 while Find City is open;
    # the game screen follows (--game-screen view, F110) and moves the Status window, whose WM_PAINT
    # RunListBoxDialog's loop (1098:1BEE) passes to IsDialogMessage only.  Before P47b the loop got
    # it for ever with the virtual clock standing still (the step watchdog; civ64 took no host
    # input, F86, and hung); now it is an idle poll (queue.c), so the dialog takes the Enter
    # character, closes (the selected city), and the game goes on to the run's virtual-time limit
    s = Script("p49-findcity-resize: FINDBAR.SAV: Load a Saved Game, Find City (Ctrl+F, dialog 131);\n"
               "the host view grows to 1024x768 while it is open (the game screen follows, F110);\n"
               "Enter chooses the selected city and closes the dialog (P47b)")
    load_save(s)
    s.ctrl(25000, "F")
    s.at(26000, "hostsize 1024x768")
    s.char(28000, 0x0D, "active")
    rid = "p49-findcity-resize"
    rc, res, out = run(variant, rid, s, 31000,
                       ["--seed-file", str(SAVES / "FINDBAR.SAV") + "=FINDBAR.SAV",
                        "--file-answer", "FINDBAR.SAV", "--game-screen", "view"] + dump_stable(rid))
    ends(rid, rc, res, "WATCHDOG")
    vt_limit(rid, res, 31000)
    evs = events(out)
    opened = [e[4] for e in evs if e[0] == "dialog" and e[1] == 0x83]
    follow = [e[4] for e in evs if e[0] == "screen" and e[1] == 1024 and e[2] == 768 and
              "follows" in e[3]]
    closed = [e[4] for e in evs if e[0] == "windows" and e[1] == 3 and e[4] >= 28000000]
    check(len(opened) == 1 and len(follow) == 1 and opened[0] <= follow[0] < 28000000,
          "%s: the game screen followed the host to 1024x768 while dialog 131 was open (opened at "
          "%s us, followed at %s us)" % (rid, opened, follow))
    check(len(closed) >= 1 and len(follow) == 1 and closed[0] > follow[0],
          "%s: after it the dialog took the Enter character and closed: three windows left at %s us"
          % (rid, closed[:1]))
    final = BUILD / "frames" / rid / "final.bmp"
    f = Frame(final) if final.exists() else None
    check(f is not None and (f.w, f.h) == (1024, 768),
          "%s: the last presented frame is 1024x768 (%s)" % (rid, (f.w, f.h) if f else None))
    # the Civilopedia: Complete (more columns than fit), Enter shows the first topic in the dialog
    # (the list hidden, 1098:1C72), Enter returns to the list (shown again, 1098:1C8F); the run ends
    # there, so final.bmp is the list after the hide and show.  The check after the hide and show is
    # a guard, not a test of rule 1 (P47b, review finding 3): RunPediaModalLoop dispatches the
    # dialog's paint while the list is hidden, and the show draws the list's frame with nothing
    # painting over it afterwards, so it passes with rule 1 switched off as well (P47b experiment
    # build, p47b-record.md); test_user's test_p47r2 (3) tests the w16 hide/show sequence
    s = Script("p49-pedia: Load a Saved Game; Civilopedia > Complete (601, dialog 130): the list;\n"
               "Enter shows the selected topic, Enter returns to the list (RV4 P47-R2)")
    load_save(s)
    s.menu(25000, "P", "c")
    s.char(28000, 0x0D, "active")
    s.char(31000, 0x0D, "active")
    rid = "p49-pedia"
    rc, res, out = run(variant, rid, s, 34000, ["--file-answer", "CAE3540B.SAV"] + dump_stable(rid))
    ends(rid, rc, res, "WATCHDOG")
    hits = mark_hits(out)
    check(hits.get("civilopedia-page", 0) > 0, "%s: the topic page was shown" % rid)
    list_frame_check(rid, out, 130, "h", "the complete list needs more than three columns")
    final = BUILD / "frames" / rid / "final.bmp"
    list_frame_check(rid, out, 130, "h", "the complete list needs more than three columns",
                     Frame(final) if final.exists() else None,
                     "after the topic, hidden and shown again (guard: holds without rule 1 too)")
    s = Script("p49-pedia-units: Load a Saved Game; Civilopedia > Military Units (604, dialog 130):\n"
               "the list, whose items fit in its columns (RV4 P47-R2); Escape closes it")
    load_save(s)
    s.menu(25000, "P", "u")
    s.char(28000, 0x1B, "active")
    rid = "p49-pedia-units"
    rc, res, out = run(variant, rid, s, 31000, ["--file-answer", "CAE3540B.SAV"] + dump_stable(rid))
    ends(rid, rc, res, "WATCHDOG")
    list_frame_check(rid, out, 130, None, "the units fit in two columns")


# ---- Find City ---------------------------------------------------------------------------------

CITIES = 0x16E2              # City[128], 28 bytes (claude/docs/structs/misc.md 3, Windows image)
VISIBILITY = 0x589A          # tileVisibility[x * 50 + y]
NAMES = 0x6B4A               # cityNames[256][32]
# five names (the save has five cities): stricmp puts "alpha" before "Zeta" (folded), '[' (0x5B)
# and '^' (0x5E) after the letters and 0xC4 last; '\', ']', '_' and '`' follow inside the names
TEST_NAMES = [b"^_`", b"\xc4ra", b"Zeta", b"[\\]", b"alpha"]


def stricmp_key(s):
    """Borland stricmp (1000:36DE): 'a'..'z' folded to upper case, bytes compared unsigned"""
    return bytes(c - 0x20 if 0x61 <= c <= 0x7A else c for c in s)


def t_findcity(variant):
    image = saveedit.load(SAVE)
    human = saveedit.get(image, "humanPlayer")
    shown = []
    changes = []
    seen = 0
    for i in range(128):
        c = CITIES + i * 28
        x, y, status, name = image[c + 4], image[c + 5], image[c + 6], image[c + 0x16]
        if status != 0xFF:
            seen += bool(image[VISIBILITY + x * 50 + y] & (1 << human))
            changes.append(("byte[%d]" % (VISIBILITY + x * 50 + y), "|=0x%X" % (1 << human)))
            shown.append(name)
    n = min(len(shown), len(TEST_NAMES))
    check(n >= 5, "CAE3540B.SAV: %d cities (%d of them visible to the human; the edit makes every "
          "city square visible to the human)" % (len(shown), seen))
    for k in range(n):
        base = NAMES + shown[k] * 32
        for j, b in enumerate(TEST_NAMES[k] + b"\0"):
            changes.append(("byte[%d]" % (base + j), b))
    for k in range(n, len(shown)):           # the rest keep their names
        pass
    SAVES.mkdir(parents=True, exist_ok=True)
    saveedit.edit(SAVE, SAVES / "FINDCITY.SAV", changes)
    s = Script("p49-findcity: FINDCITY.SAV (the human's visible cities renamed, P4-9): Load a Saved\n"
               "Game, then Find City (Ctrl+F, dialog 131): its list is filled in the game's qsort\n"
               "order; Escape closes it")
    load_save(s)
    s.ctrl(25000, "F")
    s.vkey(28000, 0x1B, 0x01, None, 0)
    rc, res, out = run(variant, "p49-findcity", s, 31000,
                       ["--seed-file", str(SAVES / "FINDCITY.SAV") + "=FINDCITY.SAV",
                        "--file-answer", "FINDCITY.SAV"] + dump_stable("p49-findcity"))
    ends("p49-findcity", rc, res, "WATCHDOG")
    evs = events(out)
    check(any(e[0] == "dialog" and e[1] == 131 for e in evs), "p49-findcity: dialog 131 opened")
    items = [bytes.fromhex(e[3]) for e in evs if e[0] == "lbitem"]
    names = set(TEST_NAMES[:n])
    old = [image[NAMES + shown[k] * 32:NAMES + shown[k] * 32 + 32].split(b"\0")[0]
           for k in range(n, len(shown))]
    want = sorted(list(names) + old, key=stricmp_key)
    check(items == want, "p49-findcity: %d items in stricmp order (%s)" % (
        len(items), " ".join(repr(x)[2:-1] for x in items)))
    check(all(any(ch in it for it in items) for ch in (b"[", b"\\", b"]", b"^", b"_", b"`")) and
          any(max(it) >= 0x80 for it in items),
          "p49-findcity: the list holds names with [ \\ ] ^ _ ` and bytes >= 0x80")
    # RV4 P47-R2: the items fit on one page: the list's border, no bar
    list_frame_check("p49-findcity", out, 131, None, "the five items fit")


# ---- civ.prf -----------------------------------------------------------------------------------

def t_prf(variant):
    prf = (BUILD / "gamedata" / "civ.prf").read_bytes()
    check(len(prf) == 26, "gamedata civ.prf: 26 bytes (three RECTs and gameOptions 0x%04X)"
          % struct.unpack_from("<H", prf, 0x18)[0])
    rc, res, out = run(variant, "p49-prf-start", None, 25000,
                       ["--checkpoint", "before=1008:017C", "--checkpoint", "after=1008:0190"])
    ends("p49-prf-start", rc, res, "WATCHDOG")
    before = snapshot(out / "before.snap")
    after = snapshot(out / "after.snap")
    file_opts = struct.unpack_from("<H", prf, 0x18)[0]
    check(word(after, va("g_gameOptions")) == file_opts and
          bytes(after[0x1420][(va("g_preferences") & 0xFFFF):(va("g_preferences") & 0xFFFF) + 26]) == prf,
          "p49-prf-start: LoadPreferences reads civ.prf into g_preferences and g_gameOptions 0x%04X "
          "(before: 0x%04X)" % (file_opts, word(before, va("g_gameOptions"))))
    s = Script("p49-prf: Load a Saved Game; File > Options > Sound (109) toggled; File > Quit, 'y'\n"
               "and Enter: ShutdownGame's SavePreferences writes civ.prf")
    load_save(s)
    s.menu(25000, "F", "o")
    s.char(26000, "u")
    s.menu(28000, "F", "q")
    s.char(31000, "y", "active")
    s.char(31500, 0x0D, "active")
    rc, res, out = run(variant, "p49-prf", s, 40000, ["--file-answer", "CAE3540B.SAV"])
    ends("p49-prf", rc, res, "EXIT")
    new = (BUILD / "run" / "p49-prf" / "civ.prf").read_bytes()
    check(len(new) == 26 and new[:0x18] == prf[:0x18] and
          struct.unpack_from("<H", new, 0x18)[0] == file_opts ^ 0x10,
          "p49-prf: civ.prf rewritten at exit: the three rectangles as read, gameOptions 0x%04X "
          "(Sound, bit 0x10, toggled)" % (struct.unpack_from("<H", new, 0x18)[0] if len(new) >= 26 else -1))
    # FIDELITY F103: the same run with civ64's start-up layout (--fit-layout 1).  gamedata's civ.prf
    # (written on a 2560x1600 desktop) does not fit 640x480, so the map, World Map and Status
    # windows open at the default layout, and the openers' SetRect (1208:0D28 and the others)
    # records it for SavePreferences
    # MODERN-28 (X2, MS28-6; user_wnd.c layout_follow): a civ.prf without a remembered screen whose rectangles
    # reach beyond 640x480 follows this screen first (its extent, 2560x1600 here, stands for the old screen):
    # the map window's right and bottom edges move to 640,480, the Status window by the bottom difference; the
    # result fits, so it is admitted instead of the default layout (Status 0,119..168,480 then overlaps the
    # World Map's bottom 13 rows: the followed sizes are kept)
    # PARITY-WM (FIDELITY F361, the user's decision of 2026-11-25, superseding X2 for this file): the followed
    # Status window 168 x 361 is larger than the game's own (166 x 332: 0xA0 + 2 SM_CXFRAME wide, 0x149 +
    # SM_CYFRAME high), written under other window metrics, so the default layout replaces all three again
    fit = struct.pack("<12h", 165, 0, 640, 480, 0, 0, 166, 127, 0, 126, 166, 458)
    rc, res, out = run(variant, "p49-prf-fit", s, 40000,
                       ["--file-answer", "CAE3540B.SAV", "--fit-layout", "1"])
    ends("p49-prf-fit", rc, res, "EXIT")
    new = (BUILD / "run" / "p49-prf-fit" / "civ.prf").read_bytes()
    check(prf[:0x18] != fit and len(new) == 26 and new[:0x18] == fit and
          struct.unpack_from("<H", new, 0x18)[0] == file_opts ^ 0x10,
          "p49-prf-fit (--fit-layout 1, F103): civ.prf rewritten at exit with the default layout "
          "(PARITY-WM, F361; map 165,0..640,480, World Map 0,0..166,127, Status 0,126..166,458): %s" %
          (" ".join(str(v) for v in struct.unpack_from("<12h", new)) if len(new) >= 24 else "short"))
    # FIDELITY F105: civ64's game screen.  The title screens run on 640x480; when WdwMapOpen
    # creates the map window the screen becomes the 960x540 that --game-screen gives, the default
    # layout is that screen's, and every present is still the RGB conversion of the screen
    # MODERN-28 (X2): followed as above, to the 960x540 game screen; PARITY-WM (F361): then replaced by that
    # screen's default layout, as above
    game = struct.pack("<12h", 165, 0, 960, 540, 0, 0, 166, 127, 0, 126, 166, 458)
    rc, res, out = run(variant, "p49-prf-game", s, 40000,
                       ["--file-answer", "CAE3540B.SAV", "--fit-layout", "1", "--game-screen",
                        "960x540", "--presented", "1"])
    ends("p49-prf-game", rc, res, "EXIT")
    new = (BUILD / "run" / "p49-prf-game" / "civ.prf").read_bytes()
    check(len(new) == 26 and new[:0x18] == game and
          struct.unpack_from("<H", new, 0x18)[0] == file_opts ^ 0x10,
          "p49-prf-game (--game-screen 960x540, F105): civ.prf at exit holds the 960x540 default "
          "layout (PARITY-WM, F361; map 165,0..960,540): %s" %
          (" ".join(str(v) for v in struct.unpack_from("<12h", new)) if len(new) >= 24 else "short"))
    switch = [e for e in events(out) if e[0] == "screen"]
    pres = (out / "presented.log").read_text(encoding="utf-8").splitlines()
    sizes = [l.split(" w ")[1].split(" sha256")[0] for l in pres if l.startswith("presented ")]
    check(len(switch) == 1 and switch[0][1] == 960 and switch[0][2] == 540 and
          "640 h 480" in sizes and sizes[-1] == "960 h 540" and
          sizes.index("960 h 540") > max(i for i, v in enumerate(sizes) if v == "640 h 480") and
          (" relation_mismatches 0 " in pres[-1] + " "),
          "p49-prf-game: one switch to 960x540 (event %s); presents at 640x480, then only at "
          "960x540; %s" % (switch[0][1:3] if switch else "none", pres[-1] if pres else "no log"))


# ---- the C1 bytes ------------------------------------------------------------------------------

def t_c1(variant):
    s = Script("p49-c1: Load a Saved Game: InitGameColorTables runs after the title menu (1008:01AD)")
    load_save(s)
    rc, res, out = run(variant, "p49-c1", s, 25000, ["--checkpoint", "colors=10E8:2E7D",
                                                      "--file-answer", "CAE3540B.SAV"])
    ends("p49-c1", rc, res, "WATCHDOG")
    segs = snapshot(out / "colors.snap")
    seg = segs[0x12D8]
    check(len(seg) >= 0x4616, "p49-c1: the 12D8 image admits 0x%X bytes (at least 0x4616)" % len(seg))
    b = seg[0x460E:0x4616]
    check(all(0x0B <= x <= 0x4A for x in b), "p49-c1: 12D8:460E..4615 hold palette entries "
          "bestEntry + 0x0B after InitGameColorTables (%s)" % b.hex())
    check(word(segs, va("g_messageTimerId")) == b[0] | (b[1] << 8),
          "p49-c1: g_messageTimerId (12D8:460E) is overwritten by them (0x%04X)"
          % word(segs, va("g_messageTimerId")))


def c2_layout(variant):
    """the {x, y, class} records of g_spaceshipLayout (1290:0000, 0xFF-terminated), read from the
    running game (the table is not copied into the repository)"""
    s = Script("p49-c2-layout: Load a Saved Game; g_spaceshipLayout is read from a checkpoint")
    load_save(s)
    rc, res, out = run(variant, "p49-c2-layout", s, 25000, ["--checkpoint", "layout=10E8:2E7D",
                                                             "--file-answer", "CAE3540B.SAV"])
    ends("p49-c2-layout", rc, res, "WATCHDOG")
    seg = snapshot(out / "layout.snap")[va("g_spaceshipLayout") >> 16]
    layout = []
    for k in range(68):
        x, y, c = seg[k * 3], seg[k * 3 + 1], seg[k * 3 + 2]
        if x == 0xFF:
            break
        layout.append((x, y, c))
    return layout


def c2_edits(layout, mask=None):
    """civ 3's city completes an SS Structural (as p49-find-space: production 0xEA, 900 shields,
    every advance, the Apollo Program in city 3); civ 3's grid (save image 0xA0AC + civ * 0xB4 +
    x * 12 + y) holds every layout part except the cell of the first record (a structural, left
    empty for the new part) and the modules after the first habitation (class 6), the first two
    life support (7) and the first solar (8): AiPlaceSpaceshipPart places the part and estimates
    200 / 3 = 66 % (the life-support factor applies to visible ships only, 1070:0327). The human
    knows every advance, has started a ship (g_spaceshipFlags bit 9) and is not launched, and
    civRank[1] = 0 is not above civRank[3] = 3: the earlier triggers fail and the rule reads
    g_treasury[g_aliveCivsMask] (1030:298E). mask: g_aliveCivsMask (0xBF in the save)"""
    grid = 0xA0AC + 3 * 0xB4
    keep = {6: 1, 7: 2, 8: 1}
    edits = (city_bytes(3, 9, 0xEA) + city_bytes(3, 0x0E, 900, 2) +
             [("civKnownAdvances[%d][%d]" % (c, w), 0xFFFF) for c in (1, 3) for w in range(5)] +
             [("byte[%d]" % (0x9B4C + 19 * 2), 3), ("byte[%d]" % (0x9B4C + 19 * 2 + 1), 0)] +
             [("spaceshipFlags", 1 << 9)] +
             [("byte[%d]" % (0x0902 + 2 * c + k), (v >> (8 * k)) & 0xFF)       # civRank
              for c, v in ((1, 0), (3, 3)) for k in (0, 1)])
    for x, y, c in layout:
        if (x, y) == layout[0][:2]:
            continue
        if c >= 6:
            if keep[c] == 0:
                continue
            keep[c] -= 1
        edits.append(("byte[%d]" % (grid + x * 12 + y), c))
    if mask is not None:
        edits.append(("aliveCivsMask", mask))
    return edits


def t_c2(variant):
    layout = c2_layout(variant)
    check(len(layout) == 67, "p49-c2: g_spaceshipLayout has 67 records (%d)" % len(layout))
    SAVES.mkdir(parents=True, exist_ok=True)
    for rid, name, mask in (("p49-c2", "C2LAUNCH.SAV", None), ("p49-c2-fault", "C2FAULT.SAV", 0xFF)):
        saveedit.edit(SAVE, SAVES / name, c2_edits(layout, mask))
        s = Script("%s: %s (P4-9, the C2 bytes): civ 3 completes a spaceship part; the AI launch "
                   "rule reads g_treasury[g_aliveCivsMask]" % (rid, name))
        sc_find_turn(s)
        rc, res, out = run(variant, rid, s, 70000,
                           ["--seed-file", str(SAVES / name) + "=" + name, "--file-answer", name,
                            "--checkpoint", "c2=1030:28A7"])
        hits = mark_hits(out)
        check(hits.get("C2-1", 0) > 0, "%s: finding C2 statement executed (C2-1 %d)"
              % (rid, hits.get("C2-1", 0)))
        if mask is None:
            ends(rid, rc, res, "WATCHDOG")
            a = snapshot(out / "c2.snap")
            m = word(a, va("g_aliveCivsMask"))
            pct = word(a, va("g_spaceshipSuccessPct"), True)
            read = word(a, va("g_treasury") + 2 * m, True)
            launched = word(snapshot(out / "watchdog.snap"), va("g_spaceshipFlags")) >> 3 & 1
            check(m == 0xBF and 40 <= pct <= 75, "%s: at 1030:28A7 the estimate is %d %% and the "
                  "mask 0x%02X" % (rid, pct, m))
            check(launched == (read > 1000), "%s: civ 3 launches (%d) as the word at 12D8:%04X "
                  "(g_treasury[0x%02X]) is %d, > 1000" % (rid, launched, 0x4444 + 2 * m, m, read))
        else:
            check(res.startswith("result FAULT ") and " fault_address 12D84642 " in res and
                  " site 1030:28A7 " in res,
                  "%s: mask 0xFF reads 12D8:4642, beyond the 0x4620-byte segment: the fault policy "
                  "stops the run in the launch rule's statement (%s)" % (rid, res[:110]))


# ---- targeted scenarios for findings (G, C, R) --------------------------------------------------

def mark_hits(out):
    """{NAME: hits} from the end lines `mark NAME SSSS:OOOO hits N` of events.log"""
    hits = {}
    for line in (out / "events.log").read_text(encoding="utf-8", errors="replace").splitlines():
        w = line.split()
        if len(w) == 5 and w[0] == "mark" and w[3] == "hits":
            hits[w[1]] = int(w[4])
    return hits


def city_bytes(i, off, value, size=1):
    return [("byte[%d]" % (CITIES + i * 28 + off + k), (value >> (8 * k)) & 0xFF) for k in range(size)]


def unit_byte(civ, slot, field, value):
    return [("byte[%d]" % saveedit.unit_offset(civ, slot, field), value & 0xFF)]


def end_turn_prefix(s):
    """load-save.script up to the last Enter of the Zulu audience (51 s), which comes in the middle
    of the AI civs' turn 23; the other AI civs then move"""
    for line in (HERE / "load-save.script").read_text(encoding="utf-8").splitlines():
        s.lines.append(line)
        if line.startswith("at 51000 char 0D"):
            s.hwnd = None
            return
    raise SystemExit("load-save.script: the end of the audience not found")


# Each scenario: (run id, save name, edits, script builder, virtual ms, {finding: [marks]}, effect
# checks on the final snapshot or None, text).
# City numbers are the save's (claude/docs/structs/city.md: +6 status, +7 size, +9 production,
# +0x0C foodStored, +0x0E shieldsStored, +0 buildings): city 0 is the human's (civ 1), cities 1..4
# belong to civs 2, 5, 3 and 7.
def sc_find_ai(s):
    end_turn_prefix(s)
    for t in (53000, 55000, 57000):              # messages of the AI turns, if any
        s.char(t, 0x0D, "active")


def contact(s):
    """load the save; a human unit next to the Zulus (civ 2) makes contact at once: Shaka's audience
    opens at about 23.2 s and gets load-save.script's answers, 10 s earlier (Enter, 'a' Accept,
    Enter each); from 43 s the unit at (61,12) asks for orders first"""
    load_save(s)
    s.vkey(30000, 0x0D, 0x1C, None, 0)
    for t, c in ((32000, 0x61), (32500, 0x0D), (35000, 0x0D), (37000, 0x0D), (39000, 0x0D),
                 (41000, 0x0D)):
        s.char(t, c, "active")


def sc_find_walls(s):
    contact(s)
    for t in range(43000, 49000, 1000):          # VK_LEFT for each unit that asks: the Legion
        s.vkey(t, 0x25, 0x14B, None, 0)          # at (61,12) attacks (60,12)
    for t in (50000, 52000):
        s.char(t, 0x0D, "active")


def sc_find_capture(s):
    contact(s)
    s.vkey(43000, 0x25, 0x14B, None, 0)          # VK_LEFT: the Legion enters the empty city
    for t in (45000, 47000, 49000, 51000, 53000):
        s.char(t, 0x0D, "active")


def sc_find_diplomat(s):
    contact(s)
    s.vkey(43000, 0x25, 0x14B, None, 0)          # VK_LEFT: the Diplomat enters the city
    for t, c in ((45000, 0x69), (45300, 0x69), (45600, 0x69), (46000, 0x0D)):  # the third 'i':
        s.char(t, c, "active")                   # Investigate, Industrial Sabotage, Incite a Revolt
    for t in (48000, 50000, 52000):
        s.char(t, 0x0D, "active")


def sc_find_sabotage(s):
    contact(s)
    s.vkey(43000, 0x25, 0x14B, None, 0)          # VK_LEFT: the Diplomat enters the city
    for t, c in ((45000, 0x69), (45300, 0x69), (46000, 0x0D)):   # the second 'i': Industrial
        s.char(t, c, "active")                                   # Sabotage
    for t in (48000, 50000, 52000):
        s.char(t, 0x0D, "active")


def sc_find_bribe(s):
    contact(s)
    s.vkey(43000, 0x25, 0x14B, None, 0)          # VK_LEFT: the Diplomat meets the Zulu Militia
    s.char(45000, 0x70, "active")                # 'p': the offer's Pay item (shown when the
    for t in (45500, 47000, 49000, 51000):       # treasury covers the price)
        s.char(t, 0x0D, "active")


def sc_find_turn(s):
    end_turn_prefix(s)
    for t in range(53000, 69000, 2000):          # messages of the AI turns, if any; Space for a
        s.char(t, 0x0D, "active")                # unit that asks for orders in the next turn
        s.vkey(t + 1000, 0x20, 0x39, 0x20, 0)


def sc_find_stack(s):
    load_save(s)
    s.click(25000, 378, 183)                     # (65,11), as in p4-city: the unit stack (141)
    s.click(27000, 240, 236)                     # the row (Settlers, Rome) at screen 240,236
    s.click(28000, 420, 243)                     # OK
    for t in (29500, 31500):
        s.char(t, 0x0D, "active")


def sc_find_fortress(s):
    load_save(s)
    for t in (25500, 26500, 27500, 28500):       # 'f' for each unit that asks: Settlers build a
        s.char(t, 0x66, "active")                # fortress


def sc_find_trireme(s):
    load_save(s)
    for t in (25500, 26500, 27500, 28500):       # VK_UP for each unit that asks: a Trireme in
        s.vkey(t, 0x26, 0x148, None, 0)          # column 0 moves north


def sc_find_mercenary(s):
    contact(s)
    s.vkey(43000, 0x25, 0x14B, None, 0)          # VK_LEFT: the Diplomat enters the city
    for t, c in ((45000, 0x6D), (47000, 0x0D),   # 'm' Meet with King; Enter: the greeting
                 (49000, 0x0D), (51000, 0x61), (51500, 0x0D),   # 'a' Accept the peace treaty
                 (53500, 0x0D), (55500, 0x0D),   # the treaty and welcome speeches
                 (57500, 0x68), (58000, 0x0D),   # 'h' "Have a military proposal for you."
                 (60000, 0x0D),                  # the first target (the French, civ 3)
                 (61500, 0x79), (62000, 0x0D),   # 'y' "Yes, we will gladly pay."
                 (64000, 0x0D), (66000, 0x0D), (68000, 0x0D)):
        s.char(t, c, "active")


def sc_find_caravan(s):
    contact(s)
    s.vkey(43000, 0x25, 0x14B, None, 0)          # VK_LEFT: the Caravan enters the city
    for t in (45000, 47000, 49000, 51000):
        s.char(t, 0x0D, "active")


def active_units(segs, civ, utype):
    return word(segs, va("g_activeUnits") + (civ * 28 + utype) * 2)


def city_buildings(segs, i):
    seg = segs[va("g_cities") >> 16]
    return struct.unpack_from("<I", seg, (va("g_cities") & 0xFFFF) + i * 28)[0]


def fx_ai(segs):
    return [(active_units(segs, 2, 0x1A) == 0, "G13: civ 2 has no Diplomat (activeUnits[2][26] 0)"),
            (word(segs, va("g_civContactTurn") + 2) == 0xFFFF,
             "G16: civ 5's Nuclear wrote -1 to g_civContactTurn[1], the human's slot"),
            (active_units(segs, 3, 0x1B) == 0, "G10: civ 3's Caravan was deleted by the trade "
             "(activeUnits[3][27] 0)"),
            (city_buildings(segs, 4) & 1 == 0, "G12: civ 7's only city lacks the Palace bit after "
             "completing a Palace (buildings 0x%X)" % city_buildings(segs, 4))]


def replay_destroyed(segs):
    """(civ, destroyer) of the replay events 13 (AddReplayEvent 11C0:3BF5: a byte with the type in
    its high nibble, the turn, then the data bytes) in g_replayLog[0 .. g_replayLogLength)"""
    n = word(segs, va("g_replayLogLength"))
    base = va("g_replayLog")
    log = segs[base >> 16][base & 0xFFFF:(base & 0xFFFF) + n]
    return {(log[i + 2], log[i + 3]) for i in range(len(log) - 3) if log[i] >> 4 == 0x0D}


def fx_capture(segs):
    b = city_buildings(segs, 1)
    owner = segs[va("g_cities") >> 16][(va("g_cities") & 0xFFFF) + 28 + 0x0B]
    return [(owner == 1, "civ 2's city now belongs to the human (owner %d)" % owner),
            (b & 0x1F0000 == 0, "G2: improvements 17..21 (bits 16..20, all set before) are all "
             "lost in the capture (buildings 0x%X)" % b)]


def unit_count(segs, civ, utype):
    base = va("g_units") + civ * 0x600
    seg = segs[base >> 16]
    return sum(1 for k in range(128) if seg[(base & 0xFFFF) + k * 12 + 3] == utype)


def fx_bribe(segs):
    zulu, human = active_units(segs, 2, 1), active_units(segs, 1, 1)
    nz, nh = unit_count(segs, 2, 1), unit_count(segs, 1, 1)
    return [(zulu == nz - 1 and human == nh + 1,
             "G33: after the bribe g_activeUnits counts one Militia too few for civ 2 (%d, units %d) "
             "and one too many for the human (%d, units %d)" % (zulu, nz, human, nh))]


def new_city(slot, x, y, owner, size, name_index, name):
    """the edits that found a city in a free slot: the City record (city.md; status 0, size,
    production 1, owner, no buildings, three empty routes, two empty stored units), its name in
    g_cityNames, the city bit of the square (map page (x, y+100), bit 0) and the occupancy
    (map page (x+160, y): the civ, no units)"""
    c = CITIES + slot * 28
    rec = [0] * 28
    rec[4], rec[5], rec[6], rec[7], rec[9], rec[0x0B] = x, y, 0, size, 1, owner
    rec[0x16] = name_index
    rec[0x17:0x1A] = [0xFF] * 3
    rec[0x1A:0x1C] = [0xFF] * 2
    edits = [("byte[%d]" % (c + k), v) for k, v in enumerate(rec)]
    edits += [("byte[%d]" % (NAMES + name_index * 32 + k), b)
              for k, b in enumerate(name.encode("ascii") + b"\0")]
    edits += [("byte[%d]" % saveedit.page_offset(x, y + 100), "|=1"),
              ("byte[%d]" % saveedit.page_offset(x + 160, y), owner)]
    return edits


def fx_trireme(segs):
    n = unit_count(segs, 1, 16)
    return [(n == 4, "G53: all four Triremes are kept (%d); the squares around column 0 rows 19..29 "
             "are ocean in columns 79, 0 and 1, so with the column wrapped the scan would find no "
             "land and delete the Trireme" % n)]


def fx_famine(segs):
    ev = replay_destroyed(segs)
    # CheckCivilizationDestroyed ends with InitCivilization (10E8:1D3C): the slot is filled again,
    # so the evidence is the announcement's replay event, not g_aliveCivsMask
    return [((5, 0) in ev, "G19: replay event 13 records civ 5 destroyed by civ 0 (the barbarians) "
             "after its only city starved (events %s)" % sorted(ev)),
            ((4, 0) in ev, "G19: replay event 13 records civ 4 (no city, no Settlers) destroyed by "
             "civ 0")]


def crowd(shields=0, treasury=None, know=False):
    """the crowded world of the random city picks (C7, G6, G44): gameTurn 60 (ProcessGameTurn's
    random-disaster loop runs after turn 50); every free slot 5..127 gets a size-21 city of civ 2,
    3, 5 or 7 (by slot) on the next land square, scanning rows 2..47 and columns 2..77, that is
    not next to an existing city or unit or a city already placed; all 20 radius squares worked;
    shieldsStored = shields; the whole map visible to every civ (ProcessCity drops the squares
    its owner has not seen, 1030:0FA9, and the citizens would all be entertainers); civ 2, 3, 5
    and 7 in contact with the human (diplomacy status 0x13 both ways, as the Romans and civ 4 have
    in the save), so no first-contact audience stops the turns; civCityCount follows; with know,
    civ 2, 3, 5 and 7 know every advance"""
    image = saveedit.load(SAVE)
    taken = set()
    for i in range(128):
        if image[CITIES + i * 28 + 6] != 0xFF:
            taken.add((image[CITIES + i * 28 + 4], image[CITIES + i * 28 + 5]))
    for civ in range(8):
        for k in range(128):
            o = saveedit.unit_offset(civ, k, 0)
            if image[o + 3] != 0xFF and image[o + 1] != 0:
                taken.add((image[o + 1], image[o + 2]))
    counts = [0] * 8
    for i in range(128):
        if image[CITIES + i * 28 + 6] != 0xFF:
            counts[image[CITIES + i * 28 + 0x0B]] += 1
    edits = [("gameTurn", 60)] + [("byte[%d]" % (VISIBILITY + k), 0xFF) for k in range(80 * 50)]
    slot = 5
    for y in range(2, 48):
        for x in range(2, 78):
            if slot > 127 or image[saveedit.page_offset(x, y)] == 1:      # terrain 1: ocean
                continue
            if any(abs(x - a) <= 1 and abs(y - b) <= 1 for a, b in taken):
                continue
            owner = (2, 3, 5, 7)[slot % 4]
            edits += new_city(slot, x, y, owner, 21, 100 + slot, "C%03d" % slot)
            edits += city_bytes(slot, 0x10, 0x001FFFFF, 4) + city_bytes(slot, 0x0E, shields, 2)
            taken.add((x, y))
            counts[owner] += 1
            slot += 1
    for c in (2, 3, 5, 7):
        edits += [("byte[%d]" % (0x08A2 + 2 * c), counts[c] & 0xFF),      # civCityCount
                  ("byte[%d]" % (0x08A2 + 2 * c + 1), counts[c] >> 8)]
        for a, b in ((1, c), (c, 1)):                                      # diplomacy status
            edits += [("byte[%d]" % (0x0822 + (a * 8 + b) * 2), 0x13),
                      ("byte[%d]" % (0x0822 + (a * 8 + b) * 2 + 1), 0)]
        if treasury is not None:
            edits += [("treasury[%d]" % c, treasury)]
        if know:
            edits += [("civKnownAdvances[%d][%d]" % (c, w), 0xFFFF) for w in range(5)]
    return edits


def fx_mercenary(segs):
    d = va("g_diplomacyStatus")
    st = word(segs, d + (2 * 8 + 3) * 2), word(segs, d + (3 * 8 + 2) * 2)
    paid = word(segs, va("g_treasury") + 2, True), word(segs, va("g_treasury") + 4, True)
    return [(paid == (29900, 100), "G31: the human pays the Zulus' price of 100 (treasuries %d, %d)"
             % paid),
            (st == (0x03, 0x03), "G31: after '... declare war on the French' the Zulu-French "
             "status is unchanged, contact and peace both ways (0x%02X, 0x%02X)" % st)]


def full_barbarians():
    """civ 0's unit table full: 127 Militia (slots 0..126, CreateUnit's range) in one circular
    stack on (24,4), the land square farthest (29) from every city and unit of the save, with the
    square's occupancy byte 8 (units of civ 0; the human's stack at (66,11) has 9)"""
    edits = []
    for k in range(127):
        rec = [0, 24, 4, 1, 3, 0, 0xFF, 0, 0xFF, 0x01, (k + 1) % 127, 0xFF]
        o = saveedit.unit_offset(0, k, 0)
        edits += [("byte[%d]" % (o + j), v) for j, v in enumerate(rec)]
    return edits + [("byte[%d]" % saveedit.page_offset(24 + 160, 4), 8)]


def fx_barbarian(segs):
    seg = segs[va("g_cities") >> 16]
    c = (va("g_cities") & 0xFFFF) + 127 * 28
    return [(seg[c + 6] == 0xFF and seg[c + 0x10] == 0x01,
             "C6: CreateUnit's -1 makes the uprising's status OR write g_cities[127].workedSquares "
             "byte 0 (0x%02X, was 0x00) of the free slot (status 0x%02X)" % (seg[c + 0x10], seg[c + 6]))]


def fx_unrest(segs, out):
    n = mark_hits(out).get("G6-1", 0)
    return [(0 < n < 128, "G6: the defection scan ran %d times, not 128: it stopped at the rioting "
             "city although every city slot is in use" % n)]


def fx_wonder(segs, out):
    a, b = snapshot(out / "g44a.snap"), snapshot(out / "g44b.snap")
    seg = a[va("g_cities") >> 16]
    base = va("g_cities") & 0xFFFF
    found = []
    for w in range(22):
        c = word(a, va("g_wonderCities") + 2 * w, True)
        if c >= 5 and seg[base + c * 28 + 0x0E] | seg[base + c * 28 + 0x0F] << 8 == 0:
            found.append((w, c))
    if len(found) != 1:
        return [(False, "G44: one wonder bought by a crowd city with its stored shields zeroed "
                 "(found %s)" % found)]
    w, c = found[0]
    owner = seg[base + c * 28 + 0x0B]
    cost = word(a, va("g_improvementTypes") + (w + 24) * 6) * 10
    before = word(a, va("g_treasury") + 2 * owner, True)
    paid = before - word(b, va("g_treasury") + 2 * owner, True)
    want = max(0, min(before // 3, cost))
    fixed = max(0, min(before // 3, cost - 100))
    return [(paid == want and want != fixed,
             "G44: civ %d buys wonder %d in city %d (100 shields stored) for %d = min(%d/3, %d), "
             "not the %d that counting the stored shields would charge" %
             (owner, w, c, paid, before, cost, fixed))]


# extra harness arguments of a scenario (a later --datetime replaces run()'s)
FIND_EXTRA = {"p49-find-trireme": ["--datetime", "1992-01-02 12:00:00"],
              "p49-find-unrest": ["--datetime", "1992-05-10 12:00:00"],
              "p49-find-riot": ["--datetime", "1992-05-15 12:00:00"],
              "p49-find-wonder": ["--checkpoint", "g44a=1088:21B9", "--checkpoint", "g44b=1088:220A"]}

FIND_SCENARIOS = [
    ("p49-find-ai", "FINDAI.SAV",
     city_bytes(1, 9, 0x1A) + city_bytes(1, 0x0E, 300, 2) +        # civ 2: a Diplomat, shields full
     city_bytes(2, 9, 0x19) + city_bytes(2, 0x0E, 600, 2) +        # civ 5: a Nuclear
     city_bytes(3, 9, 0x1B) + city_bytes(3, 0x0E, 300, 2) +        # civ 3: a Caravan
     city_bytes(4, 9, 0xFF) + city_bytes(4, 0x0E, 900, 2) + city_bytes(4, 0, 0, 4),  # civ 7: Palace
     sc_find_ai, 60000,
     {"G13": ["G13-1", "G13-2"], "G16": ["G16-1"], "G10": ["G10-1", "G10-2"],
      "G12": ["G12-1", "G12-2"]}, fx_ai,
     "turn 23 ends; the AI cities complete a Diplomat (G13: never created for an AI), a Nuclear\n"
     "(G16: the first-Nuclear marker in the human's slot), a Caravan with no partner city of\n"
     "another AI civ with baseTrade > -1 (G10: EstablishTradeRoute(owner, unit, -1)) and a Palace\n"
     "in a city without one (G12: the Palace bits cleared)"),
    ("p49-find-famine", "FINDFAM.SAV",
     city_bytes(2, 0x0C, -100, 2) +                                # civ 5's only city starves
     unit_byte(4, 0, 3, 1),                                        # civ 4's only unit: Militia
     sc_find_ai, 60000,
     {"G19": ["G19-1", "G19-2", "G19-4", "G19-5"], "G67": ["G67-2"]}, fx_famine,
     "turn 23 ends; civ 5's only city (size 1, foodStored -100) starves to death and\n"
     "CheckCivilizationDestroyed(5, 0) follows (G19); civ 4 has no city and no Settlers\n"
     "(AIAnalyzeCivStrategy passes destroyer 0)"),
    ("p49-find-walls", "FINDWALL.SAV",
     city_bytes(1, 0, 0x81, 4) +                                   # civ 2's city: Palace, City Walls
     unit_byte(1, 2, 1, 61) + unit_byte(1, 2, 2, 12),              # the human's Legion to (61,12)
     sc_find_walls, 56000,
     {"G57": ["G57-1"], "G58": ["G58-1"], "G60": ["G60-1"]}, None,
     "Shaka's audience (contact) is answered; each unit that asks for orders moves west: the Legion\n"
     "east of civ 2's walled city attacks it\n"
     "(ResolveCombat: the City Walls exemption by attack value, G57; the walls value replacing the\n"
     "other defence factors, G58)"),
    ("p49-find-capture", "FINDCAPT.SAV",
     city_bytes(1, 0, 0x001F0081, 4) +                             # Palace, City Walls, 17..21
     unit_byte(2, 0, 3, 0xFF) + unit_byte(2, 0, 1, 0) + unit_byte(2, 0, 2, 0) +   # no defender
     [("byte[%d]" % saveedit.page_offset(160 + 60, 12), 2)] +      # occupancy: civ 2, no units
     unit_byte(1, 2, 1, 61) + unit_byte(1, 2, 2, 12),              # the human's Legion to (61,12)
     sc_find_capture, 56000,
     {"G2": ["G2-1"], "G8": ["G8-1"], "G39": ["G39-3"]}, fx_capture,
     "Shaka's audience is answered; the Legion east of civ 2's undefended city (its Militia\n"
     "removed) enters it: CaptureCity keeps 0xAAAA >> RandomBelow(2), zero-extended, of the\n"
     "buildings (G2)"),
    ("p49-find-civilwar", "FINDCIVW.SAV",
     city_bytes(1, 0, 0x81, 4) +                                   # Palace, City Walls
     unit_byte(2, 0, 3, 0xFF) + unit_byte(2, 0, 1, 0) + unit_byte(2, 0, 2, 0) +   # no defender
     [("byte[%d]" % saveedit.page_offset(160 + 60, 12), 2)] +
     unit_byte(1, 2, 1, 61) + unit_byte(1, 2, 2, 12) +             # the human's Legion to (61,12)
     new_city(5, 59, 10, 2, 2, 200, "Ulundi") + new_city(6, 58, 12, 2, 1, 201, "Bulawayo") +
     new_city(7, 62, 10, 2, 3, 202, "Durban") + new_city(8, 64, 9, 2, 1, 203, "Eshowe") +
     [("byte[%d]" % (0x08A2 + 2 * 2), 5), ("byte[%d]" % (0x08A2 + 2 * 2 + 1), 0)] +  # 5 cities
     [("byte[%d]" % (0x0902 + 2 * 2), 7), ("byte[%d]" % (0x0902 + 2 * 1), 0)],      # civRank
     sc_find_capture, 60000,
     {"G35": ["G35-%d" % k for k in (1, 2, 3, 4, 6, 7, 10, 11, 12)]}, None,
     "as p49-find-capture, and civ 2 has four more cities (slots 5..8, founded by the edit), five\n"
     "in g_civCityCount and a higher g_civRank than the human: the capture of its capital starts\n"
     "a civil war (StartCivilWar 11A0:0000, G35)"),
    ("p49-find-diplomat", "FINDDIPL.SAV",
     unit_byte(1, 2, 1, 61) + unit_byte(1, 2, 2, 12) + unit_byte(1, 2, 3, 0x1A) +  # a Diplomat
     city_bytes(1, 0, 0, 4),                                       # no Palace: not a capital
     sc_find_diplomat, 56000,
     {"G34": ["G34-1"]}, None,
     "Shaka's audience is answered; a Diplomat east of civ 2's city enters it and chooses Incite a\n"
     "revolt: DiplomatEntersCity's 16-bit price (treasury + 1000) / (d + 3) * size (G34)"),
    ("p49-find-sabotage", "FINDSABO.SAV",
     unit_byte(1, 2, 1, 61) + unit_byte(1, 2, 2, 12) + unit_byte(1, 2, 3, 0x1A) +  # a Diplomat
     city_bytes(1, 0, 0x0000FFFE, 4) +                             # buildings 2..16, no Palace
     city_bytes(1, 0x0E, 0, 2),                                    # no shields: a building is hit
     sc_find_sabotage, 56000,
     {"G5": ["G5-5", "G5-6"]}, None,
     "Shaka's audience is answered; a Diplomat east of civ 2's city enters it and chooses\n"
     "Industrial Sabotage: the building-loss mask built in 16 bits and sign-extended (G5)"),
    ("p49-find-bribe", "FINDBRIB.SAV",
     unit_byte(1, 2, 1, 64) + unit_byte(1, 2, 2, 11) + unit_byte(1, 2, 3, 0x1A) +  # a Diplomat
     [("treasury[1]", 5000)],                                      # east of the Militia at (63,11)
     sc_find_bribe, 56000,
     {"G33": ["G33-1", "G33-2", "G33-3"]}, fx_bribe,
     "Shaka's audience is answered; a Diplomat east of the lone Zulu Militia at (63,11) moves onto\n"
     "it and bribes it (treasury 5000; Enter takes the offer): DiplomatBribeUnit adjusts\n"
     "g_activeUnits a second time (G33)"),
    ("p49-find-space", "FINDSPAC.SAV",
     city_bytes(0, 9, 0xEA) + city_bytes(0, 0x0E, 900, 2) +        # the human: an SS Structural
     city_bytes(3, 9, 0xEA) + city_bytes(3, 0x0E, 900, 2) +        # civ 3: an SS Structural
     [("civKnownAdvances[%d][%d]" % (c, w), 0xFFFF) for c in (1, 3) for w in range(5)] +
     [("byte[%d]" % (0x9B4C + 19 * 2), 3), ("byte[%d]" % (0x9B4C + 19 * 2 + 1), 0)],  # Apollo
     sc_find_turn, 70000,
     {"C4": ["C4-1"], "G21": ["G21-1"]}, None,
     "civs 1 and 3 know every advance and the Apollo Program stands in city 3 (g_wonderCities[19]);\n"
     "turn 23 ends: civ 3's city completes an SS Structural (AiPlaceSpaceshipPart) and\n"
     "ChooseCityProduction scores the next one with (1 << civ) + (1 << human) (G21); at the start\n"
     "of turn 24 the human's city completes one (HumanPlaceSpaceshipPart, C4)"),
    ("p49-find-fighter", "FINDFIGH.SAV",
     unit_byte(2, 2, 3, 14) + unit_byte(2, 2, 6, 0xFF),           # civ 2's Militia at (63,11):
     sc_find_ai, 60000,                                            # a Fighter without GoTo
     {"G22": ["G22-1"], "G55": ["G55-1"]}, None,
     "turn 23 ends; civ 2 moves a Fighter without a GoTo: ChooseAiUnitOrder's bomber scan, then\n"
     "the intercept test of the last bomber's distance (G22)"),
    ("p49-find-turn60", "FINDT60.SAV",
     [("gameTurn", 60)],
     sc_find_turn, 70000,
     {"G9": ["G9-1"]}, None,
     "gameTurn 60; turn 60 ends: after turn 50 ProcessGameTurn's random-disaster loop assigns its\n"
     "own counter (G9)"),
    ("p49-find-stack", "FINDSTAK.SAV",
     unit_byte(1, 2, 3, 0) + unit_byte(1, 2, 0, 0x02),             # (65,11): Settlers building a road
     sc_find_stack, 34000,
     {"G56": ["G56-1"]}, None,
     "a click on the square of the human's Settlers (building a road) opens the unit stack list;\n"
     "a row is chosen: DrawUnitStackList wakes the unit and keeps its terrain-work progress (G56)"),
    ("p49-find-fortress", "FINDFORT.SAV",
     [e for k in range(4) for e in unit_byte(1, k, 3, 0)] +        # the human's four units: Settlers
     [("civKnownAdvances[1][%d]" % w, 0xFFFF) for w in range(5)],  # every advance (Construction)
     sc_find_fortress, 32000,
     {"G48": ["G48-1"]}, None,
     "the human knows every advance and its four units are Settlers; each that asks for orders\n"
     "gets 'f': the fortress order's duration threshold reads a stale terrain type (G48)"),
    ("p49-find-trireme", "FINDTRIR.SAV",
     [e for k, y in enumerate((20, 22, 25, 28)) for e in
      unit_byte(1, k, 1, 0) + unit_byte(1, k, 2, y) + unit_byte(1, k, 3, 16) +
      unit_byte(1, k, 4, 3) + unit_byte(1, k, 10, 0xFF)],         # four lone Triremes in column 0
     sc_find_trireme, 32000,
     {"G53": ["G53-1"]}, fx_trireme,
     "the human's four units are lone Triremes on the ocean of map column 0; each that asks for\n"
     "orders moves north and ends its move; RandomBelow(2) at 11F0:4216 (the loss test) is 1 for\n"
     "the virtual date 1992-01-02 (srand(time()) at start-up decides the stream): the coast scan\n"
     "adds g_dirDX without wrapping (G53)"),
    ("p49-find-caravan", "FINDCARV.SAV",
     unit_byte(1, 2, 1, 61) + unit_byte(1, 2, 2, 12) + unit_byte(1, 2, 3, 0x1B),  # a Caravan
     sc_find_caravan, 56000,
     {"G4": ["G4-1"]}, None,
     "Shaka's audience is answered; a Caravan east of civ 2's city enters it and takes the default\n"
     "choice: EstablishTradeRoute's landmass test of (home.x, home.x) (G4)"),
    ("p49-find-mercenary", "FINDMERC.SAV",
     unit_byte(1, 2, 1, 61) + unit_byte(1, 2, 2, 12) + unit_byte(1, 2, 3, 0x1A) +  # a Diplomat
     [("treasury[1]", 30000), ("treasury[2]", 0)] +
     [("byte[%d]" % (0x0822 + (a * 8 + b) * 2 + k), (0x03, 0)[k])  # diplomacy status: the Zulus
      for c in (3, 4, 5, 7) for a, b in ((2, c), (c, 2)) for k in (0, 1)],  # at peace with civs 3..7
     sc_find_mercenary, 70000,
     {"G31": ["G31-1"]}, fx_mercenary,
     "Shaka's audience is answered; a Diplomat east of civ 2's city meets the king, accepts peace\n"
     "and makes a military proposal: the Zulus will attack the French for 100 (their treasury is\n"
     "0), the human pays; the war is announced but no diplomacy flag changes (G31)"),
    ("p49-find-barbarian", "FINDBARB.SAV",
     lambda: [("gameTurn", 31)] + full_barbarians(),
     sc_find_turn, 70000,
     {"C6": ["C6-1"]}, fx_barbarian,
     "gameTurn 31 (difficulty 4: uprisings from turn 30; (31 + 1) & 7 == 0) and civ 0's unit table\n"
     "full; turn 31 ends: the sea uprising's CreateUnit returns -1 and the unchecked status write\n"
     "lands in city slot 127 (C6)"),
    # the crowded world (crowd()): the edits are built when the scenario runs
    ("p49-find-unrest", "FINDUNR.SAV",
     crowd,
     sc_find_turn, 70000,
     {"G6": ["G6-1"]}, fx_unrest,
     "the crowded world; turn 60 ends; on the virtual date 1992-05-10 the random-disaster loop picks\n"
     "a city with more unhappy than happy citizens and ProcessCityDisaster looks for a city to\n"
     "defect to: the scan stops at the rioting city (G6)"),
    ("p49-find-riot", "FINDRIOT.SAV",
     crowd,
     sc_find_turn, 70000,
     {"C7": ["C7-1"]}, None,
     "the crowded world; turn 60 ends; on the virtual date 1992-05-15 a disaster in an AI city that\n"
     "the human sees reaches the common tail's unbounded CR scan of g_messageText (C7)"),
    ("p49-find-wonder", "FINDWOND.SAV",
     lambda: crowd(shields=100, treasury=30000, know=True),
     sc_find_turn, 70000,
     {"G44": ["G44-1", "G44-2"]}, fx_wonder,
     "the crowded world with 100 shields stored in every new city, AI treasuries of 30000 and\n"
     "every advance known to civ 2, 3, 5 and 7; turn 60 ends: an AI civ buys a wonder, its stored\n"
     "shields are zeroed before the charge is computed (G44)"),
]


def t_findings(variant):
    SAVES.mkdir(parents=True, exist_ok=True)
    for rid, name, edits, build, ms, want, fx, text in FIND_SCENARIOS:
        saveedit.edit(SAVE, SAVES / name, edits() if callable(edits) else edits)
        s = Script("%s: %s (P4-9 targeted findings scenario): %s" % (rid, name, text))
        build(s)
        rc, res, out = run(variant, rid, s, ms,
                           ["--seed-file", str(SAVES / name) + "=" + name, "--file-answer", name] +
                           FIND_EXTRA.get(rid, []))
        ends(rid, rc, res, "WATCHDOG")
        hits = mark_hits(out)
        for fid, marks in want.items():
            check(all(hits.get(m, 0) > 0 for m in marks), "%s: findings %s statements executed (%s)"
                  % (rid, fid, ", ".join("%s %d" % (m, hits.get(m, 0)) for m in marks)))
        if fx is not None:
            segs = snapshot(out / "watchdog.snap")
            for ok, what in (fx(segs, out) if fx.__code__.co_argcount == 2 else fx(segs)):
                check(ok, "%s: %s" % (rid, what))


TESTS = [("fonts", t_fonts), ("boot", t_boot), ("wrap", t_wrap), ("findcity", t_findcity),
         ("listbar", t_listbar), ("prf", t_prf), ("c1", t_c1), ("c2", t_c2), ("findings", t_findings)]


def main():
    argv = sys.argv[1:]
    # the variant in any case (test.cmd --section p4tests asan passes it as typed; before, a lowercase one was
    # taken for a test name and nothing ran)
    names = {v.lower(): v for v in ("Checked", "CheckedNoObs", "Release", "Asan")}
    variant = names[argv.pop(0).lower()] if argv and argv[0].lower() in names else "Checked"
    only = set(argv)
    for name, fn in TESTS:
        if not only or name in only:
            fn(variant)
    print("P4_TESTS_OK" if failed == 0 else "P4_TESTS_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
