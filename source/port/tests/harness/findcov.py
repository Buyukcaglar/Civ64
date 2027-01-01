"""findcov.py - which G, C and R findings' statements the phase-4 runs executed (P4-9).

    C:/Python314/python -B tests/harness/findcov.py [--out FILE]

Reads the end lines `mark NAME SSSS:OOOO hits N` of every events.log under build/harness/game/p4-*
and p49-* (scenarios.py and p4tests.py, with features.marks: findmarks.py's finding marks) and
writes, for each finding cited in core/*.c, the runs in which one of its statements ran
(default build/harness/findings-coverage.txt).  A finding whose statement ran was exercised by a
scenario; whether its effect occurred depends on the data (the statement can be a test that
fails).  Prints the summary line.  Port runs only.
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
BUILD = HERE.parents[1] / "build"
sys.path.insert(0, str(HERE))
from findmarks import finding_marks    # noqa: E402


def main():
    out = BUILD / "harness" / "findings-coverage.txt"
    if "--out" in sys.argv:
        out = pathlib.Path(sys.argv[sys.argv.index("--out") + 1])
    marks = finding_marks()
    findings = {}
    for name, site in marks:
        findings.setdefault(name.split("-")[0], []).append(name)
    runs = {}
    for d in sorted((BUILD / "harness" / "game").glob("p4*")):
        ev = d / "events.log"
        if not d.is_dir() or not ev.exists():
            continue
        for line in ev.read_text(encoding="utf-8", errors="replace").splitlines():
            w = line.split()
            if len(w) == 5 and w[0] == "mark" and w[3] == "hits" and int(w[4]) > 0:
                runs.setdefault(w[1], set()).add(d.name)
    lines = []
    reached = 0
    for f in sorted(findings, key=lambda k: (k[0], int(k[1:]))):
        hit = sorted(set().union(*[runs.get(m, set()) for m in findings[f]]))
        reached += bool(hit)
        lines.append("%s %s %s" % (f, "reached" if hit else "not-reached", " ".join(hit[:6]) +
                                   (" ..." if len(hit) > 6 else "")))
    summary = "findings with a statement executed: %d of %d (G, C, R cited in core/*.c)" % (
        reached, len(findings))
    out.write_text("\n".join(lines + [summary]) + "\n", encoding="utf-8")
    print(summary)
    return 0


if __name__ == "__main__":
    sys.exit(main())
