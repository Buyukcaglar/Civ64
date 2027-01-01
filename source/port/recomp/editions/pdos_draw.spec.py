# pdos_draw.c: the line and the dissolve (editions16.py reads this; addresses of docs/dos/OFFSETS.md's listings)
NEEDS = ["dos"]
PROGRAMS = [
    dict(name="rc_clip", entries=[("root", 0, 0x0E3C), ("root", 0, 0x0FC8), ("root", 0, 0x0FE9)], hooks=[("root", 0, 0x0895)]),
    dict(name="rc_line", entries=[("mgraphic", 0, 0x0599), ("mgraphic", 0, 0x057B)], hooks=[],
         plots=[("mgraphic", 0, a) for a in (0x0575, 0x0612, 0x0631)]),
    dict(name="rc_line_ega", entries=[("egraphic", 0, 0x0E94), ("egraphic", 0, 0x0E6E)], hooks=[],
         plots=[("egraphic", 0, a) for a in (0x0E67, 0x0F21, 0x0F39, 0x0F40, 0x0F64, 0x0F7D, 0x0F93, 0x0FCE, 0x0FD8, 0x0FE1)]),
    dict(name="rc_dissolve", entries=[("mgraphic", 0, 0x0745)], hooks=[], plots=[("mgraphic", 0, 0x0756)],
         stops=[("mgraphic", 0, 0x0733)]),
]
