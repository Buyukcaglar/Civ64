"""make_glyphs.py - the Modern glyph atlases (MODERN-11): every civfonts.fon face drawn from a TrueType font in the
face's own spirit, at SUPER raster pixels per original pixel, into each original glyph's cell.

    python -I make_glyphs.py [--super 8] [--faces 200,203,system]

The face `system` is the window manager's system font (the pack's `system` glyphs, provenance face 0): its metrics
are read from the host's vgasys.fon (Windows-1252), the atlas written as glyphs/system.png/json.

Inputs: source/fonts/fontNNN.json/.png (the exported faces: per code its advance width and bitmap cell; the codes
are Mac Roman, the faces' own encoding).  Output: assets/modern-civ64/glyphs/fNNN.png (white, alpha = coverage)
and fNNN.json in the pack's cells form ({"glyphs": [{"char", "x", "y", "w", "h", "cw", "ch"}]},
docs/modern-pack-format.md "glyphs"), and glyphs/preview.png.  The fonts are the system's (never copied into the
pack); the atlases are rendered images.

Each glyph is sized so that the font's cap height equals the original face's (measured from its 'H'), placed on
the original baseline (the face's ascent), centred on the original advance and condensed only when wider than the
cell.  Faces whose original letters imitate another script (Greek, Russian) take the same substitute letters.

MODERN-17 (the user's report of 2026-11-03 on the Status window): the digits are Georgia's own lining figures (its
OpenType `lnum` glyphs, otfeature.py: Georgia's default figures are old-style, whose 3 4 5 7 9 descend and whose
0 1 2 stand x-height, so "Moves: 1" showed a dotless-i-like 1 and "0.5.5" sat low), every digit on the baseline at
cap height like the originals' lining digits.  The faces' picture characters are drawn as pictures, never as the
letters at their codes: every civfonts face draws a coin at '$' (the gold symbol; the pack shows it as a gold coin in
its own colours, the cell's `own`), and CIVTIMES12 (217) draws the citizen '#', the luxury diamond '\\', the food
sheaf '{', the production shield '|', the trade arrows '}' and the science bulb '~' (traced: the original's pixel
lines as smooth strokes, in the text colour).  The system face keeps its own '$' (vgasys.fon draws a dollar).
Every face's 0xF0 (Mac Roman's Apple logo, which Georgia lacks) is its original picture traced, and 0xDB is the
currency sign the 1991 faces draw (Mac Roman before 1998), not the euro.

The compose paints a glyph only on the original's ink and the pixels beside it, so every glyph is placed where it
keeps the most ink there (fit): narrow glyphs and marks Georgia draws elsewhere (! ' , . : ; 1 ^ ~ and the macron)
used to lose part or all of their ink, and 109 glyphs lost more than half (scratch audit, 2026-11-03); none now.
"""
import argparse
import io
import json
import math
import os

import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import otfeature  # noqa: E402

ROOT = 'C:/civ64-work/assets/modern-civ64'
FONTS = 'C:/Windows/Fonts/'

# face -> (font file, the original face's look).  MODERN-17 (the user's direction of 2026-11-03: Civ1RE's fonts
# everywhere in the Modern graphics; coordinator decision Q2: Georgia regular for every face): every face is the
# system's Georgia regular (georgia.ttf; Civ1RE's CreateFontW(..., FW_NORMAL, ..., ANTIALIASED_QUALITY,
# VARIABLE_PITCH | FF_ROMAN, "Georgia")); the faces' own looks (MODERN-11's Papyrus, blackletter, brush letters,
# the Greek and Cyrillic letter forms) are given up.  The capitals-only faces stay capitals (their originals have no
# small letters).
_LOOK = {
    200: 'Babylon', 201: 'Zulu', 202: 'Egypt', 203: 'English', 204: 'Greek (capitals)', 205: 'Russian',
    206: 'German', 208: 'Chinese', 209: 'French', 210: 'Roman (capitals)', 211: 'Indian', 212: 'American',
    214: 'Aztec (capitals)', 215: 'Mongol', 216: 'Times 10', 217: 'Times 12', 218: 'Times 14', 219: 'Times 18',
    220: 'Times 24', 221: 'Times 30', 222: 'Times 36', 'system': "the window manager's system font (vgasys.fon)",
}
FACES = {k: ('georgia.ttf', v) for k, v in _LOOK.items()}
# MODERN-19 (the user's direction of 2026-11-03: the accepted game style "from fonts to icons"): the sample's type is
# a Garamond-like book serif and Trajan-like capitals; the closest installed faces (none downloaded or installed) are
# Monotype Garamond (GARA.TTF, lining figures by default) for every face and Perpetua Titling MT Light (PERTILI.TTF)
# for the capitals-only faces.  docs/modern-style-conformance-20261103.md "Fonts".
FACES = {k: ('PERTILI.TTF' if k in (204, 210, 214) else 'GARA.TTF', v) for k, v in _LOOK.items()}
ENCODING = {'system': 'cp1252'}     # the civfonts faces are Mac Roman
CAPS = {204, 210, 214}      # faces whose originals are capitals only
SUBST = {}                  # MODERN-17: no substitute letter forms (Georgia regular everywhere)
DIGITS = '0123456789'
COIN = 0x24                 # every civfonts face: the gold coin
TRACED = {217: {0x23, 0x5C, 0x7B, 0x7C, 0x7D, 0x7E}}   # the faces' other picture characters (citizen ... bulb)
TRACED_ALL = {0xF0}         # Mac Roman's Apple logo (no Georgia glyph): every face's own picture, traced
MACROMAN_1991 = {0xDB: '¤'}   # the faces' 0xDB is the currency sign (Mac Roman before 1998), not the euro
# the coin's colours (Civ1RE's gold): outline, body light and dark, the inner ring and the star
GOLD = {'edge': (92, 58, 12), 'hi': (255, 226, 122), 'lo': (196, 136, 26), 'ring': (150, 98, 18), 'star': (168, 112, 20)}
SQUASHED = {}               # MODERN-49: per face the codes whose descender was squeezed (render_face)
UP = 4                      # the pictures' extra supersampling
STROKE = 0.9                # the traced pictures' line width (original pixels)
TONE = False                # checkered areas as a half tone


def ink_mask(d, im, g):
    """the original glyph's ink (rows of booleans)"""
    return [[im.getpixel((g['x'] + x, g['y'] + y)) > 127 for x in range(g['width'])] for y in range(d['height'])]


def traced(mask, S):
    """the original's pixel lines as smooth strokes: a round dot per ink pixel and a stroke to each ink neighbour (a
    diagonal only where neither pixel between is ink), drawn at S * UP and reduced: diagonals lose their stairs, the
    ink stays within a pixel of the original's (the compose paints a glyph only there).  The originals' checkered
    (dithered) areas are their shading: drawn as an even half tone over the area, not as strokes"""
    h, w = len(mask), len(mask[0])
    K = S * UP

    def m(x, y):
        return 0 <= x < w and 0 <= y < h and mask[y][x]
    orth = ((1, 0), (-1, 0), (0, 1), (0, -1))
    diag = ((1, 1), (-1, 1), (1, -1), (-1, -1))
    # a checkered pixel: no ink beside it and ink on three or four corners (a one-pixel diagonal line has two); then
    # the area's border pixels, with two checkered corners
    lone = [[m(x, y) and not any(m(x + a, y + b) for a, b in orth) for x in range(w)] for y in range(h)]
    core = [[lone[y][x] and sum(m(x + a, y + b) for a, b in diag) >= 3 for x in range(w)] for y in range(h)]
    dith = [[TONE and core[y][x] or TONE and (lone[y][x] and sum(0 <= x + a < w and 0 <= y + b < h and core[y + b][x + a]
                                                for a, b in diag) >= 2) for x in range(w)] for y in range(h)]

    def dm(x, y):
        return 0 <= x < w and 0 <= y < h and dith[y][x]
    tone = Image.new('L', (w * K, h * K), 0)
    td = ImageDraw.Draw(tone)
    for y in range(h):
        for x in range(w):
            if dith[y][x] or (not mask[y][x] and sum(dm(x + a, y + b) for a, b in orth) >= 3):
                td.rectangle((x * K, y * K, (x + 1) * K - 1, (y + 1) * K - 1), fill=150)
    big = Image.new('L', (w * K, h * K), 0)
    dr = ImageDraw.Draw(big)
    r = STROKE / 2 * K
    lw = max(1, round(STROKE * K))

    def c(x, y):
        return ((x + 0.5) * K, (y + 0.5) * K)
    for y in range(h):
        for x in range(w):
            if not mask[y][x] or dith[y][x]:
                continue
            cx, cy = c(x, y)
            dr.ellipse((cx - r, cy - r, cx + r, cy + r), fill=255)
            for dx, dy in ((1, 0), (0, 1), (1, 1), (-1, 1)):
                xx, yy = x + dx, y + dy
                if not m(xx, yy) or dith[yy][xx]:
                    continue
                if dx and dy and (m(xx, y) or m(x, yy)):
                    continue
                dr.line((c(x, y), c(xx, yy)), fill=255, width=lw)
    tone = tone.filter(ImageFilter.GaussianBlur(0.35 * K))
    return ImageChops.lighter(big, tone).resize((w * S, h * S), Image.BOX)


def fit(big, mask, S, at):
    """MODERN-17: where to place a glyph image in its cell.  The compose paints a glyph only on the original's ink and
    the pixels beside it, so a glyph off the original's ink is cut away: narrow glyphs (! ' , . : ; 1), whose
    originals do not sit centred in their advance, and marks Georgia draws at another height (^ ~ macron, dot accent)
    lost part or all of their ink.  From the centred, baseline placement `at`, the shift (quarter-pixel steps, up to
    three original pixels; sideways first, then also up or down, up to half the cell, when a sideways shift keeps
    under 85 %) keeping the
    most ink on the original's ink grown by a pixel; the smallest such shift on ties"""
    h, w = len(mask), len(mask[0])
    m = np.asarray(mask, bool)
    p = np.pad(m, 1)
    reach = np.zeros_like(m)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            reach |= p[1 + dy:1 + dy + h, 1 + dx:1 + dx + w]
    reach = np.kron(reach, np.ones((S, S), bool))
    b = np.asarray(big, float)
    tot = b.sum()
    if tot <= 0 or not m.any():
        return at
    bh, bw = b.shape

    def kept(ox, oy):
        x0, y0 = max(0, ox), max(0, oy)
        x1, y1 = min(w * S, ox + bw), min(h * S, oy + bh)
        if x1 <= x0 or y1 <= y0:
            return 0.0
        return float((b[y0 - oy:y1 - oy, x0 - ox:x1 - ox] * reach[y0:y1, x0:x1]).sum()) / tot
    step = max(1, S // 4)
    rng = range(-3 * S, 3 * S + 1, step)
    best = max(((kept(at[0] + dx, at[1]) - 0.004 * abs(dx) / S, dx, 0) for dx in rng))
    if best[0] < 0.85:
        far = range(-max(3, h // 2) * S, max(3, h // 2) * S + 1, step)
        best = max(((kept(at[0] + dx, at[1] + dy) - 0.004 * (abs(dx) + abs(dy)) / S, dx, dy)
                    for dx in rng for dy in far))
    return (at[0] + best[1], at[1] + best[2])


def coin(mask, S):
    """a gold coin over the original coin's disc: a dark outline, a lit body, an inner ring and a five-pointed star,
    RGBA in the coin's own colours (the cell's `own`)"""
    h, w = len(mask), len(mask[0])
    pts = [(x, y) for y in range(h) for x in range(w) if mask[y][x]]
    x0, x1 = min(p[0] for p in pts), max(p[0] for p in pts) + 1
    y0, y1 = min(p[1] for p in pts), max(p[1] for p in pts) + 1
    cx, cy, R = (x0 + x1) / 2, (y0 + y1) / 2, min(x1 - x0, y1 - y0) / 2
    K = S * UP
    yy, xx = np.mgrid[0:h * K, 0:w * K]
    px = (xx + 0.5) / K - cx
    py = (yy + 0.5) / K - cy
    rr = np.hypot(px, py)
    t = np.clip(0.5 + (px + py) / (2.4 * R), 0, 1)[..., None]            # light from the top left
    body = np.array(GOLD['hi'], float) * (1 - t) + np.array(GOLD['lo'], float) * t
    rgb = body.copy()
    edge = max(0.55, R * 0.12)
    rgb[rr > R - edge] = GOLD['edge']
    ring = np.abs(rr - R * 0.70) < max(0.28, R * 0.05)
    rgb[ring] = GOLD['ring']
    # the star: inside the five-pointed polygon of outer radius 0.42 R
    ang = np.arctan2(py, px) + math.pi / 2
    sector = (ang % (2 * math.pi / 5)) - math.pi / 5
    ro, ri = R * 0.42, R * 0.42 * 0.45
    # the star's edge between an outer point (angle 0) and an inner corner (angle pi/5) in polar form
    a1 = math.pi / 5
    p0 = np.array([ro, 0.0])
    p1 = np.array([ri * math.cos(a1), ri * math.sin(a1)])
    s = np.abs(sector)
    ux, uy = rr * np.cos(s), rr * np.sin(s)
    nx, ny = p1[1] - p0[1], -(p1[0] - p0[0])                            # the edge's normal (pointing out)
    inside = (ux - p0[0]) * nx + (uy - p0[1]) * ny < 0
    rgb[inside & (rr < ro)] = GOLD['star']
    a = np.clip((R - rr) * K / 1.5 + 0.5, 0, 1) * 255                     # the disc's antialiased edge
    im = Image.fromarray(np.dstack([rgb, a]).round().astype(np.uint8), 'RGBA')
    return im.resize((w * S, h * S), Image.BOX)


def original(face):
    if face == 'system':     # the host's own system font, read for its metrics only (never copied)
        import civsrc
        import export_sources
        fnt = next(iter(civsrc.read_fon(FONTS + 'vgasys.fon').values()))
        im, table, cell = export_sources.font_atlas(fnt)
        return {'height': fnt.height, 'ascent': fnt.ascent, 'glyphs': table}, im.getchannel('A')
    with open(os.path.join(ROOT, 'source/fonts/font%d.json' % face), encoding='utf-8') as f:
        d = json.load(f)
    return d, Image.open(os.path.join(ROOT, 'source/fonts/font%d.png' % face)).convert('L')


def cap_top(d, im):
    """rows from the cell top to the first ink row of 'H' (the original cap height = ascent - that)"""
    g = next(x for x in d['glyphs'] if x['code'] == ord('H'))
    for r in range(d['height']):
        if any(im.getpixel((g['x'] + c, g['y'] + r)) > 127 for c in range(g['width'])):
            return r
    return d['height'] - d['ascent']


def render_face(face, S):
    d, im = original(face)
    fontfile, _ = FACES[face]
    H, asc = d['height'], d['ascent']
    cap = (asc - cap_top(d, im)) * S      # wanted cap height in raster pixels
    # font size whose 'H' is cap pixels tall
    size = cap
    for _ in range(6):
        fnt = ImageFont.truetype(FONTS + fontfile, size)
        b = fnt.getbbox('H', anchor='ls')
        h = -b[1]
        if h <= 0:
            break
        size = max(4, round(size * cap / h))
    fnt = ImageFont.truetype(FONTS + fontfile, size)
    lining = otfeature.font_with_feature(FONTS + fontfile, 'lnum', DIGITS)
    fnt_digits = ImageFont.truetype(io.BytesIO(lining), size) if lining else fnt
    cells, tiles = [], []
    for g in d['glyphs']:
        code, cw = g['code'], g['width']
        ch = bytes([code]).decode(ENCODING.get(face, 'mac_roman'), errors='replace').replace('�', '')
        if face in CAPS:
            ch = ch.upper()
        ch = SUBST.get(face, {}).get(ch, ch)
        if face != 'system':
            ch = MACROMAN_1991.get(code, ch)
        w, h = max(1, cw * S), H * S
        tile = Image.new('L', (w, h), 0)
        cell = {'char': code, 'cw': cw, 'ch': H, 'w': w, 'h': h}
        picture = isinstance(face, int) and (code == COIN or code in TRACED.get(face, ()) or code in TRACED_ALL)
        if picture and cw > 0:
            mask = ink_mask(d, im, g)
            if code == COIN:
                tile = coin(mask, S)
                cell['own'] = 1      # drawn in its own colours, not the text colour's
            else:
                tile = traced(mask, S)
        elif code != 32 and ch.strip():
            f = fnt_digits if ch in DIGITS else fnt
            bb = f.getbbox(ch, anchor='ls')
            gw = bb[2] - bb[0]
            if gw > 0:
                pad = S // 2
                big = Image.new('L', (gw + 2 * pad, h), 0)
                base = asc * S
                k = 1.0      # a glyph reaching past the cell's top (accents over capitals) shrinks about the baseline
                if bb[1] < -base:
                    k = min(k, base / -bb[1])
                # MODERN-49 (the user's report of 2026-11-12: "In modern graphics y's and q's look incorrect"): a
                # descender reaching past the cell's foot no longer shrinks the whole glyph about the baseline (the
                # y, q, p, g, j drawn small and raised beside their neighbours); only the part below the baseline is
                # squeezed into the cell's descent, the letter's body keeps the face's size on the baseline
                kd = 1.0
                if bb[3] * k > h - base:
                    kd = (h - base) / (bb[3] * k)
                if kd < 1.0:
                    SQUASHED.setdefault(face, set()).add(code)
                if k < 1.0 or kd < 1.0:
                    tall = Image.new('L', (gw + 2 * pad, 3 * h), 0)
                    ImageDraw.Draw(tall).text((pad - bb[0], h + base), ch, font=f, fill=255, anchor='ls')
                    if k < 1.0:
                        tall = tall.resize((max(1, round(tall.size[0] * k)), round(3 * h * k)), Image.LANCZOS)
                    bl = round((h + base) * k)                 # the baseline's row in tall
                    big = Image.new('L', (tall.size[0], h), 0)
                    top = tall.crop((0, max(0, bl - base), tall.size[0], bl))
                    big.paste(top, (0, base - top.size[1]))
                    foot = tall.crop((0, bl, tall.size[0], tall.size[1]))
                    fb = foot.getbbox()
                    if fb is not None:
                        depth = fb[3]                          # the ink's rows below the baseline
                        foot = foot.crop((0, 0, tall.size[0], depth))
                        room = h - base
                        if kd < 1.0 and depth > room:
                            foot = foot.resize((tall.size[0], max(1, room)), Image.LANCZOS)
                        big.paste(foot, (0, base))
                else:
                    ImageDraw.Draw(big).text((pad - bb[0], base), ch, font=f, fill=255, anchor='ls')
                if big.size[0] > w:       # condense to the original advance
                    big = big.resize((w, h), Image.LANCZOS)
                tile.paste(big, fit(big, ink_mask(d, im, g), S, ((w - big.size[0]) // 2, 0)))
        cells.append(cell)
        tiles.append(tile)
    # pack in rows of 16
    cols = 16
    cw_max = max(t.size[0] for t in tiles)
    rows = (len(tiles) + cols - 1) // cols
    atlas = Image.new('RGBA', (cols * cw_max, rows * H * S), (255, 255, 255, 0))
    for i, (c, t) in enumerate(zip(cells, tiles)):
        x, y = (i % cols) * cw_max, (i // cols) * H * S
        c['x'], c['y'] = x, y
        atlas.paste(t if t.mode == 'RGBA' else Image.merge('RGBA', (Image.new('L', t.size, 255),) * 3 + (t,)), (x, y))
    return atlas, cells, size


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--super', type=int, default=8)
    ap.add_argument('--faces')
    a = ap.parse_args()
    faces = ([int(x) if x.isdigit() else x for x in a.faces.split(',')] if a.faces
             else sorted(FACES, key=lambda k: (isinstance(k, str), str(k))))
    out = os.path.join(ROOT, 'glyphs')
    os.makedirs(out, exist_ok=True)
    previews = []
    for face in faces:
        atlas, cells, size = render_face(face, a.super)
        name = face if isinstance(face, str) else 'f%d' % face
        atlas.save(os.path.join(out, name + '.png'), optimize=True)
        with open(os.path.join(out, name + '.json'), 'w', encoding='utf-8', newline='\n') as f:
            json.dump({'face': face if isinstance(face, str) else 'civfonts/%d' % face, 'font': FACES[face][0],
                       'look': FACES[face][1],
                       'super': a.super, 'size': size, 'glyphs': cells}, f, indent=0)
        previews.append((face, atlas))
        print(face, FACES[face][0], 'size', size, atlas.size)
    # preview: each atlas shrunk to 2x the original, on dark blue
    pv = [(f, at.resize((at.size[0] * 2 // a.super, at.size[1] * 2 // a.super), Image.LANCZOS)) for f, at in previews]
    W = max(p.size[0] for _, p in pv)
    sheet = Image.new('RGB', (W, sum(p.size[1] + 6 for _, p in pv)), (10, 14, 60))
    y = 0
    for f, p in pv:
        sheet.paste(p, (0, y), p)
        y += p.size[1] + 6
    sheet.save(os.path.join(out, 'preview.png'))


if __name__ == '__main__':
    main()
