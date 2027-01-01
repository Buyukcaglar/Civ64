# pmap_dos.c: a map square, a city, a unit and the labels' place, DOS's and the PC-98's (editions16.py reads this)
NEEDS = ["dos", "pc98"]
DEST = "map"
M = lambda o: ("root", 0x1AEA, o)
N = lambda s, o: ("p98root", s, o)
PROGRAMS = [
    dict(name="rc_map",
         entries=[M(o) for o in (0x03BA, 0x0E29, 0x0FB3, 0x1326)] + [("root", 0x1E31, 0x119B)] +
         [("root", 0x2045, o) for o in (0x1E22, 0x1E62, 0x1F6A)],
         probes=[M(0x0BA1)],                                 # the visibility byte
         hooks=[M(o) for o in (0x134A, 0x1369, 0x1458, 0x1585, 0x15C1, 0x1836, 0x1894)] +
         [("root", 0, o) for o in (0x0784, 0x07FB, 0x084D, 0x0BFA)] +
         [("root", s, o) for s, o in ((0x0182, 0x005C), (0x0182, 0x0086), (0x01A8, 0x0250), (0x01A8, 0x0268),
                                      (0x0866, 0x25F8), (0x1D05, 0x0A05), (0x1DC4, 0x009A), (0x1DC4, 0x00BA))]),
    dict(name="rc_map98",
         entries=[N(0x1016, o) for o in (0x046E, 0x0D36, 0x0F12, 0x1356)] + [N(0x1356, 0x12F8)] +
         [N(0x1AC3, o) for o in (0x087C, 0x08BC, 0x08EE)],
         probes=[N(0x1016, 0x0A8B)],
         hooks=[N(0x1016, o) for o in (0x1382, 0x13A4, 0x14A0, 0x162C, 0x1668, 0x18DA, 0x194C)] +
         [N(s, o) for s, o in ((0, 0x03FC), (0, 0x041C), (0x00DC, 0x02B0), (0x00DC, 0x0CBD), (0x00DC, 0x0CC8),
                               (0x0321, 0x0078), (0x0321, 0x00AA), (0x0321, 0x01AA), (0x1243, 0x09B8), (0x12FF, 0x00AE),
                               (0x12FF, 0x00DA), (0x1AC3, 0x01A0))]),
]
DATA = [
    ("g_text", "root", 0x2B01, 0x2BA0, 6),                   # the unit's letters
    ("g_text98", "p98root", 0x2C02, 0x22A6, 6),
    ("g_words98", "p98root", 0x2C02, 0x1AE2, 16),            # the PC-98's colours for DOS's
]
IMM = {
    "MAP_X": M(0x0444), "MAP_Y": M(0x0453),                  # the map's corner on the screen
    "MAP_RIGHT": M(0x045F),                                  # its right edge
    "VIS": M(0x0BA1) + ("disp",),
    "LAB_LAST": M(0x0137), "LAB_RIGHT": M(0x0150), "LAB_INK": M(0x0164), "LAB_DOWN": M(0x016C), "LAB_LEFT": M(0x017C),
    "MAP_X98": N(0x1016, 0x04FC), "MAP_Y98": N(0x1016, 0x050B), "MAP98_RIGHT": N(0x1016, 0x0518),
    "VIS98": N(0x1016, 0x0A8B) + ("disp",),
    "LAB98_INK": N(0x1016, 0x0130), "LAB98_COPY": N(0x1016, 0x0136), "LAB98_LAST": N(0x1016, 0x0153),
    "LAB98_RIGHT": N(0x1016, 0x016B), "LAB98_DOWN": N(0x1016, 0x0183), "LAB98_LEFT": N(0x1016, 0x0191),
    "TEXT98_COPY": N(0x0358, 0x1EC2),                        # the letters' copy in play
}
