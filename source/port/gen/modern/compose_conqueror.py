"""compose_conqueror.py - the conqueror ending (pic5591) from the Modern wall and the accepted leader portraits
(MODERN-10).

    python -I compose_conqueror.py WALL OUT

pic5591 is a golden wall and text panel (source x 0..510) beside a strip of fourteen small leader portraits (3
columns x 5 rows of 44 x 53 source-pixel cells at x 511/557/602, y 0/55/110/165/220; the last column is 43 wide,
the picture being 645 wide).  The portraits must look like the leaders the game shows elsewhere, so they are not
painted again: each cell is cut from that leader's accepted Modern body (LEDGER `picNNN/body`) around the head and
laid on the cell's own backdrop colour (the commonest colour of its 2-pixel border).  WALL is the Modern wall
painted without portraits (batch ending-01-wall: the strip plain black), scaled to the picture's master size.

A leader without accepted Modern art (pic502, refused by the image service as a public figure) keeps its original
cell, smoothly enlarged.  The cells are read in row order: 500 501 502 / 507 508 509 / 503 504 505 / 510 511 512 /
506 513 (the source's own arrangement); the cell after 513 and the strip below the grid stay black.
"""
import json
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import codex_batch  # noqa: E402

ROOT = codex_batch.ROOT
XS, YS = (511, 557, 602), (0, 55, 110, 165, 220)
ORDER = [500, 501, 502, 507, 508, 509, 503, 504, 505, 510, 511, 512, 506, 513]
SRC_W, CELL_W, CELL_H = 645, 44, 53
ZOOM = {503: 0.62, 505: 0.8}         # a headdress (Shaka) or a spear (Genghis) widens the head estimate
DX = {505: -0.08}


def backdrop(cell):
    c = np.array(cell)
    border = np.concatenate([c[:2].reshape(-1, 3), c[-2:].reshape(-1, 3), c[:, :2].reshape(-1, 3),
                             c[:, -2:].reshape(-1, 3)])
    vals, cnt = np.unique(border, axis=0, return_counts=True)
    return tuple(int(v) for v in vals[cnt.argmax()])


def head_cell(body, pic, cw, ch, bg):
    """the accepted body cropped around the head (found from the alpha of its top 28%) to cw x ch on bg"""
    al = np.array(body.getchannel('A')) > 128
    ys, xs = np.nonzero(al)
    top, h_all = ys.min(), ys.max() - ys.min()
    hx = np.nonzero(al[top: top + int(h_all * 0.28)])[1]
    head_cx = float(np.median(hx))
    w = (np.percentile(hx, 95) - np.percentile(hx, 5)) * 1.3 * ZOOM.get(pic, 1.0)
    h = w * ch / cw
    x0 = head_cx - w / 2 + DX.get(pic, 0.0) * w
    y0 = top + (h_all * 0.05 if pic in ZOOM else -h * 0.04)
    crop = body.crop((int(x0), int(y0), int(x0 + w), int(y0 + h))).resize((cw, ch), Image.LANCZOS)
    tile = Image.new('RGBA', (cw, ch), bg + (255,))
    tile.alpha_composite(crop)
    return tile.convert('RGB')


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    led = codex_batch.load(os.path.join(ROOT, 'LEDGER.json'))['entries']
    man = {x['id']: x for x in codex_batch.load(os.path.join(ROOT, 'source', 'manifest.json'))['assets']}
    src = Image.open(os.path.join(ROOT, 'source', man['pic5591/picture']['files']['png'])).convert('RGB')
    wall = Image.open(sys.argv[1]).convert('RGB')
    k = wall.size[0] / SRC_W
    out = wall.copy()
    # the strip, black, then the cells
    out.paste((0, 0, 0), (round(XS[0] * k), 0, wall.size[0], wall.size[1]))
    report = []
    for i, pic in enumerate(ORDER):
        cx, cy = XS[i % 3], YS[i // 3]
        cw = min(CELL_W, SRC_W - cx)
        cell = src.crop((cx, cy, cx + cw, cy + CELL_H))
        x, y = round(cx * k), round(cy * k)
        size = (round((cx + cw) * k) - x, round((cy + CELL_H) * k) - y)
        e = led.get('pic%d/body' % pic)
        if e is None:
            out.paste(cell.resize(size, Image.LANCZOS), (x, y))
            report.append('pic%d: original cell (no accepted Modern body)' % pic)
            continue
        body = Image.open(os.path.join(ROOT, e['file'])).convert('RGBA')
        out.paste(head_cell(body, pic, size[0], size[1], backdrop(cell)), (x, y))
        report.append('pic%d: from %s' % (pic, e['file']))
    out.save(sys.argv[2])
    print('\n'.join(report))
    print('%s: %dx%d' % (sys.argv[2], out.size[0], out.size[1]))


if __name__ == '__main__':
    main()
