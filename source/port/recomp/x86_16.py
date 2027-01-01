"""x86_16.py - a static recompiler for real-mode 8086/80186 code: machine code from the builder's own copy of a DOS (or
PC-98) program to portable C.  It is the part of editions16.py that knows instructions; it knows nothing of Civilization
and holds no byte of it.

One Program makes one C function

    int NAME(DosCpu *c);

that runs the listed routines on the machine of dosc.h from c->cs:c->ip until the routine entered first returns
(DOSC_DONE) or a hook asks to stop (DOSC_WAIT: the same call goes on behind it later).  The machine's stack and return
addresses are real, so a stop may lie at any depth.

What a routine is made of:
  code      every instruction reachable from the entries (recursive descent); a jump table must be named, its length is
            interface data: tables[(seg, off of the jmp)] = (table offset, entries)
  hooks     a far or near call to an address that is not an entry, an INT, a port access: c->hook(c, kind, value), which is
            the published glue's.  A hook finds its arguments on the machine's stack (dosc_arg) above the return address.
  patched   stores [mem], al whose opcode byte the routine itself writes (the driver's raster operations): the operation is
            read from the machine's code byte when it runs
  plots     stores of a byte that go to the glue instead of the memory: c->hook(c, DOSC_PLOT, seg << 16 | off), the byte in
            c->data and, for a patched store, its opcode in c->port
  probes    addresses before whose instruction c->hook(c, DOSC_PROBE, id) is called
"""
import re
import struct

import capstone
from capstone import x86_const as X

MASK = {1: 0xFF, 2: 0xFFFF, 4: 0xFFFFFFFF}
LONG = {"e" + r: r for r in ("ax", "bx", "cx", "dx", "si", "di")}        # the 80386's registers
WORDS = ("ax", "bx", "cx", "dx", "si", "di", "bp", "sp", "ds", "es", "ss", "cs")
LOW = {"al": "ax", "bl": "bx", "cl": "cx", "dl": "dx"}
HIGH = {"ah": "ax", "bh": "bx", "ch": "cx", "dh": "dx"}
CC = {
    "je": "c->zf != 0u", "jne": "c->zf == 0u", "jb": "c->cf != 0u", "jae": "c->cf == 0u", "jbe": "(c->cf || c->zf)",
    "ja": "(!c->cf && !c->zf)", "jl": "(c->sf != c->of)", "jge": "(c->sf == c->of)",
    "jle": "(c->zf || c->sf != c->of)", "jg": "(!c->zf && c->sf == c->of)", "js": "c->sf != 0u",
    "jns": "c->sf == 0u", "jo": "c->of != 0u", "jno": "c->of == 0u",
}
STOP = ("ret", "retf", "iret", "jmp", "ljmp")
REPS = {X.X86_PREFIX_REP: 1, X.X86_PREFIX_REPNE: 2}


class Unsupported(Exception):
    pass


def name(a):
    return "%04X:%04X" % a


def decoder():
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
    md.detail = True
    return md


class Program:
    """image: a function (seg, off, n) -> bytes of the code as loaded (relocated); entries: [(seg, off)]"""

    def __init__(self, cname, image, entries, hooks=(), probes=None, tables=None, stops=(), patched=(), plots=()):
        self.cname = cname
        self.image = image
        self.entries = list(entries)
        self.inline = set(self.entries)
        self.hooks = set(hooks)
        self.probes = dict(probes or {})
        self.tables = dict(tables or {})
        self.stops = set(stops)
        self.patched = set(patched)
        self.plots = set(plots)
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
        self.md.detail = True
        self.ins = {}
        self.labels = set(self.entries)
        self.returns = set()
        self.called = {}
        self.out = []

    # ---- the code ------------------------------------------------------------------------------------------------
    def decode(self, a):
        raw = self.image(a[0], a[1], 15)
        for i in self.md.disasm(raw, a[1], 1):
            return i
        raise Unsupported("%s: not an instruction" % name(a))

    def table(self, a):
        if a not in self.tables:
            raise Unsupported("%s: a jump table that is not named" % name(a))
        off, n = self.tables[a]
        raw = self.image(a[0], off, 2 * n)
        return [(a[0], t) for t in struct.unpack("<%dH" % n, raw)]

    def target(self, a, i):
        """(kind, address) of a direct jmp or call"""
        ops = i.operands
        if i.mnemonic in ("lcall", "ljmp") and len(ops) == 2:
            return (ops[0].imm & 0xFFFF, ops[1].imm & 0xFFFF)
        if len(ops) == 1 and ops[0].type == X.X86_OP_IMM:
            return (a[0], ops[0].imm & 0xFFFF)
        return None

    def walk(self):
        work = list(self.entries)
        while work:
            a = work.pop()
            while a not in self.ins:
                if a in self.stops:
                    self.ins[a] = None
                    break
                i = self.decode(a)
                self.ins[a] = i
                nxt = (a[0], (a[1] + i.size) & 0xFFFF)
                m = i.mnemonic.split()[-1]
                if m in ("call", "lcall"):
                    t = self.target(a, i)
                    self.returns.add(nxt)
                    self.labels.add(nxt)
                    if t is not None:
                        # push cs; call near: a far routine of the same segment
                        if t in self.inline:
                            self.labels.add(t)
                            work.append(t)
                        else:
                            self.called.setdefault(t, []).append(a)
                elif m in CC or m in ("loop", "loope", "loopne", "jcxz"):
                    t = self.target(a, i)
                    self.labels.add(t)
                    work.append(t)
                elif m in ("jmp", "ljmp"):
                    t = self.target(a, i)
                    for t in ([t] if t is not None else self.table(a)):
                        self.labels.add(t)
                        work.append(t)
                    break
                elif m in STOP:
                    break
                elif m in ("int", "in", "out", "div", "idiv") or a in self.plots:
                    self.labels.add(nxt)
                    self.returns.add(nxt)
                a = nxt
        for a in self.probes:
            if self.ins.get(a) is None:
                raise Unsupported("the probe %s is not at an instruction of the routines" % name(a))
            self.labels.add(a)
            self.returns.add(a)

    # ---- operands ------------------------------------------------------------------------------------------------
    def rn(self, i, op):
        return i.reg_name(op.reg)

    def rget(self, r):
        if r in WORDS:
            return "c->%s" % r
        if r in LOW:
            return "(c->%s & 0xFFu)" % LOW[r]
        if r in HIGH:
            return "(c->%s >> 8)" % HIGH[r]
        if r in LONG:
            return "(((uint32_t)c->h%s << 16) | c->%s)" % (LONG[r], LONG[r])
        raise Unsupported("register " + r)

    def rset(self, r, v):
        if r in WORDS:
            return "c->%s = (uint16_t)(%s);" % (r, v)
        if r in LOW:
            return "c->%s = (uint16_t)((c->%s & 0xFF00u) | ((%s) & 0xFFu));" % (LOW[r], LOW[r], v)
        if r in HIGH:
            return "c->%s = (uint16_t)((c->%s & 0xFFu) | (((%s) & 0xFFu) << 8));" % (HIGH[r], HIGH[r], v)
        if r in LONG:
            return "dosc_set32(&c->%s, &c->h%s, %s);" % (LONG[r], LONG[r], v)
        raise Unsupported("register " + r)

    def ea(self, i, op):
        m = op.mem
        parts = []
        if i.addr_size != 2:
            raise Unsupported("32-bit addressing")
        base = i.reg_name(m.base) if m.base else None
        index = i.reg_name(m.index) if m.index else None
        for r in (base, index):
            if r:
                parts.append("c->" + r)
        d = m.disp & 0xFFFF
        if d or not parts:
            parts.append("0x%Xu" % d)
        off = parts[0] if len(parts) == 1 else "(uint16_t)(%s)" % " + ".join(parts)
        if m.segment:
            seg = i.reg_name(m.segment)
        else:
            seg = "ss" if base == "bp" else "ds"
        return "c->" + seg, off

    def get(self, i, op):
        if op.type == X.X86_OP_REG:
            return self.rget(self.rn(i, op))
        if op.type == X.X86_OP_IMM:
            return "0x%Xu" % (op.imm & MASK[op.size])
        return "dosc_r%d(c, %s, %s)" % ((op.size * 8,) + self.ea(i, op))

    def put(self, i, op, v):
        if op.type == X.X86_OP_REG:
            return self.rset(self.rn(i, op), v)
        return "dosc_w%d(c, %s, %s, (uint%d_t)(%s));" % ((op.size * 8,) + self.ea(i, op) + (op.size * 8, v))

    def one32(self, a, i, m, ops, g, p, rep):
        """the instructions whose 32-bit form is not the 16-bit one with wider operands; None: it is"""
        if m == "push":
            return ["dosc_push32(c, %s);" % g(0)]
        if m == "pop":
            return ["t = dosc_pop32(c);", p("t")]
        if m in ("cdq", "cwd"):
            return [self.rset("edx", "(c->hax & 0x8000u) != 0u ? 0xFFFFFFFFu : 0u")]
        if m in ("cwde", "cbw"):
            return ["c->hax = (uint16_t)((c->ax & 0x8000u) != 0u ? 0xFFFFu : 0u);"]
        if m == "shld" and ops[0].size == 4:
            return ["t = dosc_shld32(c, %s, %s, %s);" % (g(0), g(1), g(2)), p("t")]
        if m == "imul" and len(ops) > 1:
            k = 2 if len(ops) == 3 else 1
            return [p("dosc_imul_to32(c, %s, %s)" % (g(k - 1), g(k)))]
        if m == "test" or m in ("mov", "add", "sub", "adc", "sbb", "and", "or", "xor", "cmp", "inc", "dec", "neg", "not",
                                "shl", "sal", "shr", "sar", "movzx", "movsx", "div", "idiv"):
            return None
        raise Unsupported("%s: %s %s" % (name(a), i.mnemonic, i.op_str))

    # ---- one instruction -------------------------------------------------------------------------------------------
    def go(self, t):
        if self.ins.get(t) is None and t not in self.stops:
            raise Unsupported("a jump to %s, which was not decoded" % name(t))
        return "goto L_%04X_%04X;" % t

    def leave(self, a, ret, call):
        """a call of the glue: the address behind it is where the machine goes on"""
        return ["c->cs = 0x%Xu; c->ip = 0x%Xu;" % ret, "if (%s) return DOSC_WAIT;" % call,
                "if (c->cs != 0x%Xu || c->ip != 0x%Xu) goto dispatch;" % ret]

    def one(self, a, i):
        m = i.mnemonic.split()[-1]
        if i.mnemonic.startswith("lock"):
            raise Unsupported(name(a) + ": lock")
        ops = i.operands
        nxt = (a[0], (a[1] + i.size) & 0xFFFF)
        w = ops[0].size * 8 if ops else 16
        g, p = (lambda k: self.get(i, ops[k])), (lambda v: self.put(i, ops[0], v))
        rep = REPS.get(i.prefix[0], 0)
        if i.prefix[2] == 0x66:
            o = self.one32(a, i, m, ops, g, p, rep)
            if o is not None:
                return o
        if a in self.patched or a in self.plots:
            # the opcode byte follows the prefixes
            k = next(n for n, b in enumerate(i.bytes) if b not in (0x26, 0x2E, 0x36, 0x3E))
            if a in self.plots and i.bytes[k] == 0xA4 and not rep:      # movsb: the byte is the glue's affair
                return ["c->port = 0xA4u;", "c->data = c->si;", "c->di = (uint16_t)(c->di + (c->df ? -1 : 1));",
                        "c->si = (uint16_t)(c->si + (c->df ? -1 : 1));"] + \
                    self.leave(a, nxt, "c->hook(c, DOSC_PLOT, dosc_at(c->es, (uint16_t)(c->di - (c->df ? -1 : 1))))")
            if a in self.plots and i.bytes[k] == 0xAA and not rep:      # stosb (the flags are still the program's)
                return ["c->port = 0xAAu;", "c->data = (uint16_t)(c->ax & 0xFFu);",
                        "c->di = (uint16_t)(c->di + (c->df ? -1 : 1));"] + \
                    self.leave(a, nxt, "c->hook(c, DOSC_PLOT, dosc_at(c->es, (uint16_t)(c->di - (c->df ? -1 : 1))))")
            if a in self.plots and i.bytes[k] == 0xFE and m == "inc":   # the EGA's latch write: the mask says which pixels
                s, e = self.ea(i, ops[0])
                return ["c->port = 0xFEu;", "c->data = 0u;"] + \
                    self.leave(a, nxt, "c->hook(c, DOSC_PLOT, dosc_at(%s, %s))" % (s, e))
            if i.bytes[k] not in (0x88, 0xA2) or ops[0].size != 1 or (a in self.patched and i.bytes[k] != 0x88):
                raise Unsupported("%s: not a byte store" % name(a))
            s, e = self.ea(i, ops[0])
            op = "dosc_r8(c, 0x%Xu, 0x%Xu)" % (a[0], (a[1] + k) & 0xFFFF) if a in self.patched else "0x88u"
            if a in self.plots:
                return ["c->data = (uint16_t)(%s);" % g(1), "c->port = (uint16_t)%s;" % op] + \
                    self.leave(a, nxt, "c->hook(c, DOSC_PLOT, dosc_at(%s, %s))" % (s, e))
            return ["dosc_patched(c, %s, %s, (uint8_t)%s, %s);" % (s, e, g(1), op)]
        if m == "mov":
            return [p(g(1))]
        if m in ("add", "sub", "adc", "sbb", "and", "or", "xor"):
            return ["t = dosc_%s%d(c, %s, %s);" % (m, w, g(0), g(1)), p("t")]
        if m == "cmp":
            return ["(void)dosc_sub%d(c, %s, %s);" % (w, g(0), g(1))]
        if m == "test":
            return ["(void)dosc_and%d(c, %s, %s);" % (w, g(0), g(1))]
        if m in ("inc", "dec", "neg"):
            return ["t = dosc_%s%d(c, %s);" % (m, w, g(0)), p("t")]
        if m == "not":
            return [p("~" + g(0))]
        if m in ("movzx", "movsx"):
            return [p(g(1) if m == "movzx" else "(uint32_t)dosc_s%d(%s)" % (ops[1].size * 8, g(1)))]
        if m in ("shl", "sal", "shr", "sar", "rol", "ror", "rcl", "rcr"):
            n = g(1) if len(ops) > 1 else "1u"
            return ["t = dosc_%s%d(c, %s, %s);" % ("shl" if m == "sal" else m, w, g(0), n), p("t")]
        if m == "push":
            return ["t = %s;" % g(0), "dosc_push(c, (uint16_t)t);"]
        if m == "pop":
            return ["t = dosc_pop(c);", p("t")]
        if m in ("pushaw", "pusha", "popaw", "popa"):
            return ["dosc_%s(c);" % m[:5].rstrip("w")]
        if m == "pushf":
            return ["dosc_push(c, dosc_flags(c));"]
        if m == "popf":
            return ["dosc_set_flags(c, dosc_pop(c));"]
        if m == "lahf":
            return [self.rset("ah", "dosc_flags(c) & 0xFFu")]
        if m == "sahf":
            return ["dosc_set_flags(c, (uint16_t)((dosc_flags(c) & 0xFF00u) | (c->ax >> 8)));"]
        if m == "lea":
            return [self.rset(self.rn(i, ops[0]), self.ea(i, ops[1])[1])]
        if m in ("les", "lds"):
            s, o = self.ea(i, ops[1])
            return ["t = dosc_r16(c, %s, %s);" % (s, o), "u = dosc_r16(c, %s, (uint16_t)(%s + 2u));" % (s, o),
                    self.rset(self.rn(i, ops[0]), "t"), "c->%s = (uint16_t)u;" % m[1:]]
        if m == "xchg":
            return ["t = %s;" % g(0), "u = %s;" % g(1), p("u"), self.put(i, ops[1], "t")]
        if m == "cbw" or m == "cwde":
            return ["c->ax = (uint16_t)((c->ax & 0x80u) != 0u ? c->ax | 0xFF00u : c->ax & 0xFFu);"]
        if m in ("cwd", "cdq"):
            return ["c->dx = (uint16_t)((c->ax & 0x8000u) != 0u ? 0xFFFFu : 0u);"]
        if m in ("mul", "imul") and len(ops) == 1:
            return ["dosc_%s%d(c, %s);" % (m, w, g(0))]
        if m == "imul":
            k = 2 if len(ops) == 3 else 1
            return [p("dosc_imul_to(c, %s, %s)" % (g(k - 1), g(k)))]
        if m in ("div", "idiv"):
            # the divide error: the instruction's own address is pushed (80286 and later)
            return ["if (dosc_%s%d(c, %s)) {" % (m, w, g(0)), "    c->cs = 0x%Xu; c->ip = 0x%Xu;" % a,
                    "    if (c->hook(c, DOSC_INT, 0u)) return DOSC_WAIT;", "    goto dispatch;", "}"]
        if m in ("cld", "std"):
            return ["c->df = %du;" % (m == "std")]
        if m in ("clc", "stc"):
            return ["c->cf = %du;" % (m == "stc")]
        if m == "cmc":
            return ["c->cf = (uint8_t)!c->cf;"]
        if m in ("cli", "sti", "nop", "wait", "fwait"):
            return [";"]
        if m in ("xlatb", "xlat"):
            seg = "ds"
            for q in ops:
                if q.type == X.X86_OP_MEM and q.mem.segment:
                    seg = i.reg_name(q.mem.segment)
            return [self.rset("al", "dosc_r8(c, c->%s, (uint16_t)(c->bx + (c->ax & 0xFFu)))" % seg)]
        if m == "leave":
            return ["c->sp = c->bp;", "c->bp = dosc_pop(c);"]
        if m == "enter":
            if ops[1].imm:
                raise Unsupported(name(a) + ": enter with a level")
            return ["dosc_push(c, c->bp);", "c->bp = c->sp;", "c->sp = (uint16_t)(c->sp - 0x%Xu);" % ops[0].imm]
        if m[:4] in ("movs", "stos", "lods", "cmps", "scas") and len(m) == 5:
            seg = "ds"
            for q in ops:
                if q.type == X.X86_OP_MEM and q.mem.segment and i.reg_name(q.mem.base) == "si":
                    seg = i.reg_name(q.mem.segment)
            return ["dosc_%s(c, c->%s, %du, %du);" % (m[:4], seg, 1 if m[4] == "b" else 2, rep)]
        if m in CC:
            k = CC[m][1:-1] if CC[m][0] == "(" else CC[m]
            return ["if (%s) %s" % (k, self.go(self.target(a, i)))]
        if m == "jcxz":
            return ["if (c->cx == 0u) %s" % self.go(self.target(a, i))]
        if m in ("loop", "loope", "loopne"):
            x = {"loop": "", "loope": " && c->zf", "loopne": " && !c->zf"}[m]
            return ["c->cx = (uint16_t)(c->cx - 1u);", "if (c->cx != 0u%s) %s" % (x, self.go(self.target(a, i)))]
        if m in ("jmp", "ljmp"):
            t = self.target(a, i)
            if t is not None:
                return (["c->cs = 0x%Xu;" % t[0]] if t[0] != a[0] else []) + [self.go(t)]
            return ["c->ip = (uint16_t)(%s);" % self.get(i, ops[0]), "c->cs = 0x%Xu;" % a[0], "goto dispatch;"]
        if m in ("call", "lcall"):
            far = m == "lcall"
            t = self.target(a, i)
            o = ["dosc_push(c, 0x%Xu);" % a[0]] if far else []
            if t is None:
                s, e = self.ea(i, ops[0]) if ops[0].type == X.X86_OP_MEM else (None, self.get(i, ops[0]))
                if far:
                    o = ["t = dosc_r16(c, %s, %s);" % (s, e),
                         "u = dosc_r16(c, %s, (uint16_t)(%s + 2u));" % (s, e)] + o
                else:
                    o = ["t = %s;" % self.get(i, ops[0]), "u = 0x%Xu;" % a[0]] + o
                o += ["dosc_push(c, 0x%Xu);" % nxt[1]]
                return o + self.leave(a, nxt, "c->hook(c, %s, dosc_at(u, t))" % ("DOSC_FAR" if far else "DOSC_NEAR"))
            o += ["dosc_push(c, 0x%Xu);" % nxt[1]]
            if t in self.inline:                    # cs follows, for a push cs or a cs: word there
                return o + (["c->cs = 0x%Xu;" % t[0]] if t[0] != a[0] else []) + [self.go(t)]
            return o + self.leave(a, nxt, "c->hook(c, %s, 0x%04X%04Xu)" % (("DOSC_FAR" if far else "DOSC_NEAR",) + t))
        if m in ("ret", "retf"):
            n = ops[0].imm if ops else 0
            return ["c->ip = dosc_pop(c);", "c->cs = %s;" % ("dosc_pop(c)" if m == "retf" else "0x%Xu" % a[0])] + \
                (["c->sp = (uint16_t)(c->sp + 0x%Xu);" % n] if n else []) + ["goto dispatch;"]
        if m == "iret":
            return ["c->ip = dosc_pop(c);", "c->cs = dosc_pop(c);", "dosc_set_flags(c, dosc_pop(c));", "goto dispatch;"]
        if m == "int":
            return self.leave(a, nxt, "c->hook(c, DOSC_INT, 0x%Xu)" % ops[0].imm)
        if m == "out":
            return ["t = %s;" % g(1), "u = %s;" % g(0)] + \
                self.leave(a, nxt, "dosc_out(c, (uint16_t)u, (uint16_t)t, %du)" % ops[1].size)
        if m == "in":
            return ["u = %s;" % g(1)] + self.leave(a, nxt, "dosc_in(c, (uint16_t)u, %du)" % ops[0].size)
        raise Unsupported("%s: %s %s" % (name(a), i.mnemonic, i.op_str))

    # ---- the C function --------------------------------------------------------------------------------------------
    def emit(self):
        self.walk()
        order = sorted(a for a in self.ins if self.ins[a] is not None)
        body, used, prev = [], set(), None
        for a in order:
            i = self.ins[a]
            fall = prev == a
            if prev is not None and not fall and not stopped:
                body.append("    " + self.go(prev))
            if a in self.labels or not fall:
                body.append("L_%04X_%04X:" % a)
            if a in self.probes:
                body += ["    " + s for s in self.leave(a, a, "c->hook(c, DOSC_PROBE, 0x%04X%04Xu)" % a)]
            lines = self.one(a, i)
            body += ["    " + s for s in lines]
            stopped = i.mnemonic.split()[-1] in STOP
            prev = (a[0], (a[1] + i.size) & 0xFFFF)
        if prev is not None and not stopped:
            body.append("    " + self.go(prev))
        for a in sorted(self.stops):
            if a in self.ins:
                body += ["L_%04X_%04X:" % a, "    c->cs = 0x%Xu; c->ip = 0x%Xu;" % a, "    return DOSC_STOP;"]
        # a probe is passed once: the machine goes on behind it
        disp = set(self.entries) | self.returns
        for a in self.tables:
            if a in self.ins:
                disp.update(self.table(a))
        text = "\n".join(body)
        keep = {w for w in re.findall(r"goto (L_[0-9A-F]{4}_[0-9A-F]{4});", text)}
        cases = []
        for a in sorted(x for x in disp if self.ins.get(x) is not None):
            lab = "L_%04X_%04X" % a
            if a in self.probes:
                lab = "P_%04X_%04X" % a
            keep.add(lab)
            cases.append("    case 0x%04X%04Xu: goto %s;" % (a + (lab,)))
        fixed = []
        for ln in body:
            if ln.endswith(":") and ln[:-1] not in keep:
                continue
            fixed.append(ln)
            if ln.startswith("    if (c->cs != ") and fixed[-2].find("DOSC_PROBE") > 0:
                s = fixed[-3].split("0x")
                fixed.append("P_%04X_%04X:" % (int(s[1].split("u")[0], 16), int(s[2].split("u")[0], 16)))
        decl = [v for v in ("t", "u") if re.search(r"\b%s = " % v, text)]
        o = ["int %s(DosCpu *c)" % self.cname, "{"]
        if decl:
            o.append("    uint32_t %s;" % ", ".join("%s = 0u" % v for v in decl))
        o += ["    goto dispatch;", "dispatch:", "    if (c->ip == DOSC_END_IP) return DOSC_DONE;",
              "    switch (dosc_at(c->cs, c->ip)) {"] + cases
        o += ["    default: return dosc_lost(c);", "    }"] + fixed + ["}"]
        o.remove("    goto dispatch;")
        if "goto dispatch;" not in "\n".join(fixed):
            o.remove("dispatch:")
        return "\n".join(o) + "\n"
