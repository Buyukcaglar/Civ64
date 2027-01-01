"""Map the supplied Amiga HUNK executable for static source analysis only.

Relocated addresses are synthetic, not original runtime load addresses.
Only HUNK_CODE/DATA/BSS, RELOC32, SYMBOL, DEBUG and END are admitted.
"""
from pathlib import Path
import argparse
import json
import struct
from assets import unpack_rnc, out_dir


def read_hunks(data):
    pos = 0
    def word():
        nonlocal pos
        if pos + 4 > len(data): raise ValueError('truncated hunk')
        value = struct.unpack_from('>I', data, pos)[0]; pos += 4
        return value
    if word() != 1011 or word() != 0: raise ValueError('unsupported HUNK header')
    count, first, last = word(), word(), word()
    if first != 0 or last != count - 1 or count > 4096: raise ValueError('unsupported hunk table')
    allocations = [word() for _ in range(count)]
    hunks, relocs = [], []
    for i, allocation in enumerate(allocations):
        tag = word()
        kind = {1001: 'code', 1002: 'data', 1003: 'bss'}.get(tag & 0x3fffffff)
        if kind is None: raise ValueError(f'unsupported hunk kind {tag:x}')
        size = word() * 4
        capacity = (allocation & 0x3fffffff) * 4
        if size > capacity or capacity > 16 * 1024 * 1024: raise ValueError('invalid hunk extent')
        body = bytearray(capacity)
        if kind != 'bss':
            if pos + size > len(data): raise ValueError('truncated hunk bytes')
            body[:size] = data[pos:pos + size]; pos += size
        hunk = dict(index=i, kind=kind, size=size, capacity=capacity,
                    memory_flags=allocation >> 30, body=body, symbols=[])
        hunks.append(hunk)
        while True:
            tag = word()
            if tag == 1010: break
            if tag == 1004:
                while True:
                    n = word()
                    if not n: break
                    target = word()
                    if target >= count or n > capacity // 2: raise ValueError('invalid relocation group')
                    for _ in range(n):
                        offset = word()
                        if offset & 1 or offset + 4 > size: raise ValueError('invalid relocation site')
                        relocs.append(dict(source=i, target=target, offset=offset))
            elif tag == 1008:
                while True:
                    n = word()
                    if not n: break
                    if n > (len(data) - pos) // 4: raise ValueError('truncated symbol')
                    name = data[pos:pos + n * 4].rstrip(b'\0').decode('latin1'); pos += n * 4
                    hunk['symbols'].append(dict(name=name, offset=word()))
            elif tag == 1009:
                n = word()
                if n > (len(data) - pos) // 4: raise ValueError('truncated debug hunk')
                pos += n * 4
            else:
                raise ValueError(f'unsupported hunk record {tag:x} at {pos - 4:x}')
    if pos != len(data): raise ValueError('trailing hunk bytes')
    base = 0x10000
    for hunk in hunks:
        hunk['base'] = base
        base += max(0x1000, (hunk['capacity'] + 0xfff) & ~0xfff)
    sites = set()
    for reloc in relocs:
        h = hunks[reloc['source']]
        offset = reloc['offset']
        site = h['base'] + offset
        if site in sites: raise ValueError('duplicate relocation')
        sites.add(site)
        addend = struct.unpack_from('>I', h['body'], offset)[0]
        reloc.update(site=site, addend=addend, address=hunks[reloc['target']]['base'] + addend)
        struct.pack_into('>I', h['body'], offset, reloc['address'])
    return hunks, relocs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    output = Path(out_dir(str(args.output)))
    hunks, relocs = read_hunks(unpack_rnc(args.source.read_bytes()))
    output.mkdir(parents=True, exist_ok=True)
    for hunk in hunks:
        path = f'hunk-{hunk["index"]:03d}.bin'
        (output / path).write_bytes(hunk.pop('body'))
        hunk['path'] = path
    (output / 'hunks.json').write_text(json.dumps(dict(hunks=hunks, relocations=relocs), indent=2) + '\n', encoding='utf-8')
    print(f'Mapped {len(hunks)} hunks and {len(relocs)} relocations for static analysis')


if __name__ == '__main__':
    main()
