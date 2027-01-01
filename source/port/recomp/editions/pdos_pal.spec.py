# pdos_pal.c: the recipes, the fade step and the cycling slots (editions16.py reads this)
NEEDS = ["dos"]
LOAD, SETREG, DRVPAL, COPY = ("root", 0x1FA1, 0x0288), ("root", 0x1DC4, 0x0698), ("root", 0, 0x0833), ("root", 0x2045, 0x2A08)
PROGRAMS = [
    dict(name="rc_pal_root", hooks=[LOAD, SETREG, DRVPAL, COPY, ("root", 0, 0x0382)],
         entries=[("root", 0x1DC4, 0x047D), ("root", 0x1DC4, 0x05DD), ("root", 0x0238, 0x1C6A), ("root", 0x0ADE, 0x1970)],
         stops=[("root", 0x0238, 0x1C7E), ("root", 0x0ADE, 0x1984)]),
    dict(name="rc_pal_iface", hooks=[], entries=[("ovl05", 0, 0x16DA)], stops=[("ovl05", 0, 0x16F5)]),
    dict(name="rc_pal_king", hooks=[], entries=[("ovl06", 0, 0x22CA)], stops=[("ovl06", 0, 0x22E6)]),
    dict(name="rc_pal_terrain", hooks=[LOAD, SETREG, DRVPAL], entries=[("ovl08", 0, 0x0AF0)], stops=[("ovl08", 0, 0x0B25)]),
    dict(name="rc_pal_fade", hooks=[], entries=[("root", 0, 0x05B7)]),
    # the slots: rep outsb (a faster machine's way) is not followed, the word at 25CF:0000 is 0
    dict(name="rc_pal_cycle", hooks=[], entries=[("root", 0, 0x0382), ("root", 0, 0x03FA), ("root", 0, 0x044A)],
         stops=[("root", 0, 0x049B)]),
]
