# pdos_scn_space.c: the spaceship's screen O18:0000, 0259, 0C49 and the PC-98's OVL18 (editions16.py reads this; addresses
# of docs/dos/OFFSETS.md's listings)
NEEDS = ["dos", "pc98", "win"]


def _a(image, s, *offs):
    return [(image, s, a) for a in offs]


PROGRAMS = [
    dict(name="rc_space",
         entries=_a("ovl18", 0,
                    0x0025,             # the page black, the palette (to 0050)
                    0x00D0, 0x0183,     # the five slots set up and started (to 0168), stopped (to 01A3)
                    0x038F,             # a part's shape (to 03B4)
                    0x03B7,             # a part's size (to 03DF)
                    0x0480,             # an unconnected part's frame (to 04AE)
                    0x051C,             # the mass shape (to 0534)
                    0x0AA8,             # the label's string and box (to 0ADA)
                    0x0B01,             # the wait of a star frame (to 0B20)
                    0x0B6C,             # a press or a key (to 0B89 the launch, or 0BFC)
                    0x0C49),            # the stars
         stops=_a("ovl18", 0, 0x0050, 0x0168, 0x01A3, 0x03B4, 0x03DF, 0x04AE, 0x0534, 0x0ADA, 0x0B20, 0x0B89,
                   0x0BFC),
         hooks=_a("root", 0, 0x0382, 0x03FA, 0x042B, 0x07D1, 0x084D, 0x0BFA, 0x104F) +
         _a("root", 0x0182, 0x005C, 0x0134) + _a("root", 0x1D05, 0x0A05) + _a("root", 0x1DC4, 0x005D) +
         _a("root", 0x1FA1, 0x04C0)),
    dict(name="rc_space98",
         entries=_a("p98ovl18", 0,
                    0x0026,             # the page black, the palette (to 0049)
                    0x02D6,             # a part's sprite (to 02FE)
                    0x03DA,             # an unconnected part's frame (to 0408)
                    0x046D,             # the mass shape (to 0485)
                    0x04AE,             # the two lines (to 04DF)
                    0x0A1D,             # the label's box (to 0A38)
                    0x0BBE),            # the stars
         stops=_a("p98ovl18", 0, 0x0049, 0x02FE, 0x0408, 0x0485, 0x04DF, 0x0A38),
         hooks=_a("p98root", 0x00DC, 0x022B, 0x0286, 0x02B0, 0x0711) + _a("p98root", 0x0321, 0x0008, 0x01AA) +
         _a("p98root", 0x1243, 0x09B8) + _a("p98root", 0x12FF, 0x005E) + _a("p98root", 0x1AC3, 0x01A0)),
]
DATA = [("g_pal98", "p98root", 0x2C02, 0x4B5C, 48)]     # the palette of OVL18 0000, rgb4
IMM = {
    "CORE_CELL": ("win", 0x1070, 0x0539),               # the Windows screen's grid
    "CORE_X0": ("win", 0x1070, 0x0546),
    "CORE_Y0": ("win", 0x1070, 0x053C),
    "ARR_STEPS": ("win", 0x11D8, 0x053A),               # its arrival's loops
    "ARR_STEP_TICKS": ("win", 0x11D8, 0x052E),
    "ARR_CAPTION_POLLS": ("win", 0x11D8, 0x06FE),
    "FADE_SPACEST": ("ovl02", 0, 0x1227),
    "FADE_SAD": ("ovl17", 0, 0x0CB5),
}
# the slots: the arguments of R:0000:0382 at O18:00D0..0140, pushed last to first
for _i in range(5):
    for _k, _n in enumerate(("HI", "LO", "RATE", "NO")):
        IMM["SLOT%d_%s" % (_i, _n)] = ("ovl18", 0, 0x00D0 + 0x18 * _i + 4 * _k)
