"""sheet.py OUT.png COLS BMP... - a contact sheet of 640x480 8-bit frame dumps at half size

Frames are placed left to right, top to bottom, each 320x240 (every second pixel of every
second row), separated by 4 grey pixels.  Pure Python (zlib PNG).  Agent viewing aid only.
"""
import struct
import sys
import zlib


def load(path):
    b = open(path, "rb").read()
    off, = struct.unpack_from("<I", b, 10)
    pal = [(b[56 + 4 * i], b[55 + 4 * i], b[54 + 4 * i]) for i in range(256)]
    rows = []
    for y in range(0, 480, 2):
        src = 479 - y
        line = b[off + src * 640: off + src * 640 + 640]
        rows.append(b"".join(bytes(pal[line[x]]) for x in range(0, 640, 2)))
    return rows


def main():
    out, cols, files = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
    n = len(files)
    rws = (n + cols - 1) // cols
    W = cols * 324 - 4
    H = rws * 244 - 4
    grey = bytes((128, 128, 128))
    canvas = [bytearray(grey * W) for _ in range(H)]
    for k, f in enumerate(files):
        cx, cy = (k % cols) * 324, (k // cols) * 244
        for y, row in enumerate(load(f)):
            canvas[cy + y][cx * 3: cx * 3 + 960] = row
    raw = b"".join(b"\x00" + bytes(r) for r in canvas)

    def chunk(t, d):
        c = t + d
        return struct.pack(">I", len(d)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
    open(out, "wb").write(png)
    for k, f in enumerate(files):
        print(k, f.replace("\\", "/").rsplit("/", 1)[-1])


if __name__ == "__main__":
    main()
