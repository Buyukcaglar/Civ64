"""review_sheet.py - a review sheet of a batch: each asset's source (enlarged, nearest) beside its output, sprites
over the grassland tile, opaque pictures as they are.

    python -I review_sheet.py BATCH OUT.png [--cell 160]
"""
import argparse
import json
import os

from PIL import Image, ImageDraw

ROOT = 'C:/civ64-work/assets/modern-civ64'
GRASS = 'C:/civ64-work/assets/refine-request/returned/terrain-v2/tiles/t02_grassland_adj_NESW.png'


def fit(im, w, h, resample):
    s = min(w / im.size[0], h / im.size[1])
    return im.resize((max(1, int(im.size[0] * s)), max(1, int(im.size[1] * s))), resample)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('batch')
    ap.add_argument('out')
    ap.add_argument('--cell', type=int, default=160)
    a = ap.parse_args()
    d = os.path.join(ROOT, 'batches', a.batch)
    with open(os.path.join(d, 'expected.json'), encoding='utf-8') as f:
        exp = json.load(f)
    c = a.cell
    cols = 2
    rows = (len(exp['assets']) + cols - 1) // cols
    sheet = Image.new('RGB', (cols * (2 * c + 12), rows * (c + 18)), (36, 38, 36))
    dr = ImageDraw.Draw(sheet)
    grass = Image.open(GRASS).convert('RGBA')
    for i, x in enumerate(exp['assets']):
        x0, y0 = (i % cols) * (2 * c + 12), (i // cols) * (c + 18)
        dr.text((x0 + 4, y0 + 2), x['id'], fill=(255, 230, 120))
        for j, (p, rs) in enumerate(((x['source'], Image.NEAREST), (x['out'], Image.LANCZOS))):
            fp = os.path.join(d, p)
            if not os.path.exists(fp):
                continue
            im = fit(Image.open(fp).convert('RGBA'), c, c, rs)
            if x.get('alpha'):
                bg = grass.resize(im.size, Image.LANCZOS)
                bg.alpha_composite(im)
                im = bg
            sheet.paste(im.convert('RGB'), (x0 + j * (c + 4), y0 + 16))
    sheet.save(a.out)
    print(a.out)


if __name__ == '__main__':
    main()
