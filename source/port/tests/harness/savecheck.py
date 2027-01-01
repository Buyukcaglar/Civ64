"""savecheck.py - the save-file checks of scenario S2 (prompt section 9, "Required tests": the
file equals RLLEncode(SerializeGameData image)); model (self-consistency).

    savecheck.py SNAP SAVE [ORIGINAL]

SNAP is a harness snapshot taken at the checkpoint 10F8:0370 of CivSaveGame (after
SerializeGameData and the map-page BlockMove, before RLLEncode).  The save buffer is the block
that g_saveBuffer points to: the far pointer is read from DGROUP at VA_g_saveBuffer
(core/gen/civ_layout.h) and the block's tiles are joined in order.

Checks (exit status 1 if one fails):
 1. the RLLEncode model of the buffer's first 0x1A2BA bytes, with the block bytes after them that
    the encoder's look-ahead reads, equals SAVE byte for byte;
 2. the RLLDecode model of SAVE with the capacity 0x1A2BA gives those 0x1A2BA bytes back.
With ORIGINAL (for example the run's copy of CAE3540B.SAV) its decoded length, version word and
the byte ranges in which it differs from the buffer are printed (information only, no check).

The RLL models are independent implementations of the recovered C of RLLDecode 10F8:040A and
RLLEncode 10F8:05DA (claude/src/c/seg031_10F0.c), not the port's generated code.  The snapshot
format is described in tests/headless/harness.c.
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
IMAGE = 0x1A2BA                     # CivSaveGame's buffer size (10F8:02D0)


def layout_va(name):
    m = re.search(r"#define VA_%s 0x([0-9A-Fa-f]+)u" % re.escape(name),
                  LAYOUT.read_text(encoding="utf-8"))
    if m is None:
        sys.exit("savecheck: unknown global %s" % name)
    return int(m.group(1), 16)


def records(buf):
    if buf[:8] != b"CIVSNAP1":
        sys.exit("savecheck: not a snapshot")
    (count,) = struct.unpack_from("<I", buf, 8)
    pos = 12
    out = []
    for _ in range(count):
        kind, sel, alloc, tile, n = struct.unpack_from("<5I", buf, pos)
        pos += 20
        out.append((kind, sel, alloc, tile, bytes(buf[pos:pos + n])))
        pos += (n + 3) & ~3
    return out


def save_buffer(snap):
    recs = records(snap)
    dg = [r for r in recs if r[0] == REC_SEGMENT and r[1] == DGROUP]
    if len(dg) != 1:
        sys.exit("savecheck: no DGROUP record")
    va = layout_va("g_saveBuffer")
    off = va & 0xFFFF
    p_off, p_sel = struct.unpack_from("<HH", dg[0][4], off)
    first = [r for r in recs if r[0] == REC_BLOCK and r[1] == p_sel]
    if len(first) != 1 or first[0][3] != 0 or p_off != 0:
        sys.exit("savecheck: g_saveBuffer %04X:%04X is not the start of a block" % (p_sel, p_off))
    tiles = sorted((r for r in recs if r[0] == REC_BLOCK and r[2] == first[0][2]),
                   key=lambda r: r[3])
    return b"".join(r[4] for r in tiles)


def rll_encode(block, n):
    """RLLEncode 10F8:05DA on block[0:n]; the scans read block[n], block[n+1] and block[n+2]."""
    b = block
    out = bytearray()
    run = 0                          # runStart
    scan = 1
    while run < n:
        while b[scan] == b[run] and scan < n:          # 10F8:069C
            scan += 1
        count = scan - run
        if count > 2:                                  # 10F8:06C0
            while count != 0:
                if count > 0x7F:
                    out.append(0x7F)
                    count -= 0x7F
                else:
                    out.append(count)
                    count = 0
                out.append(b[run])
            run = scan
        while (b[scan + 1] != b[scan] or b[scan + 1] != b[scan + 2]) and scan < n:   # 10F8:076C
            scan += 1
        count = scan - run
        while count != 0:                              # 10F8:088B
            if count > 0x7F:
                out.append(0xFF)
                count -= 0x7F
                chunk = 0x7F
            else:
                out.append(0x80 + count)
                chunk = count
                count = 0
            out += b[run:run + chunk]
            run += chunk
    return bytes(out)


def rll_decode(packed, cap):
    """RLLDecode 10F8:040A with the output capacity cap; returns the bytes produced."""
    out = bytearray()
    i = 0
    while i < len(packed):
        c = packed[i]
        i += 1
        if len(out) + (c & 0x7F) > cap:                # 10F8:04D4
            break
        if c < 0x80:
            v = packed[i] if i < len(packed) else 0    # (beyond srcEnd: not reached here)
            i += 1
            out += bytes([v]) * c
        else:
            k = c - 0x80
            out += packed[i:i + k]
            i += k
    return bytes(out)


def ranges(a, b, limit=12):
    out = []
    n = min(len(a), len(b))
    i = 0
    while i < n and len(out) < limit:
        if a[i] != b[i]:
            j = i
            while j < n and a[j] != b[j]:
                j += 1
            out.append((i, j))
            i = j
        else:
            i += 1
    return out


def main(argv):
    if len(argv) not in (3, 4):
        sys.exit(__doc__)
    block = save_buffer(pathlib.Path(argv[1]).read_bytes())
    save = pathlib.Path(argv[2]).read_bytes()
    if len(block) < IMAGE + 3:
        sys.exit("savecheck: the save buffer has %d bytes, fewer than 0x1A2BA + 3" % len(block))
    image = block[:IMAGE]
    fails = 0
    enc = rll_encode(block, IMAGE)
    if enc == save:
        print("savecheck: PASS file == RLLEncode(image): %d bytes, model (self-consistency)"
              % len(save))
    else:
        fails += 1
        first = next((i for i in range(min(len(enc), len(save))) if enc[i] != save[i]),
                     min(len(enc), len(save)))
        print("savecheck: FAIL file %d bytes, RLLEncode(image) %d bytes, first difference at %d"
              % (len(save), len(enc), first))
    dec = rll_decode(save, IMAGE)
    if dec == image:
        print("savecheck: PASS RLLDecode(file) == image (%d bytes)" % len(dec))
    else:
        fails += 1
        print("savecheck: FAIL RLLDecode(file) gives %d bytes; differences %s"
              % (len(dec), ranges(dec, image)))
    print("savecheck: image version word %d" % struct.unpack_from("<h", image, 0)[0])
    if len(argv) == 4:
        orig = pathlib.Path(argv[3]).read_bytes()
        od = rll_decode(orig, IMAGE)
        print("savecheck: original %d bytes, decoded %d (0x%X), version word %d"
              % (len(orig), len(od), len(od), struct.unpack_from("<h", od, 0)[0]))
        diff = ranges(od, image, 40)
        total = sum(1 for i in range(min(len(od), len(image))) if od[i] != image[i])
        print("savecheck: original vs image: %d differing bytes in the first %d; ranges %s"
              % (total, min(len(od), len(image)),
                 ", ".join("%X..%X" % (a, b - 1) for a, b in diff)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
