"""make_coast.py - MODERN-20: the ocean quarter pieces of picture 200 as pack assets, cut from the accepted Modern
terrain sheet (no Codex: the art exists and is accepted, terrain-v2).

    python -I make_coast.py spec [--batch NAME]      specs/NAME.json (default coast-quarters-01) for codex_batch prepare
    python -I make_coast.py make BATCH_DIR           out/<id>.png of the prepared batch, from the terrain sheet
    python -I make_coast.py anim                     anim/<id>/NN.png and anim/anim.json entries for the accepted ones

Why (docs/modern-performance.md 7, the classic map patch between World Map and Status): the core draws an ocean
square's coast quarters by the key's coast field (RenderTileFromKey 1118:0000, pmap_win.c mw_key).  On an ocean
square whose known-improvement layer has a road or railroad (land flooded by global warming keeps its roads), the
key carries the road connections in that field instead, and the core draws the quarter pieces those bits select.
The probes' bare tile (the improvements cleared) has the true coast there, so those pixels keep their picture claims
(pic200 (640 + 32 n, 352) and (656 + 32 n, 368), the quarter sets n = 0..7) and the pack had no asset for them: the
classic pieces showed.  (Since F360, 2026-11-06, core/seakey.h: the core keeps an Ocean road square's land mask in an
extended key and draws the square's own coast quarters, which equal the bare tile's: Ocean road squares no longer use
these assets.)  Each quarter piece becomes an asset of its 16 x 16 rectangle (an instance covers only its own
quarter, never the square's other quarters, which stay the terrain composite of the bare key).

The art is the terrain composite's own: the sheet's cell (row 13, column n) (terrain-definitions.json: ocean quarter
set n), the quarter at the piece's own place in the cell (the composite reads the same quarter, pmod_comp.c
tile_layers / the composites), over black as the composite draws it, 256 x 256 (the sheet's 512 px cell).  The
water's animation (the sheet's anim/ frames, packed, cells.json) is cut the same way into frames with the same
period and cross-fade, so the pieces move in step with the water around them (both run on host time from 0).
"""
import argparse
import hashlib
import json
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import codex_batch  # noqa: E402
from build_pack import newest_terrain  # noqa: E402

ROOT = codex_batch.ROOT
Image.MAX_IMAGE_PIXELS = None
ROW = 13                         # the sheet row of the ocean quarter sets (terrain-definitions.json row_layout)
QUARTERS = (('TL', 0, 0), ('TR', 1, 0), ('BR', 1, 1), ('BL', 0, 1))


def ids():
    return ['pic200/coast/quarters_%d/%s' % (n, q) for n in range(8) for q, _, _ in QUARTERS]


def piece(aid):
    """(set n, quarter column, quarter row) of an asset id"""
    n = int(aid.split('/')[2].split('_')[1])
    q = aid.split('/')[3]
    for name, qx, qy in QUARTERS:
        if name == q:
            return n, qx, qy
    raise ValueError(aid)


def over_black(im):
    bg = Image.new('RGBA', im.size, (0, 0, 0, 255))
    return Image.alpha_composite(bg, im.convert('RGBA')).convert('RGB')


def cmd_spec(batch):
    assets = []
    for aid in ids():
        n, qx, qy = piece(aid)
        assets.append({'id': aid, 'source': os.path.join(ROOT, 'source', 'shapes', aid + '.png').replace('\\', '/'),
                       'w': 256, 'h': 256, 'alpha': False, 'key_mask': None,
                       'notes': 'ocean quarter set %d, %s quarter: the terrain sheet cell (%d, %d)' % (
                           n, aid.split('/')[3], n, ROW)})
    spec = {'batch': batch, 'category': 'coast', 'subkind': 'quarter', 'template': 'sprite', 'frame_group': None,
            'frames_from_base': False, 'assets': assets,
            'extra': 'Made by code (gen/modern/make_coast.py make), not by Codex: cut from the accepted terrain sheet.'}
    path = os.path.join(ROOT, 'specs', batch + '.json')
    if os.path.exists(path):
        sys.exit('spec exists: ' + path)
    codex_batch.save(path, spec)
    print(path)


def sheet_cell(terrain):
    sh = Image.open(os.path.join(terrain, 'terrain-sheet.png'))
    tm = codex_batch.load(os.path.join(terrain, 'manifest.json'), {})
    c = tm.get('cell_size', 512)
    if sh.size[0] < 8 * c or sh.size[1] < (ROW + 1) * c:
        sys.exit('the terrain sheet has no row %d' % ROW)
    return sh, c


def cmd_make(bdir):
    terrain = newest_terrain()
    sh, c = sheet_cell(terrain)
    exp = codex_batch.load(os.path.join(bdir, 'expected.json'))
    h = c // 2
    for a in exp['assets']:
        n, qx, qy = piece(a['id'])
        im = over_black(sh.crop((n * c + qx * h, ROW * c + qy * h, n * c + qx * h + h, ROW * c + qy * h + h)))
        if im.size != (a['w'], a['h']):
            im = im.resize((a['w'], a['h']), Image.LANCZOS)
        im.save(os.path.join(bdir, a['out']), optimize=True)
        print(a['out'])
    with open(os.path.join(bdir, 'made-by.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('gen/modern/make_coast.py make (MODERN-20) from %s/terrain-sheet.png row %d, %s\n' % (
            terrain.replace('\\', '/'), ROW, codex_batch.now()))


def cmd_anim():
    terrain = newest_terrain()
    sh, c = sheet_cell(terrain)
    spec = codex_batch.load(os.path.join(terrain, 'anim', 'cells.json'))
    cells = [tuple(x) for x in spec['cells']]
    cols = spec['columns']
    nfr = spec['frames']
    period = spec['period_ms'] // nfr
    led = codex_batch.load(os.path.join(ROOT, 'LEDGER.json'), {'entries': {}})['entries']
    anim_path = os.path.join(ROOT, 'anim', 'anim.json')
    anims = codex_batch.load(anim_path, {})
    frames = [Image.open(os.path.join(terrain, 'anim', 'water-%02d.png' % k)) for k in range(nfr)]
    h = c // 2
    done = 0
    for aid in ids():
        e = led.get(aid)
        if not e:
            print('not accepted (skipped):', aid)
            continue
        n, qx, qy = piece(aid)
        if (n, ROW) not in cells:
            print('not animated in the sheet (no frames):', aid)
            continue
        k = cells.index((n, ROW))
        fx, fy = (k % cols) * c, (k // cols) * c
        acc = Image.open(os.path.join(ROOT, e['file']))
        safe = aid.replace('/', '__')
        d = os.path.join(ROOT, 'anim', safe)
        os.makedirs(d, exist_ok=True)
        files = []
        for i, fr in enumerate(frames):
            im = over_black(fr.crop((fx + qx * h, fy + qy * h, fx + qx * h + h, fy + qy * h + h)))
            if im.size != acc.size:
                im = im.resize(acc.size, Image.LANCZOS)
            rel = 'anim/%s/%02d.png' % (safe, i)
            im.save(os.path.join(ROOT, rel), optimize=True)
            files.append(rel)
        with open(os.path.join(ROOT, e['file']), 'rb') as f:
            src_sha = hashlib.sha256(f.read()).hexdigest()
        anims[aid] = {'source_sha256': src_sha, 'source': e['file'], 'files': files, 'period_ms': period,
                      'interpolate': True, 'made_by': 'gen/modern/make_coast.py anim (MODERN-20), the water frames '
                      'of %s' % terrain.replace('\\', '/')}
        done += 1
    codex_batch.save(anim_path, anims)
    print('%d assets with %d frames each (period %d ms)' % (done, nfr, period))


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest='cmd', required=True)
    s = sub.add_parser('spec')
    s.add_argument('--batch', default='coast-quarters-01')
    sub.add_parser('make').add_argument('batch_dir')
    sub.add_parser('anim')
    a = ap.parse_args()
    if a.cmd == 'spec':
        cmd_spec(a.batch)
    elif a.cmd == 'make':
        cmd_make(a.batch_dir)
    else:
        cmd_anim()


if __name__ == '__main__':
    main()
