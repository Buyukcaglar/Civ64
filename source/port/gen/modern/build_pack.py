"""build_pack.py - the Modern pack (MODERN-12) from the asset store: GameData\\Civ-Modern.zip or a folder, in the D6
format (docs/modern-pack-format.md).

    python -I build_pack.py [--out PATH] [--terrain DIR] [--name NAME] [--folder]

PATH defaults to assets/modern-civ64/pack/Civ-Modern.zip (outside the repository: the art is derived from the
original pictures and is never committed or published).  --folder writes PATH as a folder instead of a ZIP.

What goes in:

- assets: every LEDGER.json entry whose source (source/manifest.json) is a picture rectangle, with its tint, a
  `layer` by its category (road 0, rail 1, improvement 2, city 3, unit 4, fog 5) and, for the diagonal road and rail
  segments, the margin of design correction 10.13 (road 3, rail 5 source pixels; the band continued along its own
  direction, tests/harness/modern_pack.py's pad_diagonal).  A ledger entry with `frames` ({"files": [...],
  "period_ms" or "durations_ms", "interpolate", "once"}) is written with those frames.
- MODERN-13: the figures drawn over a backdrop (codex_batch.is_cover: the city-view parade frames, the court
  attendants and their poses, the leaders' bodies) get `"cover": true`.
- materials: ledger entries `material/...`: the fill colour's physical palette index (`system_index`).
- terrain: DIR/terrain-sheet.png and DIR/manifest.json's cell size (MODERN-06), with an animated entry for every
  DIR/anim*/cells.json (packed, cross-faded): the water (anim/, animate_water.py) and MODERN-06's fish, oasis, hut,
  gold and gem (anim-specials/, animate_specials.py; frames named by the spec's `prefix`).  DIR defaults to the
  newest terrain-512/out-*/ holding a terrain sheet.
- MODERN-06: an asset whose ledger entry has no `frames` takes the frames anim/anim.json lists for it (make_anim.py)
  when they were made from the same accepted file (its sha256); frames of another version are left out with a note.
- glyphs: every glyphs/fNNN.json atlas (make_glyphs.py) as `civfonts/NNN`, and glyphs/system.json and
  glyphs/chrome.json when present, as `system` and `chrome`.
- chrome: the Modern skin's elements, chrome/chrome.json (make_chrome.py; MODERN-14 adds the desktop, the minimised
  icon and its title and the popup shadow).
- MODERN-14: cursors, cursors/cursors.json (make_cursors.py: civ.exe's cursors 128..143 and the predefined arrow and
  hour glass, with their hot spots, scales and frames); exe, exe/exe.json (civ.exe's icon).
- MODERN-16: startup, startup/startup.json (make_startup.py: the accepted Civ1RE Modern startup art, its Intro,
  title, menu, setup, Birth and briefing layers, and the Georgia atlases its screens are drawn with).
- MODERN-17: the startup section's optional roles `slots-art`, `custom-art` and `fame` from the accepted Codex art
  accepted/ui/ui__slots.png, ui__custom.png and ui__fame.png (the Load and Save, Customize World and Hall of Fame
  pages), and the manifest's `ink` rule {"light": "#EEE8D5", "dark": 96}: the window manager's and the core's dark
  text on the skin's dark panels shows in Civ1RE's ivory (docs/modern-pack-format.md "ink").

- MODERN-19 (the accepted game style of 2026-11-03, docs/modern-style-conformance-20261103.md): style/style.json
  (make_style.py) adds the startup roles "style/..." (textures, icons, ornaments, the ring, the unit portraits) and
  the two style atlases (heights 90 and 92) that present/modern/pmsk.c paints its overlays with, and `rules` (STYLE_RULES
  below) put the accepted stone, water and fog on the core's flat fills that no other section names: the Status
  window's grey and turquoise, the map window's unexplored black, and the advisors', reports' and dialogs' flat
  palette colours.

- PACK-62 (the user's direction of 2026-11-14: "the folder accepted has no significance outside development,
  structure of modern graphics folder shall be universal"): the store keeps its accepted art under accepted/<category>/,
  but the pack has no accepted/ folder: every member path the store names accepted/<category>/<file> is written as
  <category>/<file> at the pack's root (pack_rel below), beside the section folders anim/, chrome/, cursors/, exe/,
  glyphs/, startup/, style/ and terrain/ (docs/modern-pack-format.md "Folder layout").

A ledger entry with no rectangle is reported and left out.  PNG members are stored (they are compressed already),
JSON members deflated.
"""
import argparse
import glob
import hashlib
import json
import os
import shutil
import subprocess
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import codex_batch  # noqa: E402

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tests', 'harness'))
from modern_pack import DIAGONAL, LAYER, pad_diagonal  # noqa: E402

ROOT = codex_batch.ROOT
MARGIN = {'road': 3, 'rail': 5}

# MODERN-19: (kind, palette index (None: any), window class, file relative to ROOT, image pixels per logical pixel).  The first
# match wins; a rule draws only where no other section has art.  The dialogs' flat colours (the CIVDIALOG class:
# advisors, reports, the city screen, notes, the tax box) take the city panels' accepted stone (material/panel_fill):
# 0 black (demographics, top five, the city map's unseen), 1 maroon (intelligence), 2 green (trade), 4 blue
# (military, science), 6 teal (wonders, score), 7 light grey (notes, the tax box, button faces), 248 grey (city
# status), 252 bright blue (attitude).
STYLE_RULES = [('MATERIAL', 66, 'WdwStatus', 'accepted/material/ui__texture__water.png', 4.0),
               ('MATERIAL', None, 'WdwStatus', 'accepted/material/ui__texture__sidebar.png', 4.0),
               ('MATERIAL', 0, 'CIV', 'accepted/material/ui__texture__fog.png', 4.0)] + \
    [('MATERIAL', i, 'CIVDIALOG', 'accepted/material/material__panel_fill.png', 4.0)
     for i in (0, 1, 2, 4, 6, 7, 15, 248, 252)] + \
    [('MATERIAL', i, cls, 'accepted/material/material__panel_fill.png', 4.0)
     for cls in ('RanDoMUser', 'RanDoMStatic', 'RanDoMRadio', 'RanDoMCheck', 'RanDoMList')   # civ.exe's MenuZ controls
     for i in (7, 8, 15, 248, 252, 255)] + \
    [('MATERIAL', i, 'LISTBOX', 'accepted/material/material__panel_fill.png', 4.0)        # MODERN-54: the list boxes'
     for i in (7, 8, 15, 248, 252, 255)]                                                     # ground (Civilopedia)


def pack_rel(rel):
    """PACK-62: the pack path of a store-relative file: accepted/<category>/<file> -> <category>/<file> (the universal
    layout; `accepted` is only the development store's name), everything else unchanged"""
    rel = rel.replace('\\', '/')
    return rel[len('accepted/'):] if rel.lower().startswith('accepted/') else rel


def outside_git(path):
    """true when path is outside any Git work tree, or ignored by it"""
    d = os.path.dirname(os.path.abspath(path))
    while not os.path.isdir(d):
        d = os.path.dirname(d)
    top = subprocess.run(['git', '-C', d, 'rev-parse', '--show-toplevel'], capture_output=True, text=True)
    if top.returncode != 0:
        return True
    return subprocess.run(['git', '-C', d, 'check-ignore', '-q', os.path.abspath(path)]).returncode == 0


def newest_terrain():
    outs = [d for d in glob.glob(os.path.join(ROOT, 'terrain-512', 'out-*'))
            if os.path.exists(os.path.join(d, 'terrain-sheet.png'))]
    return max(outs, key=os.path.getmtime) if outs else None


class Writer:
    """members into a ZIP or a folder; rel paths with '/'"""

    def __init__(self, out, folder):
        self.folder = folder
        if folder:
            if os.path.exists(out):
                shutil.rmtree(out)
            os.makedirs(out)
            self.out = out
        else:
            os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
            self.tmp = out + '.tmp'
            self.z = zipfile.ZipFile(self.tmp, 'w', allowZip64=True)
            self.out = out
        self.names = set()

    def file(self, rel, path):
        rel = pack_rel(rel)             # PACK-62: no accepted/ folder in a pack
        if rel.lower() in self.names:
            return rel
        self.names.add(rel.lower())
        if self.folder:
            dst = os.path.join(self.out, rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copyfile(path, dst)
        else:
            self.z.write(path, rel, zipfile.ZIP_STORED if rel.lower().endswith('.png') else zipfile.ZIP_DEFLATED)
        return rel

    def text(self, rel, s):
        self.names.add(rel.lower())
        if self.folder:
            with open(os.path.join(self.out, rel), 'w', encoding='utf-8', newline='\n') as f:
                f.write(s)
        else:
            self.z.writestr(rel, s, zipfile.ZIP_DEFLATED)

    def close(self):
        if not self.folder:
            self.z.close()
            os.replace(self.tmp, self.out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=os.path.join(ROOT, 'pack', 'Civ-Modern.zip'))
    ap.add_argument('--terrain')
    ap.add_argument('--name', default='Modern')
    ap.add_argument('--folder', action='store_true')
    a = ap.parse_args()
    if not outside_git(a.out):
        sys.exit('the pack must be written outside the repository or to a git-ignored path')
    led = codex_batch.load(os.path.join(ROOT, 'LEDGER.json'), {'entries': {}})['entries']
    src = {x['id']: x for x in codex_batch.load(os.path.join(ROOT, 'source', 'manifest.json'))['assets']}
    work = os.path.join(ROOT, 'pack', 'work')
    os.makedirs(work, exist_ok=True)
    w = Writer(a.out, a.folder)
    assets, materials, skipped = [], [], []
    anims = codex_batch.load(os.path.join(ROOT, 'anim', 'anim.json'), {})
    animated, stale = [], []
    covers = 0
    for aid in sorted(led):
        e, s = led[aid], src.get(aid, {}).get('source', {})
        if aid.startswith('material/') and 'system_index' in s:
            materials.append({'index': s['system_index'], 'file': w.file(e['file'], os.path.join(ROOT, e['file'])),
                              'anchor': 'window'})
            continue
        if 'picture' not in s or 'rect' not in s:
            skipped.append(aid)
            continue
        x, y, rw, rh = s['rect']
        entry = {'id': aid, 'pic': s['picture'], 'x': x, 'y': y, 'w': rw, 'h': rh}
        parts = aid.split('/')
        if len(parts) >= 2 and parts[1] in LAYER:
            entry['layer'] = LAYER[parts[1]]
        if codex_batch.is_cover({'id': aid}):
            entry['cover'] = True       # MODERN-13: the figure covers its rectangle over the backdrop
            covers += 1
        diag = None
        if len(parts) == 3 and parts[1] in MARGIN and parts[2].isdigit():
            diag = DIAGONAL.get(int(parts[2]))
        for key in ('file', 'tint'):
            if not e.get(key):
                continue
            path = os.path.join(ROOT, e[key])
            if diag is not None:
                padded = os.path.join(work, e[key].replace('/', '__'))
                pad_diagonal(path, padded, MARGIN[parts[1]], rw, diag)
                path = padded
                entry['overflow'] = MARGIN[parts[1]]
            entry[key] = w.file(e[key], path)
        fr = e.get('frames')
        made = anims.get(aid)
        if not fr and made and e.get('file'):
            # MODERN-06: frames made by code (make_anim.py) for this version of the accepted art only
            with open(os.path.join(ROOT, e['file']), 'rb') as f:
                if hashlib.sha256(f.read()).hexdigest() == made.get('source_sha256'):
                    fr = {k: made[k] for k in ('files', 'period_ms', 'interpolate') if k in made}
                else:
                    stale.append(aid)
        if fr:
            fr = dict(fr)
            fr['files'] = [w.file(f, os.path.join(ROOT, f)) for f in fr['files']]
            entry['frames'] = fr
            animated.append(aid)
        assets.append(entry)
    manifest = {'format': 'civ64-modern-pack', 'version': 1, 'name': a.name, 'assets': assets}
    if materials:
        manifest['materials'] = materials
    terrain = a.terrain or newest_terrain()
    if terrain:
        tm = codex_batch.load(os.path.join(terrain, 'manifest.json'), {})
        manifest['terrain'] = {'sheet': w.file('terrain/terrain-sheet.png', os.path.join(terrain, 'terrain-sheet.png')),
                               'cell': tm.get('cell_size', 512)}
        # the water (anim/) and MODERN-06's specials and hut (anim-specials/): each folder's cells.json names its
        # frames <prefix>-NN.png (prefix `water` when absent); one animated entry per folder
        anim_entries = []
        for cells in sorted(glob.glob(os.path.join(terrain, 'anim*', 'cells.json'))):
            spec = codex_batch.load(cells)
            d = os.path.dirname(cells)
            prefix = spec.get('prefix', 'water')
            files = [w.file('terrain/%s-%02d.png' % (prefix, k), os.path.join(d, '%s-%02d.png' % (prefix, k)))
                     for k in range(spec['frames'])]
            anim_entries.append({
                'cells': spec['cells'], 'packed': True, 'columns': spec['columns'],
                'frames': {'files': files, 'period_ms': spec['period_ms'] // spec['frames'], 'interpolate': True}})
        if anim_entries:
            manifest['terrain']['animated'] = anim_entries
    glyphs = []
    gdir = os.path.join(ROOT, 'glyphs')
    for name, face in (('system', 'system'), ('chrome', 'chrome')):
        if os.path.exists(os.path.join(gdir, name + '.json')):
            glyphs.append({'face': face, 'atlas': w.file('glyphs/%s.png' % name, os.path.join(gdir, name + '.png')),
                           'cells': w.file('glyphs/%s.json' % name, os.path.join(gdir, name + '.json'))})
    for j in sorted(glob.glob(os.path.join(gdir, 'f*.json'))):
        n = os.path.basename(j)[1:-5]
        if n.isdigit():
            glyphs.append({'face': 'civfonts/%s' % n, 'atlas': w.file('glyphs/f%s.png' % n, j[:-5] + '.png'),
                           'cells': w.file('glyphs/f%s.json' % n, j)})
    if glyphs:
        manifest['glyphs'] = glyphs
    chrome = codex_batch.load(os.path.join(ROOT, 'chrome', 'chrome.json'), [])
    for c in chrome:
        c['file'] = w.file(c['file'], os.path.join(ROOT, c['file']))
    if chrome:
        manifest['chrome'] = chrome
    cursors = codex_batch.load(os.path.join(ROOT, 'cursors', 'cursors.json'), [])
    for c in cursors:                   # MODERN-14
        c['file'] = w.file(c['file'], os.path.join(ROOT, c['file']))
        if 'frames' in c:
            c['frames']['files'] = [w.file(f, os.path.join(ROOT, f)) for f in c['frames']['files']]
    if cursors:
        manifest['cursors'] = cursors
    exe = codex_batch.load(os.path.join(ROOT, 'exe', 'exe.json'), [])
    for e in exe:
        e['file'] = w.file(e['file'], os.path.join(ROOT, e['file']))
    if exe:
        manifest['exe'] = exe
    startup = codex_batch.load(os.path.join(ROOT, 'startup', 'startup.json'), {})
    if startup:                         # MODERN-16
        manifest['startup'] = {'format': 'civ1re-modern-retry', 'version': (startup.get('source') or {}).get('version'),
                               'images': [{'role': i['role'], 'file': w.file(i['file'], os.path.join(ROOT, i['file']))}
                                          for i in startup['images']],
                               'fonts': [{'px': f['px'], 'file': w.file(f['file'], os.path.join(ROOT, f['file'])),
                                          'cells': w.file(f['cells'], os.path.join(ROOT, f['cells']))}
                                         for f in startup['fonts']]}
        for role, rel in (('slots-art', 'accepted/ui/ui__slots.png'), ('custom-art', 'accepted/ui/ui__custom.png'),
                          ('fame', 'accepted/ui/ui__fame.png')):          # MODERN-17
            if os.path.exists(os.path.join(ROOT, rel)):
                manifest['startup']['images'].append({'role': role, 'file': w.file('startup/' + os.path.basename(rel),
                                                                                    os.path.join(ROOT, rel))})
    manifest['ink'] = {'light': '#EEE8D5', 'dark': 96}                   # MODERN-17
    style = codex_batch.load(os.path.join(ROOT, 'style', 'style.json'), {})
    if style and 'startup' in manifest:  # MODERN-19: the accepted game style's overlay art and atlases
        for i in style.get('images', []):
            manifest['startup']['images'].append({'role': i['role'],
                                                  'file': w.file(i['file'], os.path.join(ROOT, i['file']))})
        for f in style.get('fonts', []):
            manifest['startup']['fonts'].append({'px': f['px'], 'file': w.file(f['file'], os.path.join(ROOT, f['file'])),
                                                 'cells': w.file(f['cells'], os.path.join(ROOT, f['cells']))})
    rules = []
    for kind, index, cls, rel, scale in STYLE_RULES:
        if os.path.exists(os.path.join(ROOT, rel)):
            match = {'kind': kind, 'window_class': cls}
            if index is not None:
                match['index'] = index
            rules.append({'match': match,
                          'file': w.file(rel, os.path.join(ROOT, rel)), 'scale': scale})
    if rules:
        manifest['rules'] = rules
    w.text('manifest.json', json.dumps(manifest, indent=1) + '\n')
    w.close()
    print('%s: %d assets, %d materials, %d glyph faces, %d chrome elements, %d cursors, %d exe%s; %d members' % (
        a.out, len(assets), len(materials), len(glyphs), len(chrome), len(cursors), len(exe),
        ', terrain ' + os.path.basename(terrain) if terrain else '', len(w.names)))
    print('%d cover entries (MODERN-13)' % covers)
    if style:
        print('style: %d images, %d fonts, %d rules; missing %s (MODERN-19)' % (
            len(style.get('images', [])), len(style.get('fonts', [])), len(rules), ', '.join(style.get('missing', [])) or 'none'))
    if startup:
        print('startup: %d images, %d fonts (MODERN-16)' % (len(startup['images']), len(startup['fonts'])))
    if skipped:
        print('left out (no picture rectangle): ' + ', '.join(skipped))
    if animated:
        print('animated assets: ' + ', '.join(animated))
    if stale:
        print('frames left out (made from another version of the art; run make_anim.py again): ' + ', '.join(stale))


if __name__ == '__main__':
    main()
