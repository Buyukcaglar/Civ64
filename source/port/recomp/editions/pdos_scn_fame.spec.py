# pdos_scn_fame.c: the Hall of Fame O3:00D7 (editions16.py reads this; addresses of docs/dos/OFFSETS.md's listings) and
# the PC-98's OVL05 1000:00EA
NEEDS = ["dos", "pc98"]


def _a(image, seg, *offs):
    return [(image, seg, o) for o in offs]


PROGRAMS = [
    # the routine to its button (0174); an entry's lines from 01D1 on
    dict(name="rc_fame", entries=_a("ovl03", 0, 0x00D7, 0x01D1), stops=_a("ovl03", 0, 0x0174),
         hooks=_a("root", 0, 0x0784, 0x0BFA) + _a("root", 0x0182, 0x000A, 0x005C, 0x00B3, 0x00EF) +
         _a("root", 0x1DC4, 0x0337, 0x0500) + _a("root", 0x2045, 0x1E22, 0x1E62, 0x1E94, 0x1F6A, 0x2AC2)),
    # the population, and the C library's strings
    dict(name="rc_lib", entries=_a("root", 0x1DC4, 0x0337) + _a("root", 0x2045, 0x1E22, 0x1E62, 0x1E94, 0x1F6A, 0x2AC2),
         hooks=[]),
    dict(name="rc_fame98", entries=_a("p98ovl05", 0, 0x00EA), stops=_a("p98ovl05", 0, 0x018E),
         hooks=_a("p98root", 0x1AC3, 0x01A0, 0x087C, 0x08BC, 0x08EE) + _a("p98root", 0x12FF, 0x03B2, 0x04B4) +
         _a("p98root", 0x0321, 0x0008, 0x0078, 0x00E0, 0x0124, 0x01AA) + _a("p98root", 0x0358, 0x1ED0)),
]
# the PC-98's place and limit of an entry's first line
IMM = {"FAME98_X": ("p98ovl05", 0, 0x01F2), "FAME98_W": ("p98ovl05", 0, 0x040F)}
