# pbs_assets.c: the Windows Birth's pictures (editions16.py reads this; addresses of the civ.exe listings)
NEEDS = ["win"]
DEST = "bs"
TILES = {0x12D8: 4, 0x1420: 5}
IMM = {
    "FLAG_AT": ("win", 0x10B8, 0x131D, "disp"),         # g_noPaletteDevice
    "SUFFIX_AT": ("win", 0x10B8, 0x1711, "disp"),       # PicDecompress's local suffixOff
}
PROGRAMS = [
    dict(name="rc_pic",
         # LoadGifPicture, PicDecompress; SwapBytes16, the C library's long multiplication
         entries=[("win", 0x10B8, 0x11BC), ("win", 0x10B8, 0x158C), ("win", 0x1100, 0x0565), ("win", 0x1000, 0x1368)],
         hooks=[("win", 0x1190, 0x0AEA), ("win", 0x1190, 0x09ED), ("win", 0x1148, 0x003C), ("win", 0x1098, 0x28E4),
                ("win", 0xF001, 15), ("win", 0xF001, 17), ("win", 0xF001, 18), ("win", 0xF001, 19), ("win", 0xF002, 72)],
         probes=[("win", 0x10B8, a) for a in (0x1250, 0x158C, 0x1724, 0x18E1, 0x1944, 0x19B9, 0x1A7E, 0x1440)]),
]
