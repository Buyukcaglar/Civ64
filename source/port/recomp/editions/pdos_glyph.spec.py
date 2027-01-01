# pdos_glyph.c: the driver's text engine and the root's text helpers (editions16.py reads this)
NEEDS = ["dos"]
G = lambda o: ("mgraphic", 0, o)
T = lambda o: ("root", 0x0182, o)
W = lambda o: ("root", 0x1F4D, o)
LIB = lambda o: ("root", 0x2045, o)
DATA = [                                             # the tokens' names, and the table of their addresses
    ("rc_token_names", "root", 0x2B01, 0x3018, 31),
    ("rc_token_table", "root", 0x2B01, 0x30AE, 10),
]
PROGRAMS = [
    dict(name="rc_engine", hooks=[], probes=[G(0x0FDF)], tables={G(0x13B0): (0, 0)}, plots=[G(0x105C), G(0x1096)],
         entries=[G(o) for o in (0x11F0, 0x1328, 0x125C, 0x1208, 0x12BE, 0x0FAC, 0x020C)]),
    dict(name="rc_text", hooks=[("root", 0, 0x0802), ("root", 0, 0x078B), ("root", 0, 0x07C3)] +
         [LIB(o) for o in (0x1E94, 0x1E22, 0x1E62, 0x29AC)],
         entries=[T(o) for o in (0x002A, 0x005C, 0x0086, 0x00B3, 0x00EF)] +
         [W(o) for o in (0x0000, 0x0088, 0x0471, 0x04F7)]),
]
