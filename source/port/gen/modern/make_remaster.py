"""make_remaster.py - a Codex batch that re-delivers accepted art at a higher resolution (the user's 2026-11-02
question "why is it low res?": map art was delivered at 4x, 120 px a unit, downscaled from about 1254 px
generations; masters are now 16x, 480 px a unit).

    python -I make_remaster.py NAME --mult 4 ID [ID...]
    python -I make_remaster.py NAME --mult 4 --category unit

For each accepted id (assets/modern-civ64/LEDGER.json) the batch gets the accepted image and tint mask
(inputs/accepted/), and every large image and record of the batch that produced it, and of the batches whose
replacements led to it (inputs/raw/<batch>/).  Codex repeats the finishing of the full-resolution generation at
mult times the accepted size; it never paints.  The checker (codex_batch.py check) shrinks each output back to the
accepted size and compares it ('match' in expected.json), so a remaster that differs from what was accepted fails.
"""
import argparse
import hashlib
import json
import os
import shutil
import sys

ROOT = 'C:/civ64-work/assets/modern-civ64'
HERE = os.path.dirname(os.path.abspath(__file__))


def load(p, default=None):
    if default is not None and not os.path.exists(p):
        return default
    with open(p, encoding='utf-8') as f:
        return json.load(f)


def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        h.update(f.read())
    return h.hexdigest()


def main():
    from PIL import Image
    ap = argparse.ArgumentParser()
    ap.add_argument('name')
    ap.add_argument('ids', nargs='*')
    ap.add_argument('--category')
    ap.add_argument('--mult', type=int, default=4)
    a = ap.parse_args()
    ledger = load(os.path.join(ROOT, 'LEDGER.json'))
    ids = list(a.ids) or sorted(k for k, e in ledger['entries'].items() if e['category'] == a.category)
    if not ids:
        sys.exit('no ids')
    d = os.path.join(ROOT, 'batches', a.name)
    if os.path.exists(d):
        sys.exit('batch exists: ' + d)
    for sub in ('inputs/accepted', 'inputs/raw', 'out', 'work'):
        os.makedirs(os.path.join(d, sub))
    rows, expected, raw_batches = [], [], set()
    cats = set()
    for i in ids:
        e = ledger['entries'][i]
        cats.add(e['category'])
        safe = i.replace('/', '__')
        acc = 'inputs/accepted/%s.png' % safe
        shutil.copy2(os.path.join(ROOT, e['file']), os.path.join(d, acc))
        tint = None
        if e.get('tint'):
            tint = 'inputs/accepted/%s.tint.png' % safe
            shutil.copy2(os.path.join(ROOT, e['tint']), os.path.join(d, tint))
        w, h = Image.open(os.path.join(d, acc)).size
        hist = [e['batch']]
        # the ledger keeps one entry per id; earlier batches of the same id are named by the replacement reasons
        for b in os.listdir(os.path.join(ROOT, 'batches')):
            ex = os.path.join(ROOT, 'batches', b, 'expected.json')
            if b != e['batch'] and os.path.exists(ex) and any(x['id'] == i for x in load(ex)['assets']):
                hist.append(b)
        raw_batches.update(hist)
        out = 'out/%s.png' % safe
        expected.append({'id': i, 'source': acc, 'key_mask': None, 'out': out, 'w': w * a.mult, 'h': h * a.mult,
                         'alpha': Image.open(os.path.join(d, acc)).mode == 'RGBA', 'source_sha256': e['sha256'],
                         'match': acc, 'match_tint': tint})
        rows.append('| `%s` | `%s` | %s | %dx%d | %s | batches %s |' % (
            i, acc, '`%s`' % tint if tint else '-', w * a.mult, h * a.mult, e['batch'],
            ', '.join('`inputs/raw/%s/`' % b for b in hist)))
    for b in sorted(raw_batches):
        src = os.path.join(ROOT, 'batches', b)
        dst = os.path.join(d, 'inputs/raw', b)
        os.makedirs(dst)
        for sub in ('work', 'out'):
            p = os.path.join(src, sub)
            if not os.path.isdir(p):
                continue
            for f in os.listdir(p):
                fp = os.path.join(p, f)
                if f.lower().endswith(('.md', '.json', '.txt', '.py')):
                    shutil.copy2(fp, os.path.join(dst, sub + '-' + f))
                elif f.lower().endswith('.png'):
                    try:
                        big = max(Image.open(fp).size) >= 400
                    except Exception:
                        big = False
                    if big:
                        shutil.copy2(fp, os.path.join(dst, sub + '-' + f))
        for f in ('prompt.md', 'expected.json'):
            if os.path.exists(os.path.join(src, f)):
                shutil.copy2(os.path.join(src, f), os.path.join(dst, f))
    with open(os.path.join(HERE, 'templates', 'remaster.md'), encoding='utf-8') as f:
        tpl = f.read()
    prompt = tpl.format(batch=a.name, mult=a.mult, count=len(rows), table='\n'.join(rows))
    with open(os.path.join(d, 'prompt.md'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(prompt)
    with open(os.path.join(d, 'expected.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump({'batch': a.name, 'category': cats.pop() if len(cats) == 1 else 'mixed', 'remaster': a.mult,
                   'assets': expected}, f, indent=1)
    print(d)


if __name__ == '__main__':
    main()
