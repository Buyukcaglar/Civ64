"""disasm.py - the relocation-aware recursive-descent disassembler of extension phase D0 (prompt 6.1),
over the root of CIV.EXE (CIV_UNP.EXE's load module, which dosexe.py proves equal to the EXEPACK
decoding of CIV.EXE), its 23 MZ overlays and the drivers MGRAPHIC.EXE and MISC.EXE.  Read-only;
writes under build/dos only.

  python -B gen/dos/disasm.py [--dosdata build/dosdata] [--out build/dos/disasm]

Address notation (docs/dos/EXECUTABLE.md):
  R:ssss:oooo  the root; ssss is a segment relative to the load module, as the relocations give it
  O<n>:oooo    overlay n (1..23), loaded by the overlay manager at the root's overlay area R:2374
  G:ssss:oooo  MGRAPHIC.EXE, relative to its own load module
  M:ssss:oooo  MISC.EXE (signature "MISCOVR.EXE 02-20-89"), relative to its own load module

Control flow (proven by the files, not assumed):
  * a far call or jump (9A/EA) whose segment word is a relocation target goes to that segment; in an
    overlay, a relocated segment value 2374 is the overlay's own area;
  * INT 3Fh followed by an overlay byte (1..23) and an offset word is MS LINK's overlay call: a far
    call to O<n>:offset (5 bytes, as the far call it replaces);
  * `jmp cs:[reg + table]` reads n + 1 near targets from the table (the Microsoft C switch) when,
    within the preceding 8 instructions of the path, `cmp r, n` compares the register that becomes
    the table index (through `xchg`/`mov` between registers and its doubling by `add r, r` or
    `shl r, 1`, with no other write to it) and an unsigned guard limits it (`ja` not taken or `jbe`
    taken on the path: n + 1 entries; `jae` not taken or `jb` taken: n entries); other indirect
    jumps and calls are recorded as unresolved;
  * `loop`, `loope` and `loopne` are conditional jumps like `jcxz` (capstone does not put them in its
    jump group); their targets are followed and shown;
  * INT 20h and INT 21h with AH = 4Ch (AH set by `mov ah, imm` or `mov ax, imm` in the preceding
    instructions of the path, with no later write to AH and no call between) end the program: the
    path stops there;
  * the driver slots: R:0000:0A76 loads a driver (INT 21h AX=4B03) and R:0000:0B70 copies the
    `count` word offsets of its table at 0032h into slots `base`.. of R:0000, 7 bytes apart, with
    the driver's segment (header words 0028h segment, 002Eh base, 0030h count).  Slot i is either
    `jmp far` at 076F+7i or a guarded stub `call 0732` at 076D+7i whose far pointer is at 0770+7i.
    A far call to a slot, or `lcall es:[0770+7i]` (the slot's far pointer) with ES just loaded with
    the relocated segment 0, is a call to driver function i - base: graphics slots 0..51 go to
    MGRAPHIC.EXE (G:0000:table[i]), misc slots 90..97 to MISC.EXE (M:0000:table[i - 90]); sound
    slots 100..110 to the chosen sound driver (labelled only: sound is out of scope);
  * relocated far pointers outside decoded code (a relocated segment word after an offset word
    that is not itself relocated, pointing below DGROUP into a segment the far calls reached, not
    into the middle of a decoded instruction) seed functions, labelled by their data address: the
    C run-time's exit and signal hooks in DGROUP and the timer handler pointer at R:0000:01A3;
  * INT 21h AH=25h (set vector) with DX an immediate and DS loaded from CS in the preceding
    instructions seeds the handler CS:DX, labelled "vector NNh"; INT 33h AX=000Ch (the mouse
    driver's user handler, general knowledge) with DX an immediate or `lea dx, [imm]` and ES
    loaded from CS seeds the handler CS:DX, labelled "mouse handler";
  * an instruction whose bytes would overlap an instruction already decoded at another address
    is not decoded: the path stops and the overlap is recorded (fall-through after a call that
    does not return, data after code), so every byte of a listing belongs to one instruction; a
    path reaching code already decoded under another segment base (the same linear address) stops
    there quietly, so each byte is listed once;
  * every function entry owns its code: a path that reaches another function's entry stops there
    (a fall-through that does not follow a call is recorded as a call of that function; one after
    a call is not, because the call may not return).  An entry found only after another path had
    decoded its code, or after a path had decoded an instruction across it, is found by a further
    pass: the whole disassembly is repeated with the entries of the previous passes known from the
    start, a path stopping at such an entry and an instruction overlapping one not being decoded
    (a proven entry outranks a fall-through), until no new entry appears;
  * last and labelled as heuristic: in the code still not reached, each `push bp; mov bp, sp`
    (55 8B EC, the Microsoft C prologue) not inside a decoded instruction seeds a function whose
    caller is "prologue-scan" (functions called only through tables of near pointers, or dead);
  * far-pointer constants in code: `mov dx, SEG` right after `mov ax, OFF`, or
    `mov word ptr [m + 2], SEG` right after `mov word ptr [m], OFF`, where SEG's word is relocated
    and names a code segment the far calls reached (in an overlay, 2374 is the overlay itself), seed
    functions at SEG:OFF, labelled "farconst" (the callbacks the game passes to its dialog, sort and
    driver-hook routines, and the far pointer called through [D91A] in R:0000); an indirect
    `lcall [m]` whose DS variable m receives far-pointer constants is annotated with them (kind
    "pointer-variable"; a store of a computed value to m would be unseen);
  * port numbers of `in`/`out` and the string forms `ins`/`outs` (with or without `rep`) through DX
    follow, within the preceding 15 instructions of the path,
    the last `mov dx, imm` and the later `mov dl, imm`, `mov dh, imm`, `inc dx`, `dec dx`,
    `add dx, imm` and `sub dx, imm`; any other write to DX, DL or DH, a call or an interrupt in
    between leaves the port unknown ("dx?").
String candidates (`str? '...'` in the listings; "refs" of db.json "strings") are NUL-terminated
printable runs of at least 4 bytes in DGROUP.  A root or overlay instruction without another
cross-reference names one when the run's DGROUP offset (at least 10h) is the 16-bit immediate of
`mov r16, imm16`, `mov m16, imm16` or `push imm16` whose word is not relocated, the displacement
of `lea r16, [disp]`, or the address of a direct memory operand `[disp]` (no base or index
register; no segment override other than DS or SS).  Branch and call operands, relocated words,
displacements with a base or index register, other arithmetic and 8-bit immediates are never
candidates.  A candidate is still a value match: a number equal to a string's offset is reported.
Instruction text is capstone's, except that 98h and 99h are written cbw and cwd (capstone 5.0.7
prints cwde and cdq for them in 16-bit mode).
Outputs: one listing per image (functions in address order, each instruction with its bytes and
cross-references), db.json (functions, callers, callees, overlay calls, unresolved transfers, port
I/O, interrupt numbers, string candidates and their candidate references) and a summary on stdout.
"""
import argparse
import collections
import json
import os
import struct
import sys

import capstone
from capstone import x86

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dosexe  # noqa: E402

OVL_AREA = 0x2374                 # the overlays' relocation segment (exe-map.json; EXECUTABLE.md)
SLOT0 = 0x076F                    # driver slot 0's jmp far in R:0000 (R:0000:0B70)
GUARD = 0x0732                    # the guarded slots' common routine (`call 0732` at 076D+7i)
DRIVERS = (("G", "MGRAPHIC.EXE", 0, 52),     # kind, file, the header's base and count
           ("M", "MISC.EXE", 90, 8))
SOUND_BASE, SOUND_SLOTS = 100, 11 # the *.CVL headers: base 100, count 11
GRP_JUMP, GRP_CALL, GRP_RET, GRP_INT, GRP_IRET = (capstone.CS_GRP_JUMP, capstone.CS_GRP_CALL,
                                                  capstone.CS_GRP_RET, capstone.CS_GRP_INT,
                                                  capstone.CS_GRP_IRET)


def fmt(a):
    if a[0] == "P":
        return "prologue-scan"
    if a[0] == "D":
        return "DGROUP:%04X" % a[2]
    if a[0] == "O":
        return "O%d:%04X" % (a[1], a[2])
    return "%s:%04X:%04X" % a


def parse_addr(text):
    """The inverse of fmt for R, O, G and M addresses."""
    if text.startswith("O"):
        n, off = text[1:].split(":")
        return ("O", int(n), int(off, 16))
    kind, seg, off = text.split(":")
    return (kind, int(seg, 16), int(off, 16))


class Image:
    """A load module: kind R, O (with its overlay number) or G; bytes; relocated word offsets."""

    def __init__(self, kind, num, data, relocs):
        self.kind = kind
        self.num = num
        self.data = data
        self.relocs = relocs              # linear offsets of relocated words in data

    def linear(self, a):
        return a[2] if self.kind == "O" else a[1] * 16 + a[2]

    def addr(self, seg, off):
        return ("O", self.num, off & 0xFFFF) if self.kind == "O" else (self.kind, seg, off & 0xFFFF)

    def seg_of(self, a):
        return OVL_AREA if self.kind == "O" else a[1]


DX_REGS = {"dx", "dl", "dh", "edx"}
AH_REGS = {"ah", "ax", "eax"}
LOOPS = ("loop", "loope", "loopne")   # conditional jumps that capstone does not put in its jump group


def text_of(ins):
    """The instruction text; 98h and 99h without an operand-size prefix are CBW and CWD in 16-bit
    code (capstone 5.0.7 prints the 32-bit names cwde and cdq for them)."""
    if ins.bytes[0] == 0x98:
        return "cbw"
    if ins.bytes[0] == 0x99:
        return "cwd"
    return (ins.mnemonic + " " + ins.op_str).strip()


def family(name):
    """A 16-bit register's name with its 8-bit halves and 32-bit extension."""
    if name in ("ax", "bx", "cx", "dx"):
        return {name, name[0] + "l", name[0] + "h", "e" + name}
    return {name, "e" + name}


def written(ins):
    """The names of the registers ins writes (capstone's access information)."""
    try:
        return {ins.reg_name(r) for r in ins.regs_access()[1]}
    except capstone.CsError:
        return None


class Disassembler:
    def __init__(self, images, known=()):
        self.known = set(known)                           # entries proven by an earlier pass
        self.known_lin = collections.defaultdict(set)     # image key -> their linear starts
        for e in self.known:
            self.known_lin[self.key_of(e)].add(self.image_of_in(images, e).linear(e))
        self.images = images                              # key ('R',0) ('O',n) ('G',0) -> Image
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
        self.md.detail = True
        self.insns = {}                                   # addr -> dict
        self.funcs = {}                                   # entry addr -> dict
        self.callers = collections.defaultdict(set)
        self.unresolved = []
        self.ports = collections.defaultdict(set)         # port -> sites
        self.ints = collections.defaultdict(set)          # int number -> sites
        self.tables = []
        self.driver_fn = {}                               # slot -> (kind, number, address)
        self.far_consts = []                              # (site, (kind, seg, off) or overlay addr)
        self.vectors = []                                 # (site, vector number, handler)
        self.ptr_vars = collections.defaultdict(set)      # DS offset -> far-pointer constants stored
        self.start_at = collections.defaultdict(dict)     # image key -> {linear byte: insn start}
        self.slot_callers = collections.defaultdict(set)
        self.seg_at = {}                                  # root linear -> the segment it was decoded in

    def key_of(self, a):
        return (a[0], a[1] if a[0] == "O" else 0)

    def inside(self, a):
        """True when a falls inside (not at the start of) an instruction already decoded."""
        img = self.image_of(a)
        lin = img.linear(a)
        start = self.start_at[self.key_of(a)].get(lin)
        return start is not None and start != lin

    def image_of(self, a):
        return self.images[(a[0], a[1] if a[0] == "O" else 0)]

    @staticmethod
    def image_of_in(images, a):
        return images[(a[0], a[1] if a[0] == "O" else 0)]

    def decode(self, a):
        img = self.image_of(a)
        lin = img.linear(a)
        if lin < 0 or lin >= len(img.data):
            return None
        chunk = img.data[lin:lin + 16]
        for ins in self.md.disasm(chunk, a[2], count=1):
            return ins
        return None

    def add_func(self, entry, caller=None):
        if caller is not None:
            self.callers[entry].add(caller)
        if entry not in self.funcs:
            img = self.image_of(entry)
            if img.linear(entry) >= len(img.data):
                self.unresolved.append({"site": fmt(caller) if caller else "", "kind": "outside",
                                        "target": fmt(entry)})
                return
            if self.inside(entry):
                self.unresolved.append({"site": fmt(caller) if caller else "", "kind": "inside-instruction",
                                        "target": fmt(entry)})
                return
            self.funcs[entry] = {"callees": set(), "ovl_calls": set(), "size": 0, "insns": 0}
            self.work.append(entry)

    def slot_of(self, t):
        """The slot number when t is a driver slot of R:0000 (plain or guarded), else None."""
        if t[0] != "R" or t[1] != 0:
            return None
        for start in (SLOT0, SLOT0 - 2):
            i, r = divmod(t[2] - start, 7)
            if r == 0 and (i in self.driver_fn or SOUND_BASE <= i < SOUND_BASE + SOUND_SLOTS):
                return i
        return None

    def far_target(self, img, a, lin_seg_word, off):
        """The far target of a 9A/EA at a: (target, ok)."""
        if lin_seg_word not in img.relocs:
            return None
        seg = struct.unpack_from("<H", img.data, lin_seg_word)[0]
        if img.kind == "O" and seg == OVL_AREA:
            return ("O", img.num, off)
        if img.kind == "O":
            return ("R", seg, off)
        if img.kind == "R" and seg == OVL_AREA:
            return ("R", seg, off)                        # recorded as a call into the area
        return (img.kind, seg, off)

    def run(self, seeds):
        self.work = []
        for s in seeds:
            self.add_func(s)
        while self.work:
            entry = self.work.pop()
            self.walk(entry)

    def walk(self, entry):
        img = self.image_of(entry)
        f = self.funcs[entry]
        todo = [(entry, ())]
        seen = set()
        while todo:
            a, hist = todo.pop()
            while True:
                if a in seen:
                    break
                if a != entry and (a in self.funcs or a in self.known):
                    if hist and not ({GRP_CALL, GRP_INT} & set(hist[-1].groups)):
                        f["callees"].add(a)               # falls through into another function
                        self.callers[a].add(entry)
                    break                                 # its code is listed under its own entry
                if a in self.insns and self.insns[a]["func"] != entry:
                    break                                 # shared code: another function's
                ins = self.decode(a)
                lin = img.linear(a)
                if ins is None:
                    self.unresolved.append({"site": fmt(a), "kind": "undecodable", "target": ""})
                    break
                cover = self.start_at[self.key_of(a)]
                if cover.get(lin) == lin:
                    break                                 # decoded already, under another segment base
                size = 5 if ins.bytes[0] == 0xCD and ins.bytes[1] == 0x3F else ins.size
                clash = [cover[b] for b in range(lin, lin + size) if b in cover and cover[b] != lin]
                if not clash:
                    clash = [b for b in range(lin + 1, lin + size) if b in self.known_lin[self.key_of(a)]]
                if clash:
                    self.unresolved.append({"site": fmt(a), "kind": "overlap",
                                            "target": "decoded at linear %X" % clash[0]})
                    break
                for b in range(lin, lin + size):
                    cover[b] = lin
                if a[0] == "R":
                    self.seg_at[lin] = a[1]
                seen.add(a)
                rec = {"func": entry, "size": ins.size, "bytes": bytes(ins.bytes).hex(" "),
                       "text": text_of(ins), "xref": ""}
                self.insns[a] = rec
                f["insns"] += 1
                f["size"] += ins.size
                hist = (hist + (ins,))[-16:]               # 8 for the rules, 16 for ports
                nxt = img.addr(img.seg_of(a), a[2] + ins.size)
                groups = set(ins.groups)
                op0 = ins.operands[0] if ins.operands else None
                # INT 3Fh overlay call: CD 3F nn oooo
                if ins.bytes[0] == 0xCD and ins.bytes[1] == 0x3F:
                    n = img.data[lin + 2]
                    off = struct.unpack_from("<H", img.data, lin + 3)[0]
                    rec["size"] = 5
                    rec["bytes"] = img.data[lin:lin + 5].hex(" ")
                    f["size"] += 3
                    if 1 <= n <= 23 and ("O", n) in self.images:
                        t = ("O", n, off)
                        rec["text"] = "int 3fh ; overlay call"
                        rec["xref"] = "-> " + fmt(t)
                        f["ovl_calls"].add(t)
                        self.add_func(t, entry)
                    else:
                        self.unresolved.append({"site": fmt(a), "kind": "int3f", "target": "%02X" % n})
                    a = img.addr(img.seg_of(a), a[2] + 5)
                    continue
                if GRP_INT in groups:
                    num = op0.imm if op0 is not None and op0.type == x86.X86_OP_IMM else -1
                    self.ints[num].add(fmt(a))
                    if num == 0x21:
                        self.set_vector(img, a, hist[-8:], rec)
                    elif num == 0x33:
                        self.mouse_handler(img, a, hist[-8:], rec)
                    if num == 0x20 or (num == 0x21 and self.ah_of(hist[-8:]) == 0x4C):
                        break                             # program exit
                    a = nxt
                    continue
                if ins.mnemonic.split()[-1] in ("in", "out", "insb", "insw", "outsb", "outsw"):
                    port = self.port_of(ins, hist)
                    self.ports[port].add(fmt(a))
                if ins.mnemonic == "mov" and len(hist) >= 2 and ins.size >= 3 and lin + ins.size - 2 in img.relocs:
                    self.far_const(img, a, ins, hist[-2], lin)
                if GRP_RET in groups or GRP_IRET in groups:
                    break
                if ins.mnemonic in ("lcall", "ljmp") and op0 is not None and op0.type == x86.X86_OP_IMM:
                    t = self.far_target(img, a, lin + ins.size - 2, struct.unpack_from(
                        "<H", img.data, lin + 1)[0])
                    if t is None:
                        self.unresolved.append({"site": fmt(a), "kind": "far-unrelocated",
                                                "target": ins.op_str})
                    else:
                        slot = self.slot_of(t)
                        if slot in self.driver_fn:
                            kind, num, g = self.driver_fn[slot]
                            rec["xref"] = "-> %s = driver %s#%d %s" % (fmt(t), kind, num, fmt(g))
                            f["callees"].add(g)
                            self.slot_callers[slot].add(entry)
                            self.callers[g].add(entry)
                        elif slot is not None:
                            rec["xref"] = "-> %s = sound driver #%d" % (fmt(t), slot - SOUND_BASE)
                            self.slot_callers[slot].add(entry)
                        else:
                            rec["xref"] = "-> " + fmt(t)
                            f["callees"].add(t)
                            self.add_func(t, entry)
                    if ins.mnemonic == "ljmp":
                        break
                    a = nxt
                    continue
                if GRP_CALL in groups:
                    if op0 is not None and op0.type == x86.X86_OP_IMM:
                        t = img.addr(img.seg_of(a), op0.imm)
                        rec["xref"] = "-> " + fmt(t)
                        f["callees"].add(t)
                        self.add_func(t, entry)
                    elif not self.slot_pointer_call(img, a, ins, hist[-8:], rec, f, entry):
                        self.unresolved.append({"site": fmt(a), "kind": "indirect-call",
                                                "target": ins.op_str})
                    a = nxt
                    continue
                if GRP_JUMP in groups or ins.mnemonic in LOOPS:
                    if op0 is not None and op0.type == x86.X86_OP_IMM:
                        t = img.addr(img.seg_of(a), op0.imm)
                        rec["xref"] = "-> " + fmt(t)
                        if (t in self.funcs or t in self.known) and t != entry:
                            f["callees"].add(t)           # a tail jump to a function
                            self.callers[t].add(entry)
                        elif t not in seen:
                            todo.append((t, hist))
                        if ins.mnemonic == "jmp":
                            break
                        a = nxt
                        continue
                    targets = self.jump_table(img, a, ins, hist[-8:])
                    if targets is None:
                        self.unresolved.append({"site": fmt(a), "kind": "indirect-jump",
                                                "target": ins.op_str})
                    else:
                        rec["xref"] = "table %d" % len(targets)
                        for t in targets:
                            if t not in seen:
                                todo.append((t, ()))
                    break
                a = nxt

    def slot_pointer_call(self, img, a, ins, hist, rec, f, entry):
        """`lcall es:[0770+7i]` after `mov ax, SEG 0 (relocated)` and `mov es, ax`: driver slot i."""
        op = ins.operands[0] if ins.operands else None
        if ins.mnemonic != "lcall" or op is None or op.type != x86.X86_OP_MEM or img.kind != "R":
            return False
        m = op.mem
        if m.segment != x86.X86_REG_ES or m.base != 0 or m.index != 0:
            return False
        i, r = divmod((m.disp & 0xFFFF) - (SLOT0 + 1), 7)
        if r != 0 or not (i in self.driver_fn or SOUND_BASE <= i < SOUND_BASE + SOUND_SLOTS):
            return False
        prev = list(hist[:-1])
        for k in range(len(prev) - 1, 0, -1):
            if prev[k].mnemonic == "mov" and prev[k].op_str == "es, ax":
                p = prev[k - 1]
                plin = img.linear(img.addr(img.seg_of(a), p.address))
                if p.mnemonic == "mov" and p.op_str == "ax, 0" and plin + 1 in img.relocs:
                    break
                return False
        else:
            return False
        if i in self.driver_fn:
            kind, num, g = self.driver_fn[i]
            rec["xref"] = "-> slot %d pointer = driver %s#%d %s" % (i, kind, num, fmt(g))
            f["callees"].add(g)
            self.callers[g].add(entry)
        else:
            rec["xref"] = "-> slot %d pointer = sound driver #%d" % (i, i - SOUND_BASE)
        self.slot_callers[i].add(entry)
        return True

    def far_const(self, img, a, ins, prev, lin):
        """Record SEG:OFF when ins moves a relocated SEG next to prev's immediate OFF (see above)."""
        ops, pops = ins.operands, prev.operands
        if len(ops) != 2 or len(pops) != 2 or ops[1].type != x86.X86_OP_IMM or pops[1].type != x86.X86_OP_IMM:
            return
        if prev.mnemonic != "mov":
            return
        if ops[0].type == x86.X86_OP_REG:
            if ops[0].reg != x86.X86_REG_DX or pops[0].type != x86.X86_OP_REG or pops[0].reg != x86.X86_REG_AX:
                return
        elif ops[0].type == x86.X86_OP_MEM:
            m, pm = ops[0].mem, pops[0].mem if pops[0].type == x86.X86_OP_MEM else None
            if pm is None or (m.base, m.index, m.segment) != (pm.base, pm.index, pm.segment) or \
                    (m.disp - pm.disp) & 0xFFFF != 2:
                return
        else:
            return
        seg = struct.unpack_from("<H", img.data, lin + ins.size - 2)[0]
        off = pops[1].imm & 0xFFFF
        t = ("O", img.num, off) if img.kind == "O" and seg == OVL_AREA else (img.kind if img.kind != "O" else "R", seg, off)
        self.far_consts.append((a, t))
        if ops[0].type == x86.X86_OP_MEM and ops[0].mem.base == 0 and ops[0].mem.index == 0 and \
                ops[0].mem.segment in (0, x86.X86_REG_DS):
            self.ptr_vars[(pops[0].mem.disp & 0xFFFF)].add(t)

    def set_vector(self, img, a, hist, rec):
        """INT 21h AH=25h with DX immediate and DS = CS: seed the handler (see the module notes)."""
        ah = al = dx = None
        ds_cs = False
        prev = list(hist[:-1])
        for k, p in enumerate(prev):
            ops = p.operands
            t = p.mnemonic + " " + p.op_str
            if p.mnemonic == "mov" and len(ops) == 2 and ops[1].type == x86.X86_OP_IMM:
                if p.op_str.startswith("ah, "):
                    ah = ops[1].imm
                elif p.op_str.startswith("al, "):
                    al = ops[1].imm
                elif p.op_str.startswith("ax, "):
                    ah, al = ops[1].imm >> 8, ops[1].imm & 0xFF
                elif p.op_str.startswith("dx, "):
                    dx = ops[1].imm
            elif p.op_str.startswith("dx,") or p.op_str.startswith("dx ") or p.op_str == "dx":
                if not (p.mnemonic == "mov" and p.op_str == "dx, cs"):
                    dx = None
            if t == "pop ds" and k > 0 and (prev[k - 1].mnemonic + " " + prev[k - 1].op_str) == "push cs":
                ds_cs = True
            elif t == "mov ds, dx" and k > 0 and (prev[k - 1].mnemonic + " " + prev[k - 1].op_str) == "mov dx, cs":
                ds_cs = True
            elif p.op_str.startswith("ds,") or t == "pop ds" or t.startswith("lds "):
                ds_cs = False
        if ah != 0x25 or dx is None or not ds_cs:
            return
        t = img.addr(img.seg_of(a), dx)
        rec["xref"] = "set vector %s -> %s" % ("%02Xh" % al if al is not None else "?", fmt(t))
        self.vectors.append((a, al, t))
        self.add_func(t, a)

    def mouse_handler(self, img, a, hist, rec):
        """INT 33h AX=000Ch with ES = CS and DX immediate: seed the user handler (module notes)."""
        ax = dx = None
        es_cs = False
        prev = list(hist[:-1])
        for k, p in enumerate(prev):
            ops = p.operands
            t = p.mnemonic + " " + p.op_str
            before = (prev[k - 1].mnemonic + " " + prev[k - 1].op_str) if k > 0 else ""
            if p.mnemonic == "mov" and len(ops) == 2 and ops[1].type == x86.X86_OP_IMM and p.op_str.startswith("ax, "):
                ax = ops[1].imm
            elif p.op_str.startswith("ax,") or p.op_str == "ax":
                ax = None
            if p.mnemonic == "mov" and len(ops) == 2 and ops[1].type == x86.X86_OP_IMM and p.op_str.startswith("dx, "):
                dx = ops[1].imm
            elif p.mnemonic == "lea" and p.op_str.startswith("dx, ") and ops[1].mem.base == 0 and ops[1].mem.index == 0:
                dx = ops[1].mem.disp & 0xFFFF
            elif p.op_str.startswith("dx,") or p.op_str == "dx":
                dx = None
            if t == "pop es" and before == "push cs":
                es_cs = True
            elif t == "mov es, dx" and before == "mov dx, cs":
                es_cs = True
            elif p.op_str.startswith("es,") or t == "pop es" or t.startswith("les "):
                es_cs = False
        if ax != 0x0C or dx is None or not es_cs:
            return
        t = img.addr(img.seg_of(a), dx)
        rec["xref"] = "mouse user handler -> %s" % fmt(t)
        self.vectors.append((a, 0x33, t))
        self.add_func(t, a)

    @staticmethod
    def ah_of(hist):
        """AH before the last instruction of hist, when the path sets it to a constant (else None)."""
        for p in reversed(hist[:-1]):
            ops = p.operands
            if p.mnemonic == "mov" and len(ops) == 2 and ops[0].type == x86.X86_OP_REG and \
                    ops[1].type == x86.X86_OP_IMM:
                if ops[0].reg == x86.X86_REG_AH:
                    return ops[1].imm & 0xFF
                if ops[0].reg == x86.X86_REG_AX:
                    return (ops[1].imm >> 8) & 0xFF
            w = written(p)
            if w is None or w & AH_REGS or {GRP_CALL, GRP_INT} & set(p.groups):
                return None
        return None

    def port_of(self, ins, hist):
        ops = ins.operands
        for op in ops:
            if op.type == x86.X86_OP_IMM:
                return "%02Xh" % op.imm
        steps = []                                        # changes of DX after its last load, latest first
        for prev in reversed(hist[:-1]):
            po = prev.operands
            r0 = po[0].reg if po and po[0].type == x86.X86_OP_REG else None
            imm = po[1].imm if len(po) == 2 and po[1].type == x86.X86_OP_IMM else None
            if prev.mnemonic == "mov" and imm is not None and r0 == x86.X86_REG_DX:
                v = imm & 0xFFFF
                for kind, x in reversed(steps):
                    if kind == "dl":
                        v = (v & 0xFF00) | (x & 0xFF)
                    elif kind == "dh":
                        v = (v & 0x00FF) | ((x & 0xFF) << 8)
                    else:
                        v = (v + x) & 0xFFFF
                return "%Xh" % v
            if prev.mnemonic == "mov" and imm is not None and r0 in (x86.X86_REG_DL, x86.X86_REG_DH):
                steps.append(("dl" if r0 == x86.X86_REG_DL else "dh", imm))
                continue
            if prev.mnemonic in ("inc", "dec") and r0 == x86.X86_REG_DX and len(po) == 1:
                steps.append(("add", 1 if prev.mnemonic == "inc" else -1))
                continue
            if prev.mnemonic in ("add", "sub") and r0 == x86.X86_REG_DX and imm is not None:
                steps.append(("add", imm if prev.mnemonic == "add" else -imm))
                continue
            w = written(prev)
            if w is None or w & DX_REGS or {GRP_CALL, GRP_INT} & set(prev.groups):
                break
        return "dx?"

    def jump_table(self, img, a, ins, hist):
        op = ins.operands[0] if ins.operands else None
        if op is None or op.type != x86.X86_OP_MEM or op.mem.segment != x86.X86_REG_CS:
            return None
        if op.mem.index != 0 or op.mem.base == 0:
            return None
        count = None
        reg = op.mem.base                                 # the register that indexes the table
        limit = None                                      # entries allowed by the unsigned guard
        path = list(hist)
        for k in range(len(path) - 2, -1, -1):
            p, after = path[k], path[k + 1]
            po = p.operands
            regs = [o.reg for o in po if o.type == x86.X86_OP_REG]
            if p.mnemonic == "cmp" and len(po) == 2 and po[0].type == x86.X86_OP_REG and \
                    po[0].reg == reg and po[1].type == x86.X86_OP_IMM:
                n = po[1].imm & 0xFFFF
                if limit is not None:
                    count = n + 1 if limit == "above" else n
                break
            if p.mnemonic in ("ja", "jbe", "jae", "jb") and po and po[0].type == x86.X86_OP_IMM:
                taken = after.address == (po[0].imm & 0xFFFF)
                if (p.mnemonic, taken) in (("ja", False), ("jbe", True)):
                    limit = "above"
                elif (p.mnemonic, taken) in (("jae", False), ("jb", True)):
                    limit = "below"
                else:
                    return None
                continue
            if p.mnemonic == "xchg" and len(regs) == 2 and reg in regs:
                reg = regs[1] if regs[0] == reg else regs[0]
                continue
            if p.mnemonic == "mov" and len(regs) == 2 and regs[0] == reg:
                reg = regs[1]
                continue
            if (p.mnemonic == "add" and regs == [reg, reg]) or \
                    (p.mnemonic == "shl" and regs[:1] == [reg] and len(po) == 2 and
                     po[1].type == x86.X86_OP_IMM and po[1].imm == 1):
                continue                                  # the index doubled for word entries
            w = written(p)
            if w is None or family(p.reg_name(reg)) & w or (GRP_JUMP in p.groups and p.mnemonic != "jmp"):
                return None
        if count is None or count > 256:
            return None
        seg = img.seg_of(a)
        base = op.mem.disp & 0xFFFF
        out = []
        for i in range(count):
            lin = img.linear(img.addr(seg, base + 2 * i))
            if lin + 2 > len(img.data):
                return None
            out.append(img.addr(seg, struct.unpack_from("<H", img.data, lin)[0]))
        self.tables.append({"site": fmt(a), "table": fmt(img.addr(seg, base)), "entries": count})
        return out


def strings_of(data, base, end, minlen=4):
    """NUL-terminated printable runs in data[base:end]: {offset from base: text}."""
    out = {}
    i = base
    while i < end:
        j = i
        while j < end and (0x20 <= data[j] < 0x7F or data[j] in (9, 10, 13)):
            j += 1
        if j < end and data[j] == 0 and j - i >= minlen:
            out[i - base] = data[i:j].decode("latin-1")
            i = j + 1
        else:
            i = j + 1
    return out


def find_dgroup(d, entry):
    """The segment the entry path loads into DS from a relocated immediate (Microsoft C start-up)."""
    img = d.image_of(entry)
    a = entry
    last = None                                           # AX when it holds a relocated immediate
    for _ in range(200):
        ins = d.decode(a)
        if ins is None:
            return None
        if ins.mnemonic == "mov" and ins.op_str.endswith(", ax") and ins.op_str.startswith("ds"):
            return last
        if ins.mnemonic == "mov" and ins.op_str.startswith("ax, ") and ins.operands[1].type == x86.X86_OP_IMM:
            lin = img.linear(a)
            last = struct.unpack_from("<H", img.data, lin + 1)[0] if lin + 1 in img.relocs else None
        else:
            w = written(ins)
            if w is None or w & family("ax"):
                last = None
        a = img.addr(img.seg_of(a), a[2] + ins.size)
    return None


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    port = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    ap.add_argument("--out", default=os.path.join(port, "build", "dos", "disasm"))
    args = ap.parse_args(argv)
    unp = open(os.path.join(args.dosdata, "CIV_UNP.EXE"), "rb").read()
    root = dosexe.parse_mz(unp)
    images = {("R", 0): Image("R", 0, dosexe.load_module(unp, root),
                              {s * 16 + o for s, o in root["relocations"]})}
    for o in dosexe.overlays(unp, root["image_end"]):
        rel = set()
        for s, off in o["relocations"]:
            if s != OVL_AREA:
                raise SystemExit("overlay %d: relocation segment %04X, not the area" % (o["index"], s))
            rel.add(off)
        images[("O", o["index"])] = Image("O", o["index"], dosexe.load_module(unp, o), rel)
    driver_fn = {}
    for kind, name, want_base, want_count in DRIVERS:
        raw = open(os.path.join(args.dosdata, name), "rb").read()
        h = dosexe.parse_mz(raw)
        img = Image(kind, 0, dosexe.load_module(raw, h), {s * 16 + o for s, o in h["relocations"]})
        images[(kind, 0)] = img
        base, count = struct.unpack_from("<HH", img.data, 0x2E)
        if (base, count) != (want_base, want_count):
            raise SystemExit("%s: base %d count %d, not %d and %d" % (name, base, count, want_base, want_count))
        for i in range(count):
            driver_fn[base + i] = (kind, i, (kind, 0, struct.unpack_from("<H", img.data, 0x32 + 2 * i)[0]))
    entry = ("R", root["cs"], root["ip"])
    known = set()
    for npass in range(1, 6):
        d, dgroup, farconst, prologue, data_ptrs = disassemble(images, driver_fn, entry, known)
        late = {e for e in d.funcs if d.insns.get(e, {}).get("func") != e} - known
        if not late:
            break
        known |= late
    lost = sorted(fmt(e) for e in known if e not in d.funcs)
    if lost:
        raise SystemExit("entries of an earlier pass not found again: " + " ".join(lost))
    write_outputs(args, images, d, dgroup, farconst, prologue, data_ptrs, npass, known)
    return 0


def disassemble(images, driver_fn, entry, known):
    """One whole pass from the root's entry, the driver tables and the further seeds (docstring)."""
    d = Disassembler(images, known)
    d.driver_fn = dict(driver_fn)
    d.run([entry])
    dgroup = find_dgroup(d, entry)
    rimg = images[("R", 0)]
    code_segs = {a[1] for a in d.funcs if a[0] == "R"}
    farconst = []                                         # (site, target) taken as seeds
    done = [0]

    def settle():
        """Walk the queued functions, then the far-pointer constants they revealed, to a fixed point."""
        while True:
            while d.work:
                d.walk(d.work.pop())
            if done[0] >= len(d.far_consts):
                return
            site, t = d.far_consts[done[0]]
            done[0] += 1
            if t[0] == "R" and (t[1] not in code_segs or t[1] * 16 + t[2] >= dgroup * 16):
                continue                                  # a far data pointer
            farconst.append((site, t))
            d.add_func(t, site)

    d.work = []
    for slot, (kind, num, g) in sorted(d.driver_fn.items()):
        d.add_func(g)
        d.callers[g].add(("R", 0, SLOT0 + 7 * slot))
    guard = ("R", 0, GUARD)                               # the guarded slots' `call 0732`
    d.add_func(guard)
    d.callers[guard].add(("R", 0, SLOT0 - 2))
    settle()
    # the heuristic prologue scan (labelled), before the relocated pointers so that a relocated
    # immediate inside code it reaches is not taken for a pointer
    prologue = []
    for key in sorted(images, key=lambda k: (k[0], k[1])):
        img = images[key]
        if key[0] in ("G", "M"):
            continue
        end = min(len(img.data), OVL_AREA * 16) if key[0] == "R" else len(img.data)
        cover = d.start_at[key]
        at = img.data.find(b"\x55\x8b\xec", 0, end)
        while at >= 0:
            if at not in cover:
                if key[0] == "R":
                    # the segment of the nearest code decoded below, as the code there uses it
                    below = next((x for x in range(at - 1, max(at - 0x2000, -1), -1) if x in d.seg_at), None)
                    seg = d.seg_at[below] if below is not None else at >> 4
                    t = ("R", seg, at - seg * 16) if at - seg * 16 < 0x10000 else ("R", at >> 4, at & 15)
                else:
                    t = ("O", key[1], at)
                prologue.append(t)
                d.add_func(t)
                d.callers[t].add(("P", 0, 0))
                settle()
            at = img.data.find(b"\x55\x8b\xec", at + 1, end)
    data_ptrs = []
    rcover = d.start_at[("R", 0)]
    for lin in sorted(rimg.relocs):
        if lin < 3 or lin - 2 in rimg.relocs or any(x in rcover for x in range(lin - 2, lin + 2)):
            continue                                      # code, or a table of segments
        if lin < dgroup * 16 and (rimg.data[lin - 3] in (0x9A, 0xEA) or 0xB8 <= rimg.data[lin - 1] <= 0xBF):
            continue                                      # a far call or jump, or mov r16, SEG, in code not reached
        seg = struct.unpack_from("<H", rimg.data, lin)[0]
        off = struct.unpack_from("<H", rimg.data, lin - 2)[0]
        if seg in code_segs and seg * 16 + off < dgroup * 16:
            at = lin - 2
            label = ("D", 0, at - dgroup * 16) if at >= dgroup * 16 else (
                ("R", seg, at - seg * 16) if 0 <= at - seg * 16 < 0x10000 else ("R", at >> 4, at & 15))
            data_ptrs.append((("R", seg, off), label))
            d.add_func(("R", seg, off))
            d.callers[("R", seg, off)].add(label)
            settle()
    still = []
    for u in d.unresolved:
        if u["kind"] == "indirect-call" and u["target"].startswith("[0x") and u["target"].endswith("]"):
            ts = d.ptr_vars.get(int(u["target"][1:-1], 16), set())
            if ts:
                names = sorted(fmt(t) for t in ts)
                site = parse_addr(u["site"])
                d.insns[site]["xref"] = "-> %s (the far-pointer constants stored there)" % " or ".join(names)
                u = dict(u, kind="pointer-variable", resolved=names)
        still.append(u)
    d.unresolved = still
    return d, dgroup, farconst, prologue, data_ptrs


def string_candidate(d, a, rec):
    """The DGROUP offset an instruction names as a string candidate (module notes), else None."""
    if rec["xref"]:
        return None
    img = d.image_of(a)
    ins = d.decode(a)
    if ins is None:
        return None
    ops = ins.operands
    lin = img.linear(a)
    if {GRP_JUMP, GRP_CALL, GRP_RET, GRP_INT} & set(ins.groups):
        return None                                       # branch operands are never strings
    if ins.mnemonic in ("mov", "push") and ops and ops[-1].type == x86.X86_OP_IMM and ops[-1].size == 2 and \
            (ins.mnemonic == "push" and len(ops) == 1 and ins.opcode[0] == 0x68 or
             ins.mnemonic == "mov" and len(ops) == 2 and ops[0].size == 2):
        if lin + ins.size - 2 in img.relocs:
            return None                                   # a segment value
        return ops[-1].imm & 0xFFFF
    if ins.mnemonic == "lea" and len(ops) == 2 and ops[1].type == x86.X86_OP_MEM and \
            ops[1].mem.base == 0 and ops[1].mem.index == 0:
        return ops[1].mem.disp & 0xFFFF
    for op in ops:
        if op.type == x86.X86_OP_MEM and op.mem.base == 0 and op.mem.index == 0 and \
                op.mem.segment in (0, x86.X86_REG_DS, x86.X86_REG_SS):
            return op.mem.disp & 0xFFFF
    return None


def write_outputs(args, images, d, dgroup, farconst, prologue, data_ptrs, npass, known):
    rimg = images[("R", 0)]
    strings = {}
    if dgroup is not None:
        strings = strings_of(rimg.data, dgroup * 16, len(rimg.data))
    refs = collections.defaultdict(list)
    for a, rec in sorted(d.insns.items()):
        if a[0] in ("G", "M"):
            continue
        v = string_candidate(d, a, rec)
        if v is not None and v in strings and v >= 0x10:
            refs[v].append(fmt(a))
            rec["xref"] = "str? %r" % strings[v][:40]
    os.makedirs(args.out, exist_ok=True)
    by_image = collections.defaultdict(list)
    for a in d.insns:
        by_image[(a[0], a[1] if a[0] == "O" else 0)].append(a)
    for key, addrs in sorted(by_image.items(), key=lambda kv: (kv[0][0], kv[0][1])):
        name = {"R": "root", "G": "mgraphic", "M": "misc"}.get(key[0]) or "ovl%02d" % key[1]
        with open(os.path.join(args.out, name + ".lst"), "w", encoding="utf-8", newline="\n") as f:
            for a in sorted(addrs):
                if a in d.funcs:
                    fn = d.funcs[a]
                    f.write("\n; ---- function %s  (%d insns, %d bytes; callers: %s)\n" % (
                        fmt(a), fn["insns"], fn["size"],
                        " ".join(sorted(fmt(c) for c in d.callers[a])) or "-"))
                rec = d.insns[a]
                f.write("%-14s %-24s %-40s %s\n" % (fmt(a), rec["bytes"], rec["text"], rec["xref"]))
    db = {
        "dgroup": "%04X" % dgroup if dgroup is not None else None,
        "functions": {fmt(a): {"insns": v["insns"], "bytes": v["size"],
                               "callers": sorted(fmt(c) for c in d.callers[a]),
                               "callees": sorted(fmt(c) for c in v["callees"]),
                               "overlay_calls": sorted(fmt(c) for c in v["ovl_calls"])}
                      for a, v in sorted(d.funcs.items())},
        "driver_slots": {"%d" % k: {
            "slot": fmt(("R", 0, SLOT0 + 7 * k)),
            "function": ("%s#%d" % d.driver_fn[k][:2]) if k in d.driver_fn else "S#%d" % (k - SOUND_BASE),
            "target": fmt(d.driver_fn[k][2]) if k in d.driver_fn else "sound driver",
            "callers": sorted(fmt(c) for c in v)} for k, v in sorted(d.slot_callers.items())},
        "data_pointer_seeds": [{"at": fmt(at), "target": fmt(t)} for t, at in data_ptrs],
        "vector_installs": [{"site": fmt(a), "vector": "%02Xh" % n if n is not None else "?",
                             "handler": fmt(t)} for a, n, t in d.vectors],
        "far_constant_seeds": [{"site": fmt(a), "target": fmt(t)} for a, t in farconst],
        "prologue_scan_seeds": [fmt(t) for t in prologue],
        "unresolved": d.unresolved,
        "jump_tables": d.tables,
        "ports": {p: sorted(s) for p, s in sorted(d.ports.items())},
        "interrupts": {"%02Xh" % n: sorted(s) for n, s in sorted(d.ints.items())},
        "strings": {"%04X" % o: {"text": t, "refs": refs.get(o, [])} for o, t in sorted(strings.items())},
    }
    with open(os.path.join(args.out, "db.json"), "w", encoding="utf-8") as f:
        json.dump(db, f, indent=1)
    cov = {}
    for key, img in images.items():
        covered = set()
        for a in by_image.get(key, []):
            lin = img.linear(a)
            covered.update(range(lin, lin + d.insns[a]["size"]))
        cov[key] = (len(covered), len(img.data))
    kinds = collections.Counter(u["kind"] for u in d.unresolved)
    print("passes %d (entries made known by a later pass: %s)" % (
        npass, " ".join(sorted(fmt(e) for e in known)) or "none"))
    print("functions %d, instructions %d; DGROUP %s; strings %d (%d with candidate refs, %d references)" % (
        len(d.funcs), len(d.insns), db["dgroup"], len(strings), len(refs), sum(len(v) for v in refs.values())))
    print("code bytes: root %d of %d below the overlay area R:%04X; overlays %d of %d; mgraphic %d of %d; "
          "misc %d of %d" % (
              cov[("R", 0)][0], OVL_AREA * 16, OVL_AREA,
              sum(v[0] for k, v in cov.items() if k[0] == "O"), sum(v[1] for k, v in cov.items() if k[0] == "O"),
              cov[("G", 0)][0], cov[("G", 0)][1], cov[("M", 0)][0], cov[("M", 0)][1]))
    print("unresolved:", dict(kinds), "; jump tables", len(d.tables))
    print("ports:", " ".join(sorted(d.ports)), "; interrupts:", " ".join("%02Xh" % n for n in sorted(d.ints)))
    print("DISASM_OK")


if __name__ == "__main__":
    sys.exit(main())
