"""Read-only FAT12 Atari ST disk intake. Originals and decoded art stay external.

Extracts regular 8.3 files, verifies chains and duplicate disk files, and writes
provenance under the ignored build directory. Never follows names outside it.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'dos'))
from png import out_dir, write_indexed


def decode_image(data):
    """Native iff_decomp/ConvertPic: five encoded planes, four displayed.

    Deliberately consumes only the native visible prefix, not the unused bottom
    56 rows. Native uses signed ByteRun counts (including -128 as repeat129),
    floor(width/8) copied bytes, and ignores CMAP/masking/FORM length.
    """
    if len(data) < 40 or data[:4] != b'FORM' or data[8:16] != b'ILBMBMHD':
        raise ValueError('unsupported Atari ILBM')
    width, height = struct.unpack_from('>HH', data, 20)
    if not 8 <= width <= 320 or not 0 < height <= 400 or data[28] != 5 or data[30] != 1:
        raise ValueError('unsupported Atari plane layout')
    height = min(height, 200)
    pos = 12
    while pos + 8 <= len(data):
        tag, n = data[pos:pos + 4], int.from_bytes(data[pos + 4:pos + 8], 'big')
        pos += 8
        if tag == b'BODY':
            break
        if n > len(data) - pos:
            raise ValueError('truncated Atari chunk')
        pos += n + (n & 1)
    else:
        raise ValueError('missing Atari BODY')
    end = min(len(data), pos + n)
    pixels = bytearray(width * height)
    for row in range(height * 5 - 1):
        plane, y = row % 5, row // 5
        decoded = bytearray()
        while len(decoded) < width // 8:
            if pos >= end:
                raise ValueError('truncated visible Atari plane')
            code = data[pos]; pos += 1
            count = 257 - code if code >= 128 else code + 1
            if count > 129 or len(decoded) + count > 168:
                raise ValueError('invalid Atari run')
            take = 1 if code >= 128 else count
            if take > end - pos:
                raise ValueError('truncated Atari run')
            decoded.extend(data[pos:pos + 1] * count if code >= 128 else data[pos:pos + count])
            pos += take
        if plane < 4:
            for x in range((width // 8) * 8):
                pixels[y * width + x] |= ((decoded[x // 8] >> (7 - x % 8)) & 1) << plane
    return width, height, bytes(pixels), pos


def palette(program):
    # _set_test_pal(68d5a): (word >> 1)&0x777, XBIOS Setcolor.
    words = struct.unpack_from('>16H', program, 28 + 0x6695c)
    return [tuple((((w >> (s + 1)) & 7) * 255 + 3) // 7 for s in (8, 4, 0)) for w in words]


def digest(data):
    return hashlib.sha256(data).hexdigest()


class Fat12:
    def __init__(self, data):
        self.data = data
        if len(data) < 512:
            raise ValueError('truncated disk')
        bps, spc, reserved, fats, entries, sectors, media, spf = struct.unpack_from('<HBHBHHBH', data, 11)
        if bps != 512 or spc not in (1, 2, 4, 8) or fats != 2 or not reserved or not spf or not entries or sectors * bps != len(data):
            raise ValueError('unsupported FAT12 geometry')
        self.cluster_size = bps * spc
        self.root_start = (reserved + fats * spf) * bps
        self.root_size = entries * 32
        self.data_start = self.root_start + ((self.root_size + bps - 1) // bps) * bps
        self.clusters = (len(data) - self.data_start) // self.cluster_size
        if not 0 < self.clusters < 4085:
            raise ValueError('not FAT12')
        self.fat = data[reserved * bps:(reserved + spf) * bps]
        if self.fat != data[(reserved + spf) * bps:(reserved + 2 * spf) * bps] or self.fat[:3] != bytes((media, 255, 255)):
            raise ValueError('FAT copies/header disagree')
        self.used = set()

    def chain(self, start):
        result, seen = bytearray(), set()
        while start < 0xff8:
            if not 2 <= start < self.clusters + 2 or start in seen or start in self.used:
                raise ValueError('invalid, cyclic or cross-linked FAT chain')
            seen.add(start)
            pos = self.data_start + (start - 2) * self.cluster_size
            result.extend(self.data[pos:pos + self.cluster_size])
            pos = start + start // 2
            if pos + 2 > len(self.fat):
                raise ValueError('FAT index overflow')
            pair = int.from_bytes(self.fat[pos:pos + 2], 'little')
            start = (pair >> 4) if start & 1 else pair & 0xfff
        self.used.update(seen)
        return bytes(result)

    def files(self, directory=None, prefix=''):
        directory = self.data[self.root_start:self.root_start + self.root_size] if directory is None else directory
        for pos in range(0, len(directory), 32):
            item = directory[pos:pos + 32]
            if item[0] == 0:
                break
            if item[0] == 0xe5 or item[11] & 8 or item[:1] == b'.':
                continue
            base, ext = item[:8].decode('ascii').rstrip(), item[8:11].decode('ascii').rstrip()
            name = (base + ('.' + ext if ext else '')).lower()
            if not re.fullmatch(r'[a-z0-9_!()~.-]+', name) or name in ('.', '..'):
                raise ValueError('unsafe FAT name')
            start, size = struct.unpack_from('<H', item, 26)[0], struct.unpack_from('<I', item, 28)[0]
            body = self.chain(start) if start else b''
            if item[11] & 16:
                yield from self.files(body, prefix + name + '/')
            else:
                if size > len(body) or (size and len(body) - size >= self.cluster_size):
                    raise ValueError('file size/chain mismatch')
                yield prefix + name, body[:size]


def extract(source, output):
    output = Path(out_dir(str(output)))
    output.mkdir(parents=True, exist_ok=True)
    files, disks = {}, []
    for disk in sorted(source.glob('*.st')):
        data = disk.read_bytes()
        disks.append(dict(name=disk.name, size=len(data), sha256=digest(data)))
        for name, body in Fat12(data).files():
            sha = digest(body)
            if name in files and files[name]['sha256'] != sha:
                # Disk-local resources must not silently replace one another.
                # Retain every variant; integration must resolve actual callers.
                key = 'disk-%d/%s' % (len(disks), name)
                target = output / 'variants' / key
                target.parent.mkdir(parents=True, exist_ok=True)
                if target.exists() and target.read_bytes() != body:
                    raise ValueError('different existing disk-local variant: ' + key)
                target.write_bytes(body)
                files[key] = dict(path=name, variant=key, size=len(body), sha256=sha, disks=[disk.name])
                continue
            if name not in files:
                target = output / 'data' / name
                target.parent.mkdir(parents=True, exist_ok=True)
                if target.exists() and target.read_bytes() != body:
                    raise ValueError('refusing to replace different extracted file: ' + name)
                target.write_bytes(body)
                files[name] = dict(path=name, size=len(body), sha256=sha, disks=[])
            files[name]['disks'].append(disk.name)
    if not disks:
        raise ValueError('no .st disk images')
    inventory = dict(disks=disks, files=[files[k] for k in sorted(files)])
    (output / 'disk-inventory.json').write_text(json.dumps(inventory, indent=2) + '\n', encoding='utf-8')
    decoded = output / 'decoded'
    decoded.mkdir(exist_ok=True)
    pal = palette((output / 'data/game.prg').read_bytes())
    images = []
    for row in inventory['files']:
        if Path(row['path']).suffix not in ('.lbm', '.bbm'):
            continue
        path = output / 'variants' / row['variant'] if 'variant' in row else output / 'data' / row['path']
        try:
            w, h, px, consumed = decode_image(path.read_bytes())
        except ValueError as error:
            images.append(dict(path=row['path'], variant=row.get('variant'), error=str(error)))
            continue
        images.append(dict(path=row['path'], variant=row.get('variant'), width=w, height=h,
                           visible_sha256=digest(px), consumed=consumed, max_index=max(px)))
        write_indexed(str(decoded / (row.get('variant', row['path']).replace('/', '-') + '.png')), w, h, px, pal)
    for image in images:
        if image['variant'] and 'error' not in image:
            other = next(x for x in images if x['path'] == image['path'] and not x['variant'])
            if 'error' in other or image['visible_sha256'] != other['visible_sha256']:
                raise ValueError('disk-local artwork needs explicit selection: ' + image['path'])
    (decoded / 'inventory.json').write_text(json.dumps(images, indent=2) + '\n', encoding='utf-8')
    return inventory


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    result = extract(args.source, args.output)
    print('%d disks, %d files and %d preserved variants' % (len(result['disks']),
          sum('variant' not in r for r in result['files']),sum('variant' in r for r in result['files'])))
    for row in result['files']:
        print('%7d %s' % (row['size'], row['path']))


if __name__ == '__main__':
    main()
