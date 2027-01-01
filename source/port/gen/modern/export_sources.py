"""export_sources.py: the authoritative source export and asset manifest of the Modern art pack (MODERN-05).

docs/graphics-mods-modern-custom-plan-20261102.md (D3..D6, MODERN-05, section 3).  Reads the ORIGINAL Windows
files (civdata0..4.rsc, civfonts.fon and, when present, civ.exe) from a folder and writes, under an output folder:

  pictures/picN.png            every CvPc picture but 137 (EARTH map data), RGBA in its own palette
  pictures/indexed/picN.png    the same, palette-indexed (the file's own colour table)
  shapes/<id>.png              every shape and cell cut from a picture, RGBA with alpha from its transparency rule
  masks/key/<id>.png           civ-colour key mask (white = row-399 keys 1 and 2; picture 200 shapes)
  masks/keyclass/<id>.png      the same split: red = light key (key 1), green = dark key (key 2)
  masks/cycle/<id>.png         palette-cycling mask (white = file colours 0x40..0x47 of picture 200)
  fonts/fontN.png, .json       glyph atlases of civfonts.fon and their glyph tables
  cursors/cursorN.png          MODERN-14: civ.exe's cursors (groups 128..143), RGBA from their AND masks
  exe/iconN.png                MODERN-14: civ.exe's icon (group 128)
  contact/*.png                labelled contact sheets per category (magenta = transparent), coverage maps
  manifest.json                one entry per asset (geometry, masks, frames, scale, target size, sha256, coverage)
  batch-plan.json              proposed Codex batches (<= 10 assets, one category each), codex_batch.py specs
  CENSUS.md                    counts, coverage, groups, risks and the batch plan

The output is derived from copyrighted original data: it stays local (git-ignored) and is never published.

Usage (the project's Python 3.12 with Pillow):
  python gen/modern/export_sources.py <windows-folder> <output-folder>
      [--terrain-v2 DIR] [--terrain-defs JSON] [--terrain-tiles DIR] [--modern-retry DIR]
  python gen/modern/export_sources.py <windows-folder> <output-folder> --exe-only
      (MODERN-14: only civ.exe's cursors and icon, merged into the output folder's manifest.json)
"""
import argparse
import collections
import hashlib
import io
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import civsrc            # noqa: E402
import geometry         # noqa: E402

REPO = 'C:/civ64-work'
CYCLE = range(0x40, 0x48)          # CyclePaletteColors 1208:22B7 rotates god entries 64..71 (picture 200, base 0)
MAGENTA = (255, 0, 255, 255)
SCHEMA = 'civ64-modern/source-manifest/v1'

SCALE_POLICY = {
    '4': 'map-layer art: every picture-200 shape (32x32 map squares and the small sprites and icons drawn with '
         'them) and the nuclear explosion frames drawn on the map; 4x matches terrain-v2 (128 px per square)',
    '3': 'dialog and screen art: the 512x320 screens (city view, palace, courts, leaders, Civilopedia, endings, intro, '
         'Birth, setup) become 1536x960, about 1600 px wide at most; every asset of one screen shares 3x so its '
         'texel density is uniform; wide sheets (939-px courts, 1024-px panorama, 645-px conqueror) only show a '
         '512-px window, so 3x keeps that window at 1536',
}

# Categories in the batch order of the plan (gameplay map art, city screen, palace, advisors/leaders, Civilopedia,
# end-game, then screens).  terrain/coast/river are covered by terrain-v2 (MODERN-06 adds the water frames).
CATEGORY_ORDER = ['terrain', 'coast', 'river', 'unit', 'city', 'improvement', 'road', 'rail', 'special', 'fog',
                  'effect', 'explosion', 'icon', 'frame', 'tile', 'mini-palace', 'material',
                  'city-view', 'city-anim', 'palace', 'advisor', 'leader', 'pedia', 'discovery', 'menuz',
                  'ending', 'spaceship', 'about', 'screen', 'glyph', 'sheet', 'cursor', 'exe']

# Visual review of the contact sheets (2026-11-02): pictures that carry lettering or numerals that a Modern
# repaint must keep or leave out deliberately.
TEXT_BEARING = {
    136: 'the CIVILIZATION title logo (lettering is the asset)',
    5006: "the last About picture carries the \"Sid Meier's CIVILIZATION\" logo beside the globe",
    5600: 'the Hall of Fame frame carries "CIVILIZATION HALL OF FAME" engraved in its bottom rail',
}

# Review of the coverage maps (contact/coverage/picN.png): what the uncut regions are.
UNCUT_NOTES = [
    'pic200 (1057..1152, 352..383): two large river/lake confluence pieces right of the river mouths; no cut, '
    'never drawn by the Windows game (not in the pack).',
    'pic200 (307, 52, 11x11): a fourth dark "deficit" icon (a coin) beside `icon/cityyield7/0..2`; the cut loop stops '
    'at 3 (g_cityIconShapes[0..2]), so it is never drawn.',
    'pic200 (417..454, 225..256): the city-walls frame art reaches one pixel beyond the 30x30 cut of g_mapSprites[29]; '
    'the game clips it, the manifest keeps the cut.',
    'pic3340..3346 slot 10 (x 256.., third row): leftover art outside the 10 cut frames (pic3344 holds the handwritten '
    'word "invaders"); never drawn.',
    'pic4459..4469: the one-pixel columns style+84 and style+124 lie between the exclusive piece rectangles of '
    'LoadPalaceSectionSprites; never drawn.',
    'pic400..406: one- to three-pixel columns at x 615, 722, 828, 934 fall between the ExtractScaledTile attendant '
    'rectangles (x*133/100 truncation).',
    'pic500..513: row 0 and the rows between face cells (cell row + 71..80) are separators; pic503 (317..351, 99..106) '
    'and the 237..240 columns are body art clipped by the ExtractScaledTile body rectangle (240, 107, 185, 213).',
    'pic3337/3339 and pic1119..1141: single rows or columns just outside the exclusive cut rectangles.',
    'Geometry not read from code here (inventory 11.8): the quiz TileExtract rectangle (AskCivilizationQuizQuestion '
    '1178:0022) is assumed to be the Civilopedia advance cell; ShowConqueredCivLeader uses the body rectangle (read at '
    '1180:1871). Transparency marked "inferred" in the manifest (pose frames, mini palace, icons, frames, spaceship '
    'parts) is to be confirmed by the MODERN-02 draw probes.',
]

# modern-retry (native-c reconstruction, EV-196 accepted there): which Windows source each image corresponds to.
# 'region' is the Windows picture rectangle the image depicts.  Alignment is measured below, not assumed.
MODERN_RETRY = [
    ('birth-01.png', 128, (512, 0, 512, 320), 'Birth picture 1 (picture 128 right half, Birth item 0 x offset 512)'),
    ('birth-02.png', 129, (0, 0, 512, 320), 'Birth picture 2'),
    ('birth-03.png', 130, (0, 0, 512, 320), 'Birth picture 3'),
    ('birth-04.png', 131, (0, 0, 512, 320), 'Birth picture 4'),
    ('birth-05.png', 132, (0, 0, 512, 320), 'Birth picture 5'),
    ('birth-06.png', 133, (0, 0, 512, 320), 'Birth picture 6'),
    ('birth-07.png', 134, (0, 0, 512, 320), 'Birth picture 7'),
    ('birth-08.png', 135, (0, 0, 512, 320), 'Birth picture 8'),
    ('difficulty-reference.png', 141, (0, 0, 512, 320), 'setup (difficulty) background'),
    ('title-alpha.png', 136, None, 'title logo (composed at (5,20) on the 512x320 screen)'),
    ('panorama-right.png', 128, (512, 0, 512, 320), 'intro panorama, right end (credit frame)'),
    ('intro-panorama-v1.png', 128, (0, 0, 1024, 320), 'whole intro panorama (made from the DOS BIRTH0+BIRTH1 band)'),
]
MODERN_RETRY_SCREEN_ONLY = {
    'credits-background.png': 'DOS designer-credit frame; no Windows picture (intro credits draw over picture 128)',
    'panorama-center.png': 'DOS primordial-nebula frame; no Windows picture of its own',
    'menu-background.png': 'DOS main-menu backdrop; the Windows title menu has no background picture',
    'briefing-frame.png': 'DOS briefing frame; Windows draws the briefing as a dialog (no picture)',
    'portraits.png': 'tribe portrait atlas of the Modern setup; candidate reference for leaders 500..513 only',
}


def sha_bytes(b):
    return hashlib.sha256(b).hexdigest()


def sha_file(p):
    with open(p, 'rb') as f:
        return sha_bytes(f.read())


def save_png(img, path):
    """deterministic PNG; returns its sha256"""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    buf = io.BytesIO()
    img.save(buf, format='PNG', optimize=False, compress_level=9)
    data = buf.getvalue()
    with open(path, 'wb') as f:
        f.write(data)
    return sha_bytes(data)


class Pic:
    def __init__(self, pid, fname, p):
        self.id, self.file, self.w, self.h = pid, fname, p.w, p.h
        self.palette, self.pixels, self.ncolors = p.palette, p.pixels, len(p.palette)
        flat = bytearray()
        for c in p.palette:
            flat += bytes(c)
        flat += bytes(768 - len(flat))
        self.flatpal = bytes(flat)

    def indexed(self, rect=None):
        im = Image.frombytes('P', (self.w, self.h), self.pixels)
        im.putpalette(self.flatpal)
        if rect:
            x, y, w, h = rect
            im = im.crop((x, y, x + w, y + h))
        return im

    def idx(self, rect):
        x, y, w, h = rect
        return [self.pixels[(y + r) * self.w + x:(y + r) * self.w + x + w] for r in range(h)]


def rgba_from(pic, rect, transparent):
    """RGBA of rect; `transparent` a set of file indices that become alpha 0 (RGB 0)"""
    rows = pic.idx(rect)
    out = bytearray()
    for row in rows:
        for v in row:
            if v in transparent:
                out += b'\0\0\0\0'
            else:
                out += bytes(pic.palette[v]) + b'\xff'
    return Image.frombytes('RGBA', (rect[2], rect[3]), bytes(out))


def mask_from(pic, rect, values):
    rows = pic.idx(rect)
    out = bytearray(255 if v in values else 0 for row in rows for v in row)
    return Image.frombytes('L', (rect[2], rect[3]), bytes(out)), sum(1 for b in out if b)


def resolve_alpha(pic, a, key0):
    """(transparent index set, effective mode, key index) for an asset's transparency rule"""
    mode = a['alpha']
    rows = pic.idx(a['rect'])
    if mode == 'auto':
        if pic.id == 200:
            present = any(key0 in row for row in rows)
            mode = 'key0' if present else 'opaque'
        else:
            tl = rows[0][0]
            corners = {rows[0][0], rows[0][-1], rows[-1][0], rows[-1][-1]}
            mode = 'topleft' if corners == {tl} else 'opaque'
        a['alpha_evidence'] = (a.get('alpha_evidence') or 'inferred') + '; auto: ' + mode
    if mode == 'opaque':
        return set(), mode, None
    if mode == 'key0':
        return {key0}, mode, key0
    if mode == 'topleft':
        return {rows[0][0]}, mode, rows[0][0]
    if mode == 'picture_topleft':
        return {pic.pixels[0]}, mode, pic.pixels[0]
    if mode.startswith('index:'):
        k = int(mode[6:])
        return {k}, mode, k
    raise ValueError(mode)


def font_atlas(font):
    cw = max(g[0] for g in font.glyphs.values()) + 2
    ch = font.height + 2
    codes = sorted(font.glyphs)
    cols = 16
    rows = (len(codes) + cols - 1) // cols
    im = Image.new('RGBA', (cols * cw, rows * ch), (0, 0, 0, 0))
    px = im.load()
    table = []
    for n, c in enumerate(codes):
        gw, bits = font.glyphs[c]
        ox, oy = (n % cols) * cw + 1, (n // cols) * ch + 1
        for y in range(font.height):
            for x in range(gw):
                if bits[y] >> (gw - 1 - x) & 1:
                    px[ox + x, oy + y] = (255, 255, 255, 255)
        table.append({'code': c, 'width': gw, 'x': ox, 'y': oy})
    return im, table, (cw, ch)


# ---- contact sheets --------------------------------------------------------------------------------------

def _zoom(w, h):
    m = max(w, h)
    if m <= 20:
        return 4
    if m <= 40:
        return 3
    if m <= 100:
        return 2
    if m <= 300:
        return 1
    return 0.5


def contact_sheets(entries, images, outdir, title):
    """flow layout pages of labelled cells; transparent = magenta"""
    font = ImageFont.load_default()
    cells = []
    for e in entries:
        im = images[e['id']]
        z = _zoom(*im.size)
        w, h = max(1, int(im.size[0] * z)), max(1, int(im.size[1] * z))
        im2 = im.resize((w, h), Image.NEAREST if z >= 1 else Image.BOX)
        bg = Image.new('RGBA', im2.size, MAGENTA)
        bg.alpha_composite(im2)
        label = e['id'].split('/', 1)[1] if '/' in e['id'] else e['id']
        if not e['id'].startswith('pic200'):
            label = e['id']
        cells.append((bg.convert('RGB'), label, '%dx%d x%s' % (im.size[0], im.size[1], z)))
    pages = []
    maxw, pad, lab = 1800, 6, 24
    x = y = rowh = 0
    page = []
    for im, label, info in cells:
        cw = max(im.size[0], 96)
        if x + cw + pad > maxw and x > 0:
            x, y, rowh = 0, y + rowh + lab + pad, 0
        if y > 3600 and x == 0 and page:
            pages.append(page)
            page, y = [], 0
        page.append((x, y, im, label, info))
        x += cw + pad
        rowh = max(rowh, im.size[1])
    if page:
        pages.append(page)
    files = []
    for n, page in enumerate(pages):
        W = max(px + max(im.size[0], 96) for px, py, im, l, i in page) + pad
        H = max(py + im.size[1] + lab for px, py, im, l, i in page) + pad + 20
        sheet = Image.new('RGB', (W, H), (48, 48, 48))
        d = ImageDraw.Draw(sheet)
        d.text((pad, 2), '%s  (page %d/%d; source size and zoom under each cell; magenta = transparent)' % (
            title, n + 1, len(pages)), fill=(255, 255, 0), font=font)
        for px, py, im, label, info in page:
            sheet.paste(im, (px + pad, py + 20))
            txt = label if len(label) <= 30 else label[:13] + '..' + label[-15:]
            d.text((px + pad, py + 20 + im.size[1] + 1), txt, fill=(255, 255, 255), font=font)
            d.text((px + pad, py + 20 + im.size[1] + 11), info, fill=(160, 160, 160), font=font)
        name = '%s%s.png' % (title, '' if len(pages) == 1 else '-%d' % (n + 1))
        sheet.save(os.path.join(outdir, name))
        files.append(name)
    return files


# ---- civ.exe's cursors and icon (MODERN-14) --------------------------------------------------------------

CURSOR_USE = {
    128: 'hand (no SetGameCursor caller found)',
    129: 'torch: the game\'s pointer (SetGameCursor 0x81, 28 callers; the menu areas\' torch of extension CUR1)',
    130: 'crosshair (SetGameCursor 0x82)',
    131: 'globe (SetGameCursor 0x83)',
    132: 'hour glass: the game\'s wait cursor (SetGameCursor 0x84, 32 callers)',
    133: 'GO with an arrow: goto (SetCursorAndMarkChanged 0x85)',
    134: 'question mark (SetGameCursor 0x86)',
}
DIRECTIONS = ['none (an arrow to a box)', 'north', 'north-east', 'east', 'south-east', 'south', 'south-west', 'west',
              'north-west']


def export_exe(exe, out):
    """civ.exe's cursors (every RT_GROUP_CURSOR, 128..143) under cursors/ and its icon under exe/: manifest
    entries and their images; nothing derived is drawn here (gen/modern/make_cursors.py draws the Modern art)"""
    res = civsrc.read_ne(exe)
    entries, images = [], {}
    for gid, ents in sorted(civsrc.read_groups(res, civsrc.RT_GROUP_CURSOR).items()):
        rid = ents[0][-1]             # every group has one 32 x 32 entry (user_cursor.c load_module_cursor takes it)
        dib = civsrc.decode_dib(res[(civsrc.RT_CURSOR, rid)], True)
        im = Image.new('RGBA', (dib.w, dib.h))
        im.putdata([p for row in dib.rgba for p in row])
        f_png = 'cursors/cursor%d.png' % gid
        use = CURSOR_USE.get(gid) or 'direction arrow %s (SetCursorAndMarkChanged 0x87 + g_mouseDirectionKey %d)' % (
            DIRECTIONS[gid - 135], gid - 135)
        e = {
            'id': 'cursor/%d' % gid, 'category': 'cursor', 'kind': 'cursor', 'role': 'cursor', 'subkind': None,
            'source': {'file': 'civ.exe', 'group_cursor': gid, 'cursor_resource': rid, 'hotspot': list(dib.hot),
                       'bpp': dib.bpp, 'inverted_pixels': len(dib.inverted)},
            'size': [dib.w, dib.h], 'transparency': {'mode': 'AND mask', 'evidence': 'RT_CURSOR'},
            'files': {'png': f_png}, 'has_key_mask': False, 'has_cycle_mask': False, 'frame_group': None,
            'scale': 8, 'target_size': [dib.w * 8, dib.h * 8], 'sha256': save_png(im, os.path.join(out, f_png)),
            'codex': 'no: drawn in code (gen/modern/make_cursors.py)', 'pack_name': 'civ.exe/GROUP_CURSOR/%d' % gid,
            'notes': use + '; LoadCursor 1098:09CD, SetCursor 1098:0A01',
        }
        entries.append(e)
        images[e['id']] = im
    for gid, ents in sorted(civsrc.read_groups(res, civsrc.RT_GROUP_ICON).items()):
        rid = ents[0][-1]
        dib = civsrc.decode_dib(res[(civsrc.RT_ICON, rid)], False)
        im = Image.new('RGBA', (dib.w, dib.h))
        im.putdata([p for row in dib.rgba for p in row])
        f_png = 'exe/icon%d.png' % gid
        e = {
            'id': 'exe/icon/%d' % gid, 'category': 'exe', 'kind': 'icon', 'role': 'icon', 'subkind': None,
            'source': {'file': 'civ.exe', 'group_icon': gid, 'icon_resource': rid, 'bpp': dib.bpp,
                       'inverted_pixels': len(dib.inverted)},
            'size': [dib.w, dib.h], 'transparency': {'mode': 'AND mask', 'evidence': 'RT_ICON'},
            'files': {'png': f_png}, 'has_key_mask': False, 'has_cycle_mask': False, 'frame_group': None,
            'scale': 8, 'target_size': [dib.w * 8, dib.h * 8], 'sha256': save_png(im, os.path.join(out, f_png)),
            'codex': 'no: drawn in code (gen/modern/make_cursors.py)', 'pack_name': 'civ.exe/GROUP_ICON/%d' % gid,
            'notes': 'the class icon: a minimised window\'s icon (user_wnd.c draw_icon, the ICON chrome element)',
        }
        entries.append(e)
        images[e['id']] = im
    return entries, images


def merge_exe(windows, out):
    """--exe-only: civ.exe's entries into an existing manifest.json, replacing its cursor/ and exe/ entries"""
    path = os.path.join(out, 'manifest.json')
    with open(path, encoding='utf-8') as f:
        doc = json.load(f)
    exe = os.path.join(windows, 'civ.exe')
    entries, images = export_exe(exe, out)
    doc['assets'] = [e for e in doc['assets'] if e['category'] not in ('cursor', 'exe')] + entries
    doc['asset_count'] = len(doc['assets'])
    doc['inputs']['civ.exe'] = sha_file(exe)
    for cat in ('cursor', 'exe'):
        doc['contact_sheets'][cat] = contact_sheets([e for e in entries if e['category'] == cat], images,
                                                    os.path.join(out, 'contact'), cat)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(doc, f, indent=1)
    print('civ.exe: %d cursors, %d icons -> %s (%d assets)' % (
        sum(1 for e in entries if e['kind'] == 'cursor'), sum(1 for e in entries if e['kind'] == 'icon'), out,
        doc['asset_count']))


# ---- alignment of modern-retry images --------------------------------------------------------------------

def _gray(im, size):
    g = im.convert('L').resize(size, Image.BOX)
    return list(g.getdata())


def ncc(a, b):
    n = len(a)
    ma, mb = sum(a) / n, sum(b) / n
    va = sum((x - ma) ** 2 for x in a) ** 0.5
    vb = sum((y - mb) ** 2 for y in b) ** 0.5
    if va == 0 or vb == 0:
        return 0.0
    return sum((x - ma) * (y - mb) for x, y in zip(a, b)) / (va * vb)


def align(ref_img, mod_img):
    """best normalized cross-correlation of 96x60 grey thumbnails over shifts of +-6 thumb pixels"""
    W, H = 96, 60
    big = (W + 12, H + 12)
    r = ref_img.convert('L').resize((W, H), Image.BOX)
    m = mod_img.convert('L').resize((W, H), Image.BOX)
    rp = Image.new('L', big, 0)
    rp.paste(r, (6, 6))
    best = (-2, 0, 0)
    mv = list(m.tobytes())
    for dy in range(-6, 7):
        for dx in range(-6, 7):
            win = list(rp.crop((6 + dx, 6 + dy, 6 + dx + W, 6 + dy + H)).tobytes())
            c = ncc(win, mv)
            if c > best[0]:
                best = (c, dx, dy)
    c0 = ncc(list(r.tobytes()), mv)
    return round(c0, 3), round(best[0], 3), best[1], best[2]


def regions(unc, w, gap=3, minpx=4):
    """connected groups of uncut pixels (8-connected, bridged over gaps of up to `gap` pixels): [x, y, w, h, n]"""
    left = set(unc)
    out = []
    while left:
        seed = left.pop()
        stack, comp = [seed], [seed]
        while stack:
            i = stack.pop()
            x, y = i % w, i // w
            for dy in range(-gap, gap + 1):
                for dx in range(-gap, gap + 1):
                    j = (y + dy) * w + x + dx
                    if j in left and 0 <= x + dx < w:
                        left.discard(j)
                        stack.append(j)
                        comp.append(j)
        if len(comp) >= minpx:
            xs = [i % w for i in comp]
            ys = [i // w for i in comp]
            out.append([min(xs), min(ys), max(xs) - min(xs) + 1, max(ys) - min(ys) + 1, len(comp)])
    out.sort(key=lambda r: -r[4])
    return out


# ---- main ------------------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('windows')
    ap.add_argument('out')
    ap.add_argument('--terrain-v2', default=REPO + '/assets/refine-request/returned/terrain-v2')
    ap.add_argument('--terrain-defs', default=REPO + '/assets/refine-request/terrain-definitions.json')
    ap.add_argument('--terrain-tiles', default=REPO + '/assets/refine-request/source/tiles')
    ap.add_argument('--modern-retry', default=REPO + '/assets/modern-retry')
    ap.add_argument('--exe-only', action='store_true',
                    help='MODERN-14: only civ.exe\'s cursors and icon, merged into the existing manifest.json')
    args = ap.parse_args()
    out = os.path.abspath(args.out)
    for forbidden in ('original', '_references'):
        f = os.path.abspath(os.path.join(REPO, forbidden))
        if os.path.normcase(out).startswith(os.path.normcase(f)):
            sys.exit('refusing to write under ' + f)
    os.makedirs(out, exist_ok=True)
    if args.exe_only:
        merge_exe(args.windows, out)
        return

    # inputs
    inputs = {}
    pics = {}
    for k in range(5):
        fn = 'civdata%d.rsc' % k
        p = os.path.join(args.windows, fn)
        inputs[fn] = sha_file(p)
        for (t, rid), payload in civsrc.read_rsc(p).items():
            if t == 'CvPc':
                pics[rid] = (fn, payload)
    inputs['civfonts.fon'] = sha_file(os.path.join(args.windows, 'civfonts.fon'))
    decoded = {}
    for pid, (fn, payload) in sorted(pics.items()):
        if pid == 137:
            continue
        decoded[pid] = Pic(pid, fn, civsrc.decode_cvpc(payload))
    sizes = {pid: (p.w, p.h) for pid, p in decoded.items()}
    p200 = decoded[200]
    keys = list(p200.pixels[399 * p200.w:399 * p200.w + 21])
    key0, key_light, key_dark = keys[0], keys[1], keys[2]

    manifest = []
    images = {}

    def rel(*parts):
        return '/'.join(parts)

    # pictures
    for pid, pic in sorted(decoded.items()):
        cat, role, tmode, note = geometry.picture_info(pid)
        a = dict(id='pic%d/picture' % pid, category=cat, picture=pid, rect=(0, 0, pic.w, pic.h), alpha=tmode,
                 alpha_evidence='inferred' if tmode == 'opaque' else
                 'code: OpenPalaceView garden key 0xEB (system) = file index 0xEB - 0x48 - 10', role=role)
        transparent, mode, kidx = resolve_alpha(pic, a, key0)
        rgba = rgba_from(pic, a['rect'], transparent)
        f_png = rel('pictures', 'pic%d.png' % pid)
        f_idx = rel('pictures', 'indexed', 'pic%d.png' % pid)
        h_png = save_png(rgba, os.path.join(out, f_png))
        save_png(pic.indexed(), os.path.join(out, f_idx))
        scale = 4 if pid in (200, 144) else 3
        e = {
            'id': a['id'], 'category': cat, 'kind': 'picture', 'role': role, 'subkind': None,
            'source': {'picture': pid, 'file': pic.file, 'rect': [0, 0, pic.w, pic.h], 'colours': pic.ncolors},
            'size': [pic.w, pic.h],
            'transparency': {'mode': mode, 'evidence': a['alpha_evidence'], 'file_index': kidx},
            'files': {'png': f_png, 'indexed': f_idx},
            'has_key_mask': False, 'has_cycle_mask': False, 'frame_group': None,
            'scale': scale, 'target_size': [pic.w * scale, pic.h * scale], 'sha256': h_png,
            'notes': note,
        }
        if 5557 <= pid <= 5566:
            e['frame_group'] = {'group': 'ending/arrival', 'frame': pid - 5557, 'frames': 10}
        if 5000 <= pid <= 5006:
            e['frame_group'] = {'group': 'about/sequence', 'frame': pid - 5000, 'frames': 7}
        if 128 <= pid <= 135:
            e['frame_group'] = {'group': 'birth/sequence', 'frame': pid - 128, 'frames': 8}
        if mode.startswith('index:'):
            e['transparency']['pixels'] = sum(1 for v in pic.pixels if v == kidx)
        if pid == 200:
            m, n = mask_from(pic, a['rect'], set(CYCLE))
            e['files']['cycle_mask'] = rel('masks', 'cycle', 'pic200.png')
            save_png(m, os.path.join(out, e['files']['cycle_mask']))
            m, n2 = mask_from(pic, a['rect'], {key_light, key_dark})
            e['files']['key_mask'] = rel('masks', 'key', 'pic200.png')
            save_png(m, os.path.join(out, e['files']['key_mask']))
            e['has_cycle_mask'] = e['has_key_mask'] = True
            e['colour_keys_row399'] = {
                'key0_transparent': key0, 'key1_civ_light': key_light, 'key2_civ_dark': key_dark,
                'civ_light_dark_pairs': [[keys[3 + 2 * c], keys[4 + 2 * c]] for c in range(8)],
                'panel_fill': keys[19], 'panel_border': keys[20],
                'note': 'file colour indices (system index = file index + 10); pairs interleaved light, dark per civ '
                        '(ExtractGameSpriteShapes 10E8:23A0..24D5)'}
        if pid == 128:
            e['also'] = 'Birth picture 1 uses rect [512, 0, 512, 320]'
        e['codex'] = 'no: sheet (its cut assets carry the art)' if role == 'sheet' else 'needed'
        manifest.append(e)
        images[e['id']] = rgba

    # shapes and cells
    shapes = geometry.sheet200() + geometry.other_shapes(sizes)
    by_rect = {}
    for a in shapes:
        k = (a['picture'], tuple(a['rect']))
        if k in by_rect:
            raise SystemExit('duplicate rectangle %s %s' % (a['id'], by_rect[k]))
        by_rect[k] = a['id']
    for a in shapes:
        pic = decoded[a['picture']]
        x, y, w, h = a['rect']
        if w <= 0 or h <= 0 or x + w > pic.w or y + h > pic.h:
            raise SystemExit('rect outside picture: %s %s %dx%d' % (a['id'], a['rect'], pic.w, pic.h))
        transparent, mode, kidx = resolve_alpha(pic, a, key0)
        rgba = rgba_from(pic, a['rect'], transparent)
        f_png = rel('shapes', a['id'] + '.png')
        h_png = save_png(rgba, os.path.join(out, f_png))
        files = {'png': f_png}
        has_key = has_cyc = False
        ncyc = nkey = 0
        if a['picture'] == 200:
            cm, ncyc = mask_from(pic, a['rect'], set(CYCLE))
            if ncyc:
                has_cyc = True
                files['cycle_mask'] = rel('masks', 'cycle', a['id'] + '.png')
                save_png(cm, os.path.join(out, files['cycle_mask']))
            # only the units are recoloured (InitGameColorTables 10E8:2D46, ReplaceTileColor); elsewhere the key
            # colours are ordinary art colours
            km, nkey = mask_from(pic, a['rect'], {key_light, key_dark}) if a.get('key_mask') else (None, 0)
            if nkey:
                has_key = True
                files['key_mask'] = rel('masks', 'key', a['id'] + '.png')
                save_png(km, os.path.join(out, files['key_mask']))
                rows = pic.idx(a['rect'])
                kc = bytearray()
                for row in rows:
                    for v in row:
                        kc += b'\xff\0\0' if v == key_light else b'\0\xff\0' if v == key_dark else b'\0\0\0'
                files['keyclass'] = rel('masks', 'keyclass', a['id'] + '.png')
                save_png(Image.frombytes('RGB', (w, h), bytes(kc)), os.path.join(out, files['keyclass']))
        opaque = sum(1 for row in pic.idx(a['rect']) for v in row if v not in transparent)
        sc = a.get('scale', 3)
        e = {
            'id': a['id'], 'category': a['category'], 'kind': 'shape' if a['picture'] in (200, 144) else 'cell',
            'role': 'sprite', 'subkind': a.get('subkind'),
            'source': {'picture': a['picture'], 'file': pic.file, 'rect': list(a['rect'])},
            'size': [w, h],
            'transparency': {'mode': mode, 'evidence': a['alpha_evidence'], 'file_index': kidx,
                             'opaque_pixels': opaque},
            'files': files, 'has_key_mask': has_key, 'has_cycle_mask': has_cyc,
            'frame_group': ({'group': a['group'], 'frame': a['frame'], 'frames': a['frames']}
                            if 'group' in a else None),
            'scale': sc, 'target_size': [w * sc, h * sc], 'sha256': h_png,
        }
        for k in ('table', 'cut', 'used', 'notes', 'derived_from', 'terrain', 'adjacency_mask', 'pattern', 'quadrant',
                  'cell', 'cityview_rect', 'pedia_slot'):
            if a.get(k) not in (None, ''):
                if k in ('table', 'cut'):
                    e['source'][k] = a[k]
                else:
                    e[k] = a[k]
        if has_key:
            e['key_pixels'] = nkey
        if has_cyc:
            e['cycle_pixels'] = ncyc
        if a['id'] == 'pic200/icon/city7/7':
            e['aliases'] = ['g_grasslandShieldShape (1420:96AA): T2(153, 41, 7, 7), drawn at (8,8) with key 0 '
                            '(its top-left pixel) by RenderTileFromKey']
        blank = len({v for row in pic.idx(a['rect']) for v in row}) == 1
        if blank:
            e['blank'] = True
        if a.get('used') is False:
            e['codex'] = 'no: never cut or read (%s)' % ('inventory 2.1 / 11.7' if a['picture'] == 200 else
                                                        'LoadCityViewSprites cuts i < 23; Civilopedia slots 0..19')
        elif blank:
            e['codex'] = 'no: blank cell (one colour; this frame is not drawn for this picture)'
        elif a.get('derived_from'):
            e['codex'] = 'derived: crop of ' + a['derived_from']
        else:
            e['codex'] = 'needed'
        manifest.append(e)
        images[e['id']] = rgba

    # glyph sets
    fonts = civsrc.read_fon(os.path.join(args.windows, 'civfonts.fon'))
    for fid, font in sorted(fonts.items()):
        atlas, table, cell = font_atlas(font)
        f_png = rel('fonts', 'font%d.png' % fid)
        f_json = rel('fonts', 'font%d.json' % fid)
        h_png = save_png(atlas, os.path.join(out, f_png))
        with open(os.path.join(out, f_json), 'w', encoding='utf-8', newline='\n') as f:
            json.dump({'font': fid, 'face': font.face, 'points': font.points, 'height': font.height,
                       'ascent': font.ascent, 'first': font.first, 'last': font.last, 'default': font.default,
                       'cell': cell, 'glyphs': table}, f, indent=1)
        manifest.append({
            'id': 'font%d/glyphs' % fid, 'category': 'glyph', 'kind': 'glyph-set', 'role': 'glyphs', 'subkind': None,
            'source': {'file': 'civfonts.fon', 'font_resource': fid, 'face': font.face, 'points': font.points,
                       'pixel_height': font.height, 'ascent': font.ascent, 'glyph_range': [font.first, font.last]},
            'size': list(atlas.size), 'transparency': {'mode': 'glyph bits', 'evidence': 'FNT v2 raster'},
            'files': {'png': f_png, 'glyph_table': f_json, 'glyph_table_sha256': sha_file(os.path.join(out, f_json))},
            'has_key_mask': False, 'has_cycle_mask': False, 'frame_group': None,
            'scale': 3, 'target_size': None, 'sha256': h_png,
            'codex': 'no: rendered from a serif font at these glyph cells (D3)',
            'notes': 'atlas: 16 glyphs per row, white = set bit; glyph positions in the table',
        })
        images['font%d/glyphs' % fid] = atlas

    # materials (palette-indexed fills; provisional until the MODERN-02 provenance census lists every fill)
    for name, k in (('panel_fill', keys[19]), ('panel_border', keys[20])):
        sw = Image.new('RGBA', (32, 32), tuple(p200.palette[k]) + (255,))
        f_png = rel('materials', name + '.png')
        h_png = save_png(sw, os.path.join(out, f_png))
        manifest.append({
            'id': 'material/' + name, 'category': 'material', 'kind': 'material', 'role': 'fill', 'subkind': None,
            'source': {'picture': 200, 'row399_key': 19 if name == 'panel_fill' else 20, 'file_index': k,
                       'system_index': k + 10, 'rgb': list(p200.palette[k])},
            'size': [32, 32], 'transparency': {'mode': 'opaque', 'evidence': 'fill colour'},
            'files': {'png': f_png}, 'has_key_mask': False, 'has_cycle_mask': False, 'frame_group': None,
            'scale': None, 'target_size': [512, 512], 'sha256': h_png,
            'codex': 'needed: seamless tileable texture',
            'notes': 'g_panelFillColor / g_panelBorderColor (graphics.md 2.9); the full material list comes from '
                     'the MODERN-02 provenance census (fills, dialog backgrounds, window chrome)',
        })
        images['material/' + name] = sw

    # civ.exe's cursors and icon (MODERN-14), when the folder holds civ.exe
    exe = os.path.join(args.windows, 'civ.exe')
    if os.path.exists(exe):
        inputs['civ.exe'] = sha_file(exe)
        ex_entries, ex_images = export_exe(exe, out)
        manifest += ex_entries
        images.update(ex_images)

    # coverage: terrain-v2
    by_id = {e['id']: e for e in manifest}
    tv2_map = {}
    tv2 = None
    mpath = os.path.join(args.terrain_v2, 'terrain-manifest.json')
    if os.path.exists(mpath):
        with open(mpath, encoding='utf-8') as f:
            tv2 = json.load(f)
        s = tv2['scale']
        for t in tv2['tiles']:
            sr = t['source_rect_4x']
            tx, ty, tw, th = sr['x'] // s, sr['y'] // s, sr['w'] // s, sr['h'] // s
            off = t['draw_offset_in_cell']
            tfile = os.path.join(args.terrain_v2, t['file'])
            hits = []
            for e in manifest:
                if e['source'].get('picture') != 200 or e['kind'] not in ('shape', 'cell'):
                    continue
                x, y, w, h = e['source']['rect']
                if tx <= x and ty <= y and x + w <= tx + tw and y + h <= ty + th:
                    sub = [off['x'] + (x - tx) * s, off['y'] + (y - ty) * s, w * s, h * s]
                    e['coverage'] = {'pack': 'terrain-v2', 'file': 'assets/refine-request/returned/terrain-v2/' + t['file'],
                                     'tile': t['id'], 'sub_rect': sub, 'scale': s,
                                     'sha256': t['sha256'], 'file_present': os.path.exists(tfile)}
                    e['codex'] = 'covered: terrain-v2'
                    hits.append(e['id'])
            tv2_map[t['id']] = hits
    # coverage: modern-retry
    retry = []
    for fn, pid, region, desc in MODERN_RETRY:
        p = os.path.join(args.modern_retry, fn)
        if not os.path.exists(p):
            continue
        mod = Image.open(p).convert('RGBA')
        pic = decoded[pid]
        if region is None:      # title: compose 136 at (5,20) on a black 512x320 screen
            ref = Image.new('RGBA', (512, 320), (0, 0, 0, 255))
            ref.paste(rgba_from(pic, (0, 0, pic.w, pic.h), set()), (5, 20))
            modc = Image.new('RGBA', mod.size, (0, 0, 0, 255))
            modc.alpha_composite(mod)
            mod_cmp = modc
            region_used = [0, 0, 512, 320]
        else:
            ref = rgba_from(pic, region, set())
            mod_cmp = mod
            region_used = list(region)
        c0, cb, dx, dy = align(ref, mod_cmp)
        scale_x = mod.size[0] / region_used[2]
        scale_y = mod.size[1] / region_used[3]
        rec = {'file': 'assets/modern-retry/' + fn, 'size': list(mod.size), 'sha256': sha_file(p),
               'picture': pid, 'region': region_used, 'depicts': desc,
               'scale': [round(scale_x, 4), round(scale_y, 4)],
               'ncc_unshifted': c0, 'ncc_best': cb, 'best_shift_px': [round(dx * region_used[2] / 96, 1),
                                                                     round(dy * region_used[3] / 60, 1)]}
        rec['registered'] = cb >= 0.6 and abs(dx) <= 1 and abs(dy) <= 1
        retry.append((rec, ref, mod_cmp))
        e = by_id['pic%d/picture' % pid]
        e.setdefault('coverage_modern_retry', []).append(rec)
        if rec['registered'] and region_used == [0, 0, pic.w, pic.h]:
            e['codex'] = 'covered: modern-retry (re-register to 3x in MODERN-11)'
        elif e['codex'] == 'needed':
            e['codex'] = 'needed (modern-retry reference: %s)' % fn
    # modern-retry comparison sheet
    if retry:
        font = ImageFont.load_default()
        rowh = 340
        sheet = Image.new('RGB', (1060, 30 + rowh * len(retry)), (40, 40, 40))
        d = ImageDraw.Draw(sheet)
        d.text((6, 6), 'modern-retry vs Windows source (left: Windows region, right: modern-retry scaled to it)',
               fill=(255, 255, 0), font=font)
        for n, (rec, ref, mod_cmp) in enumerate(retry):
            y = 30 + n * rowh
            rw, rh = ref.size
            z = min(512 / rw, 300 / rh)
            a = ref.resize((int(rw * z), int(rh * z)), Image.BOX).convert('RGB')
            b = mod_cmp.resize((int(rw * z), int(rh * z)), Image.LANCZOS).convert('RGB')
            sheet.paste(a, (6, y + 14))
            sheet.paste(b, (530, y + 14))
            d.text((6, y), '%s  <->  pic%d %s  ncc %.3f (best %.3f at shift %s px)  scale %s  %s' % (
                rec['file'].split('/')[-1], rec['picture'], rec['region'], rec['ncc_unshifted'], rec['ncc_best'],
                rec['best_shift_px'], rec['scale'], 'REGISTERED' if rec['registered'] else 'not registered'),
                fill=(255, 255, 255), font=font)
        os.makedirs(os.path.join(out, 'contact'), exist_ok=True)
        sheet.save(os.path.join(out, 'contact', 'coverage-modern-retry.png'))

    # verify: shapes against the refine-request terrain tiles (export_terrain.py)
    verify = {'terrain_tiles_checked': 0, 'terrain_tiles_equal': 0, 'mismatches': []}
    if os.path.exists(args.terrain_defs) and os.path.isdir(args.terrain_tiles):
        with open(args.terrain_defs, encoding='utf-8') as f:
            defs = json.load(f)
        for t in defs['tiles']:
            sr = t['source_rect']
            tile = Image.open(os.path.join(args.terrain_tiles, t['id'] + '.png')).convert('RGBA')
            dx, dy = t['draw_offset_in_cell']['x'], t['draw_offset_in_cell']['y']
            ref = tile.crop((dx, dy, dx + sr['w'], dy + sr['h']))
            # reassemble the same rectangle from the exported shapes that lie inside it
            canvas = Image.new('RGBA', (sr['w'], sr['h']), (0, 0, 0, 0))
            n = 0
            for e in manifest:
                if e['source'].get('picture') != 200 or e['kind'] not in ('shape', 'cell'):
                    continue
                x, y, w, h = e['source']['rect']
                if sr['x'] <= x and sr['y'] <= y and x + w <= sr['x'] + sr['w'] and y + h <= sr['y'] + sr['h']:
                    canvas.alpha_composite(images[e['id']], (x - sr['x'], y - sr['y']))
                    n += 1
            verify['terrain_tiles_checked'] += 1
            if n and canvas.tobytes() == ref.tobytes():
                verify['terrain_tiles_equal'] += 1
            else:
                verify['mismatches'].append({'tile': t['id'], 'shapes_inside': n})

    # sheet coverage: pixels outside every cut rectangle
    sheet_cov = {}
    rects_by_pic = collections.defaultdict(list)
    for e in manifest:
        if e['kind'] in ('shape', 'cell'):
            rects_by_pic[e['source']['picture']].append(e['source']['rect'])
    os.makedirs(os.path.join(out, 'contact', 'coverage'), exist_ok=True)
    for pid, pic in sorted(decoded.items()):
        info = geometry.picture_info(pid)
        if info[1] != 'sheet':
            continue
        covered = bytearray(pic.w * pic.h)
        for x, y, w, h in rects_by_pic[pid]:
            for r in range(y, y + h):
                covered[r * pic.w + x:r * pic.w + x + w] = b'\x01' * w
        bgc = key0 if pid == 200 else collections.Counter(pic.pixels).most_common(1)[0][0]
        unc = [i for i in range(pic.w * pic.h) if not covered[i] and pic.pixels[i] != bgc]
        if pid == 200:      # row 399 is the key legend, data not art
            unc = [i for i in unc if i // pic.w != 399]
        bbox = None
        if unc:
            xs = [i % pic.w for i in unc]
            ys = [i // pic.w for i in unc]
            bbox = [min(xs), min(ys), max(xs) + 1, max(ys) + 1]
        sheet_cov[pid] = {'cut_rects': len(rects_by_pic[pid]), 'background_index': bgc,
                          'uncut_art_pixels': len(unc), 'uncut_bbox': bbox,
                          'uncut_regions': regions(unc, pic.w)}
        if unc or pid in (200, 144, 202, 400, 500, 1013, 1100, 1200, 3335, 3338, 3347, 4457, 4458, 5581):
            base = rgba_from(pic, (0, 0, pic.w, pic.h), set()).convert('RGB')
            base = Image.blend(base, Image.new('RGB', base.size, (0, 0, 0)), 0.45)
            px = base.load()
            for i in unc:
                px[i % pic.w, i // pic.w] = (255, 0, 0)
            d = ImageDraw.Draw(base)
            for x, y, w, h in rects_by_pic[pid]:
                d.rectangle((x, y, x + w - 1, y + h - 1), outline=(0, 255, 0))
            if pid == 200:
                base = base.resize((base.width * 2, base.height * 2), Image.NEAREST)
            base.save(os.path.join(out, 'contact', 'coverage', 'pic%d.png' % pid))

    # contact sheets per category (and the masks)
    cats = collections.defaultdict(list)
    for e in manifest:
        if e['kind'] == 'picture' and e['role'] == 'sheet':
            continue
        cats[e['category']].append(e)
    contact_files = {}
    for cat, es in cats.items():
        es.sort(key=lambda e: e['id'])
        contact_files[cat] = contact_sheets(es, images, os.path.join(out, 'contact'), cat)
    for kind, label in (('key_mask', 'masks-key'), ('cycle_mask', 'masks-cycle')):
        es = [e for e in manifest if kind in e['files'] and e['kind'] != 'picture']
        mimgs = {}
        for e in es:
            m = Image.open(os.path.join(out, e['files'][kind])).convert('L')
            if kind == 'key_mask':
                kc = Image.open(os.path.join(out, e['files']['keyclass'])).convert('RGB')
                im = images[e['id']].copy()
                im.paste(kc, (0, 0), m)
            else:
                im = images[e['id']].copy()
                im.paste(Image.new('RGB', im.size, (0, 255, 255)), (0, 0), m)
            mimgs[e['id']] = im
        contact_files[label] = contact_sheets(es, mimgs, os.path.join(out, 'contact'), label)

    # batch plan
    order = {c: i for i, c in enumerate(CATEGORY_ORDER)}
    todo = [e for e in manifest if e['codex'].startswith('needed')]
    todo.sort(key=lambda e: (order.get(e['category'], 99), e.get('subkind') or '', e['id']))
    batches = []
    groups = collections.OrderedDict()
    for e in todo:
        g = e['frame_group']['group'] if e['frame_group'] else None
        key = (e['category'], e.get('subkind') or '', g)
        groups.setdefault(key, []).append(e)
    pending = collections.OrderedDict()
    for (cat, sub, g), es in groups.items():
        if g is None:
            pending.setdefault((cat, sub), []).extend(es)
        else:
            es.sort(key=lambda e: e['frame_group']['frame'])
            pending.setdefault((cat, sub, g), []).extend(es)
    count = collections.Counter()
    for key, es in pending.items():
        cat = key[0]
        for i in range(0, len(es), 10):
            chunk = es[i:i + 10]
            count[cat] += 1
            bid = '%s-%02d' % (cat, count[cat])
            g = key[2] if len(key) == 3 else None
            batches.append({
                'batch': bid, 'category': cat, 'subkind': key[1] or None,
                'template': 'sprite' if chunk[0]['kind'] in ('shape', 'cell') else 'picture',
                'frame_group': g,
                'frames_from_base': bool(g) and i > 0,
                'assets': [{'id': e['id'], 'source': os.path.join(out, e['files']['png']).replace('\\', '/'),
                            'w': e['target_size'][0], 'h': e['target_size'][1],
                            'alpha': e['transparency']['mode'] not in ('opaque', 'glyph bits'),
                            'key_mask': (os.path.join(out, e['files']['key_mask']).replace('\\', '/')
                                         if 'key_mask' in e['files'] else None),
                            'notes': e.get('notes') or ''} for e in chunk],
            })
    with open(os.path.join(out, 'batch-plan.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump({'schema': 'civ64-modern/batch-plan/v1', 'rule': '<= 10 assets, one category (and subkind) per '
                   'batch; plan order: map art, city screen, palace, advisors/leaders, Civilopedia, end-game, '
                   'screens; frames_from_base batches are masked edits of the group\'s accepted frame 0 '
                   '(protocol 3.6)', 'batches': batches}, f, indent=1)

    # manifest
    doc = {
        'schema': SCHEMA,
        'task': 'MODERN-05 (docs/graphics-mods-modern-custom-plan-20261102.md)',
        'tool': 'claude/port/gen/modern/export_sources.py',
        'inputs': inputs,
        'excluded': {'pic137/picture': 'EARTH map data, read by GenerateWorldMap 1028:0096; never substituted (D1, '
                                        'inventory 8 #1)'},
        'conventions': {
            'rect': '[x, y, w, h] device pixels of the picture, right/bottom exclusive',
            'pixel_values': 'file colour indices; system index = file index + colour base + 10',
            'transparency': 'opaque | key0 (row-399 key 0) | topleft (shape top-left pixel, draw key 0) | '
                            'index:N | picture_topleft; transparent pixels are RGBA 0',
            'key_mask': 'L, 255 = civ light or dark key (row-399 keys 1, 2); keyclass RGB: red light, green dark',
            'cycle_mask': 'L, 255 = file colours 0x40..0x47 (CyclePaletteColors 1208:22B7, every 200 ms)',
            'codex': 'covered: ... | needed | derived: ... | no: ...',
        },
        'scale_policy': SCALE_POLICY,
        'colour_keys_row399': next(e for e in manifest if e['id'] == 'pic200/picture')['colour_keys_row399'],
        'terrain_v2': {'manifest': 'assets/refine-request/returned/terrain-v2/terrain-manifest.json',
                       'tiles': len(tv2['tiles']) if tv2 else 0,
                       'tiles_mapped': sum(1 for v in tv2_map.values() if v),
                       'map': tv2_map},
        'verification': {'terrain_reassembly': verify, 'sheet_coverage': sheet_cov},
        'contact_sheets': contact_files,
        'asset_count': len(manifest),
        'assets': manifest,
    }
    with open(os.path.join(out, 'manifest.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(doc, f, indent=1)
    write_census(out, doc, batches, retry, sheet_cov, verify)
    print('assets', len(manifest), 'batches', len(batches), 'terrain verify %d/%d' % (
        verify['terrain_tiles_equal'], verify['terrain_tiles_checked']))


def write_census(out, doc, batches, retry, sheet_cov, verify):
    ms = doc['assets']
    order = {c: i for i, c in enumerate(CATEGORY_ORDER)}
    by_cat = collections.defaultdict(list)
    for e in ms:
        by_cat[e['category']].append(e)
    L = []
    L.append('# Modern source census (MODERN-05)')
    L.append('')
    L.append('Generated by `claude/port/gen/modern/export_sources.py` from the original Windows files; this folder is '
             'derived from copyrighted data and stays local (git-ignored). Plan: '
             '`claude/port/docs/graphics-mods-modern-custom-plan-20261102.md`.')
    L.append('')
    L.append('Inputs (SHA-256): ' + ', '.join('%s `%s`' % (k, v[:16]) for k, v in doc['inputs'].items()) + '.')
    L.append('')
    L.append('## 1. Counts by category')
    L.append('')
    L.append('"Covered" = art exists (terrain-v2, or a registered modern-retry image); "needs Codex" = to be generated; '
             '"derived" = cut from another asset; "no Codex" = sheets (their cuts carry the art), unused cuts, '
             'glyph sets (rendered from a serif font).')
    L.append('')
    L.append('| Category | Assets | Covered | Needs Codex | Derived | No Codex | Frame groups | Scale |')
    L.append('|---|---|---|---|---|---|---|---|')
    tot = collections.Counter()
    for cat in sorted(by_cat, key=lambda c: order.get(c, 99)):
        es = by_cat[cat]
        c = collections.Counter(e['codex'].split(':')[0].split(' ')[0] for e in es)
        groups = {e['frame_group']['group'] for e in es if e['frame_group']}
        scales = sorted({str(e['scale']) for e in es if e['scale']})
        L.append('| %s | %d | %d | %d | %d | %d | %d | %s |' % (cat, len(es), c['covered'], c['needed'], c['derived'],
                                                             c['no'], len(groups), '/'.join(scales) or '-'))
        tot['all'] += len(es)
        for k in ('covered', 'needed', 'derived', 'no'):
            tot[k] += c[k]
    L.append('| **total** | **%d** | **%d** | **%d** | **%d** | **%d** | | |' % (tot['all'], tot['covered'], tot['needed'],
                                                                      tot['derived'], tot['no']))
    L.append('')
    kinds = collections.Counter(e['kind'] for e in ms)
    L.append('By kind: ' + ', '.join('%s %d' % kv for kv in sorted(kinds.items())) + '. Picture 137 (EARTH map data) '
             'is excluded. Pictures: %d decoded (199 less 137); %d are shown whole ("image"), %d are sheets.' % (
                 kinds['picture'], sum(1 for e in ms if e['kind'] == 'picture' and e['role'] == 'image'),
                 sum(1 for e in ms if e['kind'] == 'picture' and e['role'] == 'sheet')))
    L.append('')
    L.append('## 2. Coverage by existing art')
    L.append('')
    tv = doc['terrain_v2']
    L.append('**terrain-v2** (`assets/refine-request/returned/terrain-v2/`, 4x, 128 px per square): %d of %d returned '
             'tiles mapped onto %d manifest shapes (land 160, river base 1, coast patterns 6, coast quarters 32 '
             'from 8 quarter-set tiles, river mouths 4, river overlays 30, specials 12, hut 1, grassland shield 1 = the '
             '7x7 icon `pic200/icon/city7/7`). Each covered shape records its tile file and the sub-rectangle in it.' % (
                 tv['tiles_mapped'], tv['tiles'], sum(1 for e in ms if e.get('coverage', {}).get('pack') == 'terrain-v2')))
    L.append('')
    L.append('Reassembly check: the exported shapes inside each refine-request tile rectangle, composited, equal the '
             'tile of `export_terrain.py` pixel for pixel in %d of %d tiles%s.' % (
                 verify['terrain_tiles_equal'], verify['terrain_tiles_checked'],
                 '' if not verify['mismatches'] else ' (mismatches: ' + ', '.join(m['tile'] for m in verify['mismatches'][:12]) + ')'))
    L.append('')
    L.append('**modern-retry** (`assets/modern-retry/`, native-c Modern profile, accepted there under EV-196): the '
             'images are 1586x992 (3.098x of 512x320) and come from DOS recording frames, so their registration with '
             'the Windows pictures is measured (grey NCC of 96x60 thumbnails, shift search +-6), not assumed. '
             'Comparison sheet: `contact/coverage-modern-retry.png`.')
    L.append('')
    L.append('| Image | Windows source | Scale | NCC | Best NCC (shift px) | Registered |')
    L.append('|---|---|---|---|---|---|')
    for rec, _, _ in retry:
        L.append('| %s | pic%d %s | %s | %.3f | %.3f (%s) | %s |' % (
            rec['file'].split('/')[-1], rec['picture'], rec['region'], 'x'.join(str(s) for s in rec['scale']),
            rec['ncc_unshifted'], rec['ncc_best'], ', '.join(str(v) for v in rec['best_shift_px']),
            'yes' if rec['registered'] else 'no'))
    L.append('')
    for fn, why in MODERN_RETRY_SCREEN_ONLY.items():
        L.append('* `%s`: %s.' % (fn, why))
    L.append('')
    L.append('## 3. Multi-frame groups')
    L.append('')
    groups = collections.OrderedDict()
    for e in sorted(ms, key=lambda e: (order.get(e['category'], 99), e['id'])):
        if e['frame_group']:
            groups.setdefault(e['frame_group']['group'], []).append(e)
    gk = collections.defaultdict(list)
    for g, es in groups.items():
        gk[(es[0]['category'], es[0].get('subkind') or '', len(es))].append(g)
    L.append('| Category | Kind | Frames | Groups |')
    L.append('|---|---|---|---|')
    for (cat, sub, n), gs in gk.items():
        L.append('| %s | %s | %d | %s |' % (cat, sub or '-', n, ', '.join('`%s`' % g for g in gs[:6]) +
                                           (' and %d more' % (len(gs) - 6) if len(gs) > 6 else '')))
    L.append('')
    L.append('Water: %d picture-200 shapes use the cycled colours 0x40..0x47 (ocean, coast, river mouths, rivers); '
             'their cycle masks mark the pixels that MODERN-06 animates (D4).' % sum(
                 1 for e in ms if e['has_cycle_mask'] and e['kind'] != 'picture'))
    L.append('Civ colours: %d shapes carry a key mask (white = row-399 keys 1/2): every unit; D5 tints them.' % sum(
        1 for e in ms if e['has_key_mask'] and e['kind'] != 'picture'))
    L.append('')
    L.append('## 4. Risky items')
    L.append('')
    tiny = [e for e in ms if e['kind'] in ('shape', 'cell') and max(e['size']) <= 16 and not e['codex'].startswith('no')]
    L.append('* **Tiny icons** (%d assets, longest side <= 16 px: 7x7-logical city icons, 12x12 yield icons, 8x8-logical '
             'coast quarters, citizens, status and frame tiles). At 4x they are 28..64 px: Codex must keep them '
             'bold and readable at source size; quarters are covered by terrain-v2.' % len(tiny))
    L.append('* **Text-bearing pictures**: ' + '; '.join('pic%d: %s' % kv for kv in TEXT_BEARING.items()) +
             '. The other pictures were checked on the contact sheets and carry no lettering of their own (their text '
             'is drawn by the game). modern-retry `difficulty-reference.png` has the DOS menu text baked into its panel '
             '(usable only as a style and portrait reference).')
    L.append('* **Picture regions possibly used as sprites, not cut here**: picture 5591 (645x320, conqueror ending, '
             'loaded into g_conquestBackgroundPort at 1180:15F1) holds a strip of 14 leader thumbnails right of its '
             '512-px background (about x 510..644); whether and how ShowConquerorEnding draws from that strip was not '
             'read in this task (MODERN-10 must read it before cutting; the whole picture is one asset meanwhile). '
             'Picture 140 (Customize World) shows 12 terrain thumbnails as part of one image. The spaceship '
             'parts 0..3 of 5581 have a bright green background that is not their top-left pixel; their draw key '
             '(OpenSpaceshipScreen) is unread, so they are exported opaque (the corner rule).')
    L.append('* **Pixels read as data** (inventory 8): picture 137 is excluded; picture 200 row 399 (colour keys) and '
             'palette entries 1..64 stay original (the pack never changes the sheet); unit sprites\' opaque bounds '
             'position decorations (GetTileOpaqueBounds), so Modern units must keep the source silhouette (protocol '
             '3.5 checks it); the spaceship port is sampled by GetPixel for the starfield, so the pack must not '
             'change the logical spaceship screen.')
    L.append('* **Overlapping cuts**: the four advisor portraits of each court (53x96) lie inside the court attendants '
             '(derived, no Codex); the grassland shield is the 7x7 icon `pic200/icon/city7/7` (one asset); city-view '
             'buildings and Civilopedia improvements share the 80x80 cells of 3335/3336 (one asset per cell).')
    L.append('* **Unused cuts**: `pic200/tile/whole_0`, `whole_7`, `whole_10` and `pic200/frame/08..15` have no static '
             'reader (inventory 2.1, 11.7); exported, not batched.')
    L.append('* **Wide sheets**: the courts 400..406 are 939 px wide (the left 512 columns are the screen); picture 128 '
             'is a 1024-px panorama; 5591 is 645 px. At 3x they exceed 1600 px, by design (only a 512-px window shows).')
    L.append('')
    L.append('## 5. Sheet coverage and unresolved geometry')
    L.append('')
    L.append('Art pixels of each sheet (pixels other than its background or key colour) outside every cut rectangle. '
             'Maps: `contact/coverage/picN.png` (green = cut rectangles, red = uncut art).')
    L.append('')
    L.append('| Sheet | Cuts | Uncut art pixels | Largest uncut regions [x, y, w, h, pixels] |')
    L.append('|---|---|---|---|')
    agg = collections.OrderedDict()
    for pid, c in sheet_cov.items():
        agg[pid] = c
    for pid, c in agg.items():
        if c['uncut_art_pixels'] or pid in (200, 144, 202):
            rg = c['uncut_regions']
            L.append('| %d | %d | %d | %s |' % (pid, c['cut_rects'], c['uncut_art_pixels'],
                                               ' '.join(str(r) for r in rg[:4]) + (' +%d small' % (len(rg) - 4)
                                                                                   if len(rg) > 4 else '')))
    L.append('')
    for line in UNCUT_NOTES:
        L.append('* ' + line)
    clean = [str(pid) for pid, c in agg.items() if not c['uncut_art_pixels']]
    L.append('')
    L.append('Sheets with no uncut art: %s.' % (', '.join(clean) if clean else 'none'))
    L.append('')
    L.append('## 6. Batch plan')
    L.append('')
    L.append('`batch-plan.json` holds %d proposed batches (<= 10 assets, one category and subkind each), in the plan\'s '
             'order. Each batch entry is a `codex_batch.py prepare` spec without anchors: the first accepted batch of a '
             'category supplies the anchors of the next. Batches marked "from base" are masked edits of the group\'s '
             'frame 0 (protocol 3.6).' % len(batches))
    L.append('')
    L.append('| # | Category | Batches | Assets | From-base batches |')
    L.append('|---|---|---|---|---|')
    bc = collections.OrderedDict()
    for b in batches:
        r = bc.setdefault(b['category'], [0, 0, 0])
        r[0] += 1
        r[1] += len(b['assets'])
        r[2] += 1 if b['frames_from_base'] else 0
    for n, (cat, r) in enumerate(bc.items(), 1):
        L.append('| %d | %s | %d | %d | %d |' % (n, cat, r[0], r[1], r[2]))
    L.append('| | **total** | **%d** | **%d** | **%d** |' % (len(batches), sum(len(b['assets']) for b in batches),
                                                         sum(1 for b in batches if b['frames_from_base'])))
    L.append('')
    L.append('Order rationale: map art first (units, cities, improvements, roads and rails, fog, effects, icons, frames, '
             'the mini palace; terrain, coast and rivers are terrain-v2 and MODERN-06), then the city screen (city '
             'view and its animations), the palace, advisors and leaders, the Civilopedia and discovery pictures, '
             'MenuZ, the end-game, and last the screens (intro, Birth, setup, Customize, About), where modern-retry '
             'supplies references. Materials ride with the map batches because the panel fill frames every map window.')
    L.append('')
    with open(os.path.join(out, 'CENSUS.md'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(L))


if __name__ == '__main__':
    main()
