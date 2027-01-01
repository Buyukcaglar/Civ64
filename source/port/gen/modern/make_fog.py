"""make_fog.py - the Modern unexplored-edge overlays (pic200/fog/dir1, dir3, dir5, dir7), derived without Codex.

    python -I make_fog.py BATCH_DIR

The original darkens a square's edge toward an unexplored neighbour with a dither of black pixels.  The Modern edge is
a soft fall-off to black: alpha 255 at the edge, easing to 0 about 40% into the square, with a low-frequency cloud
noise so that the boundary is not a ruled line.  The noise is a fixed seed and tiles along the edge (its period is the
square), so neighbouring squares join.  Writes out/<name>.png for every asset of the prepared batch's expected.json.
"""
import json
import math
import os
import random
import sys

from PIL import Image


def noise_1d(n, seed, octaves=3):
    """periodic smooth noise of period n, values in about [-1, 1]"""
    rnd = random.Random(seed)
    out = [0.0] * n
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        k = 2 ** (o + 1)
        ph = [rnd.random() * 2 * math.pi for _ in range(k)]
        for i in range(n):
            out[i] += amp * sum(math.sin(2 * math.pi * (j + 1) * i / n + ph[j]) for j in range(k)) / k
        tot += amp
        amp *= 0.5
    return [v / tot for v in out]


def edge(w, h, side, seed):
    depth = 0.40
    along = w if side in ('N', 'S') else h
    wob = noise_1d(along, seed)
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    px = im.load()
    for y in range(h):
        for x in range(w):
            if side == 'N':
                t, i = y / h, x
            elif side == 'S':
                t, i = (h - 1 - y) / h, x
            elif side == 'E':
                t, i = (w - 1 - x) / w, y
            else:
                t, i = x / w, y
            d = depth * (1 + 0.25 * wob[i])
            u = max(0.0, 1 - t / d)
            a = u * u * (3 - 2 * u)            # smoothstep fall-off
            px[x, y] = (6, 8, 12, int(round(255 * a)))
    return im


def main():
    d = sys.argv[1]
    with open(os.path.join(d, 'expected.json'), encoding='utf-8') as f:
        exp = json.load(f)
    sides = {'dir1': 'N', 'dir3': 'E', 'dir5': 'S', 'dir7': 'W'}
    for i, a in enumerate(exp['assets']):
        side = sides[a['id'].rsplit('/', 1)[1]]
        edge(a['w'], a['h'], side, 1000 + i).save(os.path.join(d, a['out']))
        print(a['id'], side)


if __name__ == '__main__':
    main()
