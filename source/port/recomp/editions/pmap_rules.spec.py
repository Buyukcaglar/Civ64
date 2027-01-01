# pmap_rules.c: rules of the Windows game that the map layer and the Modern layer's probes need (editions16.py reads this;
# addresses of the civ.exe listings).  Without TILES the code has the listings' data selectors.
NEEDS = ["win"]
DEST = "map"


def w(seg, *offs):
    return [("win", seg, o) for o in offs]


IMM = {
    "OCEAN": ("win", 0x1118, 0x04E9),
    # the shapes that RenderTileFromKey names one by one: the river's ground, the river mouths, the specials, the hut
    "AT_GROUND": ("win", 0x1118, 0x01B7, "disp"), "AT_MOUTHS": ("win", 0x1118, 0x0172, "disp"),
    "AT_SPECIALS": ("win", 0x1118, 0x0433, "disp"), "AT_HUT": ("win", 0x1118, 0x0466, "disp"),
    # DrawTileToPortPixels' locals once it has clipped
    "L_KEY": ("win", 0x11A8, 0x184D, "disp"), "L_SRC_SKIP": ("win", 0x11A8, 0x1832, "disp"),
    "L_DST_SKIP": ("win", 0x11A8, 0x182F, "disp"), "L_SRC": ("win", 0x11A8, 0x17E7, "disp"),
    "L_DST": ("win", 0x11A8, 0x17FB, "disp"), "L_DST_SEG": ("win", 0x11A8, 0x1805, "disp"),
}

PROGRAMS = [
    # ComputeTileAppearanceKey, IsOnMap
    dict(name="wr_key", entries=w(0x1118, 0x04B4) + w(0x1110, 0x168F),
         hooks=w(0x1110, 0x16C0, 0x19E0, 0x1C72, 0x1CD9) + w(0x1128, 0x177E) + w(0x11E8, 0x0DCF),
         tables={("win", 0x1118, 0x0576): (0x0890, 6)}),
    # RenderTileFromKey
    dict(name="wr_tile", entries=w(0x1118, 0x0000), hooks=w(0x1110, 0x16C0, 0x19E0) + w(0x11A8, 0x0328, 0x076F, 0x02AD)),
    # OverlayTile, CompositeTileToBuffer with GetTileScale
    dict(name="wr_shape", entries=w(0x11A8, 0x076F, 0x13C0, 0x0000), hooks=w(0xF001, 18, 19), probes=w(0x11A8, 0x149C)),
    # DrawTileToPortPixels
    dict(name="wr_port", entries=w(0x11A8, 0x15CE), hooks=w(0xF001, 18, 19) + w(0x1098, 0x28E4), probes=w(0x11A8, 0x1835)),
    # SectRect, with the C library's copy of a structure
    dict(name="wr_sect", entries=w(0x1100, 0x0685) + w(0x1000, 0x137F), hooks=[]),
]
DATA = [("g_coast_cases", "win", 0x1118, 0x0884, 24)]
