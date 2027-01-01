# pdos_scn_custom.c: Customize World's transition and questions R:01A8:0591 and the help screen O4:0000 (editions16.py)
NEEDS = ["dos"]


def r(seg, *a):
    return [("root", seg, x) for x in a]


HELP = (0x066A, 0x06C7, 0x0724, 0x0781)     # int 3Fh, the overlay manager: five bytes each, the program goes on behind them
PROGRAMS = [
    dict(name="rc_custom", entries=r(0x01A8, 0x0591, 0x0623, *(a + 5 for a in HELP)),
         stops=r(0x01A8, 0x061D, 0x078E, *(a + 2 for a in HELP)),
         hooks=r(0x0000, 0x04D4, 0x07FB, 0x0BFA, 0x16AE) + r(0x01A8, 0x0250, 0x0268, 0x02A4) + r(0x0238, 0x0008) +
         r(0x1FA1, 0x0220) + r(0x2045, 0x1E62)),
    dict(name="rc_custom_help", entries=[("ovl04", 0, 0)],
         hooks=r(0x0000, 0x0BFA) + r(0x0182, 0x00B3) + r(0x01A8, 0x0250, 0x0268) + r(0x0866, 0x25B6, 0x25D7) +
         r(0x1459, 0x0918) + r(0x1F4D, 0x0088, 0x01AD) + r(0x2045, 0x1E22, 0x1E62, 0x298A)),
]
