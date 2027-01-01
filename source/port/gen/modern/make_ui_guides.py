"""make_ui_guides.py: composition guides for MODERN-17's new Civ1RE-style UI art (codex_batch.py needs a source per
asset; for new art the source is a flat-shape layout guide, never art).

  python -I make_ui_guides.py [root]

Writes <root>/source/ui/{slots,custom,fame}.png (root default C:/civ64-work/assets/modern-civ64, git-ignored).
The guides fix only layout: where the subject sits and which areas stay calm stone (text is drawn there later).
"""
import os
import sys

from PIL import Image, ImageDraw

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.environ.get('CIV_MODERN_ROOT', 'C:/civ64-work/assets/modern-civ64')
INK = (19, 21, 23)
STONE = (33, 37, 40)
GOLD = (167, 141, 88)
WALL = (58, 48, 40)
WOOD = (92, 64, 40)
CLAY = (150, 112, 70)
PARCH = (200, 180, 140)
FLAME = (240, 150, 40)
SEA = (40, 70, 120)
LAND = (80, 110, 60)
CLOUD = (190, 190, 190)


def slots():
    """the Load/Save page's portrait frame (646 x 734): an ancient archive, shelves behind, a table in front"""
    w, h = 646, 734
    im = Image.new('RGB', (w, h), INK)
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, w, 470], fill=WALL)                      # the back wall
    for y in (90, 210, 330):                                     # three shelves with tablets and scroll ends
        d.rectangle([30, y, w - 30, y + 14], fill=WOOD)
        for x in range(48, w - 60, 46):
            d.rectangle([x, y - 70, x + 32, y - 2], fill=CLAY)
        for x in range(70, w - 60, 92):
            d.ellipse([x, y - 30, x + 26, y - 4], fill=PARCH)
    d.polygon([(0, 520), (w, 480), (w, h), (0, h)], fill=WOOD)   # the table
    d.rectangle([90, 540, 300, 600], fill=PARCH)                  # an open scroll
    d.rectangle([340, 500, 420, 610], fill=CLAY)                  # a tablet standing
    d.ellipse([470, 560, 560, 600], fill=GOLD)                    # the oil lamp
    d.polygon([(505, 560), (515, 500), (525, 560)], fill=FLAME)
    return im


def custom():
    """the Customize World page's portrait frame (646 x 734): a young world being shaped"""
    w, h = 646, 734
    im = Image.new('RGB', (w, h), INK)
    d = ImageDraw.Draw(im)
    d.ellipse([63, 150, 583, 670], fill=SEA)                     # the globe, lower centre
    d.polygon([(150, 300), (280, 250), (330, 380), (240, 470), (170, 420)], fill=LAND)
    d.polygon([(360, 420), (480, 360), (520, 500), (420, 580)], fill=LAND)
    d.ellipse([120, 200, 300, 250], fill=CLOUD)                   # clouds and weather over it
    d.ellipse([380, 260, 540, 310], fill=CLOUD)
    d.ellipse([260, 40, 360, 120], fill=FLAME)                    # the sun's warmth above
    return im


def fame():
    """the Hall of Fame page (1280 x 800): a stone hall plaque; the text block 375..905 x 150..704 stays calm"""
    w, h = 1280, 800
    im = Image.new('RGB', (w, h), INK)
    d = ImageDraw.Draw(im)
    d.rectangle([40, 30, w - 40, h - 30], fill=STONE)            # the plaque
    d.rectangle([40, 30, w - 40, h - 30], outline=GOLD, width=3)
    d.rectangle([52, 42, w - 52, h - 42], outline=GOLD, width=1)
    d.rectangle([375, 150, 905, 704], fill=STONE)                # the calm text block
    for cx in (230, 1050):                                       # a laurel branch at each side
        for i in range(9):
            y = 200 + i * 52
            d.ellipse([cx - 40 - (i % 2) * 20, y, cx + 10 - (i % 2) * 20, y + 26], fill=GOLD)
            d.ellipse([cx + 10 + (i % 2) * 20, y + 14, cx + 60 + (i % 2) * 20, y + 40], fill=GOLD)
    d.ellipse([590, 52, 690, 132], fill=GOLD)                    # a small crest above the text
    return im


def main():
    out = os.path.join(ROOT, 'source', 'ui')
    os.makedirs(out, exist_ok=True)
    for name, fn in (('slots', slots), ('custom', custom), ('fame', fame)):
        p = os.path.join(out, name + '.png')
        fn().save(p)
        print(p)


if __name__ == '__main__':
    main()
