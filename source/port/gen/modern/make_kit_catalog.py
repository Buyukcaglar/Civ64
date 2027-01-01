"""make_kit_catalog.py: the Modern mod kit's catalog and page, compiled into civ64 (MODERN-57).

The user's direction of 2026-11-14: Modern is a downloadable pack, and civ64 makes a kit for other people's packs
("Create mod kit..." in Options > Graphics, docs/ext-MODKIT-record.md).  civ64 writes the kit from the player's own
game files; this script only makes what civ64 carries: the list of what a pack can supply (names, descriptions, ids,
the picture rectangles, sizes and file names) and the HTML page.  Neither holds a pixel of the original game.

Inputs (local, never published):
  assets/modern-civ64/source/manifest.json      export_sources.py's asset list (rectangles, transparency, notes)
  assets/refine-request/terrain-definitions.json  the terrain sheet's cells
  claude/port/build/modern-pack/Civ-Modern/manifest.json   the private Modern pack (file names, image sizes)
  gen/modern/templates/modkit.html              the kit's page (its catalog goes where /*PKIT_CATALOG*/ is)

Outputs (product sources):
  present/pkit_catalog.inc   the C table civ64 cuts its reference pictures and finds its context pictures with,
                             the catalog's JSON and the page as string pieces

Usage: python gen/modern/make_kit_catalog.py [--check]   (--check: exit 1 when the .inc would change)
"""
import json
import os
import re
import struct
import sys

PORT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
REPO = os.path.dirname(os.path.dirname(PORT))
SRC = os.path.join(REPO, 'assets', 'modern-civ64', 'source', 'manifest.json')
TER = os.path.join(REPO, 'assets', 'refine-request', 'terrain-definitions.json')
PACK = os.path.join(PORT, 'build', 'modern-pack', 'Civ-Modern')
TEMPLATE = os.path.join(PORT, 'gen', 'modern', 'templates', 'modkit.html')
OUT = os.path.join(PORT, 'present', 'pkit_catalog.inc')

UNITS = ['Settlers', 'Militia', 'Phalanx', 'Legion', 'Musketeers', 'Riflemen', 'Cavalry', 'Knights', 'Catapult',
         'Cannon', 'Chariot', 'Armor', 'Mech. Inf.', 'Artillery', 'Fighter', 'Bomber', 'Trireme', 'Sail', 'Frigate',
         'Ironclad', 'Cruiser', 'Battleship', 'Submarine', 'Carrier', 'Transport', 'Nuclear', 'Diplomat', 'Caravan']

# category: (label, the sentence every item of it starts with)
CATS = {
    'screen': ('Screen', 'A full-screen picture of the intro, the Birth sequence, the title or the setup pages.'),
    'discovery': ('Discovery', 'A picture of the discovery dialog.'),
    'explosion': ('Explosion', 'The nuclear explosion drawn on the map, frame by frame.'),
    'sheet': ('Map sheet', 'Picture 200, the sheet every map square, unit, city and icon is cut from. Supply its parts.'),
    'menuz': ('Message', 'A picture of the game\'s message windows.'),
    'advisor': ('Advisor', 'The High Council: its backgrounds and the advisors\' figures.'),
    'leader': ('Leader', 'A rival leader\'s picture: the background, the body, and the eyes and mouth frames.'),
    'pedia': ('Civilopedia', 'A Civilopedia picture.'),
    'city-view': ('City view', 'The city view: its landscape, buildings and people.'),
    'city-anim': ('City animation', 'The city view\'s animated figures (celebrations, disorder, capture).'),
    'palace': ('Palace', 'A piece of the palace screen.'),
    'about': ('About', 'A picture of the About box.'),
    'ending': ('Ending', 'A picture of the game\'s endings.'),
    'spaceship': ('Spaceship', 'The spaceship screen and its parts.'),
    'terrain': ('Terrain', 'A terrain square of the map.'),
    'coast': ('Coast', 'A piece of the coast drawn on ocean squares.'),
    'river': ('River', 'A river channel piece of the map.'),
    'road': ('Road', 'A road segment on the map (1 north-east .. 8 north, clockwise).'),
    'rail': ('Railroad', 'A railroad segment on the map (1 north-east .. 8 north, clockwise).'),
    'special': ('Special resource', 'A special resource drawn on a map square.'),
    'fog': ('Fog', 'The edge of the unexplored map.'),
    'improvement': ('Improvement', 'A terrain improvement drawn on a map square.'),
    'city': ('City', 'A city square on the map.'),
    'effect': ('Effect', 'A combat effect frame drawn on the map.'),
    'unit': ('Unit', 'A unit\'s figure on the map (white marks the civilization colour, see the tint mask).'),
    'tile': ('Tile', 'A whole map tile.'),
    'frame': ('Window frame', 'A piece of the frame the game draws round its pictures.'),
    'icon': ('Icon', 'A small picture of the city screen, the Status window or the map.'),
    'mini-palace': ('Mini palace', 'A piece of the small palace of the city screen.'),
    'glyph': ('Font', 'One of the game\'s fonts: its characters, as an atlas or a font file.'),
    'material': ('Material', 'A fill colour the game paints panels with, replaced by a texture.'),
    'chrome': ('Window chrome', 'A part of the windows Windows 3.1 draws (frames, captions, buttons, scroll bars, menus).'),
    'cursor': ('Cursor', 'A mouse pointer.'),
    'exe': ('Program icon', 'civ.exe\'s icon (the minimised window).'),
    'startup': ('Startup screen', 'Modern\'s own full-screen intro, title menu, setup and Birth pages.'),
    'style': ('Game style', 'Modern\'s overlays over the game screen (menu bar, Status panel, unit portraits).'),
}

CHROME = ["desktop", "frame.active", "frame.inactive", "caption.active", "caption.inactive", "sysbox", "sysbox.open",
          "minbox", "minbox.pressed", "maxbox", "maxbox.pressed", "restorebox", "restorebox.pressed", "menubar",
          "menubar.hilite", "vscroll.track", "vscroll.up", "vscroll.up.pressed", "vscroll.down",
          "vscroll.down.pressed", "vscroll.thumb", "hscroll.track", "hscroll.left", "hscroll.left.pressed",
          "hscroll.right", "hscroll.right.pressed", "hscroll.thumb", "sizebox", "icon", "icontitle.active",
          "icontitle.inactive", "popup", "popup.item", "popup.item.hilite", "popup.separator", "popup.shadow",
          "button.push", "button.push.pressed", "button.default", "button.default.pressed", "edit.frame", "checkbox",
          "radio", "listbox.hilite", "listbox.focus"]           # prov.h's W16_CHROME_* 1..45, in order

STARTUP = [('birth-%02d' % k, 'Birth picture %d of the eight that open a new game.' % k) for k in range(1, 9)] + [
    ('intro-panorama', 'The intro\'s whole panorama, scrolled behind the credits (fitted into 2560 x 1024, the '
                       'central 800 rows shown).'),
    ('menu-background', 'The stone behind the title menu, setup and name pages.'),
    ('title', 'The Civilization title over the menu (with transparency).'),
    ('briefing-frame', 'The frame of the first briefing.'),
    ('difficulty', 'The five difficulty portraits, cut at fixed places of a 1586 x 992 picture.'),
    ('portraits', 'The fifteen ruler portraits on a 5 x 3 grid of a 1536 x 1024 picture.'),
    ('slots-art', 'The Load and Save pages\' picture (optional).'),
    ('custom-art', 'Customize World\'s picture (optional).'),
    ('fame', 'The Hall of Fame\'s backdrop (optional).'),
]
STARTUP_FONTS = [(58, 'the credits'), (38, 'the headings'), (32, 'the body text and options'),
                 (24, 'the small text and buttons')]
STYLE = [('style/menubar', 'The menu bar\'s and the captions\' texture (tiled).'),
         ('style/sidebar', 'The Status panel\'s texture (tiled).'),
         ('style/water', 'The Status panel\'s water bar texture (tiled).'),
         ('style/fog', 'The unexplored map\'s texture (tiled).'),
         ('style/hourglass', 'The Status panel\'s hourglass.'),
         ('style/coins', 'The Status panel\'s coins.'),
         ('style/laurel', 'The Status panel\'s laurel.'),
         ('style/corner', 'A panel\'s top-left corner ornament (mirrored for the others).'),
         ('style/minimap-corner', 'The World Map\'s corner ornament.')] + \
        [('style/menu-icon/%d' % i, 'The menu bar\'s icon of the %s menu.' % n)
         for i, n in enumerate(['Game', 'Edit', 'Orders', 'Advisors', 'World', 'Civilopedia', 'City', 'Help'])] + \
        [('style/portrait/%02d' % i, 'The %s\'s painting on the city screen\'s unit cards.' % u)
         for i, u in enumerate(UNITS)]
STYLE_FONTS = [(90, 'the menu bar\'s and the captions\' capitals'), (92, 'the Status panel\'s text')]
STYLE_OPTIONAL = {'style/ring'}

ALPHA = {'opaque': 0, 'key0': 1, 'topleft': 2, 'picture_topleft': 3}


def png_size(path):
    try:
        with open(path, 'rb') as f:
            head = f.read(24)
    except OSError:
        return None
    if len(head) < 24 or head[:8] != b'\x89PNG\r\n\x1a\n' or head[12:16] != b'IHDR':
        return None
    return list(struct.unpack('>II', head[16:24]))


def safe(item_id):
    return item_id.replace('/', '__')


def pretty(s):
    return s.replace('_', ' ').replace('-', ' ')


def name_of(e):
    cat = e['category']
    parts = e['id'].split('/')
    label = CATS.get(cat, (cat, ''))[0]
    if cat == 'unit':
        n = int(parts[-1])
        return '%s (map unit)' % (UNITS[n] if n < len(UNITS) else 'Unit %d' % n)
    if parts[-1] == 'picture':
        return '%s picture %s' % (label, parts[0][3:])
    if cat in ('leader', 'advisor', 'city-view', 'city-anim', 'palace', 'spaceship', 'explosion', 'menuz'):
        return '%s %s: %s' % (label, parts[0][3:], pretty(' '.join(parts[1:])))
    if cat == 'pedia':
        rest = pretty(' '.join(parts[1:]))
        return 'Civilopedia %s' % (rest if rest != 'cell' else 'picture ' + parts[0][3:])
    return '%s: %s' % (label, pretty(' '.join(parts[1:])))


def desc_of(e, extra=''):
    cat = e['category']
    d = []
    if e.get('notes'):
        d.append(str(e['notes']).rstrip('.') + '.')
    s = e['source']
    if s.get('picture') is not None and s.get('rect'):
        r = s['rect']
        d.append('Original: picture %d (%s), rectangle %d, %d, %d x %d.' % (s['picture'], s.get('file', ''), r[0], r[1],
                                                                       r[2], r[3]))
    if e['transparency']['mode'] in ('key0', 'topleft', 'picture_topleft'):
        d.append('Transparent where the original is (draw with an alpha channel).')
    if extra:
        d.append(extra)
    return ' '.join(x for x in d if x)


def main():
    src = json.load(open(SRC, encoding='utf-8'))['assets']
    ter = json.load(open(TER, encoding='utf-8'))
    pack = json.load(open(os.path.join(PACK, 'manifest.json'), encoding='utf-8'))
    pack_file = {a['id']: a['file'] for a in pack.get('assets', []) if 'id' in a}
    pics = {}
    for e in src:
        p = e['source'].get('picture')
        if p is not None:
            pics[p] = pics.get(p, 0) + 1
    items = []

    def rec(path, fallback):
        sz = png_size(os.path.join(PACK, path)) if path else None
        return sz or fallback

    # ---- assets ----
    for e in src:
        s = e['source']
        cat = e['category']
        if cat in ('glyph', 'cursor', 'exe', 'material'):
            continue
        p, r = s.get('picture'), s.get('rect')
        if p is None or r is None:
            continue
        need = 1
        extra = ''
        if e.get('used') is False:
            need, extra = 0, 'The Windows game never draws it (listed for completeness).'
        elif str(e.get('codex', '')).startswith('no: blank cell'):
            # MODERN-58: every pixel is the picture's transparent colour (the leaders' KDAT frames are drawn keyed on
            # the picture's top-left pixel, 1160:30B4/313C; the palace pieces keyed on their top-left), so the game
            # draws nothing visible from it; checked for all 12 such cells (500, 501, 505, 509, 4457)
            need, extra = 0, ('Blank in the original: all of it is the transparent colour, so the game draws '
                              'nothing visible here (optional).')
        elif str(e.get('codex', '')).startswith('covered: terrain') and cat not in ('terrain', 'river', 'special',
                                                                                  'coast'):
            need, extra = 0, ('On the map this comes from the terrain sheet (section Terrain), not from this '
                              'rectangle.')
        elif e['kind'] == 'picture' and pics.get(p, 0) > 1:
            need, extra = 0, 'Optional: its parts are listed separately; a whole picture covers them all at once.'
        elif cat in ('terrain', 'river', 'special') or (cat == 'coast' and ('river_mouth' in e['id'] or
                                                                          'pattern' in e['id'])):
            need, extra = 0, 'On the map this comes from the terrain sheet (section Terrain), not from this rectangle.'
        mode = e['transparency']['mode']
        alpha = ALPHA.get(mode, 0)
        key = e['transparency'].get('file_index')
        if mode.startswith('index:'):
            alpha, key = 1, int(mode.split(':')[1])
        # PACK-62: the universal layout: an asset's file in its category's folder at the pack's root
        path = pack_file.get(e['id'], '%s/%s.png' % (cat, safe(e['id'])))
        tsize = e.get('target_size') or [r[2] * 3, r[3] * 3]
        fnum = int(re.sub(r'\D', '', s.get('file', '')) or -1) if s.get('file', '').startswith('civdata') else -1
        items.append({'id': e['id'], 'c': cat, 's': 'assets', 'n': name_of(e), 'd': desc_of(e, extra), 'p': path,
                      'pic': p, 'r': r, 't': rec(pack_file.get(e['id']), tsize), 'sc': e.get('scale'), 'k': need,
                      '_alpha': alpha, '_key': key if key is not None else -1, '_mk': 1, '_mi': 0, '_file': fnum,
                      'ref': 1 if fnum >= 0 else 0})

    # ---- the terrain sheet's cells ----
    sheet = pack.get('terrain', {})
    cell = sheet.get('cell', 128)
    for t in ter['tiles']:
        sc, sr = t['sheet_cell'], t['source_rect']
        items.append({'id': 'terrain/' + t['id'], 'c': 'terrain', 's': 'terrain',
                      'n': 'Terrain sheet: ' + pretty(t['id']),
                      'd': t['description'] + ' Sheet cell: row %d, column %d (16 columns, 15 rows of square cells).'
                           % (sc['row'], sc['col']) + ' Original: picture 200 (civdata4.rsc), rectangle %d, %d, %d x %d.'
                           % (sr['x'], sr['y'], sr['w'], sr['h']),
                      'p': sheet.get('sheet', 'terrain/terrain-sheet.png'), 'pic': 200,
                      'r': [sr['x'], sr['y'], sr['w'], sr['h']], 't': [cell, cell], 'cell': [sc['row'], sc['col']],
                      'k': 1, '_alpha': 0 if t.get('alpha') == 'opaque' else 1, '_key': 29, '_mk': 2,
                      '_mi': sc['row'] * 16 + sc['col'],
                      '_file': 4, 'ref': 1})
    items.append({'id': 'terrain/water-frames', 'c': 'terrain', 's': 'terrain', 'n': 'Terrain sheet: water frames',
                  'd': 'Optional animation: frame sheets of the shores, rivers and inland water (the open sea stays '
                       'still and shows the sheet\'s own cells). See "animated" in the pack format.',
                  'p': 'terrain/water-00.png', 'k': 0, '_mk': 0})

    # ---- fonts ----
    for e in src:
        if e['category'] != 'glyph':
            continue
        s = e['source']
        res = s.get('font_resource')
        items.append({'id': 'glyphs/civfonts/%d' % res, 'c': 'glyph', 's': 'glyphs',
                      'n': 'Font %s %d pt' % (s.get('face', res), s.get('points', 0)),
                      'd': 'civfonts.fon FONT resource %d, %s, %d pixels high (characters %d to '
                           '%d). Manifest face "civfonts/%d".' % (res, s.get('face', ''), s.get('pixel_height', 0),
                                                                   s['glyph_range'][0], s['glyph_range'][1], res),
                      'p': 'glyphs/f%d.png' % res, 'f': 'civfonts/%d' % res, 'k': 1, '_mk': 3, '_mi': res})
    items.append({'id': 'glyphs/system', 'c': 'glyph', 's': 'glyphs', 'n': 'System font',
                  'd': 'The window manager\'s system font (captions, menus, dialogs). '
                       'Manifest face "system".', 'p': 'glyphs/system.png', 'f': 'system', 'k': 1, '_mk': 3,
                  '_mi': -1})
    items.append({'id': 'glyphs/chrome', 'c': 'glyph', 's': 'glyphs', 'n': 'System 7 chrome font',
                  'd': 'Only the Simulated System 7 windows use it. Manifest face "chrome".',
                  'p': 'glyphs/chrome.png', 'f': 'chrome', 'k': 0, '_mk': 3, '_mi': -2})

    # ---- materials ----
    for e in src:
        if e['category'] != 'material':
            continue
        s = e['source']
        idx = s['system_index']
        pf = [m['file'] for m in pack.get('materials', []) if m.get('index') == idx]
        items.append({'id': 'materials/%d' % idx, 'c': 'material', 's': 'materials',
                      'n': 'Material %d: %s' % (idx, pretty(e['id'].split('/')[-1])),
                      'd': 'The panel %s colour, palette index %d. A seamless, tileable '
                           'texture.' % ('fill' if e['id'].endswith('fill') else 'border', idx),
                      'p': pf[0] if pf else 'material/%d.png' % idx, 'f': idx, 'rgb': s.get('rgb'),
                      't': rec(pf[0] if pf else None, [512, 512]), 'k': 1, '_mk': 4, '_mi': idx})

    # ---- chrome ----
    pchrome = {c['element']: c['file'] for c in pack.get('chrome', [])}
    for i, el in enumerate(CHROME):
        # MODERN-58: the game creates no check boxes or radio buttons (platform/w16/user_ctl.c: only push and
        # owner-drawn buttons exist), so nothing draws these two
        unused = el in ('checkbox', 'radio')
        items.append({'id': 'chrome/' + el, 'c': 'chrome', 's': 'chrome', 'n': 'Chrome: ' + el,
                      'd': 'Element "%s", drawn as a nine-slice image (slice: left, top, right, '
                           'bottom).' % el + (' The Windows game creates no %s, so nothing draws it (listed for '
                                              'completeness).' % ('check boxes' if el == 'checkbox' else
                                                                  'radio buttons') if unused else ''),
                      'p': pchrome.get(el, 'chrome/%s.png' % el), 'f': el, 't': rec(pchrome.get(el), None),
                      'k': 0 if unused else 1, '_mk': 5, '_mi': i + 1})

    # ---- cursors and the icon ----
    pcur = {c['cursor']: c['file'] for c in pack.get('cursors', [])}
    for e in src:
        if e['category'] != 'cursor':
            continue
        g = e['source']['group_cursor']
        name = 'civ.exe/GROUP_CURSOR/%d' % g
        items.append({'id': 'cursors/%d' % g, 'c': 'cursor', 's': 'cursors', 'n': 'Cursor %d' % g,
                      'd': str(e.get('notes', '')).rstrip('.') + '. Manifest cursor "%s"; '
                           'give its hotspot in image pixels.' % name,
                      'p': pcur.get(name, 'cursors/%d.png' % g), 'f': name, 't': rec(pcur.get(name), [256, 256]),
                      'k': 1, '_mk': 0})
    for idc, nm in ((32512, 'the arrow'), (32514, 'the hourglass')):
        name = 'IDC/%d' % idc
        items.append({'id': 'cursors/IDC%d' % idc, 'c': 'cursor', 's': 'cursors', 'n': 'Windows cursor: ' + nm,
                      'd': 'The window manager\'s %s. Manifest cursor "%s".' % (nm, name),
                      'p': pcur.get(name, 'cursors/IDC%d.png' % idc), 'f': name, 't': rec(pcur.get(name), [256, 256]),
                      'k': 1, '_mk': 0})
    pexe = [x['file'] for x in pack.get('exe', [])]
    items.append({'id': 'exe/icon/128', 'c': 'exe', 's': 'exe', 'n': 'Program icon',
                  'd': 'Manifest resource "civ.exe/GROUP_ICON/128".',
                  'p': pexe[0] if pexe else 'exe/icon-128.png', 'f': 'civ.exe/GROUP_ICON/128',
                  't': rec(pexe[0] if pexe else None, [256, 256]), 'k': 1, '_mk': 0})

    # ---- Modern's own screens and the game style ----
    proles = {r['role']: r['file'] for r in pack.get('startup', {}).get('images', [])}
    pfonts = {f['px']: f['file'] for f in pack.get('startup', {}).get('fonts', [])}
    for role, d in STARTUP:
        items.append({'id': 'startup/' + role, 'c': 'startup', 's': 'startup', 'n': 'Startup: ' + pretty(role),
                      'd': d + ' Manifest startup role "%s".' % role,
                      'p': proles.get(role, 'startup/%s.png' % role), 'f': role, 't': rec(proles.get(role), None),
                      'k': 1, '_mk': 0})
    for px, d in STARTUP_FONTS:
        items.append({'id': 'startup/font/%d' % px, 'c': 'startup', 's': 'startup', 'n': 'Startup font %d px' % px,
                      'd': 'The %d-pixel atlas of %s (a PNG and its cells JSON).' % (px, d),
                      'p': pfonts.get(px, 'startup/fonts/%d.png' % px), 'f': px, 'k': 1, '_mk': 0})
    for role, d in STYLE + [('style/ring', 'The active unit\'s ring (not drawn yet).')]:
        items.append({'id': role, 'c': 'style', 's': 'startup', 'n': 'Style: ' + pretty(role[6:]),
                      'd': d + ' Manifest startup role "%s".' % role,
                      'p': proles.get(role, '%s.png' % role), 'f': role, 't': rec(proles.get(role), None),
                      'k': 0 if role in STYLE_OPTIONAL else 1, '_mk': 0})
    for px, d in STYLE_FONTS:
        items.append({'id': 'style/font/%d' % px, 'c': 'style', 's': 'startup', 'n': 'Style font %d' % px,
                      'd': 'The atlas of %s (startup fonts entry px %d).' % (d, px),
                      'p': pfonts.get(px, 'startup/fonts/%d.png' % px), 'f': px, 'k': 1, '_mk': 0})

    ids = [it['id'] for it in items]
    assert len(ids) == len(set(ids)), 'duplicate ids'
    cats = {k: [v[0], v[1]] for k, v in CATS.items()}
    public = [{k: v for k, v in it.items() if not k.startswith('_') and v is not None} for it in items]
    catalog = json.dumps({'format': 'civ64-modern-kit', 'version': 1, 'cats': cats, 'items': public},
                         ensure_ascii=True, separators=(',', ':'))
    html = open(TEMPLATE, encoding='utf-8').read()
    assert '/*PKIT_CATALOG*/' in html
    head, tail = html.split('/*PKIT_CATALOG*/', 1)

    def cstr_pieces(text, width=1200):
        out = []
        b = text.encode('utf-8')
        i = 0
        while i < len(b):
            chunk = b[i:i + width]
            # never cut a UTF-8 sequence
            while chunk and (chunk[-1] & 0xC0) == 0x80:
                chunk = chunk[:-1]
            if chunk and chunk[-1] >= 0xC0:
                chunk = chunk[:-1]
            i += len(chunk)
            s = ''
            for c in chunk:
                if c == 0x22:
                    s += '\\"'
                elif c == 0x5C:
                    s += '\\\\'
                elif c == 0x0A:
                    s += '\\n'
                elif c == 0x0D:
                    s += '\\r'
                elif c == 0x09:
                    s += '\\t'
                elif c == 0x3F:
                    s += '\\?'                   # no trigraphs
                elif 0x20 <= c < 0x7F:
                    s += chr(c)
                else:
                    s += '\\%03o' % c
            out.append('    "%s",' % s)
        return out

    lines = ['/* pkit_catalog.inc - generated by gen/modern/make_kit_catalog.py (MODERN-57); do not edit.',
             ' * %d items; no pixel of the original game (names, descriptions, rectangles and sizes only). */' %
             len(items), '',
             '/* the items civ64 cuts reference pictures for and finds on the screen, in the catalog\'s order */',
             'static const PkitItem g_pkit_items[] = {']
    for it in items:
        r = it.get('r') or [0, 0, 0, 0]
        lines.append('    {"%s", %d, %d, %d, %d, %d, %d, %d, %d, %d, %d},' % (
            safe(it['id']), it.get('pic', -1) if it.get('pic') is not None else -1, r[0], r[1], r[2], r[3],
            it.get('_alpha', 0), it.get('_key', -1), it.get('_mk', 0), it.get('_mi', 0),
            it.get('_file', -1) if it.get('ref') else -1))
    lines.append('};')
    lines.append('#define PKIT_ITEMS ((int)(sizeof g_pkit_items / sizeof g_pkit_items[0]))')
    lines.append('')
    lines.append('/* the page before the catalog, the catalog\'s JSON, the page after it (UTF-8 pieces, NULL-ended) */')
    for nm, text in (('g_pkit_head', head), ('g_pkit_catalog', catalog), ('g_pkit_tail', tail)):
        lines.append('static const char *const %s[] = {' % nm)
        lines += cstr_pieces(text)
        lines.append('    NULL};')
    text = '\n'.join(lines) + '\n'
    old = open(OUT, encoding='utf-8').read() if os.path.exists(OUT) else None
    if '--check' in sys.argv:
        sys.exit(0 if old == text else 1)
    if old != text:
        with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    need = sum(1 for it in items if it['k'])
    print('items %d (needed %d), catalog %d bytes, page %d bytes -> %s' % (len(items), need, len(catalog),
                                                                          len(html), OUT))


if __name__ == '__main__':
    main()
