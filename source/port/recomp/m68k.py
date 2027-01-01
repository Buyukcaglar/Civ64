#!/usr/bin/env python3
"""m68k.py - a static recompiler for small pieces of 68000 machine code (used by editions68k.py).

It follows the code from given entry addresses in a program image that the caller read from the user's own file,
decodes each 68000 instruction and writes one portable C function that does what each instruction does, on a
register file and on memory reached through functions of the surrounding C file ("the glue").  It contains no part
of any program.  Only the instructions that compilers and assembly programs of the kind commonly use are known; any
other stops the translation with its address.

The C that comes out needs, before it, from the glue:

    typedef struct M68Env ...;
    static uint32_t mem_r8/mem_r16/mem_r32(M68Env *e, uint32_t a);
    static void mem_w8/mem_w16/mem_w32(M68Env *e, uint32_t a, uint32_t v);
    static int mem_call(M68Env *e, uint32_t pc, uint32_t *d);      only when the code calls through a register

and gives it `M68` (the registers, the flags and `e`) and `m68_call(c, entry)`: run from entry to its return.
mem_call stands for a routine outside the image (a system call) at `pc`, with the data registers; 0 ends the run.
"""
from __future__ import annotations


class Unsupported(Exception):
    pass


MASK = {1: "0xFFu", 2: "0xFFFFu", 4: "0xFFFFFFFFu"}
CONDS = {
    0: "1", 1: "0", 2: "!c->cf && !c->zf", 3: "c->cf || c->zf", 4: "!c->cf", 5: "c->cf", 6: "!c->zf", 7: "c->zf",
    8: "!c->vf", 9: "c->vf", 10: "!c->nf", 11: "c->nf", 12: "c->nf == c->vf", 13: "c->nf != c->vf",
    14: "!c->zf && c->nf == c->vf", 15: "c->zf || c->nf != c->vf"}
CCN = "t f hi ls cc cs ne eq vc vs pl mi ge lt gt le".split()

HELPERS = {
    "set": ((), """/* the low bytes of a register under mask m */
static void m68_set(uint32_t *r, uint32_t v, uint32_t m)
{
    *r = (*r & ~m) | (v & m);
}
"""),
    "sext8": ((), """static uint32_t m68_sext8(uint32_t v)
{
    return ((v & 0xFFu) ^ 0x80u) - 0x80u;
}
"""),
    "sext16": ((), """static uint32_t m68_sext16(uint32_t v)
{
    return ((v & 0xFFFFu) ^ 0x8000u) - 0x8000u;
}
"""),
    "logic": ((), """/* the flags of a moved or logical result */
static uint32_t m68_logic(M68 *c, uint32_t v, uint32_t m)
{
    v &= m;
    c->nf = (v & ((m >> 1) + 1u)) != 0u;
    c->zf = v == 0u;
    c->vf = 0;
    c->cf = 0;
    return v;
}
"""),
    "add": ((), """static uint32_t m68_add(M68 *c, uint32_t d, uint32_t s, uint32_t m)
{
    uint32_t top = (m >> 1) + 1u, r;
    d &= m;
    s &= m;
    r = (d + s) & m;
    c->nf = (r & top) != 0u;
    c->zf = r == 0u;
    c->vf = (~(d ^ s) & (d ^ r) & top) != 0u;
    c->cf = r < d;
    c->xf = c->cf;
    return r;
}
"""),
    "cmp": ((), """/* d - s: the flags but X */
static uint32_t m68_cmp(M68 *c, uint32_t d, uint32_t s, uint32_t m)
{
    uint32_t top = (m >> 1) + 1u, r;
    d &= m;
    s &= m;
    r = (d - s) & m;
    c->nf = (r & top) != 0u;
    c->zf = r == 0u;
    c->vf = ((d ^ s) & (d ^ r) & top) != 0u;
    c->cf = s > d;
    return r;
}
"""),
    "sub": (("cmp",), """static uint32_t m68_sub(M68 *c, uint32_t d, uint32_t s, uint32_t m)
{
    uint32_t r = m68_cmp(c, d, s, m);
    c->xf = c->cf;
    return r;
}
"""),
    "lsl": ((), """static uint32_t m68_lsl(M68 *c, uint32_t v, unsigned n, uint32_t m)
{
    uint32_t top = (m >> 1) + 1u;
    v &= m;
    c->cf = 0;
    while (n-- != 0u) {
        c->cf = c->xf = (v & top) != 0u;
        v = (v << 1) & m;
    }
    c->nf = (v & top) != 0u;
    c->zf = v == 0u;
    c->vf = 0;
    return v;
}
"""),
    "asl": ((), """static uint32_t m68_asl(M68 *c, uint32_t v, unsigned n, uint32_t m)
{
    uint32_t top = (m >> 1) + 1u, before;
    v &= m;
    c->cf = 0;
    c->vf = 0;
    while (n-- != 0u) {
        before = v;
        c->cf = c->xf = (v & top) != 0u;
        v = (v << 1) & m;
        if (((before ^ v) & top) != 0u) c->vf = 1;
    }
    c->nf = (v & top) != 0u;
    c->zf = v == 0u;
    return v;
}
"""),
    "lsr": ((), """static uint32_t m68_lsr(M68 *c, uint32_t v, unsigned n, uint32_t m)
{
    v &= m;
    c->cf = 0;
    while (n-- != 0u) {
        c->cf = c->xf = (v & 1u) != 0u;
        v >>= 1;
    }
    c->nf = (v & ((m >> 1) + 1u)) != 0u;
    c->zf = v == 0u;
    c->vf = 0;
    return v;
}
"""),
    "asr": ((), """static uint32_t m68_asr(M68 *c, uint32_t v, unsigned n, uint32_t m)
{
    uint32_t top = (m >> 1) + 1u, sign;
    v &= m;
    sign = v & top;
    c->cf = 0;
    while (n-- != 0u) {
        c->cf = c->xf = (v & 1u) != 0u;
        v = (v >> 1) | sign;
    }
    c->nf = sign != 0u;
    c->zf = v == 0u;
    c->vf = 0;
    return v;
}
"""),
    "roxr": ((), """static uint32_t m68_roxr(M68 *c, uint32_t v, unsigned n, uint32_t m)
{
    uint32_t top = (m >> 1) + 1u;
    v &= m;
    while (n-- != 0u) {
        uint32_t out = v & 1u;
        v = (v >> 1) | (c->xf ? top : 0u);
        c->xf = out != 0u;
    }
    c->cf = c->xf;
    c->nf = (v & top) != 0u;
    c->zf = v == 0u;
    c->vf = 0;
    return v;
}
"""),
    "divu": ((), """/* divu.w: an overflow (or a divisor of 0, a trap on the machine) leaves the register */
static uint32_t m68_divu(M68 *c, uint32_t d, uint32_t s)
{
    uint32_t q;
    s &= 0xFFFFu;
    c->cf = 0;
    c->vf = 1;
    if (s == 0u) return d;
    q = d / s;
    if (q > 0xFFFFu) return d;
    c->vf = 0;
    c->nf = (q & 0x8000u) != 0u;
    c->zf = q == 0u;
    return ((d % s) << 16) | q;
}
"""),
    "push": ((), """static void m68_push(M68 *c, uint32_t v)
{
    c->a[7] -= 4u;
    mem_w32(c->e, c->a[7], v);
}
"""),
    "pop": ((), """static uint32_t m68_pop(M68 *c)
{
    uint32_t v = mem_r32(c->e, c->a[7]);
    c->a[7] += 4u;
    return v;
}
"""),
}


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def s8(v):
    return v - 0x100 if v & 0x80 else v


def H(v):
    return "0x%Xu" % (v & 0xFFFFFFFF)


def off(base, d):
    return base if d == 0 else "%s + %s" % (base, H(d)) if d > 0 else "%s - %s" % (base, H(-d))


class Insn:
    __slots__ = ("addr", "size", "text", "lines", "next", "goto", "call", "table", "indirect", "cond")


class Recompiler:
    """image: the program's bytes at `base`; tables: {address of a `jmp d8(pc,Dn.w)`: (table address, entries)},
    a table of words relative to the jmp's own base."""

    def __init__(self, image, base, tables):
        self.b, self.base, self.tables = image, base, tables
        self.insns, self.used, self.calls_out = {}, set(), False

    # ---- bytes ----
    def w(self, a):
        o = a - self.base
        if o < 0 or o + 2 > len(self.b) or a & 1:
            raise Unsupported("the code runs to %X, outside the program" % a)
        return self.b[o] << 8 | self.b[o + 1]

    def fetch(self):
        v = self.w(self.pc)
        self.pc += 2
        return v

    def use(self, name):
        for d in HELPERS[name][0]:
            self.use(d)
        self.used.add(name)
        return "m68_" + name

    def bad(self, what="instruction"):
        raise Unsupported("unknown %s at %X (%04X)" % (what, self.at, self.w(self.at)))

    # ---- effective addresses: ('d',n) ('a',n) ('i',value) or ('m', C expression of a stable address) ----
    def ea(self, mode, reg, size):
        o = self.out
        if mode == 0:
            return "d", reg
        if mode == 1:
            return "a", reg
        r = "c->a[%d]" % reg
        step = 2 if size == 1 and reg == 7 else size
        if mode == 2:
            return "m", r
        v = "p%d" % self.nv
        if mode == 3:
            self.nv += 1
            o.append("uint32_t %s = %s;" % (v, r))
            o.append("%s += %du;" % (r, step))
            return "m", v
        if mode == 4:
            o.append("%s -= %du;" % (r, step))
            return "m", r
        if mode == 5:
            return "m", off(r, s16(self.fetch()))
        if mode == 6:
            return "m", self.index(r)
        if reg == 0:
            return "m", H(s16(self.fetch()))
        if reg == 1:
            hi = self.fetch()
            return "m", H(hi << 16 | self.fetch())
        if reg == 2:
            at = self.pc
            return "m", H(at + s16(self.fetch()))
        if reg == 3:
            return "m", self.index(H(self.pc))
        if reg == 4:
            if size == 4:
                hi = self.fetch()
                return "i", hi << 16 | self.fetch()
            return "i", self.fetch() & (0xFF if size == 1 else 0xFFFF)
        self.bad("address")

    def index(self, base):
        x = self.fetch()
        if x & 0x0700:
            self.bad("address (68020)")
        r = "c->%s[%d]" % ("a" if x & 0x8000 else "d", x >> 12 & 7)
        if not x & 0x0800:
            r = "%s(%s)" % (self.use("sext16"), r)
        return off("%s + %s" % (base, r), s8(x & 0xFF))

    def rd(self, e, size):
        k, v = e
        if k == "i":
            return H(v)
        if k == "m":
            return "mem_r%d(c->e, %s)" % (size * 8, v)
        return "c->%s[%d]" % (k, v)

    def wr(self, e, size, x):
        k, v = e
        if k == "d":
            if size == 4:
                self.out.append("c->d[%d] = %s;" % (v, x))
            else:
                self.out.append("%s(&c->d[%d], %s, %s);" % (self.use("set"), v, x, MASK[size]))
        elif k == "m":
            self.out.append("mem_w%d(c->e, %s, %s);" % (size * 8, v, x))
        else:
            self.bad("destination")

    def logic(self, x, size):
        return "%s(c, %s, %s)" % (self.use("logic"), x, MASK[size])

    def drop(self, x):
        self.out.append("(void)%s;" % x)

    def rmw(self, e, size, f):
        """e := f(old e), the result first in a variable when the address is in memory"""
        self.wr(e, size, f(self.rd(e, size)))

    def tosrc(self, e, size):
        """the source's value in a variable: it is read before the destination's address is formed"""
        if e[0] == "i":
            return H(e[1])
        self.out.append("uint32_t s = %s;" % self.rd(e, size))
        return "s"

    # ---- one instruction ----
    def decode(self, addr):
        self.at = self.pc = addr
        self.out, self.nv = [], 0
        i = Insn()
        i.goto = i.call = i.table = i.cond = None
        i.indirect = False
        end = False
        op = self.fetch()
        mode, reg, rx = op >> 3 & 7, op & 7, op >> 9 & 7
        top, out = op >> 12, self.out
        size = {0: 1, 1: 2, 2: 4}.get(op >> 6 & 3)
        if top == 0 and op & 0x0138 == 0x0108:                          # movep
            kind = op >> 6 & 3
            a = off("c->a[%d]" % reg, s16(self.fetch()))
            if kind != 2:
                self.bad("movep")
            out.append("mem_w8(c->e, %s, (c->d[%d] >> 8) & 0xFFu);" % (a, rx))
            out.append("mem_w8(c->e, %s + 2u, c->d[%d] & 0xFFu);" % (a, rx))
            name = "movep.w"
        elif top == 0 and (op & 0x0100 or op >> 8 == 8):                # btst, bchg, bclr, bset
            kind = op >> 6 & 3
            bit = "c->d[%d]" % rx if op & 0x0100 else H(self.fetch() & 0xFF)
            n = 4 if mode == 0 else 1
            e = self.ea(mode, reg, n)
            if e[0] == "a" or kind and e[0] == "i":
                self.bad()
            out.append("uint32_t b = 1u << (%s & %du);" % (bit, 31 if n == 4 else 7))
            out.append("uint32_t t = %s;" % self.rd(e, n))
            out.append("c->zf = (t & b) == 0u;")
            if kind:
                self.wr(e, n, ("t ^ b", "t & ~b", "t | b")[kind - 1])
            name = ("btst", "bchg", "bclr", "bset")[kind]
        elif top == 0:                                                  # immediate
            kind = rx
            if size is None or kind in (4, 7):
                self.bad()
            imm = self.ea(7, 4, size)
            if mode == 7 and reg == 4:
                self.bad("status register operation")
            e = self.ea(mode, reg, size)
            self.alu({0: "|", 1: "&", 2: "sub", 3: "add", 5: "^", 6: "cmp"}[kind], e, H(imm[1]), size)
            name = {0: "ori", 1: "andi", 2: "subi", 3: "addi", 5: "eori", 6: "cmpi"}[kind]
        elif top in (1, 2, 3):                                          # move
            size = {1: 1, 2: 4, 3: 2}[top]
            s = self.tosrc(self.ea(mode, reg, size), size)
            dm = op >> 6 & 7
            if dm == 1:
                if size == 1:
                    self.bad()
                out.append("c->a[%d] = %s;" % (rx, s if size == 4 else "%s(%s)" % (self.use("sext16"), s)))
                name = "movea"
            else:
                e = self.ea(dm, rx, size)
                self.wr(e, size, self.logic(s, size))
                name = "move"
        elif top == 4:
            i.goto, end, name = self.misc(op, mode, reg, rx, size, i)
        elif top == 5 and size is None:                                 # scc, dbcc
            cc = op >> 8 & 15
            if mode == 1:
                at = self.pc
                i.goto = at + s16(self.fetch())
                test = "" if cc == 1 else "if (!(%s)) " % CONDS[cc]
                out.append("%s{" % test)
                out.append("    uint32_t n = (c->d[%d] - 1u) & 0xFFFFu;" % reg)
                out.append("    %s(&c->d[%d], n, 0xFFFFu);" % (self.use("set"), reg))
                out.append("    if (n != 0xFFFFu) goto @;")
                out.append("}")
                name = "db" + CCN[cc]
            else:
                self.wr(self.ea(mode, reg, 1), 1, "(%s) ? 0xFFu : 0u" % CONDS[cc])
                name = "s" + CCN[cc]
        elif top == 5:                                                  # addq, subq
            n = H(rx or 8)
            e = self.ea(mode, reg, size)
            sub = op & 0x0100
            if e[0] == "a":
                out.append("c->a[%d] %s= %s;" % (reg, "-" if sub else "+", n))
            else:
                self.alu("sub" if sub else "add", e, n, size)
            name = "subq" if sub else "addq"
        elif top == 6:                                                  # bra, bsr, bcc
            at, cc, d = self.pc, op >> 8 & 15, s8(op & 0xFF)
            if d == 0:
                d = s16(self.fetch())
            elif d == -1:
                self.bad("branch (68020)")
            if cc == 1:
                i.call = at + d
                out.append("%s(c, %s);" % (self.use("push"), H(self.pc)))
                out.append("goto @;")
                end, name = True, "bsr"
                i.goto = i.call
            else:
                i.goto = at + d
                out.append("goto @;" if cc == 0 else "if (%s) goto @;" % CONDS[cc])
                end, name = cc == 0, "bra" if cc == 0 else "b" + CCN[cc]
        elif top == 7:
            if op & 0x0100:
                self.bad()
            self.wr(("d", rx), 4, self.logic(H(s8(op & 0xFF)), 4))
            name = "moveq"
        elif top in (8, 12) and op >> 6 & 3 == 3:                       # divu, mulu, muls
            sgn = op & 0x0100
            s = self.tosrc(self.ea(mode, reg, 2), 2)
            if top == 8:
                if sgn:
                    self.bad("divs")
                out.append("c->d[%d] = %s(c, c->d[%d], %s);" % (rx, self.use("divu"), rx, s))
                name = "divu"
            else:
                x = self.use("sext16")
                p = "%s(c->d[%d]) * %s(%s)" % (x, rx, x, s) if sgn else "(c->d[%d] & 0xFFFFu) * (%s & 0xFFFFu)" % (rx, s)
                self.wr(("d", rx), 4, self.logic(p, 4))
                name = "muls" if sgn else "mulu"
        elif top in (8, 9, 11, 12, 13):
            name = self.dyadic(op, mode, reg, rx, size, top)
        elif top == 14:                                                 # shifts of a register
            if size is None:
                self.bad("memory shift")
            kind = (op >> 3 & 3) * 2 + (op >> 8 & 1)
            f = {0: "asr", 1: "asl", 2: "lsr", 3: "lsl", 4: "roxr"}.get(kind)
            if f is None:
                self.bad("rotation")
            n = "c->d[%d] & 63u" % rx if op & 0x20 else "%du" % (rx or 8)
            self.wr(("d", reg), size, "%s(c, c->d[%d], %s, %s)" % (self.use(f), reg, n, MASK[size]))
            name = f
        else:
            self.bad()
        i.addr, i.size, i.lines, i.text = addr, self.pc - addr, self.out, name
        i.next = None if end else self.pc
        if name in ("bsr", "jsr"):
            i.cond = self.pc                                            # the return address, a dispatch target
        return i

    def alu(self, f, e, s, size):
        m = MASK[size]
        if f in "|&^":
            self.rmw(e, size, lambda d: self.logic("%s %s %s" % (d, f, s), size))
        elif f == "cmp":
            self.drop("%s(c, %s, %s, %s)" % (self.use("cmp"), self.rd(e, size), s, m))
        else:
            self.rmw(e, size, lambda d: "%s(c, %s, %s, %s)" % (self.use(f), d, s, m))

    def dyadic(self, op, mode, reg, rx, size, top):
        names = {8: "or", 9: "sub", 11: "cmp", 12: "and", 13: "add"}
        f = {8: "|", 9: "sub", 11: "cmp", 12: "&", 13: "add"}[top]
        if size is None:                                                # adda, suba, cmpa
            size = 4 if op & 0x0100 else 2
            if top in (8, 12):
                self.bad()
            s = self.tosrc(self.ea(mode, reg, size), size)
            if size == 2:
                s = "%s(%s)" % (self.use("sext16"), s)
            if f == "cmp":
                self.drop("%s(c, c->a[%d], %s, %s)" % (self.use("cmp"), rx, s, MASK[4]))
            else:
                self.out.append("c->a[%d] %s= %s;" % (rx, "+" if f == "add" else "-", s))
            return names[top] + "a"
        if op & 0x0100:                                                 # Dn op <ea> -> <ea>
            if top == 11:
                if mode == 1:
                    self.bad("cmpm")
                f, name = "^", "eor"
            else:
                if mode < 2:
                    self.bad("bcd/extended operation")
                name = names[top]
            self.alu(f, self.ea(mode, reg, size), "c->d[%d]" % rx, size)
            return name
        s = self.tosrc(self.ea(mode, reg, size), size)
        self.alu(f, ("d", rx), s, size)
        return names[top]

    def misc(self, op, mode, reg, rx, size, i):
        out = self.out
        if op == 0x4E75:
            out.append("pc = %s(c);" % self.use("pop"))
            out.append("goto dispatch;")
            return None, True, "rts"
        if op & 0xFFF8 == 0x4E50:
            d = s16(self.fetch())
            out.append("%s(c, c->a[%d]);" % (self.use("push"), reg))
            out.append("c->a[%d] = c->a[7];" % reg)
            if d:
                out.append("c->a[7] = %s;" % off("c->a[7]", d))
            return None, False, "link"
        if op & 0xFFF8 == 0x4E58:
            out.append("c->a[7] = c->a[%d];" % reg)
            out.append("c->a[%d] = %s(c);" % (reg, self.use("pop")))
            return None, False, "unlk"
        if op & 0xFFC0 in (0x4E80, 0x4EC0):                             # jsr, jmp
            jsr = op & 0xFFC0 == 0x4E80
            if mode == 7 and reg in (0, 1, 2):
                t = int(self.ea(mode, reg, 4)[1][:-1], 16)
                if jsr:
                    i.call = t
                    out.append("%s(c, %s);" % (self.use("push"), H(self.pc)))
                out.append("goto @;")
                return t, True, "jsr" if jsr else "jmp"
            if mode == 7 and reg == 3:
                if jsr or self.at not in self.tables:
                    self.bad("computed jump")
                base = self.pc + s8(self.w(self.pc) & 0xFF)
                e = self.ea(mode, reg, 4)
                table, count = self.tables[self.at]
                i.table = [base + s16(self.w(table + 2 * k)) for k in range(count)]
                out.append("pc = %s;" % e[1])
                out.append("goto dispatch;")
                return None, True, "jmp"
            e = self.ea(mode, reg, 4)
            if e[0] != "m":
                self.bad()
            out.append("pc = %s;" % e[1])
            if jsr:
                out.append("%s(c, %s);" % (self.use("push"), H(self.pc)))
            out.append("goto dispatch;")
            self.use("pop")
            self.calls_out = True
            return None, True, "jsr" if jsr else "jmp"
        if op & 0xF1C0 == 0x41C0:
            e = self.ea(mode, reg, 4)
            if e[0] != "m":
                self.bad()
            out.append("c->a[%d] = %s;" % (rx, e[1]))
            return None, False, "lea"
        if op & 0xFFF8 == 0x4840:
            self.wr(("d", reg), 4, self.logic("(c->d[%d] << 16) | (c->d[%d] >> 16)" % (reg, reg), 4))
            return None, False, "swap"
        if op & 0xFFC0 == 0x4840:
            e = self.ea(mode, reg, 4)
            out.append("%s(c, %s);" % (self.use("push"), e[1]))
            return None, False, "pea"
        if op & 0xFFB8 == 0x4880:
            n = 4 if op & 0x40 else 2
            x = self.use("sext16" if n == 4 else "sext8")
            self.wr(("d", reg), n, self.logic("%s(c->d[%d])" % (x, reg), n))
            return None, False, "ext"
        if op & 0xFB80 == 0x4880:                                       # movem
            if not op & 0x40:
                self.bad("movem.w")
            regs = self.fetch()
            r = "c->a[%d]" % reg
            name = ["c->d[%d]" % k for k in range(8)] + ["c->a[%d]" % k for k in range(8)]
            if op & 0x0400:
                if mode != 3:
                    self.bad("movem")
                for k in range(16):
                    if regs >> k & 1:
                        if k == 8 + reg:
                            self.bad("movem")
                        out.append("%s = mem_r32(c->e, %s);" % (name[k], r))
                        out.append("%s += 4u;" % r)
            else:
                if mode != 4:
                    self.bad("movem")
                for k in range(16):
                    if regs >> k & 1:
                        if k == 7 - reg:
                            self.bad("movem")
                        out.append("%s -= 4u;" % r)
                        out.append("mem_w32(c->e, %s, %s);" % (r, name[15 - k]))
            return None, False, "movem"
        if size is not None and op & 0xF900 == 0x4000 or size is not None and op & 0xFF00 == 0x4A00:
            kind = op >> 9 & 7
            e = self.ea(mode, reg, size)
            if kind == 1:
                self.wr(e, size, self.logic("0u", size))
                return None, False, "clr"
            if kind == 2:
                self.rmw(e, size, lambda d: "%s(c, 0u, %s, %s)" % (self.use("sub"), d, MASK[size]))
                return None, False, "neg"
            if kind == 3:
                self.rmw(e, size, lambda d: self.logic("~%s" % d, size))
                return None, False, "not"
            if kind == 5:
                self.drop(self.logic(self.rd(e, size), size))
                return None, False, "tst"
        self.bad()

    # ---- the whole ----
    def follow(self, entries):
        todo = list(entries)
        while todo:
            a = todo.pop()
            if a in self.insns:
                continue
            i = self.insns[a] = self.decode(a)
            todo += [t for t in (i.next, i.goto, i.cond) if t is not None] + (i.table or [])
        at = sorted(self.insns)
        for a, b in zip(at, at[1:]):
            if a + self.insns[a].size > b:
                raise Unsupported("overlapping code at %X" % b)

    def emit(self, entries):
        self.follow(entries)
        ins = [self.insns[a] for a in sorted(self.insns)]
        enter = set(entries)
        for i in ins:
            enter |= {i.cond} if i.cond else set()
            enter |= set(i.table or [])
        labels = enter | {i.goto for i in ins if i.goto is not None}
        for k, i in enumerate(ins):
            if i.next is not None and (k + 1 == len(ins) or ins[k + 1].addr != i.next):
                labels.add(i.next)
        o = ["/* ---- the 68000's registers and flags ---- */", "typedef struct M68 {", "    uint32_t d[8], a[8];",
             "    int nf, zf, vf, cf, xf;", "    M68Env *e;", "} M68;", "",
             "#define M68_RETURN 0xFFFFFFFEu          /* the return address of m68_call's caller */", ""]
        self.use("push")
        for name, (_, text) in HELPERS.items():
            if name in self.used:
                o.append(text)
        o += ["/* ---- the recompiled code: %d instructions ---- */" % len(ins), "static void m68_run(M68 *c, uint32_t pc)",
              "{", "dispatch:", "    switch (pc) {"]
        o += ["    case %s: goto L_%X;" % (H(a), a) for a in sorted(enter)]
        if self.calls_out:
            o += ["    case M68_RETURN: return;", "    default:", "        if (!mem_call(c->e, pc, c->d)) return;",
                  "        pc = m68_pop(c);", "        goto dispatch;", "    }"]
        else:
            o += ["    default: return;                     /* M68_RETURN; no other address is reached */", "    }"]
        for k, i in enumerate(ins):
            if i.addr in labels:
                o.append("L_%X:" % i.addr)
            lines = [x.replace("@", "L_%X" % i.goto if i.goto is not None else "@") for x in i.lines]
            note = "/* %X %s */" % (i.addr, i.text)
            if len(lines) == 1 and not lines[0].startswith("uint32_t"):
                o.append("    %-76s %s" % (lines[0], note))
            else:
                o.append("    { %s" % note)
                o += ["        " + x for x in lines]
                o.append("    }")
            if i.next is not None and (k + 1 == len(ins) or ins[k + 1].addr != i.next):
                o.append("    goto L_%X;" % i.next)
        o += ["}", "", "/* the routine at `entry`, to its return */", "static void m68_call(M68 *c, uint32_t entry)", "{",
              "    m68_push(c, M68_RETURN);", "    m68_run(c, entry);", "}"]
        return "\n".join(o) + "\n"
