"""saveedit.py - edited copies of the run's saved game for the phase-4 scenarios (P4-8): the rows
that a short run from the save cannot reach otherwise (endings, replay, spaceships, the quiz,
research).  Only claude/port/build is written; the source is read-only.

    saveedit.py SRC OUT NAME=VALUE...          (prints the fields before and after)
    saveedit.py SRC                            (prints the fields)

NAME is a field of the saved-game image (claude/docs/structs/misc.md section 3, Windows format -2),
optionally indexed: gameTurn, humanPlayer, gameYear, difficultyLevel, aliveCivsMask,
researchTarget, civResearchProgress[c], civKnownAdvances[c][w], gameOptions, spaceshipFlags,
spaceshipArrivalYear[c], spaceshipLaunchYear[c]; or byte[OFFSET] for one byte of the image (a
unit field: unit_offset(); a map-page byte: page_offset()).  VALUE is a number (0x.. accepted;
negative numbers are two's complement); "|=V" sets bits and "&=V" keeps bits.

The image is RLLDecode(SRC) with the capacity 0x1A2BA; OUT is RLLEncode(image + 3 zero bytes)
(the encoder's look-ahead reads 3 bytes past the end), checked to decode back to the image.  The
RLL models are tests/harness/savecheck.py's (independent of the port's generated code).  An edited
save is test input only: what the game does with it is the port's behaviour, not a statement about
a save the original wrote.
"""
import pathlib
import re
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from savecheck import IMAGE, rll_decode, rll_encode    # noqa: E402

# name: (offset, element count, row length in words: 0 for a flat array)
FIELDS = {
    "formatVersion": (0x0000, 1, 0),
    "gameTurn": (0x0002, 1, 0),
    "humanPlayer": (0x0004, 1, 0),
    "humanCivsMask": (0x0006, 1, 0),
    "gameYear": (0x000A, 1, 0),
    "difficultyLevel": (0x000C, 1, 0),
    "aliveCivsMask": (0x000E, 1, 0),
    "researchTarget": (0x0010, 1, 0),
    "treasury": (0x0312, 8, 0),
    "civResearchProgress": (0x0322, 8, 0),
    "civTechCount": (0x06B2, 8, 0),
    "civKnownAdvances": (0x06C2, 40, 5),
    "gameOptions": (0x9F7E, 1, 0),
    "spaceshipFlags": (0xA64C, 1, 0),
    "spaceshipArrivalYear": (0xA652, 8, 0),
    "spaceshipLaunchYear": (0xA8A8, 8, 0),
    "nextHistorianTurn": (0xA09A, 1, 0),
    "pollutedTileCount": (0x9F78, 1, 0),
    "palaceImprovementCount": (0xA892, 1, 0),
}
UNITS = 0x289A                      # Unit[8][128], 12 bytes each (claude/docs/structs/unit.md)
PAGE = 0xA8BA                       # the 320 x 200 map page after the serialized part


def unit_offset(civ, slot, field):
    """byte[...] offset of a Unit field: 0 status, 1 x, 2 y, 3 type, 4 movesLeft, 10 nextInStack"""
    return UNITS + civ * 0x600 + slot * 12 + field


def page_offset(x, y):
    """byte[...] offset of the map-page pixel (x, y) (map-terrain.md "Map page layers")"""
    return PAGE + y * 320 + x


SHOWN = ["formatVersion", "gameTurn", "humanPlayer", "gameYear", "difficultyLevel", "aliveCivsMask",
         "researchTarget", "gameOptions", "spaceshipFlags"]


def address(name):
    m = re.fullmatch(r"byte\[(0x[0-9A-Fa-f]+|\d+)\]", name)
    if m is not None:
        off = int(m.group(1), 0)
        if not 0 <= off < IMAGE:
            raise SystemExit("saveedit: byte offset out of range in %s" % name)
        return off
    m = re.fullmatch(r"(\w+)((?:\[\d+\])*)", name)
    if m is None or m.group(1) not in FIELDS:
        raise SystemExit("saveedit: unknown field %s" % name)
    off, count, row = FIELDS[m.group(1)]
    idx = [int(x) for x in re.findall(r"\d+", m.group(2))]
    if row and len(idx) == 2:
        k = idx[0] * row + idx[1]
    elif len(idx) == 1:
        k = idx[0]
    elif not idx:
        k = 0
    else:
        raise SystemExit("saveedit: bad index in %s" % name)
    if not 0 <= k < count:
        raise SystemExit("saveedit: index out of range in %s" % name)
    return off + 2 * k


def load(path):
    image = bytearray(rll_decode(pathlib.Path(path).read_bytes(), IMAGE))
    if len(image) != IMAGE or struct.unpack_from("<h", image, 0)[0] != -2:
        raise SystemExit("saveedit: %s is not a Windows -2 save of 0x%X bytes" % (path, IMAGE))
    return image


def width(name):
    return 1 if name.startswith("byte[") else 2


def get(image, name):
    return struct.unpack_from("<B" if width(name) == 1 else "<H", image, address(name))[0]


def put(image, name, spec):
    """spec: a number, "|=N" or "&=N" (or an int)"""
    old = get(image, name)
    if isinstance(spec, int):
        new = spec
    elif spec.startswith("|="):
        new = old | int(spec[2:], 0)
    elif spec.startswith("&="):
        new = old & int(spec[2:], 0)
    else:
        new = int(spec, 0)
    if width(name) == 1:
        struct.pack_into("<B", image, address(name), new & 0xFF)
    else:
        struct.pack_into("<H", image, address(name), new & 0xFFFF)


def save(image, path):
    enc = rll_encode(bytes(image) + b"\0\0\0", IMAGE)
    if rll_decode(enc, IMAGE) != bytes(image):
        raise SystemExit("saveedit: the encoded image does not decode back")
    pathlib.Path(path).parent.mkdir(parents=True, exist_ok=True)
    pathlib.Path(path).write_bytes(enc)


def edit(src, out, changes):
    """changes: [(name, spec)]; returns the edited image"""
    image = load(src)
    for name, spec in changes:
        put(image, name, spec)
    save(image, out)
    return image


def show(image):
    return " ".join("%s=%d" % (n, struct.unpack_from("<h", image, address(n))[0]) for n in SHOWN)


def main(argv):
    if len(argv) < 2:
        raise SystemExit(__doc__)
    image = load(argv[1])
    print("before:", show(image))
    if len(argv) >= 3:
        changes = [a.split("=", 1) if "|=" not in a and "&=" not in a else
                   [a[:a.index("=") - 1], a[a.index("=") - 1:]] for a in argv[3:]]
        image = edit(argv[1], argv[2], [(n, v) for n, v in changes])
        print("after: ", show(image))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
