"""otfeature.py - an OpenType single-substitution feature (for example Georgia's `lnum`, its lining figures) applied
to a TrueType font's character map in memory, so a renderer without OpenType layout (Pillow without libraqm, GDI)
draws the feature's glyphs for those characters.

    font_with_feature(path, 'lnum', '0123456789') -> bytes of the font whose cmap maps each of those characters to
                                                    the glyph the feature substitutes (None when it has none)

The font file is only read; the changed copy lives in memory (ImageFont.truetype(io.BytesIO(...))) and is never
written or shipped: the pack carries only the rendered atlases.  Only the format 4 (3, 1) Unicode BMP map is rebuilt
(a single-subtable cmap); GSUB lookups of type 1 (formats 1 and 2), also inside type 7 extensions, are read.
"""
import struct


def _u16(b, o):
    return struct.unpack_from('>H', b, o)[0]


def _u32(b, o):
    return struct.unpack_from('>I', b, o)[0]


def _tables(b):
    n = _u16(b, 4)
    t = {}
    for i in range(n):
        tag, _cs, off, ln = struct.unpack_from('>4sIII', b, 12 + 16 * i)
        t[tag.decode('latin-1')] = (off, ln, 12 + 16 * i)
    return t


def _cmap4(b, cm):
    """the (3, 1) format 4 subtable's map {code point: glyph}"""
    n = _u16(b, cm + 2)
    for i in range(n):
        pid, eid, off = struct.unpack_from('>HHI', b, cm + 4 + 8 * i)
        st = cm + off
        if pid == 3 and eid == 1 and _u16(b, st) == 4:
            segx2 = _u16(b, st + 6)
            ends = st + 14
            starts = ends + segx2 + 2
            deltas = starts + segx2
            ros = deltas + segx2
            m = {}
            for s in range(segx2 // 2):
                end, start = _u16(b, ends + 2 * s), _u16(b, starts + 2 * s)
                delta, ro = _u16(b, deltas + 2 * s), _u16(b, ros + 2 * s)
                for c in range(start, end + 1):
                    if c == 0xFFFF:
                        continue
                    if ro == 0:
                        g = (c + delta) & 0xFFFF
                    else:
                        g = _u16(b, ros + 2 * s + ro + 2 * (c - start))
                        g = (g + delta) & 0xFFFF if g else 0
                    if g:
                        m[c] = g
            return m
    raise ValueError('no (3, 1) format 4 cmap')


def _coverage(b, o):
    fmt = _u16(b, o)
    if fmt == 1:
        return [_u16(b, o + 4 + 2 * i) for i in range(_u16(b, o + 2))]
    out = []
    for i in range(_u16(b, o + 2)):
        s, e, _k = struct.unpack_from('>HHH', b, o + 4 + 6 * i)
        out.extend(range(s, e + 1))
    return out


def _single(b, st):
    """a single-substitution subtable's map {glyph: glyph}"""
    fmt = _u16(b, st)
    cov = _coverage(b, st + _u16(b, st + 2))
    if fmt == 1:
        d = _u16(b, st + 4)
        return {g: (g + d) & 0xFFFF for g in cov}
    return {g: _u16(b, st + 6 + 2 * i) for i, g in enumerate(cov)}


def feature_map(b, tag):
    """{glyph: glyph} of the GSUB feature `tag`'s single substitutions (every script's)"""
    t = _tables(b)
    if 'GSUB' not in t:
        return {}
    g = t['GSUB'][0]
    fl, ll = g + _u16(b, g + 6), g + _u16(b, g + 8)
    lookups = set()
    for i in range(_u16(b, fl)):
        ftag = b[fl + 2 + 6 * i:fl + 6 + 6 * i].decode('latin-1')
        if ftag == tag:
            f = fl + _u16(b, fl + 6 + 6 * i)
            lookups.update(_u16(b, f + 4 + 2 * k) for k in range(_u16(b, f + 2)))
    out = {}
    for li in sorted(lookups):
        lk = ll + _u16(b, ll + 2 + 2 * li)
        ltype = _u16(b, lk)
        for k in range(_u16(b, lk + 4)):
            st = lk + _u16(b, lk + 6 + 2 * k)
            ty = ltype
            if ty == 7:
                ty = _u16(b, st + 2)
                st = st + _u32(b, st + 4)
            if ty == 1:
                out.update(_single(b, st))
    return out


def _build_cmap4(m):
    codes = sorted(c for c in m if c < 0xFFFF)
    segs = []
    for c in codes:
        if segs and c == segs[-1][1] + 1 and m[c] == m[segs[-1][1]] + 1:
            segs[-1][1] = c
        else:
            segs.append([c, c])
    segs.append([0xFFFF, 0xFFFF])
    n = len(segs)
    ends = b''.join(struct.pack('>H', e) for _, e in segs)
    starts = b''.join(struct.pack('>H', s) for s, _ in segs)
    deltas = b''.join(struct.pack('>H', ((m[s] - s) & 0xFFFF) if s != 0xFFFF else 1) for s, _ in segs)
    ros = b'\0\0' * n
    es = 0
    while (2 << es) <= n:
        es += 1
    sr = 2 * (1 << es)
    body = struct.pack('>HHHH', 2 * n, sr, es, 2 * n - sr) + ends + b'\0\0' + starts + deltas + ros
    sub = struct.pack('>HHH', 4, 6 + len(body), 0) + body
    return struct.pack('>HHHHI', 0, 1, 3, 1, 12) + sub


def font_with_feature(path, tag, chars):
    """the font's bytes with `chars` mapped to the feature's glyphs (None when the feature changes none of them)"""
    b = bytearray(open(path, 'rb').read())
    if bytes(b[:4]) == b'ttcf':
        raise ValueError('a collection: name one font')
    t = _tables(b)
    m = _cmap4(b, t['cmap'][0])
    sub = feature_map(bytes(b), tag)
    changed = 0
    for ch in chars:
        g = m.get(ord(ch))
        if g is not None and g in sub and sub[g] != g:
            m[ord(ch)] = sub[g]
            changed += 1
    if not changed:
        return None
    cmap = _build_cmap4(m)
    while len(b) % 4:
        b.append(0)
    off = len(b)
    b += cmap
    rec = t['cmap'][2]
    struct.pack_into('>4sIII', b, rec, b'cmap', 0, off, len(cmap))
    return bytes(b)
