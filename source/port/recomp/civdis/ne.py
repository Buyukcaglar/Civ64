"""Independent Win16 NE (New Executable) parser used by the Claude cross-check.

Reads only; never writes to the input file.  Produces plain Python objects that
the disassembler and renderers consume.  Address convention: segment N (1-based)
is given the Ghidra-compatible selector 0x1000 + 8*(N-1) so that addresses such
as 1008:0000 can be compared with the main project's Ghidra-derived notes.
"""
from __future__ import annotations

import os
import re
import struct
import xml.etree.ElementTree as ET
from dataclasses import dataclass, field

SEG_DATA = 0x0001
SEG_ITERATED = 0x0008
SEG_MOVABLE = 0x0010
SEG_PRELOAD = 0x0040
SEG_RELOCINFO = 0x0100
SEG_DISCARD = 0x1000

SRC_NAMES = {0: "LOBYTE", 2: "SEGMENT", 3: "FAR_ADDR", 5: "OFFSET", 11: "PTR48", 13: "OFFSET32"}
SRC_SIZE = {0: 1, 2: 2, 3: 4, 5: 2, 11: 6, 13: 4}
OSFIXUP_NAMES = {
    1: "FIARQQ/FJARQQ", 2: "FISRQQ/FJSRQQ", 3: "FICRQQ/FJCRQQ",
    4: "FIERQQ", 5: "FIDRQQ", 6: "FIWRQQ",
}

RT_NAMES = {
    1: "CURSOR", 2: "BITMAP", 3: "ICON", 4: "MENU", 5: "DIALOG", 6: "STRING",
    7: "FONTDIR", 8: "FONT", 9: "ACCELERATOR", 10: "RCDATA", 12: "GROUP_CURSOR",
    14: "GROUP_ICON", 15: "NAMETABLE",
}


def selector(segno: int) -> int:
    return 0x1000 + 8 * (segno - 1)


def fmt_addr(segno: int, off: int) -> str:
    return f"{selector(segno):04X}:{off:04X}"


@dataclass
class Segment:
    number: int
    file_offset: int
    length: int
    flags: int
    min_alloc: int
    data: bytes = b""
    relocs: list = field(default_factory=list)

    @property
    def is_code(self) -> bool:
        return not (self.flags & SEG_DATA)

    @property
    def sel(self) -> int:
        return selector(self.number)

    def flag_text(self) -> str:
        parts = ["DATA" if self.flags & SEG_DATA else "CODE"]
        for bit, name in ((SEG_ITERATED, "ITERATED"), (SEG_MOVABLE, "MOVABLE"),
                          (SEG_PRELOAD, "PRELOAD"), (SEG_RELOCINFO, "RELOC"),
                          (SEG_DISCARD, "DISCARDABLE")):
            if self.flags & bit:
                parts.append(name)
        if self.flags & 0x0080:
            parts.append("READONLY" if self.flags & SEG_DATA else "EXECONLY")
        parts.append(f"DPL{(self.flags >> 10) & 3}")
        return "|".join(parts)


@dataclass
class Reloc:
    """One relocation *record* plus every location it patches (chain-expanded)."""
    seg: int
    record_offset: int
    srctype: int
    flags: int
    target1: int
    target2: int
    locations: list = field(default_factory=list)
    # resolved target
    kind: str = ""            # internal | ordinal | name | osfixup
    target_seg: int = 0
    target_off: int = 0
    module: str = ""
    ordinal: int = 0
    import_name: str = ""

    @property
    def additive(self) -> bool:
        return bool(self.flags & 4)

    @property
    def size(self) -> int:
        return SRC_SIZE.get(self.srctype, 2)


@dataclass
class Entry:
    ordinal: int
    seg: int
    off: int
    flags: int
    movable: bool
    name: str = ""


@dataclass
class Resource:
    type_id: object
    name_id: object
    file_offset: int
    length: int
    flags: int


class NEFile:
    def __init__(self, path: str):
        self.path = path
        with open(path, "rb") as fh:
            self.raw = fh.read()
        d = self.raw
        if d[:2] != b"MZ":
            raise ValueError("not an MZ executable")
        self.ne = struct.unpack_from("<H", d, 0x3C)[0]
        ne = self.ne
        if d[ne:ne + 2] != b"NE":
            raise ValueError("not an NE executable")
        f = struct.unpack_from("<2sBBHHIHHHHHHHHHHHHHHHHIHHHBBHHHH", d, ne)
        (_, self.linker_ver, self.linker_rev, self.entry_off, self.entry_len, self.crc,
         self.flags, self.autodata, self.heap, self.stack, self.ip, self.cs, self.sp,
         self.ss, self.nseg, self.nmod, self.nonres_len, self.segtab, self.restab,
         self.resnametab, self.modreftab, self.impnametab, self.nonres_off,
         self.movable_entries, self.align, self.nres_segs, self.target_os, self.flags2,
         self.gangload_off, self.gangload_len, self.min_swap, self.expected_ver) = f
        self.shift = 1 << (self.align or 9)
        self._parse_modules()
        self._parse_segments()
        self._parse_entries()
        self._parse_names()
        self._parse_relocs()
        self._parse_resources()

    # ------------------------------------------------------------------ helpers
    def u8(self, o):
        return self.raw[o]

    def u16(self, o):
        return struct.unpack_from("<H", self.raw, o)[0]

    def pstr(self, o):
        n = self.raw[o]
        return self.raw[o + 1:o + 1 + n].decode("latin-1")

    # ------------------------------------------------------------------ tables
    def _parse_modules(self):
        ne = self.ne
        self.modules = []
        for i in range(self.nmod):
            o = self.u16(ne + self.modreftab + 2 * i)
            self.modules.append(self.pstr(ne + self.impnametab + o))

    def _parse_segments(self):
        self.segments = {}
        base = self.ne + self.segtab
        for i in range(self.nseg):
            off, ln, fl, mn = struct.unpack_from("<HHHH", self.raw, base + 8 * i)
            fo = off * self.shift
            length = ln or (0x10000 if off else 0)
            seg = Segment(i + 1, fo, length, fl, mn or 0x10000)
            if off:
                seg.data = self.raw[fo:fo + length]
                if fl & SEG_ITERATED:
                    raise NotImplementedError("iterated segments not supported")
            self.segments[i + 1] = seg

    def _parse_entries(self):
        self.entries = {}
        p = self.ne + self.entry_off
        end = p + self.entry_len
        ordinal = 1
        while p < end:
            count = self.raw[p]
            if count == 0:
                break
            ind = self.raw[p + 1]
            p += 2
            for _ in range(count):
                if ind == 0:
                    ordinal += 1
                    continue
                if ind == 0xFF:
                    fl = self.raw[p]
                    seg = self.raw[p + 3]
                    off = self.u16(p + 4)
                    p += 6
                    mov = True
                else:
                    fl = self.raw[p]
                    seg = ind
                    off = self.u16(p + 1)
                    p += 3
                    mov = False
                self.entries[ordinal] = Entry(ordinal, seg, off, fl, mov)
                ordinal += 1

    def _name_table(self, p):
        out = []
        while self.raw[p]:
            n = self.raw[p]
            s = self.raw[p + 1:p + 1 + n].decode("latin-1")
            o = self.u16(p + 1 + n)
            out.append((o, s))
            p += 3 + n
        return out

    def _parse_names(self):
        self.resident_names = self._name_table(self.ne + self.resnametab)
        self.nonresident_names = self._name_table(self.nonres_off) if self.nonres_off else []
        self.module_name = self.resident_names[0][1] if self.resident_names else ""
        self.description = self.nonresident_names[0][1] if self.nonresident_names else ""
        for o, s in self.resident_names[1:] + self.nonresident_names[1:]:
            if o in self.entries and not self.entries[o].name:
                self.entries[o].name = s

    def _parse_relocs(self):
        self.relocs = []
        self.reloc_at = {}   # (seg, off) -> (Reloc, byte index within patched item)
        for seg in self.segments.values():
            if not (seg.flags & SEG_RELOCINFO) or not seg.data:
                continue
            p = seg.file_offset + seg.length
            n = self.u16(p)
            p += 2
            for k in range(n):
                st, fl, off, t1, t2 = struct.unpack_from("<BBHHH", self.raw, p + 8 * k)
                r = Reloc(seg.number, off, st, fl, t1, t2)
                kind = fl & 3
                if kind == 0:
                    r.kind = "internal"
                    if t1 == 0xFF:
                        e = self.entries.get(t2)
                        r.target_seg, r.target_off = (e.seg, e.off) if e else (0, 0)
                    else:
                        r.target_seg, r.target_off = t1, t2
                elif kind == 1:
                    r.kind = "ordinal"
                    r.module = self.modules[t1 - 1] if 0 < t1 <= len(self.modules) else f"MOD{t1}"
                    r.ordinal = t2
                elif kind == 2:
                    r.kind = "name"
                    r.module = self.modules[t1 - 1] if 0 < t1 <= len(self.modules) else f"MOD{t1}"
                    r.import_name = self.pstr(self.ne + self.impnametab + t2)
                else:
                    r.kind = "osfixup"
                    r.ordinal = t1
                # chain expansion
                locs = []
                if r.additive:
                    locs.append(off)
                else:
                    cur = off
                    seen = set()
                    while cur != 0xFFFF and cur < seg.length and cur not in seen:
                        seen.add(cur)
                        locs.append(cur)
                        if cur + 2 > seg.length:
                            break
                        nxt = struct.unpack_from("<H", seg.data, cur)[0]
                        cur = nxt
                r.locations = locs
                seg.relocs.append(r)
                self.relocs.append(r)
                for loc in locs:
                    for b in range(r.size):
                        self.reloc_at[(seg.number, loc + b)] = (r, b, loc)

    def _parse_resources(self):
        self.resources = []
        if self.restab == self.resnametab:
            return
        base = self.ne + self.restab
        shift = 1 << self.u16(base)
        p = base + 2

        def rname(v):
            if v & 0x8000:
                return v & 0x7FFF
            return self.pstr(base + v)

        while True:
            tid = self.u16(p)
            if tid == 0:
                break
            count = self.u16(p + 2)
            p += 8
            for _ in range(count):
                off, ln, fl, nid, _h, _u = struct.unpack_from("<HHHHHH", self.raw, p)
                p += 12
                self.resources.append(Resource(rname(tid), rname(nid), off * shift, ln * shift, fl))

    # ------------------------------------------------------------------ misc
    def reloc_items(self, segno):
        """Return {loc: Reloc} for every patched location of a segment."""
        out = {}
        for r in self.segments[segno].relocs:
            for loc in r.locations:
                out[loc] = r
        return out


# ---------------------------------------------------------------------------
# Import ordinal names.  Two independent sources: Ghidra's win16 .exports files
# (upper-case names + PURGE byte counts) and the NE export tables of otvdm's
# 16-bit reimplementations (mixed-case names).  Mixed case preferred.
# ---------------------------------------------------------------------------

def _ne_exports(path):
    try:
        f = NEFile(path)
    except Exception:
        return {}
    out = {}
    for o, s in f.resident_names[1:] + f.nonresident_names[1:]:
        out.setdefault(o, s)
    return out


def load_import_names(root):
    ghidra_dir = os.path.join(root, "tools", "ghidra_12.1.3_PUBLIC", "Ghidra", "Features",
                              "Base", "data", "symbols", "win16")
    otvdm_dir = os.path.join(root, "tools", "otvdm-v0.9.0", "dll")
    files = {
        "KERNEL": ("krnl386.exports", "krnl386.exe16"),
        "USER": ("user.exports", "user.exe16"),
        "GDI": ("gdi.exports", "gdi.exe16"),
        "WIN87EM": ("win87em.exports", "win87em.dll16"),
        "MMSYSTEM": ("mmsystem.exports", "mmsystem.dll16"),
        "COMMDLG": ("commdlg.exports", "commdlg.dll16"),
    }
    names = {}
    for mod, (gx, ov) in files.items():
        tab = {}
        gp = os.path.join(ghidra_dir, gx)
        if os.path.exists(gp):
            for e in ET.parse(gp).getroot():
                o = int(e.get("ORDINAL"))
                tab[o] = {"upper": e.get("NAME"), "purge": int(e.get("PURGE") or -1)}
        if mod == "KERNEL":
            gp2 = os.path.join(ghidra_dir, "kernel.exports")
            if os.path.exists(gp2):
                for e in ET.parse(gp2).getroot():
                    o = int(e.get("ORDINAL"))
                    tab.setdefault(o, {"upper": e.get("NAME"), "purge": int(e.get("PURGE") or -1)})
        op = os.path.join(otvdm_dir, ov)
        for o, s in _ne_exports(op).items():
            tab.setdefault(o, {"upper": s.upper(), "purge": -1})
            tab[o]["mixed"] = s
        names[mod] = tab
    return names


def import_label(names, module, ordinal):
    t = names.get(module, {}).get(ordinal)
    if not t:
        return f"{module}.ord{ordinal}"
    nm = t.get("mixed") or t.get("upper")
    if nm and t.get("upper") and nm.upper() != t["upper"].upper():
        nm = t["upper"]
    return f"{module}.{nm}"
