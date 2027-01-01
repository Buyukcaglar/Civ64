"""codex_batch.py: run Modern art batches through Codex under the consistency protocol.

docs/graphics-mods-modern-custom-plan-20261102.md section 3.  Codex writes only inside a new batch folder (its
sandbox's writable root); accepted art lives elsewhere and is recorded in a hash ledger.

  prepare <spec.json>          make batches/<id>/ with its inputs, prompt.md and expected.json
  run <id> [--timeout S]       codex exec in that folder (prompt from prompt.md), log in run.log
  check <id>                   validate out/*.png against expected.json, write check.json
  accept <id> [asset ...]      copy passing outputs into accepted/, record them in LEDGER.json
  verify                       every ledger entry still has its hash (exit 1 otherwise)

A spec: {"batch": "units-01", "category": "unit", "template": "sprite", "anchors": [paths],
         "style": {"reference": png, "lock": txt} (optional, MODERN-19; default the 2026-10-25 locked style),
         "assets": [{"id": "...", "source": "path.png", "w": 128, "h": 128, "alpha": true,
                     "key_mask": "path.png" | null, "notes": "..."}], "extra": "text for the prompt"}
The root (default C:/civ64-work/assets/modern-civ64) holds batches/, accepted/ and LEDGER.json.
"""
import argparse
import datetime
import hashlib
import json
import os
import shutil
import subprocess
import sys

ROOT = os.environ.get('CIV_MODERN_ROOT', 'C:/civ64-work/assets/modern-civ64')
STYLE = 'C:/civ64-work/assets/refine-request/preferred-style'
CODEX = os.environ.get('CIV_CODEX', r'C:\Program Files\WindowsApps\OpenAI.Codex_26.1027.3384.0_x64__2p2nqsd0c76g0'
                                    r'\app\resources\codex.exe')
TEMPLATES = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'templates')


def now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat(timespec='seconds')


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def load(path, default=None):
    if not os.path.exists(path):
        return default
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def save(path, obj):
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(obj, f, indent=2, ensure_ascii=False)
        f.write('\n')
    os.replace(tmp, path)


def bdir(batch):
    return os.path.join(ROOT, 'batches', batch)


def prepare(spec_path):
    spec = load(spec_path)
    d = bdir(spec['batch'])
    if os.path.exists(d):
        sys.exit('batch exists: ' + d + ' (a batch is never reused; name a new one)')
    for sub in ('inputs/style', 'inputs/anchors', 'inputs/sources', 'out', 'work'):
        os.makedirs(os.path.join(d, sub))
    # MODERN-19: a spec may name its own style authority ({"reference": png, "lock": txt}); the accepted game style
    # of 2026-11-03 (style-reference/accepted-game-style-20261103.png and style-lock-20261103.txt)
    style = spec.get('style') or {}
    shutil.copy2(style.get('reference', os.path.join(STYLE, 'style-reference.png')),
                 os.path.join(d, 'inputs/style/style-reference.png'))
    shutil.copy2(style.get('lock', os.path.join(STYLE, 'style-lock.txt')),
                 os.path.join(d, 'inputs/style/style-lock.txt'))
    anchors = []
    for i, a in enumerate(spec.get('anchors', [])):
        n = 'anchor-%02d-%s' % (i, os.path.basename(a))
        shutil.copy2(a, os.path.join(d, 'inputs/anchors', n))
        anchors.append('inputs/anchors/' + n)
    rows = []
    expected = []
    for a in spec['assets']:
        safe = a['id'].replace('/', '__')
        src = 'inputs/sources/%s.png' % safe
        shutil.copy2(a['source'], os.path.join(d, src))
        km = None
        if a.get('key_mask'):
            km = 'inputs/sources/%s.keymask.png' % safe
            shutil.copy2(a['key_mask'], os.path.join(d, km))
        out = 'out/%s.png' % safe
        expected.append({'id': a['id'], 'source': src, 'key_mask': km, 'out': out, 'w': a['w'], 'h': a['h'],
                         'alpha': bool(a.get('alpha')), 'source_sha256': sha(a['source'])})
        rows.append('| `%s` | `%s` | %dx%d | %s | %s | %s |' % (
            a['id'], src, a['w'], a['h'], 'RGBA, transparent outside the subject' if a.get('alpha') else 'opaque RGB',
            '`%s`' % km if km else '-', a.get('notes', '')))
    with open(os.path.join(TEMPLATES, spec.get('template', 'sprite') + '.md'), encoding='utf-8') as f:
        tpl = f.read()
    prompt = tpl.format(batch=spec['batch'], category=spec['category'],
                        anchors='\n'.join('- `%s`' % a for a in anchors) or '- (none yet: this batch sets them)',
                        table='\n'.join(rows), extra=spec.get('extra', '').strip(), count=len(rows))
    with open(os.path.join(d, 'prompt.md'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(prompt)
    save(os.path.join(d, 'expected.json'), {'batch': spec['batch'], 'category': spec['category'],
                                            'prepared': now(), 'spec': os.path.abspath(spec_path),
                                            'anchors': anchors, 'assets': expected})
    print(d)


def run(batch, timeout):
    d = bdir(batch)
    with open(os.path.join(d, 'prompt.md'), encoding='utf-8') as f:
        prompt = f.read()
    log = open(os.path.join(d, 'run.log'), 'a', encoding='utf-8')
    log.write('== %s start\n' % now())
    log.flush()
    cmd = [CODEX, 'exec', '-s', 'workspace-write', '--skip-git-repo-check', '-C', d, '-']
    try:
        p = subprocess.run(cmd, input=prompt, text=True, encoding='utf-8', stdout=log, stderr=subprocess.STDOUT,
                           cwd=d, timeout=timeout)
        rc = p.returncode
    except subprocess.TimeoutExpired:
        rc = 'timeout'
    log.write('\n== %s end rc=%s\n' % (now(), rc))
    log.close()
    print(batch, 'rc', rc)


def _stats(im):
    """mean lightness and chroma of the opaque pixels (a coarse colour signature)"""
    px = [p for p in im.getdata() if len(p) < 4 or p[3] >= 128]
    if not px:
        return {'n': 0}
    n = len(px)
    lum = sum(0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2] for p in px) / n
    chroma = sum(max(p[:3]) - min(p[:3]) for p in px) / n
    return {'n': n, 'lightness': round(lum, 1), 'chroma': round(chroma, 1)}


SEGMENTS = ('road', 'rail')     # one segment per direction (1 N .. 8 NW), straight from the centre to the edge
SOFT = ('fog', 'effect', 'explosion', 'ornament')  # smoke, gradients and carved relief (MODERN-19) by design: no haze or footprint rule
# sprites the pack draws with `cover` (MODERN-13): their art covers the whole rectangle over the backdrop, so they
# are held to the source's placement (mass centre and extent), not to its exact silhouette
COVER_PARTS = ('frame', 'attendant', 'attendant_pose', 'body')


def is_cover(a):
    """a: an asset (or {'id': ...}); pic200/frame/* are the window-frame tiles, never covers"""
    parts = a['id'].split('/')
    if a['id'].startswith('pic200/icon/citizen/'):
        return True     # MODERN-19: the accepted city view's robed citizens are wider than the 1991 figures' ink
    return len(parts) >= 2 and parts[1] in COVER_PARTS and not (parts[1] == 'frame' and parts[0] == 'pic200')


def _placement_check(src_al, al, r):
    """a cover sprite keeps the source's placement: its alpha's bounding box edges within 12% and its mass centre
    within 6% of the frame's size"""
    import numpy as np
    from PIL import Image
    s = np.array(src_al.resize(al.size, Image.NEAREST)) >= 128
    o = np.array(al) >= 128
    if not s.any() or not o.any():
        return
    h, w = o.shape
    for name, m in (('source', s), ('art', o)):
        ys, xs = np.nonzero(m)
        r[name + '_box'] = [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())]
        r[name + '_centre'] = [round(float(xs.mean()), 1), round(float(ys.mean()), 1)]
    sb, ob = r['source_box'], r['art_box']
    worst = max(abs(sb[0] - ob[0]) / w, abs(sb[2] - ob[2]) / w, abs(sb[1] - ob[1]) / h, abs(sb[3] - ob[3]) / h)
    if worst > 0.12:
        r['problems'].append("placement: the art's extent differs from the source's by %.0f%% of the frame" % (100 * worst))
    dc = max(abs(r['source_centre'][0] - r['art_centre'][0]) / w, abs(r['source_centre'][1] - r['art_centre'][1]) / h)
    if dc > 0.06:
        r['problems'].append('placement: the mass centre moved %.0f%% of the frame' % (100 * dc))


def _segment_check(a, al, r):
    """a road or rail segment covers the frame's centre and touches the middle of its edge (or its corner)"""
    import re
    m = re.search(r'(\d+)$', a['id'])
    w, h = al.size
    cx, cy = w // 2, h // 2
    ends = {1: (cx, 0), 2: (w - 1, 0), 3: (w - 1, cy), 4: (w - 1, h - 1), 5: (cx, h - 1), 6: (0, h - 1),
            7: (0, cy), 8: (0, 0)}
    px = al.load()

    def covered(x, y, rad):
        return any(px[min(w - 1, max(0, x + dx)), min(h - 1, max(0, y + dy))] >= 128
                   for dx in range(-rad, rad + 1) for dy in range(-rad, rad + 1))
    if not covered(cx, cy, 2):
        r['problems'].append('the segment does not cover the centre')
    if m and int(m.group(1)) in ends and not covered(*ends[int(m.group(1))], 3):
        r['problems'].append('the segment does not reach its edge point %s' % (ends[int(m.group(1))],))


def _match_check(d, a, im, r):
    """a remaster (make_remaster.py) shrunk back to the accepted size must equal the accepted image: mean absolute
    difference of premultiplied RGB and of alpha, each at most 4 of 255, and the same for the tint mask"""
    from PIL import Image

    def diff(new, ref):
        small = new.resize(ref.size, Image.LANCZOS)
        n, f = list(small.getdata()), list(ref.getdata())
        if new.mode == 'RGBA':
            rgb = sum(abs(x[c] * x[3] - y[c] * y[3]) / 255 for x, y in zip(n, f) for c in range(3)) / (3 * len(n))
            al = sum(abs(x[3] - y[3]) for x, y in zip(n, f)) / len(n)
            return rgb, al
        if new.mode == 'L':
            return sum(abs(x - y) for x, y in zip(n, f)) / len(n), 0.0
        return sum(abs(x[c] - y[c]) for x, y in zip(n, f) for c in range(3)) / (3 * len(n)), 0.0
    ref = Image.open(os.path.join(d, a['match']))
    rgb, al = diff(im.convert(ref.mode if ref.mode in ('RGBA', 'RGB') else 'RGBA'), ref)
    r['match_mad'] = [round(rgb, 2), round(al, 2)]
    if rgb > 4 or al > 4:
        r['problems'].append('differs from the accepted image (mean abs diff rgb %.1f, alpha %.1f)' % (rgb, al))
    if a.get('match_tint'):
        tp = os.path.join(d, a['out'][:-4] + '.tint.png')
        if not os.path.exists(tp):
            r['problems'].append('tint mask missing')
        else:
            tref = Image.open(os.path.join(d, a['match_tint'])).convert('L')
            t, _ = diff(Image.open(tp).convert('L'), tref)
            r['match_tint_mad'] = round(t, 2)
            if t > 6:
                r['problems'].append('tint mask differs from the accepted one (mean abs diff %.1f)' % t)


def check(batch):
    from PIL import Image
    d = bdir(batch)
    exp = load(os.path.join(d, 'expected.json'))
    results = []
    for a in exp['assets']:
        r = {'id': a['id'], 'out': a['out'], 'problems': []}
        p = os.path.join(d, a['out'])
        if not os.path.exists(p):
            r['problems'].append('missing')
            results.append(r)
            continue
        im = Image.open(p)
        r['size'] = im.size
        r['mode'] = im.mode
        if im.size != (a['w'], a['h']):
            r['problems'].append('size %dx%d, expected %dx%d' % (im.size + (a['w'], a['h'])))
        if a['alpha']:
            if im.mode != 'RGBA':
                r['problems'].append('no alpha channel')
            else:
                al = im.getchannel('A')
                hist = al.histogram()
                total = sum(hist)
                # alpha 224..254 is the generator's near-opaque body, made opaque by accept (snap_alpha); haze is
                # what stays see-through: edges, the ring and soft shadows reach about 8%
                part = sum(hist[1:224]) / total if total else 0
                r['alpha_partial'] = round(part, 4)
                r['alpha_near_opaque'] = round(sum(hist[224:255]) / total if total else 0, 4)
                if part > 0.12 and exp['category'] not in SOFT:
                    r['problems'].append('semi-transparent haze: %.1f%% of pixels' % (part * 100))
                if exp['category'] in SEGMENTS:
                    _segment_check(a, al, r)
                    continue_footprint = False
                elif exp['category'] in SOFT:
                    continue_footprint = False
                else:
                    continue_footprint = not a.get('match')   # a remaster is judged by _match_check
                # silhouette: the new art stays inside the source footprint, dilated by the scale
                if continue_footprint:
                    src = Image.open(os.path.join(d, a['source'])).convert('RGBA')
                    sm = src.getchannel('A').resize(im.size, Image.NEAREST)
                    from PIL import ImageFilter
                    k = max(3, (im.size[0] // max(1, src.size[0])) * 2 + 1)
                    grown = sm.filter(ImageFilter.MaxFilter(k if k % 2 else k + 1))
                    outside = sum(1 for o, g in zip(al.getdata(), grown.getdata()) if o >= 128 and g < 128)
                    inside = sum(1 for o in al.getdata() if o >= 128)
                    r['outside_footprint'] = outside
                    if is_cover(a):
                        r['cover'] = True     # outside_footprint is informative only: placement decides
                        _placement_check(src.getchannel('A'), al, r)
                    elif inside and outside / inside > 0.03:
                        r['problems'].append('%.1f%% of the art lies outside the source footprint' % (100 * outside / inside))
        elif im.mode == 'RGBA' and im.getchannel('A').getextrema()[0] < 255:
            r['problems'].append('opaque asset has transparent pixels')
        if a.get('match'):
            _match_check(d, a, im, r)
        r['stats'] = _stats(im.convert('RGBA'))
        r['sha256'] = sha(p)
        r['ok'] = not r['problems']
        results.append(r)
    save(os.path.join(d, 'check.json'), {'checked': now(), 'results': results})
    bad = [r for r in results if r['problems']]
    for r in results:
        print('%-50s %s' % (r['id'], 'ok' if not r['problems'] else '; '.join(r['problems'])))
    print('%d of %d pass' % (len(results) - len(bad), len(results)))


def snap_alpha(src, dst):
    """copies src to dst with alpha 224..254 made 255 (the generator leaves bodies slightly see-through); other
    pixels and every opaque image are copied unchanged"""
    from PIL import Image
    im = Image.open(src)
    if im.mode != 'RGBA':
        shutil.copy2(src, dst)
        return
    a = im.getchannel('A').point(lambda v: 255 if v >= 224 else v)
    im.putalpha(a)
    im.save(dst, optimize=True)


def accept(batch, ids, replace_reason, waive=''):
    d = bdir(batch)
    chk = load(os.path.join(d, 'check.json'))
    exp = load(os.path.join(d, 'expected.json'))
    ledger_path = os.path.join(ROOT, 'LEDGER.json')
    ledger = load(ledger_path, {'entries': {}})
    for r in chk['results']:
        if ids and r['id'] not in ids:
            continue
        if not r.get('ok') and not waive:
            print('skip (not passing):', r['id'])
            continue
        src = os.path.join(d, r['out'])
        if sha(src) != r['sha256']:
            sys.exit('output changed after check: ' + r['id'])
        dst = os.path.join(ROOT, 'accepted', exp['category'], r['id'].replace('/', '__') + '.png')
        old = ledger['entries'].get(r['id'])
        if old and not replace_reason:
            print('skip (already accepted; pass --replace REASON):', r['id'])
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if old:     # the replaced file stays retrievable by its hash
            keep = os.path.join(ROOT, 'accepted', '_replaced')
            os.makedirs(keep, exist_ok=True)
            for f, h in ((old['file'], old['sha256']), (old.get('tint'), old.get('tint_sha256'))):
                if f and h and os.path.exists(os.path.join(ROOT, f)):
                    shutil.copy2(os.path.join(ROOT, f), os.path.join(keep, h + '.png'))
        snap_alpha(src, dst)
        entry = {'file': os.path.relpath(dst, ROOT).replace('\\', '/'), 'sha256': sha(dst),
                 'batch_sha256': r['sha256'], 'batch': batch, 'category': exp['category'], 'accepted': now(),
                 'replaces': old['sha256'] if old else None, 'reason': replace_reason or None}
        if not r.get('ok'):
            entry['waived'] = {'problems': r['problems'], 'reason': waive}
        tint = src[:-4] + '.tint.png'
        if os.path.exists(tint):
            tdst = dst[:-4] + '.tint.png'
            shutil.copy2(tint, tdst)
            entry['tint'] = os.path.relpath(tdst, ROOT).replace('\\', '/')
            entry['tint_sha256'] = sha(tdst)
        ledger['entries'][r['id']] = entry
        print('accepted', r['id'])
    save(ledger_path, ledger)


def alias(pairs):
    """SRC=DST: an asset whose source is byte-identical to an accepted one's takes the same art (its own copy, so
    the pack keeps one file per id); refused unless the two exported sources are identical"""
    from PIL import Image
    ledger_path = os.path.join(ROOT, 'LEDGER.json')
    ledger = load(ledger_path, {'entries': {}})
    for p in pairs:
        s, t = p.split('=', 1)
        e = ledger['entries'].get(s)
        if not e:
            sys.exit('not accepted: ' + s)
        if t in ledger['entries']:
            print('skip (already accepted):', t)
            continue
        ims = [Image.open(os.path.join(ROOT, 'source/shapes', x + '.png')).convert('RGBA') for x in (s, t)]
        if ims[0].size != ims[1].size or ims[0].tobytes() != ims[1].tobytes():
            sys.exit('sources differ: %s %s' % (s, t))
        dst = os.path.join(ROOT, 'accepted', e['category'], t.replace('/', '__') + '.png')
        shutil.copy2(os.path.join(ROOT, e['file']), dst)
        entry = dict(e, file=os.path.relpath(dst, ROOT).replace('\\', '/'), sha256=sha(dst), alias_of=s,
                     accepted=now(), replaces=None, reason='source identical to ' + s)
        if e.get('tint'):
            tdst = dst[:-4] + '.tint.png'
            shutil.copy2(os.path.join(ROOT, e['tint']), tdst)
            entry['tint'] = os.path.relpath(tdst, ROOT).replace('\\', '/')
            entry['tint_sha256'] = sha(tdst)
        ledger['entries'][t] = entry
        print('alias', t, '=', s)
    save(ledger_path, ledger)


def verify():
    ledger = load(os.path.join(ROOT, 'LEDGER.json'), {'entries': {}})
    bad = 0
    for k, e in sorted(ledger['entries'].items()):
        p = os.path.join(ROOT, e['file'])
        if not os.path.exists(p) or sha(p) != e['sha256']:
            print('CHANGED', k, e['file'])
            bad += 1
    print('ledger: %d entries, %d changed' % (len(ledger['entries']), bad))
    sys.exit(1 if bad else 0)


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest='cmd', required=True)
    sub.add_parser('prepare').add_argument('spec')
    r = sub.add_parser('run')
    r.add_argument('batch')
    r.add_argument('--timeout', type=int, default=5400)
    sub.add_parser('check').add_argument('batch')
    a = sub.add_parser('accept')
    a.add_argument('batch')
    a.add_argument('ids', nargs='*')
    a.add_argument('--replace', default='')
    a.add_argument('--waive', default='', help="REASON: accept the named ids although check reported problems "
                   "(a reviewed exception, recorded in the ledger); needs ids")
    sub.add_parser('alias').add_argument('pairs', nargs='+', help='SRC=DST asset ids')
    sub.add_parser('verify')
    o = ap.parse_args()
    if o.cmd == 'prepare':
        prepare(o.spec)
    elif o.cmd == 'run':
        run(o.batch, o.timeout)
    elif o.cmd == 'check':
        check(o.batch)
    elif o.cmd == 'accept':
        if o.waive and not o.ids:
            sys.exit('--waive needs the ids it applies to')
        accept(o.batch, o.ids, o.replace, o.waive)
    elif o.cmd == 'alias':
        alias(o.pairs)
    else:
        verify()


if __name__ == '__main__':
    main()
