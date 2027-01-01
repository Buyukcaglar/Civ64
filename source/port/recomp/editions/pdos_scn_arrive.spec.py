# pdos_scn_arrive.c: the spaceship's arrival O2:0BD7 (editions16.py reads this; addresses of docs/dos/OFFSETS.md's listings)
NEEDS = ["dos"]


def _o(*offs):
    return [("ovl02", 0, a) for a in offs]


def _r(s, *offs):
    return [("root", s, a) for a in offs]


PROGRAMS = [
    dict(name="rc_arrive",
         entries=_o(0x0C06,             # the planet's cuts (to 0C56)
                    0x0C60,             # the pages set up (to 0D52)
                    0x0E8E,             # the locals of the text and the pan (to 0ED5)
                    0x10D7,             # a pan step (to 10CC)
                    0x11AB,             # page 0 again (to 11BE)
                    0x11BE,             # the rest of the text (to 11E2)
                    0x1233,             # the landing picture (to 1297)
                    0x135E,             # page 1 to page 0 (to 137E)
                    0x137E,             # the next chunk (to 13BE, or 145F when there is none)
                    0x13BE, 0x1418, 0x143C,     # its drawing, the dot on (to 1430), the dot off (to 1453)
                    0x14C6),            # the end (to 151B)
         probes=_o(0x0C56, 0x0D52, 0x0ED5, 0x10CC, 0x11BE, 0x11E2, 0x1297, 0x137E, 0x13BE, 0x145F, 0x1430, 0x1453, 0x151B),
         hooks=_r(0, 0x033A, 0x033E, 0x077D, 0x07A0, 0x07ED, 0x07FB, 0x0846, 0x084D, 0x0BFA, 0x104F, 0x0382, 0x03FA,
                  0x042B, 0x04D4) +
         _r(0x0182, 0x00B3, 0x0134) + _r(0x01A8, 0x02A4, 0x046C) + _r(0x0238, 0x1BEB) + _r(0x1459, 0x0918) +
         _r(0x1DC4, 0x0523, 0x05DD, 0x065F) + _r(0x1F4D, 0x01AD, 0x0471) + _r(0x1FA1, 0x0220, 0x0254, 0x026C) +
         _r(0x2045, 0x059C, 0x1E22, 0x1E62, 0x1E94, 0x1F6A)),
]
# the six cycling slots: the arguments of R:0000:0382 at O2:12A1..1329, pushed last to first
IMM = {"DOT_Y": ("ovl02", 0, 0x0E9D)}            # the ship's dot
for _i in range(6):
    for _k, _n in enumerate(("HI", "LO", "RATE", "NO")):
        IMM["SLOT%d_%s" % (_i, _n)] = ("ovl02", 0, 0x12A1 + 0x18 * _i + 4 * _k)
