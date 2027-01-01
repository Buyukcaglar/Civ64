"""make_cursors.py - the Modern cursors and civ.exe's icon (MODERN-14), drawn in code in the Modern skin of
make_chrome.py, for the pack's `cursors` and `exe` sections (docs/modern-pack-format.md "chrome, cursors, exe").

    python -I make_cursors.py [--super 8]

Inputs: source/manifest.json's `cursor/<id>` and `exe/icon/<id>` entries (export_sources.py --exe-only: each
original's hot spot and the name the pack gives it).  Only their geometry is read; no original pixel is copied.
Output: assets/modern-civ64/cursors/<name>.png, cursors/cursors.json (the pack's cursor entries {"cursor", "file",
"hotspot", "scale", "frames"}), exe/icon-<id>.png, exe/exe.json ({"resource", "file"}) and cursors/preview.png (each
cursor beside its original, over light and dark grounds, and the icon).

Every cursor is 32 x 32 logical pixels at SUPER image pixels per logical pixel (the game's cursors are 32 x 32; the
Windows host makes an alpha cursor of it at the game cursor's factors).  The shapes follow the originals' outlines
and meaning: dark (navy) shapes with a light rim where the original is black with a white rim, ivory shapes with a
navy rim where the original is white (the hand, the crosshair), gold accents, a soft drop shadow.  Each cursor's
hot spot is the original's, scaled: the centre of the original hot pixel, (x + 0.5, y + 0.5) x SUPER, and the
point the shape aims with (an arrow's tip) lies there.

- civ.exe/GROUP_CURSOR/128..143: hand, torch, crosshair, globe, hour glass, GO, question mark, the arrow to a box
  and the eight direction arrows (the game's direction cursors 0x87 + g_mouseDirectionKey).
- IDC/32512, the arrow: the host's cursor before the game sets its own (present.c modern_cursor); the game sets no
  predefined cursor (SetGameCursor 1098:096C only loads IDC_ARROW for id 0, it never sets it).
- IDC/32514, the hour glass: never set by the game either; given for completeness, as the format names it.
- The hour glasses (132 and IDC/32514) are animated: the sand runs down in 12 frames, then the glass turns over
  (4 frames squashed about its centre, a half turn), `durations_ms` on host time.
- civ.exe/GROUP_ICON/128, the minimised window's icon: the original's scene (a city skyline at dusk, a great
  pyramid before it, a figure in lapis and gold in front) as a rounded tile, opaque over the Modern desktop colour
  (make_chrome.DESKTOP): the compositor puts an icon over the icon's classic pixels, so its corners must not be
  transparent.  make_chrome.py's `icon` element is the same image.

MODERN-17, second direction of 2026-11-03 ("that torch and world icon for the cursor on the modern graphics are
horrible, make codex to change them much more fidelity ones, you can feed mac version's colored assets"): the torch
(129, and the host's arrow IDC/32512) and the globe (131, the cursor the game sets while it makes the world,
SetGameCursor 0x83) are Codex art (batch cursor-01, accepted/cursor/), painted after the Mac edition's colour
cursors (crsr 129 and 131 of Civilization.bin), at the Windows originals' hot spots (129: (3, 3); 131: (7, 7);
accepted_cursor).  The busy torch below is dropped: 132 and IDC/32514 are MODERN-14's animated hour glasses again.
Civ1RE's procedural torch stays as the fallback while no torch is accepted.

MODERN-17, first pass (superseded for the art above): the torch (civ.exe/GROUP_CURSOR/129) and
the host's arrow (IDC/32512) are Civ1RE's torch (civ_modern_host.c torch_sample: the edge 776850, the shaft
C2B69C / F4E8CA, the bowl E0CFAC, the flame F17820, its heart FFD85B, polygons on a 32 x 32 grid, 4 x 4 samples a
pixel, the hot spot (3, 1)); the hour glasses (132, IDC/32514) are Civ1RE's busy torch (the same torch with the
turquoise 49B6B7 ring about (23, 7), r^2 12..23, open at its upper right), not animated.
"""
import argparse
import json
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_chrome import BRONZE, DESKTOP, GOLD, ROOT  # noqa: E402

IVORY = ((250, 247, 238), (238, 233, 220))   # MODERN-11's light ivory (make_chrome.py's surfaces are dark since
                                             # MODERN-17; the cursors keep their light shapes)

N = 32                          # logical size of a cursor or the icon
R = 32                          # working raster pixels per logical pixel (reduced to SUPER at the end)
INK = (30, 44, 82)              # the rim of light shapes
NAVY_FILL = ((58, 86, 150), (20, 33, 66))
WHITE = (255, 255, 255)
SAND = ((232, 190, 98), (196, 146, 58))
FONT = 'C:/Windows/Fonts/segoeuib.ttf'


# ---- shapes: logical coordinates; each paints a mask grown by g logical pixels ----------------------------------

def _p(v):
    return v * R


class Poly:
    def __init__(self, pts):
        self.pts = [(float(x), float(y)) for x, y in pts]

    def paint(self, d, g):
        pts = [(_p(x), _p(y)) for x, y in self.pts]
        d.polygon(pts, fill=255)
        if g > 0:       # the Minkowski sum with a disc: every edge a thick line, every corner a disc
            r = _p(g)
            for a, b in zip(pts, pts[1:] + pts[:1]):
                d.line([a, b], fill=255, width=int(round(2 * r)))
            for x, y in pts:
                d.ellipse([x - r, y - r, x + r, y + r], fill=255)

    def map(self, f):
        return Poly([f(x, y) for x, y in self.pts])


def smooth(pts, n=8):
    """a closed Catmull-Rom curve through pts, as a polygon"""
    out = []
    k = len(pts)
    for i in range(k):
        p0, p1, p2, p3 = pts[i - 1], pts[i], pts[(i + 1) % k], pts[(i + 2) % k]
        for j in range(n):
            t = j / n
            out.append(tuple(0.5 * (2 * b + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t * t +
                                    (-a + 3 * b - 3 * c + d) * t ** 3) for a, b, c, d in zip(p0, p1, p2, p3)))
    return Poly(out)


class Ell:
    def __init__(self, cx, cy, rx, ry=None):
        self.cx, self.cy, self.rx, self.ry = cx, cy, rx, rx if ry is None else ry

    def paint(self, d, g):
        d.ellipse([_p(self.cx - self.rx - g), _p(self.cy - self.ry - g), _p(self.cx + self.rx + g),
                   _p(self.cy + self.ry + g)], fill=255)

    def map(self, f):
        x0, y0 = f(self.cx - self.rx, self.cy - self.ry)
        x1, y1 = f(self.cx + self.rx, self.cy + self.ry)
        return Ell((x0 + x1) / 2, (y0 + y1) / 2, abs(x1 - x0) / 2, abs(y1 - y0) / 2)


class Ring:
    """a circle's stroke of width w"""

    def __init__(self, cx, cy, r, w):
        self.cx, self.cy, self.r, self.w = cx, cy, r, w

    def paint(self, d, g):
        ro, ri = self.r + self.w / 2 + g, self.r - self.w / 2 - g
        d.ellipse([_p(self.cx - ro), _p(self.cy - ro), _p(self.cx + ro), _p(self.cy + ro)], fill=255)
        if ri > 0:
            d.ellipse([_p(self.cx - ri), _p(self.cy - ri), _p(self.cx + ri), _p(self.cy + ri)], fill=0)


class Box:
    """a rounded rectangle"""

    def __init__(self, x0, y0, x1, y1, r):
        self.x0, self.y0, self.x1, self.y1, self.r = x0, y0, x1, y1, r

    def paint(self, d, g):
        d.rounded_rectangle([_p(self.x0 - g), _p(self.y0 - g), _p(self.x1 + g), _p(self.y1 + g)],
                            radius=max(0, _p(self.r + g)), fill=255)

    def map(self, f):
        x0, y0 = f(self.x0, self.y0)
        x1, y1 = f(self.x1, self.y1)
        h = abs(y1 - y0)
        return Box(min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1), min(self.r, h / 2))


class Frame:
    """a rounded rectangle's stroke of width w inside its edge"""

    def __init__(self, x0, y0, x1, y1, r, w):
        self.o, self.w = Box(x0, y0, x1, y1, r), w

    def paint(self, d, g):
        self.o.paint(d, g)
        o = self.o
        i = Box(o.x0 + self.w, o.y0 + self.w, o.x1 - self.w, o.y1 - self.w, max(0.0, o.r - self.w))
        if i.x1 - i.x0 > 2 * g:
            d.rounded_rectangle([_p(i.x0 + g), _p(i.y0 + g), _p(i.x1 - g), _p(i.y1 - g)],
                                radius=max(0, _p(i.r - g)), fill=0)


class Line:
    """a polyline of width w with round caps and joins"""

    def __init__(self, pts, w):
        self.pts, self.w = [(float(x), float(y)) for x, y in pts], w

    def paint(self, d, g):
        pts = [(_p(x), _p(y)) for x, y in self.pts]
        r = _p(self.w / 2 + g)
        d.line(pts, fill=255, width=int(round(2 * r)))
        for x, y in pts:
            d.ellipse([x - r, y - r, x + r, y + r], fill=255)

    def map(self, f):
        return Line([f(x, y) for x, y in self.pts], self.w)


class Text:
    """a string in FONT fitted to height h (its ink), its ink's left edge at x and its bottom at y"""

    def __init__(self, s, x, y, h, track=0.0):
        self.s, self.x, self.y, self.h, self.track = s, x, y, h, track

    def paint(self, d, g):
        ref = ImageFont.truetype(FONT, 400)
        b = d.textbbox((0, 0), self.s, font=ref)
        size = 400 * _p(self.h) / (b[3] - b[1])
        f = ImageFont.truetype(FONT, int(round(size)))
        x = _p(self.x)
        for ch in self.s:
            bb = d.textbbox((0, 0), ch, font=f)
            d.text((x - bb[0], _p(self.y) - bb[3]), ch, font=f, fill=255, stroke_width=int(round(_p(g))),
                   stroke_fill=255)
            x += bb[2] - bb[0] + _p(self.track)


def mask(shapes, g=0.0, size=N):
    m = Image.new('L', (size * R, size * R), 0)
    d = ImageDraw.Draw(m)
    for s in shapes:
        s.paint(d, g)
    return m


def gradient(stops, size=N, y0=0.0, y1=None):
    """a vertical gradient over logical rows y0..y1 through stops [(t, rgb)]"""
    y1 = size if y1 is None else y1
    col = Image.new('RGB', (1, size * R))
    for y in range(size * R):
        t = min(1.0, max(0.0, (y / R - y0) / max(1e-6, y1 - y0)))
        for (ta, ca), (tb, cb) in zip(stops, stops[1:]):
            if ta <= t <= tb:
                u = (t - ta) / max(1e-6, tb - ta)
                col.putpixel((0, y), tuple(round(a + (b - a) * u) for a, b in zip(ca, cb)))
                break
    return col.resize((size * R, size * R)).convert('RGBA')


def radial(cx, cy, r, inner, outer, size=N):
    im = Image.new('RGBA', (size * R, size * R))
    px = []
    for y in range(size * R):
        for x in range(size * R):
            t = min(1.0, math.hypot(x / R - cx, y / R - cy) / r)
            px.append(tuple(round(a + (b - a) * t) for a, b in zip(inner, outer)) + (255,))
    im.putdata(px)
    return im


def paint_of(spec, shapes):
    """a layer's colour image: an RGB(A) tuple, ('v', top, bottom) over the shapes' rows, or an image"""
    if isinstance(spec, Image.Image):
        return spec
    if spec[0] == 'v':
        b = mask(shapes).getbbox() or (0, 0, N * R, N * R)
        return gradient([(0.0, spec[1]), (1.0, spec[2])], y0=b[1] / R, y1=b[3] / R)
    return Image.new('RGBA', (N * R, N * R), tuple(spec[:3]) + ((spec[3],) if len(spec) > 3 else (255,)))


def compose(layers, rim=WHITE, rim_w=0.85, shadow=True, base=None):
    """layers [(shapes, paint) or (shapes, paint, clip shapes)] drawn in order over a rim (the union of the
    unclipped layers grown by rim_w) and a soft drop shadow; reduced to the output size by the caller"""
    allshapes = [s for layer in layers if len(layer) == 2 for s in layer[0]]
    out = base.copy() if base is not None else Image.new('RGBA', (N * R, N * R), (0, 0, 0, 0))
    if rim is not None:
        sil = mask(allshapes, rim_w)
        if shadow:
            sh = sil.filter(ImageFilter.GaussianBlur(R * 0.55))
            sh = Image.eval(sh, lambda a: a * 92 // 255)
            layer = Image.new('RGBA', out.size, (4, 8, 20, 0))
            layer.putalpha(sh)
            out.alpha_composite(layer, (int(R * 0.6), int(R * 0.95)))
        rl = Image.new('RGBA', out.size, rim + (255,))
        out.paste(rl, (0, 0), sil) if base is None else out.alpha_composite(_masked(rl, sil))
    for layer in layers:
        shapes, spec = layer[0], layer[1]
        m = mask(shapes)
        if len(layer) > 2:
            m = Image.composite(m, Image.new('L', m.size, 0), mask(layer[2]))
        out.alpha_composite(_masked(paint_of(spec, shapes), m))
    return out


def _masked(im, m):
    im = im.copy()
    a = im.getchannel('A')
    im.putalpha(Image.composite(a, Image.new('L', a.size, 0), m))
    return im


def reduce(im, S):
    return im.resize((N * S, N * S), Image.LANCZOS)


# ---- the cursors ---------------------------------------------------------------------------------------------------

def rot(pts, deg, tip, k=1.0):
    """local points (the tip at 0, 0, pointing up) turned clockwise by deg, scaled by k, the tip moved to tip"""
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return [(tip[0] + k * (x * c - y * s), tip[1] + k * (x * s + y * c)) for x, y in pts]


ARROW = [(0, 0), (5.25, 5.25), (2.4, 5.25), (2.4, 11.5), (-2.4, 11.5), (-2.4, 5.25), (-5.25, 5.25)]


def direction(deg, tip):
    k = 1.2 if deg % 90 else 1.0
    return compose([([Poly(rot(ARROW, deg, tip, k))], ('v',) + NAVY_FILL)])


def hand():
    fingers = [Line([(4.3, 8.5), (4.3, 2.3)], 2.55), Line([(7.25, 8.0), (7.25, 1.3)], 2.6),
               Line([(10.2, 8.0), (10.2, 2.2)], 2.55), Line([(13.0, 8.6), (13.0, 4.4)], 2.4),
               Line([(3.4, 11.6), (1.4, 8.4)], 2.5)]
    palm = [Box(2.5, 6.6, 14.3, 14.6, 3.0), Box(4.2, 10.0, 13.2, 15.4, 2.2)]
    crease = [Line([(6.2, 11.4), (9.4, 12.4)], 0.32)]
    return compose([(palm + fingers, ('v', IVORY[0], (214, 206, 186))), (crease, (150, 140, 120, 150))],
                   rim=INK, rim_w=0.75)


def torch():
    # the original: a torch held at the bottom right, its head and flame towards the hot spot at the top left
    handle = [Line([(6.4, 7.6), (14.6, 16.4)], 2.1)]
    bands = [Line([(9.0, 10.4), (9.9, 11.4)], 2.3), Line([(11.6, 13.2), (12.3, 14.0)], 2.3)]
    cup = [Poly([(2.6, 6.2), (6.4, 2.8), (9.2, 8.2), (8.2, 9.2)])]
    flame = [Poly([(1.0, 1.0), (4.6, 1.8), (6.6, 3.6), (6.0, 5.6), (4.0, 6.4), (2.2, 5.6), (1.4, 3.8)])]
    core = [Poly([(1.9, 1.9), (4.2, 2.6), (5.2, 3.9), (4.3, 5.0), (2.9, 4.6)])]
    return compose([(handle, ('v', (122, 92, 52), BRONZE)), (bands, GOLD), (cup, ('v', GOLD, (150, 112, 50))),
                    (flame, ('v', (252, 178, 64), (226, 104, 36))), (core, (255, 236, 160))])


def _inside(x, y, pts):
    inside = False
    j = len(pts) - 1
    for i in range(len(pts)):
        (xi, yi), (xj, yj) = pts[i], pts[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            inside = not inside
        j = i
    return inside


def civ1re_torch_sample(x, y, busy):
    """Civ1RE's torch_sample (civ_modern_host.c): the colour at (x, y) of the 32 x 32 grid, None transparent"""
    edge = [(7, 12), (11, 10), (30, 28), (28, 31)]
    shaft = [(8, 13), (11, 12), (29, 29), (28, 30)]
    bowl = [(3, 11), (11, 7), (14, 13), (8, 17)]
    flame = [(3, 1), (7, 6), (8, 3), (10, 8), (12, 10), (11, 14), (7, 15), (3, 12), (2, 8), (4, 9)]
    heart = [(5, 6), (9, 10), (10, 12), (7, 13), (4, 10), (5, 11)]
    rgb = None
    if _inside(x, y, edge):
        rgb = 0x776850
    if _inside(x, y, shaft):
        rgb = 0xC2B69C if (x + y - int(x + y)) < .30 else 0xF4E8CA
    if _inside(x, y, bowl):
        rgb = 0xE0CFAC
    if _inside(x, y, flame):
        rgb = 0xF17820
    if _inside(x, y, heart):
        rgb = 0xFFD85B
    if busy:
        dx, dy = x - 23, y - 7
        r2 = dx * dx + dy * dy
        if 12 <= r2 <= 23 and not (dx > 0 and dy < -1):
            rgb = 0x49B6B7
    return rgb


def civ1re_torch(busy=False):
    """Civ1RE's torch at R raster pixels per grid pixel (civ_modern_host_create_torch_cursor's 4 x 4 samples per
    output pixel, straight alpha); reduce() takes it to SUPER"""
    size = N * R // 4                   # a quarter of the working raster, then 4 x 4 samples a pixel as Civ1RE
    im = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    px = im.load()
    for y in range(size):
        for xx in range(size):
            a = r = g = b = 0
            for sy in range(4):
                for sx in range(4):
                    c = civ1re_torch_sample((xx + (sx + .5) / 4) * N / size, (y + (sy + .5) / 4) * N / size, busy)
                    if c is not None:
                        a += 255
                        r += (c >> 16) & 255
                        g += (c >> 8) & 255
                        b += c & 255
            if a:
                n = a // 255
                px[xx, y] = (r // n, g // n, b // n, a // 16)
    return im.resize((N * R, N * R), Image.LANCZOS)


def accepted_cursor(name, hot, how):
    """MODERN-17 (the user's direction of 2026-11-03: higher-fidelity torch and globe, Codex art from the Mac colour
    cursors): accepted/cursor/cursor__<name>.png, a 512 x 512 master of the 32 x 32 cursor, placed so that its
    pointing point is the original's hot spot: `tip` (the torch) puts the opaque pixel furthest up-left (the least
    x + y) half a logical pixel up-left of the hot pixel's centre; `centre` (the globe) puts the opaque extent's
    centre on the hot pixel's centre.  Returned at the working raster's size (N * R) for reduce(); None when the
    art is not accepted yet."""
    p = os.path.join(ROOT, 'accepted', 'cursor', 'cursor__%s.png' % name)
    if not os.path.exists(p):
        return None
    im = Image.open(p).convert('RGBA')
    k = im.width / N                    # master pixels per logical pixel
    al = im.getchannel('A')
    px = al.load()
    if how == 'tip':
        best = None
        for y in range(im.height):
            for x in range(im.width):
                if px[x, y] >= 128 and (best is None or x + y < best[0] + best[1]):
                    best = (x, y)
        want = (hot[0] * k, hot[1] * k)
        dx, dy = want[0] - best[0], want[1] - best[1]
    else:
        l, t, r, b = al.point(lambda v: 255 if v >= 128 else 0).getbbox()
        dx, dy = (hot[0] + 0.5) * k - (l + r) / 2, (hot[1] + 0.5) * k - (t + b) / 2
    ox, oy = int(round(dx)), int(round(dy))
    out = Image.new('RGBA', im.size, (0, 0, 0, 0))
    part = im.crop((max(0, -ox), max(0, -oy), im.width - max(0, ox), im.height - max(0, oy)))
    out.alpha_composite(part, (max(0, ox), max(0, oy)))
    return out.resize((N * R, N * R), Image.LANCZOS)


def crosshair():
    c = 7.5
    ticks = [Line([(c, c - 7.0), (c, c - 2.6)], 1.15), Line([(c, c + 2.6), (c, c + 7.0)], 1.15),
             Line([(c - 7.0, c), (c - 2.6, c)], 1.15), Line([(c + 2.6, c), (c + 7.0, c)], 1.15)]
    return compose([([Ring(c, c, 5.1, 1.25)] + ticks, ('v', IVORY[0], (226, 220, 204))),
                    ([Ell(c, c, 0.95)], GOLD)], rim=INK, rim_w=0.7)


def globe():
    c, r = 7.5, 7.05
    ball = [Ell(c, c, r)]
    land = [smooth([(4.2, 1.2), (7.4, 0.6), (10.6, 1.0), (11.4, 3.0), (9.0, 4.6), (6.4, 4.2), (4.6, 3.4)]),
            smooth([(0.2, 5.2), (3.6, 5.0), (5.4, 7.2), (4.4, 9.4), (2.0, 9.6), (0.2, 8.0)]),
            smooth([(6.2, 8.4), (9.4, 7.8), (10.4, 9.8), (9.4, 12.6), (7.4, 14.4), (5.8, 12.0)]),
            smooth([(12.6, 4.6), (14.8, 5.6), (15.2, 8.6), (13.2, 9.8), (12.0, 7.4)])]
    grid = [Ring(c, c, r * 0.62, 0.22), Line([(c, c - r), (c, c + r)], 0.22), Line([(c - r, c), (c + r, c)], 0.22)]
    shine = [Ell(c - 2.4, c - 2.6, 2.4, 1.6)]
    return compose([(ball, radial(c - 2.2, c - 2.4, r * 1.7, (78, 118, 186), (14, 26, 58))),
                    (grid, (255, 255, 255, 46), ball), (land, ('v', (236, 214, 150), (178, 146, 72)), ball),
                    (shine, (255, 255, 255, 52), ball)])


def hourglass(cx, cy, k, run, squash=1.0, flip=False):
    """an hour glass centred at (cx, cy), half height 7.75 k; run 0..1 the sand run down; squash its height
    (the turn); flip draws it upside down (the turn's second half)"""
    def f(x, y):
        yy = -y if flip else y
        return cx + x * k, cy + yy * k * squash

    def glass(inset):
        side = []
        for i in range(25):
            t = i / 24
            y = -6.0 + 12.0 * t
            u = abs(y) / 6.0
            side.append((max(0.22, 0.55 + 2.95 * math.sin(math.pi / 2 * u) ** 1.25 - inset), y))
        return [(x, y) for x, y in side] + [(-x, y) for x, y in reversed(side)]

    outer = glass(0.0)
    inner = glass(0.55)
    caps = [Box(-4.3, -7.75, 4.3, -6.0, 0.7), Box(-4.3, 6.0, 4.3, 7.75, 0.7)]
    left = 1.0 - run
    top_level = -5.2 * left ** 0.62 if left > 0 else 0.0
    top = Poly([(-6, top_level), (6, top_level), (6, 0.3), (-6, 0.3)])
    pile = 0.4 + 4.4 * run ** 0.75
    bottom = Poly([(-6, 6.0), (6, 6.0), (6, 6.0 - pile * 0.72), (0, 6.0 - pile), (-6, 6.0 - pile * 0.72)])
    shapes_glass = [Poly(outer).map(f)]
    sand = []
    if left > 0:
        sand.append(top.map(f))
    if 0 < run < 1:
        sand.append(Line([(0, 0.0), (0, 6.0 - pile + 0.2)], 0.38).map(f))
    sand.append(bottom.map(f))
    rim = [Poly(outer).map(f)]
    glass_in = [Poly(inner).map(f)]
    return compose([(rim, INK), (glass_in, (232, 238, 246, 225)), (sand, ('v',) + SAND, glass_in),
                    ([Ell(-1.4, -3.4, 0.5, 1.4).map(f)], (255, 255, 255, 120), glass_in),
                    ([c.map(f) for c in caps], ('v', GOLD, (132, 98, 48)))])


def hourglass_frames(cx, cy, k):
    frames = [hourglass(cx, cy, k, i / 11) for i in range(12)]
    frames += [hourglass(cx, cy, k, 1.0, 0.66), hourglass(cx, cy, k, 1.0, 0.22),
               hourglass(cx, cy, k, 1.0, 0.22, True), hourglass(cx, cy, k, 1.0, 0.66, True)]
    return frames, [150] * 12 + [70] * 4


def go():
    letters = [Text('GO', 0.7, 14.5, 8.2, track=0.7)]
    arrow = [Line([(2.4, 5.2), (5.4, 3.4), (9.0, 2.4), (12.2, 2.0)], 1.25),
             Poly([(14.5, 0.5), (12.6, 4.2), (10.9, 0.4)])]
    return compose([(letters, ('v',) + NAVY_FILL), (arrow, ('v', GOLD, (164, 124, 52)))])


def question():
    return compose([([Text('?', 1.6, 17.2, 16.0)], ('v',) + NAVY_FILL)])


def to_box():
    # the original: an arrow to the top left joined to a square frame (clear inside) holding two small boxes
    arrow = [Poly([(0.5, 0.5), (5.4, 0.9), (3.9, 2.4), (4.9, 3.4), (3.4, 4.9), (2.4, 3.9), (0.9, 5.4)])]
    frame = [Frame(3.6, 3.6, 14.4, 14.4, 1.6, 1.15)]
    back = [Box(6.2, 6.2, 10.2, 10.2, 0.8)]
    front_rim = [Box(8.1, 8.1, 12.6, 12.6, 1.0)]
    front = [Box(8.6, 8.6, 12.1, 12.1, 0.7)]
    return compose([(frame + arrow, ('v',) + NAVY_FILL), (back, ('v', GOLD, (170, 130, 56))), (front_rim, INK),
                    (front, ('v', IVORY[0], (220, 212, 192)))])


def idc_arrow():
    pts = [(0, 0), (0, 15.0), (3.6, 11.7), (6.2, 17.1), (8.4, 16.1), (5.9, 10.8), (10.7, 10.8)]
    return compose([([Poly([(x + 0.5, y + 0.5) for x, y in pts])], ('v',) + NAVY_FILL)])


# ---- the icon ----------------------------------------------------------------------------------------------------

def icon():
    """civ.exe's icon: a skyline at dusk, a great pyramid before it, a figure in lapis and gold in front"""
    tile = [Box(1.0, 1.0, 31.0, 31.0, 6.0)]
    sky = gradient([(0.0, (16, 26, 60)), (0.42, (46, 64, 124)), (0.68, (196, 132, 104)), (0.8, (238, 182, 112)),
                    (1.0, (238, 182, 112))])
    rng = [(3.0, 11.0, 6.2), (6.0, 7.0, 8.6), (8.6, 12.5, 10.6), (10.6, 4.6, 13.4), (13.4, 9.4, 15.0),
           (15.0, 6.2, 18.6), (18.6, 10.4, 20.2), (20.2, 3.8, 23.2), (23.2, 8.6, 25.6), (25.6, 12.0, 29.0)]
    towers = [Poly([(x0, 22.0), (x0, y), (x1, y), (x1, 22.0)]) for x0, y, x1 in rng]
    spire = [Poly([(21.7, 1.8), (22.2, 3.8), (21.2, 3.8)]), Poly([(11.95, 2.4), (12.4, 4.6), (11.5, 4.6)])]
    windows = []
    for x0, y, x1 in rng:
        yy = y + 1.2
        while yy < 20.5:
            xx = x0 + 0.7
            while xx + 0.6 < x1 - 0.4:
                if (int(xx * 7) + int(yy * 3)) % 3:
                    windows.append(Box(xx, yy, xx + 0.55, yy + 0.7, 0.1))
                xx += 1.35
            yy += 1.6
    ground = [Poly([(0, 21.0), (32, 21.0), (32, 32), (0, 32)])]
    lit = [Poly([(16.0, 11.0), (2.0, 29.5), (18.2, 29.5)])]
    shade = [Poly([(16.0, 11.0), (18.2, 29.5), (30.0, 29.5)])]
    courses = [Line([(16.0 - 1.1 * t, 11.0 + 1.45 * t), (16.0 + 1.0 * t, 11.0 + 1.45 * t)], 0.12)
               for t in range(2, 13, 2)]
    # the figure: a reclining sphinx facing left, its head in a striped lapis-and-gold headdress
    body = [smooth([(10.6, 24.6), (17.0, 24.2), (22.6, 25.2), (25.4, 27.4), (25.0, 29.6), (10.0, 29.6)]),
            Box(3.6, 27.9, 12.0, 29.6, 0.85)]
    nemes = [smooth([(8.9, 19.4), (12.2, 19.2), (13.9, 21.4), (14.2, 26.8), (11.6, 27.4), (9.6, 25.6)])]
    stripes = [Line([(8.0, 20.4 + 1.25 * i), (15.0, 20.4 + 1.25 * i)], 0.55) for i in range(6)]
    face = [smooth([(9.0, 20.4), (10.8, 20.9), (11.2, 25.2), (9.4, 26.4), (8.1, 25.4), (7.6, 24.0), (6.9, 23.1),
                    (7.6, 21.6)])]
    base = Image.new('RGBA', (N * R, N * R), DESKTOP + (255,))
    out = compose([(tile, sky), (towers + spire, ('v', (40, 46, 74), (22, 26, 44)), tile),
                   (windows, (246, 206, 120, 230), tile),
                   (ground, ('v', (176, 134, 82), (122, 88, 52)), tile),
                   (lit, ('v', (246, 214, 140), (214, 168, 90)), tile), (shade, ('v', (168, 126, 72), (116, 84, 48)), tile),
                   (courses, (90, 62, 30, 60), lit + shade),
                   (body, ('v', (184, 140, 82), (132, 94, 52)), tile),
                   (nemes, (38, 70, 156), tile), (stripes, GOLD, nemes), (face, ('v', (194, 146, 88), (150, 106, 60)))],
                  rim=None, base=base)
    rim = Image.new('RGBA', out.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(rim)
    d.rounded_rectangle([_p(1.0), _p(1.0), _p(31.0) - 1, _p(31.0) - 1], radius=_p(6.0), outline=GOLD + (200,),
                        width=int(_p(0.55)))
    out.alpha_composite(rim)
    shine = Image.new('RGBA', out.size, (255, 255, 255, 0))
    ImageDraw.Draw(shine).rounded_rectangle([_p(1.7), _p(1.7), _p(30.3) - 1, _p(30.3) - 1], radius=_p(5.3),
                                            outline=(255, 255, 255, 255), width=int(_p(0.35)))
    fade = gradient([(0.0, (70, 70, 70)), (0.4, (0, 0, 0)), (1.0, (0, 0, 0))]).convert('L')
    shine.putalpha(Image.composite(fade, Image.new('L', fade.size, 0), shine.getchannel('A')))
    out.alpha_composite(shine)
    return out


# ---- the run -----------------------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--super', type=int, default=8)
    a = ap.parse_args()
    S = a.super
    with open(os.path.join(ROOT, 'source', 'manifest.json'), encoding='utf-8') as f:
        src = {e['id']: e for e in json.load(f)['assets'] if e['category'] in ('cursor', 'exe')}
    if not any(k.startswith('cursor/') for k in src):
        sys.exit('no cursor entries in source/manifest.json: run export_sources.py <folder> <source> --exe-only')
    out = os.path.join(ROOT, 'cursors')
    os.makedirs(out, exist_ok=True)
    os.makedirs(os.path.join(ROOT, 'exe'), exist_ok=True)

    def tip(gid):
        hx, hy = src['cursor/%d' % gid]['source']['hotspot']
        return hx + 0.5, hy + 0.5

    # MODERN-17 (the user's direction of 2026-11-03): the torch and the globe are the accepted Codex art (batch
    # cursor-01, after the Mac edition's colour cursors) at the originals' hot spots; Civ1RE's procedural torch and
    # the drawn globe only until it is accepted.  The busy torch is dropped: the hour glasses are MODERN-14's again.
    torch_hot = tuple(src['cursor/129']['source']['hotspot'])
    torch_art = accepted_cursor('torch', torch_hot, 'tip')
    globe_art = accepted_cursor('globe', tuple(src['cursor/131']['source']['hotspot']), 'centre')
    if torch_art is None:
        torch_art, torch_hot = civ1re_torch(), (2.5, 0.5)    # Civ1RE's hot spot (3, 1), the pixel whose centre
    made = {128: hand(), 129: torch_art, 130: crosshair(), 131: globe_art if globe_art is not None else globe(),
            132: hourglass_frames(4.9, 8.0, 1.0), 133: go(), 134: question(), 135: to_box()}
    hot_of = {129: torch_hot}
    for k in range(8):                  # 136 north .. 143 north-west: 0x87 + g_mouseDirectionKey 1..8
        made[136 + k] = direction(45 * k, tip(136 + k))
    entries = []
    previews = []

    def put(name, art, hot, gid=None):
        frames, ms = (art if isinstance(art, tuple) else ([art], None))
        files = []
        for i, im in enumerate(frames):
            fn = '%s%s.png' % (name.replace('/', '-'), '' if len(frames) == 1 else '-%02d' % i)
            reduce(im, S).save(os.path.join(out, fn), optimize=True)
            files.append('cursors/' + fn)
        e = {'cursor': name, 'file': files[0], 'hotspot': [round((hot[0] + 0.5) * S), round((hot[1] + 0.5) * S)],
             'scale': S}
        if ms:
            e['frames'] = {'files': files, 'durations_ms': ms}
        entries.append(e)
        previews.append((name, files, hot, gid))

    for gid in sorted(made):
        e = src['cursor/%d' % gid]
        put(e['pack_name'], made[gid], hot_of.get(gid, e['source']['hotspot']), gid)
    put('IDC/32512', torch_art, torch_hot)
    put('IDC/32514', hourglass_frames(16.0, 16.0, 1.3), (15, 15))
    with open(os.path.join(out, 'cursors.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(entries, f, indent=1)

    ico = reduce(icon(), S)
    exe = []
    for k, e in sorted(src.items()):
        if e['kind'] == 'icon':
            fn = 'exe/icon-%d.png' % e['source']['group_icon']
            ico.save(os.path.join(ROOT, fn), optimize=True)
            exe.append({'resource': e['pack_name'], 'file': fn})
    with open(os.path.join(ROOT, 'exe', 'exe.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(exe, f, indent=1)

    # preview: per cursor the original (4x) and the Modern art at 4 logical-pixel scale over a light and a dark
    # ground, a red dot at the hot spot; the hour glass's frames in a row; the icon at 4x and at 1x
    Z = 4
    rows = []
    for name, files, hot, gid in previews:
        cells = []
        if gid is not None:
            o = Image.open(os.path.join(ROOT, 'source', src['cursor/%d' % gid]['files']['png'])).convert('RGBA')
            cells.append(o.resize((N * Z, N * Z), Image.NEAREST))
        for fn in files[:1] if len(files) == 1 else files:
            im = Image.open(os.path.join(ROOT, fn)).convert('RGBA').resize((N * Z, N * Z), Image.LANCZOS)
            cells.append(im)
        rows.append((name, hot, cells))
    W = 8 + max(len(c) for _, _, c in rows) * 2 * (N * Z + 6)
    H = 8 + len(rows) * (N * Z + 22) + N * Z + 40
    sheet = Image.new('RGBA', (W, H), (90, 90, 90, 255))
    d = ImageDraw.Draw(sheet)
    y = 8
    for name, hot, cells in rows:
        d.text((8, y), name, fill=(255, 255, 255))
        x = 8
        for ground in ((236, 232, 222), (34, 46, 70)):
            for im in cells:
                g = Image.new('RGBA', im.size, ground + (255,))
                g.alpha_composite(im)
                sheet.alpha_composite(g, (x, y + 14))
                hx, hy = (hot[0] + 0.5) * Z, (hot[1] + 0.5) * Z
                d.ellipse([x + hx - 2, y + 14 + hy - 2, x + hx + 2, y + 14 + hy + 2], fill=(230, 30, 30))
                x += N * Z + 6
        y += N * Z + 22
    sheet.alpha_composite(ico.resize((N * Z, N * Z), Image.LANCZOS), (8, y + 14))
    sheet.alpha_composite(ico.resize((N, N), Image.LANCZOS), (8 + N * Z + 12, y + 14))
    o = os.path.join(ROOT, 'source', 'exe', 'icon128.png')
    if os.path.exists(o):
        sheet.alpha_composite(Image.open(o).convert('RGBA').resize((N * Z, N * Z), Image.NEAREST),
                              (8 + N * Z + N + 24, y + 14))
    d.text((8, y), 'civ.exe/GROUP_ICON/128 (Modern 4x, 1x; original 4x)', fill=(255, 255, 255))
    sheet.save(os.path.join(out, 'preview.png'))
    print('%d cursors (%d frames), %d icon -> %s' % (len(entries), sum(len(f) for _, f, _, _ in previews), len(exe),
                                                     out))


if __name__ == '__main__':
    main()
