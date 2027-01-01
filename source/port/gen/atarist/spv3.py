"""Bounded SPv3 data decoding for private Atari asset recovery.

Format/instruction authority: THE FIREHAWKS'92 UNPACK3.S, preserved at
https://github.com/ggnkua/Atari_ST_Sources/blob/63e0a458f522f4cd47e7941d02e693ad776fe0af/ASM/Firehawks/S_PACK.III/SPV3_S/UNPACK3.S
No 68000 code, OS services, game or emulator is executed.
"""
import struct


def unpack(data):
    if len(data) < 32 or data[:4] != b'SPv3' or data[4:6] != b'\0\0':
        raise ValueError('not a single-block SPv3 data file')
    packed, size = struct.unpack_from('>II', data, 8)
    if packed != len(data) or not 16 <= size <= 16*1024*1024:
        raise ValueError('invalid SPv3 sizes')
    src, out = bytearray(data), bytearray(size)
    src[:16] = src[-16:]
    pos, dest, seed = packed-16, size, 0
    table = bytearray(512)

    def byte():
        nonlocal pos
        if pos <= 0:
            raise ValueError('SPv3 input underflow')
        pos -= 1
        return src[pos]

    def bit():
        nonlocal seed
        carry = seed >> 7
        seed = (seed << 1) & 255
        if not seed:
            value = byte()
            seed, carry = ((value << 1) | carry) & 255, value >> 7
        return carry

    def bits(count):
        if not 0 <= count <= 16:
            raise ValueError('SPv3 bit count')
        value = 0
        if count >= 8:
            value, count = byte(), count-8
        for _ in range(count):
            value = (value << 1) | bit()
        return value

    def word(at):
        if not 0 <= at <= len(table)-2:
            raise ValueError('SPv3 tree index')
        return int.from_bytes(table[at:at+2], 'big')

    def put_word(at, value):
        if not 0 <= at <= len(table)-2:
            raise ValueError('SPv3 tree overflow')
        table[at:at+2] = (value & 65535).to_bytes(2, 'big')

    def put(value):
        nonlocal dest
        if dest <= 0:
            raise ValueError('SPv3 output overflow')
        dest -= 1
        out[dest] = value & 255

    lo, hi = byte(), byte()
    flags = (hi << 8) | lo
    table[4] = lo
    odd = 1
    for i in range(7):
        if odd == lo:
            odd += 2
        table[5+i] = odd
        odd += 2
    table[12:16] = bytes((byte(),16,byte(),16))
    table[0:2] = bytes((0,byte()))
    literals = byte()
    if literals > 127:
        raise ValueError('SPv3 literal table overflow')
    for i in range(literals, -1, -1):
        table[273+i] = byte()
    marker = byte()
    table[272] = marker
    if marker:
        pos += 1
    nodes = byte()
    if nodes > 63:
        raise ValueError('SPv3 tree size')
    remaining, toggle, tree = nodes, 65535, 272
    seed = byte()
    for iteration in range(2*(nodes+1)):
        toggle ^= 65535
        if not bit():
            remaining -= 1
            current = nodes-iteration//2  # DBF D2 decrements after each pair.
            value = -2*(2*(current-remaining) + (toggle if toggle < 32768 else toggle-65536))
            tree -= 2
            put_word(tree, value)
        else:
            a = bits(3)*2
            if a:
                tree -= 1
                table[tree] = a
                tree -= 1
                table[tree] = bits(3)*2
            else:
                a = bits(3)*2
                value = a | word(14 if a else 12)
                tree -= 2
                put_word(tree, value)

    def distance(at, short=False):
        nonlocal pos, seed
        selector = table[at]
        if selector & 1 or selector > 14:
            raise ValueError('SPv3 distance selector')
        index = selector//2 - (1 if short else 0)
        counts = [3,4,5,7,8,9,10,11,12]
        bases = [-16,0,32,96,352,864,1888,3936,8032]
        n = bits(counts[index+1]+1)
        if lo:
            high, low = n & 65520, n & 15
            if low:
                carry, low = low & 1, low >> 1
                if not low:
                    return (high | (bits(3)*2)) + bases[index+1]
                pushed = seed & 1
                seed = (carry << 7) | (seed >> 1)
                if pushed:
                    if pos >= len(src):
                        raise ValueError('SPv3 bit pushback overflow')
                    src[pos] = seed
                    pos += 1
                    seed = 128
            n = high | table[4+low]
        return n + bases[index+1]

    def match(count, offset):
        if count > dest or offset < 0:
            raise ValueError('SPv3 match extent')
        for _ in range(count):
            at = dest + offset
            if at >= size:
                raise ValueError('SPv3 match before decoded history')
            put(out[at])

    put(byte())
    while pos > 0:
        at = 270
        for _ in range(128):
            if not bit():
                at -= 2
            code = word(at)
            if code < 32768:
                break
            at += code-65536
        else:
            raise ValueError('SPv3 cyclic tree')
        op = code & 255
        if op in (2,4,6,8,10):
            match(op//2+2, distance(at))
        elif op == 12:
            n = bits(4)
            if n:
                n += 5
            else:
                n = byte()
                n = n+20 if n else bits(14)+276
            match(n+2, distance(at))
        elif op == 14:
            match(2,distance(at,True)+16)
        elif op in (16,18):
            index = bits(table[at]+1) + (word(0) if op == 18 else 0)
            if index >= literals:
                raise ValueError('SPv3 literal index')
            put(table[274+index])
        elif op == 20:
            put(table[273])
        elif op == 22:
            delta = bits(4)
            delta = ~(delta >> 1) if delta & 1 else delta >> 1
            if dest >= size:
                raise ValueError('SPv3 delta without history')
            put(out[dest]+delta)
        elif op == 24:
            put(byte())
        else:
            raise ValueError('SPv3 invalid operation %d' % op)
    if dest:
        raise ValueError('SPv3 output incomplete: %d prefix bytes' % dest)
    if flags & 32768:
        for start in range(0,size-7,8):
            planes = [0,0,0,0]
            for value in struct.unpack_from('>4H',out,start):
                for _ in range(4):
                    for i in range(4):
                        planes[i] = ((planes[i] << 1) | (value >> 15)) & 65535
                        value = (value << 1) & 65535
            struct.pack_into('>4H',out,start,*planes)
    return bytes(out)
