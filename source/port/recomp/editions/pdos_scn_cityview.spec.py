# pdos_scn_cityview.c: the city view, the founding scene, the city animations (editions16.py reads this; addresses of
# docs/dos/OFFSETS.md's listings and docs/pc98-graphics-record.md 4.6)
NEEDS = ["dos", "pc98", "win"]


def _a(image, seg, *offs):
    return [(image, seg, o) for o in offs]


PROGRAMS = [
    dict(name="rc_cv19",
         entries=_a("ovl19", 0,
                    0x0913, 0x0E47,             # the view: its picture (to 0E14), then the screen (to 0FEE)
                    0x0E41, 0x0EBE, 0x0F42, 0x0F7D,     # it goes on after the dissolve, the fade, the 60 frames, the key
                    0x0FAD,                     # its end (to 0FD4)
                    0x0977, 0x0B0D, 0x0BA9,     # a big wonder (to 0939), a road's mask (to 0B88), a cell (to 0B9B)
                    0x0AFA, 0x0FF4, 0x102E, 0x106C,     # the grid, its road, house, building or wonder
                    0x111F, 0x137F, 0x1606,     # the citizens, the cuts, a wonder's
                    0x1687, 0x16AA, 0x17AC, 0x17EE, 0x1816,     # the animations (the glue's g_at)
                    0x18D7, 0x19BE, 0x1A00, 0x1A28,
                    0x1AF2, 0x1B79, 0x1BBA, 0x1BE2),
         probes=_a("ovl19", 0, 0x0939, 0x0A2F, 0x0B4A, 0x0B88, 0x0B9B, 0x0E14, 0x0E94, 0x0F1F, 0x0FD4, 0x0FEE, 0x16A0,
                   0x17AC, 0x17CF, 0x187D, 0x1852, 0x19BE, 0x19E1, 0x1AA2, 0x1A73, 0x1B74, 0x1B9C, 0x1C64, 0x1C35),
         hooks=_a("root", 0, 0x033A, 0x033E, 0x0382, 0x03FA, 0x042B, 0x04AA, 0x077D, 0x0797, 0x07A0, 0x07B5, 0x07ED,
                  0x07FB, 0x084D, 0x0BFA) +
         _a("root", 0x0182, 0x00B3, 0x0134) + _a("root", 0x01A8, 0x0223, 0x0250, 0x0268, 0x02A4, 0x046C) +
         _a("root", 0x0238, 0x1720, 0x1BEB) + _a("root", 0x0403, 0x4545) + _a("root", 0x0ADE, 0x22B5) +
         _a("root", 0x0D12, 0x6DA1) + _a("root", 0x1459, 0x08C6, 0x0918) + _a("root", 0x1D05, 0x0018) +
         _a("root", 0x1DC4, 0x007C, 0x0523, 0x0626, 0x065F, 0x0698) + _a("root", 0x1FA1, 0x0254, 0x026C, 0x0288) +
         _a("root", 0x2045, 0x2098, 0x32B4)),
    dict(name="rc_cv22",
         entries=_a("ovl22", 0, 0x0EDC, 0x0F25, 0x101F, 0x1047, 0x10CC, 0x1123),    # the founding: the settlers' cuts,
         probes=_a("ovl22", 0, 0x0F25, 0x0FFD, 0x10A7, 0x1078, 0x1104, 0x1143),     # the picture, a step, a figure, the
         stops=_a("ovl22", 0, 0x1119),                                              # fade, the end without a view
         hooks=_a("root", 0, 0x033A, 0x033E, 0x04D4, 0x077D, 0x07A0, 0x07FB, 0x084D, 0x0BFA) +
         _a("root", 0x0182, 0x00B3) + _a("root", 0x01A8, 0x0223, 0x0250, 0x02A4) + _a("root", 0x0238, 0x1720, 0x1BEB) +
         _a("root", 0x0403, 0x4545) + _a("root", 0x1459, 0x08C6) + _a("root", 0x1DC4, 0x0523) +
         _a("root", 0x1FA1, 0x0254, 0x026C) + _a("root", 0x2045, 0x1E22, 0x2098)),
    # a number held between two, an advance known, a specialist's type
    dict(name="rc_cvroot", entries=_a("root", 0x1DC4, 0x007C) + _a("root", 0x0ADE, 0x22B5) + _a("root", 0x0D12, 0x6DA1),
         hooks=[]),
    # the PC-98's OVL19: the same places
    dict(name="rc_cv98",
         entries=_a("p98ovl19", 0, 0x0A02, 0x1111, 0x10F2, 0x0A88, 0x0C9A, 0x1228, 0x126A, 0x1384, 0x1C2E, 0x1D84, 0x15F0,
                    0x163E, 0x1757, 0x1832, 0x1933, 0x1A1F, 0x1B4C),
         probes=_a("p98ovl19", 0, 0x106D, 0x119B, 0x1108, 0x0A4A, 0x0B58, 0x0D4C, 0x16DB, 0x179F, 0x1797, 0x18B7, 0x1992,
                   0x197E, 0x1ACE, 0x1BB8, 0x1BA4),
         stops=_a("p98ovl19", 0, 0x15ED),
         hooks=_a("p98root", 0x0000, 0x03C8, 0x03FC, 0x041C, 0x0470, 0x0492, 0x067C, 0x06A6) +
         _a("p98root", 0x0092, 0x0004) +
         _a("p98root", 0x00DC, 0x000E, 0x0012, 0x01F3, 0x020F, 0x0255, 0x02A9, 0x02B0, 0x043F) +
         _a("p98root", 0x0321, 0x00E0) + _a("p98root", 0x0358, 0x1840) +
         _a("p98root", 0x054C, 0x2C9E, 0x2CE8) + _a("p98root", 0x0825, 0x2508) +
         _a("p98root", 0x1243, 0x0028) + _a("p98root", 0x12FF, 0x0088, 0x055A) +
         _a("p98root", 0x194C, 0x0998, 0x0A04) + _a("p98root", 0x1A1B, 0x0322, 0x0360, 0x037C, 0x0392) +
         _a("p98root", 0x1AC3, 0x01A0)),
    dict(name="rc_cv98f", entries=_a("p98ovl22", 0, 0x0FF3, 0x1080, 0x1124),
         probes=_a("p98ovl22", 0, 0x102D, 0x10A9, 0x1174), stops=_a("p98ovl22", 0, 0x120C),
         hooks=_a("p98root", 0x0000, 0x03C8, 0x03FC, 0x0492, 0x067C, 0x06A6) +
         _a("p98root", 0x00DC, 0x000E, 0x0012, 0x0255, 0x02A9, 0x02B0, 0x043F) +
         _a("p98root", 0x0321, 0x00E0, 0x01AA) + _a("p98root", 0x0358, 0x1840, 0x1DBC, 0x1E78) +
         _a("p98root", 0x194C, 0x0998) + _a("p98root", 0x1A1B, 0x0302, 0x037C, 0x0392) +
         _a("p98root", 0x1AC3, 0x087C)),
    dict(name="rc_cv98root", entries=_a("p98root", 0x12FF, 0x0088) + _a("p98root", 0x0825, 0x2508),
         hooks=_a("p98root", 0x1AC3, 0x01A0)),
    dict(name="rc_cv98spec", entries=_a("p98ovl01", 0, 0x662A), hooks=_a("p98root", 0x1AC3, 0x01A0)),
]
IMM = {
    "CV_FONT": ("ovl19", 0, 0x0D6F),
    "CV_DISSOLVE": ("ovl19", 0, 0x0E34),
    "CV_FOUND_X0": ("ovl22", 0, 0x1007),
    "CV_INV_LAST": ("ovl19", 0, 0x1811),
    "CV_RIOT_N": ("ovl19", 0, 0x1A76),
    "CV_LOVE_N": ("ovl19", 0, 0x1C38),
    # a cell's place beside the grid's: roads, houses, buildings, wonders; then the PC-98's
    "CV_ROAD_X": ("ovl19", 0, 0x101C),
    "CV_ROAD_Y": ("ovl19", 0, 0x1007),
    "CV_HOUSE_Y": ("ovl19", 0, 0x1047),
    "CV_BLD_X": ("ovl19", 0, 0x10A1),
    "CV_BLD_Y": ("ovl19", 0, 0x1085),
    "CV_WONDER_Y": ("ovl19", 0, 0x10EB),
    "CV_WONDER_UP": ("ovl19", 0, 0x10FA),
    "CV98_ROAD_X": ("p98ovl19", 0, 0x1257),
    "CV98_ROAD_Y": ("p98ovl19", 0, 0x1242),
    "CV98_HOUSE_Y": ("p98ovl19", 0, 0x128C),
    "CV98_BLD_X": ("p98ovl19", 0, 0x0EBE),
    "CV98_BLD_Y": ("p98ovl19", 0, 0x0EA0),
    "CV98_WONDER_X": ("p98ovl19", 0, 0x0F11),
    "CV98_WONDER_Y": ("p98ovl19", 0, 0x0F31),
    "CV98_WONDER_UP": ("p98ovl19", 0, 0x0F42),
    "CV98_FONT": ("p98ovl19", 0, 0x1115),
    # the founding's strip, the animations' half of the screen, their counters' ends
    "CV98_STRIP_Y": ("p98ovl22", 0, 0x10FE),
    "CV98_STRIP_H": ("p98ovl22", 0, 0x1109),
    "CV98_HALF": ("p98ovl19", 0, 0x1731),
    "CV98_INV_END": ("p98ovl19", 0, 0x17DD),
    "CV98_RIOT_END": ("p98ovl19", 0, 0x19D0),
    "CV98_LOVE_FROM": ("p98ovl19", 0, 0x1B1C),
    "CV98_LOVE_END": ("p98ovl19", 0, 0x1BF6),
    # the Windows animations' counters (11B0:1B63, 1FAC, 237C), the y of the view's message (11B0:10A7)
    "CV_INV_DI": ("win", 0x11B0, 0x1E1A),
    "CV_INV_STEP": ("win", 0x11B0, 0x1F2B),
    "CV_RIOT_DI": ("win", 0x11B0, 0x21CF),
    "CV_RIOT_STEP": ("win", 0x11B0, 0x22FB),
    "CV_LOVE_DI": ("win", 0x11B0, 0x2525),
    "CV_LOVE_STEP": ("win", 0x11B0, 0x2651),
    "CV_Y_MESSAGE": ("win", 0x11B0, 0x109C),
}
