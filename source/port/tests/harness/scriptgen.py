"""scriptgen.py - helpers that write harness scripts (tests/headless/harness.c load_script) for the
phase-4 scenarios (tests/harness/scenarios.py, P4-8)."""

VK = {c: (0x41 + i) for i, c in enumerate("ABCDEFGHIJKLMNOPQRSTUVWXYZ")}
SCAN = {"A": 0x1E, "B": 0x30, "C": 0x2E, "D": 0x20, "E": 0x12, "F": 0x21, "G": 0x22, "H": 0x23,
        "I": 0x17, "J": 0x24, "K": 0x25, "L": 0x26, "M": 0x32, "N": 0x31, "O": 0x18, "P": 0x19,
        "Q": 0x10, "R": 0x13, "S": 0x1F, "T": 0x14, "U": 0x16, "V": 0x2F, "W": 0x11, "X": 0x2D,
        "Y": 0x15, "Z": 0x2C, "0": 0x0B, "1": 0x02, "2": 0x03, "3": 0x04, "4": 0x05, "5": 0x06,
        "6": 0x07, "7": 0x08, "8": 0x09, "9": 0x0A}


class Script:
    def __init__(self, header):
        self.lines = ["# " + l if l else "#" for l in header.strip("\n").split("\n")]
        self.hwnd = None

    def comment(self, text):
        self.lines += ["# " + l for l in text.strip("\n").split("\n")]

    def target(self, h):
        if h != self.hwnd:
            self.lines.append("hwnd active" if h == "active" else "hwnd %X" % h)
            self.hwnd = h

    def at(self, t, ev):
        self.lines.append("at %d %s" % (t, ev))

    def char(self, t, c, h=0):
        self.target(h)
        self.at(t, "char %02X" % (ord(c) if isinstance(c, str) else c))

    def key(self, t, k, ch=True, h=0):
        """a whole key press of letter/digit k (with its character when ch)"""
        self.target(h)
        vk = ord(k.upper())
        sc = SCAN[k.upper()]
        if ch:
            self.at(t, "keydown %02X %02X %02X" % (vk, sc, ord(k.lower())))
        else:
            self.at(t, "keydown %02X %02X" % (vk, sc))
        self.at(t + 50, "keyup %02X %02X" % (vk, sc))

    def vkey(self, t, vk, sc, ch=None, h=0):
        self.target(h)
        if ch is None:
            self.at(t, "keydown %02X %02X" % (vk, sc))
        else:
            self.at(t, "keydown %02X %02X %02X" % (vk, sc, ch))
        self.at(t + 50, "keyup %02X %02X" % (vk, sc))

    def space(self, t, h=0):
        self.vkey(t, 0x20, 0x39, 0x20, h)

    def enter(self, t, h=0):
        self.vkey(t, 0x0D, 0x1C, 0x0D, h)

    def menu(self, t, popup, item=None, h=0):
        """M1: Alt+popup letter, then the item letter (a char in the menu loop) 600 ms later"""
        self.target(h)
        vk = ord(popup.upper())
        sc = SCAN[popup.upper()]
        self.at(t, "keydown 12 38")
        self.at(t + 50, "keydown %02X %02X %02X" % (vk, sc, ord(popup.lower())))
        self.at(t + 100, "keyup %02X %02X" % (vk, sc))
        self.at(t + 150, "keyup 12 38")
        if item is not None:
            self.char(t + 600, item.lower(), h)

    def peek(self, t, popup, h=0):
        """opens a popup (the trace's popup event lists its items) and closes it: Escape twice"""
        self.menu(t, popup, None, h)
        self.vkey(t + 800, 0x1B, 0x01, None, h)
        self.vkey(t + 1100, 0x1B, 0x01, None, h)
        return t + 2000

    def arrows(self, t, popup, n, h=0):
        """M1 by arrows (an item whose label has no usable mnemonic): the popup opens on its first
        item; n Down presses (separators are skipped, grayed items are not) and Return"""
        self.menu(t, popup, None, h)
        for k in range(n):
            self.vkey(t + 600 + 150 * k, 0x28, 0x150, None, h)
        self.vkey(t + 600 + 150 * n, 0x0D, 0x1C, None, h)
        return t + 600 + 150 * n + 2000

    def ctrl(self, t, k, h=0):
        """M2: an accelerator Ctrl+k"""
        self.target(h)
        vk = ord(k.upper())
        sc = SCAN[k.upper()]
        self.at(t, "keydown 11 1D")
        self.at(t + 50, "keydown %02X %02X" % (vk, sc))
        self.at(t + 100, "keyup %02X %02X" % (vk, sc))
        self.at(t + 150, "keyup 11 1D")

    def click(self, t, x, y, h=0):
        """a left click at screen x y (hwnd 0: raw input routed by the window manager) or at the
        client point x y of window h"""
        self.target(h)
        self.at(t, "ldown %d %d" % (x, y))
        self.at(t + 50, "lup %d %d" % (x, y))

    def write(self, path):
        open(path, "w", encoding="utf-8", newline="\n").write("\n".join(self.lines) + "\n")


def load_save(s):
    s.comment("At the title menu (MenuZ 0x2004, about 21.2 s) 'l' selects Load a Saved Game and Enter\n"
              "confirms; the Open dialog takes the first --file-answer (CAE3540B.SAV).  The map waits for\n"
              "orders from about 23.2 s.")
    s.char(22000, "l", 0x2004)
    s.char(22500, 0x0D, 0x2004)
