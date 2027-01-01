"""make_startup.py - MODERN-16: Civ1RE's accepted Modern startup art and its Georgia type in the asset store, for the
pack's `startup` section (docs/modern-pack-format.md "startup", docs/modern-civ1re-conformance.md).

    python -I make_startup.py [--civ1re DIR] [--root ROOT]

1. The images.  The abandoned Civ1RE project's accepted Modern retry bundle (GFX-031/034/039/043, EV-196: the
   bundle its Run-Civilization.cmd packages as build/native-c/modern-retry, the same files as assets/modern-retry)
   is copied into ROOT/startup/ (default assets/modern-civ64, outside the repository): the fourteen layers its
   renderer draws (civ_modern_presentation.c: the eight Birth scenes, the single Intro panorama, the menu stone,
   the title, the briefing frame, the difficulty reference and the portraits).  panorama-center/-right and
   credits-background are loaded there but never drawn (the panorama's right half replaces panorama-center), so
   they are left out.  ROOT/startup/startup.json lists each role, file and SHA-256 and the Civ1RE manifest's version.

2. The type.  Civ1RE draws with the system's Georgia through GDI (CreateFontW(-h, ..., ANTIALIASED_QUALITY,
   VARIABLE_PITCH | FF_ROMAN, "Georgia"), DrawTextW); its fonts are not files of the bundle.  civ64's presentation
   is portable, so the same GDI calls draw each character once here into an atlas per height (58 the credits, 38
   the headings, 32 the body and options, 24 the small text and buttons): ROOT/startup/fonts/georgia-<h>.png (white,
   alpha = the grey anti-aliased coverage) and georgia-<h>.json {"face", "px", "height" (tmHeight), "ascent",
   "glyphs": [[code point, x, y, w, h, ox, oy, advance], ...]}: the glyph's ink box in the atlas, its offset from
   the pen's top-left and the GDI advance (GetTextExtentPoint32W of the character; GDI lays a string out as the sum
   of them, without kerning).  The characters: printable ASCII, Windows-1252's 0x80..0xFF and the Turkish letters
   of the credits.  No font file is copied; the atlases are rendered images, like make_glyphs.py's.

Windows only (ctypes GDI); PIL writes the PNGs.
"""
import argparse
import ctypes
import ctypes.wintypes as wt
import hashlib
import json
import os
import shutil
import sys

from PIL import Image

ROOT = os.environ.get('CIV_MODERN_ROOT', 'C:/civ64-work/assets/modern-civ64')
CIV1RE = 'C:/civ64-work/build/native-c/modern-retry'
ROLES = [('birth-%02d' % k, 'birth-%02d.png' % k) for k in range(1, 9)] + [
    ('intro-panorama', 'intro-panorama-v1.png'), ('menu-background', 'menu-background.png'),
    ('title', 'title-alpha.png'), ('briefing-frame', 'briefing-frame.png'),
    ('difficulty', 'difficulty-reference.png'), ('portraits', 'portraits.png')]
HEIGHTS = (58, 38, 32, 24)
EXTRA = 'ĞğİıŞş'


def codepoints():
    cps = set(range(0x20, 0x7F))
    for b in range(0x80, 0x100):
        try:
            cps.add(ord(bytes([b]).decode('cp1252')))
        except UnicodeDecodeError:
            pass
    cps.update(ord(c) for c in EXTRA)
    return sorted(cps)


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [('biSize', wt.DWORD), ('biWidth', wt.LONG), ('biHeight', wt.LONG), ('biPlanes', wt.WORD),
                ('biBitCount', wt.WORD), ('biCompression', wt.DWORD), ('biSizeImage', wt.DWORD),
                ('biXPelsPerMeter', wt.LONG), ('biYPelsPerMeter', wt.LONG), ('biClrUsed', wt.DWORD),
                ('biClrImportant', wt.DWORD)]


class TEXTMETRICW(ctypes.Structure):
    _fields_ = [('tmHeight', wt.LONG), ('tmAscent', wt.LONG), ('tmDescent', wt.LONG),
                ('tmInternalLeading', wt.LONG), ('tmExternalLeading', wt.LONG), ('tmAveCharWidth', wt.LONG),
                ('tmMaxCharWidth', wt.LONG), ('tmWeight', wt.LONG), ('tmOverhang', wt.LONG),
                ('tmDigitizedAspectX', wt.LONG), ('tmDigitizedAspectY', wt.LONG), ('tmFirstChar', wt.WCHAR),
                ('tmLastChar', wt.WCHAR), ('tmDefaultChar', wt.WCHAR), ('tmBreakChar', wt.WCHAR),
                ('tmItalic', ctypes.c_byte), ('tmUnderlined', ctypes.c_byte), ('tmStruckOut', ctypes.c_byte),
                ('tmPitchAndFamily', ctypes.c_byte), ('tmCharSet', ctypes.c_byte)]


def render_font(px, out_dir, face_name='Georgia', file_name=None):
    """MODERN-19: face_name and file_name (default georgia-<px>) let make_style.py render its own faces"""
    gdi = ctypes.windll.gdi32
    gdi.CreateFontW.restype = wt.HFONT
    gdi.CreateCompatibleDC.restype = wt.HDC
    gdi.CreateDIBSection.restype = wt.HBITMAP
    gdi.SelectObject.restype = wt.HGDIOBJ
    gdi.SelectObject.argtypes = [wt.HDC, wt.HGDIOBJ]
    gdi.CreateDIBSection.argtypes = [wt.HDC, ctypes.c_void_p, wt.UINT, ctypes.POINTER(ctypes.c_void_p),
                                     wt.HANDLE, wt.DWORD]
    gdi.TextOutW.argtypes = [wt.HDC, ctypes.c_int, ctypes.c_int, wt.LPCWSTR, ctypes.c_int]
    gdi.GetTextExtentPoint32W.argtypes = [wt.HDC, wt.LPCWSTR, ctypes.c_int, ctypes.POINTER(wt.SIZE)]
    gdi.GetTextMetricsW.argtypes = [wt.HDC, ctypes.POINTER(TEXTMETRICW)]
    gdi.GetTextFaceW.argtypes = [wt.HDC, ctypes.c_int, wt.LPWSTR]
    gdi.GetGlyphIndicesW.argtypes = [wt.HDC, wt.LPCWSTR, ctypes.c_int, ctypes.POINTER(wt.WORD), wt.DWORD]
    gdi.CreateCompatibleDC.argtypes = [wt.HDC]
    gdi.SetBkMode.argtypes = [wt.HDC, ctypes.c_int]
    gdi.SetTextColor.argtypes = [wt.HDC, wt.COLORREF]
    gdi.DeleteObject.argtypes = [wt.HGDIOBJ]
    gdi.DeleteDC.argtypes = [wt.HDC]
    font = gdi.CreateFontW(-px, 0, 0, 0, 400, 0, 0, 0, 1, 4, 0, 4, 2 | 0x10, face_name)
    dc = gdi.CreateCompatibleDC(None)
    old_font = gdi.SelectObject(dc, font)
    face = ctypes.create_unicode_buffer(64)
    gdi.GetTextFaceW(dc, 64, face)
    if face.value.lower() != face_name.lower():
        sys.exit('%s is not installed (GDI gave %s)' % (face_name, face.value))
    tm = TEXTMETRICW()
    gdi.GetTextMetricsW(dc, ctypes.byref(tm))
    pad = px
    cw, ch = 3 * px + 2 * pad, tm.tmHeight + 2 * pad
    bmi = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), cw, -ch, 1, 32, 0, 0, 0, 0, 0, 0)
    bits = ctypes.c_void_p()
    dib = gdi.CreateDIBSection(dc, ctypes.byref(bmi), 0, ctypes.byref(bits), None, 0)
    old_bmp = gdi.SelectObject(dc, dib)
    gdi.SetBkMode(dc, 1)
    gdi.SetTextColor(dc, 0xFFFFFF)
    cells = []
    for cp in codepoints():
        s = chr(cp)
        idx = wt.WORD()
        gdi.GetGlyphIndicesW(dc, s, 1, ctypes.byref(idx), 1)
        if idx.value == 0xFFFF:
            continue                    # Georgia has no glyph: the character is not drawn (Civ1RE refuses it)
        size = wt.SIZE()
        gdi.GetTextExtentPoint32W(dc, s, 1, ctypes.byref(size))
        gdi.GdiFlush()
        ctypes.memset(bits, 0, cw * ch * 4)
        gdi.TextOutW(dc, pad, pad, s, 1)
        gdi.GdiFlush()
        raw = ctypes.string_at(bits, cw * ch * 4)
        cov = [raw[i + 1] for i in range(0, len(raw), 4)]     # the green channel: the grey coverage
        x0, y0, x1, y1 = cw, ch, -1, -1
        for y in range(ch):
            row = cov[y * cw:(y + 1) * cw]
            if any(row):
                y0, y1 = min(y0, y), y
                xs = [x for x, v in enumerate(row) if v]
                x0, x1 = min(x0, xs[0]), max(x1, xs[-1])
        if x1 < 0:
            cells.append((cp, None, size.cx))
            continue
        w, h = x1 - x0 + 1, y1 - y0 + 1
        img = bytes(cov[(y0 + y) * cw + x0 + x] for y in range(h) for x in range(w))
        cells.append((cp, (x0 - pad, y0 - pad, w, h, img), size.cx))
    gdi.SelectObject(dc, old_bmp)
    gdi.SelectObject(dc, old_font)
    gdi.DeleteObject(dib)
    gdi.DeleteObject(font)
    gdi.DeleteDC(dc)
    # the atlas: rows 1024 wide, one pixel apart
    aw, x, y, rh = 1024, 0, 0, 0
    place = []
    for cp, ink, adv in cells:
        if ink is None:
            place.append((cp, 0, 0, 0, 0, 0, 0, adv, None))
            continue
        ox, oy, w, h, img = ink
        if x + w > aw:
            x, y, rh = 0, y + rh + 1, 0
        place.append((cp, x, y, w, h, ox, oy, adv, img))
        x += w + 1
        rh = max(rh, h)
    ah = y + rh + 1
    atlas = Image.new('RGBA', (aw, ah), (255, 255, 255, 0))
    pxs = atlas.load()
    for cp, gx, gy, w, h, ox, oy, adv, img in place:
        if img is None:
            continue
        for yy in range(h):
            for xx in range(w):
                pxs[gx + xx, gy + yy] = (255, 255, 255, img[yy * w + xx])
    name = file_name or 'georgia-%d' % px
    atlas.save(os.path.join(out_dir, name + '.png'), optimize=True)
    meta = {'face': face_name, 'px': px, 'height': tm.tmHeight, 'ascent': tm.tmAscent,
            'glyphs': [[cp, gx, gy, w, h, ox, oy, adv] for cp, gx, gy, w, h, ox, oy, adv, _ in place]}
    with open(os.path.join(out_dir, name + '.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(meta, f, separators=(',', ':'))
    return name, len(place), tm.tmHeight


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--civ1re', default=CIV1RE)
    ap.add_argument('--root', default=ROOT)
    a = ap.parse_args()
    out = os.path.join(a.root, 'startup')
    fonts = os.path.join(out, 'fonts')
    os.makedirs(fonts, exist_ok=True)
    meta = {}
    man = os.path.join(a.civ1re, 'manifest.json')
    if os.path.exists(man):
        with open(man, encoding='utf-8') as f:
            m = json.load(f)
        meta = {k: m.get(k) for k in ('format', 'version', 'task', 'authority')}
    images = []
    for role, name in ROLES:
        src = os.path.join(a.civ1re, name)
        shutil.copyfile(src, os.path.join(out, name))
        with open(src, 'rb') as f:
            images.append({'role': role, 'file': 'startup/' + name, 'sha256': hashlib.sha256(f.read()).hexdigest()})
    faces = []
    for px in HEIGHTS:
        name, n, height = render_font(px, fonts)
        faces.append({'px': px, 'file': 'startup/fonts/%s.png' % name, 'cells': 'startup/fonts/%s.json' % name})
        print('%s: %d characters, height %d' % (name, n, height))
    with open(os.path.join(out, 'startup.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump({'source': meta, 'from': a.civ1re, 'images': images, 'fonts': faces}, f, indent=1)
    print('%s: %d images, %d Georgia atlases' % (out, len(images), len(faces)))


if __name__ == '__main__':
    main()
