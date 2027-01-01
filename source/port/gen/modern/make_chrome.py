"""make_chrome.py - the Modern skin (MODERN-11): the window manager's chrome elements drawn in code, for the pack's
`chrome` section (docs/modern-pack-format.md "chrome, cursors, exe").

    python -I make_chrome.py [--super 8]

Output: assets/modern-civ64/chrome/<element>.png and chrome/chrome.json, a list of the pack's chrome entries
({"element", "file", "slice", "scale_x", "scale_y"}; build_pack.py copies them), and chrome/preview.png.

The elements keep the Windows 3.1 layout and the colours the window manager draws its text in (white on the active
caption and on highlights, black elsewhere), so the text stays legible: only the surfaces change, to a calm modern
finish in the pack's palette (deep navy and gold, ivory, warm greys).  Elements that stretch (captions, frames, the
menu bar, popups, buttons, scroll tracks and thumbs, the edit frame) are nine-slice images at SUPER image pixels per
logical pixel, their slices at least the frame's thickness (3 logical pixels; 4 for dialog frames), because the
compositor finds a ring's extent by the runs of its own element through each pixel.  Fixed boxes (system, minimise,
maximise and restore boxes, scroll arrows, the size box) have no slices and fill their element.

MODERN-14 adds the rest the game shows: the desktop (one calm colour, DESKTOP: its element's extent is the run of
uncovered desktop, which changes with every window over it, so any pattern would shift), the minimised window's
icon (make_cursors.icon, the same image as the pack's civ.exe icon, opaque over DESKTOP), the icon's title (a navy
pill when active, an ivory one when not; outside the pill the desktop colour, since the compositor draws chrome over
its classic pixels) and the popup menus' shadow (two strips two pixels wide, right and below the popup, one element:
a dense translucent shade darker at the image's top left, so each strip is darker next to the popup and fades towards
its outer edge and its far end; dense because the core fills the strips grey and, where nothing with art lies below,
such as the unexplored map, the compositor blends over that grey).

MODERN-17 (the user's direction of 2026-11-03: the gameplay's window elements in Civ1RE's Modern style): the palette
is Civ1RE's Modern one (civ_modern_message_box, civ_modern_chrome_apply, the startup pages): ink RGB(13,16,18) and
stone surfaces RGB(28,31,32)..(40,44,46), gold RGB(200,166,105) lines, the selection teal RGB(45,119,117) with the
hover RGB(29,68,71), ivory RGB(238,232,213) marks.  The window manager's black text on these dark surfaces shows in
ivory through the pack's `ink` rule (build_pack.py; pmod_comp.c text_on), its white text stays white.

MODERN-19 (the accepted game style of 2026-11-03): the active caption is the sample's charcoal with its gold rule
instead of Civ1RE's teal (present/modern/pmsk.c also paints the titles in capitals over it).

Left to the original on purpose: checkbox and radio (their check marks are part of the element; prov.h: the game
creates no such controls).
"""
import argparse
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

ROOT = 'C:/civ64-work/assets/modern-civ64'

# MODERN-17: Civ1RE's Modern palette (the names kept from MODERN-11's skin)
NAVY = ((45, 119, 117), (29, 68, 71))        # active caption / highlight: Civ1RE's selected teal to its hover
SLATE = ((40, 44, 46), (28, 31, 32))         # inactive caption: stone (its black text shows ivory, the ink rule)
IVORY = ((36, 40, 42), (26, 29, 31))         # menu bar, popups: stone
FACE = ((44, 48, 50), (30, 33, 35))          # buttons, thumbs, boxes: Civ1RE's card RGB(28,31,32), raised
TRACK = ((19, 21, 23), (24, 27, 29))         # scroll tracks: ink
GOLD = (200, 166, 105)                       # Civ1RE's gold pen
BRONZE = (92, 76, 48)
EDGE = (13, 16, 18)                          # Civ1RE's ink
MARK = (238, 232, 213)                       # the boxes' and arrows' marks: Civ1RE's ivory
RULE = (110, 96, 66)                         # the menus' rules: a dim gold
DESKTOP = (13, 16, 18)                        # MODERN-14: the desktop, behind the icon and its title (ink)
CHARCOAL = ((34, 36, 38), (20, 22, 24))      # MODERN-19: the accepted game style's charcoal captions
GROUND = (32, 36, 37)                         # MODERN-53: the dialogs' charcoal ground (its mean at 3x)
HILITE = ((62, 58, 47), (44, 42, 36))        # MODERN-54: a list's selected item, a warm face lighter than the ground


def vgrad(w, h, top, bottom):
    im = Image.new('RGBA', (w, h))
    d = ImageDraw.Draw(im)
    for y in range(h):
        t = y / max(1, h - 1)
        d.line([(0, y), (w, y)], fill=tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)) + (255,))
    return im


def rounded(w, h, r, top, bottom, outline=(120, 100, 64), ow=1, S=8, corner=EDGE):
    """a raised rounded face: gradient and a hairline outline, opaque over the whole element (MODERN-17: the corners
    outside the rounding are Civ1RE's ink, `corner`; the soft inner highlight is gone).  The user's report of
    2026-11-03 ("some kind of left over highlight box"): the highlight, drawn with ImageDraw in a translucent white,
    replaced the face's pixels with nearly transparent ones (ImageDraw writes, it does not blend), and the corners were
    transparent, so the window manager's classic bevel (white top left, black bottom right) and the button's light
    grey showed through as a light outline in the boxes' upper half, a line across the buttons' middle and light or
    black corner pixels.  Every element the window manager draws as a box now covers its footprint, bevel included."""
    face = vgrad(w, h, top, bottom)
    mask = Image.new('L', (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], r, fill=255)
    out = Image.new('RGBA', (w, h), corner + (255,))
    out.paste(face, (0, 0), mask)
    d = ImageDraw.Draw(out)
    d.rounded_rectangle([0, 0, w - 1, h - 1], r, outline=outline + (255,), width=ow * S // 2)
    return out


def arrow(im, direction, colour=MARK, k=0.30):
    w, h = im.size
    cx, cy, s = w / 2, h / 2, min(w, h) * k
    pts = {'up': [(cx, cy - s * 0.6), (cx - s, cy + s * 0.5), (cx + s, cy + s * 0.5)],
           'down': [(cx, cy + s * 0.6), (cx - s, cy - s * 0.5), (cx + s, cy - s * 0.5)],
           'left': [(cx - s * 0.6, cy), (cx + s * 0.5, cy - s), (cx + s * 0.5, cy + s)],
           'right': [(cx + s * 0.6, cy), (cx - s * 0.5, cy - s), (cx - s * 0.5, cy + s)]}[direction]
    ImageDraw.Draw(im).polygon(pts, fill=colour + (255,))
    return im


def grounded(im, r):
    """MODERN-53: the corners outside a rounding of radius r the dialogs' ground again (pressed() shades them too)"""
    w, h = im.size
    mask = Image.new('L', (w, h), 255)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], r, fill=0)
    out = im.copy()
    out.paste(Image.new('RGBA', (w, h), GROUND + (255,)), (0, 0), mask)
    return out


def pressed(im):
    """a pressed face: darker, the highlight gone, content shifted one logical pixel"""
    w, h = im.size
    d = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    d.alpha_composite(im)
    shade = Image.new('RGBA', (w, h), (0, 0, 0, 70))
    shade.putalpha(Image.eval(im.getchannel('A'), lambda a: a * 46 // 255))
    d.alpha_composite(shade)
    return d


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--super', type=int, default=8)
    a = ap.parse_args()
    S = a.super
    out = os.path.join(ROOT, 'chrome')
    os.makedirs(out, exist_ok=True)
    entries = []

    def put(element, im, slice_logical=None):
        name = element + '.png'
        im.save(os.path.join(out, name), optimize=True)
        e = {'element': element, 'file': 'chrome/' + name}
        if slice_logical is not None:
            e['slice'] = [v * S for v in slice_logical]
            e['scale_x'] = e['scale_y'] = S
        entries.append(e)

    # frames: a ring 3 logical pixels wide (4 for dialogs): bronze outside, a gold line, dark inside
    for state, mid in (('active', GOLD), ('inactive', (104, 108, 104))):
        W = H = 16 * S
        im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rectangle([0, 0, W - 1, H - 1], fill=BRONZE + (255,) if state == 'active' else (52, 56, 58, 255))
        d.rectangle([S, S, W - 1 - S, H - 1 - S], fill=mid + (255,))
        d.rectangle([2 * S, 2 * S, W - 1 - 2 * S, H - 1 - 2 * S], fill=(28, 31, 32, 255) if state == 'active'
                    else (33, 37, 40, 255))
        d.rectangle([3 * S, 3 * S, W - 1 - 3 * S, H - 1 - 3 * S], fill=EDGE + (255,))
        d.rectangle([4 * S, 4 * S, W - 1 - 4 * S, H - 1 - 4 * S], fill=(0, 0, 0, 0))
        put('frame.' + state, im, [4, 4, 4, 4])

    # captions (19 logical high): charcoal with a gold rule below for the active window (MODERN-19: the accepted game
    # style's charcoal bar; MODERN-17 had Civ1RE's teal), slate for the others
    for state, (top, bottom) in (('active', CHARCOAL), ('inactive', SLATE)):
        W, H = 40 * S, 19 * S
        im = vgrad(W, H, top, bottom)
        d = ImageDraw.Draw(im)      # MODERN-17: no translucent top line (it showed the classic white bevel)
        d.line([(0, H - S // 2), (W, H - S // 2)], fill=(GOLD if state == 'active' else (104, 108, 104)) + (255,),
               width=S)
        put('caption.' + state, im, [2, 2, 2, 2])

    # caption boxes (18 x 18): a raised square with a modern glyph
    def box(draw_glyph, press=False):
        im = rounded(18 * S, 18 * S, 3 * S // 2, *FACE, S=S)
        draw_glyph(im)
        return pressed(im) if press else im

    def bar(im):
        w, h = im.size
        ImageDraw.Draw(im).rounded_rectangle([w * 0.25, h * 0.44, w * 0.75, h * 0.56], S, fill=MARK + (255,))

    def restore(im):      # an up arrow over a down arrow, as Windows 3.1 draws it
        w, h = im.size
        for direction, dy in (('up', -0.17), ('down', 0.17)):
            g = Image.new('RGBA', im.size, (0, 0, 0, 0))
            arrow(g, direction, k=0.20)
            im.alpha_composite(g.transform(im.size, Image.AFFINE, (1, 0, 0, 0, 1, -h * dy)))
    put('sysbox', box(bar))
    put('sysbox.open', box(bar, True))
    put('minbox', box(lambda im: arrow(im, 'down')))
    put('minbox.pressed', box(lambda im: arrow(im, 'down'), True))
    put('maxbox', box(lambda im: arrow(im, 'up')))
    put('maxbox.pressed', box(lambda im: arrow(im, 'up'), True))
    put('restorebox', box(restore))
    put('restorebox.pressed', box(restore, True))

    # menu bar (18 high) and its highlight
    W, H = 32 * S, 18 * S
    im = vgrad(W, H, *IVORY)
    ImageDraw.Draw(im).line([(0, H - S // 2), (W, H - S // 2)], fill=RULE + (255,), width=S)
    put('menubar', im, [2, 2, 2, 2])
    put('menubar.hilite', vgrad(W, H, *NAVY), [2, 2, 2, 2])

    # popup menus: ivory with a hairline, items transparent over it, the highlighted item navy
    W = H = 24 * S
    im = vgrad(W, H, *IVORY)
    ImageDraw.Draw(im).rectangle([0, 0, W - 1, H - 1], outline=GOLD + (255,), width=S)
    put('popup', im, [2, 2, 2, 2])
    put('popup.item', vgrad(16 * S, 16 * S, IVORY[0], IVORY[0]), [1, 1, 1, 1])
    put('popup.item.hilite', vgrad(32 * S, 16 * S, *NAVY), [2, 2, 2, 2])
    im = vgrad(16 * S, 8 * S, IVORY[0], IVORY[0])
    ImageDraw.Draw(im).line([(S, 4 * S), (15 * S, 4 * S)], fill=RULE + (255,), width=S)
    put('popup.separator', im, [2, 2, 2, 2])

    # push buttons: rounded, soft; the default button with a gold ring
    W, H = 48 * S, 24 * S
    # MODERN-53 (the user's report of 2026-11-13, "artifacts on their corners"): the corners outside the rounding are
    # the dialogs' ground, not the ink (the whole element shows since its corner pixels are its own: a dark notch)
    btn = rounded(W, H, 3 * S // 2, *FACE, S=S, corner=GROUND)
    put('button.push', btn, [6, 6, 6, 6])
    put('button.push.pressed', grounded(pressed(rounded(W, H, 3 * S // 2, FACE[1], FACE[0], S=S, corner=GROUND)),
                                        3 * S // 2), [6, 6, 6, 6])
    ring = Image.new('RGBA', (W, H), GROUND + (255,))
    ImageDraw.Draw(ring).rounded_rectangle([0, 0, W - 1, H - 1], 3 * S // 2, fill=GOLD + (255,))
    inner = rounded(W - 4 * S, H - 4 * S, S, *FACE, S=S, corner=GOLD)
    ring.alpha_composite(inner, (2 * S, 2 * S))
    put('button.default', ring, [6, 6, 6, 6])
    ring2 = ring.copy()
    ring2.alpha_composite(pressed(rounded(W - 4 * S, H - 4 * S, S, FACE[1], FACE[0], S=S, corner=GOLD)),
                          (2 * S, 2 * S))
    put('button.default.pressed', ring2, [6, 6, 6, 6])

    # edit frame: a thin inset ring
    W = H = 16 * S
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, W - 1, H - 1], outline=GOLD + (255,), width=S)
    put('edit.frame', im, [2, 2, 2, 2])

    # MODERN-54 (the user's request of 2026-11-13: Modern list boxes): a list box's selected item, a warm raised face in
    # a one-pixel gold ring with rounded corners over the dialogs' ground (the button style, thinner); the focus
    # rectangle on an item that is not selected a dim gold ring (only its ring is the element: the inside is the list)
    W, H = 48 * S, 16 * S
    put('listbox.hilite', rounded(W, H, 3 * S // 2, *HILITE, outline=GOLD, ow=2, S=S, corner=GROUND), [3, 3, 3, 3])
    im = Image.new('RGBA', (W, H), GROUND + (255,))
    ImageDraw.Draw(im).rectangle([0, 0, W - 1, H - 1], outline=RULE + (255,), width=S)
    put('listbox.focus', im, [2, 2, 2, 2])

    # scroll bars (17 wide): a recessed track, rounded thumb, arrow boxes
    for o, (a1, a2) in (('vscroll', ('up', 'down')), ('hscroll', ('left', 'right'))):
        W, H = (17 * S, 32 * S) if o == 'vscroll' else (32 * S, 17 * S)
        tr = vgrad(W, H, *TRACK) if o == 'hscroll' else vgrad(H, W, *TRACK).rotate(90, expand=True)
        put(o + '.track', tr, [2, 2, 2, 2])
        th = tr.copy()
        th.alpha_composite(rounded(W - 2 * S, H - 2 * S, 2 * S, *FACE, S=S, corner=TRACK[1]), (S, S))
        put(o + '.thumb', th, [6, 6, 6, 6])
        for nm in (a1, a2):
            b = rounded(17 * S, 17 * S, 3 * S // 2, *FACE, S=S)
            arrow(b, nm)
            put('%s.%s' % (o, nm), b)
            put('%s.%s.pressed' % (o, nm), pressed(b))
    put('sizebox', vgrad(17 * S, 17 * S, *TRACK))

    # MODERN-14: the desktop, the minimised window's icon and its title, the popup shadow
    put('desktop', vgrad(8 * S, 8 * S, DESKTOP, DESKTOP))
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import make_cursors                     # it reads this module's palette
    icon = make_cursors.icon()
    put('icon', icon.resize((32 * S, 32 * S), Image.LANCZOS))
    for state, (top, bottom), line in (('active', NAVY, GOLD), ('inactive', IVORY, RULE)):
        W, H = 24 * S, 16 * S
        im = Image.new('RGBA', (W, H), DESKTOP + (255,))
        m = Image.new('L', (W, H), 0)
        ImageDraw.Draw(m).rounded_rectangle([0, 0, W - 1, H - 1], 3 * S, fill=255)
        im.paste(vgrad(W, H, top, bottom), (0, 0), m)
        ImageDraw.Draw(im).rounded_rectangle([0, 0, W - 1, H - 1], 3 * S, outline=line + (255,), width=S // 2)
        put('icontitle.' + state, im, [4, 4, 4, 4])
    W = H = 6 * S
    im = Image.new('RGBA', (W, H))
    for y in range(H):
        for x in range(W):
            h = (1.0 - 0.45 * (x + 0.5) / W) * (1.0 - 0.45 * (y + 0.5) / H)
            im.putpixel((x, y), (4, 5, 6, round(228 * h)))
    put('popup.shadow', im, [2, 2, 2, 2])

    with open(os.path.join(out, 'chrome.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(entries, f, indent=1)
    # preview: each element at 4 logical-pixel scale on grey
    ims = [Image.open(os.path.join(ROOT, e['file'])) for e in entries]
    ims = [i.resize((max(1, i.size[0] * 2 // S), max(1, i.size[1] * 2 // S)), Image.LANCZOS) for i in ims]
    W = 900
    x = y = rowh = 0
    pos = []
    for i in ims:
        if x + i.size[0] > W:
            x, y, rowh = 0, y + rowh + 8, 0
        pos.append((x, y))
        x += i.size[0] + 8
        rowh = max(rowh, i.size[1])
    sheet = Image.new('RGBA', (W, y + rowh), (128, 128, 128, 255))
    for i, p in zip(ims, pos):
        sheet.alpha_composite(i.convert('RGBA'), p)
    sheet.save(os.path.join(out, 'preview.png'))
    print(len(entries), 'chrome elements ->', out)


if __name__ == '__main__':
    main()
