"""png.py - a minimal PNG writer for the DOS viewers of extension phase D0 (pic.py, fontcv.py),
and the output-directory guard of all three viewers (texts.py too).

Writes 8-bit indexed (colour type 3, with a PLTE chunk) or 8-bit RGB (colour type 2) images with
zlib and struct only, so the viewers need no imaging library.  The viewers write only under
build/ (their defaults are under build/dos/view/; out_dir refuses anything else, and every PNG
write goes through it); nothing derived from a DOS file belongs in the repository.

  write_indexed(path, width, height, pixels, palette)
      pixels: bytes-like of width*height palette indices (row-major); palette: up to 256 (r, g, b)
      tuples of 8-bit values.
  write_rgb(path, width, height, rgb)
      rgb: bytes-like of width*height*3 values.
  vga6_to_8(v): a 6-bit VGA DAC value 0..63 scaled to 0..255, rounded to nearest:
      (v * 255 + 31) // 63.  The DAC is linear with full scale 63 (PC fact); this is the profile's
      one rule for every conversion (D1 Choice B1, FIDELITY F121, OPEN.md P23; the D0 viewers floored).
  out_dir(path): the absolute output directory if it lies under claude/port/build/ (prompt 6.1:
      viewer output goes to build/ only); otherwise prints a refusal and exits with code 2.
      Every viewer passes its --out through it before writing anything.
"""
import os
import struct
import sys
import zlib

BUILD = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
                     "build")


def out_dir(path):
    """`path` resolved, if it lies under claude/port/build/; otherwise exit 2 without writing."""
    full = os.path.realpath(os.path.abspath(path))
    root = os.path.realpath(BUILD)
    try:
        inside = os.path.commonpath([os.path.normcase(full), os.path.normcase(root)]) == \
            os.path.normcase(root)
    except ValueError:              # different drives
        inside = False
    if not inside:
        sys.stderr.write("refused: --out %s is not under %s (viewer output goes to build/ only)\n"
                         % (path, root))
        sys.exit(2)
    return full


def _chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def _write(path, width, height, colour_type, raw_rows, plte=None):
    path = os.path.join(out_dir(os.path.dirname(os.path.abspath(path))), os.path.basename(path))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, colour_type, 0, 0, 0)
    out = [b"\x89PNG\r\n\x1a\n", _chunk(b"IHDR", ihdr)]
    if plte is not None:
        out.append(_chunk(b"PLTE", plte))
    out.append(_chunk(b"IDAT", zlib.compress(raw_rows, 9)))
    out.append(_chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(b"".join(out))


def write_indexed(path, width, height, pixels, palette):
    if len(pixels) != width * height:
        raise ValueError("pixel count %d is not %dx%d" % (len(pixels), width, height))
    if not 1 <= len(palette) <= 256:
        raise ValueError("palette has %d entries" % len(palette))
    plte = b"".join(bytes((r & 255, g & 255, b & 255)) for r, g, b in palette)
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        rows += pixels[y * width:(y + 1) * width]
    _write(path, width, height, 3, bytes(rows), plte)


def write_rgb(path, width, height, rgb):
    if len(rgb) != width * height * 3:
        raise ValueError("rgb byte count %d is not %dx%dx3" % (len(rgb), width, height))
    rows = bytearray()
    stride = width * 3
    for y in range(height):
        rows.append(0)
        rows += rgb[y * stride:(y + 1) * stride]
    _write(path, width, height, 2, bytes(rows))


def vga6_to_8(v):
    return ((v & 63) * 255 + 31) // 63
