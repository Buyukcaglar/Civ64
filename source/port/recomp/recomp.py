#!/usr/bin/env python3
"""recomp.py - makes the game core of civ64 from your own copy of civ.exe (static recompilation).

civ64's source code does not contain the program of Sid Meier's Civilization for Windows.  This script
reads your civ.exe (the 1992 Windows 3.1 release, checked by its SHA-256), decodes the machine code of
the game's functions and writes portable C that does what each instruction does, on the emulated 16-bit
memory, stack and registers of platform/w16/vm.h.  The output goes to core/recomp_SSSS.c, one file per
code segment; it is derived from your copy of the game: do not publish it.

    python recomp.py --exe <path to civ.exe> [--out <folder>]

What it reads besides civ.exe (all of it civ64's own):
  ../core/gen/civ_core.h, civ_api.h, civ_frames.c, ../rt/rt_api.h
                  the interface: address, name, parameters and stack frame of each function
  sites.txt       addresses at which the program reports its position (VM_SITE: the host's idle
                  detection and the test harness count them)
  patches.py      civ64's few deliberate changes to the game's code, by address

Each function keeps the calling model of DESIGN.md 3.4: the caller has pushed the argument words on the
emulated stack; the C parameters repeat them; `ra` is the original return address.  A function reads its
arguments and locals from the emulated stack, as the original does.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import shutil
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

try:
    import capstone
except ImportError:
    sys.exit("recomp.py: the Python package capstone is missing: python -m pip install capstone")
from capstone import x86_const as X                      # noqa: E402
from civdis.ne import NEFile, selector                   # noqa: E402
from civdis.disasm import Model                          # noqa: E402

EXE_SHA256 = "a66ec64020f10adb81613964f3d08a11ea278b6a5a060c8e49d1ea1fd3ba1788"
EXE_SIZE = 832512
PORT = os.path.dirname(HERE)
SS = 0x1420                       # DGROUP: the stack's segment


class Unsupported(Exception):
    pass


# ---- the interface headers -------------------------------------------------------------------------
class Proto:
    __slots__ = ("addr", "name", "ret", "params", "far", "pascal", "regargs", "cname")
    # params: (C type, name, bytes, scalar) in declaration order


SIZES = {"int8_t": 2, "uint8_t": 2, "int16_t": 2, "uint16_t": 2, "int32_t": 4, "uint32_t": 4, "vptr_t": 4,
         "double": 8}


def parse_params(text):
    out = []
    for m in re.finditer(r"/\*\s*\w+: (\d+)-byte structure by value[^*]*\*/|([a-z0-9_]+_t|double)\s+(\w+)", text):
        if m[1]:
            out.append((None, None, int(m[1]), False))
        elif m[3] != "ra":
            out.append((m[2], m[3], SIZES[m[2]], True))
    return out


def read_protos(path, prefix=""):
    protos = {}
    pat = re.compile(r"^(\w+) (\w+)\((.*)\);\s*/\* ([0-9A-F]{4}):([0-9A-F]{4}) (far|near) (cdecl|pascal)(.*)\*/\s*$")
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            m = pat.match(line)
            if not m:
                continue
            p = Proto()
            p.addr = (int(m[4], 16) << 16) | int(m[5], 16)
            p.cname = m[2]
            p.name = m[2][len(prefix):]
            p.ret = m[1]
            p.params = parse_params(m[3])
            p.far = m[6] == "far"
            p.pascal = m[7] == "pascal"
            p.regargs = "register" in m[8] or "CX = byte count" in m[8]
            protos[p.addr] = p
    return protos


def read_api(path):
    apis = {}
    pat = re.compile(r"^(\w+) (API_\w+)\((.*)\);\s*/\* (\w+)\.(\d+), (\d+) argument bytes")
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            m = pat.match(line)
            if m:
                p = Proto()
                p.addr = 0
                p.cname = p.name = m[2]
                p.ret = m[1]
                p.params = parse_params(m[3])
                p.far = p.pascal = True
                p.regargs = False
                if sum(q[2] for q in p.params) != int(m[6]):
                    raise SystemExit(f"recomp.py: argument bytes of {m[2]}")
                apis[(m[4], int(m[5]))] = p
    return apis


class Frame:
    __slots__ = ("name", "kind", "far", "push_ds", "regs", "locals", "popcx", "popbytes")


def read_frames(path):
    frames = {}
    pat = re.compile(r'FrameDesc (FR_\w+) = \{0x(\w+)u, "[^"]*", (\d+)u, (\d+)u, (FR_\w+), (\d)u, (\d)u, (\d)u, '
                     r'\{([^}]*)\}, 0x(\w+)u, (\d)u\}')
    with open(path, encoding="utf-8") as fh:
        for m in pat.finditer(fh.read()):
            f = Frame()
            f.name = m[1]
            f.kind = m[5]
            f.popbytes = int(m[4])
            f.far = m[6] == "1"
            f.push_ds = m[7] == "1"
            f.regs = [r.strip()[4:].lower() for r in m[9].split(",")][:int(m[8])]
            f.locals = int(m[10], 16)
            f.popcx = m[11] == "1"
            frames[int(m[2], 16)] = f
    return frames


# ---- the program image with its relocations applied ---------------------------------------------------
# (module, ordinal, relocation source type) -> word: __AHINCR, __AHSHIFT; __fpMath's address (never called through)
IMPORT_OFFSETS = {("KERNEL", 114, 5): 8, ("KERNEL", 113, 5): 3, ("WIN87EM", 1, 5): 1, ("WIN87EM", 1, 2): 0xFFF8}


def relocated_code(ne, seg):
    """The segment's bytes as the loader leaves them; API calls in `api`: offset of the far pointer -> (module, ordinal)"""
    data = bytearray(ne.segments[seg].data)
    api = {}
    for r in ne.segments[seg].relocs:
        for loc in r.locations:
            if r.kind == "osfixup":
                continue                                      # x87 instructions stand in the file as such
            if r.kind == "ordinal":
                if r.srctype == 3:
                    api[loc] = (r.module, r.ordinal)
                    data[loc:loc + 4] = b"\0\0\0\0"
                    continue
                v = IMPORT_OFFSETS.get((r.module, r.ordinal, r.srctype))
                if v is None:
                    raise Unsupported(f"import {r.module}.{r.ordinal} type {r.srctype} at {selector(seg):04X}:{loc:04X}")
                struct.pack_into("<H", data, loc, v)
                continue
            if r.kind != "internal":
                raise Unsupported(f"relocation {r.kind}")
            add = struct.unpack_from("<H", data, loc)[0] if r.additive else 0
            if r.srctype == 2:
                struct.pack_into("<H", data, loc, (selector(r.target_seg) + add) & 0xFFFF)
            elif r.srctype == 3:
                struct.pack_into("<HH", data, loc, (r.target_off + add) & 0xFFFF, selector(r.target_seg))
            elif r.srctype == 5:
                struct.pack_into("<H", data, loc, (r.target_off + add) & 0xFFFF)
            else:
                raise Unsupported(f"relocation source type {r.srctype}")
    return bytes(data), api


# ---- registers -------------------------------------------------------------------------------------
R32 = {X.X86_REG_EAX: "eax", X.X86_REG_EBX: "ebx", X.X86_REG_ECX: "ecx", X.X86_REG_EDX: "edx"}
R16 = {X.X86_REG_AX: "eax", X.X86_REG_BX: "ebx", X.X86_REG_CX: "ecx", X.X86_REG_DX: "edx"}
RL = {X.X86_REG_AL: "eax", X.X86_REG_BL: "ebx", X.X86_REG_CL: "ecx", X.X86_REG_DL: "edx"}
RH = {X.X86_REG_AH: "eax", X.X86_REG_BH: "ebx", X.X86_REG_CH: "ecx", X.X86_REG_DH: "edx"}
RW = {X.X86_REG_SI: "si", X.X86_REG_DI: "di"}
SREG = {X.X86_REG_ES: "es", X.X86_REG_DS: "ds"}
SHORT = {"eax": "ax", "ebx": "bx", "ecx": "cx", "edx": "dx"}

JCC = {   # flags read, generic condition, condition after cmp a,b (None: use the flags), after a result r
    "je": ("z", "zf", "a == b", "r == 0u"), "jne": ("z", "!zf", "a != b", "r != 0u"),
    "jl": ("so", "sf != of", "S(a) < S(b)", "S(r) < 0"), "jge": ("so", "sf == of", "S(a) >= S(b)", "S(r) >= 0"),
    "jle": ("zso", "zf || sf != of", "S(a) <= S(b)", "S(r) <= 0"),
    "jg": ("zso", "!zf && sf == of", "S(a) > S(b)", "S(r) > 0"),
    "jb": ("c", "cf", "a < b", None), "jae": ("c", "!cf", "a >= b", None),
    "jbe": ("cz", "cf || zf", "a <= b", "r == 0u"), "ja": ("cz", "!cf && !zf", "a > b", "r != 0u"),
    "js": ("s", "sf", None, "S(r) < 0"), "jns": ("s", "!sf", None, "S(r) >= 0"),
    "jo": ("o", "of", None, None), "jno": ("o", "!of", None, None),
}
LOGIC = ("and", "or", "xor", "test")
WRITES = {"add": "czso", "adc": "czso", "sub": "czso", "sbb": "czso", "cmp": "czso", "neg": "czso", "and": "czso",
          "or": "czso", "xor": "czso", "test": "czso", "inc": "zso", "dec": "zso", "shl": "czso", "shr": "czso",
          "sar": "czso", "shld": "czso", "imul": "czso", "mul": "czso", "idiv": "czso", "div": "czso"}
READS = {"adc": "c", "sbb": "c"}
UT = {8: "uint8_t", 16: "uint16_t", 32: "uint32_t"}
ST = {8: "vm_s8", 16: "vm_s16", 32: "vm_s32"}


class Ins:
    __slots__ = ("off", "size", "mn", "ops", "cs", "target", "api", "far", "jt", "kind", "live", "fuse", "rep")


class Lifter:
    def __init__(self, exe):
        self.ne = NEFile(exe)
        self.model = Model(self.ne)
        self.model.run()
        self.core = read_protos(os.path.join(PORT, "core", "gen", "civ_core.h"))
        self.rt = read_protos(os.path.join(PORT, "rt", "rt_api.h"), "rt_")
        self.api = read_api(os.path.join(PORT, "core", "gen", "civ_api.h"))
        self.frames = read_frames(os.path.join(PORT, "core", "gen", "civ_frames.c"))
        with open(os.path.join(HERE, "sites.txt"), encoding="ascii") as fh:
            self.sites = {(int(a[:4], 16) << 16) | int(a[5:9], 16) for a in fh if a[:1] not in "#\n"}
        import patches
        self.patches = {(int(a[:4], 16) << 16) | int(a[5:], 16): c for a, c in patches.BEFORE.items()}
        self.patch_decl = {(int(a[:4], 16) << 16) | int(a[5:], 16): c for a, c in patches.LOCALS.items()}
        self.patch_seen = set()
        self.patch_includes = patches.INCLUDES
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
        self.md.detail = True
        self.images = {}

    def image(self, seg):
        if seg not in self.images:
            self.images[seg] = relocated_code(self.ne, seg)
        return self.images[seg]

    # ---- decoding ------------------------------------------------------------------------------------
    def decode(self, seg, fn):
        code, apis = self.image(seg)
        out = {}
        for off in sorted(fn.blocks):
            src = self.model.insns[seg][off]
            c = next(self.md.disasm(code[off:off + 16], off, 1), None)
            if c is None or c.size != src.size:
                raise Unsupported(f"decoding at {off:04X}")
            i = Ins()
            i.off, i.size, i.cs = off, c.size, c
            i.mn = c.mnemonic
            i.rep = None
            if " " in i.mn:
                i.rep, i.mn = i.mn.split()
            if code[off + c.size - 1] in (0x98, 0x99) and c.size <= 2 and code[off] in (0x66, 0x98, 0x99):
                # capstone names the 16-bit forms like the 32-bit ones: the operand size prefix decides
                wide = code[off] == 0x66
                i.mn = {0x98: ("cbw", "cwde"), 0x99: ("cwd", "cdq")}[code[off + c.size - 1]][wide]
            i.ops = list(c.operands)
            i.target = i.api = i.far = None
            i.jt = src.jt
            i.kind = ""
            i.live, i.fuse = "", None
            if i.mn == "lcall" and code[off] == 0x9A:
                i.kind = "callf"
                if off + 1 in apis:
                    i.api = apis[off + 1]
                else:
                    o, s = struct.unpack_from("<HH", code, off + 1)
                    i.far = (s << 16) | o
            elif i.mn in ("ljmp", "jmp") and code[off] == 0xEA:
                i.kind = "jmpf"
                o, s = struct.unpack_from("<HH", code, off + 1)
                i.far = (s << 16) | o
            elif i.mn == "lcall":
                i.kind = "callf_ind"
            elif i.mn == "call":
                i.kind = "calln" if i.ops[0].type == X.X86_OP_IMM else "calln_ind"
                if i.kind == "calln_ind" and seg != 1:
                    raise Unsupported("near indirect call")
            if i.kind == "calln":
                i.far = (selector(seg) << 16) | (i.ops[0].imm & 0xFFFF)
            elif i.mn == "jmp" and not i.kind:
                if i.ops[0].type == X.X86_OP_IMM:
                    i.kind, i.target = "jmp", i.ops[0].imm & 0xFFFF
                else:
                    i.kind = "jmp_ind"
                    if not i.jt and seg != 1:
                        raise Unsupported(f"indirect jump without a table at {off:04X}")
            elif i.mn in JCC or i.mn in ("loop", "jcxz"):
                i.kind, i.target = "jcc", i.ops[0].imm & 0xFFFF
            elif i.mn in ("retf", "ret"):
                i.kind = "ret"
            out[off] = i
        return out

    # ---- one function ----------------------------------------------------------------------------------
    def function(self, addr):
        seg = ((addr >> 16) - 0x1000) // 8 + 1
        fn = self.model.functions.get((seg, addr & 0xFFFF))
        if fn is None:
            raise Unsupported("not found in the program")
        return FnLifter(self, seg, addr, self.decode(seg, fn)).run()


class FnLifter:
    def __init__(self, lf, seg, addr, ins):
        self.lf, self.seg, self.addr, self.ins = lf, seg, addr, ins
        self.sel = addr >> 16
        self.p = lf.core[addr]
        self.fr = lf.frames[addr]
        self.order = sorted(ins)
        self.used = set()          # registers with a C variable
        self.flags = set()
        self.fpu = False
        self.cstab = None

    def fail(self, i, why):
        raise Unsupported(f"{self.sel:04X}:{i.off:04X} {i.cs.mnemonic} {i.cs.op_str}: {why}")

    # ---- operands ------------------------------------------------------------------------------------
    def reg(self, r, i):
        """(C read expression, width)"""
        if r in R32:
            self.used.add(R32[r])
            return R32[r], 32
        if r in R16:
            self.used.add(R16[r])
            return f"(uint16_t){R16[r]}", 16
        if r in RL:
            self.used.add(RL[r])
            return f"(uint8_t){RL[r]}", 8
        if r in RH:
            self.used.add(RH[r])
            return f"(uint8_t)({RH[r]} >> 8)", 8
        if r in RW:
            self.used.add(RW[r])
            return RW[r], 16
        if r in SREG:
            self.used.add(SREG[r])
            return SREG[r], 16
        if r == X.X86_REG_SS:
            return f"0x{SS:X}u", 16
        if r == X.X86_REG_CS:
            return f"0x{self.sel:X}u", 16
        if r == X.X86_REG_BP:
            return "bp", 16
        if r == X.X86_REG_SP:
            return "cpu.sp", 16
        self.fail(i, "register")

    def setreg(self, r, v, i):
        if r in R32:
            self.used.add(R32[r])
            return f"{R32[r]} = {v};"
        if r in R16:
            self.used.add(R16[r])
            return f"SET16({R16[r]}, {v});"
        if r in RL:
            self.used.add(RL[r])
            return f"SETL({RL[r]}, {v});"
        if r in RH:
            self.used.add(RH[r])
            return f"SETH({RH[r]}, {v});"
        if r in RW:
            self.used.add(RW[r])
            return f"{RW[r]} = (uint16_t)({v});"
        if r in SREG:
            self.used.add(SREG[r])
            return f"{SREG[r]} = (uint16_t)({v});"
        self.fail(i, "write of this register")

    def ea(self, op, i):
        m = op.mem
        parts = []
        for r in (m.base, m.index):
            if r:
                if r in R32:
                    self.fail(i, "32-bit addressing")
                parts.append(self.reg(r, i)[0].replace("(uint16_t)", "(uint32_t)"))
        d = m.disp & 0xFFFF
        if m.index and m.scale != 1:
            self.fail(i, "scaled index")
        if not parts:
            return f"0x{d:X}u"
        parts[0] = parts[0] if parts[0].startswith("(uint32_t)") else "(uint32_t)" + parts[0]
        if d:
            parts.append(f"0x{d:X}u" if d < 0x8000 else f"0x{0xFFFF0000 | d:X}u")
        return " + ".join(parts)

    def segof(self, op, i):
        m = op.mem
        s = m.segment
        if not s:
            s = X.X86_REG_SS if m.base == X.X86_REG_BP else X.X86_REG_DS
        if s == X.X86_REG_CS:
            return None
        return self.reg(s, i)[0]

    def addr_of(self, op, i, add=0):
        s = self.segof(op, i)
        if s is None:
            self.fail(i, "code segment access")
        e = self.ea(op, i)
        return f"VM_PTR({s}, {e}{f' + {add}u' if add else ''})"

    def width(self, op):
        return op.size * 8

    def rd(self, op, i):
        if op.type == X.X86_OP_REG:
            return self.reg(op.reg, i)[0]
        if op.type == X.X86_OP_IMM:
            w = op.size * 8
            return f"0x{op.imm & ((1 << w) - 1):X}u"
        if op.mem.segment == X.X86_REG_CS:
            if op.size != 2:
                self.fail(i, "code segment read")
            self.cstab = True
            return f"rc_cs16(cstab, cstab_at, sizeof cstab, {self.ea(op, i)})"
        return f"mem_rd{op.size * 8}({self.addr_of(op, i)})"

    def wr(self, op, v, i):
        if op.type == X.X86_OP_REG:
            return self.setreg(op.reg, v, i)
        w = op.size * 8
        return f"mem_wr{w}({self.addr_of(op, i)}, ({UT[w]})({v}));"

    # ---- prolog and epilog ----------------------------------------------------------------------------
    def split_frame(self):
        """offset of the first body instruction, and the offsets that belong to epilogs: {first offset: ret offset}"""
        fr, code = self.fr, self.lf.image(self.seg)[0]
        at = self.addr & 0xFFFF
        if fr.kind == "FR_JUMP":
            return at, {}

        def eat(*pats):
            nonlocal at
            for p in pats:
                b = bytes.fromhex(p)
                if code[at:at + len(b)] == b:
                    at += len(b)
                    return
            raise Unsupported(f"{self.sel:04X}:{at:04X} prolog of {fr.name} ({fr.kind}): {code[at:at + 8].hex()}")

        if fr.kind == "FR_WIN_FAR":
            eat("8cd890", "1e5890", "8cd8")
            eat("45558bec1e8ed8")
        elif fr.kind == "FR_FAR_BP":
            eat("45558bec")
        elif fr.kind == "FR_BP":
            eat("558bec")
        if fr.kind != "FR_WIN_FAR" and fr.push_ds:
            eat("1e")
        if fr.locals:
            n = fr.locals
            eat("83ec%02x" % (n & 0xFF) if n < 0x80 else "81ec%02x%02x" % (n & 0xFF, n >> 8),
                "81ec%02x%02x" % (n & 0xFF, n >> 8))
        for r in fr.regs:
            eat({"si": "56", "di": "57", "ds": "1e"}[r])
        epi = {}
        prev = {}
        for k, o in enumerate(self.order[1:]):
            q = self.ins[self.order[k]]
            if q.off + q.size == o:
                prev[o] = q.off
        for o in self.order:
            if self.ins[o].kind != "ret":
                continue
            want = []
            if fr.kind in ("FR_WIN_FAR", "FR_FAR_BP"):
                want.append("dec bp")
            if fr.kind != "FR_NONE":
                want.append("pop bp")
            if fr.push_ds:
                want.append("pop ds")
            cur = o
            for w in want:
                q = prev.get(cur)
                if q is None or self.text(q) != w:
                    raise Unsupported(f"{self.sel:04X}:{cur:04X} epilog: {w} expected")
                cur = q
            if fr.kind != "FR_NONE":
                q = prev.get(cur)
                if q is not None and self.text(q) in ("mov sp, bp", "lea sp, [bp - 2]"):
                    cur = q
                elif fr.popcx:
                    for _ in range(fr.locals // 2):
                        cur = prev[cur]
                        if self.text(cur) != "pop cx":
                            raise Unsupported(f"{self.sel:04X}:{cur:04X} epilog: pop cx expected")
                elif fr.locals:
                    raise Unsupported(f"{self.sel:04X}:{cur:04X} epilog: locals not released")
            elif fr.locals:
                raise Unsupported("locals without a frame")
            for r in fr.regs:
                q = prev.get(cur)
                if q is None or self.text(q) != f"pop {r}":
                    raise Unsupported(f"{self.sel:04X}:{cur:04X} epilog: pop {r} expected")
                cur = q
            epi[cur] = o
        return at, epi

    def text(self, off):
        c = self.ins[off].cs
        return f"{c.mnemonic} {c.op_str}".strip()

    # ---- flags ------------------------------------------------------------------------------------------
    def flow(self, i):
        """successor offsets inside the function"""
        s = []
        if i.kind == "jmp":
            return [i.target]
        if i.kind in ("ret", "jmpf"):
            return []
        if i.kind == "jmp_ind":
            return list(dict.fromkeys(e for e in i.jt["entries"]))
        if i.kind == "jcc":
            s.append(i.target)
        s.append(i.off + i.size)
        return s

    def liveness(self, body):
        rd, wr = {}, {}
        for o in body:
            i = self.ins[o]
            rd[o] = set(READS.get(i.mn, ""))
            wr[o] = set(WRITES.get(i.mn, ""))
            if i.kind.startswith("call"):
                wr[o] = set("czso")
            if i.mn in JCC and i.fuse is None:
                rd[o] = set(JCC[i.mn][0])
            if i.mn in ("rcl", "rcr"):
                self.fail(i, "rotate through carry")
        live_in = {o: set() for o in body}
        changed = True
        while changed:
            changed = False
            for o in reversed(body):
                i = self.ins[o]
                out = set()
                for s in self.flow(i):
                    out |= live_in.get(s, set())
                i.live = out
                new = rd[o] | (out - wr[o])
                if new != live_in[o]:
                    live_in[o] = new
                    changed = True

    def fuse(self, body, targets):
        """a conditional jump right after the compare or arithmetic whose result it tests"""
        for k in range(len(body) - 1):
            a, j = self.ins[body[k]], self.ins[body[k + 1]]
            if j.mn not in JCC or a.off + a.size != j.off or j.off in targets:
                continue
            full = (self.sel << 16) | j.off
            if full in self.lf.sites or full in self.lf.patches:
                continue
            _, _, c_cmp, c_res = JCC[j.mn]
            if a.mn in ("cmp", "sub") and c_cmp:
                j.fuse = a.off
            elif a.mn in LOGIC and c_res and j.mn not in ("jbe", "ja"):
                j.fuse = a.off
            elif a.mn in LOGIC and c_res:
                j.fuse = a.off
            elif a.mn in ("inc", "dec", "add", "neg") and j.mn in ("je", "jne", "js", "jns"):
                j.fuse = a.off

    # ---- calls ------------------------------------------------------------------------------------------
    def args(self, p):
        """the C arguments of a call, read from the emulated stack"""
        out = []
        params = p.params if not p.pascal else list(reversed(p.params))
        off = 0
        for ty, _n, size, scalar in params:
            a = f"SS_PTR(cpu.sp + {off}u)" if off else "SS_PTR(cpu.sp)"
            if scalar:
                out.append({"int8_t": f"vm_s8(mem_rd8({a}))", "uint8_t": f"mem_rd8({a})",
                            "int16_t": f"vm_s16(mem_rd16({a}))", "uint16_t": f"mem_rd16({a})",
                            "int32_t": f"vm_s32(mem_rd32({a}))", "uint32_t": f"mem_rd32({a})",
                            "vptr_t": f"mem_rd32({a})", "double": f"mem_rd_f64({a})"}[ty])
            off += size
        return out if not p.pascal else list(reversed(out))

    def rt_args(self, p, i):
        """run-time helpers that take registers"""
        def need(*rs):
            self.used.update(rs)
        dxax = "VM_PTR((uint16_t)edx, (uint32_t)(uint16_t)eax)"
        cxbx = "VM_PTR((uint16_t)ecx, (uint32_t)(uint16_t)ebx)"
        if p.name == "__StructCopy":
            need("ecx")
            stack = [q for q in p.params if q[1] != "size"]
            q = Proto()
            q.params, q.pascal = stack, True
            return self.args(q) + ["(uint16_t)ecx"]
        if p.name == "F_SPUSH":
            need("eax", "edx", "ecx")
            return [dxax, "(uint16_t)ecx"]
        if p.name in ("F_LXLSH",):
            need("eax", "edx", "ecx")
            return [f"vm_s32({dxax})", "(uint8_t)ecx"]
        if p.name in ("__LongMul", "N_LXMUL"):
            need("eax", "ebx", "ecx", "edx")
            return [f"vm_s32({dxax})", f"vm_s32({cxbx})"]
        if p.name == "__ftol":
            self.fpu = True
            return ["st[--ftop]"]
        self.fail(i, f"register arguments of {p.name}")

    def call(self, i, p, rt=False, ra=None, out=None):
        ra = ra or f"0x{(self.sel << 16) | (i.off + i.size):08X}u"
        a = self.rt_args(p, i) if p.regargs else self.args(p)
        call = f"{p.cname}({', '.join([ra] + a)})"
        out.append("RC_OUT();")
        r = p.ret
        if r == "void":
            out += [f"{call};", "RC_IN();"]
        elif r == "double":
            self.fpu = True
            out += [f"st[ftop++] = {call};", "RC_IN();"]
        elif r in ("int32_t", "uint32_t", "vptr_t"):
            self.used.update(("eax", "edx"))
            out += [f"{{ uint32_t v = (uint32_t){call};", "RC_IN();", "eax = v & 0xFFFFu; edx = v >> 16; }"]
        else:
            self.used.add("eax")
            if r in ("int8_t", "uint8_t"):
                out += [f"{{ uint8_t v = (uint8_t){call};", "RC_IN();", "SETL(eax, v); }"]
            else:
                out += [f"{{ uint16_t v = (uint16_t){call};", "RC_IN();", "eax = v; }"]

    def do_call(self, i, out):
        if i.kind == "callf_ind":
            op = i.ops[0]
            out.append(f"{{ uint32_t to = mem_rd32({self.addr_of(op, i)});")
            out.append("RC_OUT();")
            out.append(f"rc_call_far(to, 0x{(self.sel << 16) | (i.off + i.size):08X}u);")
            out += ["RC_IN();", "}"]
            self.used.update(("eax", "edx"))
            return
        if i.api:
            p = self.lf.api.get(i.api)
            if p is None:
                self.fail(i, f"API {i.api}")
            return self.call(i, p, out=out)
        if (i.far >> 16) == 0x1000:
            p = self.lf.rt.get(i.far)
            if p is None:
                self.fail(i, "run-time function")
            return self.call(i, p, rt=True, out=out)
        p = self.lf.core.get(i.far)
        if p is None:
            self.fail(i, f"function {i.far:08X}")
        self.call(i, p, out=out)

    # ---- arithmetic ---------------------------------------------------------------------------------------
    def setflags(self, live, w, kind):
        out = []
        t, top = UT[w], w - 1
        f = {
            "add": {"c": f"({t})r < a", "o": f"(((a ^ r) & (b ^ r)) >> {top}) & 1u"},
            "adc": {"c": f"(((a & b) | ((a | b) & ~r)) >> {top}) & 1u", "o": f"(((a ^ r) & (b ^ r)) >> {top}) & 1u"},
            "sub": {"c": "a < b", "o": f"(((a ^ b) & (a ^ r)) >> {top}) & 1u"},
            "sbb": {"c": f"(((~a & b) | ((~a | b) & r)) >> {top}) & 1u", "o": f"(((a ^ b) & (a ^ r)) >> {top}) & 1u"},
            "logic": {"c": "0u", "o": "0u"},
            "inc": {"o": f"r == 0x{1 << top:X}u"},
            "dec": {"o": f"r == 0x{(1 << top) - 1:X}u"},
        }[kind]
        f = dict(f, z="r == 0u", s=f"(r >> {top}) & 1u")
        for k in "czso":
            if k in live and k in f:
                self.flags.add(k + "f")
                out.append(f"{k}f = {f[k]};")
        return out

    def cond(self, i, j):
        """the fused jump j after instruction i: the condition over a, b, r"""
        w = i.ops[0].size * 8
        c = JCC[j.mn][2] if i.mn in ("cmp", "sub") else JCC[j.mn][3]
        return c.replace("S(", ST[w] + "(")

    def arith(self, i, out, j):
        mn, ops, live = i.mn, i.ops, i.live
        w = ops[0].size * 8
        t = UT[w]
        jump = f"if ({self.cond(i, j)}) goto {self.label(j.target)};" if j else None
        a = self.rd(ops[0], i)
        if mn in ("inc", "dec"):
            b, op, kind = "1u", "+" if mn == "inc" else "-", mn
        elif mn == "neg":
            a, b, op, kind = "0u", a, "-", "sub"
        elif mn in ("not",):
            out.append(self.wr(ops[0], f"~{a}", i))
            return
        else:
            b = self.rd(ops[1], i)
            if ops[1].type == X.X86_OP_IMM:
                b = f"0x{ops[1].imm & ((1 << w) - 1):X}u"
            op, kind = {"add": ("+", "add"), "adc": ("+", "adc"), "sub": ("-", "sub"), "sbb": ("-", "sbb"),
                        "cmp": ("-", "sub"), "and": ("&", "logic"), "test": ("&", "logic"), "or": ("|", "logic"),
                        "xor": ("^", "logic")}[mn]
        same = len(ops) > 1 and ops[1].type == X.X86_OP_REG and ops[0].type == X.X86_OP_REG and ops[0].reg == ops[1].reg
        if mn == "xor" and same and not live and not j:
            out.append(self.setreg(ops[0].reg, "0u", i))
            return
        carry = ""
        if mn in ("adc", "sbb"):
            self.flags.add("cf")
            carry = f" {op} cf"
        store = None if mn in ("cmp", "test") else self.wr(ops[0], "r", i)
        fl = self.setflags(live, w, kind)
        need_r = store or any("r" in re.findall(r"\b\w+\b", x) for x in fl + ([jump] if jump else []))
        body = fl + ([store] if store else []) + ([jump] if jump else [])
        ab = any(re.search(r"\b[ab]\b", x) for x in body)
        if not ab and need_r:
            out.append(f"{{ const {t} r = ({t})({a} {op} {b}{carry});")
        else:
            out.append(f"{{ const {t} a = {'(' + t + ')' if w != 32 and a.startswith('0x') else ''}{a}, b = {b};")
            if need_r:
                out.append(f"const {t} r = ({t})(a {op} b{carry});")
            elif not body:
                out.append("(void)a; (void)b;")
        out += body
        out.append("}")

    def shift(self, i, out):
        mn, ops, live = i.mn, i.ops, i.live
        w = ops[0].size * 8
        t = UT[w]
        a = self.rd(ops[0], i)
        if ops[1].type == X.X86_OP_IMM:
            n = ops[1].imm & 31
            if n == 0:
                return
            if n >= w and live:
                self.fail(i, "shift count")
            ns = f"{n}u"
        else:
            if live:
                self.fail(i, "flags of a variable shift")
            n, ns = None, f"(uint32_t)({self.rd(ops[1], i)})"
        if "o" in live and mn != "sar":
            self.fail(i, "overflow flag of a shift")
        out.append(f"{{ const {t} a = {a};")
        if mn == "sar":
            s = {8: "int32_t", 16: "int32_t", 32: "int32_t"}[w]
            if n is None:
                out.append(f"const {t} r = ({t})rc_sar({ST[w]}(a), {ns});")
            else:
                out.append(f"const {t} r = ({t})rc_sar(({s}){ST[w]}(a), {ns});")
        else:
            c = "<<" if mn == "shl" else ">>"
            if n is None:
                out.append(f"const uint32_t n = {ns} & 31u;")
                out.append(f"const {t} r = ({t})(n >= {w}u ? 0u : (uint32_t)a {c} n);")
            else:
                out.append(f"const {t} r = ({t})({'0u' if n >= w else f'(uint32_t)a {c} {n}u'});")
        if "c" in live:
            self.flags.add("cf")
            out.append(f"cf = (a >> {w - n if mn == 'shl' else n - 1}) & 1u;")
        if "z" in live:
            self.flags.add("zf")
            out.append("zf = r == 0u;")
        if "s" in live:
            self.flags.add("sf")
            out.append(f"sf = (r >> {w - 1}) & 1u;")
        if "o" in live:
            self.flags.add("of")
            out.append("of = 0u;")
        out.append(self.wr(ops[0], "r", i))
        if n is not None and n >= w:
            out.append("(void)a;")
        out.append("}")

    # ---- one instruction ------------------------------------------------------------------------------------
    def emit(self, i, out, j):
        mn, ops = i.mn, i.ops
        R = lambda k: self.rd(ops[k], i)                                             # noqa: E731
        if i.kind.startswith("call"):
            return self.do_call(i, out)
        if mn in ("add", "adc", "sub", "sbb", "cmp", "and", "or", "xor", "test", "inc", "dec", "neg", "not"):
            if ops[0].type == X.X86_OP_REG and ops[0].reg == X.X86_REG_SP:
                n = ops[1].imm & 0xFFFF
                out.append({"add": f"stk_drop({n}u);", "sub": f"stk_reserve({n}u);"}[mn])
                return
            return self.arith(i, out, j)
        if mn in ("shl", "sal", "shr", "sar"):
            i.mn = "shl" if mn == "sal" else mn
            return self.shift(i, out)
        if mn == "mov":
            if ops[0].type == X.X86_OP_REG and ops[0].reg == X.X86_REG_SP:
                self.fail(i, "stack pointer")
            out.append(self.wr(ops[0], R(1), i))
        elif mn == "push":
            v = R(0)
            if ops[0].type == X.X86_OP_IMM:
                w = 32 if 0x66 in i.cs.bytes[:1] else 16
                out.append(f"stk_push{w}(0x{ops[0].imm & ((1 << w) - 1):X}u);")
            elif ops[0].type == X.X86_OP_REG and ops[0].reg == X.X86_REG_SP:
                self.fail(i, "push sp")
            else:
                w = ops[0].size * 8
                out.append(f"stk_push{w}({v});")
        elif mn == "pop":
            if ops[0].size == 4:
                out.append(self.wr(ops[0], "rc_pop32()", i))
            else:
                out.append(self.wr(ops[0], "stk_pop16()", i))
        elif mn == "pushaw":
            self.used.update(("eax", "ebx", "ecx", "edx", "si", "di"))
            out.append("{ const uint16_t sp0 = cpu.sp;")
            for r in ("(uint16_t)eax", "(uint16_t)ecx", "(uint16_t)edx", "(uint16_t)ebx", "sp0", "bp", "si", "di"):
                out.append(f"stk_push16({r});")
            out.append("}")
        elif mn == "popaw":
            self.used.update(("eax", "ebx", "ecx", "edx", "si", "di"))
            out.append("di = stk_pop16(); si = stk_pop16(); (void)stk_pop16(); (void)stk_pop16();")
            out.append("SET16(ebx, stk_pop16()); SET16(edx, stk_pop16()); SET16(ecx, stk_pop16()); SET16(eax, stk_pop16());")
        elif mn == "lea":
            if ops[0].reg == X.X86_REG_SP:
                self.fail(i, "stack pointer")
            out.append(self.setreg(ops[0].reg, self.ea(ops[1], i), i))
        elif mn in ("les", "lds"):
            s = mn[1:]
            self.used.add(s)
            out.append(f"{{ const uint32_t p = rc_rdfp({self.addr_of(ops[1], i)});")
            out.append(self.setreg(ops[0].reg, "p & 0xFFFFu", i))
            out.append(f"{s} = (uint16_t)(p >> 16); }}")
        elif mn == "xchg":
            w = ops[0].size * 8
            out.append(f"{{ const {UT[w]} a = {R(0)}, b = {R(1)};")
            out.append(self.wr(ops[0], "b", i))
            out.append(self.wr(ops[1], "a", i))
            out.append("}")
        elif mn in ("movsx", "movzx"):
            w = ops[1].size * 8
            v = f"(uint32_t)(int32_t){ST[w]}({R(1)})" if mn == "movsx" else f"(uint32_t)({R(1)})"
            out.append(self.wr(ops[0], v, i))
        elif mn == "cbw":
            self.used.add("eax")
            out.append("SET16(eax, (uint32_t)(int32_t)vm_s8(eax));")
        elif mn == "cwde":
            self.used.add("eax")
            out.append("eax = (uint32_t)(int32_t)vm_s16(eax);")
        elif mn == "cwd":
            self.used.update(("eax", "edx"))
            out.append("SET16(edx, (eax & 0x8000u) != 0u ? 0xFFFFu : 0u);")
        elif mn == "cdq":
            self.used.update(("eax", "edx"))
            out.append("edx = (eax & 0x80000000u) != 0u ? 0xFFFFFFFFu : 0u;")
        elif mn == "shld":
            w = ops[0].size * 8
            n = ops[2].imm & 31
            if w != 32 or i.live or not n:
                self.fail(i, "shld form")
            out.append(self.wr(ops[0], f"({R(0)} << {n}) | ({R(1)} >> {32 - n})", i))
        elif mn in ("imul", "mul"):
            if i.live:
                self.fail(i, "flags of a multiplication")
            w = ops[0].size * 8
            if len(ops) == 1:
                self.used.update(("eax", "edx"))
                if w != 16:
                    self.fail(i, "one-operand width")
                if mn == "imul":
                    v = f"(uint32_t)((int32_t)vm_s16(eax) * (int32_t)vm_s16({R(0)}))"
                else:
                    v = f"(eax & 0xFFFFu) * (uint32_t)({R(0)})"
                out.append(f"{{ const uint32_t r = {v}; SET16(eax, r); SET16(edx, r >> 16); }}")
            else:
                a, b = (R(0), 1) if len(ops) == 2 else (R(1), 2)
                b = f"0x{ops[b].imm & ((1 << w) - 1):X}u" if ops[b].type == X.X86_OP_IMM else R(b)
                out.append(self.wr(ops[0], f"(uint32_t)({a}) * (uint32_t)({b})", i))
        elif mn in ("idiv", "div"):
            if i.live:
                self.fail(i, "flags of a division")
            w = ops[0].size * 8
            self.used.add("eax")
            if w != 8:
                self.used.add("edx")
            s = mn == "idiv"
            d = f"{ST[w]}({R(0)})" if s else f"({UT[w]})({R(0)})"
            if w == 16:
                num = "(edx << 16) | (eax & 0xFFFFu)"
                if s:
                    out.append(f"{{ int16_t m = 0; const int16_t q = cx_idiv16(vm_s32({num}), {d}, &m); "
                               "SET16(eax, (uint16_t)q); SET16(edx, (uint16_t)m); }")
                else:
                    out.append(f"{{ uint16_t m = 0; const uint16_t q = cx_div16({num}, {d}, &m); "
                               "SET16(eax, q); SET16(edx, m); }")
            elif w == 32:
                num = "((uint64_t)edx << 32) | eax"
                if s:
                    out.append(f"{{ int32_t m = 0; const int32_t q = cx_idiv32(rc_s64({num}), {d}, &m); "
                               "eax = (uint32_t)q; edx = (uint32_t)m; }")
                else:
                    out.append(f"{{ uint32_t m = 0; const uint32_t q = cx_div32({num}, {d}, &m); eax = q; edx = m; }}")
            else:
                self.fail(i, "8-bit division")
        elif mn in ("nop", "wait", "fwait"):
            pass
        elif mn in ("std", "cld"):
            self.flags.add("df")
            out.append(f"df = {int(mn == 'std')}u;")
        elif mn == "movsb" and i.rep:
            if [q.mem.segment for q in ops if q.mem.base == X.X86_REG_SI] not in ([0], [X.X86_REG_DS]):
                self.fail(i, "segment prefix")
            self.flags.add("df")
            self.used.update(("ecx", "si", "di", "es", "ds"))
            out.append("while ((ecx & 0xFFFFu) != 0u) { mem_wr8(VM_PTR(es, di), mem_rd8(VM_PTR(ds, si)));")
            out.append("si = (uint16_t)(df ? si - 1u : si + 1u); di = (uint16_t)(df ? di - 1u : di + 1u);")
            out.append("SET16(ecx, ecx - 1u); }")
        elif mn.startswith("f"):
            self.fp(i, out)
        else:
            self.fail(i, "instruction")

    def fp(self, i, out):
        self.fpu = True
        mn, op = i.mn, i.ops[0]
        if mn in ("faddp", "fmulp"):
            out.append(f"--ftop; st[ftop - 1u] {'+' if mn == 'faddp' else '*'}= st[ftop];")
            return
        m = self.addr_of(op, i)
        if mn == "fild":
            v = {2: f"(double)vm_s16(mem_rd16({m}))", 4: f"(double)vm_s32(mem_rd32({m}))", 8: f"rc_rd_i64({m})"}[op.size]
            out.append(f"st[ftop++] = {v};")
        elif mn == "fld":
            out.append(f"st[ftop++] = {({4: 'mem_rd_f32', 8: 'mem_rd_f64', 10: 'mem_rd_f80'})[op.size]}({m});")
        elif mn == "fstp":
            out.append(f"{({8: 'mem_wr_f64', 10: 'mem_wr_f80'})[op.size]}({m}, st[--ftop]);")
        elif mn == "fmul":
            out.append(f"st[ftop - 1u] *= {({4: 'mem_rd_f32', 8: 'mem_rd_f64'})[op.size]}({m});")
        else:
            self.fail(i, "x87 instruction")

    def label(self, off):
        return f"L_{off:04X}"

    # ---- the whole function -------------------------------------------------------------------------------
    def run(self):
        lf, p, fr = self.lf, self.p, self.fr
        head = (f"{p.ret} {p.cname}(uint32_t ra" +
                "".join(f", {t} arg_{n}" for t, n, _s, scalar in p.params if scalar) + ")")
        if fr.kind == "FR_JUMP":
            i = self.ins[self.addr & 0xFFFF]
            if i.kind not in ("jmpf", "jmp"):
                raise Unsupported("tail jump")
            q = lf.core[i.far if i.kind == "jmpf" else (self.sel << 16) | i.target]
            args = ", ".join(["ra"] + [f"arg_{n}" for _t, n, _s, sc in p.params if sc])
            return (f"{head}\n{{\n    VM_COVER(&{fr.name});\n    "
                    f"{'' if p.ret == 'void' else 'return '}{q.cname}({args});\n}}\n")
        start, epi = self.split_frame()
        body = []
        inside = set()
        for a, b in epi.items():
            o = a
            while True:
                inside.add(o)
                if o == b:
                    break
                o += self.ins[o].size
        for o in self.order:
            if o >= start and (o not in inside or o in epi):
                body.append(o)
        if (self.addr & 0xFFFF) != min(self.order):
            raise Unsupported("the entry is not the first instruction")
        # an epilog acts as a return: no successors
        for a, b in epi.items():
            self.ins[a].kind = "ret"
            self.ins[a].mn = "ret"
        targets = set()
        for o in body:
            i = self.ins[o]
            fall = o + i.size
            for s in self.flow(i):
                if s != fall or i.kind == "jmp_ind" or i.kind == "jcc" and i.target == s:
                    targets.add(s)
        bs = set(body)
        for t in targets:
            if t not in bs:
                raise Unsupported(f"{self.sel:04X}:{t:04X} jump into an epilog or out of the function")
        self.fuse(body, targets)
        self.liveness(body)
        out = []
        tables = []
        k = 0
        while k < len(body):
            o = body[k]
            i = self.ins[o]
            full = (self.sel << 16) | o
            if o in targets:
                out.append(f"@{self.label(o)}:;")
            if full in lf.sites:
                out.append(f"VM_SITE(0x{full:08X}u);")
            if full in lf.patches:
                lf.patch_seen.add(full)
                out += lf.patches[full]
            nxt = body[k + 1] if k + 1 < len(body) else None
            j = self.ins[nxt] if nxt is not None and self.ins[nxt].fuse == o else None
            last = i
            if i.kind == "ret":
                out.append("RC_LEAVE();")
                out.append({"void": "return;", "int16_t": "return vm_s16(eax);", "uint16_t": "return (uint16_t)eax;",
                            "int8_t": "return vm_s8(eax);", "uint8_t": "return (uint8_t)eax;",
                            "int32_t": "return vm_s32((edx << 16) | (eax & 0xFFFFu));",
                            "uint32_t": "return (edx << 16) | (eax & 0xFFFFu);",
                            "vptr_t": "return (edx << 16) | (eax & 0xFFFFu);",
                            "double": "return st[--ftop];"}[p.ret])
                if p.ret in ("int32_t", "uint32_t", "vptr_t"):
                    self.used.update(("eax", "edx"))
                elif p.ret == "double":
                    self.fpu = True
                elif p.ret != "void":
                    self.used.add("eax")
            elif i.kind == "jmp":
                if i.target != nxt:
                    out.append(f"goto {self.label(i.target)};")
            elif i.kind == "jmpf":
                self.fail(i, "far jump")
            elif i.kind == "jmp_ind":
                base = i.jt["base"]
                out.append(f"switch (({self.ea(i.ops[0], i)}) & 0xFFFFu) {{")
                for n, e in enumerate(i.jt["entries"]):
                    out.append(f"case 0x{(base + 2 * n) & 0xFFFF:X}u: goto {self.label(e)};")
                out.append(f'default: vm_fault(VM_FAULT_INTERNAL, 0x{full:08X}u, "jump table index");')
                out.append("}")
                tables.append((base, len(i.jt["entries"])))
            elif i.mn == "loop":
                self.used.add("ecx")
                out.append(f"SET16(ecx, ecx - 1u); if ((ecx & 0xFFFFu) != 0u) goto {self.label(i.target)};")
            elif i.kind == "jcc":
                for f in JCC[i.mn][0]:
                    self.flags.add(f + "f")
                out.append(f"if ({JCC[i.mn][1]}) goto {self.label(i.target)};")
            else:
                if i.mn == "push" and i.ops[0].type == X.X86_OP_REG and i.ops[0].reg == X.X86_REG_CS and \
                        nxt is not None and self.ins[nxt].kind == "calln":
                    pass                       # push cs; call near: the callee's fr_enter pushes the far address
                else:
                    self.emit(i, out, j)
                if j is not None:
                    last = j
                    k += 1
                    nxt = body[k + 1] if k + 1 < len(body) else None
            k += 1
            if last.kind not in ("ret", "jmp", "jmp_ind") and nxt != last.off + last.size:
                if last.off + last.size not in bs:
                    raise Unsupported(f"{self.sel:04X}:{last.off:04X} falls out of the function")
                out.append(f"goto {self.label(last.off + last.size)};")
                if last.off + last.size not in targets:
                    raise Unsupported("label of a broken fall-through")
        return self.finish(head, out, tables)

    def finish(self, head, out, tables):
        lf, p, fr = self.lf, self.p, self.fr
        regs = [r for r in ("eax", "ebx", "ecx", "edx", "si", "di", "es", "ds") if r in self.used]
        t = [f"{head}\n{{"]
        if self.cstab:
            lo = min(b - 2 * n for b, n in tables)
            hi = max(b + 2 * n for b, n in tables)
            data = lf.image(self.seg)[0][lo:hi]
            t.append(f"    enum {{ cstab_at = 0x{lo:X} }};")
            t.append("    static const uint8_t cstab[] = {" + ",".join(str(b) for b in data) + "};")
        t.append(f"    const uint16_t bp = fr_enter(&{fr.name}, ra);")
        for r in regs:
            if r in SHORT:
                t.append(f"    uint32_t {r} = cpu.{SHORT[r] if not (r == 'eax' and fr.kind == 'FR_WIN_FAR') else 'ds'};")
            else:
                t.append(f"    uint16_t {r} = cpu.{r};")
        for f in sorted(self.flags):
            t.append(f"    uint32_t {f} = 0u;")
        if self.fpu:
            t.append("    double st[8] = {0.0};")
            t.append("    uint32_t ftop = 0u;")
        t += ["    " + x for x in lf.patch_decl.get(self.addr, [])]
        for _t, n, _s, scalar in p.params:
            if scalar:
                t.append(f"    (void)arg_{n};")
        t.append("    (void)bp;")
        sync = " ".join(f"cpu.{SHORT[r]} = (uint16_t){r};" if r in SHORT else f"cpu.{r} = {r};" for r in regs)
        load = " ".join(f"{r} = cpu.{SHORT.get(r, r)};" for r in regs)
        subst = {"RC_OUT();": sync, "RC_IN();": load, "RC_LEAVE();": f"{sync} fr_leave(&{fr.name}, bp);"}
        for x in out:
            if x.startswith("@"):
                t.append(x[1:])
            else:
                x = subst.get(x, x)
                if x:
                    t.append("    " + x)
        t.append("}\n")
        return "\n".join(t)


# ---- segment 1000: the compiler's run-time library ---------------------------------------------------
# Its routines are partly hand-written assembly (results in the carry flag, routines that fall into the
# next one, near calls through words).  They are recompiled literally: every register is cpu's, the flags
# are variables of the file, `call` and `ret` move the return addresses on the emulated stack.  Entry
# rt_<name>() pushes the return address and runs m_<offset>().
X87_BY_HAND = {   # rt_fp.c
    "__ftol", "pow", "matherr", "_matherr", "__ExpForPow", "__ExpCore", "__LogCore", "__Pow10Core", "__xcvt",
    "__realcvt", "__StorePackedBCD", "__StoreFourBCDDigits", "__TrimTrailingZerosAndPoint", "__pow10"}
M16 = {X.X86_REG_AX: "ax", X.X86_REG_BX: "bx", X.X86_REG_CX: "cx", X.X86_REG_DX: "dx", X.X86_REG_SI: "si",
       X.X86_REG_DI: "di", X.X86_REG_BP: "bp", X.X86_REG_SP: "sp", X.X86_REG_ES: "es", X.X86_REG_DS: "ds"}
# arguments in registers: how an entry loads them from its C parameters
_AX = "cpu.ax = (uint16_t){0}; cpu.dx = (uint16_t)((uint32_t){0} >> 16);"
_BX = "cpu.bx = (uint16_t){0}; cpu.cx = (uint16_t)((uint32_t){0} >> 16);"
_ESDI = "cpu.di = (uint16_t)({0} & 0xFFFFu); cpu.es = (uint16_t)({0} >> 16);"
REGARGS = {
    "RunPragmaStartupTable": ("cpu.si = (uint16_t)(tableStart & 0xFFFFu);", _ESDI.format("tableEnd")),
    "RunPragmaExitTable": ("cpu.si = (uint16_t)(tableStart & 0xFFFFu);", _ESDI.format("tableEnd")),
    "__LongMul": (_AX.format("a"), _BX.format("b")), "N_LXMUL": (_AX.format("a"), _BX.format("b")),
    "__StructCopy": ("cpu.cx = size;",), "F_SPUSH": (_AX.format("src"), "cpu.cx = size;"),
    "F_LXLSH": (_AX.format("value"), "m_lo(&cpu.cx, count);"),
    # called by the formatter alone, with the registers already loaded
    "VprinterPutHexWord": (), "VprinterPutHexByte": (), "VprinterPutHexDigit": (), "VprinterStrlen": (),
    "VprinterPutChar": (), "VprinterFlushChunk": (),
}
MJCC = {"je": "F.z", "jne": "!F.z", "jb": "F.c", "jae": "!F.c", "jbe": "(F.c || F.z)", "ja": "!(F.c || F.z)",
        "jl": "F.s != F.o", "jge": "F.s == F.o", "jle": "(F.z || F.s != F.o)", "jg": "!(F.z || F.s != F.o)",
        "js": "F.s", "jns": "!F.s", "jcxz": "cpu.cx == 0u"}


class RtLifter:
    def __init__(self, lf):
        self.lf = lf
        self.near = []

    def lin(self, off):
        return f"0x{0x10000000 | (off & 0xFFFF):08X}u"

    def fail(self, i, why):
        raise Unsupported(f"1000:{i.off:04X} {i.cs.mnemonic} {i.cs.op_str}: {why}")

    def ea(self, op, i):
        m = op.mem
        t = []
        for r in (m.base, m.index):
            if r:
                if r not in M16 or m.scale != 1:
                    self.fail(i, "address")
                t.append(f"(uint32_t)cpu.{M16[r]}")
        d = m.disp & 0xFFFF
        if d or not t:
            t.append(f"0x{d:X}u")
        return " + ".join(t)

    def seg(self, op, i):
        s = op.mem.segment
        if not s:
            s = X.X86_REG_SS if op.mem.base == X.X86_REG_BP else X.X86_REG_DS
        if s == X.X86_REG_SS:
            return f"0x{SS:X}u"
        if s == X.X86_REG_CS:
            return None
        return "cpu." + M16[s]

    def at(self, op, i):
        s = self.seg(op, i)
        if s is None:
            self.fail(i, "code segment address")
        return f"VM_PTR({s}, {self.ea(op, i)})"

    def rd(self, op, i):
        if op.type == X.X86_OP_IMM:
            return f"0x{op.imm & ((1 << (8 * op.size)) - 1):X}u"
        if op.type == X.X86_OP_MEM:
            if self.seg(op, i) is None:
                if op.size != 2:
                    self.fail(i, "code segment read")
                return f"m_cs16({self.ea(op, i)})"
            return f"mem_rd{8 * op.size}({self.at(op, i)})"
        if op.reg in M16:
            return "cpu." + M16[op.reg]
        if op.reg in RL:
            return f"(uint8_t)(cpu.{SHORT[RL[op.reg]]} & 0xFFu)"
        if op.reg in RH:
            return f"(uint8_t)(cpu.{SHORT[RH[op.reg]]} >> 8)"
        if op.reg == X.X86_REG_SS:
            return f"0x{SS:X}u"
        if op.reg == X.X86_REG_CS:
            return "0x1000u"
        self.fail(i, "register")

    def wr(self, op, v, i):
        if op.type == X.X86_OP_MEM:
            w = 8 * op.size
            return f"mem_wr{w}({self.at(op, i)}, (uint{w}_t)({v}));"
        if op.reg in M16:
            return f"cpu.{M16[op.reg]} = (uint16_t)({v});"
        if op.reg in RL:
            return f"m_lo(&cpu.{SHORT[RL[op.reg]]}, {v});"
        if op.reg in RH:
            return f"m_hi(&cpu.{SHORT[RH[op.reg]]}, {v});"
        self.fail(i, "write")

    def goto(self, t, i, blocks):
        if t in blocks:
            return f"goto {FnLifter.label(None, t)};"
        if (0x10000000 | t) in self.lf.rt:
            return f"m_{t:04X}(); return;"
        self.fail(i, "jump out of the routine")

    def imp(self, i):
        q = self.lf.api.get(i.api)
        if q is None:
            return f"rc_import_{i.api[0]}_{i.api[1]}({self.lin(i.off + i.size)});"
        a = FnLifter.args(None, q)
        return f"(void){q.cname}({', '.join([self.lin(i.off + i.size)] + a)});"

    def one(self, i, blocks):
        mn, o = i.mn, i.ops
        R = lambda k: self.rd(o[k], i)                                               # noqa: E731
        W = lambda k, v: self.wr(o[k], v, i)                                         # noqa: E731
        w = 8 * o[0].size if o else 16
        nxt = i.off + i.size
        if i.kind == "callf":
            if i.api:
                return [self.imp(i)]
            if i.far == self.winmain:
                a = FnLifter.args(None, self.lf.core[i.far])
                return [f"cpu.ax = (uint16_t)rt_winmain({', '.join([self.lin(nxt)] + a)});"]
            if i.far >> 16 != 0x1000:
                self.fail(i, "far call")
            return [f"stk_push32({self.lin(nxt)});", f"m_{i.far & 0xFFFF:04X}();"]
        if i.kind == "callf_ind":
            return [f"rc_call_far(mem_rd32({self.at(o[0], i)}), {self.lin(nxt)});"]
        if i.kind == "calln":
            if i.far not in self.lf.rt:
                self.fail(i, "near call")
            return [f"stk_push16(0x{nxt:X}u);", f"m_{i.far & 0xFFFF:04X}();"]
        if i.kind == "calln_ind":
            return [f"{{ const uint16_t to = {R(0)};", f"stk_push16(0x{nxt:X}u);", "m_near(to); }"]
        if i.kind == "jmp":
            return [self.goto(i.target, i, blocks)]
        if i.kind == "jmp_ind":
            if not i.jt:
                return [f"m_near({R(0)});", "return;"]
            t = [f"switch ({R(0)}) {{"]
            for e in dict.fromkeys(i.jt["entries"]):
                t.append(f"case 0x{e:X}u: {self.goto(e, i, blocks)}")
            return t + [f'default: vm_fault(VM_FAULT_INTERNAL, {self.lin(i.off)}, "jump table index");', "}"]
        if i.kind == "ret":
            n = (4 if mn == "retf" else 2) + (o[0].imm if o else 0)
            return [f"stk_drop({n}u);", "return;"]
        if mn == "loop":
            return ["cpu.cx = (uint16_t)(cpu.cx - 1u);", f"if (cpu.cx != 0u) {{ {self.goto(i.target, i, blocks)} }}"]
        if mn in MJCC:
            return [f"if ({MJCC[mn]}) {{ {self.goto(i.target, i, blocks)} }}"]
        if mn in ("nop", "wait"):
            return []
        if mn in ("cld", "std"):
            return [f"F.d = {int(mn == 'std')};"]
        if mn in ("clc", "stc"):
            return [f"F.c = {int(mn == 'stc')};"]
        if mn == "mov":
            return [W(0, R(1))]
        if mn == "lea":
            return [W(0, self.ea(o[1], i))]
        if mn in ("les", "lds"):
            return [f"{{ const uint32_t p = mem_rd32({self.at(o[1], i)});", W(0, "p & 0xFFFFu"),
                    f"cpu.{mn[1:]} = (uint16_t)(p >> 16); }}"]
        if mn == "push":
            return [f"stk_push16((uint16_t){R(0)});"]
        if mn == "pop":
            return [W(0, "stk_pop16()")]
        if mn == "xchg":
            return [f"{{ const uint{w}_t a = {R(0)}, b = {R(1)};", W(0, "b"), W(1, "a"), "}"]
        if mn == "cbw":
            return ["cpu.ax = (uint16_t)vm_s8(cpu.ax);"]
        if mn == "cwd":
            return ["cpu.dx = (cpu.ax & 0x8000u) != 0u ? 0xFFFFu : 0u;"]
        if mn in ("add", "adc", "sub", "sbb", "and", "or", "xor"):
            return [W(0, f"m_{mn}({R(0)}, {R(1)}, {w}u)")]
        if mn in ("cmp", "test"):
            return [f"(void)m_{'sub' if mn == 'cmp' else 'and'}({R(0)}, {R(1)}, {w}u);"]
        if mn in ("inc", "dec"):
            return [W(0, f"m_{mn}({R(0)}, {w}u)")]
        if mn == "neg":
            return [W(0, f"m_sub(0u, {R(0)}, {w}u)")]
        if mn == "not":
            return [W(0, f"~(uint32_t){R(0)}")]
        if mn in ("shl", "sal", "shr", "sar", "rcl", "rcr"):
            return [W(0, f"m_{'shl' if mn == 'sal' else mn}({R(0)}, {R(1)}, {w}u)")]
        if mn in ("mul", "imul", "div", "idiv"):
            if len(o) != 1:
                self.fail(i, "operands")
            return [f"m_{mn}{w}({R(0)});"]
        if mn == "aam":
            return [f"m_aam({R(0)});" if o else "m_aam(10u);"]
        if mn == "daa":
            return ["m_daa(0u);"]                 # after add al, 90h and adc al, 40h: no auxiliary carry
        if mn == "verr":
            return [f"F.z = vm_verr({R(0)}) ? 1u : 0u;"]
        if mn == "int":
            n = i.cs.bytes[1]
            if n == 0x21:
                return ["F.c = rt_int21(cpu.ds) ? 1u : 0u;"]
            return [f"rc_int(0x{n:X}u, {self.lin(i.off)});"]
        if mn[:-1] in ("movs", "stos", "lods", "scas", "cmps") and mn[-1] in "bw":
            n = 1 if mn[-1] == "b" else 2
            rep = {None: 0, "rep": 1, "repe": 1, "repne": 2}[i.rep]
            if mn[:-1] in ("stos", "scas"):
                return [f"m_{mn[:-1]}({n}u, {rep});"]
            src = [q for q in o if q.type == X.X86_OP_MEM and q.mem.base == X.X86_REG_SI]      # may have a segment prefix
            if len(src) != 1:
                self.fail(i, "string operands")
            return [f"m_{mn[:-1]}({self.seg(src[0], i)}, {n}u, {rep});"]
        self.fail(i, "instruction")

    def routine(self, p):
        off = p.addr & 0xFFFF
        fn = self.lf.model.functions[(1, off)]
        ins = self.lf.decode(1, fn)
        order = sorted(ins)
        t = [f"static void m_{off:04X}(void)   /* {p.name} */", "{", f"    VM_COVER(&{self.lf.frames[p.addr].name});"]
        if order[0] != off:
            t.append(f"    goto {FnLifter.label(None, off)};")
        body, used = [], {off} if order[0] != off else set()
        for k, o in enumerate(order):
            i = ins[o]
            body.append((o, None))
            for x in self.one(i, ins):
                body.append((None, x))
                used |= {int(g, 16) for g in re.findall(r"goto L_([0-9A-F]{4});", x)}
            nxt = o + i.size
            if i.kind not in ("jmp", "jmp_ind", "ret") and (k + 1 == len(order) or order[k + 1] != nxt):
                if nxt in ins or (0x10000000 | nxt) in self.lf.rt:
                    x = self.goto(nxt, i, ins)
                    body.append((None, x))
                    used |= {int(g, 16) for g in re.findall(r"goto L_([0-9A-F]{4});", x)}
                elif i.mn == "int" or i.kind == "calln":          # exit() and INT 21h 4Ch do not return
                    body.append((None, f'vm_fault(VM_FAULT_INTERNAL, {self.lin(nxt)}, "end of the program returned");'))
                else:
                    self.fail(i, "falls out of the routine")
        for o, x in body:
            if o is None:
                t.append("    " + x)
            elif o in used:
                t.append(f"{FnLifter.label(None, o)}:;")
        return "\n".join(t + ["}\n"])

    def entry(self, p):
        off = p.addr & 0xFFFF
        fr = self.lf.frames[p.addr]
        t = [f"{p.ret} {p.cname}(uint32_t ra" + "".join(f", {ty} {n}" for ty, n, _s, sc in p.params if sc) + ")", "{"]
        t += [f"    (void){n};" for _t, n, _s, sc in p.params if sc]
        if p.regargs and p.name not in REGARGS:
            raise Unsupported(f"register arguments of {p.name}")
        if p.name == "WinStartupEntry":               # the task's entry: no return address on its stack
            t += ["    (void)ra;", f"    m_{off:04X}();", "}\n"]
            return "\n".join(t)
        if p.name != "F_SPUSH":                       # it leaves the structure on the stack
            t.append(f"    const uint16_t sp = (uint16_t)(cpu.sp + {fr.popbytes}u);")
            t[-1], t[2:-1] = t[-1], t[2:-1]
            t.insert(2, t.pop())
        t += ["    " + x for x in REGARGS.get(p.name, ())]
        t.append("    stk_push32(ra);" if p.far else "    stk_push16((uint16_t)(ra & 0xFFFFu));")
        t.append(f"    m_{off:04X}();")
        if p.name != "F_SPUSH":
            t.append(f"    rc_check_sp(sp, 0x{p.addr:08X}u);")
        if p.ret != "void":
            v = "((uint32_t)cpu.dx << 16) | cpu.ax"
            t.append({"int16_t": "    return vm_s16(cpu.ax);", "uint16_t": "    return cpu.ax;",
                      "int8_t": "    return vm_s8(cpu.ax);", "uint8_t": "    return (uint8_t)(cpu.ax & 0xFFu);",
                      "int32_t": f"    return vm_s32({v});", "uint32_t": f"    return {v};",
                      "vptr_t": f"    return {v};"}[p.ret])
        return "\n".join(t + ["}\n"])

    def run(self):
        lf = self.lf
        self.winmain = next(a for a, p in lf.core.items() if p.name == "WinMain")
        rts = [lf.rt[a] for a in sorted(lf.rt) if lf.rt[a].name not in X87_BY_HAND]
        lifted, stubs = [], []
        for p in rts:
            lifted.append(self.routine(p))
        code = lf.image(1)[0]
        end = max(o for a in lf.rt for o in lf.model.functions[(1, a & 0xFFFF)].blocks) + 64
        t = ['#include "recomp_rt.h"\n', "/* the segment's bytes: jump tables and constants between the routines */",
             f"static const uint8_t m_code[{end}] = {{"]
        t += ["    " + ",".join(str(b) for b in code[k:k + 32]) + "," for k in range(0, end, 32)]
        t[-1] = "    " + ",".join(str(b) for b in code[(end - 1) // 32 * 32:end])
        t += ["};\n", "static uint16_t m_cs16(uint32_t off)", "{", "    off &= 0xFFFFu;",
              "    return off + 1u < sizeof m_code ? (uint16_t)(m_code[off] | (m_code[off + 1u] << 8)) : 0u;", "}\n"]
        text = "".join(lifted + [self.entry(p) for p in rts])
        for a in sorted(lf.rt):
            if lf.rt[a].far and f"m_{a & 0xFFFF:04X}();" not in text:
                continue                          # by hand, and no recompiled routine calls it
            t.append(f"static void m_{a & 0xFFFF:04X}(void);")
            if lf.rt[a].name in X87_BY_HAND:
                stubs.append(f"static void m_{a & 0xFFFF:04X}(void)   /* {lf.rt[a].name}: x87 */\n{{\n"
                             f"    rc_x87(0x{a:08X}u);\n}}\n")
        t.append("\n/* a near call or jump through a word */\nstatic void m_near(uint16_t to)\n{\n    switch (to) {")
        for a in sorted(lf.rt):
            if not lf.rt[a].far:
                t.append(f"    case 0x{a & 0xFFFF:X}u: m_{a & 0xFFFF:04X}(); break;")
        t.append('    default: vm_fault(VM_FAULT_CALL, VM_PTR(0x1000u, to), "near call to an unknown routine"); break;')
        t.append("    }\n}\n")
        ent = []
        for a in sorted(lf.rt):
            p = lf.rt[a]
            if p.name in X87_BY_HAND - {"__ftol", "pow"}:
                ps = [(ty, n) for ty, n, _s, sc in p.params if sc]
                ent.append(f"{p.ret} {p.cname}(uint32_t ra" + "".join(f", {ty} {n}" for ty, n in ps) + ")\n{\n    (void)ra;\n" +
                           "".join(f"    (void){n};\n" for _t, n in ps) + f"    rc_x87(0x{a:08X}u);\n" +
                           ("" if p.ret == "void" else "    return 0;\n") + "}\n")
            elif p.name not in X87_BY_HAND:
                ent.append(self.entry(p))
        return "\n".join(t + stubs + lifted + ent)


HEADER = """/* {name} - made by claude/port/recomp/recomp.py from the civ.exe of whoever built this copy of civ64.
 * It is derived from that program: do not publish it. */
#include "recomp.h"
"""


# hand-written parts copied next to the generated files
SUPPORT = ("recomp.h", "recomp.c", "recomp_rt.h", "rt_port.c", "rt_fp.c")


def inputs(out):
    """a digest of this script's inputs and of its outputs in `out`"""
    h = hashlib.sha256()
    fs = [os.path.join(HERE, n) for n in sorted(os.listdir(HERE))]
    fs += [os.path.join(HERE, "civdis", n) for n in sorted(os.listdir(os.path.join(HERE, "civdis")))]
    fs += [os.path.join(PORT, *n.split("/")) for n in
           ("core/gen/civ_core.h", "core/gen/civ_api.h", "core/gen/civ_frames.c", "rt/rt_api.h")]
    if os.path.isdir(out):
        fs += [os.path.join(out, n) for n in sorted(os.listdir(out)) if n.startswith("recomp") or n in SUPPORT]
    for f in fs:
        if os.path.isfile(f):
            with open(f, "rb") as fh:
                h.update(os.path.basename(f).encode() + b"\0" + hashlib.sha256(fh.read()).digest())
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser(description="Make civ64's game core from your own civ.exe.")
    ap.add_argument("--exe", required=True, help="civ.exe of Civilization for Windows (832,512 bytes)")
    ap.add_argument("--out", default=os.path.join(PORT, "core"))
    ap.add_argument("--cache", help="the build's cache folder: do nothing when nothing changed since the last run")
    a = ap.parse_args()
    try:
        with open(a.exe, "rb") as fh:
            raw = fh.read()
    except OSError as e:
        sys.exit(f"recomp.py: {e}")
    if hashlib.sha256(raw).hexdigest() != EXE_SHA256:
        sys.exit(f"recomp.py: {a.exe} is not the supported civ.exe ({EXE_SIZE:,} bytes, SHA-256 {EXE_SHA256}); "
                 f"this file has {len(raw):,} bytes.")
    stamp = os.path.join(a.cache, "recomp.stamp") if a.cache else None
    state = inputs(a.out)
    if stamp:
        os.makedirs(a.cache, exist_ok=True)
        shutil.copyfile(os.path.join(HERE, "oob-allowlist.txt"), os.path.join(a.cache, "oob-allowlist.txt"))
        if os.path.exists(stamp) and open(stamp, encoding="ascii").read() == state:
            print("RECOMP_OK unchanged")
            return
    print("recomp.py: making the game core from civ.exe (about half a minute)", flush=True)
    lf = Lifter(a.exe)
    os.makedirs(a.out, exist_ok=True)
    bad = []
    files = {}
    for addr in sorted(lf.core):
        try:
            files.setdefault(addr >> 16, []).append(lf.function(addr))
        except Unsupported as e:
            bad.append(f"{addr >> 16:04X}:{addr & 0xFFFF:04X} {lf.core[addr].name}: {e}")
    try:
        files[0x1000] = [RtLifter(lf).run()]
    except Unsupported as e:
        bad.append(str(e))
    unused = set(lf.patches) - lf.patch_seen
    bad += [f"patch at {u >> 16:04X}:{u & 0xFFFF:04X} not applied" for u in sorted(unused)]
    if bad:
        print("\n".join(bad), file=sys.stderr)
        sys.exit(f"recomp.py: {len(bad)} problems; nothing written")
    for sel, fns in files.items():
        name = f"recomp_{sel:04X}.c"
        with open(os.path.join(a.out, name), "w", encoding="ascii", newline="\n") as fh:
            fh.write(HEADER.format(name=name) + "\n" + "\n".join(fns))
    for name in SUPPORT:
        shutil.copyfile(os.path.join(HERE, name), os.path.join(a.out, name))
    if stamp:
        with open(stamp, "w", encoding="ascii") as fh:
            fh.write(inputs(a.out))
    print(f"RECOMP_OK functions={sum(len(f) for f in files.values())} files={len(files)} out={a.out}")


if __name__ == "__main__":
    main()
