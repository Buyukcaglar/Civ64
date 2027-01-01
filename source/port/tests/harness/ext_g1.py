"""ext_g1.py - the extension's G-1 check (claude/docs/x64-port-scaling-dos-prompt.md 4 G-1): the base
harness runs keep their core frame hashes, core state and event traces.

The baseline (ext-g1-baseline.txt, hashes only) was recorded from the outputs of the pre-extension
Checked run of test.cmd (extension session E1, 2026-10-10 17:06..17:13 UTC, the base sources of the
16:57 delivery).  For each run directory under build/harness it holds the SHA-256 of
  - frames: every "frame N virtual_us US sha256 SHA" line of run.log (the core frame trace),
  - state:  every "snapshot ..." and "result ..." line of run.log (checkpoint hashes, steps, time),
  - events: events.log (the base event trace with its stable frames).

    C:/Python314/python -B ext_g1.py check [--variant Checked]   compare (after test.cmd checked)
    C:/Python314/python -B ext_g1.py record                      write the baseline (pre-extension only)
    C:/Python314/python -B ext_g1.py rest RUN-DIR FIELD only=N,N,...   an amendment's rest= hash

check prints EXT_G1_OK or one line per difference and EXT_G1_FAILED.  A run directory that is
missing counts as a difference.

The baseline is never recorded again.  A base-track change that the user decided and that alters a
recorded output is named in the amendment list ext-g1-amend.txt, one line per run and field:
    RUN FIELD SHA256 NFRAMES only=N,N,... rest=SHA256 REASON...
(FIELD frames or events; NFRAMES the run's frame-line count; only= the frame numbers whose lines
the change alters: the "frame N" lines of the frames field, the "stable K frame N" lines of the
events field; rest= the SHA-256 of the field without those lines, taken from a pre-change run whose
three fields equal the baseline's; REASON the decision, e.g. "P47-R2, user decision 2026-10-11:
...").  check then expects the amended hash and frame count for that field instead of the
baseline's, and also that the field without the named lines still has the rest hash, so the
script itself verifies that only the named lines changed (P47b, review finding 6 of P47-R2); it
names the amended runs in its OK line (`EXT_G1_OK runs 77 (amended 1: game/p4-menus frames
events)`); every other difference still fails.  An amendment line whose reason does not name the
user decision ("user decision"), without only= and rest=, for a run or field the baseline does not
have, or for the state field fails the check: a change of the core state (snapshots, checkpoints,
the result line) is never amended, it is a stop-and-report condition of the base-track briefs.
"""
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.normpath(os.path.join(HERE, '..', '..'))
HARNESS = os.path.join(PORT, 'build', 'harness')
BASELINE = os.path.join(HERE, 'ext-g1-baseline.txt')
AMEND = os.path.join(HERE, 'ext-g1-amend.txt')
FIELDS = ('frames', 'state', 'events')


AMENDABLE = ('frames', 'events')     # never the core state (docstring)


def parse_only(tok):
    """the frame numbers of an only=N,N,... token, or None"""
    if not tok.startswith('only='):
        return None
    try:
        nums = frozenset(int(x) for x in tok[5:].split(','))
    except ValueError:
        return None
    return nums if nums else None


def load_amendments():
    """({(run, field): (sha256, nframes, reason, only, rest)}, [problems]) from ext-g1-amend.txt
    (only: the frozenset of the frame numbers the change alters; rest: the field's hash without
    their lines)"""
    amend = {}
    bad = []
    if not os.path.isfile(AMEND):
        return amend, bad
    with open(AMEND, encoding='utf-8') as f:
        for n, line in enumerate(f, 1):
            if line.startswith('#') or not line.strip():
                continue
            p = line.split(None, 6)
            if len(p) >= 2 and p[1] == 'state':
                bad.append('EXT_G1 ext-g1-amend.txt:%d: %s state: the core state is never amended '
                           '(a state change is a stop-and-report condition)' % (n, p[0]))
                continue
            only = parse_only(p[4]) if len(p) >= 5 else None
            if (len(p) < 7 or p[1] not in AMENDABLE or len(p[2]) != 64 or not p[3].isdigit() or
                    only is None or not p[5].startswith('rest=') or len(p[5]) != 5 + 64 or
                    'user decision' not in p[6]):
                bad.append('EXT_G1 ext-g1-amend.txt:%d: not RUN FIELD SHA256 NFRAMES only=N,... '
                           'rest=SHA256 REASON (frames or events; the reason names the user '
                           'decision)' % n)
                continue
            if (p[0], p[1]) in amend:
                bad.append('EXT_G1 ext-g1-amend.txt:%d: %s %s amended twice' % (n, p[0], p[1]))
                continue
            amend[(p[0], p[1])] = (p[2], int(p[3]), p[6].strip(), only, p[5][5:])
    return amend, bad


def digest(lines):
    h = hashlib.sha256()
    for line in lines:
        h.update(line.rstrip('\r\n').encode('utf-8'))
        h.update(b'\n')
    return h.hexdigest()


def run_record(rel, variant):
    d = os.path.join(HARNESS, rel.replace('{variant}', variant))
    run = os.path.join(d, 'run.log')
    ev = os.path.join(d, 'events.log')
    if not os.path.isfile(run) or not os.path.isfile(ev):
        return None
    with open(run, encoding='utf-8', errors='replace') as f:
        lines = f.readlines()
    frames = [x for x in lines if x.startswith('frame ')]
    state = [x for x in lines if x.startswith('snapshot ') or x.startswith('result ')]
    with open(ev, encoding='utf-8', errors='replace') as f:
        events = f.readlines()
    return digest(frames), len(frames), digest(state), digest(events)


def frame_of(line):
    """the frame number a "frame N ..." or "stable K frame N ..." line names, else None"""
    w = line.split()
    try:
        if len(w) > 1 and w[0] == 'frame':
            return int(w[1])
        if len(w) > 3 and w[0] == 'stable' and w[2] == 'frame':
            return int(w[3])
    except ValueError:
        return None
    return None


def rest_digest(rel, variant, field, only):
    """the field's hash without the lines of the frames in `only` (frames: the "frame N" lines of
    run.log; events: the "stable K frame N" lines of events.log), None when the run is missing"""
    d = os.path.join(HARNESS, rel.replace('{variant}', variant))
    name = 'run.log' if field == 'frames' else 'events.log'
    path = os.path.join(d, name)
    if not os.path.isfile(path):
        return None
    with open(path, encoding='utf-8', errors='replace') as f:
        lines = f.readlines()
    if field == 'frames':
        lines = [x for x in lines if x.startswith('frame ')]
    kept = [x for x in lines if frame_of(x) not in only or
            (field == 'events' and not x.startswith('stable '))]
    return digest(kept)


def runs_now(since):
    out = []
    for top in ('Checked', 'game'):
        base = os.path.join(HARNESS, top)
        if not os.path.isdir(base):
            continue
        for name in sorted(os.listdir(base)):
            d = os.path.join(base, name)
            if os.path.isfile(os.path.join(d, 'events.log')) and os.path.getmtime(
                    os.path.join(d, 'events.log')) >= since:
                out.append(('{variant}' if top == 'Checked' else 'game') + '/' + name)
    return out


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ('check', 'record', 'rest'):
        print(__doc__)
        return 2
    variant = 'Checked'
    if '--variant' in sys.argv:
        variant = sys.argv[sys.argv.index('--variant') + 1]
    if sys.argv[1] == 'rest':
        # ext_g1.py rest RUN-DIR FIELD only=N,... : the rest= hash of an amendment, from a run
        # directory under build/harness (e.g. a pre-change run whose fields equal the baseline's)
        only = parse_only(sys.argv[4]) if len(sys.argv) > 4 else None
        if len(sys.argv) < 5 or sys.argv[3] not in AMENDABLE or only is None:
            print('usage: ext_g1.py rest RUN-DIR frames|events only=N,N,...')
            return 2
        r = rest_digest(sys.argv[2], variant, sys.argv[3], only)
        print('rest=%s' % r if r is not None else 'EXT_G1 missing %s' % sys.argv[2])
        return 0 if r is not None else 1
    if sys.argv[1] == 'record':
        import datetime
        since = datetime.datetime(2026, 10, 10, 17, 5, tzinfo=datetime.timezone.utc).timestamp()
        rows = []
        for rel in runs_now(since):
            r = run_record(rel, 'Checked')
            if r is not None:
                rows.append('%s frames %s %d state %s events %s' % (rel, r[0], r[1], r[2], r[3]))
        with open(BASELINE, 'w', encoding='utf-8', newline='\n') as f:
            f.write('# ext_g1.py baseline: pre-extension Checked outputs (E1, 2026-10-10 17:06..17:13 UTC)\n')
            for row in rows:
                f.write(row + '\n')
        print('recorded %d runs' % len(rows))
        return 0
    bad = 0
    n = 0
    amend, problems = load_amendments()
    for p in problems:
        print(p)
        bad += 1
    used = set()
    amended = {}
    with open(BASELINE, encoding='utf-8') as f:
        for line in f:
            if line.startswith('#') or not line.strip():
                continue
            p = line.split()
            rel, frames, nframes, state, events = p[0], p[2], int(p[3]), p[5], p[7]
            n += 1
            r = run_record(rel, variant)
            if r is None:
                print('EXT_G1 missing %s' % rel)
                bad += 1
                continue
            for what, want, got in (('frames', frames, r[0]), ('state', state, r[2]),
                                    ('events', events, r[3])):
                count = nframes
                if (rel, what) in amend:
                    want, count, reason, only, rest = amend[(rel, what)]
                    used.add((rel, what))
                    amended.setdefault(rel, []).append(what)
                    if r[1] != count:
                        print('EXT_G1 %s %s: frames %d, the amendment says %d' % (rel, what, r[1], count))
                        bad += 1
                        continue
                    if rest_digest(rel, variant, what, only) != rest:
                        print('EXT_G1 %s %s: lines other than those of frames %s differ from the '
                              'pre-change run (rest= of the amendment)' % (
                                  rel, what, ','.join(str(x) for x in sorted(only))))
                        bad += 1
                        continue
                if want != got:
                    print('EXT_G1 %s %s differs (frames %d, %s %d)' % (
                        rel, what, r[1], 'amended' if (rel, what) in amend else 'baseline', count))
                    bad += 1
    for key in sorted(set(amend) - used):
        print('EXT_G1 ext-g1-amend.txt: %s %s is not a baseline run' % key)
        bad += 1
    note = ''
    if amended:
        note = ' (amended %d: %s)' % (len(amended), '; '.join(
            '%s %s' % (rel, ' '.join(fields)) for rel, fields in sorted(amended.items())))
    print('EXT_G1_OK runs %d%s' % (n, note) if bad == 0 else 'EXT_G1_FAILED %d of %d runs' % (bad, n))
    return 0 if bad == 0 else 1


if __name__ == '__main__':
    sys.exit(main())
