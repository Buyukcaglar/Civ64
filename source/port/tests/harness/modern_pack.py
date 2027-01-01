"""modern_pack.py - Modern packs for the review harness (MODERN-03a/04; docs/modern-pack-format.md).

    python -B modern_pack.py synth OUT_DIR
        A synthetic pack of flat colours generated here (no original bytes): every picture id 0..1023 whole
        (half transparent, its colour from the id), every palette index's material (index 0 animated over two
        frames), a terrain sheet of 16 x 15 flat cells (cell 8) whose first row is animated.  For the harness's
        renders in every presentation mode and its P0 runs.

    python -B modern_pack.py ledger ART_DIR OUT_DIR [--terrain-sheet PNG [--cell N] [--terrain-anim DIR]]
                                    [--overflow N]
        A D6 pack from an art folder that holds LEDGER.json (accepted entries: id, file, tint) and
        source/manifest.json (each asset id's source picture and rectangle): manifest.json written into OUT_DIR
        and the referenced images copied there, each with a `layer` by its category (road, rail, improvement,
        city, unit, fog).  With --overflow N the diagonal road and rail segments (2, 4, 6, 8) get an N source pixel
        margin: their images grown by repeating the band along its direction (design correction 10.13), for a
        review of the corners before art with real margins exists.  MODERN-06: --terrain-anim DIR adds the sheet's
        animated cells from DIR/cells.json (columns, frames, period_ms, cells) and its frames DIR/water-NN.png
        (packed: the k-th listed cell at (k % columns, k / columns)), cross-faded (`interpolate`).  OUT_DIR must be
        outside the repository (the art is derived from the original pictures and never committed).  MODERN-13:
        figures drawn over a backdrop get `"cover": true` (cover_of: the parts frame, attendant, attendant_pose and
        body, but not picture 200's window frame tiles).

    python -B modern_pack.py cover PACK OUT_DIR [--parts P,P,...]
        MODERN-13: a copy of a pack (a .zip or a folder) as a folder whose assets get `"cover": true` by cover_of
        (--parts: the id parts instead of the default), for a review before the pack builder sets it.  OUT_DIR must
        be outside the repository.

    python -B modern_pack.py review --harness EXE --gamedata DIR --run DIR --out DIR [--pack PATH]
                                    [--script FILE] [--oob-allowlist FILE] [--windowless] [--arg A ...]
        MODERN-04: the scene list (modern-review.script beside this file: the title, the setup, the leader, the
        map at every zoom level, CRT and 1:1 at zoom 0, the founding animation and the city screen) rendered
        without and with the pack, each into OUT/<name>/ (kinds images, views, prov.log) and a contact sheet
        OUT/<name>-sheet.png; then P0: run.log and events.log of the two runs compared (less run.log's line naming
        the run directory).  --arg passes one harness argument through (repeatable; e.g. --arg=--file-answer
        --arg=CAE3540B.SAV with a load-save script).

Read only outside OUT_DIR / OUT.
"""
import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
import zlib


def png_bytes(w, h, rgba_rows):
    """an 8-bit RGBA PNG of rows of (r, g, b, a) tuples"""
    raw = bytearray()
    for row in rgba_rows:
        raw.append(0)
        for (r, g, b, a) in row:
            raw += bytes((r, g, b, a))

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))


def png_rgba(path):
    """an 8-bit RGB or RGBA PNG (not interlaced): (w, h, rows of (r, g, b, a))"""
    d = open(path, "rb").read()
    pos, idat, w, h, ct = 8, b"", 0, 0, 6
    while pos < len(d):
        n, = struct.unpack_from(">I", d, pos)
        t, c = d[pos + 4:pos + 8], d[pos + 8:pos + 8 + n]
        if t == b"IHDR":
            w, h, bd, ct, _, _, il = struct.unpack(">IIBBBBB", c)
            if bd != 8 or ct not in (2, 6) or il != 0:
                sys.exit("%s: only 8-bit RGB(A) without interlace" % path)
        elif t == b"IDAT":
            idat += c
        pos += 12 + n
    ch = 4 if ct == 6 else 3
    raw, st, rows, prev, i = zlib.decompress(idat), w * ch, [], bytearray(w * ch), 0
    for _ in range(h):
        f, row = raw[i], bytearray(raw[i + 1:i + 1 + st])
        i += 1 + st
        for x in range(st):
            a = row[x - ch] if x >= ch else 0
            b = prev[x]
            c = prev[x - ch] if x >= ch else 0
            if f == 1:
                row[x] = (row[x] + a) & 255
            elif f == 2:
                row[x] = (row[x] + b) & 255
            elif f == 3:
                row[x] = (row[x] + (a + b) // 2) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([tuple(row[x * ch:x * ch + ch]) + ((255,) if ch == 3 else ()) for x in range(w)])
        prev = row
    return w, h, rows


# the diagonal segments of pic200/road and pic200/rail (1 N, 2 NE, ... 8 NW): the corner each ends at, as a unit
# step from the square's centre
DIAGONAL = {2: (1, -1), 4: (1, 1), 6: (-1, 1), 8: (-1, -1)}


def pad_diagonal(src, dst, ov_src, rect_w, corner):
    """the image of a diagonal segment grown by ov_src source pixels on every side (design correction 10.13): a pixel
    beyond the rectangle repeats the band along its own direction, the nearest pixel inside on the line from the
    corner towards the centre, so the band's end continues across the two side squares' edges"""
    w, h, rows = png_rgba(src)
    s = w // rect_w
    m = ov_src * s
    W, H = w + 2 * m, h + 2 * m
    cx, cy = corner
    out = []
    for py in range(H):
        row = []
        for px in range(W):
            x, y = px - m, py - m
            if 0 <= x < w and 0 <= y < h:
                row.append(rows[y][x])
                continue
            # step towards the centre (-cx, -cy) until inside
            k = max(x - (w - 1) if cx > 0 else -x if cx < 0 else 0, 0,
                    y - (h - 1) if cy > 0 else -y if cy < 0 else 0)
            qx, qy = x - cx * k, y - cy * k
            row.append(rows[qy][qx] if 0 <= qx < w and 0 <= qy < h else (0, 0, 0, 0))
        out.append(row)
    with open(dst, "wb") as f:
        f.write(png_bytes(W, H, out))


def flat(w, h, c):
    return png_bytes(w, h, [[c] * w for _ in range(h)])


def colour(i, salt=0):
    h = (i * 2654435761 + salt * 40503) & 0xFFFFFFFF
    return ((h >> 24) & 255, (h >> 16) & 255, (h >> 8) & 255)


def synth(out):
    os.makedirs(os.path.join(out, "p"), exist_ok=True)
    os.makedirs(os.path.join(out, "m"), exist_ok=True)
    assets, materials = [], []
    for pic in range(1024):
        name = "p/%04d.png" % pic
        with open(os.path.join(out, name), "wb") as f:
            f.write(flat(4, 4, colour(pic) + (150,)))
        assets.append({"id": "synth/pic%d" % pic, "pic": pic, "file": name})
    for idx in range(256):
        name = "m/%03d.png" % idx
        with open(os.path.join(out, name), "wb") as f:
            f.write(flat(2, 2, colour(idx, 7) + (255,)))
        m = {"index": idx, "file": name}
        if idx == 0:
            with open(os.path.join(out, "m/000b.png"), "wb") as f:
                f.write(flat(2, 2, (255, 255, 255, 255)))
            m["frames"] = {"files": [name, "m/000b.png"], "period_ms": 500}
        materials.append(m)
    cell = 8
    rows = []
    for y in range(15 * cell):
        rows.append([colour(y // cell * 16 + x // cell, 3) + (255,) for x in range(16 * cell)])
    with open(os.path.join(out, "sheet.png"), "wb") as f:
        f.write(png_bytes(16 * cell, 15 * cell, rows))
    rows2 = [[(255 - c[0], 255 - c[1], 255 - c[2], 255) for c in r] for r in rows]
    with open(os.path.join(out, "sheet-b.png"), "wb") as f:
        f.write(png_bytes(16 * cell, 15 * cell, rows2))
    manifest = {
        "format": "civ64-modern-pack", "version": 1, "name": "Synthetic flat colours",
        "assets": assets, "materials": materials,
        "terrain": {"sheet": "sheet.png", "cell": cell,
                    "animated": [{"cells": [[c, 0] for c in range(16)],
                                  "frames": {"files": ["sheet.png", "sheet-b.png"], "period_ms": 700}}]},
    }
    with open(os.path.join(out, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=1)
    print("synthetic pack: %s (%d assets, %d materials)" % (out, len(assets), len(materials)))


LAYER = {"road": 0, "rail": 1, "improvement": 2, "city": 3, "unit": 4, "fog": 5}
# MODERN-13: figures drawn over a backdrop picture, whose art covers its whole rectangle (modern-pack-format.md,
# `cover`): the city view's animation frames, the court attendants and their poses, the leaders' bodies
COVER_PARTS = ("frame", "attendant", "attendant_pose", "body")


def cover_of(aid, parts=COVER_PARTS):
    """1 when asset id `aid` (picN/part/...) is a figure drawn over a backdrop; picture 200's `frame` parts are the
    window frame tiles, drawn edge to edge, not figures"""
    p = aid.split("/")
    return len(p) >= 2 and p[1] in parts and not (p[0] == "pic200" and p[1] == "frame")


def outside_repo(out, what):
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", "..")).lower() + os.sep
    if os.path.abspath(out).lower().startswith(root):
        sys.exit("%s: OUT_DIR must be outside the repository" % what)


def cover_pack(pack, out, parts):
    """the pack copied into the folder out, its assets given `cover` by cover_of"""
    import zipfile
    outside_repo(out, "cover")
    os.makedirs(out, exist_ok=True)
    if os.path.isdir(pack):
        for base, _, names in os.walk(pack):
            for n in names:
                src = os.path.join(base, n)
                dst = os.path.join(out, os.path.relpath(src, pack))
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                shutil.copyfile(src, dst)
    else:
        with zipfile.ZipFile(pack) as z:
            for i in z.infolist():
                name = i.filename.replace("\\", "/")
                if i.is_dir() or name.startswith("/") or ".." in name.split("/"):
                    continue
                dst = os.path.join(out, *name.split("/"))
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                with z.open(i) as f, open(dst, "wb") as g:
                    shutil.copyfileobj(f, g)
    path = os.path.join(out, "manifest.json")
    m = json.load(open(path, encoding="utf-8"))
    n = 0
    for a in m.get("assets", []):
        if a.get("w") and a.get("h") and cover_of(a.get("id", ""), parts):
            a["cover"] = True
            n += 1
    with open(path, "w", encoding="utf-8") as f:
        json.dump(m, f, indent=1)
    print("cover pack: %s (%d of %d assets with cover)" % (out, n, len(m.get("assets", []))))


def ledger(art, out, sheet, cell, overflow=0, anim=None):
    outside_repo(out, "ledger")
    led = json.load(open(os.path.join(art, "LEDGER.json"), encoding="utf-8"))["entries"]
    src = json.load(open(os.path.join(art, "source", "manifest.json"), encoding="utf-8"))
    by_id = {a["id"]: a for a in src.get("assets", [])}
    os.makedirs(out, exist_ok=True)
    assets, skipped = [], []
    for aid, e in led.items():
        s = by_id.get(aid)
        if s is None or "source" not in s or "picture" not in s["source"] or "rect" not in s["source"]:
            skipped.append(aid)
            continue
        x, y, w, h = s["source"]["rect"]
        entry = {"id": aid, "pic": s["source"]["picture"], "x": x, "y": y, "w": w, "h": h}
        parts = aid.split("/")
        if len(parts) >= 2 and parts[1] in LAYER:
            entry["layer"] = LAYER[parts[1]]
        if cover_of(aid):
            entry["cover"] = True
        diag = None
        if overflow > 0 and len(parts) == 3 and parts[1] in ("road", "rail") and parts[2].isdigit():
            diag = DIAGONAL.get(int(parts[2]))
        for key in ("file", "tint"):
            if e.get(key):
                rel = e[key].replace("\\", "/")
                dst = os.path.join(out, rel)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                if diag is not None:
                    pad_diagonal(os.path.join(art, rel), dst, overflow, w, diag)
                    entry["overflow"] = overflow
                else:
                    shutil.copyfile(os.path.join(art, rel), dst)
                entry[key] = rel
        if "file" in entry:
            assets.append(entry)
    manifest = {"format": "civ64-modern-pack", "version": 1, "name": "Modern (review)", "assets": assets}
    if sheet:
        shutil.copyfile(sheet, os.path.join(out, "terrain-sheet.png"))
        manifest["terrain"] = {"sheet": "terrain-sheet.png", "cell": cell}
        if anim:
            spec = json.load(open(os.path.join(anim, "cells.json"), encoding="utf-8"))
            files = []
            for k in range(spec["frames"]):
                name = "terrain-anim/water-%02d.png" % k
                os.makedirs(os.path.join(out, "terrain-anim"), exist_ok=True)
                shutil.copyfile(os.path.join(anim, "water-%02d.png" % k), os.path.join(out, name))
                files.append(name)
            manifest["terrain"]["animated"] = [{
                "cells": spec["cells"], "packed": True, "columns": spec["columns"],
                "frames": {"files": files, "period_ms": spec["period_ms"] // spec["frames"], "interpolate": True}}]
    with open(os.path.join(out, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=1)
    print("ledger pack: %s (%d assets%s; skipped %s)" % (out, len(assets), (", terrain" if sheet else "") +
                                                       (", water animation" if sheet and anim else ""),
                                                       ", ".join(skipped) or "none"))


def run_harness(a, name, pack):
    out = os.path.join(a.out, name)
    run = os.path.join(a.run, name)
    for d in (out, run):
        if os.path.isdir(d):
            shutil.rmtree(d)
    os.makedirs(out)
    cmd = [a.harness, "--gamedata", a.gamedata, "--run", run, "--out", out, "--datetime", "1992-01-01 12:00:00",
           "--core", "game", "--max-steps", "900000000", "--max-virtual-ms", str(a.ms), "--script", a.script,
           "--dump-prov", os.path.join(out, "k"), "--review-sheet", os.path.join(a.out, name + "-sheet.png")]
    if a.oob_allowlist:
        cmd += ["--oob-allowlist", a.oob_allowlist]
    if a.windowless:
        cmd += ["--windowless", "1"]
    cmd += a.arg or []
    if pack:
        cmd += ["--modern-pack", pack]
    p = subprocess.run(cmd, capture_output=True, text=True)
    lines = [ln for ln in p.stdout.splitlines() if ln.startswith("HARNESS")]
    for ln in lines:
        print("[%s] %s" % (name, ln[:300]))
    return out


def review(a):
    os.makedirs(a.out, exist_ok=True)
    os.makedirs(a.run, exist_ok=True)
    base = run_harness(a, "classic", None)
    runs = [base]
    if a.pack:
        runs.append(run_harness(a, "modern", a.pack))
        same = True
        for log in ("run.log", "events.log"):
            pa, pb = os.path.join(runs[0], log), os.path.join(runs[1], log)
            if os.path.exists(pa) or os.path.exists(pb):
                def body(path):     # the run directory's own line names the run
                    return [ln for ln in open(path, "rb").read().splitlines() if not ln.startswith(b"run ")]
                eq = os.path.exists(pa) and os.path.exists(pb) and body(pa) == body(pb)
                print("P0 %s: %s" % (log, "equal" if eq else "DIFFERENT"))
                same &= eq
        print("MODERN_REVIEW_P0 %s" % ("OK" if same else "FAILED"))
    print("sheets: %s" % ", ".join(os.path.join(a.out, n + "-sheet.png") for n in
                                    (["classic", "modern"] if a.pack else ["classic"])))


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("synth")
    s.add_argument("out")
    s = sub.add_parser("ledger")
    s.add_argument("art")
    s.add_argument("out")
    s.add_argument("--terrain-sheet")
    s.add_argument("--cell", type=int, default=128)
    s.add_argument("--overflow", type=int, default=0)
    s.add_argument("--terrain-anim")
    s = sub.add_parser("cover")
    s.add_argument("pack")
    s.add_argument("out")
    s.add_argument("--parts", default=",".join(COVER_PARTS))
    s = sub.add_parser("review")
    s.add_argument("--harness", required=True)
    s.add_argument("--gamedata", required=True)
    s.add_argument("--run", required=True)
    s.add_argument("--out", required=True)
    s.add_argument("--pack")
    s.add_argument("--script", default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                    "modern-review.script"))
    s.add_argument("--oob-allowlist")
    s.add_argument("--ms", type=int, default=90000)
    s.add_argument("--windowless", action="store_true")
    s.add_argument("--arg", action="append")
    a = ap.parse_args()
    if a.cmd == "synth":
        synth(a.out)
    elif a.cmd == "ledger":
        ledger(a.art, a.out, a.terrain_sheet, a.cell, a.overflow, a.terrain_anim)
    elif a.cmd == "cover":
        cover_pack(a.pack, a.out, tuple(x for x in a.parts.split(",") if x))
    else:
        review(a)


if __name__ == "__main__":
    main()
