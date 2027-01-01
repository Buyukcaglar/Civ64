"""make_style_specs.py - MODERN-19: the Codex batch specs (and their composition guides) for the accepted game style of
2026-11-03 (assets/modern-civ64/style-reference/accepted-game-style-20261103.png; docs/modern-style-conformance-20261103.md).

    python -I make_style_specs.py [--only NAME,...]

Writes assets/modern-civ64/source/guides/ms/*.png (flat composition guides for new interface art; no original bytes)
and assets/modern-civ64/specs/<batch>.json, for `codex_batch.py prepare`.  Every spec names the accepted sample as
its style authority (codex_batch.py "style") and gives the sample's crops (style-reference/crops/) as anchors.

Batches (names stay stable; a redo is a new name with -rN):
  ms-icons-01     the menu bar's eight gold engraved icons (one per core menu, in the core's order) and the Status
                  panel's hourglass, coin stack and flask (RGBA 192 x 192)
  ms-texture-01   the menu bar's stone (1024 x 64, seamless across), the sidebar's slate (512 x 512, seamless), the
                  water bar (1024 x 128, seamless across) and the smoky fog (1024 x 1024, seamless)
  ms-ornament-01  the embossed laurel (512 x 512), the panels' gold corner (128 x 128) and the minimap frame's ornate
                  corner (160 x 160), RGBA
  ms-gem-01       the research indicator pic200/icon/status/research_0..3 as the sample's cyan cut gem (it replaces
                  the light bulb), four states in the original's colours, RGBA 1024 x 1024 (the accepted size)
  ms-unit-01..03  the 28 map units pic200/unit/00..27 again as free-standing figures WITHOUT the ground ring (the
                  sample's ring marks the active unit only; the presentation draws it), with a civilization-colour
                  accent and its tint mask; the Settlers as the sample's Roman settler (a man with a staff and a red
                  cloak).  The original sprite, the accepted Modern figure and the Civilopedia picture pic1200+N (the
                  original and the accepted Modern painting) are given for each unit.  RGBA 480 x 480
  ms-city-icons-01  (the accepted city view, 2026-11-03) the city screen's yield icons pic200/icon/city7/0..6,
                  cityyield12/0..7 and cityyield7/0..2: the wheat sheaf, the silver shield with the red lion, the
                  green coin stack, the gold coin stack, the flask, the unhappy mask, the turquoise crystal (RGBA, 16x)
  ms-citizen-01   the nine citizens pic200/icon/citizen/0..8 as the city view's robed figures (RGBA 256 x 512)
MODERN-19b (the user's decisions of 2026-11-03 and the third reference, the city view of a smaller city):
  ms-bulb-01      D5: science is a light bulb: the research indicator's four states pic200/icon/status/research_0..3
                  (replacing the gem) and the city screen's science icons city7/4, cityyield12/4 (replacing the flask)
  ms-city-icons-02(-r1)  D7: the trade split's luxury crystal segment city7/6 and tax coin city7/3 (also the sell
                  coin), their 12-pixel twins, and the city map's yield symbols cityyield12/0..2 (the -r1 redo after
                  a service error stopped the first run)
"""
import argparse
import json
import os

from PIL import Image, ImageDraw

ROOT = 'C:/civ64-work/assets/modern-civ64'
SREF = ROOT + '/style-reference'
STYLE = {'reference': SREF + '/accepted-game-style-20261103.png', 'lock': SREF + '/style-lock-20261103.txt'}
CITY = {'reference': SREF + '/accepted-city-view-20261103.png', 'lock': SREF + '/style-lock-20261103.txt'}
GUIDES = ROOT + '/source/guides/ms'
CROPS = SREF + '/crops/'

UNITS = ['Settlers', 'Militia', 'Phalanx', 'Legion', 'Musketeers', 'Riflemen', 'Cavalry', 'Knights', 'Catapult',
         'Cannon', 'Chariot', 'Armor', 'Mech. Inf.', 'Artillery', 'Fighter', 'Bomber', 'Trireme', 'Sail', 'Frigate',
         'Ironclad', 'Cruiser', 'Battleship', 'Submarine', 'Carrier', 'Transport', 'Nuclear', 'Diplomat', 'Caravan']


def guide(name, size, shape, colour=(128, 128, 128), alpha=True, margin=0.12):
    """a flat composition guide: `shape` 'disc', 'square', 'full', 'corner' (an L in the top-left corner), 'ring'"""
    os.makedirs(GUIDES, exist_ok=True)
    w, h = size
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0) if alpha else colour + (255,))
    d = ImageDraw.Draw(im)
    m = int(min(w, h) * margin)
    if shape == 'disc':
        d.ellipse([m, m, w - 1 - m, h - 1 - m], fill=colour + (255,))
    elif shape == 'square':
        d.rectangle([m, m, w - 1 - m, h - 1 - m], fill=colour + (255,))
    elif shape == 'corner':
        t = max(2, w // 5)
        d.rectangle([0, 0, w - 1, t], fill=colour + (255,))
        d.rectangle([0, 0, t, h - 1], fill=colour + (255,))
        d.ellipse([t // 2, t // 2, 3 * t, 3 * t], fill=colour + (255,))
    elif shape == 'wreath':
        d.ellipse([m, m, w - 1 - m, h - 1 - m], outline=colour + (255,), width=max(4, w // 7))
        d.rectangle([w // 2 - w // 8, 0, w // 2 + w // 8, h // 3], fill=(0, 0, 0, 0))
    elif shape == 'full':
        d.rectangle([0, 0, w - 1, h - 1], fill=colour + (255,))
    p = os.path.join(GUIDES, name + '.png')
    im.save(p)
    return p.replace('\\', '/')


def crops(*names):
    return [CROPS + n + '.png' for n in names] + [STYLE['reference']]


def spec(batch, category, template, anchors, assets, extra):
    return {'batch': batch, 'category': category, 'template': template, 'style': STYLE, 'anchors': anchors,
            'assets': assets, 'extra': extra}


def icons():
    menu = [('game', 'File', 'a classical temple front: a pediment over four columns on a stepped base (the sample\'s '
             'GAME icon)'),
            ('edit', 'Edit', 'a quill pen crossing a small stone tablet'),
            ('orders', 'Orders', 'a rolled parchment scroll with curled ends (the sample\'s ORDERS icon)'),
            ('advisors', 'Advisors', 'an open laurel wreath, its two branches meeting at the bottom (the sample\'s '
             'ADVISORS icon)'),
            ('world', 'World', 'a globe of meridians and parallels in a round frame (the sample\'s WORLD icon)'),
            ('civilopedia', 'Civilopedia', 'an open book seen from the front, its pages fanned (the sample\'s '
             'CIVILOPEDIA icon)'),
            ('city', 'City', 'a city gate between two crenellated towers'),
            ('help', 'Help', 'a classical oil lamp with a small flame')]
    assets = []
    for k, label, what in menu:
        assets.append({'id': 'ui/menu_icon/' + k, 'source': guide('menu_icon', (64, 64), 'square', margin=0.06),
                       'w': 192, 'h': 192, 'alpha': True,
                       'notes': 'composition guide; the %s menu: %s. Gold engraved, centred, filling about 80%% of '
                                'the frame' % (label, what)})
    status = [('hourglass', 'the sample\'s gold-framed hourglass with pale sand (before the year)'),
              ('coins', 'the sample\'s stack of gold coins, three or four coins high with one beside (the treasury)'),
              ('flask', 'the sample\'s round glass laboratory flask with pale blue liquid (the tax rates)')]
    for k, what in status:
        assets.append({'id': 'ui/status/' + k, 'source': guide('status_icon', (64, 64), 'square', margin=0.04),
                       'w': 192, 'h': 192, 'alpha': True,
                       'notes': 'composition guide; %s, its own natural colours as in the sample, centred, filling '
                                'about 85%% of the frame height' % what})
    extra = """## The interface icons of the accepted game style

- The first eight are the menu bar's icons, shown left of each menu's name (the core's own menus, in its order: File,
  Edit, Orders, Advisors, World, Civilopedia, City, Help). Five of them appear in the sample (`anchor-*-menu-icons`:
  GAME = the temple, ORDERS = the scroll, ADVISORS = the laurel wreath, WORLD = the globe, CIVILOPEDIA = the open
  book): reproduce those five as closely as you can. Paint the other three (Edit, City, Help) in exactly the same
  hand, metal and line weight, so the eight read as one set.
- They are drawn about 26 pixels high on the dark charcoal menu bar: antique cast gold (mid tone about RGB 190, 160,
  100, highlights pale gold RGB 235, 215, 160, engraved lines dark bronze RGB 70, 55, 30), lit from the upper left,
  with a very faint dark shadow. Transparent around the icon. Same visual weight and the same optical size for all
  eight: put them on one sheet in `work/` at 26 pixels and check.
- The last three are the Status panel's small objects (`anchor-*-status`): the hourglass beside the year, the stack
  of gold coins beside the treasury and the flask beside the tax rates. They are small painted objects in their own
  colours (gold, pale sand, glass and pale blue liquid), shown about 30 pixels high on dark stone. Reproduce the
  sample's three as closely as you can.
"""
    return spec('ms-icons-01', 'ui', 'game-style', crops('menu-icons', 'menubar', 'status'), assets, extra)


def textures():
    assets = [
        {'id': 'ui/texture/menubar', 'source': guide('menubar', (256, 16), 'full', (34, 36, 38), alpha=False),
         'w': 1024, 'h': 64, 'alpha': False,
         'notes': 'seamless left to right; the menu bar\'s dark charcoal stone (the sample\'s top bar, mean about RGB '
                  '24, 26, 28), without the gold rule or dividers (drawn separately)'},
        {'id': 'ui/texture/sidebar', 'source': guide('sidebar', (128, 128), 'full', (40, 44, 46), alpha=False),
         'w': 512, 'h': 512, 'alpha': False,
         'notes': 'seamless in both directions; the sidebar\'s dark slate stone (the sample\'s left panel behind the '
                  'Status and unit text, mean about RGB 38, 41, 43)'},
        {'id': 'ui/texture/water', 'source': guide('water', (256, 32), 'full', (40, 180, 200), alpha=False),
         'w': 1024, 'h': 128, 'alpha': False,
         'notes': 'seamless left to right; the sample\'s turquoise water bar (`anchor-*-water-bar`): bright clear '
                  'shallow water seen from above, fine ripples and caustics, mean about RGB 40, 175, 200'},
        {'id': 'ui/texture/fog', 'source': guide('fog', (256, 256), 'full', (16, 18, 22), alpha=False),
         'w': 1024, 'h': 1024, 'alpha': False,
         'notes': 'seamless in both directions; the sample\'s smoky fog over the unexplored map (`anchor-*-fog`): '
                  'soft billowing blue-black smoke, mean about RGB 18, 20, 24, darkest RGB 6, 8, 10, lightest wisps '
                  'about RGB 52, 56, 62; no stars, no horizon'},
    ]
    extra = """## Textures of the accepted game style

These are textures, tiled by the game across areas of any size, untinted; text and pictures are drawn over the stone
ones. Each must tile seamlessly in the directions its note gives (check 3 x 3, or 3 x 1, copies in `work/`): no seam,
no repeated landmark, no edge shading, no vignette, even light. Opaque, exactly the size given. Match the sample's crop
of each element (`anchor-*-menubar`, `-sidebar`, `-water-bar`, `-fog`): the same colour, grain and contrast.
"""
    return spec('ms-texture-01', 'material', 'game-style', crops('menubar', 'sidebar', 'water-bar', 'fog'), assets,
                extra)


def ornaments():
    assets = [
        {'id': 'ui/ornament/laurel', 'source': guide('laurel', (128, 128), 'wreath', margin=0.08),
         'w': 512, 'h': 512, 'alpha': True,
         'notes': 'composition guide; the sample\'s embossed laurel wreath (`anchor-*-laurel`): two laurel branches '
                  'curving up from a tie at the bottom, open at the top, carved low-relief into dark stone: leaves a '
                  'little darker than the stone (RGB 20..34) with a faint light rim on their upper-left edges (RGB '
                  '60..70); the stone between the leaves transparent'},
        {'id': 'ui/ornament/corner', 'source': guide('corner', (64, 64), 'corner', margin=0.0),
         'w': 128, 'h': 128, 'alpha': True,
         'notes': 'composition guide; the small gold corner ornament of the sample\'s panels: the TOP-LEFT corner of a '
                  'thin bevelled antique-gold frame (two lines meeting at the corner, about 6 pixels wide at this '
                  'size, with a small scroll or square knot at the corner); transparent elsewhere'},
        {'id': 'ui/ornament/minimap_corner', 'source': guide('corner', (64, 64), 'corner', margin=0.0),
         'w': 160, 'h': 160, 'alpha': True,
         'notes': 'composition guide; the TOP-LEFT corner of the sample\'s ornate gold minimap frame '
                  '(`anchor-*-minimap-frame`): a double gold line with a small curled corner piece; transparent '
                  'elsewhere, including inside the frame'},
    ]
    extra = """## Ornaments of the accepted game style

The game draws these over its stone: the laurel in the Status panel's empty lower part, the corners on the panels and
the minimap frame (mirrored for the other three corners, so draw the top-left one only, its lines running exactly
along the top and left edges of the image). Match the sample's crops exactly in colour, relief and line weight.
The laurel's leaves are partly see-through by design (carved relief over the stone): soft alpha is expected there.
"""
    return spec('ms-ornament-01', 'ornament', 'game-style', crops('laurel', 'minimap-frame', 'sidebar'), assets,
                extra)


def gems():
    src = ROOT + '/source/shapes/pic200/icon/status/research_%d.png'
    assets = [{'id': 'pic200/icon/status/research_%d' % i, 'source': src % i, 'w': 1024, 'h': 1024, 'alpha': True,
               'notes': 'original 16 x 16 research bulb, state %d; replace the bulb by the sample\'s cut gem, in this '
                        'state\'s colours' % i} for i in range(4)]
    extra = """## The research indicator: the sample's cyan gem

The Status panel shows the research's progress as a light bulb in four colours (the four sources). The accepted
sample shows a cut gem in its place (`anchor-*-status`: the bright cyan gem right of "4000 BC"). Paint the gem four
times: the same cut gem (a brilliant seen from the front, slightly from above, a pointed bottom, crisp facets with
white highlights, upper-left light), identical in shape, size and position in all four, only its colour following the
source state: state 0 the sample's cyan (as the sample), and the others the main colour of their source bulb (look at
each source: for example yellow for the brightest). Centred where the bulb's glass is, filling about 70% of the frame
height. Transparent around it.
"""
    return spec('ms-gem-01', 'icon', 'game-style', crops('status') + [ROOT + '/accepted/icon/pic200__icon__status__research_0.png'],
                assets, extra)


def units(batch, ids):
    anchors = crops('unit-figure', 'island') + [ROOT + '/anchors/unit-accepted-for-unit-02.png'] \
        if os.path.exists(ROOT + '/anchors/unit-accepted-for-unit-02.png') else crops('unit-figure', 'island')
    assets = []
    for n in ids:
        a = ROOT + '/accepted/unit/pic200__unit__%02d.png' % n
        anchors += [a, ROOT + '/source/pictures/pic%d.png' % (1200 + n),
                    ROOT + '/accepted/pedia/pic%d__cell.png' % (1200 + n)]
        assets.append({'id': 'pic200/unit/%02d' % n, 'source': ROOT + '/source/shapes/pic200/unit/%02d.png' % n,
                       'w': 480, 'h': 480, 'alpha': True,
                       'key_mask': ROOT + '/source/masks/key/pic200/unit/%02d.png' % n,
                       'notes': 'original 30 x 30 counter; the %s (Civilopedia picture pic%d)' % (UNITS[n], 1200 + n)})
    extra = """## Units of the accepted game style: free-standing figures, no ring

- The anchors hold, for each unit of this batch and in the table's order, three images: the **accepted Modern
  figure** (`pic200__unit__NN.png`, painted earlier for this pack), the game's **Civilopedia picture** of the unit
  (`picNNNN.png`, the original 1991 painting) and its **accepted Modern Civilopedia painting**
  (`picNNNN__cell.png`). Paint the unit as the accepted Modern figure shows it (same subject, pose, colours, scale and
  position in the frame), checking its details (dress, weapons, rigging, era) against the two Civilopedia pictures.
- **No ring.** The accepted figures stand on a thin elliptical ring. Remove it: in the accepted style the ring marks
  only the active unit and the game draws it itself. Keep the soft contact shadow (semi-transparent dark, at most about
  45% opacity); nothing else around the figure, everything else transparent.
- **Civilization colour.** One clear accent on each figure is the civilization's colour: a sash, cloak, banner,
  pennant, shield face or flag (a ship's flag or pennant, an aircraft's tail band). Paint it as light neutral grey (no
  hue), evenly lit, and write a tint mask `out/<name>.tint.png` of the same size: black everywhere except white exactly
  on those accent parts (grey on their antialiased edges). The accent must be visible at 30 x 30 pixels.
- **The Settlers** (pic200/unit/00) is the exception: the accepted sample (`anchor-*-unit-figure`, and the Status
  portrait in the style reference) shows the Roman Settlers as a man walking with a tall staff, in a white tunic with a
  red cloak. Paint that figure (the cloak is its civilization-colour accent), in the same scale and finish as the other
  figures; not the covered wagon.
- Keep every figure's size and placement as in its accepted version (about 70-80% of the frame height, centred, the
  feet a little below the centre); ships on the water surface, aircraft flying with their shadow below.
- Same light, finish and level of detail across the batch and with the accepted figures.
"""
    return spec(batch, 'unit', 'game-style', anchors, assets, extra)


def city_anchors(*names):
    return [CROPS + n + '.png' for n in names] + [CITY['reference'], STYLE['reference']]


CITY_EXTRA = """## The accepted city view

These pictures belong to the city screen. Its authority is `inputs/style/style-reference.png`, the city view the user
accepted on 2026-11-03 ("This is the accepted city view dialog."); the last anchor is the accepted game style (the
main screen) that it shares its stone, gold and light with. Read the CITY VIEW part of `inputs/style/style-lock.txt`.
Reproduce the city view's look of each element exactly where it shows it (the anchors are its crops).
"""


def city_icons():
    src = ROOT + '/source/shapes/pic200/icon/%s.png'
    what = {
        'city7/0': ('food', "the city view's golden wheat sheaf (`anchor-*-city-wheat`)"),
        'city7/1': ('production', "the city view's silver-white heater shield with a red rampant lion "
                    "(`anchor-*-city-shields`)"),
        'city7/2': ('trade', "the city view's stack of olive-green coins (`anchor-*-city-coins`)"),
        'city7/3': ('tax (gold)', "a small stack of gold coins, the Status panel's coins (`anchor-*-status`)"),
        'city7/4': ('science', "a round glass laboratory flask with blue liquid, the Status panel's flask"),
        'city7/5': ('unhappiness', 'a round dark stone mask with a sad face carved in it, in the same hand'),
        'city7/6': ('luxury', "a turquoise cut crystal, the colour of the city view's crystal bar "
                    "(`anchor-*-city-crystal-bar`)"),
        'cityyield12/0': ('food (12 px)', 'the golden wheat sheaf'),
        'cityyield12/1': ('shield support', 'the plain grey-silver heater shield, no lion (the grey support shield '
                          'under the units in `anchor-*-city-units-present`)'),
        'cityyield12/2': ('trade (12 px)', 'the olive-green coin stack'),
        'cityyield12/3': ('tax (12 px)', 'the gold coin stack'),
        'cityyield12/4': ('science (12 px)', 'the glass flask with blue liquid'),
        'cityyield12/5': ('unhappiness (12 px)', 'the dark stone mask with a sad face'),
        'cityyield12/6': ('luxury (12 px)', 'the turquoise crystal'),
        'cityyield12/7': ('the green shield (12 px)', 'the heater shield painted olive green, no lion'),
        'cityyield7/0': ('food lost', 'the wheat sheaf withered: dry brown stalks'),
        'cityyield7/1': ('production lost', 'the heater shield in dark iron with a dull dark-red lion'),
        'cityyield7/2': ('trade lost (corruption)', 'the coin stack in dull grey lead'),
    }
    assets = []
    for k, (role, look) in what.items():
        im = Image.open(src % k)
        w, h = im.size
        assets.append({'id': 'pic200/icon/' + k, 'source': (src % k).replace('\\', '/'), 'w': w * 16, 'h': h * 16,
                       'alpha': True,
                       'notes': "original %d x %d icon: %s. Paint %s; keep the original's place and size in the "
                                'frame' % (w, h, role, look)})
    extra = CITY_EXTRA + """
## The city screen's small icons

The game draws them 12 to 14 pixels high, in rows (the food, production and trade rows of the resources panel, the
supports under each unit, the tax, luxury and science row), on the dark stone panels. They must read at that size:
bold simple silhouettes, the city view's own colours, upper-left light, a thin dark outline, no frame and no plate.
Put them in rows of eight on dark stone at 14 pixels in `work/` (as the city view shows them) and check they read and
match `anchor-*-city-wheat`, `-city-shields` and `-city-coins`. The same object keeps the same drawing in its 12- and
14-pixel versions. Transparent around each icon.
"""
    s = spec('ms-city-icons-01', 'icon', 'game-style', city_anchors('city-resources', 'city-wheat', 'city-shields',
             'city-coins', 'city-crystal-bar', 'city-units-present', 'status'), assets, extra)
    s['style'] = CITY
    return s


SMALL = {'reference': SREF + '/accepted-city-view-small-20261103.png', 'lock': SREF + '/style-lock-20261103.txt'}


def bulbs():
    """MODERN-19b (the user's decision D5): science is a light bulb, as in every other graphics mode; no gem, no flask.
    The research indicator's four states and the city screen's science icons, one bulb in one hand."""
    src = ROOT + '/source/shapes/pic200/icon/%s.png'
    states = [
        'state 0 (the research just begun): the bulb unlit, its glass a deep dark teal (about RGB 10, 90, 95), a '
        'dark filament, no glow',
        'state 1: the bulb lit with a cool clear cyan light (glass about RGB 40, 225, 230, pale highlights), a '
        'faint cyan glow inside the glass only',
        'state 2: the bulb glowing warm amber gold (glass about RGB 225, 175, 45 with darker RGB 150, 105, 30), the '
        'filament bright',
        'state 3 (the advance nearly found): the bulb fully lit, bright yellow (RGB 255, 235, 90) with an orange '
        'heart (RGB 255, 150, 0) and a white-hot filament']
    assets = [{'id': 'pic200/icon/status/research_%d' % i, 'source': src % ('status/research_%d' % i), 'w': 1024,
               'h': 1024, 'alpha': True,
               'notes': "original 16 x 16 research bulb, %s. Keep the original's bulb shape and place in the frame "
                        '(the glass globe on top, the screw base below)' % states[i]} for i in range(4)]
    assets += [
        {'id': 'pic200/icon/city7/4', 'source': src % 'city7/4', 'w': 224, 'h': 224, 'alpha': True,
         'notes': "original 14 x 14 science icon of the city screen: the same bulb, lit cyan as state 1; keep the "
                  "original's place and size in the frame"},
        {'id': 'pic200/icon/cityyield12/4', 'source': src % 'cityyield12/4', 'w': 192, 'h': 192, 'alpha': True,
         'notes': "original 12 x 12 science icon: the same bulb as city7/4 (identical drawing), lit cyan; keep the "
                  "original's place and size in the frame"}]
    extra = """## Where these pictures are shown

The first four belong to the Status panel of the accepted game style (`inputs/style/style-reference.png`); the last
two to the city screen, whose authorities (the accepted city view and the city view of a smaller city) are the last
anchors. All share one stone, gold and light. Read `inputs/style/style-lock.txt`, its CITY VIEW parts included.

## Science: the light bulb (the user's decision of 2026-11-03)

The user: "flask shall be bulb for science", and the gem goes: it has no counterpart in the other graphics modes,
whose science icon is a light bulb (the sources). Paint ONE classical glass light bulb in the accepted style: a
round clear glass globe with soft reflections and a white highlight at its upper left, a visible looped filament,
a short antique-gold screw base with engraved threads (the sample's antique gold, not chrome), upright, seen from the
front. It must read at 14 pixels on dark stone. No glass flask, no gem, no lamp shade, no rays or sparkles outside
the glass.

- The first four are the Status panel's research indicator. The game shows one of them by the research's progress,
  exactly as the original's four colours (look at each source): the SAME bulb in all four, identical in shape, size,
  place and base; only the glass colour and its glow change as the notes say. Put the four side by side at 24 pixels
  in `work/` and check they read as four states of one lamp.
- The last two are the city screen's science icons (the science row of the trade split, many drawn overlapping one
  pixel apart so that their left edges form a band of glass ending in one whole bulb): the same bulb, lit cyan. Fill
  the original's silhouette: the glass where the original's glass is, the base where its base is.
- Anchors: the sample's Status panel (`anchor-*-status`) for the style, the small city view's trade row
  (`anchor-*-small-trade-row`) for the band.
"""
    s = spec('ms-bulb-01', 'icon', 'game-style', city_anchors('status', 'small-trade-row', 'city-resources'), assets,
             extra)
    s['anchors'] = s['anchors'] + [SMALL['reference']]
    return s


def trade_icons():
    """MODERN-19b (the user's decision D7 and the third reference, the small city view): the trade split's luxury and
    tax icons (drawn overlapping in a row), the sell coin (the tax icon again), and the city map's yield symbols."""
    src = ROOT + '/source/shapes/pic200/icon/%s.png'
    what = {
        'city7/3': ('tax (gold) and the sell coin', 224,
                    "ONE round gold coin seen face-on, a small sun emblem struck in its middle, a milled raised rim "
                    "with a thin dark outline (the small city view's coin right of each building row, "
                    "`anchor-*-small-sell-coins`). Overlapping in the tax row, the coins' left rims read as coins "
                    "seen edge-on: a dark outline with a gold crescent (`anchor-*-small-trade-row`)"),
        'city7/6': ('luxury', 224,
                    "a turquoise crystal segment: a horizontal hexagonal prism of clear turquoise crystal (pale top "
                    "facet about RGB 150, 235, 240, middle RGB 40, 200, 215, deep teal lower facet RGB 10, 120, 135), "
                    "pointed facets at both ends, lying across the frame. It must cover the original diamond's whole "
                    "silhouette (the frame's full height at its middle) with its body. Overlapping one pixel apart, "
                    "the segments read as ONE long crystal (the luxury band of `anchor-*-small-trade-row`); keep "
                    "every row's colour the same across the segment so that the band runs smooth"),
        'cityyield12/0': ('food on the city map (12 px)', 192,
                          "a slim golden wheat sprig: two ears of wheat on short stalks spreading as a Y, warm gold "
                          "(RGB 225, 170, 60) with brown shading and a thin dark outline, as on the worked squares of "
                          "`anchor-*-small-city-map` (not a full sheaf)"),
        'cityyield12/1': ('production on the city map (12 px)', 192,
                          "the small silver-white heater shield with the red rampant lion, the city view's "
                          "production shield (city7/1) drawn small and bold"),
        'cityyield12/2': ('trade on the city map (12 px)', 192,
                          "two short parallel diagonal strokes rising to the right, each white with a green outline "
                          "and a small arrow-like tip, as the trade marks on the worked squares of "
                          "`anchor-*-small-city-map`"),
        'cityyield12/3': ('tax (12 px)', 192, 'the same face-on gold coin with the sun emblem as city7/3'),
        'cityyield12/6': ('luxury (12 px)', 192, 'the same turquoise crystal segment as city7/6'),
    }
    assets = []
    for k, (role, size, look) in what.items():
        im = Image.open(src % k)
        w, h = im.size
        assets.append({'id': 'pic200/icon/' + k, 'source': (src % k).replace('\\', '/'), 'w': size, 'h': size,
                       'alpha': True,
                       'notes': "original %d x %d icon: %s. Paint %s; keep the original's place and size in the "
                                'frame' % (w, h, role, look)})
    extra = """## The city view of a smaller city

These pictures belong to the city screen. Their authority is `inputs/style/style-reference.png`, the city view of a
smaller city the user gave on 2026-11-03; the accepted city view of a large city and the accepted game style (the
main screen) are the last anchors, and the three share one stone, gold and light. Read the CITY VIEW parts of
`inputs/style/style-lock.txt`. Reproduce the city view's look of each element exactly where it shows it (the anchors
are its crops). The pictures are mock-ups: follow their style, not every detail where the game differs.
"""+ """
## The city screen's trade and yield icons (the third reference: a smaller city)

The style authority of this batch is the city view of a smaller city (`inputs/style/style-reference.png`); the
first city view and the game-style sample are anchors. The user about its band of crystal and coins: "that is not
bar they are tax and luxury indicators and science indicators". The game draws a city's luxury, tax and science
icons one after another in one row, overlapping (in a large city one pixel apart), so their left edges form bands:
the luxury crystal band, then the coins seen edge-on ending in one whole coin, then the science bulbs (painted in
another batch). Paint each icon so that this works: every row of a picture keeps one colour across the picture's
left part, the subject fills the original's silhouette (the game decides which pixels show from the original's
shape), and the last icon of a row, drawn whole, shows the subject complete.

The others are the small symbols on the worked squares of the city map (`anchor-*-small-city-map`), drawn 12
pixels high over the painted terrain: bold, with a thin dark outline so they read on grass and water alike.

Check: draw each icon at 14 (city7) or 12 (cityyield12) pixels on dark stone in `work/`, and a row of 30 copies of
the luxury and tax icons one pixel apart (each later copy over the earlier, cut by the original's silhouette), and
compare with `anchor-*-small-trade-row`. Transparent around each icon.
"""
    s = spec('ms-city-icons-02', 'icon', 'game-style', city_anchors('small-trade-row', 'small-sell-coins',
             'small-city-map', 'small-resources', 'small-production', 'city-resources', 'status'), assets, extra)
    s['style'] = SMALL
    return s


def trade_icons_r1():
    """ms-city-icons-02 stopped at a service error ("Selected model is at capacity", 2026-11-03 18:31 UTC) before any
    output; the redo continues from its two first drafts (the coin and the crystal, kept as anchors)"""
    s = trade_icons()
    s['batch'] = 'ms-city-icons-02-r1'
    wip = ROOT + '/batches/ms-city-icons-02/work/'
    s['anchors'] = s['anchors'] + [wip + 'city7-coin-v2.png', wip + 'city7-crystal-v2.png']
    s['extra'] += """
## A redo

This batch redoes `ms-city-icons-02`, which a service error stopped before it wrote any output. Its two first drafts
are the last two anchors: the face-on gold coin with the sun (city7/3) and the turquoise crystal segment (city7/6).
They were reviewed and are right: make city7/3 and city7/6 from them (cut out, sized and placed as the rules say), and
the 12-pixel coin and crystal as the same drawings; then paint the three map symbols.
"""
    return s


def citizens():
    src = ROOT + '/source/shapes/pic200/icon/citizen/%d.png'
    what = ['happy man: white tunic with a teal toga', 'happy woman: teal dress over white',
            'content man: deep blue robe with gold trim', 'content woman: deep blue gown with gold trim',
            'unhappy man: undyed grey robe and a plain cap, head a little bowed',
            'unhappy woman: undyed grey robe and head cloth, head a little bowed',
            'taxman: a robed official in dark ochre with a gold chain, holding a coin purse',
            'scientist: a robed scholar in white and pale blue holding a scroll and a pair of dividers',
            'entertainer: a robed musician in crimson and gold holding a lyre']
    assets = [{'id': 'pic200/icon/citizen/%d' % i, 'source': src % i, 'w': 256, 'h': 512, 'alpha': True,
               'notes': 'original 16 x 32 citizen %d; the %s' % (i, what[i])} for i in range(9)]
    extra = CITY_EXTRA + """
## The citizens

The city screen's top band shows one figure per citizen, side by side, about 32 pixels high
(`anchor-*-city-citizens-content` and `-city-citizens-unhappy`). Paint each as the city view does: a classical
robed figure standing upright, seen from the front, arms at the sides or holding the object named, full figure from
head to feet, filling about 92% of the frame height, centred; no ground, no shadow plate, transparent around. The men
and women of one mood differ only in figure and dress; the nine share the same hand, proportions, scale and light.
The specialists are new: same figures, their own dress and object. Check all nine side by side at 32 pixels in
`work/`.
"""
    s = spec('ms-citizen-01', 'icon', 'game-style', city_anchors('city-citizens-content', 'city-citizens-unhappy',
             'city-title-citizens'), assets, extra)
    s['style'] = CITY
    return s


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='')
    a = ap.parse_args()
    want = set(x for x in a.only.split(',') if x)
    specs = [icons(), textures(), ornaments(), gems(), units('ms-unit-01', range(0, 10)),
             units('ms-unit-02', range(10, 19)), units('ms-unit-03', range(19, 28)), city_icons(), citizens(),
             bulbs(), trade_icons(), trade_icons_r1()]
    for s in specs:
        if want and s['batch'] not in want:
            continue
        p = os.path.join(ROOT, 'specs', s['batch'] + '.json')
        with open(p, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(s, f, indent=1)
        print(p, len(s['assets']))


if __name__ == '__main__':
    main()
