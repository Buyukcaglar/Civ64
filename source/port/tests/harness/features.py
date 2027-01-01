"""features.py - which FEATURES.md rows the headless scenarios reach, and their first stable frames.

    C:/Python314/python -B tests/harness/features.py MAP OUTDIR [OUTDIR...] [--out FILE]

MAP (tests/harness/features.map) has one match per line, `ROW KIND ARG...` ('#' comments); the
lines of one ROW are alternatives:
    dialog N      a dialog window created from DIALOG template N (decimal)
    command N     menu command N chosen through the menu bar ("menu" event) or an accelerator
    menu N        menu command N chosen through the menu bar only
    accel N       menu command N sent by an accelerator only
    sound NAME    sndPlaySound of NAME (case-insensitive)
    window TEXT   a visible top-level window whose text contains TEXT (case-sensitive)
    mark NAME     the first hit of the statement marker named NAME (harness --mark / --marks)
OUTDIR: a harness output folder (build/harness/game/RUNID) with events.log (harness.c "the event
trace").  For every row the first matching event of the first OUTDIR that has one is reported
with its first stable frame (a present held the stable time, harness --stable-ms), or, when no
present was held that long before the run ended, as animated with the first present that could
show it.  Rows without a match are "not reached".  Port output only: frame hashes are not
original-game fixtures, and a reached row says nothing about its appearance.

Extension D7o (BRIEF-d7.md decision 16, 7.10 reach):
    --scenes       each reached row also gets the scene state of its run's scenes.log (harness.c, written with
                   --presented while the DOS profile is registered) while its frame was shown: the stable present's
                   hold (from its time to its time plus held_us), or for an animated row from the event to the end
                   of the run.  The first state in that interval that is `W` (the innermost scene row is class W)
                   or `dos` (the DOS form: an innermost R row ready or re-skinned, and the innermost row of a class
                   other than R none, A, a ready N row or an N row of its function only, with no window of its
                   own: its screen is not open) gives the verdict; when there is none, the interval's first state
                   does: `R-windows` (an innermost R row neither ready nor re-skinned) or `A-fallback` (an innermost
                   non-R N window row not ready, while no scene owner draws the DOS form on the A canvas: scenes.log's
                   `aown` 0; D7i's newspaper over the play screen, `aown` 1, is `dos`).  Only the states while the
                   interval's first innermost rows stay innermost count.  A run without scenes.log gives `no-scenes`.
                   The line ends with ` scene top ROW CLS READY rs E topn ROW CLS READY win W aown O: VERDICT`.
    --require-all  every row reached, and with --scenes every verdict `dos` or `W`; the last line is then
                   FEATURES_REACH_OK rows N dos D w W, or FEATURES_REACH_FAILED=n (exit 1).
"""
import bisect
import os
import sys


def load_map(path):
    rows = []
    order = {}
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            parts = line.split(None, 2)
            if len(parts) < 3 or parts[1] not in ("dialog", "command", "menu", "accel", "sound",
                                                   "window", "mark"):
                raise SystemExit("%s:%d: bad line" % (path, n))
            row, kind, arg = parts
            if row not in order:
                order[row] = len(rows)
                rows.append((row, []))
            rows[order[row]][1].append((kind, arg))
    return rows


def load_events(outdir):
    events = []
    stable = {}
    unresolved = set()
    path = os.path.join(outdir, "events.log")
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            w = line.rstrip("\n").split(" ", 9)
            if w[0] == "event" and len(w) >= 9:
                events.append({"id": int(w[1]), "us": int(w[3]), "first": int(w[5]),
                               "kind": w[6], "a": int(w[7], 16), "b": int(w[8], 16),
                               "text": w[9] if len(w) > 9 else "-"})
            elif w[0] == "stable":
                stable[int(w[1])] = {"frame": int(w[3]), "us": int(w[5]), "held": int(w[7]),
                                     "sha": w[9]}
            elif w[0] == "unresolved":
                unresolved.add(int(w[1]))
    return events, stable, unresolved


def matches(ev, kind, arg):
    k = ev["kind"]
    if kind == "dialog":
        return k == "dialog" and ev["a"] == int(arg)
    if kind == "command":
        return k in ("menu", "accel") and ev["a"] == int(arg)
    if kind in ("menu", "accel"):
        return k == kind and ev["a"] == int(arg)
    if kind == "sound":
        return k == "sound" and ev["text"].upper() == arg.upper()
    if kind == "window":
        return k == "windows" and ('"' in ev["text"]) and arg in ev["text"]
    if kind == "mark":
        return k == "mark" and ev["text"] == arg
    return False


def load_scenes(outdir):
    """extension D7o: scenes.log -> ([virtual_us], [state dict]) in file order, or None"""
    path = os.path.join(outdir, "scenes.log")
    if not os.path.isfile(path):
        return None
    us = []
    states = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            w = line.split()
            if len(w) >= 20 and w[0] == "show":
                us.append(int(w[3]))
                states.append({"profile": w[5], "top": (int(w[9]), w[10], int(w[11])), "rs": int(w[13]),
                               "topn": (int(w[15]), w[16], int(w[17])), "win": int(w[19]),
                               "aown": int(w[21]) if len(w) >= 22 and w[20] == "aown" else 0})
    return us, states


def verdict(state):
    """extension D7o: W, dos, R-windows or A-fallback for one scene state"""
    t = state["top"]
    if t[1] == "W":
        return "W"
    if t[1] == "R" and t[2] == 0 and state["rs"] == 0:
        return "R-windows"
    n = state["topn"]
    return "A-fallback" if n[1] == "N" and n[2] == 0 and state["win"] and not state["aown"] else "dos"


def scene_check(scenes, start, end):
    """extension D7o: (verdict, state) for the interval [start, end] (end None: to the end of the run)"""
    if scenes is None:
        return "no-scenes", None
    us, states = scenes
    k = bisect.bisect_right(us, start) - 1
    if k < 0:
        k = 0
    if not states or (end is not None and us[k] > end):
        return "no-scenes", None
    first = states[k]
    # the scene shown at the interval's start; its later states in the interval only while the same rows are
    # innermost (a renderer that registers itself after the first show of its scene)
    cand = [first] + [states[i] for i in range(k + 1, len(us)) if (end is None or us[i] <= end) and
                      states[i]["top"][0] == first["top"][0] and states[i]["topn"][0] == first["topn"][0]]
    for s in cand:
        if verdict(s) in ("dos", "W"):
            return verdict(s), s
    return (verdict(cand[0]), cand[0]) if cand else ("no-scenes", None)


def main(argv):
    out = None
    args = []
    with_scenes = False                    # extension D7o
    require = False
    i = 0
    while i < len(argv):
        if argv[i] == "--out" and i + 1 < len(argv):
            out = argv[i + 1]
            i += 2
        elif argv[i] in ("--scenes", "--require-all"):
            with_scenes |= argv[i] == "--scenes"
            require |= argv[i] == "--require-all"
            i += 1
        else:
            args.append(argv[i])
            i += 1
    if len(args) < 2:
        raise SystemExit(__doc__)
    rows = load_map(args[0])
    runs = [(os.path.basename(os.path.normpath(d)), load_events(d), load_scenes(d) if with_scenes else None)
            for d in args[1:]]
    lines = []
    reached = 0
    tally = {}
    for row, alts in rows:
        found = None
        for name, (events, stable, unresolved), scenes in runs:
            for ev in events:
                if any(matches(ev, k, a) for k, a in alts):
                    found = (name, ev, stable.get(ev["id"]), scenes)
                    break
            if found:
                break
        if found is None:
            lines.append("%s not reached" % row)
            tally["not reached"] = tally.get("not reached", 0) + 1
            continue
        reached += 1
        name, ev, st, scenes = found
        what = "%s %X" % (ev["kind"], ev["a"]) if ev["kind"] != "mark" else "mark %s" % ev["text"]
        if st is not None:
            line = ("%s run %s event %d (%s) at %d us: frame %d at %d us held %d us sha256 %s"
                    % (row, name, ev["id"], what, ev["us"], st["frame"], st["us"], st["held"], st["sha"]))
        else:
            line = ("%s run %s event %d (%s) at %d us: animated, first present %d (no present "
                    "held the stable time before the run ended)"
                    % (row, name, ev["id"], what, ev["us"], ev["first"]))
        if with_scenes:                    # extension D7o
            v, s = (scene_check(scenes, st["us"], st["us"] + st["held"]) if st is not None
                    else scene_check(scenes, ev["us"], None))
            tally[v] = tally.get(v, 0) + 1
            if s is not None:
                line += " scene top %d %s %d rs %d topn %d %s %d win %d aown %d: %s" % (
                    s["top"] + (s["rs"],) + s["topn"] + (s["win"], s["aown"], v))
            else:
                line += " scene -: %s" % v
        lines.append(line)
    lines.append("reached %d of %d rows" % (reached, len(rows)))
    if with_scenes:
        lines.append("scene verdicts " + " ".join("%s %d" % kv for kv in sorted(tally.items())))
    bad = 0
    if require:
        bad = len(rows) - reached
        if with_scenes:
            bad += sum(n for v, n in tally.items() if v not in ("dos", "W", "not reached"))
        lines.append(("FEATURES_REACH_OK rows %d dos %d w %d" % (len(rows), tally.get("dos", 0), tally.get("W", 0)))
                     if bad == 0 else "FEATURES_REACH_FAILED=%d" % bad)
    text = "\n".join(lines) + "\n"
    if out:
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    sys.stdout.write(text)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
