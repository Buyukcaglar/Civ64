"""make_spec.py - a Codex batch spec from a batch of source/batch-plan.json (MODERN-06..11, the protocol of
docs/graphics-mods-modern-custom-plan-20261102.md section 3).

    python -I make_spec.py BATCH [--name NAME] [--anchor PATH]... [--montage CATEGORY]... [--ids ID,ID]

The spec takes the plan batch's assets and template, the category's rules from extras/<category>.md (and
extras/common.md), the given anchors, and for each --montage a sheet of that category's accepted art (the ledger's
files on a grassland tile), written to assets/modern-civ64/anchors/ so later batches of a category see what was
accepted before them.  The spec is written to assets/modern-civ64/specs/NAME.json (NAME defaults to BATCH); the
batch is then prepared with codex_batch.py prepare.
"""
import argparse
import json
import os
import sys

ROOT = 'C:/civ64-work/assets/modern-civ64'
HERE = os.path.dirname(os.path.abspath(__file__))
GRASS = 'C:/civ64-work/assets/refine-request/returned/terrain-v2/tiles/t02_grassland_adj_NESW.png'


def load(p):
    with open(p, encoding='utf-8') as f:
        return json.load(f)


def montage(category, out, exclude=()):
    """the category's accepted art, at most 30 cells in rows of 6, each on the grassland tile when it has alpha"""
    from PIL import Image, ImageDraw
    ledger = load(os.path.join(ROOT, 'LEDGER.json'))
    items = sorted((k, e) for k, e in ledger['entries'].items()
                   if e['category'] == category and k not in exclude)[-30:]
    if not items:
        return None
    cell = 160
    cols = min(6, len(items))
    rows = (len(items) + cols - 1) // cols
    sheet = Image.new('RGB', (cols * cell, rows * (cell + 16)), (30, 34, 29))
    d = ImageDraw.Draw(sheet)
    grass = Image.open(GRASS).convert('RGBA')
    for i, (k, e) in enumerate(items):
        im = Image.open(os.path.join(ROOT, e['file'])).convert('RGBA')
        im.thumbnail((cell - 8, cell - 8), Image.LANCZOS)
        bg = grass.resize(im.size, Image.LANCZOS)
        bg.alpha_composite(im)
        x, y = (i % cols) * cell, (i // cols) * (cell + 16)
        sheet.paste(bg.convert('RGB'), (x + (cell - im.size[0]) // 2, y + 16 + (cell - im.size[1]) // 2))
        d.text((x + 4, y + 2), k, fill=(220, 220, 220))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    sheet.save(out)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('batch')
    ap.add_argument('--name')
    ap.add_argument('--anchor', action='append', default=[])
    ap.add_argument('--montage', action='append', default=[])
    ap.add_argument('--ids')
    ap.add_argument('--mult', type=int, default=None,
                    help='multiplies the output size (default 4 for map art at 4x, so 16x masters; 1 otherwise)')
    ap.add_argument('--note', action='append', default=[], help='ID=TEXT: the subject of an asset, put in its row')
    ap.add_argument('--extra-file', help='a further rules file appended to the extra text')
    a = ap.parse_args()
    plan = load(os.path.join(ROOT, 'source/batch-plan.json'))
    batches = plan['batches'] if isinstance(plan, dict) else plan
    if a.batch == 'any':     # --ids from any plan batches (one category)
        if not a.ids:
            sys.exit('any needs --ids')
        keep = a.ids.split(',')
        found = {x['id']: (pb, x) for pb in batches for x in pb['assets'] if x['id'] in keep}
        if len(found) != len(keep):
            sys.exit('not in the plan: ' + ', '.join(k for k in keep if k not in found))
        b = dict(found[keep[0]][0], assets=[found[k][1] for k in keep])
    else:
        b = next((x for x in batches if x['batch'] == a.batch), None)
    if b is None:
        sys.exit('no batch ' + a.batch)
    name = a.name or a.batch
    spec = dict(b)
    spec['batch'] = name
    if a.ids:
        keep = set(a.ids.split(','))
        spec['assets'] = [x for x in b['assets'] if x['id'] in keep]
    # masters at 16x for map art (the user's 2026-11-02 "why is it low res?"); the game shrinks them at runtime
    mult = a.mult if a.mult is not None else (4 if all(x['w'] <= 160 and x['h'] <= 160 for x in spec['assets'])
                                              else 1)
    if mult != 1:
        spec['assets'] = [dict(x, w=x['w'] * mult, h=x['h'] * mult) for x in spec['assets']]
        spec['mult'] = mult
    anchors = list(a.anchor)
    for c in a.montage:
        m = montage(c, os.path.join(ROOT, 'anchors', '%s-accepted-for-%s.png' % (c, name)),
                    exclude=set(x['id'] for x in spec['assets']))
        if m:
            anchors.insert(0, m)
    spec['anchors'] = anchors
    extra = []
    for f in ('common.md', b['category'] + '.md'):
        p = os.path.join(HERE, 'extras', f)
        if os.path.exists(p):
            with open(p, encoding='utf-8') as fh:
                extra.append(fh.read().strip())
    if a.extra_file:
        with open(a.extra_file, encoding='utf-8') as fh:
            extra.append(fh.read().strip())
    spec['extra'] = '\n\n'.join(extra)
    notes = dict(n.split('=', 1) for n in a.note)
    for x in spec['assets']:
        if x['id'] in notes:
            x['notes'] = notes[x['id']]
    out = os.path.join(ROOT, 'specs', name + '.json')
    if os.path.exists(out):
        sys.exit('spec exists: ' + out)
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(spec, f, indent=1)
    print(out)


if __name__ == '__main__':
    main()
