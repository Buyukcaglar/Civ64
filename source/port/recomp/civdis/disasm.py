"""Relocation-aware recursive-descent disassembler for 16-bit NE code segments.

Model building only (no rendering).  Produces:
  * insns[seg][off]      decoded instruction records
  * functions            entry points with discovery reasons, blocks, extents
  * xrefs                near/far calls, jumps, API calls, data references
  * jump tables / data islands inside code segments
  * DGROUP / far-data references and string candidates
"""
from __future__ import annotations

import capstone
from capstone import x86_const as X

from .ne import NEFile, fmt_addr, selector
from .win16api import api_name, api_info

PREFIXES = {0x26, 0x2E, 0x36, 0x3E, 0x64, 0x65, 0x66, 0x67, 0xF0, 0xF2, 0xF3}
SEGREG = {X.X86_REG_ES: "es", X.X86_REG_CS: "cs", X.X86_REG_SS: "ss", X.X86_REG_DS: "ds"}
JCC = set(range(0x70, 0x80))
WRITE_MNEM = {"mov", "movsb", "movsw", "stosb", "stosw", "pop", "les", "lds"}
RMW_MNEM = {"add", "sub", "adc", "sbb", "and", "or", "xor", "inc", "dec", "neg", "not",
            "shl", "shr", "sar", "sal", "rol", "ror", "rcl", "rcr", "xchg"}
FPU_STORE = {"fst", "fstp", "fist", "fistp", "fstsw", "fnstsw", "fstcw", "fnstcw", "fbstp"}

# Windows prolog byte patterns (MSC /Gw and friends)
PROLOGS = [
    (bytes.fromhex("8cd89045558bec1e8ed8"), "win_far_ds"),      # mov ax,ds; nop; inc bp; push bp; mov bp,sp; push ds; mov ds,ax
    (bytes.fromhex("1e589045558bec1e8ed8"), "win_far_ds2"),     # push ds; pop ax; nop; ...
    (bytes.fromhex("45558bec1e8ed8"), "win_far"),               # inc bp; push bp; mov bp,sp; push ds; mov ds,ax
    (bytes.fromhex("45558bec"), "far_bp"),                      # inc bp; push bp; mov bp,sp (far frame, no DS load)
    (bytes.fromhex("558bec"), "near_bp"),                       # push bp; mov bp,sp
    (bytes.fromhex("c8"), "enter"),
]


# Entry points that only a data table or RTL knowledge reveals (verified by inspecting bytes).
MANUAL_SEEDS = [
    (1, 0x17D8, "rtl_startup_table@1420:511C (near, priority 2: stream table init)"),
    (1, 0x41B0, "rtl_startup_table@1420:5128 (near, priority 1: WIN87EM init)"),
    (1, 0x41A7, "rtl_exit_table@1420:5140 (near, priority 1: WIN87EM termination)"),
    (1, 0x0221, "rtl_hook_table@1420:5114 (printf float conversion)"),
    (1, 0x03BC, "rtl_hook_table@1420:5116 (scanf float conversion)"),
    (1, 0x06CF, "rtl_hook_table@1420:5118 (scanf float result)"),
    (1, 0x06C7, "rtl_hook_table@1420:511A (scanf float pop)"),
    (1, 0x0A93, "rtl_entry_stub (x87 trig entry, mov cl,0)"),
    (1, 0x0A97, "rtl_entry_stub (x87 trig entry, mov cl,2)"),
    (1, 0x0A9B, "rtl_entry_stub (x87 trig entry, mov cl,4)"),
    (1, 0x0B90, "rtl_entry_stub (x87 atan entry)"),
    (1, 0x0BFE, "rtl_entry_stub (x87 log entry)"),
    (1, 0x0C73, "rtl_entry_stub (x87 exp entry)"),
    (1, 0x1309, "rtl_entry_stub (_c_exit)"),
    (1, 0x143A, "rtl_entry_stub (long modulo helper entry)"),
    (1, 0x14D1, "rtl_entry_stub (long shift helper near entry)"),
]


class Insn:
    __slots__ = ("seg", "off", "size", "raw", "mnem", "ops", "kind", "target", "far_target",
                 "api", "reloc", "mem", "imm", "ds_disp", "rw", "jt", "flow", "text",
                 "imm_off", "disp_off", "dseg", "ptr_ref")

    def __init__(self, seg, off, size, raw, mnem, ops):
        self.seg = seg
        self.off = off
        self.size = size
        self.raw = raw
        self.mnem = mnem
        self.ops = ops
        self.kind = ""        # call_near call_far call_api jmp jcc ret retf iret jmp_ind call_ind jmp_far
        self.target = None    # near target offset
        self.far_target = None  # (seg, off)
        self.api = None       # "USER.GetDC"
        self.reloc = []       # list of (Reloc, loc, index)
        self.mem = None       # memory operand summary dict
        self.imm = None
        self.ds_disp = None
        self.rw = ""
        self.jt = None
        self.flow = True      # does execution fall through?
        self.text = None
        self.imm_off = 0
        self.disp_off = 0
        self.dseg = None      # resolved data segment of the memory operand (int, "stack" or None)
        self.ptr_ref = None   # (segment, offset) when this 'push imm' is the offset half of a far data pointer


class Function:
    def __init__(self, seg, off):
        self.seg = seg
        self.off = off
        self.reasons = set()
        self.blocks = set()       # instruction offsets owned
        self.end = off
        self.calls = []           # (site_off, kind, target)
        self.callers = []         # (seg, off_site)
        self.tail_calls = []
        self.rets = set()
        self.prolog = ""
        self.frame = None
        self.param_max = 0
        self.local_min = 0
        self.globals = {}         # dgroup offset -> set(rw)
        self.globals_indexed = {}  # dgroup offset -> set(base regs)
        self.strings = []         # (site, seg, off, strong)
        self.far_data = []        # (site, seg, off or None)
        self.apis = []            # (site, api)
        self.jumptables = []
        self.ds_changed = False
        self.falls_into = None
        self.unreferenced = False

    @property
    def addr(self):
        return fmt_addr(self.seg, self.off)

    @property
    def label(self):
        return f"sub_{selector(self.seg):04X}_{self.off:04X}"


class Model:
    def __init__(self, ne: NEFile):
        self.ne = ne
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
        self.md.detail = True
        self.insns = {}             # seg -> {off: Insn}
        self.data_islands = {}      # seg -> {off: (length, description)}
        self.functions = {}         # (seg, off) -> Function
        self.bad = []               # (seg, off, reason)
        self.code_segs = [s.number for s in ne.segments.values() if s.is_code and s.data]
        self.dgroup = ne.autodata
        self.reloc_items = {s: ne.reloc_items(s) for s in ne.segments}
        for s in self.code_segs:
            self.insns[s] = {}
            self.data_islands[s] = {}
        self.label_targets = {s: set() for s in self.code_segs}
        self.api_sites = []
        self.string_refs = {}       # (seg, off) -> list of (code seg, code off, strong)
        self.global_refs = {}       # dgroup off -> list of (seg, off, rw, size)
        self.indexed_refs = {}      # dgroup off -> list of (seg, off, regs)
        self.far_data_refs = []     # (code seg, code off, data seg, data off|None, how)
        self.notes = []

    # ------------------------------------------------------------------ decode
    def decode(self, seg, off):
        d = self.ne.segments[seg].data
        if off >= len(d):
            return None
        chunk = d[off:off + 16]
        try:
            ci = next(self.md.disasm(chunk, off, 1))
        except StopIteration:
            return None
        if ci.size == 0 or off + ci.size > len(d):
            return None
        mnem = ci.mnemonic
        # Capstone (16-bit mode) names unprefixed 98/99 'cwde'/'cdq'; in 16-bit code they are CBW/CWD
        if mnem in ("cwde", "cdq"):
            q = 0
            while q < ci.size and chunk[q] in PREFIXES:
                q += 1
            if 0x66 not in chunk[:q]:
                mnem = "cbw" if mnem == "cwde" else "cwd"
        ins = Insn(seg, off, ci.size, bytes(chunk[:ci.size]), mnem, ci.op_str)
        try:
            ins.imm_off = ci.imm_offset
            ins.disp_off = ci.disp_offset
        except Exception:
            pass
        # relocations touching this instruction
        items = self.reloc_items[seg]
        for loc in range(max(0, off - 5), off + ci.size):
            r = items.get(loc)
            if r is not None and loc + r.size > off and loc < off + ci.size:
                ins.reloc.append((r, loc))
        # opcode classification
        p = 0
        raw = ins.raw
        while p < len(raw) and raw[p] in PREFIXES:
            p += 1
        op = raw[p] if p < len(raw) else 0
        nxt = (off + ci.size) & 0xFFFF
        if op == 0xE8:
            ins.kind = "call_near"
            ins.target = (nxt + int.from_bytes(raw[p + 1:p + 3], "little")) & 0xFFFF
        elif op == 0xE9:
            ins.kind = "jmp"
            ins.target = (nxt + int.from_bytes(raw[p + 1:p + 3], "little")) & 0xFFFF
            ins.flow = False
        elif op == 0xEB:
            ins.kind = "jmp"
            ins.target = (nxt + int.from_bytes(raw[p + 1:p + 2], "little", signed=True)) & 0xFFFF
            ins.flow = False
        elif op in JCC or op in (0xE0, 0xE1, 0xE2, 0xE3):
            ins.kind = "jcc"
            ins.target = (nxt + int.from_bytes(raw[p + 1:p + 2], "little", signed=True)) & 0xFFFF
        elif op == 0x0F and p + 1 < len(raw) and 0x80 <= raw[p + 1] <= 0x8F:
            ins.kind = "jcc"
            ins.target = (nxt + int.from_bytes(raw[p + 2:p + 4], "little")) & 0xFFFF
        elif op in (0xC3, 0xC2):
            ins.kind = "ret"
            ins.flow = False
        elif op in (0xCB, 0xCA):
            ins.kind = "retf"
            ins.flow = False
        elif op == 0xCF:
            ins.kind = "iret"
            ins.flow = False
        elif op in (0x9A, 0xEA):
            ins.kind = "call_far" if op == 0x9A else "jmp_far"
            if op == 0xEA:
                ins.flow = False
            rl = [r for r, loc in ins.reloc if loc == off + p + 1 and r.srctype == 3]
            if rl:
                r = rl[0]
                if r.kind == "internal":
                    ins.far_target = (r.target_seg, r.target_off)
                elif r.kind == "ordinal":
                    ins.api = api_name(r.module, r.ordinal)
                    ins.kind = "call_api" if op == 0x9A else "jmp_api"
                elif r.kind == "name":
                    ins.api = f"{r.module}.{r.import_name}"
                    ins.kind = "call_api" if op == 0x9A else "jmp_api"
            else:
                o2 = int.from_bytes(raw[p + 1:p + 3], "little")
                s2 = int.from_bytes(raw[p + 3:p + 5], "little")
                ins.far_target = ("abs", s2, o2)
        elif op == 0xFF and p + 1 < len(raw):
            reg = (raw[p + 1] >> 3) & 7
            if reg == 2:
                ins.kind = "call_ind"
            elif reg == 3:
                ins.kind = "callf_ind"
            elif reg == 4:
                ins.kind = "jmp_ind"
                ins.flow = False
            elif reg == 5:
                ins.kind = "jmpf_ind"
                ins.flow = False
        elif op == 0xF4:
            ins.kind = "hlt"
            ins.flow = False
        # operands
        try:
            for o in ci.operands:
                if o.type == X.X86_OP_MEM:
                    m = o.mem
                    ins.mem = {
                        "seg": SEGREG.get(m.segment, ""),
                        "base": ci.reg_name(m.base) if m.base else "",
                        "index": ci.reg_name(m.index) if m.index else "",
                        "disp": m.disp & 0xFFFF,
                        "sdisp": m.disp,
                        "size": 4 if ci.mnemonic in ("les", "lds", "lfs", "lgs", "lss") and o.size == 2 else o.size,
                    }
                elif o.type == X.X86_OP_IMM:
                    ins.imm = o.imm & 0xFFFF if o.size <= 2 else o.imm
        except Exception:
            pass
        return ins

    # --------------------------------------------------------------- explore
    def is_data(self, seg, off):
        for start, (ln, _d) in self.data_islands[seg].items():
            if start <= off < start + ln:
                return True
        return False

    def add_function(self, seg, off, reason):
        if seg not in self.insns or off >= self.ne.segments[seg].length:
            self.bad.append((seg, off, f"function target outside code: {reason}"))
            return None
        f = self.functions.get((seg, off))
        if f is None:
            f = Function(seg, off)
            self.functions[(seg, off)] = f
            self._pending.append((seg, off))
        f.reasons.add(reason)
        return f

    def explore(self, seg, start):
        """Global recursive descent from (seg, start): decodes, finds new entries."""
        work = [start]
        ins_map = self.insns[seg]
        while work:
            off = work.pop()
            while True:
                if off in ins_map:
                    break
                if self.is_data(seg, off):
                    self.bad.append((seg, off, "flow into data island"))
                    break
                ins = self.decode(seg, off)
                if ins is None:
                    self.bad.append((seg, off, "undecodable"))
                    break
                # overlap check with existing instructions
                clash = False
                for k in range(1, ins.size):
                    if off + k in ins_map:
                        clash = True
                        break
                if clash:
                    self.bad.append((seg, off, "overlaps decoded instruction"))
                ins_map[off] = ins
                k = ins.kind
                if k in ("jmp", "jcc"):
                    self.label_targets[seg].add(ins.target)
                    work.append(ins.target)
                elif k == "call_near":
                    self.add_function(seg, ins.target, "near_call")
                elif k in ("call_far", "jmp_far") and ins.far_target and ins.far_target[0] != "abs":
                    ts, to = ins.far_target
                    self.add_function(ts, to, "far_call" if k == "call_far" else "far_jmp")
                elif k == "call_api":
                    self.api_sites.append((seg, off, ins.api))
                elif k == "jmp_ind":
                    self.try_jumptable(seg, ins, work)
                elif k == "call_ind":
                    self.try_jumptable(seg, ins, None)
                if not ins.flow:
                    break
                off = off + ins.size
                if off >= self.ne.segments[seg].length:
                    break

    def _back(self, seg, off, n):
        ins_map = self.insns[seg]
        out = []
        o = off
        for _ in range(n):
            prev = None
            for sz in range(1, 9):
                c = ins_map.get(o - sz)
                if c is not None and c.off + c.size == o:
                    prev = c
                    break
            if prev is None:
                break
            out.append(prev)
            o = prev.off
        return out

    def try_jumptable(self, seg, ins, work):
        m = ins.mem
        if not m or m["index"] or m["base"] not in ("bx", "si", "di"):
            return
        is_call = work is None
        if m["seg"] == "cs":
            table_seg = seg
        elif m["seg"] in ("", "ds") and not is_call:
            table_seg = self.dgroup
        else:
            return
        reg = m["base"]
        base = m["disp"]
        back = self._back(seg, ins.off, 12)
        seglen = self.ne.segments[seg].length
        tdata = self.ne.segments[table_seg].data
        ins_map = self.insns[seg]

        def word(p):
            return int.from_bytes(tdata[p:p + 2], "little") if p + 2 <= len(tdata) else None

        # Pattern A: MSC value-search switch
        #   mov bx, VALTAB ; mov cx, N ; L: cmp ax, cs:[bx] ; je F ; add bx,2 ; loop L ; jmp default
        #   F: jmp cs:[bx + 2N]
        if table_seg == seg and base < 0x200:
            # the jmp is a branch target; look at all instructions in the function region
            cand_n = cand_t = None
            for c in self._back(seg, ins.off, 12) + self._scan_back_any(seg, ins.off, 40):
                if c.mnem == "mov" and c.ops.startswith("cx,") and c.imm is not None and c.mem is None:
                    cand_n = cand_n or c.imm
                if c.mnem == "mov" and c.ops.startswith(reg + ",") and c.imm is not None and c.mem is None:
                    cand_t = cand_t or c.imm
            if cand_n and cand_t and base == 2 * cand_n:
                vals = [word(cand_t + 2 * i) for i in range(cand_n)]
                tg = [word(cand_t + base + 2 * i) for i in range(cand_n)]
                if all(v is not None for v in vals + tg) and all(t < seglen for t in tg):
                    ins.jt = {"table_seg": table_seg, "base": cand_t + base, "entries": tg,
                              "values": vals, "value_base": cand_t, "bounded": True,
                              "call": is_call, "style": "search"}
                    self.data_islands[seg][cand_t] = (4 * cand_n, f"switch value/target table for {fmt_addr(seg, ins.off)}")
                    for v in tg:
                        if work is not None:
                            self.label_targets[seg].add(v)
                            work.append(v)
                        else:
                            self.add_function(seg, v, "call_table")
                    return
        # Pattern B: scaled index table
        scaled = False
        for b in back[:6]:
            if b.mnem in ("shl", "sal") and b.ops.endswith(", 1"):
                scaled = True
            if b.mnem == "add":
                parts = [x.strip() for x in b.ops.split(",")]
                if len(parts) == 2 and parts[0] == parts[1]:
                    scaled = True
        if not scaled:
            self.notes.append(f"{fmt_addr(seg, ins.off)}: unresolved indirect {ins.mnem} {ins.ops}")
            return
        count = None
        for i, b in enumerate(back):
            if b.mnem == "cmp" and b.imm is not None and b.mem is None:
                j = back[i - 1] if i > 0 else None
                if j is not None and j.kind == "jcc":
                    if j.mnem in ("ja", "jg"):
                        count = b.imm + 1
                    elif j.mnem in ("jae", "jge", "jnb"):
                        count = b.imm
                    elif j.mnem in ("jbe", "jle"):
                        count = b.imm + 1
                    elif j.mnem in ("jb", "jl"):
                        count = b.imm
                break
        entries = []
        if count is not None and 0 < count <= 1024:
            for i in range(count):
                v = word(base + 2 * i)
                if v is None or v >= seglen:
                    self.notes.append(f"{fmt_addr(seg, ins.off)}: bounded table entry {i} invalid; rejected")
                    return
                entries.append(v)
        else:
            count = None
            for i in range(256):
                p = base + 2 * i
                if table_seg == seg and (p in ins_map or p + 1 in ins_map):
                    break
                v = word(p)
                if v is None or v >= seglen or v == 0:
                    break
                if table_seg == seg and base <= v < base + 2 * (i + 1):
                    break
                if table_seg == seg and entries and p >= min(entries):
                    break
                if table_seg == seg and base < v <= p:
                    break
                entries.append(v)
        if not entries:
            return
        if count is None:
            self.notes.append(f"{fmt_addr(seg, ins.off)}: jump table at "
                              f"{'cs' if table_seg == seg else 'ds'}:{base:04X} without bound, "
                              f"{len(entries)} entries by scan")
        ins.jt = {"table_seg": table_seg, "base": base, "entries": entries,
                  "bounded": count is not None, "call": is_call, "style": "index"}
        if table_seg == seg:
            self.data_islands[seg][base] = (2 * len(entries), f"jump table for {fmt_addr(seg, ins.off)}")
        else:
            self.dgroup_tables.append((base, 2 * len(entries), seg, ins.off))
        for v in entries:
            if work is not None:
                self.label_targets[seg].add(v)
                work.append(v)
            else:
                self.add_function(seg, v, "call_table")

    def _scan_back_any(self, seg, off, n):
        """Decoded instructions in the preceding n bytes*8 window (not necessarily linear)."""
        ins_map = self.insns[seg]
        out = []
        for o in range(off - 1, max(-1, off - n * 4), -1):
            c = ins_map.get(o)
            if c is not None:
                out.append(c)
                if len(out) >= n:
                    break
        return out

    # --------------------------------------------------------------- seeds
    def seed(self):
        ne = self.ne
        self._pending = []
        self.dgroup_tables = []
        self.add_function(ne.cs, ne.ip, "entry_point")
        for sg, of, why in MANUAL_SEEDS:
            self.add_function(sg, of, why)
        for e in ne.entries.values():
            self.add_function(e.seg, e.off, f"export:{e.name or e.ordinal}")
        # far code pointers stored in data segments (and stray FAR_ADDR in code)
        for r in ne.relocs:
            if r.kind != "internal":
                continue
            tseg = ne.segments.get(r.target_seg)
            if tseg is None or not tseg.is_code:
                continue
            src = ne.segments[r.seg]
            if r.srctype == 3:
                for loc in r.locations:
                    if src.is_code:
                        opb = src.data[loc - 1] if loc > 0 else None
                        if opb in (0x9A, 0xEA):
                            continue
                        self.add_function(r.target_seg, r.target_off, f"code_far_ptr@{fmt_addr(r.seg, loc)}")
                    else:
                        self.add_function(r.target_seg, r.target_off, f"data_far_ptr@{fmt_addr(r.seg, loc)}")
            elif r.srctype == 5:
                self.add_function(r.target_seg, r.target_off, f"offset_reloc@{fmt_addr(r.seg, r.locations[0])}")

    def run(self):
        self.seed()
        rounds = 0
        while True:
            rounds += 1
            while self._pending:
                seg, off = self._pending.pop()
                self.explore(seg, off)
            new = self.scan_prologs()
            if not new and not self._pending:
                break
            if rounds > 20:
                break
        self.scan_unreferenced()
        while self._pending:
            seg, off = self._pending.pop()
            self.explore(seg, off)
        self.near_pointer_refs()
        self.assign_ownership()
        self.collect_refs()

    def seg_pointer_pairs(self):
        """push SEG code / push OFFSET pairs (MakeProcInstance etc.)."""
        added = 0
        for seg in self.code_segs:
            ins_map = self.insns[seg]
            offs = sorted(ins_map)
            for idx, off in enumerate(offs):
                ins = ins_map[off]
                for r, loc in ins.reloc:
                    if r.kind != "internal" or r.srctype != 2:
                        continue
                    tseg = self.ne.segments.get(r.target_seg)
                    if not tseg or not tseg.is_code:
                        continue
                    # neighbouring immediates without relocations
                    for j in (idx + 1, idx - 1, idx + 2, idx - 2):
                        if 0 <= j < len(offs):
                            n = ins_map[offs[j]]
                            if n.imm is not None and not n.reloc and n.mnem in ("push", "mov") and n.mem is None:
                                if 0 <= n.imm < tseg.length and (r.target_seg, n.imm) not in self.functions:
                                    if self.looks_like_entry(r.target_seg, n.imm):
                                        self.add_function(r.target_seg, n.imm,
                                                          f"seg_off_pair@{fmt_addr(seg, off)}")
                                        added += 1
                                    break
        return added

    def near_pointer_refs(self):
        """mov reg, OFFSET fn ; push reg  -> near function pointer within the same segment."""
        self.near_ptr_sites = []
        for seg in self.code_segs:
            ins_map = self.insns[seg]
            for off, ins in ins_map.items():
                if ins.mnem != "mov" or ins.mem is not None or ins.imm is None or ins.reloc or ins.imm < 0x100:
                    continue
                f = self.functions.get((seg, ins.imm))
                if f is None:
                    continue
                reg = ins.ops.split(",")[0].strip()
                nxt = ins_map.get(off + ins.size)
                if nxt is not None and nxt.mnem == "push" and nxt.ops == reg:
                    f.reasons.add(f"near_fn_ptr@{fmt_addr(seg, off)}")
                    self.near_ptr_sites.append((seg, off, ins.imm))

    def looks_like_entry(self, seg, off):
        d = self.ne.segments[seg].data
        for pat, _n in PROLOGS[:5]:
            if d[off:off + len(pat)] == pat:
                return True
        return False

    def covered(self, seg):
        cov = bytearray(self.ne.segments[seg].length)
        for off, ins in self.insns[seg].items():
            for k in range(ins.size):
                if off + k < len(cov):
                    cov[off + k] = 1
        for start, (ln, _d) in self.data_islands[seg].items():
            for k in range(ln):
                if start + k < len(cov):
                    cov[start + k] = 2
        return cov

    def gaps(self, seg):
        cov = self.covered(seg)
        out = []
        i = 0
        n = len(cov)
        while i < n:
            if cov[i] == 0:
                j = i
                while j < n and cov[j] == 0:
                    j += 1
                out.append((i, j))
                i = j
            else:
                i += 1
        return out

    def scan_prologs(self):
        added = 0
        for seg in self.code_segs:
            d = self.ne.segments[seg].data
            for a, b in self.gaps(seg):
                pos = a
                while pos < b:
                    hit = None
                    for pat, name in PROLOGS[:5]:
                        if d[pos:pos + len(pat)] == pat:
                            hit = name
                            break
                    if hit:
                        # back up to include a 'mov ax,ds; nop' style lead-in already handled by patterns
                        self.add_function(seg, pos, f"prolog_scan:{hit}")
                        added += 1
                        break  # re-explore then rescan gaps
                    pos += 1
        return added

    def scan_unreferenced(self):
        """Gaps that linearly decode cleanly into ret-terminated code."""
        for seg in self.code_segs:
            d = self.ne.segments[seg].data
            for a, b in self.gaps(seg):
                # skip pure padding
                body = d[a:b]
                if all(x in (0x00, 0x90, 0xCC) for x in body):
                    continue
                pos = a
                while pos < b and d[pos] in (0x00, 0x90, 0xCC):
                    pos += 1
                if pos >= b:
                    continue
                ok, end = self.linear_ok(seg, pos, b)
                if ok:
                    f = self.add_function(seg, pos, "unreferenced_linear_code")
                    if f:
                        f.unreferenced = True

    def linear_ok(self, seg, a, b):
        off = a
        n = 0
        while off < b:
            ins = self.decode(seg, off)
            if ins is None or ins.mnem in ("(bad)",):
                return False, off
            if ins.raw[0] in (0x00,) and ins.size == 2 and ins.raw == b"\x00\x00":
                return False, off
            n += 1
            off += ins.size
            if ins.kind in ("ret", "retf", "iret", "jmp", "jmp_far", "jmp_ind"):
                return (n >= 2 and off <= b), off
        return False, off

    # --------------------------------------------------------------- ownership
    def assign_ownership(self):
        entries_by_seg = {}
        for (seg, off) in self.functions:
            entries_by_seg.setdefault(seg, set()).add(off)
        self.owner = {s: {} for s in self.code_segs}
        for (seg, off), f in sorted(self.functions.items()):
            ins_map = self.insns[seg]
            entries = entries_by_seg[seg]
            work = [off]
            seen = set()
            while work:
                o = work.pop()
                while True:
                    if o in seen:
                        break
                    if o != off and o in entries:
                        if f.falls_into is None and o not in [t for _s, t in f.tail_calls]:
                            pass
                        break
                    ins = ins_map.get(o)
                    if ins is None:
                        break
                    seen.add(o)
                    k = ins.kind
                    if k in ("jmp", "jcc"):
                        if ins.target in entries and ins.target != off:
                            f.tail_calls.append((o, ins.target))
                        else:
                            work.append(ins.target)
                    if ins.jt and not ins.jt["call"]:
                        for v in ins.jt["entries"]:
                            if v in entries and v != off:
                                f.tail_calls.append((o, v))
                            else:
                                work.append(v)
                    if not ins.flow:
                        break
                    nxt = o + ins.size
                    if nxt in entries and nxt != off:
                        if k not in ("call_near", "call_far", "call_api", "call_ind", "callf_ind"):
                            f.falls_into = nxt
                        break
                    o = nxt
            f.blocks = seen
            for o in seen:
                self.owner[seg].setdefault(o, []).append(off)
        # extents (contiguous listing range): from entry up to next entry
        for seg, offs in entries_by_seg.items():
            so = sorted(offs)
            seglen = self.ne.segments[seg].length
            for i, off in enumerate(so):
                f = self.functions[(seg, off)]
                nxt = so[i + 1] if i + 1 < len(so) else seglen
                f.end = nxt
                if f.blocks:
                    last = max(f.blocks)
                    f.body_end = last + self.insns[seg][last].size
                else:
                    f.body_end = off

    # --------------------------------------------------------------- refs
    def collect_refs(self):
        ne = self.ne
        dg = ne.segments[self.dgroup].data
        self.strings_dgroup = find_strings(dg)
        self.strings_by_seg = {self.dgroup: self.strings_dgroup}
        for s in ne.segments.values():
            if not s.is_code and s.number != self.dgroup and s.data:
                self.strings_by_seg[s.number] = find_strings(s.data)
        for (seg, off), f in self.functions.items():
            ins_map = self.insns[seg]
            order = sorted(f.blocks)
            d = ne.segments[seg].data
            for pat, name in PROLOGS:
                if d[off:off + len(pat)] == pat:
                    f.prolog = name
                    break
            es_seg = None      # data segment currently believed to be in ES
            ds_seg = self.dgroup
            reg_seg = {}       # general register -> data segment number (from SEG reloc)
            pushstk = []       # data segments pushed (for 'push X ... pop es')
            prev = None
            for o in order:
                ins = ins_map[o]
                if prev is not None and prev.off + prev.size != o:
                    es_seg = None
                    reg_seg = {}
                    pushstk = []
                    if f.ds_changed:
                        ds_seg = None
                k = ins.kind
                if k in ("ret", "retf", "iret"):
                    f.rets.add((k, ins.imm if ins.imm is not None else 0))
                if k == "call_near":
                    f.calls.append((o, "near", (seg, ins.target)))
                elif k in ("call_far", "jmp_far") and ins.far_target and ins.far_target[0] != "abs":
                    f.calls.append((o, "far" if k == "call_far" else "far_jmp", ins.far_target))
                elif k in ("call_api", "jmp_api"):
                    f.apis.append((o, ins.api))
                if ins.jt and ins.jt["call"]:
                    for v in ins.jt["entries"]:
                        f.calls.append((o, "table", (seg, v)))
                if k in ("call_near", "call_far", "call_api", "call_ind", "callf_ind"):
                    es_seg = None
                    reg_seg = {}
                    pushstk = []
                for r, loc in ins.reloc:
                    if r.kind == "internal" and r.srctype == 2:
                        ts = ne.segments.get(r.target_seg)
                        if ts and not ts.is_code:
                            dst = ins.ops.split(",")[0].strip()
                            if ins.mnem == "mov":
                                reg_seg[dst] = r.target_seg
                            if r.target_seg != self.dgroup:
                                self.far_data_refs.append((seg, o, r.target_seg, None, "seg"))
                                f.far_data.append((o, r.target_seg, None))
                    if r.kind == "internal" and r.srctype == 3:
                        ts = ne.segments.get(r.target_seg)
                        if ts and not ts.is_code:
                            self.far_data_refs.append((seg, o, r.target_seg, r.target_off, "far_ptr"))
                            f.far_data.append((o, r.target_seg, r.target_off))
                # ---- memory operand, attributed with the segment state BEFORE this instruction
                m = ins.mem
                if m is not None:
                    seg_used = m["seg"] or ("ss" if m["base"] == "bp" else "ds")
                    if seg_used == "ds":
                        dseg = ds_seg
                    elif seg_used == "es":
                        dseg = es_seg
                    elif seg_used == "ss":
                        dseg = "stack"
                    else:
                        dseg = None
                    rw = "addr" if ins.mnem == "lea" else self.rw_of(ins)
                    if ins.mnem == "lea" and m["base"] != "bp":
                        dseg = ds_seg
                    ins.dseg = dseg
                    absolute = not m["base"] and not m["index"]
                    if dseg == "stack":
                        if m["base"] == "bp" and not m["index"]:
                            if m["sdisp"] > 0:
                                f.param_max = max(f.param_max, m["sdisp"] + max(m["size"], 1))
                            else:
                                f.local_min = min(f.local_min, m["sdisp"])
                    elif dseg == self.dgroup:
                        if absolute:
                            self.global_refs.setdefault(m["disp"], []).append((seg, o, rw, m["size"]))
                            f.globals.setdefault(m["disp"], set()).add(rw)
                        elif m["disp"] >= 0x10 and not (-0x100 < m["sdisp"] < 0):
                            regs = "+".join(x for x in (m["base"], m["index"]) if x)
                            self.indexed_refs.setdefault(m["disp"], []).append((seg, o, regs, m["size"]))
                            f.globals_indexed.setdefault(m["disp"], set()).add(regs)
                    elif isinstance(dseg, int):
                        self.far_data_refs.append((seg, o, dseg, m["disp"], "abs" if absolute else "idx"))
                        f.far_data.append((o, dseg, m["disp"]))
                # ---- 'push <segment>; push imm' = far pointer argument to data
                ptr_seg = None
                if (ins.mnem == "push" and ins.imm is not None and ins.mem is None and not ins.reloc
                        and prev is not None and prev.off + prev.size == o and prev.mnem == "push"):
                    for r, loc in prev.reloc:
                        if r.kind == "internal" and r.srctype == 2 and not ne.segments[r.target_seg].is_code:
                            ptr_seg = r.target_seg
                    if ptr_seg is None and prev.ops == "ds" and not f.ds_changed:
                        ptr_seg = self.dgroup
                if ptr_seg is not None:
                    v = ins.imm
                    ins.ptr_ref = (ptr_seg, v)
                    if ptr_seg == self.dgroup:
                        if v not in self.strings_dgroup:
                            st = cstr_at(self.ne.segments[self.dgroup].data, v)
                            if st is not None:
                                self.strings_dgroup[v] = st
                        if v in self.strings_dgroup:
                            f.strings.append((o, self.dgroup, v, True))
                            self.string_refs.setdefault((self.dgroup, v), []).append((seg, o, True))
                        self.global_refs.setdefault(v, []).append((seg, o, "addr", 0))
                        f.globals.setdefault(v, set()).add("addr")
                    else:
                        self.far_data_refs.append((seg, o, ptr_seg, v, "ptr_arg"))
                        f.far_data.append((o, ptr_seg, v))
                elif ins.imm is not None and ins.mem is None and ins.mnem in ("push", "mov") and not ins.reloc:
                    v = ins.imm
                    prev_far = prev is not None and prev.mnem == "push" and any(
                        r.kind == "internal" and r.srctype == 2 and r.target_seg != self.dgroup for r, _l in prev.reloc)
                    if v >= 0x10 and v in self.strings_dgroup and not prev_far:
                        strong = self.near_ds_push(ins_map, o)
                        f.strings.append((o, self.dgroup, v, strong))
                        self.string_refs.setdefault((self.dgroup, v), []).append((seg, o, strong))
                # ---- segment register / push-stack tracking (state AFTER this instruction)
                if ins.mnem == "push":
                    val = None
                    for r, loc in ins.reloc:
                        if r.kind == "internal" and r.srctype == 2 and not ne.segments[r.target_seg].is_code:
                            val = r.target_seg
                    if val is None:
                        val = {"ds": ds_seg, "es": es_seg}.get(ins.ops, reg_seg.get(ins.ops))
                    pushstk.append(val)
                elif ins.mnem == "pop":
                    val = pushstk.pop() if pushstk else None
                    if ins.ops == "es":
                        es_seg = val
                    elif ins.ops == "ds":
                        if not self._is_epilog_pop(ins_map, o):
                            f.ds_changed = True
                            ds_seg = val
                    elif ins.ops in ("ax", "bx", "cx", "dx", "si", "di"):
                        if val is not None:
                            reg_seg[ins.ops] = val
                        else:
                            reg_seg.pop(ins.ops, None)
                elif ins.mnem == "add" and ins.ops.startswith("sp,"):
                    pushstk = []
                elif ins.mnem == "mov":
                    parts = [x.strip() for x in ins.ops.split(",")]
                    if len(parts) == 2:
                        dst, src = parts
                        if dst == "es":
                            es_seg = reg_seg.get(src) if src != "ds" else ds_seg
                        elif dst == "ds":
                            newseg = reg_seg.get(src)
                            if not (o - off <= 10 and f.prolog.startswith("win")):
                                f.ds_changed = True
                                ds_seg = newseg
                        elif src == "ds" and dst in ("ax", "bx", "cx", "dx", "si", "di"):
                            reg_seg[dst] = ds_seg
                        elif src == "es" and dst in ("ax", "bx", "cx", "dx", "si", "di"):
                            if es_seg is not None:
                                reg_seg[dst] = es_seg
                        elif dst in reg_seg and not ins.reloc:
                            reg_seg.pop(dst, None)
                elif ins.mnem == "les":
                    es_seg = None
                elif ins.mnem == "lds":
                    f.ds_changed = True
                    ds_seg = None
                elif ins.mnem == "xchg" or ins.mnem in ("xor", "sub", "add", "and", "or", "inc", "dec", "shl", "shr", "neg", "not", "imul", "mul", "div", "idiv", "cwd", "cbw", "lodsw", "lodsb"):
                    dst = ins.ops.split(",")[0].strip() if ins.ops else "ax"
                    reg_seg.pop(dst, None)
                    if ins.mnem in ("mul", "imul", "div", "idiv", "cwd"):
                        reg_seg.pop("dx", None)
                        reg_seg.pop("ax", None)
                prev = ins
            for o in order[:12]:
                ins = ins_map[o]
                if ins.mnem == "sub" and ins.ops.startswith("sp,") and ins.imm is not None:
                    f.frame = ins.imm
                    break
        # callers
        for (seg, off), f in self.functions.items():
            for site, kind, tgt in f.calls:
                g = self.functions.get(tuple(tgt))
                if g is not None:
                    g.callers.append((seg, site, kind, f.off))
            for site, tgt in f.tail_calls:
                g = self.functions.get((seg, tgt))
                if g is not None:
                    g.callers.append((seg, site, "tail_jmp", f.off))

    def _is_epilog_pop(self, ins_map, o):
        # 'pop ds' followed within 3 insns by retf/ret -> epilog restore
        cur = o
        for _ in range(4):
            ins = ins_map.get(cur)
            if ins is None:
                return False
            if ins.kind in ("ret", "retf"):
                return True
            cur += ins.size
        return False

    def near_ds_push(self, ins_map, o):
        """Strong string evidence: 'push ds' / 'mov dx,ds' / 'push ss' adjacent."""
        offs = []
        cur = o
        # look back up to 3 instructions
        for _ in range(3):
            p = None
            for sz in range(1, 7):
                c = ins_map.get(cur - sz)
                if c is not None and c.off + c.size == cur:
                    p = c
                    break
            if p is None:
                break
            offs.append(p)
            cur = p.off
        cur = o + ins_map[o].size
        for _ in range(2):
            n = ins_map.get(cur)
            if n is None:
                break
            offs.append(n)
            cur += n.size
        for c in offs:
            if (c.mnem == "push" and c.ops in ("ds", "ss")) or (c.mnem == "mov" and c.ops.endswith(", ds")):
                return True
        return False

    @staticmethod
    def rw_of(ins):
        mn = ins.mnem
        if mn == "lea":
            return "addr"
        first_is_mem = "[" in ins.ops.split(",")[0]
        if mn in ("cmp", "test", "push", "lcall", "call", "jmp", "ljmp"):
            return "r"
        if mn.startswith("f"):
            return "w" if mn in FPU_STORE else "r"
        if first_is_mem:
            if mn in ("mov", "pop", "stosw", "stosb") or mn.startswith("set"):
                return "w"
            if mn in RMW_MNEM:
                return "rw"
            return "rw"
        return "r"


def cstr_at(data, v, maxlen=400):
    """String starting exactly at v (NUL-terminated, printable), or None."""
    if v >= len(data):
        return None
    e = v
    while e < len(data) and e - v < maxlen and (0x20 <= data[e] < 0x7F or data[e] in (9, 10, 13)):
        e += 1
    if e < len(data) and data[e] == 0 and e - v >= 2:
        return data[v:e].decode("latin-1")
    return None


def find_strings(data, minlen=2):
    """Map offset -> string for NUL-terminated printable runs."""
    out = {}
    n = len(data)
    i = 0
    while i < n:
        j = i
        while j < n and (0x20 <= data[j] < 0x7F or data[j] in (0x09, 0x0A, 0x0D) or 0xA0 <= data[j] <= 0xFE):
            j += 1
        if j < n and data[j] == 0 and j - i >= minlen:
            s = data[i:j]
            printable = sum(1 for c in s if 0x20 <= c < 0x7F or c in (9, 10, 13))
            alpha = sum(1 for c in s if chr(c).isalnum())
            if printable == len(s) and (alpha >= 1 or len(s) >= 3):
                out[i] = s.decode("latin-1")
            i = j + 1
        else:
            i = max(j, i) + 1
    return out
