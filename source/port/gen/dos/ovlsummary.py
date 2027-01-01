"""ovlsummary.py - a per-image summary of build/dos/disasm/db.json for extension phase D0: for the
root's code segments and each overlay, its size, functions, entry points called from elsewhere,
driver functions it calls, the files it names and the DGROUP strings its code references.
Read-only; writes summary.txt next to the db.json it reads.

  python -B gen/dos/ovlsummary.py [--dir build/dos/disasm]

The file names and strings come from db.json's string candidates, which disasm.py records only for
`mov`/`push` of a 16-bit immediate, `lea` of a plain displacement and direct memory operands (see
its docstring); each file name is listed with the instructions that name it and the nearest
function entry at or below each, so that an attribution can be checked against the listing.  A candidate is a value match, so a number
equal to a file name's DGROUP offset still appears here.
"""
import argparse
import bisect
import collections
import json
import os
import re
import sys


def image_of(addr):
    if addr.startswith("O"):
        return addr.split(":")[0]
    if addr.startswith("R:"):
        return "R:" + addr.split(":")[1]
    return addr.split(":")[0]


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dir", default=os.path.join(os.path.dirname(os.path.dirname(here)), "build", "dos",
                                                  "disasm"))
    out = ap.parse_args(argv).dir
    db = json.load(open(os.path.join(out, "db.json"), encoding="utf-8"))
    funcs = db["functions"]
    by_img = collections.defaultdict(list)
    for a, f in funcs.items():
        by_img[image_of(a)].append((a, f))
    entries_of = {img: sorted(int(a.split(":")[-1], 16) for a, _ in fs) for img, fs in by_img.items()}

    def function_of(site):
        """The nearest function entry at or below a site of the same image (its likely function)."""
        img = image_of(site)
        offs = entries_of.get(img, [])
        k = bisect.bisect_right(offs, int(site.split(":")[-1], 16)) - 1
        if k < 0:
            return "?"
        prefix = site.rsplit(":", 1)[0]
        return "%s:%04X" % (prefix, offs[k])

    strings = db["strings"]
    refs_by_img = collections.defaultdict(lambda: collections.defaultdict(list))
    for off, s in strings.items():
        for r in s["refs"]:
            refs_by_img[image_of(r)][(off, s["text"])].append(r)
    drv = collections.defaultdict(collections.Counter)
    for slot, v in db["driver_slots"].items():
        for c in v["callers"]:
            drv[image_of(c)][v["function"]] += 1
    lines = []

    def key(k):
        m = re.match(r"O(\d+)", k)
        return (1, int(m.group(1)), "") if m else (0, 0, k)

    for img in sorted(by_img, key=key):
        fs = sorted(by_img[img])
        total = sum(f["bytes"] for _, f in fs)
        lines.append("== %s: %d functions, %d code bytes" % (img, len(fs), total))
        entries = []
        for a, f in fs:
            ext = [c for c in f["callers"] if image_of(c) != img]
            if ext:
                entries.append("%s <- %s" % (a, " ".join(ext[:6]) + (" ..." if len(ext) > 6 else "")))
        if entries:
            lines.append("  entries called from elsewhere:")
            lines.extend("    " + e for e in entries[:40])
        if drv.get(img):
            lines.append("  driver calls: " + " ".join("%s x%d" % kv for kv in sorted(drv[img].items())))
        named = sorted(refs_by_img.get(img, {}).items())
        files = [(off, t, sites) for (off, t), sites in named
                 if re.search(r"\.(pic|pal|txt|cv|exe|cvl|map|sve|dta)$", t, re.I)]
        if files:
            lines.append("  file names (DGROUP offset, name: referencing instructions, each with the nearest"
                         " function entry at or below it):")
            for off, t, sites in files:
                lines.append("    %s %r: %s" % (off, t, " ".join(
                    "%s (%s)" % (s, function_of(s)) for s in sorted(sites))))
        if named:
            lines.append("  strings referenced (%d, first 25): " % len(named))
            lines.extend("    %s %r" % (off, t[:48]) for (off, t), _ in named[:25])
    path = os.path.join(out, "summary.txt")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote", path, len(lines), "lines")


if __name__ == "__main__":
    sys.exit(main())
