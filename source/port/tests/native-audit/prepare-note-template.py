"""Read the actual prepared NE DIALOG135 into controlled window queries.

Only control metadata is emitted. No game/VM/window is executed or initialized.
"""
from pathlib import Path
import json
import struct
import sys

source, output = map(Path, sys.argv[1:3])
b = source.read_bytes()
u16 = lambda p: struct.unpack_from('<H', b, p)[0]
ne = struct.unpack_from('<I', b, 0x3c)[0]
assert b[ne:ne+2] == b'NE'
pos = ne + u16(ne+0x24)
shift = u16(pos)
pos += 2
raw = None
while u16(pos):
    kind, count = u16(pos), u16(pos+2)
    pos += 8
    for _ in range(count):
        off, size, _, ident = struct.unpack_from('<4H', b, pos)
        pos += 12
        if (kind, ident) == (0x8005, 0x8087):
            raw = b[off << shift:(off+size) << shift]
assert raw is not None
style, count = struct.unpack_from('<IB', raw)
p = 13

def string():
    global p
    end = raw.index(0, p)
    value = raw[p:end].decode('ascii')
    p = end+1
    return value

menu, cls, caption = string(), string(), string()
assert style == 0x80400080 and cls == 'CIVDIALOG' and count == 3
controls = []
for _ in range(count):
    x, y, w, h, ident, bits = struct.unpack_from('<4hHI', raw, p)
    p += 14
    if raw[p] & 0x80:
        child_cls = ['BUTTON', 'EDIT', 'STATIC', 'LISTBOX', 'SCROLLBAR', 'COMBOBOX'][raw[p]-0x80]
        p += 1
    else:
        child_cls = string()
    title = string()
    extra = raw[p]
    p += 1+extra
    controls.append(dict(id=ident, cls=child_cls, style=bits, text=title, rect=[x,y,w,h]))
assert [(c['id'],c['cls'],c['style'],c['text']) for c in controls] == [
    (101,'BUTTON',0x50010001,'OK'), (102,'RandomUser',0x50000000,''), (103,'RandomUser',0x50000000,'')]
lines = ['/* Generated from the actual prepared NE template. */', 'static void note_controls(unsigned parent)', '{']
for i, c in enumerate(controls,5):
    lines += ['    {W16qWnd *w=&wnd[%d];*w=wnd[1];w->hwnd=%d;w->parent=(uint16_t)parent;' % (i,i),
              '     w->id=%d;w->style=0x%08xu;strcpy(w->cls,%s);strcpy(w->text,%s);}' %
              (c['id'],c['style'],json.dumps(c['cls']),json.dumps(c['text']))]
lines += ['}']
output.write_text('\n'.join(lines)+'\n')
output.with_suffix('.json').write_text(json.dumps(dict(template=135,cls=cls,controls=controls),indent=2)+'\n')
print('Actual NE DIALOG135: OK101, passive RandomUser102/103 verified')
