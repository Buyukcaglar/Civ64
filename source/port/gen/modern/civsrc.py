"""civsrc.py: read-only readers for the original Windows Civilization files (MODERN-05).

  read_rsc(path)        the Mac-format resource fork of civdata0..4.rsc: {(type, id): bytes}
  decode_cvpc(payload)  a CvPc picture (stripped GIF): Picture(w, h, palette, pixels, min_code)
  read_fon(path)        the raster FONT resources of civfonts.fon: {id: Font}
  read_ne(path)         any NE file's resources: {(type, id): bytes}
  decode_dib(d, cursor) an RT_CURSOR or RT_ICON resource: Dib(w, h, bpp, rgba rows, inverted pixels, hot spot)
  read_groups(res, t)   the RT_GROUP_CURSOR / RT_GROUP_ICON directories (MODERN-14)

The pixel values returned by decode_cvpc are the FILE colour indices (0 .. ncolors-1).  The game adds the
picture's colour base and 10 when it decodes (GR_PicRead 10B8:079D, PicDecompress literal + base + 10, docs
claude/docs/subsystems/graphics.md 2.9), so a system index k of a picture loaded at base b is file index
k - b - 10.  Nothing here writes to the input files.
"""
import struct


class FormatError(Exception):
    pass


# ---- Mac resource fork (OpenResFile 1190:0000; tests/harness/scenarios.py rsc_pictures) -------------------

def read_rsc(path):
    """{(type, id): payload bytes} of a civdataN.rsc file"""
    with open(path, 'rb') as f:
        b = f.read()
    data_off, map_off = struct.unpack_from('>II', b, 0)
    tl = map_off + struct.unpack_from('>H', b, map_off + 24)[0]
    out = {}
    ntypes = struct.unpack_from('>H', b, tl)[0] + 1
    for k in range(ntypes):
        e = tl + 2 + 8 * k
        rtype = b[e:e + 4].decode('latin-1')
        count = struct.unpack_from('>H', b, e + 4)[0] + 1
        ref = tl + struct.unpack_from('>H', b, e + 6)[0]
        for r in range(count):
            p = ref + 12 * r
            rid = struct.unpack_from('>h', b, p)[0]
            doff = int.from_bytes(b[p + 5:p + 8], 'big')
            n = struct.unpack_from('>I', b, data_off + doff)[0]
            out[(rtype, rid)] = b[data_off + doff + 4:data_off + doff + 4 + n]
    return out


# ---- CvPc (LoadGifPicture 10B8:11BC, PicDecompress; present/bs/pbs_assets.c pbs_cvpc_decode) ---------------

class Picture:
    def __init__(self, w, h, palette, pixels, min_code):
        self.w, self.h, self.palette, self.pixels, self.min_code = w, h, palette, pixels, min_code

    def px(self, x, y):
        return self.pixels[y * self.w + x]


def _lzw(data, min_code, expected):
    clear = 1 << min_code
    eoi = clear + 1
    width = min_code + 1
    table = [bytes((v,)) for v in range(clear)] + [b'', b'']
    nxt = eoi + 1
    prev = None
    out = bytearray()
    bitpos = 0
    nbits = len(data) * 8
    while True:
        if bitpos + width > nbits:
            raise FormatError('LZW stream ends before its end code')
        bp = bitpos >> 3
        code = (int.from_bytes(data[bp:bp + 3], 'little') >> (bitpos & 7)) & ((1 << width) - 1)
        bitpos += width
        if code == clear:
            table = table[:clear + 2]
            width = min_code + 1
            nxt = eoi + 1
            prev = None
            continue
        if code == eoi:
            break
        if code < len(table) and (code < clear or code > eoi):
            val = table[code]
        elif code == nxt and prev is not None:
            val = prev + prev[:1]
        else:
            raise FormatError('invalid LZW code %d' % code)
        out += val
        if len(out) > expected:
            raise FormatError('LZW output past width * height')
        if prev is not None and nxt < 4096:
            table.append(prev + val[:1])
            nxt += 1
            if nxt == (1 << width) and width < 12:
                width += 1
        prev = val
    return bytes(out)


def decode_cvpc(payload):
    if len(payload) < 8:
        raise FormatError('short CvPc')
    w, h = struct.unpack_from('>HH', payload, 0)
    min_code = payload[4]
    ncol = payload[5] + 1
    pend = 6 + 3 * ncol
    palette = [tuple(payload[i:i + 3]) for i in range(6, pend, 3)]
    comp = bytearray()
    pos = pend
    while True:
        n = payload[pos]
        pos += 1
        if n == 0:
            break
        comp += payload[pos:pos + n]
        pos += n
    pixels = _lzw(bytes(comp), min_code, w * h)
    if len(pixels) != w * h:
        raise FormatError('CvPc %dx%d decoded %d pixels' % (w, h, len(pixels)))
    return Picture(w, h, palette, pixels, min_code)


# ---- civfonts.fon: NE resource table, RT_FONT 0x8008, FNT v2/v3 raster fonts ------------------------------

class Font:
    def __init__(self, rid, face, points, height, ascent, first, last, default, glyphs, version):
        self.id, self.face, self.points, self.height, self.ascent = rid, face, points, height, ascent
        self.first, self.last, self.default, self.glyphs, self.version = first, last, default, glyphs, version
        # glyphs: {code: (width, rows)} where rows is a list of `height` ints, bit (width-1-x) = pixel x


def _fnt(rid, d):
    version = struct.unpack_from('<H', d, 0)[0]
    points = struct.unpack_from('<H', d, 68)[0]
    ascent = struct.unpack_from('<H', d, 74)[0]
    height = struct.unpack_from('<H', d, 88)[0]
    first, last, default = d[95], d[96], d[97]
    face_off = struct.unpack_from('<I', d, 105)[0]
    face = d[face_off:d.index(b'\0', face_off)].decode('latin-1') if face_off else ''
    if version == 0x200:
        tab, esz = 118, 4
    elif version == 0x300:
        tab, esz = 148, 6
    else:
        raise FormatError('FNT version 0x%x' % version)
    glyphs = {}
    for i in range(last - first + 1):
        e = tab + esz * i
        gw = struct.unpack_from('<H', d, e)[0]
        off = struct.unpack_from('<H' if esz == 4 else '<I', d, e + 2)[0]
        cols = (gw + 7) // 8
        rows = []
        for y in range(height):
            v = 0
            for c in range(cols):
                v = (v << 8) | d[off + c * height + y]
            rows.append(v >> (cols * 8 - gw) if gw else 0)
        glyphs[first + i] = (gw, rows)
    return Font(rid, face, points, height, ascent, first, last, first + default, glyphs, version)


def read_ne(path):
    """{(type, id): bytes} of an NE file's resource table (type and id without their integer bit 0x8000)"""
    with open(path, 'rb') as f:
        b = f.read()
    ne = struct.unpack_from('<I', b, 0x3C)[0]
    if b[ne:ne + 2] != b'NE':
        raise FormatError('not an NE file')
    rt = ne + struct.unpack_from('<H', b, ne + 0x24)[0]
    shift = struct.unpack_from('<H', b, rt)[0]
    p = rt + 2
    out = {}
    while True:
        tid = struct.unpack_from('<H', b, p)[0]
        if tid == 0:
            break
        count = struct.unpack_from('<H', b, p + 2)[0]
        p += 8
        for _ in range(count):
            off, ln, _flags, rid = struct.unpack_from('<HHHH', b, p)
            p += 12
            out[(tid & 0x7FFF, rid & 0x7FFF)] = b[off << shift:(off << shift) + (ln << shift)]
    return out


def read_fon(path):
    return {rid: _fnt(rid, d) for (t, rid), d in read_ne(path).items() if t == 8}


# ---- civ.exe cursors and icons (MODERN-14): RT_CURSOR 1, RT_ICON 3, RT_GROUP_CURSOR 12, RT_GROUP_ICON 14 ------

RT_CURSOR, RT_ICON, RT_GROUP_CURSOR, RT_GROUP_ICON = 1, 3, 12, 14


class Dib:
    """a cursor's or icon's image: rgba rows (alpha 0 transparent, 255 opaque), the AND-mask pixels whose colour
    is not black (screen inverted) listed apart, and a cursor's hot spot"""

    def __init__(self, w, h, bpp, rgba, inverted, hot):
        self.w, self.h, self.bpp, self.rgba, self.inverted, self.hot = w, h, bpp, rgba, inverted, hot


def decode_dib(d, cursor):
    """an RT_CURSOR (hot spot words first) or RT_ICON resource: BITMAPINFOHEADER of twice the height, the colour
    table, the XOR image and the AND mask, both bottom-up"""
    hot = None
    if cursor:
        hot = struct.unpack_from('<HH', d, 0)
        d = d[4:]
    hs, w, h2, _planes, bpp = struct.unpack_from('<IiiHH', d, 0)
    clr = struct.unpack_from('<I', d, 32)[0]
    h = h2 // 2
    if bpp not in (1, 4, 8):
        raise FormatError('DIB of %d bits' % bpp)
    ncol = clr or (1 << bpp)
    pal = [(d[hs + 4 * i + 2], d[hs + 4 * i + 1], d[hs + 4 * i]) for i in range(ncol)]
    xo = hs + 4 * ncol
    xs = ((w * bpp + 31) // 32) * 4
    ao = xo + xs * h
    ms = ((w + 31) // 32) * 4
    rgba, inverted = [], []
    for y in range(h):
        row = h - 1 - y
        out = []
        for x in range(w):
            bit = x * bpp
            v = (d[xo + row * xs + bit // 8] >> (8 - bpp - bit % 8)) & ((1 << bpp) - 1)
            m = (d[ao + row * ms + x // 8] >> (7 - x % 8)) & 1
            if m == 0:
                out.append(pal[v] + (255,))
            else:
                out.append((0, 0, 0, 0))
                if pal[v] != (0, 0, 0):
                    inverted.append((x, y))
        rgba.append(out)
    return Dib(w, h, bpp, rgba, inverted, hot)


def read_groups(res, group_type):
    """{group id: [(entry fields..., resource id)]} of RT_GROUP_CURSOR or RT_GROUP_ICON directories"""
    out = {}
    for (t, gid), d in res.items():
        if t != group_type:
            continue
        n = struct.unpack_from('<H', d, 4)[0]
        fmt = '<HHHHIH' if group_type == RT_GROUP_CURSOR else '<BBBBHHIH'
        out[gid] = [struct.unpack_from(fmt, d, 6 + 14 * k) for k in range(n)]
    return out
