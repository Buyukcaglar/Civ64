"""snapmod.py - alter chosen bytes of a harness snapshot (the comparison-mask test of test.cmd).

    snapmod.py IN.snap OUT.snap SPEC...

SPEC is GLOBAL+OFF (a byte of a DGROUP global; the address comes from core/gen/civ_layout.h)
or @heap+OFF (a byte of the far heap's first segment, the block that g_subHeap points to).
Each byte is XORed with 0x5A.  The snapshot format is described in tests/headless/harness.c.
"""
import pathlib
import re
import struct
import sys

PORT = pathlib.Path(__file__).resolve().parents[2]
LAYOUT = PORT / "core" / "gen" / "civ_layout.h"
REC_SEGMENT = 1
REC_BLOCK = 2
DGROUP = 0x1420


def layout_va(name):
    m = re.search(r"#define VA_%s 0x([0-9A-Fa-f]+)u" % re.escape(name),
                  LAYOUT.read_text(encoding="utf-8"))
    if m is None:
        sys.exit("snapmod: unknown global %s" % name)
    return int(m.group(1), 16)


def records(buf):
    if buf[:8] != b"CIVSNAP1":
        sys.exit("snapmod: not a snapshot")
    (count,) = struct.unpack_from("<I", buf, 8)
    pos = 12
    out = []
    for _ in range(count):
        kind, sel, alloc, tile, n = struct.unpack_from("<5I", buf, pos)
        pos += 20
        out.append((kind, sel, alloc, tile, pos, n))
        pos += (n + 3) & ~3
    return out


def find(recs, kind, sel, tile=0):
    for r in recs:
        if r[0] == kind and r[1] == sel and (kind != REC_BLOCK or r[3] == tile):
            return r
    sys.exit("snapmod: no record kind %d sel %04X" % (kind, sel))


def main(argv):
    if len(argv) < 4:
        sys.exit(__doc__)
    buf = bytearray(pathlib.Path(argv[1]).read_bytes())
    recs = records(buf)
    dg = find(recs, REC_SEGMENT, DGROUP)
    targets = []                               # resolved on the unaltered bytes, then altered
    for spec in argv[3:]:
        name, _, off = spec.partition("+")
        off = int(off, 0) if off else 0
        if name == "@heap":
            subheap = layout_va("g_subHeap") & 0xFFFF
            (sel,) = struct.unpack_from("<H", buf, dg[4] + subheap + 2)
            rec = find(recs, REC_BLOCK, sel)
            at = off
        else:
            va = layout_va(name)
            if va >> 16 != DGROUP:
                sys.exit("snapmod: %s is not in DGROUP" % name)
            rec = dg
            at = (va & 0xFFFF) + off
        if at >= rec[5]:
            sys.exit("snapmod: %s beyond its record" % spec)
        targets.append(rec[4] + at)
    for pos in targets:
        buf[pos] ^= 0x5A
    pathlib.Path(argv[2]).write_bytes(bytes(buf))
    print("snapmod: %d bytes altered" % (len(argv) - 3))


if __name__ == "__main__":
    main(sys.argv)
