# pdos_scn_report.c: the reports in play and the end of the game (editions16.py reads this; the addresses of
# docs/dos/SCENES-PLAY.md 7.14..7.17, docs/pc98-graphics-record.md 4.10 and 4.19, and the civ.exe listings)
NEEDS = ["dos", "pc98", "win"]


def _imm(image, seg, names):
    w = names.split()
    return {"IM" + (n if n[0] == "9" else "_" + n): (image, seg, int(o, 16)) for n, o in zip(w[::2], w[1::2])}


def _a(image, seg, *offs):
    return [(image, seg, o) for o in offs]


PROGRAMS = [
    # the conquered leader O9:0F79 up to page 1 shown, and its SLAM2's name; the probes: the KING file's name is made, the
    # two tests for the VGA
    dict(name="rc_leader", entries=_a("ovl09", 0, 0x0F79, 0x0FD2, 0x1069, 0x10A1, 0x11F1), stops=_a("ovl09", 0, 0x1540),
         probes=_a("ovl09", 0, 0x0FD2, 0x1069, 0x11F1),
         hooks=_a("root", 0, 0x033A, 0x033E, 0x04AA, 0x04D4, 0x077D, 0x07A0, 0x07B5, 0x07ED, 0x07FB, 0x084D) +
         _a("root", 0x0182, 0x00B3, 0x0134) + _a("root", 0x01A8, 0x02A4, 0x046C) + _a("root", 0x1DC4, 0x0523) +
         _a("root", 0x1FA1, 0x01A2, 0x0254, 0x0288) + _a("root", 0x2045, 0x1E22, 0x1E62, 0x1F6A, 0x2AC2)),
    # the PC-98's, OVL11 1000:1160; the probe: the portrait is known
    dict(name="rc_leader98", entries=_a("p98ovl11", 0, 0x1160, 0x1190), stops=_a("p98ovl11", 0, 0x153F),
         probes=_a("p98ovl11", 0, 0x1190),
         hooks=_a("p98root", 0, 0x0470, 0x06A6) + _a("p98root", 0x0092, 0x0004) +
         _a("p98root", 0x00DC, 0x000E, 0x0012, 0x020F, 0x0255, 0x02B0) + _a("p98root", 0x0321, 0x00E0, 0x01AA) +
         _a("p98root", 0x1A1B, 0x0302, 0x037C, 0x0392) + _a("p98root", 0x1AC3, 0x01A0, 0x087C, 0x08BC, 0x08EE)),
    dict(name="rc_style", entries=_a("win", 0x1160, 0x3487), hooks=_a("win", 0x1170, 0x3181)),      # GetCourtStyle
    # the pitch of a row of citizens (6EDA to 6F09), the label with its edge
    dict(name="rc_row", entries=[("root", 0x0D12, 0x6EDA), ("root", 0x0D12, 0x71BF)], stops=[("root", 0x0D12, 0x6F09)],
         hooks=[("root", 0, 0x0BFA), ("root", 0x0182, 0x000A), ("root", 0x0182, 0x00B3)]),
    dict(name="rc_shadow98", entries=[("p98root", 0x0321, 0x00AA)],
         hooks=[("p98root", 0x0321, 0x0078), ("p98root", 0x1AC3, 0x01A0)]),
]
DATA = [
    ("g_map98", "p98root", 0x2C02, 0x1AE2, 16),         # BASE.PIC's colour for a colour of DOS's
    ("g_field98", "p98root", 0x2C02, 0x4832, 1),        # the colour code before a dossier field's value
]
IMM = {}
IMM.update(_imm("ovl14", 0, """
    TITLE_X 42 TITLE_Y 3E TITLE_C 3A PORTRAIT_X 20A PORTRAIT_Y 206 PO_W 216 PROD_X 1951
    PROD_C 194A BG_INT D4B BG_LOSS 626 SC_BOX_Y 239 SC_BOX_H 232 SC_BULB_Y 253 SC_LINE_Y 2EB
    SC_SHADOW_X 2D7 SC_LINE_X 2EF SC_ROWS_Y 2FF MI_LINE_X 401 MI_LINE_R 3FC MI_UNIT_SH 41D
    MI_UNIT_DY 410 MI_NAME_X 449 MI_STR_X 505 MI_PROD_X 5C3 LO_LINE_X 68E LO_LINE_R 689
    LO_UNIT_SH 6AA LO_UNIT_DY 69D LO_NAME_X 6CE TR_RIOT_C 960 IN_PEACE_C EC0 IN_WAR_C F00
    DO_LEADER_C 1206 DO_CAPITAL_C 1395 DO_GOV_C 13DB DO_GOLD_C 1437 DO_UNITS_C 149A DO_REL_C 1561
    AT_NAME_X 1695 AT_BAND_X 16E4 AT_BAND_W 16DB AT_ICON_X 16CE AT_ICON_DX 1729 AT_TOTAL_X 1804
    AT_MASK 16A8 AT_ROW_X 16AB AT_ROW_DY 16BC AT_ROW_W 16B1 AT_STEP 1752
"""))
IMM.update(_imm("ovl12", 0, """
    BG_WON 92A BG_DEMO D80 BG_HIST A03 BG_GRAPH 585 WO_TITLE_X 94E WO_FRAME_W 89E WO_FRAME_H 89A
    WO_ICON_DY 8BD HI_PALACE_X CB9 HI_PALACE_DY CB5 HI_FRAME_W CDD HI_FRAME_H CD9 DE_RIGHT 1B40
    GR_FRAME_W 5AD GR_FRAME_H 5A9 GR_LINE_B 5E4 GR_TITLE_X 723
"""))
IMM.update(_imm("ovl03", 0, """
    BG_TOP5 A98 BG_RATE 6D0 T5_TITLE_X ABC T5_FRAME_W C40 T5_FRAME_H C3C T5_ROW_X BB9
    T5_ROW_DY BB5 T5_ROW_W BAA
"""))
IMM.update(_imm("ovl20", 0, """
    BG_SCORE CC9 SC_WONDERS_DY EFC SC_NEXT_DY 1053 SC_NAME_DX F9E SC_NAME_C F94
"""))
IMM.update(_imm("ovl05", 0, """
    ADV_MODERN 1B40 PP_Y 1B68 PP_X 1B6C PP_H 1B74 PP_W 1B78
"""))
IMM.update(_imm("root", 0x0D12, """
    MARK_NEW 6FCB MARK_OLD 6FCF MARK_H 6FD3 MARK_W 6FD7 ROW_GAP 6F45
"""))
IMM.update(_imm("p98ovl14", 0, """
    98_BG_SCI 15F 98_BAND 1802 98_RELATION 162C 98_ADVANCE 16CB
"""))
IMM.update(_imm("p98ovl20", 0, """
    98_BG_SCORE D3E 98_BAR 13DA 98_BAR_FILL 13FD
"""))
IMM.update(_imm("p98ovl07", 0, """
    PORTRAIT98 2239 MODERN98 221C
"""))
IMM.update(_imm("p98root", 0x0358, """
    98_SHADOW 1EC2 98_TEXT 1EBC
"""))
IMM["IM_ROW_GAP_WIN"] = ("win", 0x1030, 0x83AA)
IMM["IM_STYLE_MODERN"] = ("win", 0x1160, 0x34D0)
