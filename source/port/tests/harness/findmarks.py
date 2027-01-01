"""findmarks.py - the statement markers of the G, C and R findings cited in the translated game (P4-9).

    C:/Python314/python -B tests/harness/findmarks.py [--list]

Each `findings Gn` / `Cn` / `Rn` comment in core/*.c belongs to the statement whose marker
(`VM_SITE(0xSSSSOOOOu)`) comes before it; a comment marked "function cited" belongs to the
function whose definition follows it (its first marker).  The marks are named FINDING-N (one per
distinct marker, N counted per finding) and are appended to features.marks by mkmarks.py, so every
harness run of the scenarios and tests records whether the finding's code ran (events.log "mark"
lines).  findcov.py reports them.  A mark that is hit means that the finding's statement ran, not
that the finding's effect occurred.
"""
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
CORE = HERE.parents[1] / "core"
SITE = re.compile(r"VM_SITE\(0x([0-9A-Fa-f]{8})u\)")
FIND = re.compile(r"findings ([GCR]\d+)\b")


def finding_marks():
    out = {}
    for path in sorted(CORE.glob("seg*.c")):
        text = path.read_text(encoding="utf-8", errors="replace")
        for m in FIND.finditer(text):
            line_end = text.find("\n", m.end())
            line = text[text.rfind("\n", 0, m.start()) + 1:line_end]
            if "function cited" in line:
                s = SITE.search(text, line_end)
            else:
                s = None
                for s in SITE.finditer(text, 0, m.start()):
                    pass
            if s is None:
                continue
            v = s.group(1).upper()
            out.setdefault(m.group(1), set()).add("%s:%s" % (v[:4], v[4:]))
    marks = []
    for f in sorted(out, key=lambda k: (k[0], int(k[1:]))):
        for k, site in enumerate(sorted(out[f]), 1):
            marks.append(("%s-%d" % (f, k), site))
    return marks


if __name__ == "__main__":
    ms = finding_marks()
    if "--list" in sys.argv:
        for name, site in ms:
            print(name, site)
    print("%d marks for %d findings" % (len(ms), len(set(n.split("-")[0] for n, _ in ms))))
