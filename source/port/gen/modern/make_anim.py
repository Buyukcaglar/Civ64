"""make_anim.py - looping frames for accepted Modern assets (MODERN-06, the user's 2026-11-02 requirement of animations
beyond the water), made by code as masked edits of the accepted art; written outside the repository.

    python -I make_anim.py [--frames 24] [--frame-ms 200] [--only ID]

What moves (restrained, host time only; the 1991 game draws these still):

- pic200/city/city: two thin wisps of chimney smoke rise from two roof ridges and drift with the wind, five soft puffs a
  wisp a loop, the two wisps at different phases.  The civ-colour plaque (the tint mask) and every pixel outside the
  smoke columns keep the accepted bytes.

Each animation is defined below by its asset id, its sources in the accepted image's pixels and its columns.  Frames go
to ROOT/anim/<id with '/' as '__'>/NN.png; ROOT/anim/anim.json records per id the accepted file's sha256 (a frame set
made from another version of the art is ignored by build_pack.py), the frame files (relative to ROOT), the frame time
and `interpolate`.  The frames have the accepted image's size; a pixel outside every smoke column is byte-identical
(checked, with the count written to anim.json).

ROOT is codex_batch.ROOT (assets/modern-civ64, git-ignored): the art is derived from the original pictures.
"""
import argparse
import hashlib
import json
import math
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import codex_batch  # noqa: E402

ROOT = codex_batch.ROOT
TAU = 2 * math.pi

# per asset: the smoke wisps, in the pixels of a 480 px image (scaled to the accepted image's size):
# src (x, y) the chimney, top the height the wisp fades at, drift the wind's run to the right, phase, puff radii,
# opacity, colour (0..1)
SPECS = {
    'pic200/city/city': [
        {'src': (130, 112), 'top': 22, 'drift': 26, 'phase': 0.0, 'r0': 10, 'r1': 26, 'alpha': 0.66,
         'rgb': (0.78, 0.78, 0.77)},
        {'src': (368, 146), 'top': 70, 'drift': 20, 'phase': 0.45, 'r0': 9, 'r1': 22, 'alpha': 0.6,
         'rgb': (0.80, 0.79, 0.78)},
    ],
}


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def wisp_alpha(shape, w, p, k):
    """the smoke's coverage (0..1) of one wisp at loop phase p; k image pixels per 480 px unit"""
    h, wd = shape
    y, x = np.mgrid[0:h, 0:wd].astype(np.float32)
    a = np.zeros(shape, np.float32)
    sx, sy = w['src']
    n = 5
    for j in range(n):
        tau = (p + w['phase'] + j / n) % 1.0
        cy = (sy + (w['top'] - sy) * tau) * k
        cx = (sx + w['drift'] * tau ** 1.3 + 2.5 * math.sin(TAU * (1.5 * tau + 0.3 * j))) * k
        r = (w['r0'] + (w['r1'] - w['r0']) * tau) * k
        env = float(smooth(0.0, 0.15, tau) * (1 - tau) ** 1.3)
        d2 = ((x - cx) ** 2 + ((y - cy) * 1.15) ** 2) / (r * r)
        a = 1 - (1 - a) * (1 - w['alpha'] * env * np.exp(-d2))
    a[a < 1.0 / 512] = 0.0
    return a


def frame(base, spec, p):
    """the accepted RGBA (uint8) with the smoke over it at phase p, and the mask of the pixels it may change"""
    k = base.shape[1] / 480.0
    out = base.astype(np.float32) / 255.0
    col = out[..., :3] * out[..., 3:4]                  # premultiplied
    al = out[..., 3].copy()
    for w in spec:
        a = wisp_alpha(base.shape[:2], w, p, k)
        col = np.array(w['rgb'], np.float32) * a[..., None] + col * (1 - a[..., None])
        al = a + al * (1 - a)
    res = np.zeros(base.shape, np.float32)
    nz = al > 1e-6
    res[..., :3][nz] = col[nz] / al[nz][:, None]
    res[..., 3] = al
    res = np.rint(np.clip(res * 255.0, 0, 255)).astype(np.uint8)
    res[res[..., 3] == 0, :3] = 0
    same = np.all(res == base, axis=2) | ((res[..., 3] == 0) & (base[..., 3] == 0))
    res[same] = base[same]
    return res


def column_mask(base, spec, frames):
    """the pixels any frame's smoke may reach (the union of the wisps' coverage over the loop)"""
    k = base.shape[1] / 480.0
    m = np.zeros(base.shape[:2], bool)
    for f in range(frames):
        for w in spec:
            m |= wisp_alpha(base.shape[:2], w, f / frames, k) > 0
    return m


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--frames', type=int, default=24)
    ap.add_argument('--frame-ms', type=int, default=200)
    ap.add_argument('--only')
    a = ap.parse_args()
    led = codex_batch.load(os.path.join(ROOT, 'LEDGER.json'), {'entries': {}})['entries']
    index_path = os.path.join(ROOT, 'anim', 'anim.json')
    index = codex_batch.load(index_path, {})
    for aid, spec in SPECS.items():
        if a.only and aid != a.only:
            continue
        e = led.get(aid)
        if not e or not e.get('file'):
            print('%s: not in the ledger, skipped' % aid)
            continue
        src = os.path.join(ROOT, e['file'])
        data = open(src, 'rb').read()
        base = np.asarray(Image.open(src).convert('RGBA'))
        rel_dir = 'anim/' + aid.replace('/', '__')
        os.makedirs(os.path.join(ROOT, rel_dir), exist_ok=True)
        allowed = column_mask(base, spec, a.frames)
        files = []
        outside = 0
        for f in range(a.frames):
            fr = frame(base, spec, f / a.frames)
            outside += int(np.count_nonzero(np.any(fr[~allowed] != base[~allowed], axis=1)))
            rel = '%s/%02d.png' % (rel_dir, f)
            Image.fromarray(fr, 'RGBA').save(os.path.join(ROOT, rel), compress_level=6)
            files.append(rel)
        if outside:
            sys.exit('%s: %d pixels changed outside the smoke columns' % (aid, outside))
        index[aid] = {'source_sha256': hashlib.sha256(data).hexdigest(), 'source': e['file'], 'files': files,
                      'period_ms': a.frame_ms, 'interpolate': True, 'tool': 'gen/modern/make_anim.py',
                      'changed_region_px': int(np.count_nonzero(allowed)), 'outside_changed_px': outside}
        print('%s: %d frames, %d ms each; region %d px of %d' % (aid, a.frames, a.frame_ms,
                                                                int(np.count_nonzero(allowed)), allowed.size))
    os.makedirs(os.path.dirname(index_path), exist_ok=True)
    codex_batch.save(index_path, index)


if __name__ == '__main__':
    main()
