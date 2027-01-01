# pbs_movie.c: the Windows Birth movie (editions16.py reads this; addresses of the civ.exe listings)
NEEDS = ["win"]
DEST = "bs"
TILES = {0x12D8: 4, 0x1420: 5, 0x12B0: 6, 0x12D0: 7}


def w(seg, *offs):
    return [("win", seg, o) for o in offs]


IMM = {
    # globals
    "G_LOGPAL": ("win", 0x1090, 0x038A, "disp"), "G_GODPAL": ("win", 0x1090, 0x044B, "disp"),
    "G_GRAF": ("win", 0x1098, 0x0EF2, "disp"), "G_FONTINDEX": ("win", 0x1098, 0x0F00, "disp"),
    "G_CIVFONTS": ("win", 0x1098, 0x0F0C, "disp"), "G_STATICS": ("win", 0x1098, 0x01D2, "disp"),
    "CLUT0_AT": ("win", 0x10B0, 0x0814), "CLUT1_AT": ("win", 0x10B0, 0x0820), "CLUT2_AT": ("win", 0x10B0, 0x082C),
    # AdvanceMovie's locals
    "L_FRAME": ("win", 0x10B0, 0x0576, "disp"), "L_INDEX": ("win", 0x10B0, 0x05AB, "disp"),
    "L_CLUT": ("win", 0x10B0, 0x0814, "disp"),
    # the script's numbers
    "CLUT0_ID": ("win", 0x10B0, 0x07FE), "CLUT1_ID": ("win", 0x10B0, 0x0803), "CLUT2_ID": ("win", 0x10B0, 0x0808),
    "TEXT_EACH": ("win", 0x10B0, 0x1105), "TEXT_FRONT": ("win", 0x10B0, 0x114F), "TEXT_BACK": ("win", 0x10B0, 0x11A0),
    "TEXT_VERSION": ("win", 0x10B0, 0x1203), "COLOR_NONE": ("win", 0x1098, 0x0246),
}
# the switches of SetCivFont and AdvanceMovie, which the code reads from its own segments
DATA = [("g_font_cases", "win", 0x11E8, 0x0D1D, 100), ("g_item_cases", "win", 0x10B0, 0x14D8, 28)]
PROGRAMS = [
    dict(name="rc_movie",
         entries=w(0x10B0, 0x0461)                              # AdvanceMovie
         + w(0x10A8, 0x0000, 0x00B4, 0x00FC, 0x018E, 0x0228)    # the palette fades
         + w(0x1090, 0x0119, 0x0376) + w(0x1200, 0x00A8)        # SetGodPaletteFromHandle, -Entries, AnimatePortPalette
         + w(0x1098, 0x201D, 0x0ED1, 0x0E0B, 0x01B0)            # CopyPaletteEntries, DrawTextInRect, the text colour
         + w(0x10D0, 0x0854) + w(0x1100, 0x0A33, 0x0053) + w(0x11E8, 0x0B40)    # CopyPortToWindow, TextFont, PtoCstr
         + w(0x1000, 0x137F, 0x3722),                           # the C library's structure copy and strlen
         hooks=w(0x1100, 0x02E1, 0x05B8, 0x060B, 0x030F, 0x078A, 0x0A4A, 0x0000, 0x09C6, 0x09A9) + w(0x1000, 0x36B2)
         + w(0x1098, 0x1104, 0x2687, 0x00B5, 0x0186, 0x0194) + w(0x10D0, 0x0956, 0x09A2, 0x0262, 0x0172) + w(0x10B8, 0x079D, 0x0E36)
         + w(0xF001, 17, 18, 19) + w(0xF002, 72, 77, 127) + w(0xF003, 1, 2, 9, 33, 34, 45, 61, 69, 91, 93, 346, 367),
         tables={("win", 0x10B0, 0x065F): (0x14D8, 14), ("win", 0x11E8, 0x0B6A): (0x0D4F, 25)},
         stops=w(0x10B0, 0x075B, 0x1344, 0x143A, 0x0AF4, 0x088F, 0x0664),       # items the Birth does not have
         probes=w(0x10B0, 0x146A, 0x0833, 0x1297) + w(0x10A8, 0x0228) + w(0x1098, 0x0246)),
]
