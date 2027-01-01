"""disasm_driver.py - one DOS graphics driver disassembled on its own by disasm.py's rules, seeded with the
functions of its 52 slots (task OPT-GFX-EGA-01; docs/dos/DRIVER.md 2): EGRAPHIC.EXE (EGA), TGRAPHIC.EXE
(Tandy) or, for comparison, MGRAPHIC.EXE (VGA and MCGA).  Read-only; writes under build/dos only.

  python -B gen/dos/disasm_driver.py [--dosdata build/dosdata] [--out build/dos/disasm] [--driver EGRAPHIC.EXE]

Addresses are E:ssss:oooo (EGRAPHIC), T:ssss:oooo (TGRAPHIC) or G:ssss:oooo (MGRAPHIC), relative to the
driver's own load module.  A function's callers include its slots, written "slot n" (G#n in DRIVER.md's
notation for MGRAPHIC; E#n and T#n here).  The output is <driver>-alone.lst (MGRAPHIC: mgraphic-alone.lst, so
disasm.py's mgraphic.lst, decoded with the root, stays as it is).
"""
import argparse
import collections
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import disasm  # noqa: E402
import dosexe  # noqa: E402

KINDS = {"EGRAPHIC.EXE": "E", "TGRAPHIC.EXE": "T", "MGRAPHIC.EXE": "G"}
SLOTS = 52


def label(a):
    if a[0] == "S":
        return "slot %d" % a[2]
    return disasm.fmt(a)


def one_pass(img, kind, known):
    d = disasm.Disassembler({(kind, 0): img}, known)
    d.work = []
    for i in range(SLOTS):
        e = (kind, 0, struct.unpack_from("<H", img.data, 0x32 + 2 * i)[0])
        d.add_func(e)
        d.callers[e].add(("S", 0, i))
    done = 0
    while True:
        while d.work:
            d.walk(d.work.pop())
        if done >= len(d.far_consts):
            break
        site, t = d.far_consts[done]
        done += 1
        if t[0] == kind and t[1] * 16 + t[2] < len(img.data):
            d.add_func(t, site)
    return d


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    port = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    ap.add_argument("--out", default=os.path.join(port, "build", "dos", "disasm"))
    ap.add_argument("--driver", default="EGRAPHIC.EXE")
    args = ap.parse_args(argv)
    name = args.driver.upper()
    if name not in KINDS:
        raise SystemExit("--driver: one of " + ", ".join(sorted(KINDS)))
    kind = KINDS[name]
    raw = open(os.path.join(args.dosdata, name), "rb").read()
    h = dosexe.parse_mz(raw)
    img = disasm.Image(kind, 0, dosexe.load_module(raw, h), {s * 16 + o for s, o in h["relocations"]})
    base, count = struct.unpack_from("<HH", img.data, 0x2E)
    if (base, count) != (0, SLOTS):
        raise SystemExit("%s: base %d count %d, not 0 and %d" % (name, base, count, SLOTS))
    known = set()
    for npass in range(1, 6):
        d = one_pass(img, kind, known)
        late = {e for e in d.funcs if d.insns.get(e, {}).get("func") != e} - known
        if not late:
            break
        known |= late
    os.makedirs(args.out, exist_ok=True)
    out = os.path.join(args.out, name.split(".")[0].lower() + "-alone.lst")
    covered = set()
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("; %s alone: load module %d bytes, data segment %04Xh (word 002Ah), slots 0..%d at 0032h "
                "(unreviewed navigation, gen/dos/disasm_driver.py)\n" % (
                    name, len(img.data), struct.unpack_from("<H", img.data, 0x2A)[0], SLOTS - 1))
        for a in sorted(d.insns):
            if a in d.funcs:
                fn = d.funcs[a]
                f.write("\n; ---- function %s  (%d insns, %d bytes; callers: %s)\n" % (
                    disasm.fmt(a), fn["insns"], fn["size"],
                    " ".join(sorted(label(c) for c in d.callers[a])) or "-"))
            rec = d.insns[a]
            f.write("%-14s %-24s %-40s %s\n" % (disasm.fmt(a), rec["bytes"], rec["text"], rec["xref"]))
            lin = img.linear(a)
            covered.update(range(lin, lin + rec["size"]))
    kinds = collections.Counter(u["kind"] for u in d.unresolved)
    print("%s: passes %d, functions %d, instructions %d, code bytes %d of %d" % (
        name, npass, len(d.funcs), len(d.insns), len(covered), len(img.data)))
    print("unresolved:", dict(kinds), "; jump tables", len(d.tables))
    print("ports:", " ".join(sorted(d.ports)), "; interrupts:", " ".join("%02Xh" % n for n in sorted(d.ints)))
    print("written", out)
    print("DISASM_OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
