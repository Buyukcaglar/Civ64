"""make_style.py - MODERN-19: the accepted game style's overlay art for the pack's `startup` section (roles "style/...";
present/modern/pmsk.c, docs/modern-style-conformance-20261103.md).

    python -I make_style.py

Writes assets/modern-civ64/style/ (outside the repository):

- fonts/perpetua-titling-90.png/.json and fonts/garamond-92.png/.json: atlases in the startup fonts' form
  (make_startup.render_font) of the two installed faces closest to the sample's type: Perpetua Titling MT (Light, the
  Trajan-like capitals of the menu bar and the captions) and Monotype Garamond (the Status panel's text).  Their
  heights 90 and 92 are ones the startup screens never ask for, so pmsk.c finds them by height.  No font file is
  copied: the atlases are rendered images.
- ring.png: the active unit's thin white ground ring (code-drawn, 256 x 128 RGBA).
- style.json: {"images": [{"role", "file"}], "fonts": [{"px", "file", "cells"}], "missing": [...]}: every role whose
  art exists (accepted Codex art: the textures, icons and ornaments of batches ms-texture-01, ms-icons-01 and
  ms-ornament-01; the portraits are the accepted Civilopedia paintings accepted/pedia/pic12NN__cell.png); build_pack.py
  adds them to the startup section.  A role without art is listed under "missing" and pmsk.c goes without it.
  MODERN-19b (the user's decision D5): no flask role; science is the core's research bulb (pic200/icon/status/
  research_N, batch ms-bulb-01), which the Status panel shows beside the rates.
  PACK-62: style.json's "file" names are paths in the store (accepted/<category>/...); build_pack.py writes each to the
  pack without the accepted/ folder (build_pack.pack_rel: <category>/<file>, the universal pack layout).
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_startup  # noqa: E402

ROOT = 'C:/civ64-work/assets/modern-civ64'
OUT = ROOT + '/style'
FACES = [(90, 'Perpetua Titling MT', 'perpetua-titling-90'), (92, 'Garamond', 'garamond-92')]
MENU = ['game', 'edit', 'orders', 'advisors', 'world', 'civilopedia', 'city', 'help']


def ring(path):
    s = 4                               # drawn 4x and reduced: a smooth thin ellipse
    w, h = 256, 128
    im = Image.new('L', (w * s, h * s), 0)
    d = ImageDraw.Draw(im)
    t = 5 * s
    d.ellipse([t, t, w * s - 1 - t, h * s - 1 - t], outline=255, width=t)
    im = im.filter(ImageFilter.GaussianBlur(s * 0.6)).resize((w, h), Image.LANCZOS)
    out = Image.new('RGBA', (w, h), (255, 255, 255, 0))
    out.putalpha(im.point(lambda v: min(255, int(v * 0.92))))
    out.save(path)


def main():
    os.makedirs(OUT + '/fonts', exist_ok=True)
    fonts = []
    for px, face, name in FACES:
        n, count, height = make_startup.render_font(px, OUT + '/fonts', face, name)
        fonts.append({'px': px, 'file': 'style/fonts/%s.png' % name, 'cells': 'style/fonts/%s.json' % name})
        print('%s: %d glyphs, height %d' % (name, count, height))
    ring(OUT + '/ring.png')
    want = [('style/menubar', 'accepted/material/ui__texture__menubar.png'),
            ('style/sidebar', 'accepted/material/ui__texture__sidebar.png'),
            ('style/water', 'accepted/material/ui__texture__water.png'),
            ('style/fog', 'accepted/material/ui__texture__fog.png'),
            ('style/hourglass', 'accepted/ui/ui__status__hourglass.png'),
            ('style/coins', 'accepted/ui/ui__status__coins.png'),
            ('style/laurel', 'accepted/ornament/ui__ornament__laurel.png'),
            ('style/corner', 'accepted/ornament/ui__ornament__corner.png'),
            ('style/minimap-corner', 'accepted/ornament/ui__ornament__minimap_corner.png'),
            ('style/ring', 'style/ring.png')]
    want += [('style/menu-icon/%d' % i, 'accepted/ui/ui__menu_icon__%s.png' % k) for i, k in enumerate(MENU)]
    want += [('style/portrait/%02d' % n, 'accepted/pedia/pic%d__cell.png' % (1200 + n)) for n in range(28)]
    images, missing = [], []
    for role, rel in want:
        if os.path.exists(os.path.join(ROOT, rel)):
            images.append({'role': role, 'file': rel})
        else:
            missing.append(role)
    with open(OUT + '/style.json', 'w', encoding='utf-8', newline='\n') as f:
        json.dump({'images': images, 'fonts': fonts, 'missing': missing}, f, indent=1)
    print('%s/style.json: %d images, %d fonts; missing %s' % (OUT, len(images), len(fonts),
                                                               ', '.join(missing) or 'none'))


if __name__ == '__main__':
    main()
