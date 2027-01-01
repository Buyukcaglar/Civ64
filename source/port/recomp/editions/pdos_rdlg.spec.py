# pdos_rdlg.c: the dialogs' DOS boxes and their rules; the PC-98's unit stack and notes (editions16.py reads this)
NEEDS = ["dos", "pc98"]
R = lambda s, o: ("root", s, o)
N = lambda s, o: ("p98root", s, o)
E = lambda o: ("ovl23", 0, o)
H = lambda o: ("ovl04", 0, o)
H98 = lambda o: ("p98ovl06", 0, o)
PROGRAMS = [
    # the city name's box, its field and the field's cursor
    dict(name="rc_entry", entries=[E(0x0000), E(0x0414), E(0x04B9), E(0x06C1)],
         probes=[E(0x0414), E(0x06C1)], stops=[E(0x0080), E(0x050B), E(0x0525)],
         hooks=[R(s, o) for s, o in ((0, 0x0784), (0, 0x078B), (0, 0x0BFA), (0x0182, 0x002A), (0x0182, 0x005C),
                                     (0x0182, 0x0134), (0x01A8, 0x0268), (0x0866, 0x25B6), (0x1459, 0x08C6),
                                     (0x1D05, 0x0A05), (0x2045, 0x1E94))]),
    # the stack: the whole box, its top, the row under the mouse
    dict(name="rc_stack", entries=[R(0x0866, o) for o in (0x1F69, 0x1FD3, 0x21C6)],
         stops=[R(0x0866, o) for o in (0x20E4, 0x21FE, 0x2256)],
         hooks=[R(s, o) for s, o in ((0x0182, 0x005C), (0x01A8, 0x0268), (0x0866, 0x1089), (0x0866, 0x25B6),
                                     (0x1459, 0x08C6), (0x1AEA, 0x0FB3), (0x1D05, 0x096C), (0x2045, 0x1E22),
                                     (0x2045, 0x1E62))]),
    dict(name="rc_stack98", entries=[N(0x054C, 0x257A)], stops=[N(0x054C, 0x2729)],
         hooks=[N(s, o) for s, o in ((0, 0x041C), (0x0321, 0x0078), (0x054C, 0x134C), (0x054C, 0x2C9E),
                                     (0x1016, 0x0F12), (0x1243, 0x0914), (0x194C, 0x0998), (0x1AC3, 0x01A0),
                                     (0x1AC3, 0x087C), (0x1AC3, 0x08BC))]),
    # the production menu: its header, its pages, its font and place
    dict(name="rc_prod", entries=[R(0x0ADE, o) for o in (0x045D, 0x08DD, 0x1438)],
         stops=[R(0x0ADE, o) for o in (0x0447, 0x0488, 0x090A, 0x094F, 0x1465)],
         hooks=[R(s, o) for s, o in ((0x0238, 0x0008), (0x1459, 0x08C6), (0x2045, 0x1E22), (0x2045, 0x1E62))]),
    # the buy question
    dict(name="rc_buy", entries=[R(0x0D12, 0x4CDF)], stops=[R(0x0D12, 0x4E37)],
         hooks=[R(s, o) for s, o in ((0x01A8, 0x0250), (0x0238, 0x0008), (0x2045, 0x1E22), (0x2045, 0x1E62),
                                     (0x2045, 0x1F6A))]),
    # the notes, and the lines of a text
    dict(name="rc_note", entries=[H(0x02D3), H(0x03AA)], stops=[H(0x0396), H(0x0465)],
         hooks=[R(s, o) for s, o in ((0, 0x0BFA), (0x0182, 0x00B3), (0x01A8, 0x0250), (0x01A8, 0x0268),
                                     (0x0866, 0x25B6), (0x0866, 0x25D7), (0x1D05, 0x0A05), (0x1F4D, 0x0088),
                                     (0x1F4D, 0x01AD), (0x1F4D, 0x0471))]),
    dict(name="rc_note98", entries=[H98(0x0374), H98(0x0454)], stops=[H98(0x043F), H98(0x0517)],
         hooks=[N(s, o) for s, o in ((0, 0x03FC), (0, 0x041C), (0x0321, 0x00E0), (0x0321, 0x01AA), (0x054C, 0x2C9E),
                                     (0x1243, 0x09B8), (0x1487, 0x009E), (0x1487, 0x022A), (0x1487, 0x04AC),
                                     (0x1AC3, 0x01A0))]),
    dict(name="rc_wrap", entries=[R(0x1F4D, 0x0088)],
         hooks=[R(s, o) for s, o in ((0, 0x078B), (0, 0x07C3), (0x0182, 0x005C), (0x2045, 0x1E94))]),
]
IMM = {
    "E_W": E(0x0018), "E_H": E(0x0014), "E_X": E(0x001C),    # the name's box (its x is its y)
    "E_FIELD_Y": E(0x0071), "E_MAX": E(0x006D),              # the field's y and its cells
    "VETERAN": R(0x0866, 0x2053), "DISORDER": R(0x0D12, 0x4DD8),
    "BUY_FONT": R(0x0D12, 0x4E21),
    "NOTE_FONT": H(0x0359), "NOTE_COLS": H(0x0381),
    # a menu box's lines: the line height made one less, the last line's end; a hotkey's bits; the bytes of a row
    "LINE_TALL": R(0x1D05, 0x049F), "LINES_END": R(0x1D05, 0x057D), "KEY_BITS": R(0x1D05, 0x03D2),
    "ROW_A": R(0x1D05, 0x04EF), "ROW_B": R(0x1D05, 0x04F3),
}
