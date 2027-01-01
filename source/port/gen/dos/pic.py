"""pic.py - the DOS picture (*.PIC) and palette (*.PAL) reader of extension phase D0 (prompt 6 item 1).

Decodes the hash-pinned DOS pictures (a copy in build/dosdata) exactly as the DOS loader does and
writes PNG views only under build/dos/view/pic/.  No DOS bytes are copied into the repository;
this is a reader.  The format and every address are in docs/dos/FORMATS.md.

  python -B gen/dos/pic.py view [--dosdata build/dosdata] [--out build/dos/view/pic]
                                [--pal NAME.PAL] [--force-pal] [NAME ...]
      decodes every *.PIC (or the NAMEs given) to <out>/<NAME>.png with the picture's own M0
      palette; --pal gives the palette for pictures without an M0 chunk (default SP257.PAL, a
      viewer choice, not a DOS fact); --force-pal uses it for every picture.  Prints a table
      (name, chunks, size, decode check) and writes <out>/index.json.  <out> must lie under
      claude/port/build/ (else exit 2, nothing written).  Colours: png.vga6_to_8, the viewers'
      rendering of the 6-bit values, not the profile's rule.
  python -B gen/dos/pic.py check [--dosdata build/dosdata]
      decodes every *.PIC and *.PAL without writing anything, prints the table and PIC_OK, or
      PIC_FAIL and exits 1 when any file breaks a rule below.

The reader (DOS listing; addresses in FORMATS.md): R:1FA1:01A2 opens the file and points the
word reader at it (R:1FA1:05E0: a 512-byte buffer at DGROUP:D936, refilled by R:1FA1:0644, read
only as little-endian words).  R:0000:108E walks the chunks: a word tag and a word length; an
'M0' chunk goes to the palette buffer (and to the DAC through driver slot 28 when asked); any
other non-'X' chunk is copied and skipped; a tag whose first byte is 'X' ends the walk: bit 0 of
its second byte selects 4-bit pixels (X1) or 8-bit pixels (X0); a length word (not used), the
width and the height follow.  Width = height = 0 means no image (the *.PAL files).  Otherwise
R:0000:1227 reads one word: its low byte is the maximum LZW code width (clamped to 11), its high
byte is the first 8 bits of the code stream.  R:0000:1208 then decodes one row at a time
(R:0000:12A6): an RLE stage (0x90 n repeats the previous byte to n copies in all, 0x90 0 is a
literal 0x90) over a variable-width LSB-first LZW stage (R:0000:1318: 9-bit codes, no clear or
end code, the dictionary grows to 2^max entries and is then reset to 9 bits).  X1 rows hold
(width + 1) / 2 bytes, low nibble first.  The RLE and LZW states run on across rows.
"""
import argparse
import glob
import hashlib
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import png  # noqa: E402

BUFFER = 512          # R:1FA1:0644 reads 0x200 bytes into DGROUP:D936; [5528] = D936 + 0x200
TABLE = 0x800         # R:0000:1270 clears 0x800 three-byte entries at DGROUP:BA06
MAX_BITS = 11         # R:0000:125F clamps the width byte to 0x0B


class PicError(Exception):
    pass


class WordReader:
    """R:1FA1:05E0 / 0644 and the lodsw sites of R:0000: a 512-byte buffer refilled from the file;
    a refill past the end of the file keeps the old buffer bytes (no end-of-file test)."""

    def __init__(self, data):
        self.data = data
        self.fpos = 0
        self.buf = bytearray(BUFFER)   # stale contents before the first refill: unknown
        self.si = BUFFER               # R:1FA1:05E0 sets [b26e] = [5528]: refill at once
        self.consumed = 0              # bytes taken from the stream (2 per word)

    def word(self):
        if self.si >= BUFFER:
            n = min(BUFFER, len(self.data) - self.fpos)
            self.buf[0:n] = self.data[self.fpos:self.fpos + n]
            self.fpos += n
            self.si = 0
        w = self.buf[self.si] | self.buf[self.si + 1] << 8
        self.si += 2
        self.consumed += 2
        return w


class Decoder:
    """R:0000:1227 / 1270 / 12A6 / 1318.  Faithful to the register-level behaviour, including the
    entry added by the first code after a start or a reset (its prefix is the previous code).

    One deliberate difference: the previous code [68f8] is written after every code
    (R:0000:13C1) and never reset (R:0000:1227 and 1270 leave it), so in the DOS program it is 0
    at program start (DGROUP initial value) and afterwards the last code of the previous decode,
    possibly another picture's.  This viewer decodes each file alone: it uses 0 as the prefix of
    the first entry, refuses a first code that is not a literal, and counts every reference to
    an entry made from such a stale code ("stale_entry_used", a check failure).  No shipped
    picture makes one, so the pixels equal the listing's for any earlier history."""

    def __init__(self, rd, x1, width, notes):
        self.rd = rd
        self.x1 = x1
        self.width = width
        self.notes = notes
        w = rd.word()
        self.max_bits_byte = w & 0xFF
        self.maxw = min(self.max_bits_byte, MAX_BITS)   # [68ef]
        self.bitbuf = w                                 # [68f4]
        self.nbits = 8                                  # [68f6]
        self.prev = None                                # [68f8]: kept across decodes in DOS
        self.fc = 0                                     # [68fa]
        self.stack = []
        self.rle_count = 0                              # [68ec]
        self.rle_last = 0                               # [68ed]
        self.prefix = [0xFFFF] * TABLE
        self.char = [0] * TABLE
        self.stale = set()       # entries whose prefix is a code of an earlier dictionary
        self.reset()

    def reset(self):                                    # R:0000:1270
        self.cw = 9
        self.mask = 0x1FF
        self.next = 0x100
        self.prefix = [0xFFFF] * TABLE
        for i in range(256):
            self.char[i] = i
        self.stale = set()
        self.resets = getattr(self, "resets", -1) + 1

    def lzw_byte(self):                                 # R:0000:1318
        if self.stack:
            return self.stack.pop()
        bx = (self.bitbuf >> (16 - self.nbits)) & 0xFFFF if self.nbits else 0
        cl = self.nbits
        while cl < self.cw:
            ax = self.rd.word()
            self.bitbuf = ax
            bx |= (ax << cl) & 0xFFFF
            cl += 16
        self.nbits = cl - self.cw
        code = bx & self.mask
        cur = code
        if code >= self.next:
            if code > self.next:
                self.notes["code_beyond_next"] = self.notes.get("code_beyond_next", 0) + 1
            if self.prev is None:
                raise PicError("first code is not a literal")
            cur = self.next
            self.stack.append(self.fc)
            ax = self.prev
        else:
            ax = code
        if ax in self.stale:
            self.notes["stale_entry_used"] = self.notes.get("stale_entry_used", 0) + 1
        while self.prefix[ax] != 0xFFFF:
            self.stack.append(self.char[ax])
            ax = self.prefix[ax]
            if ax in self.stale:
                self.notes["stale_entry_used"] = self.notes.get("stale_entry_used", 0) + 1
        self.fc = self.char[ax]
        self.stack.append(self.fc)
        self.char[self.next] = self.fc
        if self.prev is None:
            self.prefix[self.next] = 0          # DOS: [68f8] = 0 or the previous decode's last code
            self.stale.add(self.next)
        else:
            self.prefix[self.next] = self.prev
            if self.stale_pending:
                self.stale.add(self.next)
        self.stale_pending = False
        self.next += 1
        if self.next > self.mask:
            self.cw += 1
            self.mask = self.mask * 2 + 1
        if self.cw > self.maxw:
            self.reset()
            self.stale_pending = True           # next entry's prefix is a code of the old table
        self.prev = cur
        return self.stack.pop()

    stale_pending = False

    def row(self):                                      # R:0000:12A6
        n = (self.width + 1) // 2 if self.x1 else self.width
        out = bytearray()
        for _ in range(n):
            if self.rle_count == 0:
                b = self.lzw_byte()
                if b != 0x90:
                    self.rle_last = b
                    v = b
                else:
                    c = self.lzw_byte()
                    if c == 0:
                        self.rle_last = 0x90
                        v = 0x90
                    else:
                        if c == 1:
                            self.notes["rle_count_1"] = self.notes.get("rle_count_1", 0) + 1
                        self.rle_count = (c - 1 - 1) & 0xFF
                        v = self.rle_last
            else:
                self.rle_count = (self.rle_count - 1) & 0xFF
                v = self.rle_last
            if self.x1:
                out.append(v & 0x0F)
                out.append(v >> 4)
            else:
                out.append(v)
        return bytes(out[:self.width])


def decode(data):
    """Decodes one *.PIC/*.PAL image as R:1FA1:01A2 + R:0000:108E/1208 do.  Returns a dict."""
    rd = WordReader(data)
    chunks = []
    palette = None
    e0 = None
    while True:
        tag = rd.word()
        if tag & 0xFF == 0x58:                          # 'X'
            x1 = (tag >> 8) & 1
            xlen = rd.word()
            width = rd.word()
            height = rd.word()
            chunks.append({"tag": "X%d" % x1, "tag_word": tag, "length": xlen,
                           "offset": rd.consumed - 8, "width": width, "height": height})
            break
        if rd.consumed > len(data):
            raise PicError("no X chunk before the end of the file")
        length = rd.word()
        off = rd.consumed - 4
        body = bytearray()
        for _ in range(length >> 1):
            w = rd.word()
            body += bytes((w & 0xFF, w >> 8))
        name = bytes((tag & 0xFF, tag >> 8)).decode("latin-1")
        chunks.append({"tag": name, "tag_word": tag, "length": length, "offset": off})
        if tag == 0x304D:                               # 'M0'
            palette = bytes(body)
        elif name == "E0":
            e0 = bytes(body)
    x = chunks[-1]
    notes = {}
    rows = []
    dec = None
    if x["width"] | x["height"]:
        dec = Decoder(rd, x["tag"] == "X1", x["width"], notes)
        for _ in range(x["height"]):
            rows.append(dec.row())
    pixels = b"".join(rows)
    return {"chunks": chunks, "palette": palette, "e0": e0, "width": x["width"],
            "height": x["height"], "x1": x["tag"] == "X1", "pixels": pixels, "notes": notes,
            "consumed": rd.consumed, "file_size": len(data),
            "max_bits_byte": dec.max_bits_byte if dec else None,
            "resets": dec.resets if dec else 0,
            "unused_bits": (dec.nbits if dec else 0)}


def palette_rgb(m0):
    """M0 body: first index, last index, then RGB triplets for first..last (G:0000:0162 sends
    (last - first + 1) triplets from body offset 2 to the DAC starting at index first)."""
    first, last = m0[0], m0[1]
    pal = [(0, 0, 0)] * 256
    for i in range(last - first + 1):
        r, g, b = m0[2 + 3 * i:5 + 3 * i]
        pal[first + i] = (png.vga6_to_8(r), png.vga6_to_8(g), png.vga6_to_8(b))
    return pal


def check_rules(name, r):
    """Structural rules; returns a list of failures (empty when the file decodes cleanly)."""
    bad = []
    x = r["chunks"][-1]
    if x["offset"] + 4 + x["length"] != r["file_size"]:
        bad.append("X chunk does not end at end of file")
    for c in r["chunks"][:-1]:
        if c["tag"] == "M0" and c["length"] != 770:
            bad.append("M0 length %d" % c["length"])
        if c["tag"] == "E0" and c["length"] != 258:
            bad.append("E0 length %d" % c["length"])
        if c["tag"] not in ("M0", "E0"):
            bad.append("unexpected chunk %r" % c["tag"])
    if r["palette"] is not None:
        if max(r["palette"][2:]) > 63:
            bad.append("palette value above 63")
        if r["palette"][1] < r["palette"][0]:
            bad.append("palette last < first")
    if r["width"] | r["height"]:
        if r["max_bits_byte"] != MAX_BITS:
            bad.append("max code width byte %s" % r["max_bits_byte"])
        if r["consumed"] > r["file_size"] + (r["file_size"] & 1):
            bad.append("decoder read %d bytes past the end" % (r["consumed"] - r["file_size"]))
        if r["file_size"] - r["consumed"] > 2:
            bad.append("%d bytes left unread" % (r["file_size"] - r["consumed"]))
        for k in ("code_beyond_next", "stale_entry_used", "rle_count_1"):
            if r["notes"].get(k):
                bad.append("%s x%d" % (k, r["notes"][k]))
    return bad


def row_text(name, r, bad):
    chunks = ",".join(c["tag"] for c in r["chunks"])
    size = "%dx%d" % (r["width"], r["height"])
    extra = ""
    if r["width"] | r["height"]:
        extra = "bits%s resets%d read%d/%d" % (r["max_bits_byte"], r["resets"], r["consumed"],
                                             r["file_size"])
    return "%-13s %-9s %-8s %-28s %s" % (name, chunks, size, extra, "ok" if not bad else
                                          "FAIL " + "; ".join(bad))


def files(dosdata, patterns, names):
    if names:
        return [os.path.join(dosdata, n.upper()) for n in names]
    out = []
    for p in patterns:
        out += sorted(glob.glob(os.path.join(dosdata, p)))
    return out


def cmd_check(args):
    failures = 0
    paths = files(args.dosdata, ["*.PIC", "*.PAL"], None)
    counts = {"PIC": 0, "PAL": 0}
    for path in paths:
        name = os.path.basename(path)
        counts[name[-3:]] += 1
        try:
            r = decode(open(path, "rb").read())
            bad = check_rules(name, r)
            if name.endswith(".PAL") and (r["width"] | r["height"] or r["palette"] is None):
                bad.append("palette file with an image or without M0")
        except PicError as e:
            r, bad = None, [str(e)]
        if r is None:
            print("%-13s FAIL %s" % (name, bad[0]))
        else:
            print(row_text(name, r, bad))
        failures += bool(bad)
    print("%d PIC, %d PAL, %d failing" % (counts["PIC"], counts["PAL"], failures))
    ok = failures == 0 and counts["PIC"] > 0
    print("PIC_OK" if ok else "PIC_FAIL")
    return 0 if ok else 1


def cmd_view(args):
    args.out = png.out_dir(args.out)                    # build/ only (prompt 6.1; exits 2)
    paths = files(args.dosdata, ["*.PIC"], args.names)
    pal_name = args.pal or "SP257.PAL"
    fallback = decode(open(os.path.join(args.dosdata, pal_name.upper()), "rb").read())["palette"]
    index = {}
    failures = 0
    for path in paths:
        name = os.path.basename(path)
        r = decode(open(path, "rb").read())
        bad = check_rules(name, r)
        failures += bool(bad)
        if r["palette"] is not None and not args.force_pal:
            pal, src = palette_rgb(r["palette"]), "own M0"
        else:
            pal, src = palette_rgb(fallback), pal_name.upper() + " (viewer choice)"
        if r["width"] and r["height"]:
            png.write_indexed(os.path.join(args.out, name[:-4] + ".png"), r["width"], r["height"],
                              r["pixels"], pal)
        print(row_text(name, r, bad) + "  palette: " + src)
        index[name] = {"chunks": [c["tag"] for c in r["chunks"]], "width": r["width"],
                       "height": r["height"], "palette": src,
                       "pixels_sha256": hashlib.sha256(r["pixels"]).hexdigest(),
                       "lzw_resets": r["resets"], "ok": not bad}
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "index.json"), "w", encoding="utf-8") as f:
        json.dump(index, f, indent=1)
    print("%d pictures written to %s, %d failing" % (len(paths), args.out, failures))
    return 0 if failures == 0 else 1


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    port = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("check")
    c.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    v = sub.add_parser("view")
    v.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    v.add_argument("--out", default=os.path.join(port, "build", "dos", "view", "pic"))
    v.add_argument("--pal")
    v.add_argument("--force-pal", action="store_true")
    v.add_argument("names", nargs="*")
    args = ap.parse_args(argv)
    return cmd_check(args) if args.cmd == "check" else cmd_view(args)


if __name__ == "__main__":
    sys.exit(main())
