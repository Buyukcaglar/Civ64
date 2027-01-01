"""Read-only Amiga resource decoding; outputs belong under the ignored build directory.

RNC1 uses canonical Huffman categories, little-endian control words and interleaved
literal runs. Format reference: ScummVM common/compression/rnc_deco.cpp.
This implementation uses a bounded reservoir and explicit output limits.
"""
from pathlib import Path
import argparse
import json
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'dos'))
from png import write_indexed, out_dir


def crc16(data):
    value = 0
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = (value >> 1) ^ (0xA001 if value & 1 else 0)
    return value


class RncBits:
    def __init__(self, data):
        self.data, self.pos, self.value, self.count = data, 0, 0, 0

    def bits(self, count):
        while self.count < count:
            if self.pos >= len(self.data):
                raise ValueError('truncated RNC control stream')
            word = int.from_bytes(self.data[self.pos:self.pos + 2], 'little')
            self.pos += 2
            self.value |= word << self.count
            self.count += 16
        result = self.value & ((1 << count) - 1)
        self.value >>= count
        self.count -= count
        return result

    def table(self, previous):
        count = self.bits(5)
        if not count:
            if previous is None:
                raise ValueError('RNC table reused before definition')
            return previous
        lengths = [self.bits(4) for _ in range(count)]
        if len(lengths) > 16:
            raise ValueError('invalid RNC category count')
        result, code = {}, 0
        for length in range(1, 16):
            for symbol, size in enumerate(lengths):
                if size == length:
                    if code >= 1 << 16:
                        raise ValueError('oversubscribed RNC tree')
                    result[length, code >> (16 - length)] = symbol
                    code += 1 << (16 - length)
        return result

    def number(self, table):
        code = 0
        for length in range(1, 16):
            code = code * 2 + self.bits(1)
            if (length, code) in table:
                category = table[length, code]
                return category if category < 2 else (1 << (category - 1)) + self.bits(category - 1)
        raise ValueError('invalid RNC code')

    def literal(self, count):
        if count == 0:
            return b''
        end = self.pos + count
        if end > len(self.data):
            raise ValueError('truncated RNC literals')
        result = self.data[self.pos:end]
        self.pos = end
        return result


def unpack_rnc(data):
    if data[:3] != b'RNC':
        return data
    if len(data) < 18 or data[3] != 1:
        raise ValueError('unsupported RNC method/header')
    size, packed, out_crc, in_crc, _, blocks = struct.unpack('>IIHHBB', data[4:18])
    if size > 16 * 1024 * 1024 or len(data) != packed + 18 or not blocks:
        raise ValueError('invalid RNC sizes')
    payload = data[18:]
    if crc16(payload) != in_crc:
        raise ValueError('RNC packed CRC mismatch')
    bits, result = RncBits(payload), bytearray()
    if bits.bits(2):
        raise ValueError('protected RNC stream')
    raw = distance = length = None
    for _ in range(blocks):
        raw, distance, length = bits.table(raw), bits.table(distance), bits.table(length)
        count = bits.bits(16)
        if not count:
            raise ValueError('empty RNC block')
        for index in range(count):
            n = bits.number(raw)
            if n > size - len(result):
                raise ValueError('RNC literal output overflow')
            result.extend(bits.literal(n))
            if index + 1 < count:
                offset, n = bits.number(distance) + 1, bits.number(length) + 2
                if offset > len(result) or n > size - len(result):
                    raise ValueError('invalid RNC match')
                for _ in range(n):
                    result.append(result[-offset])
    if len(result) != size or crc16(result) != out_crc:
        raise ValueError('RNC unpacked size/CRC mismatch')
    return bytes(result)


def decode_pix(data):
    """Amiga 0206 pictures: BE dimensions/RGB4 palette; word-swapped LZW/RLE.

    The width byte is the low byte of the BE word at 70. Its high byte is
    the first eight compressed bits. Decoded bytes are chunky palette indices.
    """
    if len(data) < 74 or len(data) % 2 or data[:2] != b'\x02\x06' or data[71] != 11:
        raise ValueError('unsupported Amiga PIX header')
    w, h = struct.unpack_from('>HH', data, 2)
    if not 0 < w <= 320 or not 0 < h <= 200:
        raise ValueError('invalid Amiga PIX dimensions')
    colours = struct.unpack_from('>32H', data, 6)
    if any(c > 0xfff for c in colours):
        raise ValueError('invalid Amiga RGB4 palette')
    palette = [tuple(((c >> shift) & 15) * 17 for shift in (8, 4, 0)) for c in colours]
    stream = data[70:71] + b''.join(data[i:i + 2][::-1] for i in range(72, len(data), 2))
    pos, width, count, previous = 0, 9, 256, None
    table = [bytes([i]) for i in range(256)] + [b''] * 1792
    stale = [False] * 2048
    previous_stale = False
    output, pending, last = bytearray(), False, 0
    while len(output) < w * h:
        if pos + width > len(stream) * 8:
            raise ValueError('truncated PIX code')
        code = (int.from_bytes(stream[pos // 8:pos // 8 + 3], 'little') >> (pos % 8)) & ((1 << width) - 1)
        pos += width
        if code > count or code == 256 or (code < count and stale[code]) or (code == count and (previous is None or previous_stale)):
            raise ValueError('invalid PIX dictionary reference')
        value = table[code] if code < count else previous + previous[:1]
        if not value or len(value) > 64000:
            raise ValueError('invalid PIX expansion')
        table[count] = (previous or b'\0') + value[:1]
        stale[count] = count == 256 or previous_stale
        previous_stale = stale[code] if code < count else previous_stale
        count += 1
        if count == 1 << width:
            width += 1
            if width == 12:
                width, count = 9, 256
                table[256:] = [b''] * 1792
                stale[256:] = [False] * 1792
        previous = value
        for byte in value:
            if pending:
                pending = False
                if byte == 0:
                    last = 0x90
                    output.append(last)
                elif byte >= 2:
                    output.extend(bytes([last]) * (byte - 1))
                else:
                    raise ValueError('invalid PIX repeat length')
            elif byte == 0x90:
                pending = True
            else:
                output.append(byte)
                last = byte
            # The image reader stops at its declared pixel count, before pad codes.
            if len(output) >= w * h:
                break
    if len(output) != w * h or max(output) >= len(palette):
        raise ValueError('PIX pixel/palette range')
    return w, h, bytes(output), palette, bytes([255]) * (w * h), {}


def decode_ilbm(data):
    if data[:4] != b'FORM' or data[8:12] != b'ILBM' or len(data) < 12:
        raise ValueError('unsupported IFF form')
    end = 8 + int.from_bytes(data[4:8], 'big')
    if end > len(data):
        raise ValueError('truncated IFF form')
    pos, chunks = 12, {}
    while pos + 8 <= end:
        tag, size = data[pos:pos + 4], int.from_bytes(data[pos + 4:pos + 8], 'big')
        pos += 8
        if pos + size + (size & 1) > end:
            raise ValueError('truncated IFF chunk')
        if tag in chunks and tag in (b'BMHD', b'CMAP', b'BODY', b'CAMG'):
            raise ValueError('duplicate IFF image chunk')
        chunks[tag] = data[pos:pos + size]
        pos += size + (size & 1)
    if pos != end:
        raise ValueError('partial IFF chunk header')
    header, body, cmap = chunks[b'BMHD'], chunks.get(b'BODY', b''), chunks[b'CMAP']
    if len(header) != 20:
        raise ValueError('invalid BMHD size')
    camg = chunks.get(b'CAMG', b'\0' * 4)
    if len(camg) != 4 or int.from_bytes(camg, 'big') & 0x880:
        raise ValueError('HAM and EHB ILBM modes require a separate decoder')
    w, h = struct.unpack_from('>HH', header)
    planes, mask, compression = header[8:11]
    if not 0 < w <= 640 or not 0 < h <= 400 or not 0 < planes <= 8 or mask not in (0, 1, 2) or compression > 1:
        raise ValueError('unsupported ILBM layout')
    row = ((w + 15) // 16) * 2
    decoded, src = bytearray(), 0
    total = row * (planes + (mask == 1)) * h
    while len(decoded) < total:
        if src >= len(body):
            raise ValueError('truncated ILBM pixels')
        count = body[src]; src += 1
        if not compression:
            decoded.extend(body); break
        if count < 128:
            count += 1
            if count > row - len(decoded) % row: raise ValueError('ByteRun literal crosses plane row')
            if src + count > len(body): raise ValueError('truncated ByteRun literal')
            decoded.extend(body[src:src + count]); src += count
        elif count > 128:
            if src == len(body): raise ValueError('truncated ByteRun repeat')
            if 257 - count > row - len(decoded) % row: raise ValueError('ByteRun repeat crosses plane row')
            decoded.extend(body[src:src + 1] * (257 - count)); src += 1
        if len(decoded) > total: raise ValueError('ByteRun output overflow')
    if len(decoded) != total: raise ValueError('wrong ILBM body size')
    output = bytearray(w * h)
    for y in range(h):
        for p in range(planes):
            start = (y * (planes + (mask == 1)) + p) * row
            for x in range(w):
                output[y * w + x] |= ((decoded[start + x // 8] >> (7 - x % 8)) & 1) << p
    # This OCS/ECS edition loads the high four component bits into RGB4 registers.
    palette = [tuple((v >> 4) * 17 for v in cmap[i:i + 3]) for i in range(0, len(cmap), 3)]
    if len(cmap) % 3 or not palette or max(output) >= len(palette):
        raise ValueError('ILBM palette range')
    transparent = int.from_bytes(header[12:14], 'big')
    alpha = bytearray([255]) * (w * h)
    if mask == 2:
        alpha = bytearray(0 if p == transparent else 255 for p in output)
    elif mask == 1:
        for y in range(h):
            start = (y * (planes + 1) + planes) * row
            for x in range(w):
                alpha[y * w + x] = 255 if (decoded[start + x // 8] >> (7 - x % 8)) & 1 else 0
    info = dict(masking=mask, transparent_index=transparent, camg=int.from_bytes(camg, 'big'))
    return w, h, bytes(output), palette, bytes(alpha), info


def decode_font(data):
    """Single-hunk DiskFontHeader/TextFont; preserve spacing and signed kerning.

    TextFont member offsets: Commodore graphics/text.h and Structure.offs.
    Disk font relocations must point into its sole hunk.
    """
    def u32(offset):
        if offset < 0 or offset + 4 > len(data): raise ValueError('truncated font hunk')
        return int.from_bytes(data[offset:offset + 4], 'big')
    if [u32(i) for i in (0, 4, 8, 12, 16, 24)] != [1011, 0, 1, 0, 0, 1001]:
        raise ValueError('unsupported diskfont hunk layout')
    size = u32(28) * 4
    if size > (u32(20) & 0x3fffffff) * 4 or size < 110 or 32 + size > len(data):
        raise ValueError('invalid diskfont hunk size')
    body, pos, relocations = data[32:32 + size], 32 + size, set()
    while pos < len(data):
        tag = u32(pos); pos += 4
        if tag == 1010:
            if pos != len(data): raise ValueError('trailing diskfont hunks')
            break
        if tag == 1008:
            while True:
                words = u32(pos); pos += 4
                if not words: break
                if words > (len(data) - pos - 4) // 4: raise ValueError('truncated font symbol')
                pos += words * 4 + 4
            continue
        if tag != 1004: raise ValueError('unsupported diskfont hunk record')
        while True:
            count = u32(pos); pos += 4
            if not count: break
            target = u32(pos); pos += 4
            if target != 0: raise ValueError('external diskfont relocation')
            for _ in range(count):
                offset = u32(pos); pos += 4
                if offset + 4 > size or offset & 1 or offset in relocations:
                    raise ValueError('invalid diskfont relocation')
                relocations.add(offset)
    else:
        raise ValueError('missing diskfont HUNK_END')
    if body[:4] != b'\x70\0\x4e\x75' or int.from_bytes(body[18:20], 'big') != 0xf80:
        raise ValueError('invalid diskfont header')
    tf = 58
    def word(offset, signed=False):
        return int.from_bytes(body[tf + offset:tf + offset + 2], 'big', signed=signed)
    def pointer(offset, optional=False):
        at = tf + offset
        value = int.from_bytes(body[at:at + 4], 'big')
        if optional and value == 0: return 0
        if at not in relocations or not 0 <= value < size:
            raise ValueError('unrelocated or out-of-range diskfont table')
        return value
    height, baseline = word(20), word(26)
    first, last = body[tf + 32:tf + 34]
    bitmap, modulo, loc = pointer(34), word(38), pointer(40)
    space, kern = pointer(44, True), pointer(48, True)
    count = last - first + 1  # only declared characters, no inferred extra default glyph
    if not 0 < height <= 64 or not modulo or first > last or bitmap + modulo * height > size:
        raise ValueError('invalid diskfont bitmap')
    if loc + count * 4 > size or any(p and p + count * 2 > size for p in (space, kern)):
        raise ValueError('truncated diskfont metrics')
    glyphs = []
    for i in range(count):
        bit, width = struct.unpack_from('>HH', body, loc + i * 4)
        if bit + width > modulo * 8 or width > 64: raise ValueError('invalid glyph extent')
        advance = int.from_bytes(body[space + i * 2:space + i * 2 + 2], 'big', signed=True) if space else word(24)
        bearing = int.from_bytes(body[kern + i * 2:kern + i * 2 + 2], 'big', signed=True) if kern else 0
        pixels = bytes((body[bitmap + y * modulo + (bit + x) // 8] >> (7 - (bit + x) % 8)) & 1
                       for y in range(height) for x in range(width))
        glyphs.append(dict(code=first + i, width=width,
                           advance=advance, bearing=bearing, pixels=pixels))
    return dict(height=height, baseline=baseline, first=first, last=last, glyphs=glyphs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    source, output = args.source.resolve(), args.output.resolve()
    if not source.is_dir():
        raise ValueError('source must be an existing directory')
    out_dir(str(output))
    if source == output or source in output.parents or output in source.parents:
        raise ValueError('source and output must be separate directories')
    report = []
    for file in sorted(source.rglob('*')):
        if not file.is_file():
            continue
        relative, data = file.relative_to(source), file.read_bytes()
        try:
            decoded = unpack_rnc(data)
        except ValueError as error:
            raise ValueError(f'{relative}: {error}') from error
        dest = output / relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(decoded)
        report.append(dict(path=relative.as_posix(), stored=len(data), unpacked=len(decoded),
                           rnc=data[:3] == b'RNC', signature=decoded[:12].hex()))
        if relative.suffix == '.pix' or decoded[:12].startswith(b'FORM') and decoded[8:12] == b'ILBM':
            try:
                w, h, pixels, palette, alpha, info = decode_pix(decoded) if relative.suffix == '.pix' else decode_ilbm(decoded)
            except (ValueError, KeyError) as error:
                raise ValueError(f'{relative}: {error}') from error
            write_indexed(str(output / 'images' / (relative.as_posix() + '.png')), w, h, pixels, palette)
            (output / 'images' / (relative.as_posix() + '.mask')).write_bytes(alpha)
            report[-1].update(width=w, height=h, colours=len(palette), kind='pix' if relative.suffix == '.pix' else 'ilbm', **info)
        elif relative.parts[:2] == ('fonts', 'civ'):
            font = decode_font(decoded)
            cell = max(g['width'] for g in font['glyphs']) + 2
            w, h = cell * 16, ((len(font['glyphs']) + 15) // 16) * (font['height'] + 2)
            pixels = bytearray(w * h)
            for i, glyph in enumerate(font['glyphs']):
                for y in range(font['height']):
                    x0, y0 = i % 16 * cell, i // 16 * (font['height'] + 2) + y
                    pixels[y0 * w + x0:y0 * w + x0 + glyph['width']] = glyph['pixels'][y * glyph['width']:(y + 1) * glyph['width']]
            write_indexed(str(output / 'images' / ('font' + relative.name + '.png')), w, h, pixels, [(0, 0, 0), (255, 255, 255)])
            report[-1].update(kind='font', height=font['height'], baseline=font['baseline'], first=font['first'], last=font['last'],
                              glyphs=[{k: v for k, v in g.items() if k != 'pixels'} for g in font['glyphs']])
    (output / 'inventory.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f'Decoded {len(report)} files; {sum(row["rnc"] for row in report)} RNC containers')


if __name__ == '__main__':
    main()
