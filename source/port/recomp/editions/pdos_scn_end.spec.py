# pdos_scn_end.c: the power graph, the rating, the replay, the conqueror (editions16.py reads this; addresses of
# docs/dos/OFFSETS.md's listings and docs/pc98-graphics-record.md 4.19)
NEEDS = ["dos", "pc98"]


def _a(image, seg, *offs):
    return [(image, seg, o) for o in offs]


def _r(seg, *offs):
    return _a("root", seg, *offs)


def _q(seg, *offs):
    return _a("p98root", seg, *offs)


PROGRAMS = [
    # O12:0573: the scale (05A1 to the frame, then 068E to 071B), the lines (0733 to 07EA)
    dict(name="rc_graph", entries=_a("ovl12", 0, 0x05A1, 0x068E, 0x0698, 0x06D8, 0x0733),
         stops=_a("ovl12", 0, 0x05C1, 0x071B, 0x07EA), probes=_a("ovl12", 0, 0x06A9, 0x06CF, 0x06EF),
         hooks=_r(0x1D05, 0x0A05) + _r(0x0182, 0x000A, 0x005C)),
    # O3:065D: the rank (0663 to 06BA), the screen (to 0984)
    dict(name="rc_rating", entries=_a("ovl03", 0, 0x0663, 0x06AF), stops=_a("ovl03", 0, 0x0984, 0x09A8),
         probes=_a("ovl03", 0, 0x06BA),
         hooks=_r(0, 0x0784, 0x07FB, 0x0BFA) + _r(0x0182, 0x00B3) + _r(0x01A8, 0x0268, 0x046C) +
         _r(0x0866, 0x25B6, 0x260E) + _r(0x1DC4, 0x03CE, 0x0500) + _r(0x1D05, 0x0A66) + _r(0x2045, 0x1E22, 0x1F6A)),
    # overlay 9: the replay's map, its bar, a city's territory and the nearest city; the conqueror's parts
    dict(name="rc_replay",
         entries=_a("ovl09", 0, 0x0113, 0x0935, 0x0A64, 0x0AC8, 0x0DF4, 0x0E5B, 0x0FFD, 0x1059, 0x1081, 0x10DB, 0x1254,
                    0x12A3, 0x13E3, 0x1490, 0x1520),
         stops=_a("ovl09", 0, 0x0191, 0x0978, 0x0E14, 0x0F35, 0x1054, 0x1069, 0x11D3, 0x129E, 0x1358, 0x1490 + 0x3E,
                  0x1540),
         probes=_a("ovl09", 0, 0x11A5),
         hooks=_r(0, 0x077D, 0x07FB, 0x084D, 0x0BFA) + _r(0x0182, 0x005C, 0x00B3) + _r(0x1AEA, 0x134A, 0x1942) +
         _r(0x1DC4, 0x007C, 0x0289) + _r(0x1F4D, 0x04F7) + _r(0x1FA1, 0x01A2, 0x0254) + _r(0x2045, 0x1E22, 0x1E62)),
    dict(name="rc_lib", entries=_r(0x1DC4, 0x007C, 0x0208, 0x0289) + _r(0x2045, 0x2AC2), hooks=[]),
    # the PC-98's: OVL13, OVL05, OVL11 and the root's small ones
    dict(name="rc_graph98", entries=_a("p98ovl13", 0, 0x077E), stops=_a("p98ovl13", 0, 0x0862), hooks=_q(0x0321, 0x0008)),
    dict(name="rc_rating98", entries=_a("p98ovl05", 0, 0x07CB), stops=_a("p98ovl05", 0, 0x0A4C),
         hooks=_q(0, 0x041C, 0x0470) + _q(0x054C, 0x2C9E, 0x2D4A) + _q(0x0321, 0x00E0, 0x01AA) + _q(0x0358, 0x1ED0) +
         _q(0x1243, 0x0A20) + _q(0x12FF, 0x0450, 0x04B4) + _q(0x1AC3, 0x087C, 0x08EE)),
    dict(name="rc_replay98",
         entries=_a("p98ovl11", 0, 0x0A09, 0x102A, 0x11A0, 0x11D8, 0x1234, 0x1356, 0x1498),
         stops=_a("p98ovl11", 0, 0x0A38, 0x1100, 0x11F8, 0x1285, 0x14DA),
         hooks=_q(0x00DC, 0x0255, 0x02B0) + _q(0x0321, 0x0078, 0x00E0, 0x01AA) + _q(0x1A1B, 0x0302, 0x0392) +
         _q(0x1AC3, 0x087C, 0x08BC, 0x08EE)),
    dict(name="rc_lib98", entries=_q(0x054C, 0x2D4A) + _q(0x12FF, 0x0450),
         hooks=_q(0x0321, 0x01AA) + _q(0x1243, 0x09B8) + _q(0x1AC3, 0x01A0)),
]
DATA = [("g_trophy98", "p98root", 0x2C02, 0x40C8, 14)]         # the trophies' x by victim
IMM = {
    "OCEAN": ("ovl09", 0, 0x0177),          # the terrain not drawn as land
    "BAR_W": ("ovl09", 0, 0x0935),          # the room of the bar's text
    "CONQ_FONT": ("ovl09", 0, 0x0E33),
    "CONQ98_FONT": ("p98ovl11", 0, 0x1002),
    "CONQ_STRIP_Y": ("ovl09", 0, 0x10C3),   # SLAM2's row in page 1
}
