"""ext_replay.py - the logical replay's target-kind check of extension D6b (claude/port/docs/verify/BRIEF-d6.md
"Units" D6b; ext-d1-draft-B.md 8.1, Choice B8): the kind pdos_replay computes at a primitive's entry from the
globals MapLogicalPointToPort 1220:0F2F reads equals that function's own result at its exit, and the point it
computes equals the one the function wrote, in one scenario per screen family at least.

    C:/Python314/python -B ext_replay.py [Checked] [--only NAME,...] [--root DIR]

Reads only, after ext_p0.py Checked (test.cmd's ext_p0 section): every V1 output directory (--dos-data
build\\dosdata --graphics dos; <root>/harness/Checked/p0/V1/<name>, root default build) with its
presentation-diag.log `replay ...` line (pdos_replay_diag_line; the Checked harness under the observer).
Pass: in every V1 run kind_mismatch 0 and point_mismatch 0, and its profiles.log's end line with refused 0
(ext_p0.py's V1 switch assertions: the DOS profile registered and started, no switch refused); over all
runs at least one checked MapLogicalPointToPort exit of kind 1 (the status panel), of kind 2 (the map) and
of kind 3 (a dialog), each with the first run that has one.  Prints one line per run with its counts, then
REPLAY_OK checks n or REPLAY_FAILED=n.  Writes nothing.
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import ext_p0  # noqa: E402

FAMILIES = ((1, "the status panel"), (2, "the map"), (3, "a dialog"))


def replay_line(out):
    """presentation-diag.log's `replay ...` line as {name: int}, or None"""
    path = out / "presentation-diag.log"
    if not path.is_file():
        return None
    line = next((l for l in path.read_text(encoding="utf-8", errors="replace").splitlines()
                 if l.startswith("replay frames ")), None)
    if line is None:
        return None
    w = line.split()[1:]
    d = {}
    for k in range(0, len(w) - 1, 2):
        try:
            d[w[k]] = int(w[k + 1])
        except ValueError:
            return None
    return d


def main(argv):
    root = PORT / "build"
    only = set()
    k = 0
    if argv and argv[0] in ("Checked", "CheckedNoObs", "Release", "Asan"):
        if argv[0] != "Checked":
            print("ext_replay.py: the kind check reads the Checked V1 outputs only")
            return 2
        k = 1
    while k < len(argv):
        if argv[k] == "--only" and k + 1 < len(argv):
            only = set(argv[k + 1].split(","))
            k += 2
        elif argv[k] == "--root" and k + 1 < len(argv):
            root = pathlib.Path(argv[k + 1]).resolve()
            k += 2
        else:
            print(__doc__)
            return 2
    base = root / "harness" / "Checked" / "p0" / "V1"
    runs = sorted(p for p in base.iterdir() if p.is_dir() and (not only or p.name in only)) if base.is_dir() else []
    failed = 0
    n = 0
    first = {}

    def report(ok, text):
        nonlocal failed, n
        n += 1
        print(("PASS " if ok else "FAIL ") + text)
        if not ok:
            failed += 1

    report(len(runs) > 0, "V1 outputs under %s: %d runs" % (base, len(runs)))
    for out in runs:
        d = replay_line(out)
        if d is None:
            report(False, "V1 %s: no `replay` line in presentation-diag.log" % out.name)
            continue
        checks = [d.get("kind_checks%d" % i, -1) for i in range(4)]
        ok = d.get("kind_mismatch", -1) == 0 and d.get("point_mismatch", -1) == 0 and min(checks) >= 0
        report(ok, "V1 %s: kind_checks %s, kind_mismatch %s, point_mismatch %s; brackets %s/%s/%s scaled %s "
               "device %s, draws %s, nothing %s, muted %s, scripted %s, no_shadow %s, no_scene %s, city %s, lost %s, "
               "s3_deferred %s" % (
                   out.name, "/".join(str(c) for c in checks), d.get("kind_mismatch"), d.get("point_mismatch"),
                   d.get("brackets1"), d.get("brackets2"), d.get("brackets3"), d.get("brackets_scaled"),
                   d.get("brackets_device"), d.get("draws"), d.get("nothing"), d.get("muted"), d.get("scripted"),
                   d.get("no_shadow"), d.get("no_scene"), d.get("city"), d.get("lost"), d.get("s3_deferred")))
        why = ext_p0.switch_assertions("V1", out)
        report(why is None, "V1 %s: profiles.log, no refused switch%s" % (out.name, "" if why is None else
                                                                          ": " + why))
        for kind, _name in FAMILIES:
            if kind not in first and checks[kind] > 0:
                first[kind] = (out.name, checks[kind])
    for kind, name in FAMILIES:
        got = first.get(kind)
        report(got is not None, "kind %d (%s) checked against MapLogicalPointToPort: %s" % (
            kind, name, "first in %s (%d exits)" % got if got is not None else "in no run"))
    print("REPLAY_OK checks %d" % n if failed == 0 else "REPLAY_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
