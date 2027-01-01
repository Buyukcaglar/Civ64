"""nodos.py - extension D-1: no DOS byte in the repository or the binaries (prompt 2.3; design
docs/verify/ext-d1-draft-E.md E.13.5).

    C:/Python314/python -B claude/port/gen/dos/nodos.py check [--variant Checked|Release|Asan]
        [--dos DIR] [--windows DIR] [--root DIR]

Winnowing: every 32-byte window of every file of the DOS copy (build/dosdata) that starts at a
multiple of 16 and has at least 8 distinct byte values, and is not text padding (indexed()), is indexed; every file of claude/port except
build/ and .git, and the built civ64.exe, civ_harness.exe, test_*.exe and w32_test_*.exe of every
build variant (or of --variant only), are scanned at every offset.  A window that also occurs in a
file of the pinned Windows game (build/gamedata) is not indexed: the Windows build's own bytes, such
as the game texts both versions share, are not DOS bytes (docs/inventory/strings.md quotes them).  Any copied run of 47 bytes or more (32 + 15) contains an
indexed window and is found; low-entropy runs (zeros, FFh, text padding) are not indexed.  Before the
scan a self-test plants a 47-byte run of a DOS file at an odd offset of random bytes (in memory) and
requires that it is found.  Prints each hit (file, offset, DOS file, DOS offset) and NODOS_FAIL, or
NODOS_OK.  The DOS files are only read.
"""
import os
import random
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.normpath(os.path.join(HERE, "..", ".."))
WINDOW = 32
STEP = 16
MIN_DISTINCT = 8
KEY = 8                                   # bytes of the numpy prefilter key


def dos_files(dos_dir):
    out = []
    for root, _dirs, files in os.walk(dos_dir):
        for f in sorted(files):
            out.append(os.path.join(root, f))
    return sorted(out)


def indexed(w):
    """A window worth indexing: at least MIN_DISTINCT byte values, and not text padding (16 or more zero
    bytes around one short printable text, such as a name in a zero-filled slot: an Asan build's zero
    redzones put such a word after zeros too; 32 of the DOS files' 145,762 windows, 2026-11-04)."""
    if len(set(w)) < MIN_DISTINCT:
        return False
    s = w.strip(b"\0")
    return not (w.count(0) >= 16 and b"\0" not in s and all(32 <= c < 127 for c in s))


def make_keys(index):
    return np.array(sorted({int.from_bytes(w[:KEY], "little") for w in index}), dtype=np.uint64)


def build_index(dos_dir, windows_dir):
    """{window bytes: (dos file, offset)} and the sorted uint64 keys of their first 8 bytes.  Windows
    that also occur in a file of the pinned Windows game (windows_dir, build/gamedata) are dropped:
    those bytes are the Windows build's own (docs/inventory/strings.md quotes such strings)."""
    index = {}
    for path in dos_files(dos_dir):
        with open(path, "rb") as f:
            data = f.read()
        name = os.path.relpath(path, dos_dir)
        for off in range(0, len(data) - WINDOW + 1, STEP):
            w = data[off:off + WINDOW]
            if indexed(w) and w not in index:
                index[w] = (name, off)
    keys = make_keys(index)
    shared = 0
    if windows_dir is not None and os.path.isdir(windows_dir):
        for path in dos_files(windows_dir):
            with open(path, "rb") as f:
                data = f.read()
            for off in offsets_of_keys(data, keys):
                w = data[off:off + WINDOW]
                if w in index:
                    del index[w]
                    shared += 1
        keys = make_keys(index)
    return index, keys, shared


def offsets_of_keys(data, keys):
    """The offsets of data whose 8 bytes (little-endian) are one of keys (sorted)."""
    n = len(data) - WINDOW + 1
    if n <= 0 or len(keys) == 0:
        return []
    a = np.frombuffer(data, dtype=np.uint8)
    found = []
    for r in range(KEY):                    # the words at offsets r, r + 8, r + 16, ...
        m = (len(a) - r) // KEY
        if m <= 0:
            continue
        k = a[r:r + KEY * m].view("<u8")
        pos = np.searchsorted(keys, k)
        pos[pos == len(keys)] = 0
        idx = np.nonzero(keys[pos] == k)[0] * KEY + r
        found.extend(int(o) for o in idx if o < n)
    found.sort()
    return found


def scan(data, index, keys):
    hits = []
    last = -WINDOW
    for off in offsets_of_keys(data, keys):
        w = bytes(data[off:off + WINDOW])
        if w in index and off >= last + WINDOW:     # one report per copied run
            hits.append((off, index[w]))
            last = off
    return hits


def targets(root, only):
    out = []
    for d, dirs, files in os.walk(root):
        rel = os.path.relpath(d, root)
        if rel == ".":
            dirs[:] = [x for x in dirs if x not in ("build", ".git")]
        dirs.sort()
        for f in sorted(files):
            out.append(os.path.join(d, f))
    xdir = os.path.join(root, "build", "x64")
    if os.path.isdir(xdir):
        for variant in sorted(os.listdir(xdir)):  # every variant, or only the one named
            vdir = os.path.join(xdir, variant)
            if not os.path.isdir(vdir) or (only is not None and variant.lower() != only.lower()):
                continue
            for f in sorted(os.listdir(vdir)):
                low = f.lower()
                if low.endswith(".exe") and (low in ("civ64.exe", "civ_harness.exe") or
                                             low.startswith("test_") or low.startswith("w32_test_")):
                    out.append(os.path.join(vdir, f))
    # unit MAC0: build-mac.sh's programs, build/macos/<arch>/<variant>/ (no extension; civ64 itself later)
    mdir = os.path.join(root, "build", "macos")
    for arch in (sorted(os.listdir(mdir)) if os.path.isdir(mdir) else []):
        if arch in ("obj", "logs") or not os.path.isdir(os.path.join(mdir, arch)):
            continue
        for variant in sorted(os.listdir(os.path.join(mdir, arch))):
            vdir = os.path.join(mdir, arch, variant)
            if not os.path.isdir(vdir) or (only is not None and variant.lower() != only.lower()):
                continue
            for f in sorted(os.listdir(vdir)):
                if f in ("civ64", "civ_harness") or (f.startswith("test_") and "." not in f):
                    out.append(os.path.join(vdir, f))
            app = os.path.join(vdir, "Civ64.app", "Contents", "MacOS", "civ64")   # unit MAC1: the application
            if os.path.isfile(app):
                out.append(app)
    return out


def selftest(dos_dir, index, keys):
    rng = random.Random(1991)
    files = [p for p in dos_files(dos_dir) if os.path.getsize(p) > 4096]
    path = files[rng.randrange(len(files))]
    with open(path, "rb") as f:
        data = f.read()
    for _ in range(100):
        start = rng.randrange(0, len(data) - 47)
        run = data[start:start + 47]
        # the run holds the aligned window at the next multiple of 16 at or after start
        a = (start + STEP - 1) // STEP * STEP
        if indexed(data[a:a + WINDOW]):
            break
    else:
        return "no indexed run found for the self-test"
    blob = bytes(rng.randrange(256) for _ in range(4001)) + run + bytes(rng.randrange(256)
                                                                       for _ in range(3001))
    hits = scan(blob, index, keys)
    if not any(4001 <= off < 4001 + 47 for off, _ in hits):
        return "a planted 47-byte run of %s was not found" % os.path.basename(path)
    return None


def main(argv):
    if len(argv) < 2 or argv[1] != "check":
        print(__doc__)
        return 2
    dos_dir = os.path.join(PORT, "build", "dosdata")
    windows_dir = os.path.join(PORT, "build", "gamedata")
    root = PORT
    variant = None
    i = 2
    while i < len(argv):
        if argv[i] == "--dos" and i + 1 < len(argv):
            dos_dir = argv[i + 1]
            i += 2
        elif argv[i] == "--variant" and i + 1 < len(argv):
            variant = argv[i + 1]
            i += 2
        elif argv[i] == "--windows" and i + 1 < len(argv):
            windows_dir = argv[i + 1]
            i += 2
        elif argv[i] == "--root" and i + 1 < len(argv):
            root = argv[i + 1]
            i += 2
        else:
            print("nodos.py: unknown argument %s" % argv[i])
            return 2
    if not os.path.isfile(os.path.join(dos_dir, "CIV.EXE")):
        print("nodos.py: the DOS copy %s is missing" % dos_dir)
        print("NODOS_FAIL")
        return 1
    index, keys, shared = build_index(dos_dir, windows_dir)
    problem = selftest(dos_dir, index, keys)
    if problem is not None:
        print("nodos.py: self-test: %s" % problem)
        print("NODOS_FAIL")
        return 1
    files = targets(root, variant)
    total = 0
    nhits = 0
    for path in files:
        try:
            with open(path, "rb") as f:
                data = f.read()
        except OSError as e:
            print("nodos.py: cannot read %s: %s" % (path, e))
            nhits += 1
            continue
        total += len(data)
        for off, (dname, doff) in scan(data, index, keys):
            print("HIT %s +0x%X: DOS %s +0x%X" % (os.path.relpath(path, root), off, dname, doff))
            nhits += 1
    print("nodos.py: %d DOS windows indexed from %s (%d shared with the Windows game not indexed); "
          "%d files, %d bytes scanned; %d hits" %
          (len(index), dos_dir, shared, len(files), total, nhits))
    print("NODOS_OK" if nhits == 0 else "NODOS_FAIL")
    return 0 if nhits == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
