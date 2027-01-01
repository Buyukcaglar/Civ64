"""uninit.py - rule 6.6 headless tests of the UNINIT sites (prompt 6.6, 9; DESIGN.md 3.4).

    C:/Python314/python -B uninit.py [VARIANT] [--report] [--only=RUNID]...
    (default Checked; after build.cmd checked)

Runs, under fresh run ids uninit-s2..s5, the phase-3b scenarios S2 (load-save.script:
CAE3540B.SAV, turns 23 to 25) and S3 (new-game.script: a new game to turn 5) and two soak
scenarios written by mksoak.py: S4 (soak.script: CAE3540B.SAV, then Space/Enter every 500 ms) and
S5 (soak-new.script: a new game, then the same), each until the human civ is destroyed and the
game exits (or the virtual-time watchdog).  Every run has one harness --probe per UNINIT site
(harness.h HhProbe): at the statement marker that governs the read, run.log records the word at
1420:(BP+DISP) and the last writer of each of its bytes in the checked build's model (vm.h
VmWriteInfo); a further probe counts ProcessGameTurn entries (turns begun).

A hit is `stale` when both bytes were last written before the current frame's fr_enter: then the
read sees a word an earlier frame left.  Class (a) (all writers are ported game code, so the
emulated stack reproduces the original's value) needs, for every stale hit:
  * a ported writer: kind code (a statement) or prolog (fr_enter's frame words), and
  * no API call since that write with its SP above the word (api_after 0): no unmodelled
    USER/GDI/KERNEL frame (5.2 item 7 "Not modelled") can have overwritten it in the original.
These are statements about the port's model (model, self-consistency): they show that the port
reads the word its ported code left; that the original's last writer is the same code rests on
the frame layouts being the original's (5.2 item 7), not on an original-process observation.

Class (a) sites must satisfy this on every stale hit; class (b) sites are only reported, with
their writers, to support the DESIGN.md last-writer traces and FIDELITY entries.  A probe's marker can
precede a read that the statement then skips (a short-circuit condition): such hits are counted
too, so a clean result is conservative.  A site whose stale read no scenario reaches is reported as
not reached; it needs a targeted scenario.  The one class (a) site left after round 7,
TakeAdvanceFromCiv 1038:0B36, is vacuous; a table check over the runs' snapshots tests the
condition it rests on (every GetAIAdvanceWeight >= 0; check_advance_weights).
Prints one line per check and UNINIT_OK or UNINIT_FAILED=n; the writers of each site print with
--report, and for a class (a) site that fails.
Only claude/port/build is written.
"""
import collections
import os
import pathlib
import re
import shutil
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
RUN_SCENARIO = HERE / "run-scenario.cmd"

# name, statement marker, BP displacement, class (DESIGN.md 3.4 after round 7; docs/verify/
# round6-fixes.md, round7-fixes.md: (b) where an API frame can be the last writer or the value is one Windows
# assigns), function and reading site
PROBES = [
    ("pc1495", "1030:1438", -0x8, "b", "ProcessCity bestIndex, read at 1030:1495"),
    ("aw7BB5", "1030:7BB5", -0x8, "b", "AddWorkedSquareYields [bp-8], read at 1030:7BB5"),
    ("ta0B36", "1038:0B0A", -0x8, "a", "TakeAdvanceFromCiv bestAdvance, read at 1038:0B36"),
    ("ca26BE", "1078:26BE", -0x46, "b", "ChooseAiUnitOrder temp, read at 1078:26BE"),
    ("ca443F", "1078:443F", -0x18, "b", "ChooseAiUnitOrder bestIsAttack, read at 1078:443F"),
    ("pb0E14", "1088:0E10", -0x4, "b", "ProcessBarbarianUprisings [bp-4], pushed at 1088:0E14"),
    ("dm1D00", "1088:1D00", -0x12, "b", "DrawMiniPalace pen word, read at 1088:1D00"),
    ("rp088F", "1158:086E", -0x8, "b", "RunPalaceImprovement [bp-8], read at 1158:088F"),
    ("cc187C", "1170:187C", -0xE, "b", "ChooseCityProduction bestIndex, read at 1170:187C"),
    ("sh0F57", "1188:0F10", -0x1C, "b", "ShowHistorianReport values[0], read at 1188:0F57"),
    ("sc066D", "11A0:066D", -0x1A, "b", "StartCivilWar cityIndex, read at 11A0:066D"),
    ("ga3ABB", "11C0:3ABB", -0x14, "b", "GetAirUnitReturnDirection [bp-0x14], read at 11C0:3ABB"),
    ("mc13BF", "11F0:138C", -0x24, "b", "MoveCivUnits terrainType, read at 11F0:13BF"),
]

# ProcessGameTurn entries, counted per scenario (not a UNINIT site)
TURN_PROBE = ("turn", "1088:000F", 0, "count", "ProcessGameTurn entries")

# runid, script, virtual ms, harness options, may end at the game's own exit, frame dump step
SCENARIOS = [
    ("uninit-s2", "load-save.script", 75000,
     ["--file-answer", "CAE3540B.SAV", "--file-answer", "SAVE1.SAV", "--file-answer", "SAVE2.SAV"],
     False, 1),
    ("uninit-s3", "new-game.script", 72000, [], False, 1),
    # S4 soak: Space/Enter from turn 23 on until the human civ is destroyed (RunEndGameSequence)
    # and the game exits; only every 500th present is dumped
    ("uninit-s4", "soak.script", 1500000, ["--file-answer", "CAE3540B.SAV"], True, 500),
    # S5 soak from a new game (4000 BC): new-game.script to Rome's founding, then Space/Enter
    ("uninit-s5", "soak-new.script", 3000000, [], True, 500),
]

failed = 0

# TakeAdvanceFromCiv 1038:0B36 is class (a) only vacuously: `bestAdvance` is written by the first
# candidate as long as no GetAIAdvanceWeight is below bestWeight's start -1 (DESIGN.md 3.4).
# GetAIAdvanceWeight 1170:31EC = traitFactor * civilized + baseWeight (int8 * int16 + int8, 16-bit)
# over g_advanceAIWeights and g_civAttributes[g_playerCivId[taker]].civilized (taker 1..7).  The
# table check reads both tables from every snapshot of the runs (port model) and tests every
# advance against every attribute entry's civilized value and -1..1 (the range the trait's
# run-time writer keeps, verify/seg008_1038.md round 7).
LAYOUT = PORT / "core" / "gen" / "civ_layout.h"


def layout(name):
    m = re.search(r"#define %s (0x[0-9A-Fa-f]+|\d+)u" % re.escape(name),
                  LAYOUT.read_text(encoding="utf-8"))
    return int(m.group(1), 0)


def snapshot_segments(path):
    """{selector: bytes} of the data-segment records of a CIVSNAP1 snapshot (harness.c record)"""
    d = path.read_bytes()
    if d[:8] != b"CIVSNAP1":
        raise ValueError("%s: not a snapshot" % path)
    n = int.from_bytes(d[8:12], "little")
    p, segs = 12, {}
    for _ in range(n):
        kind, sel, _alloc, _tile, size = (int.from_bytes(d[p + 4 * k:p + 4 * k + 4], "little")
                                          for k in range(5))
        p += 20
        if kind == 1:                     # REC_SEGMENT
            segs[sel] = d[p:p + size]
        p += size + ((4 - (size & 3)) & 3)
    return segs


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def check_advance_weights(runids):
    va_adv, n_adv = layout("VA_g_advanceAIWeights"), layout("GN_g_advanceAIWeights")
    s_adv = layout("GS_g_advanceAIWeights")
    o_base, o_trait = layout("OF_AdvanceAIWeight_baseWeight"), layout("OF_AdvanceAIWeight_traitFactor")
    va_civ, n_civ = layout("VA_g_civAttributes"), layout("GN_g_civAttributes")
    s_civ, o_civ = layout("GS_g_civAttributes"), layout("OF_CivAttributes_civilized")
    va_pid, s_pid = layout("VA_g_playerCivId"), layout("GS_g_playerCivId")
    snaps, negative, values = 0, [], set()
    for runid in runids:
        for snap in sorted((BUILD / "harness" / "game" / runid).glob("*.snap")):
            segs = snapshot_segments(snap)
            adv, civ = segs[va_adv >> 16], segs[va_civ >> 16]
            a0, c0 = va_adv & 0xFFFF, va_civ & 0xFFFF
            # the takers 1..7 index g_civAttributes through g_playerCivId (verify/round8-R8E.md N1)
            pid, p0 = segs[va_pid >> 16], va_pid & 0xFFFF
            for t in range(1, 8):
                v = s16(int.from_bytes(pid[p0 + t * s_pid:p0 + t * s_pid + 2], "little"))
                if not 0 <= v < n_civ:
                    negative.append("%s g_playerCivId[%d] = %d outside g_civAttributes" % (snap.name, t, v))
            civilized = {s16(int.from_bytes(civ[c0 + i * s_civ + o_civ:c0 + i * s_civ + o_civ + 2],
                                            "little")) for i in range(n_civ)}
            values |= civilized
            snaps += 1
            for a in range(n_adv):
                base, trait = adv[a0 + a * s_adv + o_base], adv[a0 + a * s_adv + o_trait]
                base = base - 0x100 if base >= 0x80 else base        # int8
                trait = trait - 0x100 if trait >= 0x80 else trait    # int8
                for c in civilized | {-1, 0, 1}:
                    w = s16(s16(trait * c) + base)
                    if w < 0:
                        negative.append("%s advance %d civilized %d weight %d" % (snap.name, a, c, w))
    check(snaps > 0 and not negative,
          "ta0B36 table: g_playerCivId[1..7] in 0..15 and GetAIAdvanceWeight >= 0 for all %d advances and civilized values "
          "%s (the snapshots' values with -1..1) in %d snapshots%s" % (n_adv, sorted(values | {-1, 0, 1}), snaps,
                                                                   "" if not negative else ": " + "; ".join(negative[:5])))


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


def quote(arg):
    return '"%s"' % arg if any(c in arg for c in ' =",;') else arg


def run(variant, runid, script, ms, extra, dump_step):
    for d in (BUILD / "run" / runid, BUILD / "harness" / "game" / runid, BUILD / "frames" / runid):
        if d.exists():
            shutil.rmtree(d)
    console = BUILD / "harness" / "game" / (runid + ".console.txt")
    console.parent.mkdir(parents=True, exist_ok=True)
    if console.exists():
        console.unlink()
    for name, site, disp, _cls, _what in PROBES + [TURN_PROBE]:
        extra = extra + ["--probe", "%s=%s,%d" % (name, site, disp)]
    env = dict(os.environ, CIV_DUMP_STEP=str(dump_step))
    if sys.platform == "darwin":   # unit MAC0: run-scenario.sh, the macOS twin, with an argument list
        r = subprocess.run([str(HERE / "run-scenario.sh"), variant, runid, script, str(ms)] + list(extra),
                           capture_output=True, text=True, env=env)
        return r.returncode
    line = " ".join([quote(str(RUN_SCENARIO)), variant, runid, script, str(ms)] +
                    [quote(a) for a in extra])
    r = subprocess.run('cmd /d /c "call %s"' % line, shell=False, capture_output=True, text=True,
                       env=env)
    return r.returncode


FRAMES = PORT / "core" / "gen" / "civ_frames.c"
_FUNCS = None


def fname(site):
    """SSSS:OOOO -> 'SSSS:OOOO Name' (the frame descriptor with the nearest entry at or below)"""
    global _FUNCS
    if _FUNCS is None:
        _FUNCS = sorted((int(a, 16), n) for a, n in re.findall(
            r'FrameDesc FR_\w+ = \{0x([0-9A-Fa-f]{8})u, "(\w+)"', FRAMES.read_text(encoding="utf-8")))
    try:
        v = int(site.replace(":", ""), 16)
    except ValueError:
        return site
    best = None
    for a, n in _FUNCS:
        if a <= v and a >> 16 == v >> 16:
            best = n
    return "%s %s" % (site, best) if best else site


def parse(runid):
    """probe lines of run.log -> {name: [hit dicts]}"""
    log = BUILD / "harness" / "game" / runid / "run.log"
    hits = collections.defaultdict(list)
    result = ""
    for line in log.read_text(encoding="utf-8").splitlines():
        if line.startswith("result "):
            result = line
        if not line.startswith("probe "):
            continue
        f = line.split()
        # probe NAME SITE hit N bp B addr A word W stale S
        #       lo K SITE AGE API DIST APISITE CALLS EXACT  hi K SITE AGE API DIST APISITE CALLS EXACT
        if len(f) < 31 or f[3] != "hit":
            continue

        def part(i):
            return (f[i], f[i + 1], int(f[i + 2]), f[i + 3] == "1", int(f[i + 4]), f[i + 5],
                    int(f[i + 6]), f[i + 7] == "1")
        hits[f[1]].append({"word": f[10], "stale": f[12] == "1", "addr": f[8],
                           "lo": part(14), "hi": part(23)})
    return hits, result


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    report = "--report" in sys.argv[1:]
    only = [a[len("--only="):] for a in sys.argv[1:] if a.startswith("--only=")]
    variant = args[0] if args else "Checked"
    total = collections.defaultdict(list)
    for runid, script, ms, extra, may_exit, dump_step in SCENARIOS:
        if only and runid not in only:
            continue
        rc = run(variant, runid, script, ms, extra, dump_step)
        hits, res = parse(runid)
        ends = ("result WATCHDOG", "result EXIT") if may_exit else ("result WATCHDOG",)
        check(rc == 0 and res.startswith(ends) and " fault_kind 0 " in res,
              "%s: %s ends at the %s, no fault, no unlisted out-of-range record (exit %d); "
              "%d turns begin" % (runid, script, "watchdog or the game's exit" if may_exit else
                                  "watchdog", rc, len(hits.get("turn", []))))
        for name, h in hits.items():
            total[name].extend(h)
    for name, site, disp, cls, what in PROBES:
        h = total.get(name, [])
        stale = [x for x in h if x["stale"]]
        bad = [x for x in stale if not (x["lo"][0] in ("code", "prolog") and
                                        x["hi"][0] in ("code", "prolog") and
                                        not x["lo"][3] and not x["hi"][3])]
        def api_text(x):
            parts = [p for p in (x["lo"], x["hi"]) if p[3]]
            if not parts:
                return ""
            p = min(parts, key=lambda q: q[4])
            return "; later API call %d bytes above, at %s (%d such calls%s)" % (
                p[4], fname(p[5]), p[6], "" if p[7] else ", log truncated")
        writers = collections.Counter("%s %s%s" % (x["lo"][0], fname(x["lo"][1]),
                                                    "" if x["hi"][:2] == x["lo"][:2] else
                                                    " / hi %s %s" % (x["hi"][0], fname(x["hi"][1])))
                                      + api_text(x) for x in stale)
        summary = "%s (%s, class %s): %d hits, %d stale" % (name, what, cls, len(h), len(stale))
        if cls == "a":
            if not stale:
                print("NOTE " + summary + ": no stale read reached by the scenarios "
                      "(needs a targeted scenario)")
            else:
                check(not bad, summary + ("" if not bad else ", %d with an unported or "
                                          "overwritable last writer" % len(bad)))
        else:
            print("INFO " + summary + ("" if h else ": not reached"))
        if report or (cls == "a" and bad):
            for w, n in writers.most_common():
                print("     %5d x last writer %s" % (n, w))
    check_advance_weights([s[0] for s in SCENARIOS if not only or s[0] in only])
    print("UNINIT_OK" if failed == 0 else "UNINIT_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
