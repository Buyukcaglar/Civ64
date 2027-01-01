"""editions16.py - makes the C files of civ64's DOS and PC-98 graphics that follow those programs' own code, from the
builder's own copies.  Like recomp.py for civ.exe: nothing here or in editions/ holds code or data of the originals.

    python -B recomp/editions16.py [--dos DIR|ZIP] [--pc98 DIR] [--win FILE|DIR] [--port DIR] [--only NAME] [--list]

--dos (default build/dosdata) holds the DOS files, --pc98 (default build/pc98src) the PC-98 CIV.EXE or the edition's FDI
disk images, --win (default build/gamedata/civ.exe) the Windows program, whose image is "win" (ImagesWin).

For each editions/NAME.spec.py there is a glue file editions/NAME.glue.c: civ64's own code of that file, with the line
/*@RECOMP*/ where the routines named in the specification go, recompiled by x86_16.py from the program's machine code.
The result is present/dos/NAME.c.  Without the edition it is made with CIV_NO_EDITION set: the glue then answers as if
the edition's files were not there.

A specification is a Python file that sets
  NEEDS     the editions it reads: "dos", "pc98".  With several, each is for itself: the programs and data of an edition
            that is not there are left out and CIV_NO_DOS or CIV_NO_PC98 is set (CIV_NO_EDITION when none is there)
  PROGRAMS  a list of dicts: name, entries [(image, seg, off)], and optionally hooks, probes, tables, patched, plots, stops
            (x86_16.Program; every address (image, seg, off), all of one call in the images loaded below)
  DATA      (optional) a list of (C name, image, seg, off, bytes): initial data of the program the glue needs
  IMM       (optional) {C name: (image, seg, off)}: a #define with the one immediate operand of that instruction, signed
            16-bit; a fourth item "disp" takes the one memory displacement instead
  TILES     (optional, "win") {data selector of the listings: number}: what the code then has for that selector
  DEST      (optional) the folder under present/ the file goes to; "dos" if not given

The images and where the machine has them (the segment values of the listings in docs/dos/OFFSETS.md plus the base):
  root      CIV.EXE's root at segment 0000
  ovl01..   its overlays, one at a time in the overlay area (segment OVL)
  mgraphic  MGRAPHIC.EXE at segment MG, egraphic EGRAPHIC.EXE at EG
  p98root   the PC-98 CIV.EXE's root at segment 0000, p98ovl01.. its overlays (segment 1E00)
"""
import argparse
import hashlib
import io
import os
import struct
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(os.path.dirname(HERE), "gen", "dos")]
import dosexe       # noqa: E402
import x86_16       # noqa: E402

sys.path.insert(1, os.path.join(os.path.dirname(HERE), "gen"))
import gamedata     # noqa: E402

MG, EG = 0xC000, 0xC800         # above the root, its DGROUP and the glue's stack
HASHES = {
    "CIV.EXE": "22de2748e3089793644c7e501e2a95b553010ddec34a7ff42f4395cf779c9c2a",
    "MGRAPHIC.EXE": "bf8907e955ed52d4a629945756010cedd0b00174e06d370b87e0edd6e92471c6",
    "EGRAPHIC.EXE": "fd129cbd3c7db0fdc1b80762d797eaa8029374040a4ad05cabb1bfac04e1f15c",
}
WIN_CIV = "a66ec64020f10adb81613964f3d08a11ea278b6a5a060c8e49d1ea1fd3ba1788"     # recomp.py's
PC98_CIV = "77542180e6c96c9aeece53c64360089395a250d6f4ab82c0efd3a5eaaf22dff7"


class NoEdition(Exception):
    pass


class Files:
    """the files of a folder (searched below it too) or a ZIP, by upper-case name"""

    def __init__(self, path):
        self.get = {}
        if os.path.isdir(path):
            for d, _, names in os.walk(path):
                for n in names:
                    self.get.setdefault(n.upper(), lambda p=os.path.join(d, n): open(p, "rb").read())
        elif zipfile.is_zipfile(path):
            z = zipfile.ZipFile(path)
            for n in z.namelist():
                self.get.setdefault(os.path.basename(n).upper(), lambda n=n: z.read(n))

    def pc98_civ(self):
        """the PC-98 edition's CIV.EXE, as a file or on one of the FDI disk images"""
        for n in sorted(self.get):
            data = self.get[n]() if n == "CIV.EXE" or n.endswith(".FDI") else b""
            if n.endswith(".FDI"):
                data = gamedata.fdi_root_file(data, "CIV.EXE") or b""
            if hashlib.sha256(data).hexdigest() == PC98_CIV:
                return data
        raise NoEdition("no PC-98 CIV.EXE of the supported release (SHA-256 %s), nor a disk image holding it" % PC98_CIV)

    def read(self, name):
        if name not in self.get:
            raise NoEdition("%s is not there" % name)
        data = self.get[name]()
        want = HASHES.get(name)
        if want and hashlib.sha256(data).hexdigest() != want:
            raise NoEdition("%s is another release (the supported one's SHA-256 is %s)" % (name, want))
        return data


def based(data, relocs, base):
    """a load module's bytes as loaded at segment base"""
    b = bytearray(data)
    for s, o in relocs:
        v, = struct.unpack_from("<H", b, s * 16 + o)
        struct.pack_into("<H", b, s * 16 + o, (v + base) & 0xFFFF)
    return bytes(b)


class Images:
    def __init__(self, dos):
        civ = dos.read("CIV.EXE")
        root, rel, _ = dosexe.exepack_unpack(civ)
        self.at = {"root": (0, root)}
        h = dosexe.parse_mz(civ)
        for o in dosexe.overlays(civ, h["image_end"]):
            segs = {s for s, _ in o["relocations"]}
            if len(segs) > 1:
                raise NoEdition("overlay %d: relocations in several segments" % o["index"])
            # an overlay's relocated words already hold the root's segments (the root is at 0000)
            self.at["ovl%02d" % o["index"]] = (segs.pop() if segs else 0, dosexe.load_module(civ, o))
        for name, file, base in (("mgraphic", "MGRAPHIC.EXE", MG), ("egraphic", "EGRAPHIC.EXE", EG)):
            raw = dos.read(file)
            h = dosexe.parse_mz(raw)
            self.at[name] = (base, based(dosexe.load_module(raw, h), h["relocations"], base))

    def key(self, a):
        """(image, seg, off) -> (segment in the machine, off)"""
        image, seg, off = a
        base = self.at[image][0]
        return ((seg + base) & 0xFFFF, off)

    def reader(self, image):
        base, data = self.at[image]

        def read(seg, off, n):
            lin = ((seg - base) & 0xFFFF) * 16 + off
            return data[lin:lin + n]
        return read


class Images98(Images):
    """the PC-98 program, which is not packed"""

    def __init__(self, files):
        civ = files.pc98_civ()
        h = dosexe.parse_mz(civ)
        self.at = {"p98root": (0, dosexe.load_module(civ, h))}
        for o in dosexe.overlays(civ, h["image_end"]):
            segs = {s for s, _ in o["relocations"]}
            if len(segs) > 1:
                raise NoEdition("PC-98 overlay %d: relocations in several segments" % o["index"])
            self.at["p98ovl%02d" % o["index"]] = (segs.pop() if segs else 0, dosexe.load_module(civ, o))


class ImagesWin:
    """civ.exe (Win16): the one image "win" with the listings' selectors, 1000h + 8 * (segment - 1).  The data selectors
    that the code loads become the numbers of the specification's TILES; huge pointers step by 1 from one 64 KB tile to the
    next (KERNEL's __AHINCR 1, __AHSHIFT 0); an imported function is the far address WINAPI[module]:ordinal."""
    WINAPI = {"KERNEL": 0xF001, "USER": 0xF002, "GDI": 0xF003}
    OFFSETS = {("KERNEL", 114): 1, ("KERNEL", 113): 0}

    def __init__(self, path):
        from civdis.ne import NEFile, selector
        if os.path.isdir(path):
            path = next((os.path.join(path, n) for n in sorted(os.listdir(path)) if n.upper() == "CIV.EXE"), path)
        if not os.path.isfile(path):
            raise NoEdition("no civ.exe at %s" % path)
        if hashlib.sha256(open(path, "rb").read()).hexdigest() != WIN_CIV:
            raise NoEdition("civ.exe is another release (the supported one's SHA-256 is %s)" % WIN_CIV)
        self.ne, self.selector, self.tiles, self.done = NEFile(path), selector, {}, {}

    def key(self, a):
        return a[1:3]

    def segment(self, seg):
        k = (seg, tuple(sorted(self.tiles.items())))
        if k not in self.done:
            s = self.ne.segments[(seg - 0x1000) // 8 + 1]
            b = bytearray(s.data)
            for r in s.relocs:
                for at in r.locations:
                    if r.kind == "ordinal" and r.srctype == 3:
                        struct.pack_into("<HH", b, at, r.ordinal, self.WINAPI.get(r.module, 0xF00F))
                    elif r.kind == "ordinal":
                        struct.pack_into("<H", b, at, self.OFFSETS.get((r.module, r.ordinal), 0))
                    elif r.kind == "internal":
                        add = struct.unpack_from("<H", b, at)[0] if r.additive else 0
                        to = self.selector(r.target_seg)
                        if r.srctype == 2:
                            struct.pack_into("<H", b, at, (self.tiles.get(to, to) + add) & 0xFFFF)
                        elif r.srctype == 3:
                            struct.pack_into("<HH", b, at, (r.target_off + add) & 0xFFFF, to)
                        else:
                            struct.pack_into("<H", b, at, (r.target_off + add) & 0xFFFF)
            self.done[k] = bytes(b)
        return self.done[k]

    def reader(self, image):
        return lambda seg, off, n: self.segment(seg)[off:off + n]


def edition_of(image):
    if image == "win":
        return "win"
    return "pc98" if image.startswith("p98") else "dos"


def machine(editions, spec):
    """editions: {"dos": Images or None, "pc98": ...}"""
    out = []
    for name, image, seg, off, n in spec.get("DATA", ()):
        images = editions[edition_of(image)]
        if images is None:
            continue
        s, o = images.key((image, seg, off))
        b = images.reader(image)(s, o, n)
        if len(b) != n:
            raise NoEdition("%s: %d bytes at %04X:%04X are not in the file" % (name, n, seg, off))
        rows = ["    " + ", ".join("%d" % v for v in b[k:k + 24]) for k in range(0, n, 24)]
        out.append("static const uint8_t %s[%d] = {\n%s\n};\n" % (name, n, ",\n".join(rows)))
    for p in spec.get("PROGRAMS", ()):
        images = editions[edition_of(p["entries"][0][0])]
        if images is None:
            continue
        k = images.key
        kinds = {a[0] for a in p["entries"]}
        if len(kinds) != 1:
            raise SystemExit(p["name"] + ": entries in several images")
        prog = x86_16.Program(
            p["name"], images.reader(kinds.pop()), [k(a) for a in p["entries"]],
            probes={k(a): 1 for a in p.get("probes", ())},
            tables={k(a): v for a, v in p.get("tables", {}).items()},
            stops=[k(a) for a in p.get("stops", ())], patched=[k(a) for a in p.get("patched", ())],
            plots=[k(a) for a in p.get("plots", ())])
        text = prog.emit()
        allowed = {k(a) for a in p.get("hooks", ())}
        if p.get("hooks") is not None and set(prog.called) - allowed:
            raise SystemExit("%s: calls that the specification does not name: %s" % (
                p["name"], ", ".join(x86_16.name(a) for a in sorted(set(prog.called) - allowed))))
        out.append("static " + text)
    return "\n".join(out)


def constants(editions, spec):
    """#define lines of IMM: numbers the program has in its instructions, read from the builder's copy.  An edition that
    is not there gives 0 (the glue uses none of them then)."""
    out = []
    for name, want in spec.get("IMM", {}).items():
        image, seg, off = want[:3]
        which = want[3] if len(want) > 3 else "imm"
        images = editions[edition_of(image)]
        v = 0
        if images is not None:
            s, o = images.key((image, seg, off))
            code = images.reader(image)(s, o, 16)
            i = next(x86_16.decoder().disasm(code, o), None)
            vals = [] if i is None else [
                x.imm if which == "imm" else x.mem.disp for x in i.operands
                if x.type == (x86_16.X.X86_OP_IMM if which == "imm" else x86_16.X.X86_OP_MEM)]
            if len(vals) != 1:
                raise SystemExit("IMM %s: no single %s in the instruction at %s %04X:%04X" % (name, which, image, seg, off))
            v = vals[0] & 0xFFFF
            v -= 0x10000 if v & 0x8000 else 0
        out.append("#define %s (%d)\n" % (name, v))
    return "".join(out)


def load_spec(path):
    ns = {"MG": MG, "EG": EG}
    exec(compile(open(path, encoding="utf-8").read(), path, "exec"), ns)
    return ns


def make(name, editions, port, why):
    """the text of present/dos/NAME.c; editions: {"dos": Images or None, "pc98": ...}, why: what is missing"""
    spec = load_spec(os.path.join(HERE, "editions", name + ".spec.py"))
    glue = open(os.path.join(HERE, "editions", name + ".glue.c"), encoding="utf-8").read()
    mark = "/*@RECOMP*/\n"
    if glue.count(mark) != 1:
        raise SystemExit(name + ".glue.c: no single " + mark.strip())
    if editions.get("win") is not None:
        editions["win"].tiles = spec.get("TILES", {})
    gone = [e for e in spec["NEEDS"] if editions[e] is None]
    have = len(gone) < len(spec["NEEDS"])
    head = "/* made by recomp/editions16.py from recomp/editions/%s.glue.c%s%s: do not edit, do not publish */\n" % (
        name, " and the builder's own program" if have else "",
        "".join(" without the %s edition (%s)" % (e, why[e]) for e in gone))
    if not have:
        head += "#define CIV_NO_EDITION 1\n"
    if len(spec["NEEDS"]) > 1:
        head += "".join("#define CIV_NO_%s 1\n" % e.upper() for e in gone)
    return head + glue.replace(mark, constants(editions, spec) + (machine(editions, spec) if have else ""))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    port = os.path.dirname(HERE)
    ap.add_argument("--dos", default=os.path.join(port, "build", "dosdata"))
    ap.add_argument("--pc98", default=os.path.join(port, "build", "pc98src"))
    ap.add_argument("--win", default=os.path.join(port, "build", "gamedata", "civ.exe"))
    ap.add_argument("--port", default=port)
    ap.add_argument("--only", action="append")
    a = ap.parse_args(argv)
    editions, why = {}, {}
    for key, kind, path in (("dos", Images, a.dos), ("pc98", Images98, a.pc98)):
        try:
            editions[key] = kind(Files(path))
        except (NoEdition, dosexe.DosExeError, OSError) as e:
            editions[key], why[key] = None, str(e)
    try:
        editions["win"] = ImagesWin(a.win)
    except (NoEdition, OSError, ValueError) as e:
        editions["win"], why["win"] = None, str(e)
    names = sorted(f[:-8] for f in os.listdir(os.path.join(HERE, "editions")) if f.endswith(".spec.py"))
    for n in names:
        if a.only and n not in a.only:
            continue
        text = make(n, editions, a.port, why)
        where = load_spec(os.path.join(HERE, "editions", n + ".spec.py")).get("DEST", "dos")
        path = os.path.join(a.port, "present", where, n + ".c")
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
        if old is not None and "made by recomp/editions16.py" not in old[:200]:
            raise SystemExit("%s was not made by this script; it is left as it is" % path)
        if old != text:
            with io.open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
    print("EDITIONS16_OK %s" % (" ".join(k for k in editions if editions[k]) or "no edition"))
    for k in why:
        print("  without the %s edition: %s" % (k, why[k]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
