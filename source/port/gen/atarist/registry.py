"""Generate Atari resource/table addresses and a separate renderer namespace.

Metadata only: no original images, fonts, strings, palettes or program bytes.
String correspondences are source-navigation keys for the shared compositions;
runtime content is always read from the external Atari program.
"""
from pathlib import Path
import argparse
import json
import re
import struct
import sys

PORT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PORT / 'gen/amiga'))
from hunks import read_hunks
from assets import unpack_rnc

# Bank key, destination offset, source PRG offset, bytes. Source-reviewed native
# table structures; values are copied from Atari, including its civ colours.
SPANS = [(10, 0x27c, 0x60438, 57), # native inline Quit text, Amiga HUNK10+27c
         (113, 0, 0x642fc, 0x1260), (113, 0x1260, 0x6555c, 16*58),
         (113, 0x23c4, 0x666c0, 32), (69, 0, 0x62330, 0xc8),
         (69, 0x11c, 0x6244c, 72), (69, 0x160, 0x62490, 28), (69, 0x17d, 0x624ad, 12),
         (91, 0, 0x63368, 85), (94, 0, 0x63438, 260+204),
         (97, 0, 0x637d0, 176), (97, 0x152, 0x6390e, 16),
         (63, 0, 0x61cb0, 0x3a4), (63, 0x38c, 0x6203c, 8),
         (63, 0x3d4, 0x62078, 112), (52, 0, 0x61650, 34),
         (89, 0, 0x63274, 64), (39, 0, 0x61398, 0x70)]
POINTERS = [(69, 0xc8, 0x623f8, 21, 0x62330), (52, 0x22, 0x61672, 5, 0x61650),
            (39, 0x70, 0x61408, 7, 0x61398)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('intake', type=Path)
    parser.add_argument('amiga_program', type=Path)
    args = parser.parse_args()
    prg = (args.intake / 'data/game.prg').read_bytes()
    text, initialized = struct.unpack_from('>II', prg, 2)
    raw = prg[28:28+text+initialized]
    hunks, relocs = read_hunks(unpack_rnc(args.amiga_program.read_bytes()))
    for r in relocs:
        hunks[r['source']]['body'][r['offset']:r['offset']+4] = r['addend'].to_bytes(4, 'big')
    bases={4:0x6001c,16:0x60634,19:0x608b8,36:0x6102c,39:0x61398,52:0x61650,
           57:0x63e04,60:0x61a6c,63:0x61cb0,69:0x62330,84:0x62f64,89:0x63274,
           91:0x63368,94:0x63438,97:0x637d0,103:0x63b08,107:0x63d9c,113:0x642fc}
    strings = []
    for h in hunks:
        if h['kind'] != 'data':
            continue
        body, pos = h['body'], 0
        estimate=bases.get(h['index'])
        if estimate is None:
            for anchor in range(max(0,len(body)-15)):
                needle=bytes(body[anchor:anchor+16])
                at=raw.find(needle,text)
                if at>=0 and raw.find(needle,at+1)<0:
                    estimate=at-anchor
                    break
        if estimate is None:
            estimate=text
        while pos < len(body):
            end = body.find(0, pos)
            if end < 0:
                break
            start, value = pos, bytes(body[pos:end])
            pos = end+1
            while value and not all(x in (9,10,13) or 32 <= x < 127 or 128 <= x <= 159 for x in value):
                start += 1
                value = value[1:]
            if not value:
                continue
            variants = [value, value.replace(b'.pic',b'.lbm').replace(b'.pix',b'.lbm').replace(b'.pal',b'.lbm')]
            if value == b'ngovt0a.pic':
                variants.append(b'govt0a.lbm')
            if value == b'sp256.pal':
                variants.append(b'sp257.lbm')
            candidates=[]
            for v in variants:
                at=raw.find(v+b'\0',text)
                while at>=0:
                    candidates.append(at)
                    at=raw.find(v+b'\0',at+1)
            found=min(candidates,key=lambda at:abs(at-(estimate+start))) if candidates else -1
            if found >= 0:
                strings.append((h['index'],start,found,len(value)+1))
    images = json.loads((args.intake / 'decoded/inventory.json').read_text())
    files = {r['path']:r for r in json.loads((args.intake/'disk-inventory.json').read_text())['files'] if 'variant' not in r}
    lines = ['/* GENERATED metadata only by gen/atarist/registry.py. */',
             'typedef struct AtariImageSpec { const char *name; unsigned size, width, height; } AtariImageSpec;',
             'static const AtariImageSpec atari_images[] = {']
    for row in images:
        if row.get('variant'):
            continue
        name = row['path']
        if not re.fullmatch(r'[a-z0-9]+\.(lbm|bbm)', name):
            raise ValueError('unsafe source name')
        w,h = (320,200) if 'error' in row else (row['width'],row['height'])
        lines.append('    {"%s", %du, %du, %du},' % (name,files[name]['size'],w,h))
    lines += ['};', 'typedef struct AtariSpan { unsigned bank, offset, source, size; } AtariSpan;',
              'static const AtariSpan atari_spans[] = {']
    lines += ['    {%du, 0x%xu, 0x%xu, %du},' % s for s in SPANS]
    lines += ['};', 'static const AtariSpan atari_strings[] = {']
    lines += ['    {%du, 0x%xu, 0x%xu, %du},' % s for s in sorted(strings)]
    lines += ['};', 'typedef struct AtariPointers { unsigned bank, offset, source, count, base; } AtariPointers;',
              'static const AtariPointers atari_pointers[] = {']
    lines += ['    {%du, 0x%xu, 0x%xu, %du, 0x%xu},' % s for s in POINTERS]
    lines += ['};', '#define ATARI_IMAGES (sizeof atari_images / sizeof atari_images[0])', '']
    (PORT/'present/patari_registry.h').write_text('\n'.join(lines), encoding='ascii')
    # Each original source is compiled again with a private namespace and static
    # storage. Sharing the algorithm never shares clocks, inputs or asset state.
    tokens = set()
    modules = []
    for path in sorted((PORT/'present').glob('pamiga_*.[ch]')):
        tokens.update(re.findall(r'\b(?:pamiga_\w+|Pamiga\w+)\b', path.read_text()))
        if path.suffix == '.c' and path.stem not in ('pamiga_assets','pamiga_cursor'):
            modules.append(path.stem)
    ns = ['/* GENERATED namespace: separately compiled Atari instance of shared scene algorithms. */',
          '#include "profile.h"', '#include "input.h"',
          '#define CIV_ATARI_ST 1', '#include "patari.h"', '#define w16q_now_us patari_now_us',
          '#define PRESENT_PROFILE_AMIGA PRESENT_PROFILE_ATARI_ST',
          '#define PI_FRAME_AMIGA PI_FRAME_ATARI_ST', '#define present_amiga_game_size present_atari_game_size']
    for token in sorted(tokens):
        ns.append('#define %s %s' % (token, token.replace('pamiga','patari').replace('Pamiga','Patari').replace('PAMIGA','PATARI')))
    (PORT/'present/patari_namespace.h').write_text('\n'.join(ns)+'\n',encoding='ascii')
    for module in modules:
        target = PORT/'present'/ (module.replace('pamiga','patari')+'.c')
        target.write_text('/* Shared source-derived composition; private Atari state. */\n#include "patari_namespace.h"\n#include "%s.c"\n' % module, encoding='ascii')
    print('%d resources, %d string correspondences, %d separately compiled scene modules' % (len(images)-1,len(strings),len(modules)))


if __name__ == '__main__':
    main()
