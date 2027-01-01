# pdos_scn_init.c: the introduction text after the setup, DOS's and the PC-98's screen (editions16.py reads this)
NEEDS = ["dos", "pc98"]


def far(image, *a):
    return [(image, s, o) for s, o in a]


PROGRAMS = [
    dict(name="rc_init", entries=[("ovl05", 0, 0x0657), ("ovl05", 0, 0x0745)], stops=[("ovl05", 0, 0x0740), ("ovl05", 0, 0x07BD)],
         hooks=far("root", (0x0000, 0x07FB), (0x0000, 0x0BFA), (0x01A8, 0x0250), (0x01A8, 0x0268), (0x01A8, 0x046C),
                   (0x0866, 0x260E), (0x0ADE, 0x22B5), (0x1F4D, 0x0088), (0x1F4D, 0x044F), (0x2045, 0x1E22),
                   (0x2045, 0x1E62), (0x2045, 0x1E94))),
    dict(name="rc_init98", entries=[("p98ovl07", 0, 0x0837)], stops=[("p98ovl07", 0, 0x08A8)],
         hooks=far("p98root", (0x0321, 0x01AA), (0x054C, 0x2D4A), (0x00DC, 0x0255), (0x1487, 0x009E))),
    dict(name="rc_init_frame98", entries=[("p98root", 0x054C, 0x2D4A)],
         hooks=far("p98root", (0x1AC3, 0x01A0), (0x1243, 0x09B8))),
]
IMM = {"INIT_PREPARE": ("root", 0x1F4D, 0x0464)}        # the columns that R:1F4D:044F prepares a text for
