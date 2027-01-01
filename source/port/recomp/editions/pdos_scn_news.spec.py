# pdos_scn_news.c: the newspaper O21:0078..03DC and the PC-98's OVL21 008A..03CB, New Cabinet's half O5:1C21..1CFA, the
# discovery R:0ADE:1740..1931, the quiz's parts of O16:002C, the advances' cells O8:16C4 and 16F7 (editions16.py)
NEEDS = ["dos", "pc98"]


def r(seg, *a):
    return [("root", seg, x) for x in a]


def n(seg, *a):
    return [("p98root", seg, x) for x in a]


def o(ovl, *a):
    return [(ovl, 0, x) for x in a]


IMM = {
    "NEWS_ROWS_H": ("ovl21", 0, 0x007C),
    "NEWS_TEAR": ("ovl21", 0, 0x015D),
    "NEWS_BOX_X": ("ovl21", 0, 0x03EF),
    "NEWS_BOX_Y": ("ovl21", 0, 0x03EB),
    "KING_COLUMNS": ("root", 0x1F4D, 0x0464),
    "DISC_STEPS": ("root", 0x0ADE, 0x1988),
    "ICON_CELLS": ("ovl08", 0, 0x16D4),
    "QUIZ98_GROUND": ("p98ovl16", 0, 0x00FE),
    "QUIZ98_TITLE": ("p98ovl16", 0, 0x0104),
    "QUIZ98_PAGES": ("p98ovl16", 0, 0x00F8),
    "QUIZ98_CORRECT": ("p98ovl16", 0, 0x010A),
    "QUIZ98_QUESTION": ("p98ovl16", 0, 0x0172),
    "QUIZ98_MENU_X": ("p98ovl16", 0, 0x04E8),
    "QUIZ98_LINE_H": ("p98ovl16", 0, 0x01A6),                # from its one question line down: the picture, the answers
    "QUIZ98_CELL_DY": ("p98ovl16", 0, 0x01AF),
    "QUIZ98_CELL_H": ("p98ovl16", 0, 0x01B7),
    "QUIZ98_MENU_DY": ("p98ovl16", 0, 0x029C),
}
DATA = [("g_icon_name", "root", 0x2B01, 0x2300, 12)]         # the cells' pictures' name
TEXT = r(0x0182, 0x002A, 0x005C, 0x00B3, 0x00EF)
STR = r(0x2045, 0x1E22, 0x1E62, 0x1E94, 0x1F6A)
PROGRAMS = [
    dict(name="rc_news", entries=o("ovl21", 0x0078, 0x0142), stops=o("ovl21", 0x03E5), probes=o("ovl21", 0x017F),
         hooks=r(0x0000, 0x0797, 0x0BFA) + r(0x0182, 0x000A) + TEXT + r(0x0238, 0x1720) + r(0x1459, 0x08C6) +
         r(0x1DC4, 0x005D) + r(0x1F4D, 0x0088, 0x01AD) + STR),
    dict(name="rc_news98", entries=o("p98ovl21", 0x008A, 0x014C), stops=o("p98ovl21", 0x03D4),
         probes=o("p98ovl21", 0x0185),
         hooks=n(0x00DC, 0x01F3) + n(0x0321, 0x0008, 0x0050, 0x0078, 0x00E0, 0x0124, 0x01AA) + n(0x0358, 0x1840) +
         n(0x12FF, 0x005E) + n(0x1487, 0x009E, 0x022A) + n(0x194C, 0x0998) + n(0x1AC3, 0x087C, 0x08BC)),
    dict(name="rc_cabinet", entries=o("ovl05", 0x1C21), stops=o("ovl05", 0x1CFD),
         hooks=r(0x0000, 0x07FB, 0x0BFA) + TEXT + STR),
    dict(name="rc_cells", entries=o("ovl08", 0x16C4, 0x16F7), hooks=r(0x0000, 0x07FB)),
    dict(name="rc_disc", entries=r(0x0ADE, 0x1740, 0x178C, 0x185F, 0x189C, 0x18EC), stops=r(0x0ADE, 0x183C, 0x1933),
         probes=r(0x0ADE, 0x178C, 0x18B9),
         hooks=r(0x0000, 0x07FB, 0x0BFA) + r(0x01A8, 0x02A4) + r(0x0238, 0x0008) + r(0x0ADE, 0x22B5) +
         r(0x1DC4, 0x065F) + r(0x1FA1, 0x0254, 0x026C) + STR),
    dict(name="rc_quiz", entries=o("ovl16", 0x00D5, 0x00E4, 0x010C, 0x0123, 0x0173, 0x0191, 0x0257, 0x026E,
                                             0x0416, 0x045A, 0x04B5),
         stops=o("ovl16", 0x01D0, 0x0288, 0x0447, 0x049F, 0x04FA),
         probes=o("ovl16", 0x0100, 0x0120, 0x0191, 0x026B, 0x049C, 0x04F7),
         hooks=r(0x0000, 0x0BFA) + TEXT + r(0x1D05, 0x0018) + r(0x1DC4, 0x047D) + r(0x1F4D, 0x0088, 0x044F) + STR),
]
