"""fontcv.py - the DOS font file (FONTS.CV) reader of extension phase D0 (prompt 6 item 1).

Parses the hash-pinned FONTS.CV (a copy in build/dosdata) as the VGA driver MGRAPHIC.EXE reads it
and renders every font as a glyph sheet PNG only under build/dos/view/fonts/.  No DOS bytes are
copied into the repository; this is a reader.  The layout and every address are in
docs/dos/FORMATS.md.

  python -B gen/dos/fontcv.py view [--dosdata build/dosdata] [--out build/dos/view/fonts]
      writes <out>/font<n>.png for n = 1..count (16 glyphs per row, each glyph in a cell of its
      advance width, ink white, the advance-only columns grey) and prints each font's metrics.
      <out> must lie under claude/port/build/ (else exit 2, nothing written).
  python -B gen/dos/fontcv.py check [--dosdata build/dosdata]
      parses every font, checks that the fonts tile the file, prints the metrics and FONTCV_OK,
      or FONTCV_FAIL and exits 1.

Layout (DOS listing; R:0000:0A76/0B1E load the file at offset 0630h of the driver's data segment
G:013C, which the driver reads through cs:[1988]):
  word 0           font count N (G:0000:115D and the other font entries accept 1 <= n <= N)
  word 2n          for n = 1..N: P(n), the file offset of font n's glyph bitmap
  P-8 .. P-1       header bytes: first code, last code, bytes per glyph row (1 or 2), fixed
                   advance (0 = proportional), height, spacing, extra rows, (unused)
  P-8-k .. P-9     with k = last - first + 1 and a proportional font: one width byte per code
  P ..             (height + extra rows) rows; each row holds k glyphs of `bytes per row` bytes;
                   a glyph row is read as a big-endian word whose bit 15 is the left pixel
                   (G:0000:0FAC: xchg bl, bh; shl).
Advance of code c (G:0000:115D) = (fixed or width[c - first]) + spacing; line height
(G:0000:11AE) = height + extra rows.
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import png  # noqa: E402


class FontError(Exception):
    pass


def parse(data):
    """A list of font dicts (index 1..N) in file order."""
    count = struct.unpack_from("<H", data, 0)[0]
    if count == 0 or 2 + 2 * count > len(data):
        raise FontError("bad font count %d" % count)
    offs = struct.unpack_from("<%dH" % count, data, 2)
    fonts = []
    for n, p in enumerate(offs, 1):
        if p < 8 or p > len(data):
            raise FontError("font %d offset %d out of range" % (n, p))
        first, last, bpr, fixed, height, spacing, extra, unused = data[p - 8:p]
        if last < first:
            raise FontError("font %d: last %d < first %d" % (n, last, first))
        k = last - first + 1
        rows = height + extra
        bitmap = k * bpr * rows
        widths = None
        start = p - 8
        if fixed == 0:
            start = p - 8 - k
            widths = list(data[start:p - 8])
        f = {"n": n, "offset": p, "first": first, "last": last, "codes": k,
             "bytes_per_row": bpr, "fixed": fixed, "height": height, "spacing": spacing,
             "extra_rows": extra, "byte7": unused, "widths": widths, "start": start,
             "end": p + bitmap, "line_height": height + extra}
        fonts.append(f)
    return fonts


def advance(f, c):
    """G:0000:115D: the advance of code c, or 0 outside first..last (and for codes >= 0x80, which
    the string renderer treats as a colour change)."""
    if c >= 0x80 or not f["first"] <= c <= f["last"]:
        return 0
    w = f["fixed"] if f["fixed"] else f["widths"][c - f["first"]]
    return w + f["spacing"]


def glyph(data, f, c):
    """Rows of pixel booleans for code c, as wide as the glyph's width (fixed or table)."""
    i = c - f["first"]
    w = f["fixed"] if f["fixed"] else f["widths"][i]
    stride = f["codes"] * f["bytes_per_row"]          # [614] = k << (bytes_per_row - 1)
    out = []
    for r in range(f["line_height"]):
        a = f["offset"] + i * f["bytes_per_row"] + r * stride
        hi = data[a]
        lo = data[a + 1] if a + 1 < len(data) else 0
        word = hi << 8 | lo
        out.append([bool(word & (0x8000 >> x)) for x in range(w)])
    return out


def check(data, fonts):
    bad = []
    if fonts[0]["start"] != 2 + 2 * len(fonts):
        bad.append("font 1 does not start after the offset table")
    for a, b in zip(fonts, fonts[1:]):
        gap = b["start"] - a["end"]
        if gap not in (0, 1):
            bad.append("gap of %d bytes between fonts %d and %d" % (gap, a["n"], b["n"]))
    if fonts[-1]["end"] != len(data):
        bad.append("last font ends at %d, file is %d bytes" % (fonts[-1]["end"], len(data)))
    for f in fonts:
        if f["bytes_per_row"] not in (1, 2):
            bad.append("font %d: %d bytes per row" % (f["n"], f["bytes_per_row"]))
        wmax = f["fixed"] or max(f["widths"])
        if wmax > 16:
            bad.append("font %d: width %d exceeds the 16-bit row word" % (f["n"], wmax))
    return bad


def notes(data, fonts):
    """Glyphs wider than their row bytes: G:0000:0FAC reads a 16-bit word, so the columns past
    8 * bytes_per_row come from the next glyph's bytes (font with 1 byte per row) or are blank."""
    out = []
    for f in fonts:
        lim = 8 * f["bytes_per_row"]
        for c in range(f["first"], f["last"] + 1):
            w = f["fixed"] or f["widths"][c - f["first"]]
            if w > lim:
                borrowed = any(row[x] for row in glyph(data, f, c) for x in range(lim, w))
                out.append("font %d code %d: width %d > %d; borrowed columns %s" % (
                    f["n"], c, w, lim, "carry ink" if borrowed else "are blank"))
    return out


def metrics_line(f):
    if f["fixed"]:
        wtxt = "fixed %d" % f["fixed"]
    else:
        wtxt = "widths %d..%d" % (min(f["widths"]), max(f["widths"]))
    return ("font %d: codes %d..%d (%d), %d byte(s)/row, height %d + extra %d (line %d), spacing %d,"
            " %s, byte7 %d, bitmap at %d, span %d..%d" % (
                f["n"], f["first"], f["last"], f["codes"], f["bytes_per_row"], f["height"],
                f["extra_rows"], f["line_height"], f["spacing"], wtxt, f["byte7"], f["offset"],
                f["start"], f["end"]))


def sheet(data, f, path):
    cols = 16
    wmax = (f["fixed"] or max(f["widths"])) + f["spacing"]
    cw, ch = wmax + 2, f["line_height"] + 2
    nrows = (f["codes"] + cols - 1) // cols
    W, H = cols * cw + 1, nrows * ch + 1
    pix = bytearray(W * H)                    # 0 background, 1 grid, 2 ink, 3 advance-only
    for x in range(W):
        for y in range(0, H, ch):
            pix[y * W + x] = 1
    for y in range(H):
        for x in range(0, W, cw):
            pix[y * W + x] = 1
    for c in range(f["first"], f["last"] + 1):
        i = c - f["first"]
        ox, oy = (i % cols) * cw + 1, (i // cols) * ch + 1
        g = glyph(data, f, c)
        adv = advance(f, c)
        for r, row in enumerate(g):
            for x in range(adv):
                ink = x < len(row) and row[x]
                pix[(oy + r) * W + ox + x] = 2 if ink else (3 if x >= len(row) else 0)
    png.write_indexed(path, W, H, bytes(pix), [(0, 0, 0), (60, 60, 120), (255, 255, 255),
                                              (90, 90, 90)])


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    port = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("check")
    c.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    v = sub.add_parser("view")
    v.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    v.add_argument("--out", default=os.path.join(port, "build", "dos", "view", "fonts"))
    args = ap.parse_args(argv)
    if args.cmd == "view":
        args.out = png.out_dir(args.out)                # build/ only (prompt 6.1; exits 2)
    data = open(os.path.join(args.dosdata, "FONTS.CV"), "rb").read()
    try:
        fonts = parse(data)
        bad = check(data, fonts)
    except FontError as e:
        print("FONTCV_FAIL", e)
        return 1
    print("FONTS.CV: %d bytes, %d fonts" % (len(data), len(fonts)))
    for f in fonts:
        print(metrics_line(f))
        if args.cmd == "view":
            sheet(data, f, os.path.join(args.out, "font%d.png" % f["n"]))
    for b in notes(data, fonts):
        print("note:", b)
    for b in bad:
        print("problem:", b)
    if args.cmd == "view":
        print("sheets written to", args.out)
        return 0 if not bad else 1
    print("FONTCV_OK" if not bad else "FONTCV_FAIL")
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(main())
