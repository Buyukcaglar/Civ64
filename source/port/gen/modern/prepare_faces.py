"""prepare_faces.py - a Codex batch that animates an accepted Modern face by image processing only
(templates/faces.md): the leaders' eyes/mouth frames (pic500..513) and the court attendants' poses (pic400..406).

    python -I prepare_faces.py leader 500 [--name faces-500]
    python -I prepare_faces.py court 400 [--name poses-400]

Why: the image service refuses to edit the faces of public figures (leader-500-r1, moderation "public-figure"), so
the frames cannot be painted by editing.  An automatic transfer of the original frames' motion
(make_face_frames.py, tried 2026-11-02) smeared the features: the original pixel frames do not line up with the
painting.  So Codex makes each frame from the painting with its own image processing, looking at the result.

The rectangles are the game's: KDAT (source/leader-face-offsets.json; the mouth 30 rows below the eyes) and GDAT
(source/attendant-pose-offsets.json), at 6 master pixels per original pixel.  The batch is checked and accepted
with codex_batch.py like any other.
"""
import argparse
import json
import os
import shutil
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import codex_batch  # noqa: E402

ROOT = codex_batch.ROOT
M = 6


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('kind', choices=('leader', 'court'))
    ap.add_argument('pic', type=int)
    ap.add_argument('--name')
    a = ap.parse_args()
    led = json.load(open(os.path.join(ROOT, 'LEDGER.json'), encoding='utf-8'))['entries']
    plan = json.load(open(os.path.join(ROOT, 'source/batch-plan.json'), encoding='utf-8'))
    planned = set(x['id'] for b in (plan['batches'] if isinstance(plan, dict) else plan) for x in b['assets'])
    src = os.path.join(ROOT, 'source/shapes/pic%d' % a.pic)
    groups = []     # (painting id, subject, [(frame id, x, y, w, h, source, neutral)])
    if a.kind == 'leader':
        off = json.load(open(os.path.join(ROOT, 'source/leader-face-offsets.json')))['pic%d' % a.pic]
        fr = []
        for part, h in (('eyes', 30), ('mouth', 40)):
            for f in range(14):
                i = 'pic%d/%s/%02d' % (a.pic, part, f)
                if i not in planned or i in led:
                    continue
                fr.append((i, off['x'][f] * M, (off['y'][f] + (30 if part == 'mouth' else 0)) * M, 79 * M, h * M,
                           os.path.join(src, part, '%02d.png' % f), os.path.join(src, part, '00.png')))
        groups.append(('pic%d/body' % a.pic, 'the leader (picture %d)' % a.pic, fr))
    else:
        off = json.load(open(os.path.join(ROOT, 'source/attendant-pose-offsets.json')))['pic%d' % a.pic]
        for k in '0123':
            fr = []
            for f in '012':
                i = 'pic%d/attendant_pose/%s_%s' % (a.pic, k, f)
                if i not in planned or i in led:
                    continue
                x, y = off['%s_%s' % (k, f)]
                fr.append((i, x * M, y * M, 38 * M, 40 * M, os.path.join(src, 'attendant_pose', '%s_%s.png' % (k, f)),
                           os.path.join(src, 'attendant_pose', '%s_0.png' % k)))
            if fr:
                groups.append(('pic%d/attendant/%s' % (a.pic, k), 'court attendant %s of picture %d' % (k, a.pic), fr))
    if len(groups) != 1 and a.kind == 'leader':
        sys.exit('one painting per leader batch')
    # a frame whose original is byte-identical to an earlier one (accepted or in this batch) is not painted again:
    # it is listed in aliases.json and copied with `codex_batch.py alias` once its twin is accepted
    seen, aliases = {}, []
    for i in sorted(led):
        p = os.path.join(src, *i.split('/')[1:]) + '.png'
        if i.startswith('pic%d/' % a.pic) and os.path.exists(p):
            seen.setdefault(Image.open(p).convert('RGBA').tobytes(), i)
    for g in groups:
        keep = []
        for fr in g[2]:
            k = Image.open(fr[5]).convert('RGBA').tobytes()
            if k in seen:
                aliases.append('%s=%s' % (seen[k], fr[0]))
            else:
                seen[k] = fr[0]
                keep.append(fr)
        g[2][:] = keep
    name = a.name or ('faces-%d' % a.pic if a.kind == 'leader' else 'poses-%d' % a.pic)
    d = codex_batch.bdir(name)
    if os.path.exists(d):
        sys.exit('batch exists: ' + d)
    for sub in ('inputs/sources', 'out', 'work'):
        os.makedirs(os.path.join(d, sub))
    rows, expected = [], []
    tpl = open(os.path.join(codex_batch.TEMPLATES, 'faces.md'), encoding='utf-8').read()
    paintings = []
    for gi, (pid, subject, fr) in enumerate(groups):
        if pid not in led:
            sys.exit('painting not accepted yet: ' + pid)
        pn = 'painting.png' if len(groups) == 1 else 'painting-%s.png' % pid.split('/')[-1]
        shutil.copy2(os.path.join(ROOT, led[pid]['file']), os.path.join(d, 'inputs', pn))
        paintings.append((pn, subject))
        for i, x, y, w, h, s, n in fr:
            safe = i.replace('/', '__')
            shutil.copy2(s, os.path.join(d, 'inputs/sources', safe + '.png'))
            nn = 'inputs/neutral-%s' % os.path.basename(os.path.dirname(n)) + '-' + os.path.basename(n)
            shutil.copy2(n, os.path.join(d, nn))
            rows.append('| `%s` | `out/%s.png` | %d, %d, %d, %d on `inputs/%s` | `inputs/sources/%s.png` | compare with '
                        '`%s` |' % (i, safe, x, y, w, h, pn, safe, nn))
            expected.append({'id': i, 'source': 'inputs/sources/%s.png' % safe, 'key_mask': None,
                             'out': 'out/%s.png' % safe, 'w': w, 'h': h, 'alpha': True, 'painting': pid,
                             'rect': [x, y, w, h], 'source_sha256': codex_batch.sha(s)})
    pw, ph = Image.open(os.path.join(d, 'inputs', paintings[0][0])).size
    subject = paintings[0][1] if len(paintings) == 1 else 'the court attendants (one painting each: %s)' % ', '.join(
        '`inputs/%s`' % p for p, _ in paintings)
    prompt = tpl.format(batch=name, count=len(rows), subject=subject, pw=pw, ph=ph, table='\n'.join(rows))
    if len(paintings) > 1:
        prompt = prompt.replace('`inputs/painting.png` is', 'Each attendant has its own painting (the table names '
                                'it); `inputs/painting-K.png` is')
    with open(os.path.join(d, 'prompt.md'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(prompt)
    codex_batch.save(os.path.join(d, 'expected.json'), {'batch': name, 'category': 'leader' if a.kind == 'leader'
                     else 'advisor', 'prepared': codex_batch.now(), 'method': 'image processing only (faces.md)',
                     'anchors': [], 'assets': expected})
    codex_batch.save(os.path.join(d, 'aliases.json'), aliases)
    print(d, len(expected), 'frames,', len(aliases), 'aliases')


if __name__ == '__main__':
    main()
