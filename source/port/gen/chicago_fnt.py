"""chicago_fnt.py - converts the FontStruction "Chicago 12.1" (a pixel font of square bricks, the user's supplied
copy: _references/mac/_fonts/chicago-12-1.ttf.zip) into a Windows FNT 2.0 raster font resource for the System 7
chrome (OPT-DISPLAY-SYS75-02, docs/system75-record.md), written as platform/w16/w16_chicago.c.

  python -B gen/chicago_fnt.py <chicago-12-1.ttf.zip or .ttf> [--out platform/w16/w16_chicago.c] [--show TEXT]

The font is "Chicago 12.1" by kamekku14 (https://fontstruct.com/fontstructions/show/2230457), cloned from
"Chicago 12" by Damien Guard (https://fontstruct.com/fontstructions/show/918536), both licensed CC BY-SA 3.0; the
generated file is an adaptation under the same licence and carries that notice.

Each glyph's outline is sampled at the centre of every brick (the font's grid, the greatest common divisor of its
coordinates) with the non-zero winding rule: a brick is a pixel.  The characters are Windows-1252 bytes 20h..FFh,
each mapped to Unicode and through the font's cmap; a byte without a glyph draws the default character '?'.
"""
import argparse
import io
import math
import os
import struct
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
FIRST, LAST = 0x20, 0xFF
CELL = 16


class Font:
    def __init__(self, data):
        self.d = data
        n = struct.unpack(">H", data[4:6])[0]
        self.t = {}
        for i in range(n):
            tag, _, off, length = struct.unpack(">4sIII", data[12 + 16 * i:28 + 16 * i])
            self.t[tag.decode("latin-1")] = (off, length)
        head = self.tab("head")
        self.upem = struct.unpack(">H", head[18:20])[0]
        self.loca_long = struct.unpack(">h", head[50:52])[0] == 1
        self.glyphs = struct.unpack(">H", self.tab("maxp")[4:6])[0]
        hhea = self.tab("hhea")
        self.ascender, self.descender = struct.unpack(">hh", hhea[4:8])
        self.nhm = struct.unpack(">H", hhea[34:36])[0]
        hmtx = self.tab("hmtx")
        self.adv = [struct.unpack(">H", hmtx[4 * min(i, self.nhm - 1):4 * min(i, self.nhm - 1) + 2])[0]
                    for i in range(self.glyphs)]
        loca = self.tab("loca")
        if self.loca_long:
            self.loca = [struct.unpack(">I", loca[4 * i:4 * i + 4])[0] for i in range(self.glyphs + 1)]
        else:
            self.loca = [2 * struct.unpack(">H", loca[2 * i:2 * i + 2])[0] for i in range(self.glyphs + 1)]
        self.cmap = self.read_cmap()
        self.offcurve = 0

    def tab(self, tag):
        off, length = self.t[tag]
        return self.d[off:off + length]

    def read_cmap(self):
        c = self.tab("cmap")
        n = struct.unpack(">H", c[2:4])[0]
        best = None
        for i in range(n):
            pid, eid, off = struct.unpack(">HHI", c[4 + 8 * i:12 + 8 * i])
            fmt = struct.unpack(">H", c[off:off + 2])[0]
            if fmt == 4 and pid in (0, 3):
                best = off
                break
        if best is None:
            raise SystemExit("chicago_fnt: no format 4 cmap")
        s = c[best:]
        segx2 = struct.unpack(">H", s[6:8])[0]
        seg = segx2 // 2
        ends = struct.unpack(">%dH" % seg, s[14:14 + segx2])
        starts = struct.unpack(">%dH" % seg, s[16 + segx2:16 + 2 * segx2])
        deltas = struct.unpack(">%dh" % seg, s[16 + 2 * segx2:16 + 3 * segx2])
        roff_at = 16 + 3 * segx2
        roffs = struct.unpack(">%dH" % seg, s[roff_at:roff_at + segx2])
        m = {}
        for k in range(seg):
            for code in range(starts[k], ends[k] + 1):
                if code == 0xFFFF:
                    continue
                if roffs[k] == 0:
                    g = (code + deltas[k]) & 0xFFFF
                else:
                    a = roff_at + 2 * k + roffs[k] + 2 * (code - starts[k])
                    g = struct.unpack(">H", s[a:a + 2])[0]
                    if g:
                        g = (g + deltas[k]) & 0xFFFF
                if g:
                    m[code] = g
        return m

    def contours(self, g, dx=0, dy=0):
        """the glyph's contours as lists of (x, y) points (off-curve points taken as on-curve)"""
        glyf = self.tab("glyf")
        a, b = self.loca[g], self.loca[g + 1]
        if a == b:
            return []
        p = glyf[a:b]
        nc = struct.unpack(">h", p[0:2])[0]
        if nc < 0:
            out, o = [], 10
            while True:
                flags, gi = struct.unpack(">HH", p[o:o + 4])
                o += 4
                if flags & 1:
                    x, y = struct.unpack(">hh", p[o:o + 4])
                    o += 4
                else:
                    x, y = struct.unpack(">bb", p[o:o + 2])
                    o += 2
                if not flags & 2:
                    raise SystemExit("chicago_fnt: a composite by point numbers")
                if flags & (8 | 0x40 | 0x80):
                    raise SystemExit("chicago_fnt: a scaled composite")
                out += self.contours(gi, dx + x, dy + y)
                if not flags & 0x20:
                    break
            return out
        ends = struct.unpack(">%dH" % nc, p[10:10 + 2 * nc])
        o = 10 + 2 * nc
        ilen = struct.unpack(">H", p[o:o + 2])[0]
        o += 2 + ilen
        npts = ends[-1] + 1 if nc else 0
        flags = []
        while len(flags) < npts:
            f = p[o]
            o += 1
            flags.append(f)
            if f & 8:
                r = p[o]
                o += 1
                flags += [f] * r
        xs, ys = [], []
        for coords, short, same in ((xs, 2, 16), (ys, 4, 32)):
            v = 0
            for f in flags:
                if f & short:
                    d = p[o]
                    o += 1
                    v += d if f & same else -d
                elif not f & same:
                    v += struct.unpack(">h", p[o:o + 2])[0]
                    o += 2
                coords.append(v)
        self.offcurve += sum(1 for f in flags if not f & 1)
        out, s = [], 0
        for e in ends:
            out.append([(xs[i] + dx, ys[i] + dy) for i in range(s, e + 1)])
            s = e + 1
        return out


def winding(contours, x, y):
    w = 0
    for c in contours:
        for i in range(len(c)):
            x0, y0 = c[i]
            x1, y1 = c[(i + 1) % len(c)]
            if y0 <= y < y1 or y1 <= y < y0:
                t = (y - y0) / (y1 - y0)
                if x0 + t * (x1 - x0) > x:
                    w += 1 if y1 > y0 else -1
    return w


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", default=os.path.join(PORT, "platform", "w16", "w16_chicago.c"))
    ap.add_argument("--show", default="")
    a = ap.parse_args()
    if a.src.lower().endswith(".zip"):
        z = zipfile.ZipFile(a.src)
        name = [n for n in z.namelist() if n.lower().endswith(".ttf")][0]
        data = z.read(name)
    else:
        data = open(a.src, "rb").read()
    f = Font(data)

    gs = [f.cmap.get(ord(bytes([c]).decode("cp1252", "replace")), 0) for c in range(FIRST, LAST + 1)]
    allc = {g: f.contours(g) for g in set(gs) if g}
    vals = [v for cs in allc.values() for c in cs for pt in c for v in pt] + [f.adv[g] for g in allc]
    brick = 0
    for v in vals:
        brick = math.gcd(brick, abs(v))
    if brick == 0:
        raise SystemExit("chicago_fnt: no outline")
    top = max(pt[1] for cs in allc.values() for c in cs for pt in c) // brick
    bottom = min(pt[1] for cs in allc.values() for c in cs for pt in c) // brick
    ascent = max(top, round(f.ascender / brick))
    descent = max(-bottom, round(-f.descender / brick))
    # the Windows 3.1 system font's cell (16 high, ascent 13): the rows missing go above, as internal leading,
    # so that text centred in the chrome's unchanged geometry sits where the system font's does
    lead = max(0, CELL - (ascent + descent))
    ascent += lead
    height = ascent + descent

    def raster(g):
        cs = allc.get(g, [])
        w = f.adv[g] // brick if g else 0
        rows = []
        for r in range(height):
            y = (ascent - r - 0.5) * brick
            rows.append([1 if winding(cs, (c + 0.5) * brick, y) != 0 else 0 for c in range(w)])
        return w, rows

    qmark = f.cmap.get(ord("?"))
    glyphs = []
    missing = []
    for i, g in enumerate(gs):
        if not g:
            missing.append(FIRST + i)
            g = qmark
        glyphs.append(raster(g))

    if a.show:
        for ch in a.show.encode("cp1252"):
            w, rows = glyphs[ch - FIRST]
            print("%r width %d" % (chr(ch), w))
            for r in rows:
                print("  " + "".join("#" if v else "." for v in r))
        print("brick %d, upem %d, ascent %d, descent %d, height %d, off-curve points %d, missing %s" %
              (brick, f.upem, ascent, descent, height, f.offcurve, " ".join("%02X" % m for m in missing)))
        return 0

    # the FNT 2.0 resource: the header (76h bytes), the character table (entries of width and offset, one more
    # than the characters: the sentinel), the bitmaps (8-pixel columns of `height` bytes each), the face name
    count = LAST - FIRST + 1
    table = 0x76
    bits = table + 4 * (count + 1)
    out = bytearray()
    offsets = []
    for w, rows in glyphs:
        offsets.append(bits + len(out))
        for col in range((w + 7) // 8):
            for r in range(height):
                b = 0
                for k in range(8):
                    c = col * 8 + k
                    if c < w and rows[r][c]:
                        b |= 0x80 >> k
                out.append(b)
    face_name = b"Chicago\0"
    face_at = bits + len(out)
    size = face_at + len(face_name)
    widths = [w for w, _ in glyphs]
    hdr = bytearray(table)
    struct.pack_into("<HI", hdr, 0, 0x0200, size)
    notice = b"Chicago 12.1 (kamekku14, after Damien Guard), CC BY-SA 3.0"
    hdr[6:6 + len(notice)] = notice
    struct.pack_into("<HHHHHHH", hdr, 0x42, 0, 12, 96, 96, ascent, lead, 0)
    hdr[0x50], hdr[0x51], hdr[0x52] = 0, 0, 0
    struct.pack_into("<H", hdr, 0x53, 700)
    hdr[0x55] = 0
    struct.pack_into("<HH", hdr, 0x56, 0, height)
    hdr[0x5A] = 0x21                                    # FF_SWISS, variable pitch
    struct.pack_into("<HH", hdr, 0x5B, round(sum(widths[0x41 - FIRST:0x5B - FIRST]) / 26), max(widths))
    hdr[0x5F], hdr[0x60], hdr[0x61], hdr[0x62] = FIRST, LAST, ord("?") - FIRST, 0
    struct.pack_into("<HIIII", hdr, 0x63, 0, 0, face_at, 0, bits)
    ctab = bytearray()
    for w, o in zip(widths, offsets):
        ctab += struct.pack("<HH", w, o)
    ctab += struct.pack("<HH", 0, bits + len(out))
    fnt = bytes(hdr) + bytes(ctab) + bytes(out) + face_name
    assert len(fnt) == size < 0x10000

    lines = []
    for i in range(0, len(fnt), 20):
        lines.append("    " + " ".join("0x%02X," % b for b in fnt[i:i + 20]))
    src = """/*
 * w16_chicago.c - the System 7 chrome's font (OPT-DISPLAY-SYS75-02, docs/system75-record.md): a Windows FNT 2.0
 * raster font resource of %d bytes, Windows-1252 20h..FFh, %d pixels high (ascent %d), generated by
 * gen/chicago_fnt.py from the FontStruction "Chicago 12.1".  Do not edit; run the generator.
 *
 * "Chicago 12.1" (https://fontstruct.com/fontstructions/show/2230457) by "kamekku14" is licensed under a Creative
 * Commons Attribution Share Alike license (http://creativecommons.org/licenses/by-sa/3.0/).  "Chicago 12.1" was
 * originally cloned (copied) from the FontStruction "Chicago 12" (https://fontstruct.com/fontstructions/show/918536)
 * by Damien Guard, which is licensed under a Creative Commons Attribution Share Alike license
 * (http://creativecommons.org/licenses/by-sa/3.0/).  This bitmap rendering of it is licensed under the same
 * license (third_party/chicago/).
 */
#include "w16_int.h"

const uint8_t w16_chicago_fnt[%d] = {
%s
};
const uint32_t w16_chicago_fnt_size = (uint32_t)sizeof w16_chicago_fnt;
""" % (len(fnt), height, ascent, len(fnt), "\n".join(lines))
    with open(a.out, "w", encoding="utf-8", newline="\n") as fo:
        fo.write(src)
    print("%s: %d bytes, brick %d, height %d, ascent %d, missing %d characters, off-curve points %d" %
          (a.out, len(fnt), brick, height, ascent, len(missing), f.offcurve))
    return 0


if __name__ == "__main__":
    sys.exit(main())
