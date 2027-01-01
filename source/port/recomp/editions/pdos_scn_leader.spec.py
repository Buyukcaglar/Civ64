# pdos_scn_leader.c: the throne room O6:1E43..1F7E with O6:21AC, its sprites 1F99, 2076 and the frame O6:2362, and the
# PC-98's OVL08 1000:2210, 20F2, 2165, 2424 (editions16.py)
NEEDS = ["dos", "pc98"]


def r(seg, *a):
    return [("root", seg, x) for x in a]


def n(seg, *a):
    return [("p98root", seg, x) for x in a]


def o(ovl, *a):
    return [(ovl, 0, x) for x in a]


IMM = {
    "BOX_X": ("ovl06", 0, 0x2554),
    "BOX_Y": ("ovl06", 0, 0x185B),
}
DATA = [
    ("g_names", "root", 0x2B01, 0x3AD8, 0x48),            # the files' names
    ("g_ds98", "p98root", 0x2C02, 0x38FA, 0x25A),       # the portraits by tribe, the places, the files' names
    ("g_court98", "p98root", 0x25D1, 0x0010, 15),       # the court by portrait
]
PROGRAMS = [
    dict(name="rc_leader", entries=o("ovl06", 0x1E43, 0x1F99, 0x2076, 0x21AC, 0x2362),
         stops=o("ovl06", 0x1F84, 0x203F, 0x211C), probes=o("ovl06", 0x23AF, 0x247D, 0x24C5),
         hooks=r(0x0000, 0x077D, 0x07A0, 0x07FB, 0x0833, 0x084D, 0x0BFA) + r(0x01A8, 0x0250, 0x0268, 0x02A4) +
         r(0x0ADE, 0x22B5) + r(0x1DC4, 0x065F) + r(0x1FA1, 0x0254, 0x0288) + r(0x2045, 0x1E62)),
    dict(name="rc_leader98", entries=o("p98ovl08", 0x2210, 0x20F2, 0x2165, 0x2424, 0x2664, 0x2744, 0x27F6),
         stops=o("p98ovl08", 0x2145, 0x21AF),
         hooks=n(0x0000, 0x03FC, 0x041C, 0x0492, 0x06A6) + n(0x00DC, 0x0255, 0x02A9, 0x02B0) + n(0x0321, 0x01AA) +
         n(0x0825, 0x2508) + n(0x1A1B, 0x0302, 0x037C, 0x0392) + n(0x1AC3, 0x01A0)),
]
