# pdos_scn_world.c: the World Map, the mini palace, the wonder icons (editions16.py reads this; addresses of
# docs/dos/OFFSETS.md's listings and docs/pc98-graphics-record.md 4.10)
NEEDS = ["dos", "pc98"]


def _a(image, seg, *offs):
    return [(image, seg, o) for o in offs]


PROGRAMS = [
    # the World Map O12:0000: whole, its offsets (0048 to 017A), one square (02B6 to 02AA)
    dict(name="rc_world",
         entries=_a("ovl12", 0, 0x0000, 0x0048, 0x02B6),
         probes=_a("ovl12", 0, 0x017A, 0x0310, 0x01CB, 0x01EF, 0x0266, 0x02AA),
         hooks=_a("root", 0, 0x07FB, 0x0BFA) + _a("root", 0x01A8, 0x0250, 0x0268) + _a("root", 0x1459, 0x0918) +
         _a("root", 0x1AEA, 0x1326, 0x134A, 0x1369, 0x1458, 0x14E0, 0x1585) + _a("root", 0x1DC4, 0x00BA) +
         _a("root", 0x1E31, 0x119B)),
    # Top 5's wonder icons
    dict(name="rc_icons", entries=_a("ovl03", 0, 0x0BA5), probes=_a("ovl03", 0, 0x0BFA), stops=_a("ovl03", 0, 0x0C27),
         hooks=_a("root", 0x0D12, 0x6ED4, 0x7045) + _a("root", 0x1DC4, 0x007C)),
    # the Score's: its first line (to 0F02), an icon on a line (to 0F91)
    dict(name="rc_score", entries=_a("ovl20", 0, 0x0EF9, 0x0F80), stops=_a("ovl20", 0, 0x0F02, 0x0F91),
         hooks=_a("root", 0x0D12, 0x7045)),
    # the map's library; the palace's ground line (to 14CD) and a slot (to 16D5)
    dict(name="rc_lib",
         entries=_a("root", 0x1AEA, 0x1326, 0x1369, 0x1458, 0x14E0, 0x1585) + _a("root", 0x1DC4, 0x007C, 0x00BA) +
         _a("root", 0x1E31, 0x119B) + _a("root", 0x0238, 0x14A3, 0x16B6),
         stops=_a("root", 0x0238, 0x14CD, 0x16D5),
         hooks=_a("root", 0x0866, 0x25F8) + _a("root", 0x1AEA, 0x17CF) + _a("root", 0x0182, 0x000A) +
         _a("root", 0, 0x084D)),
    # the PC-98's OVL13 1000:0000 and its library
    dict(name="rc_world98", entries=_a("p98ovl13", 0, 0x0000, 0x00F4, 0x0377),
         probes=_a("p98ovl13", 0, 0x013A, 0x01E9, 0x023D),
         hooks=_a("p98root", 0x1AC3, 0x01A0) + _a("p98root", 0, 0x03FC, 0x041C) + _a("p98root", 0x054C, 0x2C9E, 0x2CE8) +
         _a("p98root", 0x194C, 0x0A04) + _a("p98root", 0x0321, 0x01AA) + _a("p98root", 0x1243, 0x09B8) +
         _a("p98root", 0x1016, 0x1356, 0x1382, 0x13A4, 0x14A0, 0x1574, 0x162C) + _a("p98root", 0x12FF, 0x00DA) +
         _a("p98root", 0x1356, 0x12F8)),
    dict(name="rc_lib98", entries=_a("p98root", 0x1016, 0x1356, 0x13A4, 0x14A0, 0x1574, 0x162C) +
         _a("p98root", 0x1356, 0x12F8),
         hooks=_a("p98root", 0x1AC3, 0x01A0) + _a("p98root", 0x0092, 0x0259, 0x0296)),
]
