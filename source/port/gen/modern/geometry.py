"""geometry.py: the cut geometry of every Modern source asset (MODERN-05).

Every rectangle is (x, y, w, h) in device pixels of its picture, right/bottom exclusive.  The sources:

  sheet 200   ExtractGameSpriteShapes 10E8:231F (core/seg030_10E8_p3.c), docs/dos/WINDOWS-INVENTORY.md 2.1,
              claude/docs/subsystems/graphics.md 4.9/4.10
  202         MenuZ slices g_messagePicture*81 (inventory 1.2)
  400..406    LoadAdvisors 10E8:31AA, LoadLeaderScreen 1160:2A38 (ExtractScaledTile 1160:33FC)
  500..513    LoadLeaderScreen, ShowConqueredCivLeader 1180:17E9 (same body rectangle, 1180:1871)
  1013..1227  ShowPediaEntry 1068:06AF (core/seg014_1068_p1.c; cells and CenterRectInRect)
  3333..3347  LoadCityViewSprites 11B0:1653, DrawCityViewCitizens 11B0:1316, PlayCityCaptureAnimation
              11B0:1B63, PlayCivilDisorderAnimation 11B0:1FAC, PlayCelebrationAnimation 11B0:237C
              (core/seg055_11B0_p2*.c), ShowCityFoundedAnimation 11B8:14E5
  4444..4469  OpenPalaceView 1158:08E7, LoadPalaceSectionSprites 1158:14B7 (crop x += style)
  144         AnimateNuclearExplosion 11B8:0C3D
  5581        OpenSpaceshipScreen 1070:0000, g_spaceshipPartSprites 1420:12AA (claude/docs/data-structures.md)

Transparency modes: "opaque"; "key0" (the sheet's colour key 0 of row 399, g_shapeTransparentColor);
"topleft" (the shape's own top-left pixel: draw key 0); "index:N" (file colour index N); "picture_topleft"
(the picture's first raw pixel, g_leaderTransparentColor).  alpha_evidence says "code" (read at the cited
draw), "docs" (stated in the cited doc) or "inferred".
"""

TERRAIN = ["desert", "plains", "grassland", "forest", "hills", "mountains", "tundra", "arctic", "swamp",
           "jungle", "ocean", "river"]
DIRS4 = ["N", "E", "S", "W"]
QUAD = ["TL", "TR", "BR", "BL"]


def mask_name(m):
    """export_terrain.py's names: bit0 N, bit1 E, bit2 S, bit3 W"""
    return "".join(d for i, d in enumerate(DIRS4) if m & (1 << i)) or "none"


def T2(x, y, w, h, xbase=0):
    """ExtractPictureTile2x 11E8:097C: logical rect doubled, cut at device (xbase + 2x, 2y)"""
    return (xbase + 2 * x, 2 * y, 2 * w, 2 * h)


RIGHT = 640


def sheet200():
    """the shapes of g_* tables cut from picture 200, in ExtractGameSpriteShapes order"""
    out = []

    def add(aid, cat, rect, table, alpha, ev, **kw):
        d = dict(id="pic200/" + aid, category=cat, picture=200, rect=rect, table=table, alpha=alpha,
                 alpha_evidence=ev, scale=4, screen="map")
        d.update(kw)
        out.append(d)

    rtk = "docs: graphics.md 4.10.2 (RenderTileFromKey, OverlayTile with g_shapeTransparentColor)"
    for t in range(10):
        for m in range(16):
            add("terrain/%s/adj_%s" % (TERRAIN[t], mask_name(m)), "terrain", T2(16 * m, 16 * t, 16, 16, RIGHT),
                "g_terrainShapes[%d][%d]" % (t, m), "opaque", "docs: graphics.md 4.10.2 step 3 (CopyTile)",
                subkind="land", terrain=TERRAIN[t], adjacency_mask=m, cut="T2 right (%d,%d,16,16)" % (16 * m, 16 * t))
    for i in range(8):
        for q in range(4):
            if q < 2:
                r = T2(16 * i + 8 * (q & 1), 176, 8, 8, RIGHT)
            else:
                r = T2(16 * i + 8 - 8 * (q & 1), 184, 8, 8, RIGHT)
            add("coast/quarters_%d/%s" % (i, QUAD[q]), "coast", r, "g_coastShapes[%d][%d]" % (i, q), "key0", rtk,
                subkind="quarter", pattern=i, quadrant=QUAD[q])
    for d in range(4):
        add("coast/river_mouth_%s" % DIRS4[d], "coast", T2(128 + 16 * d, 176, 16, 16, RIGHT),
            "g_coastShapes[8][%d]" % d, "key0", rtk, subkind="river_mouth")
    for i in range(8):
        add("road/%d" % (i + 1), "road", T2(16 * i, 48, 16, 16), "g_roadRailShapes[%d]" % i, "key0", rtk,
            notes="road segment toward direction %d (1 N .. 8 NW)" % (i + 1))
    for i in range(8):
        add("rail/%d" % (i + 1), "rail", T2(128 + 16 * i, 96, 16, 16), "g_roadRailShapes[%d]" % (16 + i), "key0", rtk,
            notes="railroad segment toward direction %d" % (i + 1))
    add("icon/city_pollution", "icon", T2(48, 32, 16, 16), "g_roadRailShapes[32]", "key0", "inferred",
        notes="city-screen pollution icon (ProcessCity 1030:5681)")
    for v, sy in (("a", 64), ("b", 80)):
        for m in range(1, 16):
            add("river/%s/%s" % (v, mask_name(m)), "river", T2(16 * m, sy, 16, 16),
                "g_riverShapes[%d]" % (m + (16 if v == "b" else 0)), "key0", rtk, subkind="overlay")
    for v in range(3):
        for i in range(20):
            add("mini-palace/v%d/%02d" % (v, i), "mini-palace", T2(160 + 7 * i, 16 * v, 7, 16),
                "g_miniPalaceShapes[%d][%d]" % (v, i), "key0", "inferred",
                notes="level %d piece type %d" % (i // 5 + 1, i % 5))
    for i in range(4):
        add("fog/dir%d" % (2 * i + 1), "fog", T2(80 + 16 * i, 128, 16, 16), "g_unexploredEdgeShapes[%d]" % i,
            "key0", "inferred", notes="unexplored edge toward direction %d" % (2 * i + 1))
    for i, n in ((4, "irrigation"), (5, "mine"), (6, "pollution")):
        add("improvement/%s" % n, "improvement", T2(16 * i, 32, 16, 16), "g_mapSprites[%d]" % i, "key0", rtk)
    for i in range(8):
        add("icon/city7/%d" % i, "icon", T2(129 + 8 * (i & 3), 33 + 2 * (i & 4), 7, 7), "g_mapSprites[%d]" % (8 + i),
            "key0", "inferred", subkind="small")
    for i in range(3):
        add("icon/cityyield7/%d" % i, "icon", T2(129 + 8 * i, 25, 7, 7), "g_cityIconShapes[%d]" % i, "key0",
            "inferred", subkind="small")
    for i in range(8):
        add("icon/cityyield12/%d" % i, "icon", (256 + 12 * (i & 3), 25 + 3 * (i & 4), 12, 12),
            "g_cityIconShapes[%d]" % (3 + i), "key0", "inferred", subkind="small",
            cut="T1 (ExtractPictureTile1x, device)")
    for i in range(9):
        add("icon/citizen/%d" % i, "icon", T2(8 * i, 128, 8, 16), "g_citizenShapes[%d]" % i, "key0", "inferred",
            subkind="citizen", notes="[4] is also the civil-disorder marker of DrawMapTile" if i == 4 else "")
    names16 = {28: "city", 29: "city_walls", 30: "fortress", 31: "hut"}
    for i in range(16):
        k = 16 + i
        if k < 28:
            add("special/%s" % TERRAIN[i], "special", T2(16 * i + 1, 113, 15, 15), "g_mapSprites[%d]" % k, "key0", rtk)
        elif k == 31:
            add("special/hut", "special", T2(16 * i + 1, 113, 15, 15), "g_mapSprites[31]", "key0", rtk)
        elif k == 30:
            add("improvement/fortress", "improvement", T2(16 * i + 1, 113, 15, 15), "g_mapSprites[30]", "key0", rtk)
        else:
            add("city/%s" % names16[k], "city", T2(16 * i + 1, 113, 15, 15), "g_mapSprites[%d]" % k, "key0",
                "inferred", notes="DrawMapTile 1110:04D0 at (+2,+2)")
    for i in range(8):
        add("effect/combat/%d" % i, "effect", T2(16 * i + 1, 97, 15, 15), "g_mapSprites[%d]" % (32 + i), "key0",
            "inferred", group="pic200/effect/combat", frame=i, frames=8)
    # g_grasslandShieldShape T2(153, 41, 7, 7) is the same rectangle as g_mapSprites[15] (icon/city7/7)
    for j in range(28):
        add("unit/%02d" % j, "unit", T2(16 * (j % 20), 161 + 16 * (j // 20), 15, 15),
            "g_mapSprites[64 + 32c + %d], c 0..7" % j, "key0", "inferred (DrawMapSprite with g_shapeTransparentColor)",
            key_mask=True, notes="cut eight times; copy c recoloured by InitGameColorTables 10E8:2D46")
    for c in range(8):
        for r in range(5):
            add("icon/improvement/%02d" % (5 * c + r), "icon", (1154 + 38 * c, 20 * r, 36, 20),
                "g_improvementIcons[%d]" % (5 * c + r), "auto", "inferred", subkind="improvement", cut="TE")
    add("icon/improvement/40", "icon", (1154, 100, 36, 20), "g_improvementIcons[40]", "auto", "inferred",
        subkind="improvement", cut="TE")
    add("icon/improvement/41", "icon", (1192, 100, 36, 20), "g_improvementIcons[41]", "auto", "inferred",
        subkind="improvement", cut="TE")
    for r in range(2):
        for c in range(4):
            nm = ("research_%d" % c) if r == 0 else ("warming_%d" % c)
            add("icon/status/%s" % nm, "icon", (1152 + 16 * c, 140 + 16 * r, 16, 16),
                "g_statusIconShapes[%d]" % (4 * r + c), "auto", "inferred", subkind="status", cut="TE",
                group="pic200/icon/status/" + ("research" if r == 0 else "warming"), frame=c, frames=4)
    whole_note = {0: "no static reader (inventory 2.1)", 7: "no static reader", 10: "no static reader",
                  9: "Status window background (RedrawStatusWindow 1218:0801)"}
    for i in range(11):
        r = (1248 + 32 * i, 100, 32, 32) if i < 7 else (1344 + 32 * (i - 7), 140, 32, 32)
        if 1 <= i <= 6:
            add("coast/pattern_%d" % i, "coast", r, "g_wholeTileShapes[%d]" % i, "opaque",
                "docs: graphics.md 4.10.2 step 1 (copied whole)", subkind="pattern", cut="TE")
        elif i == 8:
            add("terrain/river/base", "terrain", r, "g_wholeTileShapes[8]", "opaque", "docs: graphics.md 4.10.2 step 2",
                subkind="river_base", cut="TE")
        else:
            add("tile/whole_%d" % i, "tile", r, "g_wholeTileShapes[%d]" % i, "opaque", "inferred", cut="TE",
                used=(i == 9), notes=whole_note.get(i, ""))
    for b in range(2):
        for row in range(2):
            for c in range(4):
                k = 8 * b + 4 * row + c
                add("frame/%02d" % k, "frame", (1216 + 64 * b + 16 * c, 140 + 16 * row, 16, 16),
                    "g_windowFrameShapes[%d]" % k, "auto", "inferred", cut="TE", used=(k < 8),
                    notes="DrawWindowFrameTiles 1098:2260 uses [0..7] only")
    return out


def _sc(x, y, w, h):
    """ExtractScaledTile 1160:33FC: SetRect(x*133/100, y*16/10, (x+w)*133/100, (y+h)*16/10)"""
    x0, y0, x1, y1 = x * 133 // 100, y * 16 // 10, (x + w) * 133 // 100, (y + h) * 16 // 10
    return (x0, y0, x1 - x0, y1 - y0)


def _r(l, t, r, b):
    return (l, t, r - l, b - t)


def other_shapes(pic_sizes):
    """cells and shapes cut from the other pictures; pic_sizes {id: (w, h)}"""
    out = []

    def add(pic, aid, cat, rect, alpha, ev, **kw):
        w, h = pic_sizes[pic]
        x, y, rw, rh = rect
        rect = (x, y, min(rw, w - x), min(rh, h - y))         # TileExtract clips to the picture
        d = dict(id="pic%d/%s" % (pic, aid), category=cat, picture=pic, rect=rect, alpha=alpha,
                 alpha_evidence=ev, scale=3, screen="dialog")
        d.update(kw)
        out.append(d)

    # 144: nuclear explosion, 28 frames 88x88, drawn with key 0 (top-left)
    for i in range(28):
        add(144, "nuclear/%02d" % i, "explosion", ((i % 7) * 90 + 2, (i // 7) * 90 + 2, 88, 88), "topleft",
            "docs: graphics.md 4.19 (key 0)", group="pic144/nuclear", frame=i, frames=28, scale=4, screen="map")
    # 202: MenuZ message pictures
    for k in range(3):
        add(202, "message/%d" % k, "menuz", (81 * k, 0, 81, 116), "opaque", "inferred",
            notes="MenuZ g_messagePicture slice (ui-dialogs.md MenuZ step 3)")
    # 400..406: courts
    for p in range(400, 407):
        add(p, "court", "advisor", (0, 0, 512, 320), "opaque", "inferred", subkind="court",
            notes="court background: the left 512 columns of g_leaderPort (LoadLeaderScreen)")
        for v in range(4):
            add(p, "attendant/%d" % v, "advisor", _sc(385 + 80 * v, 101, 78, 99), "topleft",
                "docs: graphics.md 4.17 step 7 (key 0)", subkind="attendant")
        for k in range(4):
            for f in range(3):
                add(p, "attendant_pose/%d_%d" % (k, f), "advisor",
                    (512 + ((k // 2) * 3 + f) * 38, 80 + (k % 2) * 40, 38, 40), "topleft",
                    "inferred (uniform key-like cell background; drawn over the attendant's head)",
                    subkind="pose", group="pic%d/attendant_pose/%d" % (p, k), frame=f, frames=3)
        for i, x in enumerate((538, 643, 748, 853)):
            add(p, "advisor/%d" % i, "advisor", (x, 161, 53, 96), "topleft", "inferred (DrawAdvisorPortrait)",
                subkind="advisor", derived_from="pic%d/attendant/%d" % (p, i),
                notes="a 53x96 crop inside attendant %d (LoadAdvisors 10E8:31AA, g_advisorPortraitX)" % i)
    # 500..513: leaders
    cells = [c for c in range(18) if c not in (8, 9, 13, 14)]
    for p in range(500, 514):
        add(p, "body", "leader", _sc(181, 67, 139, 133), "picture_topleft",
            "docs: graphics.md 4.17 step 3 (g_leaderTransparentColor = first raw pixel)", subkind="body",
            notes="also ShowConqueredCivLeader 1180:1871 (same rectangle)")
        for k, c in enumerate(cells):
            x, y = (c % 5) * 79, (c // 5) * 81 + 1
            add(p, "eyes/%02d" % k, "leader", (x, y, 79, 30), "opaque", "inferred", subkind="eyes",
                group="pic%d/eyes" % p, frame=k, frames=14, cell=c)
            add(p, "mouth/%02d" % k, "leader", (x, y + 30, 79, 40), "opaque", "inferred", subkind="mouth",
                group="pic%d/mouth" % p, frame=k, frames=14, cell=c)
    # Civilopedia
    order = [6, 7, 8, 9, 10, 11, 0, 2, 3, 1, 4, 5]          # g_pediaTerrainPicOrder 1240:0000
    for slot in range(12):
        p = 1013 + slot // 6
        s = slot % 6
        add(p, "terrain/%s" % TERRAIN[order[slot]], "pedia", ((s % 3) * 143, (s // 3) * 139, 143, 139), "opaque",
            "inferred", subkind="terrain", notes="Civilopedia terrain slot %d" % slot)
    for p in range(1100, 1167):
        add(p, "cell", "pedia", (15, 11, 148, 110), "topleft", "code: AnimateTileZoomInRect key 0", subkind="advance",
            notes="148x110 centred in 178x132 (ShowPediaEntry, CenterRectInRect 1068:0958); also discovery and quiz")
    for p in range(1200, 1228):
        add(p, "cell", "pedia", (0, 0, 213, 98), "topleft", "code: AnimateTileZoomInRect key 0", subkind="unit")
    # City view
    for i in range(1, 22):
        x1, y1, x2, y2 = WONDER_RECTS[i]
        add(3334, "wonder/%02d" % i, "city-view", (x1, y1, x2 - x1 + 1, y2 - y1 + 1), "topleft", "docs: graphics.md 4.18",
            subkind="wonder")
    for p in (3335, 3336):
        for i in range(24):
            add(p, "building/%02d" % i, "city-view", ((i // 4) * 80, (i & 3) * 80, 80, 80), "topleft",
                "docs: graphics.md 4.18", subkind="building",
                cityview_rect=[(i // 4) * 80 + 1, (i & 3) * 80 + 1, 79, 79] if i < 23 else None,
                pedia_slot=(i if i < 20 else None), used=(False if i == 23 else None),
                notes="city view cuts tile i at +1 (79x79, i 0..22); the Civilopedia cuts slot = improvement - 2 "
                      "at 80x80 (slots 0..19)")
    for s in range(5):
        for v in range(4):
            c0, c1 = (64 * s + 1, 64 * s + 32) if v in (0, 2) else (64 * s + 33, 64 * s + 64)
            top, bot = (1, 51) if v < 2 else (52, 102)
            add(3337, "house/%d_%d" % (s, v), "city-view", _r(c0 * 16 // 10, top, c1 * 16 // 10, bot), "topleft",
                "docs: graphics.md 4.18", subkind="house")
    for era in range(2):
        for i in range(16):
            top = (26 if era else 0) + (i // 8) * 13
            add(3338, "road/%d_%02d" % (era, i), "city-view",
                _r((i & 7) * 384 // 10, top, ((i & 7) * 24 + 24) * 16 // 10, top + 13), "topleft",
                "docs: graphics.md 4.18", subkind="road", notes="era %d: owner %s advance 0x3A" % (era, "knows" if era else "lacks"))
    for era in range(2):
        for i in range(9):
            top, bot = (0, 97) if era else (102, 199)
            add(3339, "citizen/%d_%d" % (era, i), "city-view", (56 * i, top, 57, bot - top), "topleft",
                "docs: graphics.md 4.18", subkind="citizen", group="pic3339/citizen/%d" % era, frame=i, frames=9,
                notes="era 1: the human knows advance 0x23")
    anims = {3344: (128, 119, 127, 118), 3345: (128, 128, 127, 126), 3346: (128, 127, 127, 125),
             3342: (128, 123, 128, 123), 3340: (128, 127, 126, 127), 3341: (128, 127, 126, 127)}
    for p, (sx, sy, w, h) in anims.items():
        for i in range(10):
            add(p, "frame/%d" % i, "city-anim", ((i % 4) * sx, (i // 4) * sy, w, h), "topleft",
                "docs: graphics.md 4.18 (key 0)", group="pic%d/frame" % p, frame=i, frames=10)
    for i in range(10):          # 0xD0F: (131*(i%4)+6, 128*(i/4)) .. (131*(i%4)+118, +128)
        add(3343, "frame/%d" % i, "city-anim", ((i % 4) * 131 + 6, (i // 4) * 128, 112, 128), "topleft",
            "docs: graphics.md 4.18 (key 0)", group="pic3343/frame", frame=i, frames=10)
    for i in range(4):
        y0, y1 = (16 * i + 1) * 192 // 100, (16 * i + 16) * 192 // 100
        add(3347, "frame/%d" % i, "city-anim", _r(1, y0, 76, y1), "topleft", "docs: graphics.md 4.19",
            group="pic3347/frame", frame=i, frames=4)
    # Palace sections 0x1169..0x1175: crop x += style (1158:15DC..1732); wide when variant 1 (style 2)
    for p in range(4457, 4470):
        if p == 4457:
            style, wide = 0, False
        else:
            style = (p - 4458) % 3
            wide = style == 2
        pieces = [(0, 84), (85, 124), (125, 164), (165, 220 if wide else 210), (220 if wide else 211, 275 if wide else 256)]
        for t, (l, r) in enumerate(pieces):
            add(p, "piece/%d" % t, "palace", _r(style + l, 2, style + r, 160), "topleft",
                "docs: graphics.md 4.15 (DrawTileToPortPixels key 0)", subkind="section",
                notes="level %d style %d piece type %d (%s)" % (0 if p == 4457 else (p - 4458) // 3 + 1, style, t,
                                                                "wide" if wide else "narrow"))
    # Spaceship parts
    for i, (top, w, h) in enumerate(((0, 24, 24), (24, 24, 24), (48, 24, 24), (72, 48, 24), (96, 24, 24),
                                    (120, 48, 48), (168, 48, 48), (216, 48, 48), (264, 48, 48), (312, 48, 48))):
        add(5581, "part/%d" % i, "spaceship", (0, top, w, h), "auto", "inferred", subkind="part")
    return out


# g_wonderSheetRects 13A8:0000 (inclusive), claude/docs/data-tables.md 4.10
WONDER_RECTS = [(0, 0, 0, 0), (110, 386, 409, 431), (255, 239, 364, 318), (239, 322, 436, 383), (367, 186, 430, 318),
                (98, 188, 163, 276), (263, 156, 364, 236), (2, 356, 107, 484), (429, 85, 510, 183), (15, 188, 95, 276),
                (202, 2, 292, 86), (442, 2, 510, 83), (165, 223, 252, 317), (295, 2, 359, 111), (64, 111, 163, 185),
                (2, 322, 236, 352), (405, 2, 439, 76), (362, 2, 403, 76), (165, 127, 260, 220), (432, 186, 510, 318),
                (101, 2, 199, 87), (384, 96, 427, 183)]


# whole pictures: (category, role, transparency, note).  role "image" = shown whole (a Modern asset of its own);
# "sheet" = a source of the cut assets above (no Modern image of its own)
def picture_info(pid):
    if pid == 128:
        return ("screen", "image", "opaque", "intro panorama (scrolled); Birth picture 1 = its right half")
    if 129 <= pid <= 135:
        return ("screen", "image", "opaque", "Birth picture %d" % (pid - 127))
    if pid == 136:
        return ("screen", "image", "opaque", "title logo, composed in rect (5,20,507,165)")
    if pid == 140:
        return ("screen", "image", "opaque", "Customize World background")
    if pid == 141:
        return ("screen", "image", "opaque", "setup (difficulty) background")
    if pid in (142, 143):
        return ("discovery", "image", "opaque", "scientist picture of the discovery dialog 146/147")
    if pid == 144:
        return ("explosion", "sheet", "opaque", "28 nuclear explosion frames")
    if pid == 200:
        return ("sheet", "sheet", "opaque", "the sprite sheet; row 399 holds the colour keys")
    if pid == 202:
        return ("menuz", "sheet", "opaque", "MenuZ message pictures, 3 slices")
    if 400 <= pid <= 406:
        return ("advisor", "sheet", "opaque", "court %d: background, attendants, poses, advisor portraits" % (pid - 400))
    if 500 <= pid <= 513:
        return ("leader", "sheet", "opaque", "leader portrait %d: body and 14 face frames" % (pid - 500))
    if pid in (1013, 1014):
        return ("pedia", "sheet", "opaque", "Civilopedia terrain cells")
    if 1100 <= pid <= 1166:
        return ("pedia", "sheet", "opaque", "advance %d picture (one cell)" % (pid - 1100))
    if 1200 <= pid <= 1227:
        return ("pedia", "sheet", "opaque", "unit %d Civilopedia picture (one cell)" % (pid - 1200))
    if pid == 3333:
        return ("city-view", "image", "opaque", "city view background; city-founded background")
    if 3334 <= pid <= 3339:
        return ("city-view", "sheet", "opaque", {3334: "wonders", 3335: "buildings (ancient)", 3336: "buildings (modern)",
                                                 3337: "houses", 3338: "roads", 3339: "citizens"}[pid])
    if 3340 <= pid <= 3347:
        return ("city-anim", "sheet", "opaque", {3340: "celebration", 3341: "celebration (later)", 3342: "disorder",
                                                 3343: "disorder (early)", 3344: "capture (0x22+0x3A)",
                                                 3345: "capture (0x22)", 3346: "capture", 3347: "city founded"}[pid])
    if pid in (4444, 4445):
        return ("palace", "image", "opaque", "palace sky" + (" (alternative)" if pid == 4445 else ""))
    if pid == 4446:
        return ("palace", "image", "opaque", "palace strip at y 211")
    if 4447 <= pid <= 4450:
        return ("palace", "image", "opaque", "palace ground level %d" % (pid - 4447))
    if 4451 <= pid <= 4456:
        return ("palace", "image", "index:153", "palace garden %s level %d" % ("A" if pid % 2 else "C", (pid - 4451) // 2 + 1))
    if 4457 <= pid <= 4469:
        return ("palace", "sheet", "opaque", "palace section sprites")
    if 5000 <= pid <= 5006:
        return ("about", "image", "opaque", "About box picture %d" % (pid - 5000))
    if pid in (5555, 5556):
        return ("ending", "image", "opaque", "spaceship arrival background %d" % (pid - 5554))
    if 5557 <= pid <= 5566:
        return ("ending", "image", "opaque", "spaceship arrival frame %d" % (pid - 5557))
    if pid == 5581:
        return ("spaceship", "sheet", "opaque", "spaceship part sheet")
    if pid == 5590:
        return ("ending", "image", "opaque", "civilization destroyed")
    if pid == 5591:
        return ("ending", "image", "opaque", "conqueror ending background")
    if pid == 5600:
        return ("ending", "image", "opaque", "Hall of Fame background")
    return ("unknown", "image", "opaque", "")
