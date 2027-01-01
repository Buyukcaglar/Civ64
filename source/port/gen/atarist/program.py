"""Project an external Atari DRI PRG for static analysis; never execute it."""
import argparse
import json
from pathlib import Path
import struct


def project(data, base=0x10000):
    if len(data) < 28 or data[:2] != b'\x60\x1a':
        raise ValueError('not a DRI PRG')
    text, initialized, bss, symbols = struct.unpack_from('>4I', data, 2)
    end = 28 + text + initialized
    if not text or end + symbols > len(data) or symbols % 14 or text + initialized + bss > 16 * 1024 * 1024:
        raise ValueError('invalid PRG sizes')
    raw = bytearray(data[28:end])
    syms, pos = [], end
    while pos < end + symbols:
        name = data[pos:pos + 8]
        kind, value = struct.unpack_from('>HI', data, pos + 8)
        pos += 14
        if kind & 0x48 == 0x48:
            if pos + 14 > end + symbols:
                raise ValueError('truncated extended symbol')
            name += data[pos:pos + 14]
            pos += 14
        name = name.split(b'\0')[0].decode('ascii')
        if name:
            syms.append(dict(name=name, kind=kind, offset=value, address=base + value))
    reloc = []
    if int.from_bytes(data[26:28], 'big') == 0:
        pos = end + symbols
        if pos + 4 > len(data):
            raise ValueError('missing relocation stream')
        offset = int.from_bytes(data[pos:pos + 4], 'big')
        pos += 4
        if offset:
            while True:
                if offset & 1 or offset + 4 > len(raw):
                    raise ValueError('invalid relocation offset')
                value = int.from_bytes(raw[offset:offset + 4], 'big')
                if value >= text + initialized + bss:
                    raise ValueError('relocation target outside image')
                reloc.append(dict(offset=offset, target=value))
                raw[offset:offset + 4] = (base + value).to_bytes(4, 'big')
                while True:
                    if pos >= len(data):
                        raise ValueError('truncated relocation stream')
                    delta = data[pos]
                    pos += 1
                    if delta == 1:
                        offset += 254
                    else:
                        break
                if delta == 0:
                    break
                offset += delta
    return raw, dict(base=base, text=text, data=initialized, bss=bss, symbols=syms, relocations=reloc)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('program', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    raw, metadata = project(args.program.read_bytes())
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / 'program.bin').write_bytes(raw)
    (args.output / 'program.json').write_text(json.dumps(metadata, indent=2) + '\n', encoding='utf-8')
    print('%d symbols, %d relocations, text=%x data=%x bss=%x' %
          (len(metadata['symbols']), len(metadata['relocations']), metadata['text'], metadata['data'], metadata['bss']))
    for row in metadata['symbols']:
        print('%08x %04x %s' % (row['address'], row['kind'], row['name']))


if __name__ == '__main__':
    main()
