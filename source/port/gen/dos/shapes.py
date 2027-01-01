"""shapes.py - an independent model of the DOS start-up shape cut O5:1455 (extension phase D2; design
docs/verify/ext-d1-draft-E.md E.9, E.13.7), written from docs/dos/SPRITES.md sections 2..6 on the
decoded pictures of pic.py.  present/dos/pdos_shapes.c is the port's implementation; this model is
the reference its output is compared with (tests/dos-decoded.txt, written by registry.py goldens).

Reads the hash-pinned DOS files (a copy in build/dosdata) and writes only under build/dos/.  No DOS
bytes are copied into the repository: the goldens are hashes.

  python -B gen/dos/shapes.py goldens [--dosdata build/dosdata]
      prints one line per entry of every shape family, in family order:
        shape <FAMILY> <index> <w>x<h> <sha256 of the w*h pixels>
        shape <FAMILY> <index> uncut
        shape <FAMILY> <index> same <FAMILY> <index>      (an entry holding another's handle)
      then the same lines for the EGA path's set, each starting "egashape" (OPT-GFX-EGA-04).
  python -B gen/dos/shapes.py view [--dosdata build/dosdata] [--out build/dos/view/shapes]
      writes one contact sheet per family (<FAMILY>.png, SP257.PIC's palette, a viewer choice) and
      prints the counts.  <out> must lie under claude/port/build/ (else exit 2, nothing written).

The model, by SPRITES.md section (the DOS addresses are in that document):
  3   page 1 = SP299.PIC: REPORT i (160 + 42i, 142, 41, 58), i 0..2.
  4   page 1 = TER257.PIC: TERRAIN 16t + m (16m, 16t, 16, 16) for t 0..5, m 0..15, and for t 6..9
      m 0 only, m 1..15 holding the m 0 handle (DGROUP:1A3E taken as 0, design E.9.1); COAST 4i + k,
      the four 8x8 quarters of (16i, 176, 16, 16) in the order top left, top right, bottom right,
      bottom left; MOUTH d (128 + 16d, 176, 16, 16).
  6   page 1 = SP257.PIC: ROAD i (16i, 48), RAIL i (128 + 16i, 96), CITYTILE (48, 32), RIVER i and
      16 + i (16i, 64) and (16i, 80) for i 1..15, PALACE 20s + i (160 + 7i, 16s, 7, 15), EDGE i
      (80 + 16i, 128), ICON i (16i, 32) for i 0..6, ICON 7 = the TORCH handle, ICON 8 + i
      (129 + 8 (i mod 4), 33 + 8 (i div 4), 7, 7), CITIZEN i (8i, 128, 8, 16), ICON 16 + t
      (16t + 1, 113, 15, 15) for t 0..15, ICON 32 + i (16i + 1, 97, 15, 15) for i 0..7, GRASS
      (153, 41, 7, 7), NEWS (176, 128, 20, 9); 16x16 where no size is given.
  6.4 for each civilisation c: rows 160..191 copied over rows 128..159; main colour 15: 15 -> 11,
      main colour 7: 7 -> 3, then 10 -> main, 2 -> secondary (the colour words DGROUP:1946/1956 of
      the unpacked CIV.EXE); ICON 64 + 32c + j (16 (j mod 20) + 1, 16 (j div 20) + 129, 15, 15).
  6.5 TORCH: TORCH.PIC as one shape.
The EGA path (SPRITES 2 steps 6', 8; 5; EGA-BRANCHES 5), with ega=True:
  3   page 1 = SP299.PIC written through its E0 table (entry e: the high nibble where x + y is even, the low nibble
      elsewhere; a picture without E0: the index's low nibble): REPORT as above.
  5   page 3 = SPRITES.PIC (no E0: its 4-bit pixels): TERRAIN 16i (16i, 0, 16, 16) and 16i + 1 (16i, 16, 16, 16),
      i 0..11; no COAST, no MOUTH, the other TERRAIN entries uncut.
  6   page 1 = the copy of page 3: the same cuts as above, 6.4 included.
TERRAIN has 192 entries (DGROUP:B886 [12][16]); the 256-colour path fills rows 0..9.
"""
import argparse
import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dosexe  # noqa: E402
import pic  # noqa: E402
import png  # noqa: E402

FAMILIES = [("REPORT", 3), ("TERRAIN", 192), ("COAST", 32), ("MOUTH", 4), ("ROAD", 8),
            ("RAIL", 8), ("CITYTILE", 1), ("RIVER", 32), ("PALACE", 60), ("EDGE", 4),
            ("ICON", 320), ("CITIZEN", 9), ("GRASS", 1), ("NEWS", 1), ("TORCH", 1)]
DGROUP = 0x2B01 * 16
MAIN_COLOUR = 0x1946
SECOND_COLOUR = 0x1956
W, H = 320, 200


def ega_page(r):
    """The page E#19 leaves for picture r written at (0, 0) on EGA (EGA-DRIVER.md 4.1): each index through the
    picture's E0 table (body: first, last, one byte an entry), or its low nibble without one."""
    e0 = r["e0"]
    out = bytearray(W * H)
    for y in range(H):
        for x in range(W):
            c = r["pixels"][y * W + x]
            if e0 is not None and len(e0) >= 2 and e0[0] <= c <= e0[1] and 2 + c - e0[0] < len(e0):
                e = e0[2 + c - e0[0]]
                out[y * W + x] = (e >> 4) if (x + y) % 2 == 0 else (e & 15)
            else:
                out[y * W + x] = c & 15
    return out


class Model:
    def __init__(self, dosdata, ega=False):
        def load(name):
            r = pic.decode(open(os.path.join(dosdata, name), "rb").read())
            return r
        self.ega = ega
        self.pics = {n: load(n) for n in ("SP299.PIC", "TER257.PIC", "SP257.PIC", "SPRITES.PIC", "TORCH.PIC")}
        for n in ("SP299.PIC", "TER257.PIC", "SP257.PIC", "SPRITES.PIC"):
            r = self.pics[n]
            if (r["width"], r["height"], r["x1"]) != (W, H, n == "SPRITES.PIC"):
                raise SystemExit("shapes.py: %s is not a 320x200 %s picture" % (n, "X1" if n == "SPRITES.PIC"
                                                                                  else "X0"))
        civ = open(os.path.join(dosdata, "CIV.EXE"), "rb").read()
        root, _, _ = dosexe.exepack_unpack(civ)
        self.main = struct.unpack_from("<8H", root, DGROUP + MAIN_COLOUR)
        self.second = struct.unpack_from("<8H", root, DGROUP + SECOND_COLOUR)
        self.entry = {name: [None] * n for name, n in FAMILIES}  # ("cut", w, h, px) / ("same", f, i)
        self.page = None

    def load_page(self, name):
        self.page = bytearray(self.pics[name]["pixels"])

    def grab(self, family, index, x, y, w, h):
        assert 0 <= x and 0 <= y and x + w <= W and y + h <= H
        rows = [bytes(self.page[(y + r) * W + x:(y + r) * W + x + w]) for r in range(h)]
        assert self.entry[family][index] is None
        self.entry[family][index] = ("cut", w, h, b"".join(rows))

    def same(self, family, index, of_family, of_index):
        e = self.entry[of_family][of_index]
        while e[0] == "same":                       # owner: the entry that was cut
            of_family, of_index = e[1], e[2]
            e = self.entry[of_family][of_index]
        self.entry[family][index] = ("same", of_family, of_index)

    def recolour(self, old, new):
        for p in range(128 * W, 160 * W):
            if self.page[p] == old:
                self.page[p] = new

    def run(self):
        t = self.pics["TORCH.PIC"]                  # 6.5 (cut before O5:1455 in DOS)
        self.entry["TORCH"][0] = ("cut", t["width"], t["height"], t["pixels"])
        if self.ega:
            self.page = ega_page(self.pics["SP299.PIC"])     # 3, through SP299's E0 table
        else:
            self.load_page("SP299.PIC")             # 3
        for i in range(3):
            self.grab("REPORT", i, 160 + 42 * i, 142, 41, 58)
        if self.ega:
            self.page = ega_page(self.pics["SPRITES.PIC"])   # 6': page 3, then its copy on page 1
            for i in range(12):
                self.grab("TERRAIN", 16 * i, 16 * i, 0, 16, 16)
                self.grab("TERRAIN", 16 * i + 1, 16 * i, 16, 16, 16)
            return self.run_page1()
        self.load_page("TER257.PIC")                # 4
        for t_ in range(10):
            for m in range(16):
                if t_ < 6 or m == 0:
                    self.grab("TERRAIN", 16 * t_ + m, 16 * m, 16 * t_, 16, 16)
                else:
                    self.same("TERRAIN", 16 * t_ + m, "TERRAIN", 16 * t_)
        for i in range(8):
            quarters = ((0, 0), (8, 0), (8, 8), (0, 8))
            for k, (dx, dy) in enumerate(quarters):
                self.grab("COAST", 4 * i + k, 16 * i + dx, 176 + dy, 8, 8)
        for d in range(4):
            self.grab("MOUTH", d, 128 + 16 * d, 176, 16, 16)
        self.load_page("SP257.PIC")                 # 6
        return self.run_page1()

    def run_page1(self):
        for i in range(8):
            self.grab("ROAD", i, 16 * i, 48, 16, 16)
            self.grab("RAIL", i, 128 + 16 * i, 96, 16, 16)
        self.grab("CITYTILE", 0, 48, 32, 16, 16)
        for i in range(1, 16):
            self.grab("RIVER", i, 16 * i, 64, 16, 16)
            self.grab("RIVER", 16 + i, 16 * i, 80, 16, 16)
        for i in range(20):
            for s in range(3):
                self.grab("PALACE", 20 * s + i, 160 + 7 * i, 16 * s, 7, 15)
        for i in range(4):
            self.grab("EDGE", i, 80 + 16 * i, 128, 16, 16)
        for i in range(7):
            self.grab("ICON", i, 16 * i, 32, 16, 16)
        self.same("ICON", 7, "TORCH", 0)
        for i in range(8):
            self.grab("ICON", 8 + i, 129 + 8 * (i % 4), 33 + 8 * (i // 4), 7, 7)
        for i in range(9):
            self.grab("CITIZEN", i, 8 * i, 128, 8, 16)
        for t_ in range(16):
            self.grab("ICON", 16 + t_, 16 * t_ + 1, 113, 15, 15)
        for i in range(8):
            self.grab("ICON", 32 + i, 16 * i + 1, 97, 15, 15)
        self.grab("GRASS", 0, 153, 41, 7, 7)
        self.grab("NEWS", 0, 176, 128, 20, 9)
        for c in range(8):                          # 6.4
            self.page[128 * W:160 * W] = self.page[160 * W:192 * W]
            main, second = self.main[c], self.second[c]
            if main == 15:
                self.recolour(15, 11)
            if main == 7:
                self.recolour(7, 3)
            self.recolour(10, main & 0xFF)
            self.recolour(2, second & 0xFF)
            for j in range(28):
                self.grab("ICON", 64 + 32 * c + j, 16 * (j % 20) + 1, 16 * (j // 20) + 129, 15, 15)
        return self

    def lines(self):
        out = []
        tag = "egashape" if self.ega else "shape"
        for name, n in FAMILIES:
            for i in range(n):
                e = self.entry[name][i]
                if e is None:
                    out.append("%s %s %d uncut" % (tag, name, i))
                elif e[0] == "same":
                    out.append("%s %s %d same %s %d" % (tag, name, i, e[1], e[2]))
                else:
                    out.append("%s %s %d %dx%d %s" % (tag, name, i, e[1], e[2],
                                                      hashlib.sha256(e[3]).hexdigest()))
        return out

    def stats(self):
        cut = [e for f, n in FAMILIES for e in self.entry[f] if e is not None and e[0] == "cut"]
        filled = sum(1 for f, n in FAMILIES for e in self.entry[f] if e is not None)
        return {"entries": sum(n for f, n in FAMILIES), "filled": filled, "cut": len(cut),
                "bytes": sum(e[1] * e[2] for e in cut)}


def golden_lines(dosdata):
    return Model(dosdata).run().lines() + Model(dosdata, ega=True).run().lines()


def cmd_view(args):
    out = png.out_dir(args.out)                     # build/ only (exits 2 otherwise)
    m = Model(args.dosdata).run()
    pal = pic.palette_rgb(m.pics["SP257.PIC"]["palette"])
    for name, n in FAMILIES:
        cells = []
        for i in range(n):
            e = m.entry[name][i]
            while e is not None and e[0] == "same":
                e = m.entry[e[1]][e[2]]
            cells.append(e)
        cw = max([e[1] for e in cells if e] + [1]) + 2
        chh = max([e[2] for e in cells if e] + [1]) + 2
        cols = min(n, 32)
        rows = (n + cols - 1) // cols
        px = bytearray([0] * (cols * cw * rows * chh))
        for i, e in enumerate(cells):
            if e is None:
                continue
            x0, y0 = (i % cols) * cw + 1, (i // cols) * chh + 1
            for r in range(e[2]):
                for c in range(e[1]):
                    px[(y0 + r) * cols * cw + x0 + c] = e[3][r * e[1] + c]
        png.write_indexed(os.path.join(out, name + ".png"), cols * cw, rows * chh, bytes(px), pal)
    s = m.stats()
    print("%d entries, %d filled, %d cut shapes, %d bytes; sheets in %s" % (
        s["entries"], s["filled"], s["cut"], s["bytes"], out))
    return 0


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    port = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("goldens")
    g.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    v = sub.add_parser("view")
    v.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    v.add_argument("--out", default=os.path.join(port, "build", "dos", "view", "shapes"))
    args = ap.parse_args(argv)
    if args.cmd == "goldens":
        for ega in (False, True):
            m = Model(args.dosdata, ega).run()
            for line in m.lines():
                print(line)
            s = m.stats()
            print("# %s: %d entries, %d filled, %d cut shapes, %d bytes" % (
                "EGA" if ega else "256 colours", s["entries"], s["filled"], s["cut"], s["bytes"]),
                file=sys.stderr)
        return 0
    return cmd_view(args)


if __name__ == "__main__":
    sys.exit(main())
