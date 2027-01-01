# pdos_scn_slots.c: the Load and Save screens O11:0000, 036A, a slot's description O11:0103, the menu's keys
# R:1D05:01EB, the PC-98's screen OVL12 1000:0642 and the Windows program's RLLDecode 10F8:040A (editions16.py)
NEEDS = ["dos", "pc98", "win"]


def r(seg, *a):
    return [("root", seg, x) for x in a]


def o(*a):
    return [("ovl11", 0, x) for x in a]


DATA = [("g_head98", "p98root", 0x2C02, 0x411C, 1)]         # the Load header's colour byte
PROGRAMS = [
    dict(name="rc_slots", entries=o(0x0103, 0x0615, 0x0754, 0x0029, 0x0076, 0x0391, 0x03DE),
         stops=o(0x02FD, 0x063D, 0x0771, 0x0039, 0x008C, 0x00AE, 0x03A1, 0x03FD, 0x0405),
         hooks=r(0x0000, 0x0BFA) + r(0x01A8, 0x0250) + r(0x0238, 0x0008) + r(0x0866, 0x260E) +
         r(0x2045, 0x1748, 0x1768, 0x17E2, 0x1986, 0x1E22, 0x1E62, 0x1F6A, 0x2AC2)),
    dict(name="rc_slots_keys", entries=r(0x1D05, 0x01EB, 0x03FD), stops=r(0x1D05, 0x0238), hooks=r(0x01A8, 0x046C)),
    dict(name="rc_slots98", entries=[("p98ovl12", 0, 0x0645)], stops=[("p98ovl12", 0, 0x069C)],
         hooks=[("p98root", 0x1AC3, 0x01A0), ("p98root", 0x1AC3, 0x12AE), ("p98root", 0x0321, 0x01AA)]),
    dict(name="rc_rll", entries=[("win", 0x10F8, 0x0452)], stops=[("win", 0x10F8, 0x0599)],
         probes=[("win", 0x10F8, 0x0501), ("win", 0x10F8, 0x0548)], hooks=[("win", 0x1100, 0x022A)]),
]
