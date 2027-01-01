# pdos_menu.c: the menu bar and the menus' rows, DOS's; their places on the PC-98 (editions16.py reads this)
NEEDS = ["dos", "pc98"]
C = lambda o: ("root", 0x1C84, o)
B = lambda o: ("root", 0x0238, o)
Q = lambda o: ("p98root", 0x11BD, o)
T = lambda o: ("p98root", 0x0358, o)
PROGRAMS = [
    dict(name="rc_menu",
         entries=[C(o) for o in (0x00AD, 0x013B, 0x01D8, 0x0615, 0x06E4, 0x07AF)] +
         [("root", 0x2045, 0x1E22), ("root", 0x2045, 0x1E62)],
         stops=[C(o) for o in (0x00F9, 0x0162, 0x05EB, 0x064C, 0x0729, 0x07E6)],     # behind the menu box
         hooks=[("root", s, o) for s, o in ((0x0403, 0x3FD0), (0x0ADE, 0x22B5), (0x1AEA, 0x134A), (0x1AEA, 0x1585),
                                            (0x1D05, 0x0000))]),
    dict(name="rc_bar", entries=[B(0x0FEA)], hooks=[("root", 0, 0x0BFA), ("root", 0x0182, 0x005C)]),
    dict(name="rc_bar98", entries=[T(0x10D6)],
         hooks=[("p98root", s, o) for s, o in ((0x0321, 0x0078), (0x0321, 0x01AA), (0x1AC3, 0x01A0))]),
]
IMM = {
    "ZONE": C(0x0020), "ZONE_LAST": C(0x0015),
    # the boxes' places, x and y
    "GAME_X": C(0x00EC), "GAME_Y": C(0x00E8), "OPTIONS_X": C(0x0155), "OPTIONS_Y": C(0x0151),
    "ORDERS_X": C(0x05DE), "ORDERS_Y": C(0x05DA), "ADVISORS_X": C(0x063F), "ADVISORS_Y": C(0x063B),
    "WORLD_X": C(0x071C), "WORLD_Y": C(0x0718), "PEDIA_X": C(0x07D9), "PEDIA_Y": C(0x07D5),
    "GAME98_X": Q(0x00E5), "OPTIONS98_X": Q(0x014A), "ORDERS98_X": Q(0x0653), "ADVISORS98_X": Q(0x06BF),
    "WORLD98_X": Q(0x0785), "PEDIA98_X": Q(0x083F),
    # the titles' x
    "TITLE0": B(0x100D), "TITLE1": B(0x1025), "TITLE2": B(0x103D), "TITLE3": B(0x1055), "TITLE4": B(0x106D),
    # the flags' bits, the advances asked for
    "REPLAY_BIT": C(0x00D0), "SHIP_BITS": C(0x06EA), "ADV_RAIL": C(0x02B4), "ADV_FORTRESS": C(0x0454),
    # the orders' keys
    "K_NONE": C(0x0253), "K_CITY": C(0x0288), "K_ROAD": C(0x02A8), "K_WATER": C(0x037A), "K_MINE": C(0x03F9),
    "K_CLEAN": C(0x0429), "K_FORT": C(0x04C9), "K_WAIT": C(0x04E3), "K_SENTRY": C(0x04ED), "K_GOTO": C(0x04F7),
    "K_PILLAGE": C(0x0536), "K_HOME": C(0x0556), "K_UNLOAD": C(0x05B2), "K_DISBAND": C(0x05D6),
    # the first byte of a line that is a row
    "ROW_A": ("root", 0x1D05, 0x04EF), "ROW_B": ("root", 0x1D05, 0x04F3),
}
