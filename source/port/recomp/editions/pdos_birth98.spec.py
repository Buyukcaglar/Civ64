# pdos_birth98.c: the PC-98 Birth program (editions16.py reads this; addresses of docs/pc98-graphics-record.md 4.4)
NEEDS = ["pc98"]


def o9(*a):
    return [("p98ovl09", 0, x) for x in a]


def q(s, *a):
    return [("p98root", s, x) for x in a]


PROGRAMS = [
    # the driver up to the generation, the step function with the animation step, the driver's end
    dict(name="rc_birth98",
         entries=o9(0x0010, 0x056F, 0x058B, 0x1834, 0x1925, 0x195A, 0x19C5, 0x1ADF, 0x1BDC, 0x1CE8, 0x1D1E),
         stops=o9(0x0050, 0x0096),
         tables={("p98ovl09", 0, 0x1D60): (0x2336, 8)},
         hooks=q(0x1AC3, 0x01A0, 0x02AA, 0x03A4, 0x01C4, 0x0A64, 0x02C0, 0x0C68) + q(0, 0x0470, 0x06A6) +
         q(0x00DC, 0x000E, 0x0012, 0x04A8, 0x043F, 0x01EC, 0x0255, 0x02A9, 0x02B0) + q(0x0092, 0x0004) +
         q(0x0321, 0x01AA, 0x00E0) + q(0x1A1B, 0x0302, 0x0322, 0x037C, 0x0392) + q(0x1DFC, 0x0002) + q(0x12FF, 0x0088),
         probes=o9(0x185C, 0x1915, 0x1940, 0x1A53, 0x1ACC, 0x1D00, 0x1D4C, 0x2361)),
]
# the animation's jump table; the schedule (words up to FFFFh) and the scenes' words, in the segment that DGROUP:74C8 names
DATA = [("g_scenes", "p98ovl09", 0, 0x2336, 16),
        ("g_words", "p98root", 0x25D3, 0, 0x98)]
