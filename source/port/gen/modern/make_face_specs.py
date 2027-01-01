"""make_face_specs.py - batch specs for the animated faces: the leaders (pic500..513: body, eyes, mouth) and the
courts (pic400..406: court, attendants, attendant poses), with each frame's rectangle on its figure in the notes.

    python -I make_face_specs.py leader 500 [--name leader-500-r1]
    python -I make_face_specs.py court 400 [--name court-400-r1]

The rectangles come from the game's own resources (civdata0.rsc): KDAT 0x80 + portrait (per-frame face x, y on
the body; the mouth 30 rows below the eyes) and GDAT 0x80 + court style (per attendant and mood: the head's x, y
on the attendant), both read by DrawLeaderAnimationFrame 1160:2EE0 (docs/subsystems/graphics.md 4.17), saved to
source/leader-face-offsets.json and source/attendant-pose-offsets.json.  Masters are 6x (make_spec --mult 2 of
the plan's 3x); the court picture stays at the plan's 1536x960.  Frames are RGBA: the game draws them keyed.
"""
import argparse
import json
import os
import subprocess
import sys

ROOT = 'C:/civ64-work/assets/modern-civ64'
HERE = os.path.dirname(os.path.abspath(__file__))
M = 6


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('kind', choices=('leader', 'court'))
    ap.add_argument('pic', type=int)
    ap.add_argument('--name')
    a = ap.parse_args()
    plan = json.load(open(os.path.join(ROOT, 'source/batch-plan.json'), encoding='utf-8'))
    batches = plan['batches'] if isinstance(plan, dict) else plan
    ids = [x['id'] for b in batches for x in b['assets'] if x['id'].startswith('pic%d/' % a.pic)]
    notes = []
    if a.kind == 'leader':
        off = json.load(open(os.path.join(ROOT, 'source/leader-face-offsets.json')))['pic%d' % a.pic]
        for i in ids:
            part = i.split('/')[1]
            if part == 'body':
                notes.append('%s=the portrait; the frames below are cut from it' % i)
                continue
            f = int(i.split('/')[2])
            x, y = off['x'][f] * M, (off['y'][f] + (30 if part == 'mouth' else 0)) * M
            h = 180 if part == 'eyes' else 240
            notes.append('%s=%s frame %d: the body rectangle x %d..%d, y %d..%d' % (i, part, f, x, x + 474, y, y + h))
    else:
        off = json.load(open(os.path.join(ROOT, 'source/attendant-pose-offsets.json')))['pic%d' % a.pic]
        for i in ids:
            if '/attendant_pose/' in i:
                kf = i.split('/')[-1]
                x, y = off[kf]
                notes.append('%s=attendant %s, mood %s: the rectangle x %d..%d, y %d..%d of attendant/%s'
                             % (i, kf[0], kf[2], x * M, x * M + 228, y * M, y * M + 240, kf[0]))
    name = a.name or '%s-%d' % (a.kind, a.pic)
    args = [sys.executable, '-I', os.path.join(HERE, 'make_spec.py'), 'any', '--name', name, '--ids', ','.join(ids),
            '--mult', '2', '--anchor', ROOT + '/anchors/leader-setup-portraits.png']
    for n in notes:
        args += ['--note', n]
    subprocess.run(args, check=True)
    f = os.path.join(ROOT, 'specs', name + '.json')
    spec = json.load(open(f, encoding='utf-8'))
    if a.kind == 'court':   # the court's extra text is advisor.md; make_spec took the plan batch's category
        for x in spec['assets']:
            if x['id'].endswith('/court'):
                x['w'], x['h'] = 1536, 960
            else:
                x['alpha'] = True
    else:
        for x in spec['assets']:
            x['alpha'] = True
    with open(f, 'w', encoding='utf-8', newline='\n') as fh:
        json.dump(spec, fh, indent=1)


if __name__ == '__main__':
    main()
