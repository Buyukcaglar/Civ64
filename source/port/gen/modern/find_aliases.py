"""find_aliases.py - planned assets whose exported source is byte-identical to an accepted asset's, so they take the
same art through `codex_batch.py alias` instead of being painted again (the pic3335/pic3336 city-view buildings,
repeated leader face frames, ...).

    python -I find_aliases.py [--apply]

Prints the SRC=DST pairs ready now and the groups of identical sources none of which is accepted yet; --apply runs
the alias for the ready pairs.
"""
import argparse
import hashlib
import json
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import codex_batch  # noqa: E402

ROOT = codex_batch.ROOT


def key(i):
    p = os.path.join(ROOT, 'source/shapes', i + '.png')
    if not os.path.exists(p):
        return None
    im = Image.open(p).convert('RGBA')
    return hashlib.sha1(repr(im.size).encode() + im.tobytes()).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--apply', action='store_true')
    a = ap.parse_args()
    led = codex_batch.load(os.path.join(ROOT, 'LEDGER.json'), {'entries': {}})['entries']
    plan = codex_batch.load(os.path.join(ROOT, 'source/batch-plan.json'))
    ids = [x['id'] for b in (plan['batches'] if isinstance(plan, dict) else plan) for x in b['assets']]
    accepted = {}
    for i in sorted(led):
        k = None if led[i].get('alias_of') else key(i)
        if k:
            accepted.setdefault(k, i)
    pairs, waiting = [], {}
    for i in ids:
        if i in led:
            continue
        k = key(i)
        if k is None:
            continue
        if k in accepted:
            pairs.append('%s=%s' % (accepted[k], i))
        else:
            waiting.setdefault(k, []).append(i)
    print('%d planned, %d accepted, %d aliases ready' % (len(ids), len(led), len(pairs)))
    for p in pairs:
        print('  ' + p)
    groups = [g for g in waiting.values() if len(g) > 1]
    print('%d identical groups waiting for their first acceptance (%d redundant assets)'
          % (len(groups), sum(len(g) - 1 for g in groups)))
    for g in groups:
        print('  ' + ' '.join(g))
    if a.apply and pairs:
        codex_batch.alias(pairs)


if __name__ == '__main__':
    main()
