#!/usr/bin/env python3
"""editions68k.py - makes civ64's Atari ST and Amiga music players from your own copies of those editions.

civ64's source code does not contain the sound drivers of the Atari ST and Amiga editions of Civilization.  This
script reads the program of your copy, translates its sound driver's machine code to C (m68k.py) and joins it to
civ64's own connecting code (editions/*_glue.c):

    Atari ST   GAME.PRG   -> present/patari_music.c
    Amiga      game       -> present/pamiga_med.c

The two files are derived from your copies: do not publish them.  Without an edition the script writes the version
of editions/*_none.c instead; civ64 then builds without that edition's music and sound effects.

    python editions68k.py [--atari <GAME.PRG, folder or ZIP>] [--amiga <game, folder or ZIP>] [--out <folder>]
"""
from __future__ import annotations

import argparse
import hashlib
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from m68k import Recompiler, Unsupported                 # noqa: E402

MAX_FILE = 4 << 20
MARK = "/* @RECOMPILED@ */\n"

# Atari ST: GAME.PRG's text and data at 0x10000, the addresses of docs/atari-audio-record.md
ATARI_BASE = 0x10000
ATARI_RANGE = (0x695D4, 0x6C020)         # the driver, with its block and tables
ATARI_SHA256 = "b9e0aa09b50ecbec874053750509c3848effeeaf8d9c1064580ed0e4844a00e8"
ATARI_ENTRIES = (0x696DC, 0x6974C)       # _DOSOUND, MUSIC
ATARI_TABLES = {0x6990C: (0x69934, 28)}  # the command table: words, 80h..9Bh

# Amiga: hunk 111 of `game` at 0xBA000, the addresses of docs/amiga-audio-record.md
AMIGA_HUNK = 111
AMIGA_BASE = 0xBA000
AMIGA_SHA256 = "b01707d83702948dabd4d74e5fa5a451d75d2494f8750b51e23f9e6b4e0c9e8c"
AMIGA_ENTRIES = (0xBAEB4, 0xBA0B0, 0xBAEEA, 0xBAF72, 0xBA7D8)   # InitPlayer, RelocModule, PlayModule, StopPlayer, interrupt
AMIGA_TABLES = {0xBA31C: (0xBA320, 16), 0xBA3F4: (0xBA3F8, 16), 0xBA9D0: (0xBA9D4, 16)}


class EditionError(Exception):
    pass


def read_program(src, name):
    """every file called `name` (any case) in the folder or ZIP src, or src itself: [(where, bytes)]"""
    found = []
    if os.path.isdir(src):
        for root, dirs, files in os.walk(src):
            dirs.sort()
            for f in sorted(files):
                p = os.path.join(root, f)
                if f.lower() == name and os.path.getsize(p) <= MAX_FILE:
                    with open(p, "rb") as fh:
                        found.append((p, fh.read()))
    elif zipfile.is_zipfile(src):
        with zipfile.ZipFile(src) as z:
            for i in z.infolist():
                if i.filename.replace("\\", "/").split("/")[-1].lower() == name and i.file_size <= MAX_FILE:
                    found.append(("%s in %s" % (i.filename, src), z.read(i)))
    elif os.path.isfile(src):
        if os.path.getsize(src) <= MAX_FILE:
            with open(src, "rb") as fh:
                found.append((src, fh.read()))
    else:
        raise EditionError("%s does not exist" % src)
    if not found:
        raise EditionError("there is no file \"%s\" in %s (a folder or a ZIP with the game's files is needed; disk "
                           "images and LHA archives must be unpacked first)" % (name, src))
    return found


def gen_module(folder, name):
    """a module of gen/<folder>; both folders have an assets.py, so neither stays on the path"""
    path = os.path.join(PORT, "gen", folder)
    saved = {k: sys.modules.pop(k) for k in ("assets", name) if k in sys.modules}
    sys.path.insert(0, path)
    try:
        return __import__(name)
    finally:
        sys.path.remove(path)
        for k in ("assets", name):
            sys.modules.pop(k, None)
        sys.modules.update(saved)


def atari_part(data):
    raw, meta = gen_module("atarist", "program").project(data, ATARI_BASE)
    lo, hi = ATARI_RANGE
    if any(lo - 3 <= ATARI_BASE + r["offset"] < hi for r in meta["relocations"]):
        raise ValueError("relocated driver")
    part = bytes(raw[lo - ATARI_BASE:hi - ATARI_BASE])
    return part, lo


def amiga_part(data):
    hunks = gen_module("amiga", "hunks")
    all_hunks, relocs = hunks.read_hunks(hunks.unpack_rnc(data))
    if len(all_hunks) <= AMIGA_HUNK:
        raise ValueError("no hunk %d" % AMIGA_HUNK)
    body = bytearray(all_hunks[AMIGA_HUNK]["body"])
    for r in relocs:
        if r["source"] == AMIGA_HUNK:
            # a pointer into another hunk (the player's unused test) gets a place that is never used
            v = AMIGA_BASE + r["addend"] if r["target"] == AMIGA_HUNK else 0
            body[r["offset"]:r["offset"] + 4] = v.to_bytes(4, "big")
    return bytes(body), AMIGA_BASE


def supported(src, name, part, sha, edition):
    why = []
    for where, data in read_program(src, name):
        try:
            b, base = part(data)
        except (ValueError, IndexError) as e:
            why.append("%s: %s" % (where, e))
            continue
        if hashlib.sha256(b).hexdigest() == sha:
            return b, base
        why.append("%s: another version" % where)
    raise EditionError("no supported %s program: %s" % (edition, "; ".join(why)))


def glue(name):
    with open(os.path.join(HERE, "editions", name), encoding="utf-8", newline="") as fh:
        return fh.read().replace("\r\n", "\n")


def write(out, text):
    """the file, only when it changes (an unchanged one is not compiled again)"""
    data = text.encode("utf-8")
    if os.path.exists(out):
        with open(out, "rb") as fh:
            if fh.read() == data:
                return
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out + ".tmp", "wb") as fh:
        fh.write(data)
    os.replace(out + ".tmp", out)


def join(name, code, what):
    g = glue(name)
    if g.count(MARK) != 1:
        raise EditionError("editions/%s has no place for the recompiled code" % name)
    head = ("/* GENERATED by recomp/editions68k.py from your copy of the %s: derived from that program, do not publish\n"
            " * it.  civ64's own part is editions/%s. */\n" % (what, name))
    return head + g.replace(MARK, code)


NONE = "/* GENERATED by recomp/editions68k.py: this build has no copy of that edition */\n"


def make_atari(src, out):
    if src is None:
        write(out, NONE + glue("patari_music_none.c"))
        return 0
    b, base = supported(src, "game.prg", atari_part, ATARI_SHA256, "Atari ST")
    r = Recompiler(b, base, ATARI_TABLES)
    write(out, join("patari_music_glue.c", r.emit(ATARI_ENTRIES), "Atari ST's GAME.PRG"))
    return len(r.insns)


def make_amiga(src, out):
    if src is None:
        write(out, NONE + glue("pamiga_med_none.c"))
        return 0
    b, base = supported(src, "game", amiga_part, AMIGA_SHA256, "Amiga")
    r = Recompiler(b, base, AMIGA_TABLES)
    code = r.emit(AMIGA_ENTRIES)
    rows = ["    " + " ".join("0x%02X," % x for x in b[k:k + 16]) for k in range(0, len(b), 16)]
    image = ("/* the player's hunk as your copy holds it, for its tables and variables */\n"
             "static const uint8_t g_image[IMAGE_SIZE] = {\n%s\n};\n\n" % "\n".join(rows))
    write(out, join("pamiga_med_glue.c", image + code, "Amiga's game program"))
    return len(r.insns)


def main():
    p = argparse.ArgumentParser(description="Makes the Atari ST and Amiga music players from your own copies.")
    p.add_argument("--atari", help="GAME.PRG, or a folder or ZIP that holds it")
    p.add_argument("--amiga", help="the file `game`, or a folder or ZIP that holds it")
    p.add_argument("--out", default=os.path.join(PORT, "present"), help="the folder of the two C files")
    a = p.parse_args()
    bad = 0
    for edition, src, make, name in (("Atari ST", a.atari, make_atari, "patari_music.c"),
                                     ("Amiga", a.amiga, make_amiga, "pamiga_med.c")):
        try:
            n = make(src, os.path.join(a.out, name))
            print("%s: %s" % (name, "%d instructions of your %s copy" % (n, edition) if src else
                              "no %s copy given; built without its music" % edition))
        except (EditionError, Unsupported, OSError, zipfile.BadZipFile) as e:
            print("EDITIONS_ERROR=%s: %s" % (edition, e))
            bad = 1
    print("EDITIONS_OK" if not bad else "EDITIONS_FAILED")
    return bad


if __name__ == "__main__":
    sys.exit(main())
