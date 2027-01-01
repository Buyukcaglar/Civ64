"""registry.py - the DOS file pins and the offset registry of extension phase D2 (design
docs/verify/ext-d1-draft-E.md E.4, E.10, E.13.2, E.13.4).

  python -B gen/dos/registry.py pins [--dosdata build/dosdata]
      writes tests/dos-files.txt (one line per file: <sha256> <size> <use> <NAME>) from
      docs/dos/dos-hashes.txt and the sizes in build/dosdata; the derived hashes (der) from
      CIV_UNP.EXE.  Run once; `check` verifies the file afterwards.
  python -B gen/dos/registry.py gen
      writes present/dos/pdos_registry.h and .c from tests/dos-files.txt and docs/dos/OFFSETS.md (no
      DOS file is read; build.cmd runs it at every build; a malformed input exits 1: BUILD_ERROR).
  python -B gen/dos/registry.py goldens [--dosdata build/dosdata]
      writes tests/dos-decoded.txt, the decoded-content goldens of test_dos (hashes, sizes and
      counts only), from the independent Python models dosexe.py, pic.py, fontcv.py, texts.py and
      shapes.py and this script's own table reads.
  python -B gen/dos/registry.py check [--dosdata build/dosdata]
      verifies the pins (hashes, sizes, derived hashes, CIV64_DOS_EXE_SHA256), the generated files,
      each OFFSETS.md row against the DOS files and the listings in build/dos/disasm/ (range,
      initialised extent, relocated segment word, readers, a writer scan, the Shape), the cut table
      of present/dos/pdos_shapes.c against ovl05.lst, the include rule of present/dos, and present/bs's
      (extension BS3: of present/dos it includes pdos_bsync.h only).  Prints
      every comparison, then REGISTRY_OK, or REGISTRY_FAIL and exits 1.

No DOS bytes are written to the repository: pins and goldens hold hashes, sizes, offsets and counts;
the generated C holds names, sizes, hashes and DOS addresses.
"""
from __future__ import annotations

import argparse
import glob
import hashlib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

PINS = os.path.join(PORT, "tests", "dos-files.txt")
GOLDENS = os.path.join(PORT, "tests", "dos-decoded.txt")
OFFSETS = os.path.join(PORT, "docs", "dos", "OFFSETS.md")
HASHES = os.path.join(PORT, "docs", "dos", "dos-hashes.txt")
REG_H = os.path.join(PORT, "present", "dos", "pdos_registry.h")
REG_C = os.path.join(PORT, "present", "dos", "pdos_registry.c")
SHAPES_C = os.path.join(PORT, "present", "dos", "pdos_shapes.c")
LOCATE_H = os.path.join(PORT, "win64", "civ64_locate.h")
DISASM = os.path.join(PORT, "build", "dos", "disasm")
DOSDATA = os.path.join(PORT, "build", "dosdata")

DGROUP_SEG = 0x2B01
DGROUP = DGROUP_SEG * 16
DGROUP_EXTENT = 0x6B30           # DGROUP's initialised bytes end here (FORMATS 6)
FAR_DATA = (0x2604 * 16, DGROUP)  # the far data segments R:2604..R:2B00 (EXECUTABLE 4)
DRV_DATA = 0x13C0                # MGRAPHIC.EXE: its data segment in the load module
REQ_EXT = (".PIC", ".PAL")
TEXTS = ("BLURB0.TXT", "BLURB1.TXT", "BLURB2.TXT", "BLURB3.TXT", "BLURB4.TXT", "CREDITS.TXT",
         "ERROR.TXT", "HELP.TXT", "KING.TXT", "PRODUCE.TXT", "STORY.TXT")
LINE_TEXTS = ("CREDITS.TXT", "STORY.TXT")
# OPT-AUDIO-IBM-01 (docs/dos-audio-ibm-record.md 6): the sound drivers the audio sources run, pinned with their own
# use "snd": read by the audio player only, never by the graphics' store or the DOS source check
SOUND_DRIVERS = ("ISOUND.CVL", "TSOUND.CVL", "ASOUND.CVL", "RSOUND.CVL")
KINDS = {"bytes": 1, "u16": 2, "str": 3, "strs": 4, "ptrs": 5, "imm8": 6, "imm16": 7}
KIND_STRIDE = {"bytes": 1, "u16": 2, "str": 1, "strs": 1, "ptrs": 2, "imm8": 1, "imm16": 2}
ALLOWED_INCLUDES = {"<stdint.h>", "<stddef.h>", "<string.h>", "<limits.h>", '"host.h"',
                    '"sha256.h"', '"frame.h"'}
# the DOS graphics profile (area A's pdos_profile.c, RV1-18; extension D3) implements the renderer
# interface of present.h / profile.h, which include no emulation header either
# (branch codex-graphics-ports: also pmap.h, whose map view generation ends the DOS game handoff; pmap.h
# includes only frame.h and host.h)
ALLOWED_PROFILE_INCLUDES = {'"present.h"', '"profile.h"', '"pmap.h"'}
# MOD-03 (graphics-mods-record.md, D2): the DOS store takes a PIC or PAL file from the player's graphics mod through
# gmod.h (portable C: host.h, the ZIP reader and the DOS registry; no emulation header)
ALLOWED_ASSETS_INCLUDES = {'"gmod.h"'}
# PERF-68: the composition's damage check (a test aid, off unless the back end opened its file) reports its counts
# through the speed log's module (pspeed.h: portable C over <stdint.h> and <stdio.h>; no emulation header)
ALLOWED_COMPOSE_INCLUDES = {'"pspeed.h"'}
# the observer-facing modules of area B (extension D4a; ext-d1-draft-B.md 2): the scene stack and its
# table, the shadow engine, the font tracker and the profile receive ObsEvent / ObsProbe by value and
# read the emulation through the w16q_* queries only (obs_lint.py enforces the latter); area C's
# sequencer (extension D4b2b1; ext-d1-draft-C.md C.11) likewise, and its filter stage and mouse conversion
# (extension D4c1; C.12, C.14: the MenuZ and window reads)
OBSERVER_FILES = {"pdos_profile.c", "pdos_scene.c", "pdos_scene_tab.c", "pdos_shadow.c",
                  "pdos_fontmap.c", "pdos_seq.c", "pdos_adapt.c", "pdos_mouse.c",
                  # extension D5b: the class R re-skins read the control tree, MenuZ's arguments and the
                  # message boxes (w16q_msgbox) under CIV_OBSERVER; extension D5c: the setup scene renderer
                  # reads MenuZ's exits and the setup dialog's controls the same way; extension D5d: dialog
                  # 151's view reads the core's names, difficulty and advances (w16q_rd16, w16q_read); extension
                  # D5e: the Customize view reads the core's world parameters and dialog 143's Cancel (w16q_rd16,
                  # w16q_wnd); extension D5f: the Hall of Fame reads the core's entries (w16q_read)
                  "pdos_reskin.c", "pdos_reskin.h", "pdos_scn_setup.c", "pdos_scn_init.c", "pdos_scn_custom.c",
                  "pdos_scn_fame.c",
                  # extension D6b: the logical replay reads the 8.2 primitives' arguments, texts and the target
                  # kind's globals at their probes, a DC's surface and the core palette (w16q_read, w16q_strn,
                  # w16q_ret_ax, w16q_dc, w16q_rd16, w16q_palette); the provenance reads PROF 2.2's sprite tables
                  # at ExtractGameSpriteShapes' exit and TileExtract's rectangle and handle (w16q_read, w16q_ret_ax)
                  "pdos_replay.c", "pdos_prov.c",
                  # extension SL: the Save/Load slot screens match the two choosers' probes (the probe ids, their
                  # return addresses and OBS_CALLSITES rows) and read no emulation state
                  "pdos_scn_slots.c",
                  # extension D6e: the play screen's A elements read the small map's and the Status window's
                  # globals, unit and city records, the probes' arguments and the TEXTOUTs' texts (w16q_read), the
                  # two windows (w16q_wnd, w16q_wnd_client_vis, w16q_menu_state, w16q_sys_track) and the map
                  # window data's block (w16q_block)
                  "pdos_aplay.c",
                  # extension D7a: the O14 report renderer reads the probes' arguments and texts, the report
                  # window's and port's events and the human player's government and advances (w16q_read)
                  "pdos_scn_report.c",
                  # extension D7d: the city screen's renderer reads the probes' arguments, the city window's and
                  # ports' events and the core's city, unit, civilisation and rule state (w16q_read)
                  "pdos_scn_city.c",
                  # extension FCE: Escape on the core's dialogs names the dialog by the active window and its
                  # controls (w16q_active, w16q_desktop, w16q_wnd, w16q_wnd_first, w16q_wnd_next)
                  "pdos_fce.c",
                  # extension D7j: the palace reads the core's palace state, the probes' arguments, the click globals
                  # and WaitForKeyOrClick's AX (w16q_read, w16q_ret_ax)
                  "pdos_scn_palace.c",
                  # extension D7l: the spaceship screen reads the probes' arguments, the port's bitmap, the part
                  # tiles and the stars (w16q_read)
                  "pdos_scn_space.c",
                  # extension D7e: the city view, the founding and the city animations read the probes' arguments
                  # and texts, the view's grid in ShowCityView's frame, the city, wonder, advance and citizen state
                  # and the ports' bitmaps (w16q_read)
                  "pdos_scn_cityview.c",
                  # extension D7k: the leader screen reads the probes' arguments, the idle frames' arguments through
                  # the copies' rectangle, the leader port's bitmap and the audience's civ, tribe and rank (w16q_read)
                  "pdos_scn_leader.c",
                  # extension D7h: the Civilopedia reads the probes' arguments, the game option, the human player's
                  # advance sources and the plural names, the list's sections and original texts (w16q_read), dialog
                  # 130's controls, list box and activity (w16q_wnd, w16q_wnd_first, w16q_wnd_next, w16q_lb_*,
                  # w16q_active)
                  "pdos_scn_pedia.c",
                  # extension D7f: the DOS list, entry, production, buy and unit stack boxes read the dialogs'
                  # controls, list boxes and EDIT (w16q_wnd, w16q_lb_*, w16q_edit, w16q_focus, w16q_active), the
                  # probes' arguments and texts, the core's cities and units and the list font (w16q_read,
                  # w16q_rd16, w16q_font, w16q_strn)
                  "pdos_rdlg.c",
                  # extension D7i: the newspaper, New Cabinet, the discoveries and the quiz read the probes'
                  # arguments and texts, the core's message, adjectives, research target and token values, the map
                  # window and the newspaper window (w16q_read, w16q_rd16, w16q_wnd, w16q_screen, w16q_system_rgb)
                  "pdos_scn_news.c",
                  # OPT-AUDIO-IBM-04: the DOS audio player reads PlaySoundEffect's sound id and the core's sound
                  # gates, g_soundEnabled and g_gameOptions (w16q_arg16, w16q_rd16)
                  "pdos_audio.c"}
ALLOWED_OBSERVER_INCLUDES = {'"observe.h"', '"w16_obs.h"', '"obs_tables.h"'}


class RegError(Exception):
    pass


def hexsha(b):
    return hashlib.sha256(b).hexdigest()


# ---- pins ---------------------------------------------------------------------------------------
def file_kind(name):
    if name in ("CIV.EXE", "CIV_UNP.EXE"):
        return "EXE"
    if name == "MGRAPHIC.EXE":
        return "DRV"
    if name.endswith(".CV"):
        return "FONT"
    if name in SOUND_DRIVERS:
        return "SND"
    if name.endswith(".PIC"):
        return "PIC"
    if name.endswith(".PAL"):
        return "PAL"
    if name in LINE_TEXTS:
        return "LINES"
    if name.endswith(".TXT"):
        return "SECTIONS"
    if "#" in name:
        return "DERIVED"
    raise RegError("no kind for %s" % name)


def read_hashes():
    out = {}
    for line in open(HASHES, encoding="ascii"):
        line = line.strip()
        if not line:
            continue
        sha, name = line.split(" ", 1)
        out[name.lstrip("*").split("/")[-1].upper()] = sha.lower()
    return out


def required_names(hashes):
    names = ["CIV.EXE", "MGRAPHIC.EXE", "FONTS.CV"]
    names += sorted(n for n in hashes if n.endswith(".PIC"))
    names += sorted(n for n in hashes if n.endswith(".PAL"))
    names += list(TEXTS)
    return names


def derived(dosdata):
    import dosexe
    unp = open(os.path.join(dosdata, "CIV_UNP.EXE"), "rb").read()
    h = dosexe.parse_mz(unp)
    lm = dosexe.load_module(unp, h)
    pairs = b"".join(struct.pack("<HH", off, seg) for seg, off in h["relocations"])
    return lm, pairs, h


def cmd_pins(args):
    hashes = read_hashes()
    lines = ["# tests/dos-files.txt - the DOS files civ64's DOS graphics profile is pinned to (extension",
             "# prompt 5.9; design ext-d1-draft-E.md E.4.1).  Written by gen/dos/registry.py pins from",
             "# docs/dos/dos-hashes.txt and the sizes of build/dosdata; checked by registry.py check;",
             "# turned into present/dos/pdos_registry.c by registry.py gen at every build.",
             "# <sha256> <size> <use> <NAME>; use req: verified at activation; opt: read only when",
             "# CIV.EXE is absent; snd: a sound driver, read by the DOS audio player only; der: the",
             "# unpacked load module of CIV.EXE and its relocations as (offset, segment) words in table",
             "# order, both as CIV_UNP.EXE holds them."]
    for name in required_names(hashes):
        size = os.path.getsize(os.path.join(args.dosdata, name))
        lines.append("%s %d req %s" % (hashes[name], size, name))
    size = os.path.getsize(os.path.join(args.dosdata, "CIV_UNP.EXE"))
    lines.append("%s %d opt %s" % (hashes["CIV_UNP.EXE"], size, "CIV_UNP.EXE"))
    for name in SOUND_DRIVERS:
        size = os.path.getsize(os.path.join(args.dosdata, name))
        lines.append("%s %d snd %s" % (hashes[name], size, name))
    lm, pairs, _ = derived(args.dosdata)
    lines.append("%s %d der CIV.EXE#root" % (hexsha(lm), len(lm)))
    lines.append("%s %d der CIV.EXE#reloc" % (hexsha(pairs), len(pairs)))
    write_text(PINS, "\n".join(lines) + "\n")
    print("wrote %s: %d lines" % (PINS, len(lines)))
    return 0


def read_pins(path=PINS):
    pins = []
    for n, line in enumerate(open(path, encoding="ascii"), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        f = line.split()
        if (len(f) != 4 or not re.fullmatch(r"[0-9a-f]{64}", f[0]) or not f[1].isdigit()
                or f[2] not in ("req", "opt", "snd", "der")
                or not re.fullmatch(r"[A-Z0-9_\-]{1,8}(\.[A-Z0-9]{1,3})?(#root|#reloc)?", f[3])):
            raise RegError("%s:%d: malformed pin" % (path, n))
        pins.append({"sha": f[0], "size": int(f[1]), "use": f[2], "name": f[3]})
    names = [p["name"] for p in pins]
    if len(set(names)) != len(names):
        raise RegError("%s: a name is pinned twice" % path)
    if names[:1] != ["CIV.EXE"] or "CIV_UNP.EXE" not in names:
        raise RegError("%s: CIV.EXE must come first and CIV_UNP.EXE must be pinned" % path)
    if [p["name"] for p in pins if p["use"] == "der"] != ["CIV.EXE#root", "CIV.EXE#reloc"]:
        raise RegError("%s: the two derived pins must be CIV.EXE#root and CIV.EXE#reloc" % path)
    if [p["name"] for p in pins if p["use"] == "snd"] != list(SOUND_DRIVERS):
        raise RegError("%s: the snd pins must be %s" % (path, ", ".join(SOUND_DRIVERS)))
    return pins


# ---- OFFSETS.md -------------------------------------------------------------------------------
ADDR = [
    (re.compile(r"^DGROUP:([0-9A-F]{4})$"), lambda m: ("ROOT", 0, DGROUP_SEG, int(m[1], 16), 0)),
    (re.compile(r"^\[DGROUP:([0-9A-F]{4})\]:([0-9A-F]{4})$"),
     lambda m: ("ROOT", 0, int(m[1], 16), int(m[2], 16), 1)),
    (re.compile(r"^R:([0-9A-F]{4}):([0-9A-F]{4})$"),
     lambda m: ("ROOT", 0, int(m[1], 16), int(m[2], 16), 0)),
    (re.compile(r"^O([0-9]{1,2}):([0-9A-F]{4})$"),
     lambda m: ("OVL", int(m[1]), 0, int(m[2], 16), 0)),
    (re.compile(r"^G:0000:([0-9A-F]{4})$"), lambda m: ("DRV", 0, 0, int(m[1], 16), 0)),
]


def parse_offsets(path=OFFSETS):
    rows = []
    text = open(path, encoding="utf-8").read().split("\n")
    try:
        start = text.index("## Registry")
    except ValueError:
        raise RegError("%s: no '## Registry' section" % path)
    header = None
    for n, line in enumerate(text[start + 1:], start + 2):
        if line.startswith("## "):
            break
        if not line.startswith("|"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if header is None:
            header = cells
            want = ["Id", "Address", "Kind", "Count", "Stride", "Max", "Shape", "Readers",
                    "Writers", "Source", "Phase"]
            if header != want:
                raise RegError("%s:%d: the registry columns must be %s" % (path, n, want))
            continue
        if set(line.replace("|", "").strip()) <= set("-: "):
            continue
        if len(cells) != len(header):
            raise RegError("%s:%d: %d cells, expected %d" % (path, n, len(cells), len(header)))
        r = dict(zip(header, cells))
        if not re.fullmatch(r"[A-Z][A-Z0-9_]*", r["Id"]):
            raise RegError("%s:%d: bad Id %r" % (path, n, r["Id"]))
        for rx, fn in ADDR:
            m = rx.match(r["Address"])
            if m:
                space, ovl, seg, off, segref = fn(m)
                break
        else:
            raise RegError("%s:%d: bad Address %r" % (path, n, r["Address"]))
        if space == "OVL" and not 1 <= ovl <= 23:
            raise RegError("%s:%d: overlay %d" % (path, n, ovl))
        if r["Kind"] not in KINDS:
            raise RegError("%s:%d: bad Kind %r" % (path, n, r["Kind"]))
        if not r["Count"].isdigit() or int(r["Count"]) < 1:
            raise RegError("%s:%d: bad Count" % (path, n))
        stride = KIND_STRIDE[r["Kind"]] if r["Stride"] == "-" else int(r["Stride"])
        maxlen = 0 if r["Max"] == "-" else int(r["Max"])
        if r["Kind"] in ("str", "strs", "ptrs") and maxlen < 1:
            raise RegError("%s:%d: a string kind needs Max" % (path, n))
        if r["Kind"] == "str" and int(r["Count"]) != 1:
            raise RegError("%s:%d: str has Count 1" % (path, n))
        shape, sa, sb = "NONE", 0, 0
        if r["Shape"] != "-":
            m1 = re.fullmatch(r"last=FFFFh", r["Shape"])
            m2 = re.fullmatch(r"groups0=(\d+)x(\d+)", r["Shape"])
            m3 = re.fullmatch(r"range=(\d+)\.\.(\d+)", r["Shape"])
            if m1 and r["Kind"] == "u16":
                shape = "LAST_FFFF"
            elif m2 and r["Kind"] == "bytes":
                shape, sa, sb = "GROUPS0", int(m2[1]), int(m2[2])
            elif m3 and r["Kind"] in ("bytes", "u16"):
                shape, sa, sb = "RANGE", int(m3[1]), int(m3[2])
            else:
                raise RegError("%s:%d: bad Shape %r for %s" % (path, n, r["Shape"], r["Kind"]))
        readers = [x.strip() for x in r["Readers"].split(",") if x.strip()]
        if not readers:
            raise RegError("%s:%d: no Readers" % (path, n))
        rows.append({"id": r["Id"], "address": r["Address"], "space": space, "ovl": ovl,
                     "seg": seg, "off": off, "segref": segref, "kind": r["Kind"],
                     "count": int(r["Count"]), "stride": stride, "max": maxlen, "shape": shape,
                     "sa": sa, "sb": sb, "readers": readers, "writers": r["Writers"],
                     "written": r["Writers"] != "none", "line": n})
    ids = [r["id"] for r in rows]
    if len(set(ids)) != len(ids):
        raise RegError("%s: an Id appears twice" % path)
    if not rows:
        raise RegError("%s: no registry rows" % path)
    return rows


# ---- gen --------------------------------------------------------------------------------------
def c_ident(name):
    return re.sub(r"[^A-Z0-9]", "_", name.upper())


def gen_text(pins, rows):
    files = [p for p in pins if p["use"] != "der"]
    der = {p["name"]: p for p in pins if p["use"] == "der"}
    req = [p for p in files if p["use"] == "req"]
    h = ["/* pdos_registry.h - GENERATED by gen/dos/registry.py gen from tests/dos-files.txt and",
         " * docs/dos/OFFSETS.md; do not edit (extension D2, design ext-d1-draft-E.md E.4.1, E.10.2). */",
         "#ifndef PDOS_REGISTRY_H", "#define PDOS_REGISTRY_H", "", "#include <stdint.h>", "",
         "enum { PDOS_USE_REQ = 1, PDOS_USE_OPT, PDOS_USE_DER, PDOS_USE_SND };",
         "/* what a file holds: the decoder it goes to */",
         "enum { PDOS_K_EXE = 1, PDOS_K_DRV, PDOS_K_FONT, PDOS_K_PIC, PDOS_K_PAL, PDOS_K_LINES,",
         "       PDOS_K_SECTIONS, PDOS_K_DERIVED, PDOS_K_SND };", "",
         "typedef struct PdosPin {",
         "    const char *name;      /* 8.3, upper case */",
         "    uint32_t size;",
         "    uint8_t use;           /* PDOS_USE_REQ, PDOS_USE_OPT, PDOS_USE_DER, PDOS_USE_SND */",
         "    uint8_t kind;          /* PDOS_K_* */",
         "    char sha256[65];       /* lower-case hex */",
         "} PdosPin;", "", "enum PdosFileId {"]
    for i, p in enumerate(files):
        h.append("    PDOS_F_%s%s," % (c_ident(p["name"]), " = 0" if i == 0 else ""))
    h += ["    PDOS_F_COUNT", "};",
          "#define PDOS_REQ_COUNT %du        /* the req files, ids 0 .. PDOS_REQ_COUNT - 1 */" % len(req),
          "#define PDOS_REQ_BYTES %du    /* their sizes summed */" % sum(p["size"] for p in req),
          "extern const PdosPin pdos_pins[PDOS_F_COUNT];",
          "extern const PdosPin pdos_derived_root, pdos_derived_reloc;", "",
          "/* the offset registry (docs/dos/OFFSETS.md) */",
          "enum { PDOS_SP_ROOT = 1, PDOS_SP_OVL, PDOS_SP_DRV };",
          "enum { PDOS_TK_BYTES = 1, PDOS_TK_U16, PDOS_TK_STR, PDOS_TK_STRS, PDOS_TK_PTRS, PDOS_TK_IMM8,",
          "       PDOS_TK_IMM16 };",
          "enum { PDOS_TS_NONE = 0, PDOS_TS_LAST_FFFF, PDOS_TS_GROUPS0, PDOS_TS_RANGE };",
          "#define PDOS_TF_SEGREF 1u         /* [DGROUP:seg]:off, seg the segment word's offset */",
          "#define PDOS_TF_WRITTEN 2u        /* DOS writes it at run time: the file holds the initial value */",
          "typedef struct PdosTableDesc {",
          "    uint8_t space;            /* PDOS_SP_ROOT, PDOS_SP_OVL, PDOS_SP_DRV */",
          "    uint8_t ovl;              /* 1..23 for PDOS_SP_OVL */",
          "    uint8_t kind, shape;      /* PDOS_TK_*, PDOS_TS_* */",
          "    uint16_t seg, off;        /* for [DGROUP:x]:off, seg is x and PDOS_TF_SEGREF is set */",
          "    uint32_t count, stride, max;",
          "    uint16_t flags;           /* PDOS_TF_* */",
          "    uint16_t shape_a, shape_b; /* groups0=AxB, range=A..B */",
          "    const char *id, *readers; /* for messages and the gate record */",
          "} PdosTableDesc;", "", "enum PdosTableId {"]
    for i, r in enumerate(rows):
        h.append("    PDOS_T_%s%s," % (r["id"], " = 0" if i == 0 else ""))
    h += ["    PDOS_T_COUNT", "};", "extern const PdosTableDesc pdos_tables[PDOS_T_COUNT];", "",
          "#endif /* PDOS_REGISTRY_H */", ""]
    c = ["/* pdos_registry.c - GENERATED by gen/dos/registry.py gen from tests/dos-files.txt and",
         " * docs/dos/OFFSETS.md; do not edit (extension D2, design ext-d1-draft-E.md E.4.1, E.10.2).",
         " * Names, sizes, SHA-256 digests and DOS addresses only: no DOS bytes (prompt 2.3). */",
         '#include "pdos_registry.h"', "", "const PdosPin pdos_pins[PDOS_F_COUNT] = {"]
    for p in files:
        c.append('    {"%s", %du, PDOS_USE_%s, PDOS_K_%s, "%s"},' % (
            p["name"], p["size"], p["use"].upper(), file_kind(p["name"]), p["sha"]))
    c.append("};")
    for key, var in (("CIV.EXE#root", "pdos_derived_root"), ("CIV.EXE#reloc", "pdos_derived_reloc")):
        p = der[key]
        c.append('const PdosPin %s = {"%s", %du, PDOS_USE_DER, PDOS_K_DERIVED, "%s"};' % (
            var, p["name"], p["size"], p["sha"]))
    c += ["", "const PdosTableDesc pdos_tables[PDOS_T_COUNT] = {"]
    for r in rows:
        flags = " | ".join(f for f, on in (("PDOS_TF_SEGREF", r["segref"]),
                                           ("PDOS_TF_WRITTEN", r["written"])) if on) or "0u"
        c.append("    /* %s %s: %s */" % (r["id"], r["address"], r["writers"] if r["written"]
                                           else "no writer"))
        c.append('    {PDOS_SP_%s, %du, PDOS_TK_%s, PDOS_TS_%s, 0x%04Xu, 0x%04Xu, %du, %du, %du, %s, %du, %du,'
                 % (r["space"], r["ovl"], r["kind"].upper(), r["shape"], r["seg"], r["off"],
                    r["count"], r["stride"], r["max"], flags, r["sa"], r["sb"]))
        c.append('     "%s", "%s"},' % (r["id"], ", ".join(r["readers"])))
    c += ["};", ""]
    return "\n".join(h), "\n".join(c)


def write_text(path, text):
    old = None
    if os.path.exists(path):
        old = open(path, encoding="utf-8", newline="").read()
    if old != text:
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        return True
    return False


def cmd_gen(args):
    pins = read_pins()
    rows = parse_offsets()
    h, c = gen_text(pins, rows)
    ch = write_text(REG_H, h)
    cc = write_text(REG_C, c)
    print("pdos_registry: %d files, %d tables%s" % (sum(1 for p in pins if p["use"] != "der"),
                                                    len(rows), "" if ch or cc else " (unchanged)"))
    return 0


# ---- the image (for goldens and check) --------------------------------------------------------
class Image:
    def __init__(self, dosdata):
        import dosexe
        self.civ = open(os.path.join(dosdata, "CIV.EXE"), "rb").read()
        self.root, rel, self.info = dosexe.exepack_unpack(self.civ)
        self.rel = rel
        self.reloc = set(s * 16 + o for s, o in rel)
        mz = dosexe.parse_mz(self.civ)
        self.ovl = {}
        for h in dosexe.overlays(self.civ, mz["image_end"]):
            self.ovl[h["index"]] = (h, dosexe.load_module(self.civ, h))
        drv = open(os.path.join(dosdata, "MGRAPHIC.EXE"), "rb").read()
        self.drv_h = dosexe.parse_mz(drv)
        self.drv = dosexe.load_module(drv, self.drv_h)

    def space(self, row):
        if row["space"] == "ROOT":
            return self.root
        if row["space"] == "OVL":
            return self.ovl[row["ovl"]][1]
        return self.drv

    def resolve(self, row):
        """(space bytes, start, length, strings) or a RegError naming the reason."""
        data = self.space(row)
        if row["space"] == "ROOT":
            if row["segref"]:
                w = DGROUP + row["seg"]
                if row["seg"] + 2 > DGROUP_EXTENT:
                    raise RegError("segment word beyond the initialised extent")
                if w not in self.reloc:
                    raise RegError("segment word DGROUP:%04X is not relocated" % row["seg"])
                seg = struct.unpack_from("<H", self.root, w)[0]
                start = seg * 16 + row["off"]
            else:
                start = row["seg"] * 16 + row["off"]
        else:
            start = row["off"]
        k = row["kind"]
        strings = []
        if k in ("bytes", "imm8", "imm16"):
            length = row["count"] * row["stride"]
        elif k in ("u16", "ptrs"):
            length = row["count"] * row["stride"]
        else:
            p = start
            for _ in range(row["count"]):
                e = data.find(b"\0", p, min(len(data), p + row["max"] + 1))
                if e < 0:
                    raise RegError("string not terminated within Max")
                strings.append(data[p:e])
                p = e + 1
            length = p - start
        if start + length > len(data):
            raise RegError("range leaves its space")
        if row["space"] == "ROOT":
            if row["segref"] and not (FAR_DATA[0] <= start and start + length <= FAR_DATA[1]):
                raise RegError("range outside the far data segments")
            if start + length > DGROUP + DGROUP_EXTENT:
                raise RegError("range beyond DGROUP's initialised extent")
        if k == "ptrs":
            for i in range(row["count"]):
                q = struct.unpack_from("<H", data, start + row["stride"] * i)[0]
                if q >= DGROUP_EXTENT:
                    raise RegError("pointer %d beyond the initialised extent" % i)
                a = DGROUP + q
                e = self.root.find(b"\0", a, min(DGROUP + DGROUP_EXTENT, a + row["max"] + 1))
                if e < 0:
                    raise RegError("string %d not terminated within Max" % i)
                strings.append(self.root[a:e])
        b = data[start:start + length]
        sh = row["shape"]
        if sh == "LAST_FFFF" and struct.unpack_from("<H", b, length - 2)[0] != 0xFFFF:
            raise RegError("last word is not FFFFh")
        if sh == "RANGE":
            vals = b if k == "bytes" else struct.unpack("<%dH" % row["count"], b)
            if any(not row["sa"] <= v <= row["sb"] for v in vals):
                raise RegError("an element outside %d..%d" % (row["sa"], row["sb"]))
        if sh == "GROUPS0":
            p = 0
            for _ in range(row["sa"]):
                while True:
                    if p >= length:
                        raise RegError("groups run past the table")
                    if b[p] == 0:
                        p += 1
                        break
                    p += row["sb"]
            if p != length:
                raise RegError("groups do not fill the table")
        return data, start, length, strings


# ---- goldens ----------------------------------------------------------------------------------
def s8(v):
    v &= 0xFF
    return v - 256 if v & 0x80 else v


def text_records(data, offset):
    import texts
    stream = texts.text_mode(data, offset)
    fmap = texts.file_offsets(data, offset)
    return [(fmap[s], ln) for s, ln in texts.scan_lines(stream)]


def section_result(data, name, lines):
    """The DOS lookup (texts.lookup) and the text collection of R:1F4D:032D..0388 read-only: None
    when not found or when the name group runs to the end of the file (the DOS loop would not
    end there; the port keeps -1); else (offset, how, probes, records, text)."""
    import texts
    r = texts.lookup(data, name, lines)
    if r["how"] not in ("index", "linear"):
        return None, r
    recs = text_records(data, r["offset"])
    i = 1                                      # recs[0] is the name itself
    while i < len(recs) and recs[i][1].startswith(b"*"):
        i += 1
    if i >= len(recs):
        return None, r
    out = b""
    n = 0
    while i < len(recs) and not recs[i][1].startswith(b"*"):
        out += recs[i][1] + b" "
        n += 1
        i += 1
    if i >= len(recs):
        raise RegError("a text runs to the end of the file")
    return (r["offset"], "index" if r["how"] == "index" else "scan", r["probes"], n, out), r


def golden_lines(dosdata, pins, rows):
    import dosexe
    import fontcv
    import pic
    import shapes
    import texts
    out = []
    img = Image(dosdata)
    pairs = b"".join(struct.pack("<HH", o, s) for s, o in img.rel)
    out.append("exe root %d %s" % (len(img.root), hexsha(img.root)))
    out.append("exe reloc %d %s" % (len(img.rel), hexsha(pairs)))
    i = img.info
    out.append("exe entry %04X:%04X %04X:%04X" % (i["real_cs"], i["real_ip"], i["real_ss"],
                                                   i["real_sp"]))
    for n in sorted(img.ovl):
        h, lm = img.ovl[n]
        out.append("exe overlay %d %d %d %s" % (n, h["base"], len(lm), hexsha(lm)))
    out.append("drv mgraphic %d %s reloc %d" % (len(img.drv), hexsha(img.drv),
                                                 len(img.drv_h["relocations"])))
    files = [p for p in pins if p["use"] == "req"]
    for p in files:
        name = p["name"]
        data = open(os.path.join(dosdata, name), "rb").read()
        kind = file_kind(name)
        if kind in ("PIC", "PAL"):
            r = pic.decode(data)
            m0 = "-"
            if r["palette"] is not None:
                body = r["palette"]
                arr = (body[2:] + bytes(768))[:768]
                m0 = "%d..%d %s" % (body[0], body[1], hexsha(arr))
            px = hexsha(r["pixels"]) if r["width"] | r["height"] else "-"
            e0 = "-"
            if r["e0"] is not None:            # EGRAPHIC's slot 28: one byte an entry, high nibble first
                body = r["e0"]
                e0 = "on"
                if len(body) >= 2:
                    pairs = bytes(v for b in body[2:2 + body[1] - body[0] + 1] for v in (b >> 4, b & 15))
                    e0 = "%d..%d %s" % (body[0], body[1], hexsha(pairs))
            out.append("pic %s %dx%d x%d m0 %s e0 %s px %s" % (
                name, r["width"], r["height"], 1 if r["x1"] else 0, m0, e0, px))
        elif kind == "FONT":
            fonts = fontcv.parse(data)
            out.append("font count %d" % len(fonts))
            for f in fonts:
                k = f["codes"]
                stride = k * f["bytes_per_row"]
                rows_b = b""
                for c in range(f["first"], f["last"] + 1):
                    for rr in range(f["height"] + f["extra_rows"]):
                        a = f["offset"] + rr * stride + (c - f["first"]) * f["bytes_per_row"]
                        hi = data[a] if a < len(data) else 0
                        lo = data[a + 1] if a + 1 < len(data) else 0
                        rows_b += struct.pack("<H", hi << 8 | lo)
                adv = b""
                for c in range(256):
                    v = 0
                    if c < 0x80 and f["first"] <= c <= f["last"]:
                        w = f["fixed"] if f["fixed"] else f["widths"][c - f["first"]]
                        v = s8(w + f["spacing"])
                    adv += struct.pack("<h", v)
                out.append("font %d %d..%d bpr %d fixed %d height %d spacing %d extra %d byte7 %d "
                           "slice %d..%d %s rows %s adv %s line %d" % (
                               f["n"], f["first"], f["last"], f["bytes_per_row"], f["fixed"],
                               f["height"], f["spacing"], f["extra_rows"], f["byte7"], f["start"],
                               f["end"], hexsha(data[f["start"]:f["end"]]), hexsha(rows_b),
                               hexsha(adv), (f["height"] + f["extra_rows"]) & 0xFF))
        elif kind == "LINES":
            recs = texts.scan_lines(texts.text_mode(data, 0))
            if any(len(ln) >= 256 for s, ln in recs):
                raise RegError("%s: a record of 256 bytes or more" % name)
            out.append("lines %s %d %s" % (name, len(recs), hexsha(b"".join(ln + b"\n"
                                                                            for s, ln in recs))))
            for j, (s, ln) in enumerate(recs):
                out.append("line %s %d %d %s" % (name, j, len(ln), hexsha(ln)))
        elif kind == "SECTIONS":
            ps = texts.parse_sections(data)
            linear = [(o, ln) for o, ln in ps["lines"]]
            names = [(o, ln) for o, ln in ps["text_lines"] if ln.startswith(b"*")]
            out.append("sections %s %d" % (name, len(names)))
            for j, (o, nm) in enumerate(names):
                res, _ = section_result(data, nm, linear)
                head = "section %s %d %d %d %s" % (name, j, o, len(nm), hexsha(nm))
                if res is None:
                    out.append(head + " none")
                else:
                    off, how, probes, n, txt = res
                    out.append(head + " found %d %s probes %d records %d text %d %s" % (
                        off, how, probes, n, len(txt), hexsha(txt)))
    for r in rows:
        data, start, length, strings = img.resolve(r)
        line = "table %s %d %s" % (r["id"], length, hexsha(data[start:start + length]))
        if strings:
            line += " strs %d %s" % (len(strings), hexsha(b"".join(s + b"\0" for s in strings)))
        out.append(line)
    out += shapes.golden_lines(dosdata)
    return out


def cmd_goldens(args):
    pins = read_pins()
    rows = parse_offsets()
    lines = golden_lines(args.dosdata, pins, rows)
    head = ["# tests/dos-decoded.txt - the decoded-content goldens of test_dos (extension 7.6; design",
            "# ext-d1-draft-E.md E.13.1 item 6, E.13.2, E.13.7), written by gen/dos/registry.py goldens",
            "# from the independent Python models (dosexe.py, pic.py, fontcv.py, texts.py, shapes.py).",
            "# Hashes, sizes, offsets and counts only.  test_dos writes the same lines from the C store",
            "# to <out>/dos-decoded.txt and compares them line by line."]
    write_text(GOLDENS, "\n".join(head + lines) + "\n")
    print("wrote %s: %d lines" % (GOLDENS, len(lines)))
    return 0


# ---- the listings -----------------------------------------------------------------------------
LST_LINE = re.compile(r"^((?:R:[0-9A-F]{4}|O\d{1,2}|G:0000):[0-9A-F]{4})\s+((?:[0-9a-f]{2} ?)+?)\s{2,}(.*)$")


class Listing:
    def __init__(self, disasm):
        self.insn = {}          # address -> (text, annotation, function start, file)
        self.order = {}         # file -> [addresses]
        self.funcs = {}         # function start -> [addresses]
        for path in sorted(glob.glob(os.path.join(disasm, "*.lst"))):
            fname = os.path.basename(path)
            if fname == "misc.lst":
                continue
            cur = None
            seq = []
            for line in open(path, encoding="utf-8", errors="replace"):
                line = line.rstrip("\n")
                if line.startswith("; ---- function "):
                    cur = line.split()[3]
                    self.funcs[cur] = []
                    continue
                m = LST_LINE.match(line)
                if not m:
                    continue
                parts = re.split(r"\s{2,}", m[3].strip(), maxsplit=1)
                text = parts[0]
                ann = parts[1] if len(parts) > 1 else ""
                self.insn[m[1]] = (text, ann, cur, fname)
                seq.append(m[1])
                if cur is not None:
                    self.funcs[cur].append(m[1])
            self.order[fname] = seq
        if not self.insn:
            raise RegError("no listings in %s (run gen/dos/disasm.py)" % disasm)

    def range(self, a, b):
        """Addresses from a to b inclusive in listing order (same prefix)."""
        f = self.insn[a][3]
        seq = self.order[f]
        i = seq.index(a)
        out = []
        pfx = a.rsplit(":", 1)[0]
        end = int(b, 16)
        while i < len(seq) and seq[i].rsplit(":", 1)[0] == pfx and int(seq[i].rsplit(":", 1)[1], 16) <= end:
            out.append(seq[i])
            i += 1
        return out


NUM = re.compile(r"(?<![\w])(-?\s*0x[0-9a-f]+|-?\s*\d+)(?![\w])")


def mem_operands(text):
    """[(segment override or '', registers, displacement & FFFFh)] of an instruction's operands."""
    out = []
    for m in re.finditer(r"(?:(\w\w):)?\[([^\]]*)\]", text):
        seg = m[1] or ""
        inner = m[2]
        regs = re.findall(r"\b(bx|si|di|bp)\b", inner)
        disp = 0
        for t in re.finditer(r"([+-]?)\s*(0x[0-9a-f]+|\d+)\b", inner):
            v = int(t[2], 0)
            disp += -v if t[1] == "-" else v
        out.append((seg, regs, disp & 0xFFFF))
    return out


def immediates(text):
    """Numbers outside brackets (immediate operands), after the mnemonic."""
    parts = text.split(None, 1)
    if len(parts) < 2:
        return []
    body = re.sub(r"\[[^\]]*\]", "", parts[1])
    if parts[0] in ("lcall", "call", "jmp", "int") or parts[0].startswith("j") or parts[0].startswith("loop"):
        return []
    return [int(x.replace(" ", ""), 0) & 0xFFFF for x in NUM.findall(body)]


WRITE_OPS = {"mov", "add", "sub", "adc", "sbb", "and", "or", "xor", "inc", "dec", "neg", "not",
             "shl", "shr", "sar", "sal", "rol", "ror", "rcl", "rcr", "xchg", "pop", "les", "lds"}


def dest_memory(text):
    """The destination memory operand of a writing instruction, or None."""
    parts = text.split(None, 1)
    if len(parts) < 2 or parts[0] not in WRITE_OPS or parts[0] in ("les", "lds"):
        return None
    first = parts[1].split(",")[0]
    if "[" not in first:
        return None
    ops = mem_operands(first)
    return ops[0] if ops else None


def references(lst, addr, row, lo, hi, segword):
    """Does the instruction at addr reference [lo, hi) (DGROUP or space offsets) or the segment word?"""
    text = lst.insn[addr][0]
    for seg, regs, disp in mem_operands(text):
        if "bp" in regs:
            continue
        if segword is not None and seg == "" and disp == segword:
            return True
        if lo <= disp < hi:
            return True
    return any(lo <= v < hi for v in immediates(text))


def row_window(row, start, length):
    """The operand values that address the table: (lo, hi, segment word or None)."""
    if row["space"] == "ROOT":
        if row["segref"]:
            return row["off"], row["off"] + length, row["seg"]
        if start >= DGROUP:
            return start - DGROUP, start - DGROUP + length, None
        return row["off"], row["off"] + length, None
    if row["space"] == "DRV":
        return start - DRV_DATA, start - DRV_DATA + length, None
    return start, start + length, None


def check_row(img, lst, row, log):
    ok = True
    try:
        data, start, length, strings = img.resolve(row)
    except RegError as e:
        log("FAIL %s: %s" % (row["id"], e))
        return False
    log("ok   %s: %s, %d bytes at %s %05X%s" % (row["id"], row["kind"], length, row["space"], start,
                                               ", %d strings" % len(strings) if strings else ""))
    lo, hi, segword = row_window(row, start, length)
    for rd in row["readers"]:
        if ".." in rd:
            a, b = rd.split("..")
            b = a.rsplit(":", 1)[0] + ":" + b
            if a not in lst.insn:
                log("FAIL %s: reader %s not in the listings" % (row["id"], a))
                ok = False
                continue
            hit = [x for x in lst.range(a, b.rsplit(":", 1)[1]) if references(lst, x, row, lo, hi, segword)]
        else:
            if rd not in lst.insn:
                log("FAIL %s: reader %s not in the listings" % (row["id"], rd))
                ok = False
                continue
            hit = [rd] if references(lst, rd, row, lo, hi, segword) else []
            if not hit:
                fn = lst.insn[rd][2]
                hit = [x for x in lst.funcs.get(fn, []) if references(lst, x, row, lo, hi, segword)]
        if hit:
            log("ok   %s: reader %s references it (%s: %s)" % (row["id"], rd, hit[0], lst.insn[hit[0]][0]))
        else:
            log("FAIL %s: reader %s does not reference %04X..%04X" % (row["id"], rd, lo, hi - 1))
            ok = False
    # writer scan
    found = []
    for addr, (text, ann, fn, fname) in lst.insn.items():
        d = dest_memory(text)
        if d is None:
            continue
        seg, regs, disp = d
        if "bp" in regs:
            continue
        if row["space"] == "DRV":
            if fname == "mgraphic.lst" and lo <= disp < hi:
                found.append(addr)
        elif row["space"] == "ROOT" and not row["segref"]:
            if fname != "mgraphic.lst" and seg == "" and lo <= disp < hi:
                found.append(addr)
        elif row["segref"]:
            if fname != "mgraphic.lst" and seg == "es" and lo <= disp < hi:
                # best effort: an es: write in a function that loads the segment word
                if any(re.search(r"mov es, word ptr \[0x%x\]" % segword, lst.insn[x][0])
                       for x in lst.funcs.get(fn, [])):
                    found.append(addr)
    if found:
        log("%s %s: writer candidates %s" % ("ok  " if row["written"] else "FAIL", row["id"],
                                              ", ".join("%s (%s)" % (a, lst.insn[a][0]) for a in found)))
        if not row["written"]:
            ok = False
    else:
        log("%s %s: no writer found%s" % ("ok  " if not row["written"] else "FAIL", row["id"],
                                          " (es: writes after a load of the segment word)" if row["segref"] else ""))
        if row["written"]:
            ok = False
    return ok


# ---- the cut table of pdos_shapes.c ----------------------------------------------------------
CUT_ROW = re.compile(r"^\s*\{(PDOS_SH_\w+), (PDOS_SRC_\w+|PDOS_SH_\w+), (PDOS_CUT_\w+), ([^}]*)\},")
CUT_FIELDS = ("first", "step", "rstep", "count", "per_row", "x0", "y0", "cx", "ry", "w", "h",
              "o5_from", "o5_to", "disp")


def parse_cuts(path=SHAPES_C, name="g_cuts"):
    """The rows of the cut table `name` (g_cuts, the 256-colour path; g_cuts_ega, the EGA path's terrain rows,
    OPT-GFX-EGA-04) and the PDOS_UNIT_* defines."""
    text = open(path, encoding="utf-8").read()
    m = re.search(r"static const PdosCut %s\[\] = \{\n(.*?)\n\};" % name, text, re.S)
    if not m:
        raise RegError("pdos_shapes.c: no 'static const PdosCut %s[]' array" % name)
    rows = []
    for line in m[1].split("\n"):
        if not line.strip() or line.strip().startswith("/*"):
            continue
        r = CUT_ROW.match(line)
        if not r:
            raise RegError("pdos_shapes.c: cut table line not one row: %r" % line.strip())
        nums = [int(x.strip().rstrip("u"), 0) for x in r[4].split(",")]
        if len(nums) != len(CUT_FIELDS):
            raise RegError("pdos_shapes.c: %d fields in %r" % (len(nums), line.strip()))
        row = dict(zip(CUT_FIELDS, nums))
        row.update({"family": r[1], "source": r[2], "kind": r[3], "text": line.strip()})
        rows.append(row)
    defs = dict((k, int(v, 0)) for k, v in re.findall(r"#define (PDOS_UNIT_\w+) (0x[0-9A-Fa-f]+|\d+)u?", text))
    return rows, defs


def literals(lst, addrs):
    vals = set()
    for a in addrs:
        t = lst.insn[a][0]
        if t == "sub ax, ax":
            vals.add(0)
        if t in ("inc ax", "inc dx"):
            vals.add(1)
        vals.update(immediates(t))
        if t.startswith("lea "):
            vals.update(d for s, r, d in mem_operands(t))
    return vals


def stores(lst, addrs):
    out = []
    for a in addrs:
        t = lst.insn[a][0]
        if t.startswith("mov word ptr [") and t.endswith("], ax"):
            out.append(mem_operands(t)[0][2])
    return out


def check_cuts(lst, log):
    ok = True
    rows, defs = parse_cuts()
    rows += parse_cuts(name="g_cuts_ega")[0]
    fn = "O5:1455"
    if fn not in lst.funcs:
        log("FAIL cut table: no function O5:1455 in ovl05.lst")
        return False
    body = set(lst.funcs[fn])
    for r in rows:
        tag = "cut %s %s first %d" % (r["family"], r["kind"], r["first"])
        if r["kind"] == "PDOS_CUT_WHOLE":
            a, b = "R:01A8:%04X" % r["o5_from"], "%04X" % r["o5_to"]
            if a not in lst.insn:
                log("FAIL %s: %s not in root.lst" % (tag, a))
                ok = False
                continue
            rng = lst.range(a, b)
            call = any("R:1FA1:044C" in lst.insn[x][1] for x in rng)
            st = any(re.search(r"mov word ptr \[0x%x\], ax" % r["disp"], lst.insn[x][0]) for x in rng)
            good = call and st
            log("%s %s: %s..%s loads TORCH.PIC (R:1FA1:044C %s) and stores [%04X] (%s)" % (
                "ok  " if good else "FAIL", tag, a, b, call, r["disp"], st))
            ok &= good
            continue
        a, b = "O5:%04X" % r["o5_from"], "%04X" % r["o5_to"]
        if a not in lst.insn or ("O5:" + b) not in lst.insn:
            log("FAIL %s: range %s..%s not in ovl05.lst" % (tag, a, b))
            ok = False
            continue
        rng = lst.range(a, b)
        if not set(rng) <= body:
            log("FAIL %s: range %s..%s leaves O5:1455" % (tag, a, b))
            ok = False
            continue
        st = stores(lst, rng)
        if r["kind"] == "PDOS_CUT_COPY":
            good = r["disp"] in st and any(
                re.search(r"mov ax, word ptr \[0x6e92\]", lst.insn[x][0]) for x in rng)
            log("%s %s: %s..%s loads [6E92] and stores [%04X]" % ("ok  " if good else "FAIL", tag, a,
                                                                   b, r["disp"]))
            ok &= good
            continue
        if r["kind"] == "PDOS_CUT_COPY_PREV":
            loads = [mem_operands(lst.insn[x][0])[0][2] for x in rng
                     if lst.insn[x][0].startswith("mov ax, word ptr [")]
            good = r["disp"] in st and ((r["disp"] - 2) & 0xFFFF) in loads
            log("%s %s: %s..%s copies the previous handle into [%04X + 2i]" % (
                "ok  " if good else "FAIL", tag, a, b, r["disp"]))
            ok &= good
            continue
        call = any("R:0000:077D" in lst.insn[x][1] for x in rng)
        lits = literals(lst, rng)
        need = {"w": r["w"], "h": r["h"]}
        cols = min(r["count"], r["per_row"])
        nrows = (r["count"] + r["per_row"] - 1) // r["per_row"]
        if nrows == 1 and r["y0"]:
            need["y0"] = r["y0"]
        if cols == 1 and r["x0"]:
            need["x0"] = r["x0"]
        if cols > 1 and r["x0"] and r["first"] == 0:
            need["x0"] = r["x0"]
        missing = [k for k, v in need.items() if v not in lits]
        good = call and r["disp"] in st and not missing
        log("%s %s: %s..%s G#2 %s, store [%04X] %s, literals %s%s" % (
            "ok  " if good else "FAIL", tag, a, b, call, r["disp"], r["disp"] in st,
            " ".join("%s=%d" % kv for kv in need.items()),
            " missing " + ",".join(missing) if missing else ""))
        ok &= good
    # the unit recolouring constants and the DGROUP:1A3E test
    rng = lst.range("O5:1A14", "1ADB")
    lits = literals(lst, rng)
    for k in ("PDOS_UNIT_SRC_Y", "PDOS_UNIT_DST_Y", "PDOS_UNIT_ROWS", "PDOS_UNIT_W"):
        if k not in defs:
            log("FAIL recolour: pdos_shapes.c lacks #define %s" % k)
            ok = False
            continue
        good = defs[k] in lits
        log("%s recolour: %s %d in O5:1A14..1ADB" % ("ok  " if good else "FAIL", k, defs[k]))
        ok &= good
    pushes = [lst.insn[x][0] for x in rng]
    for old, new in ((15, 11), (7, 3)):
        good = ("cmp word ptr [bx + 0x1946], %s" % (hex(old) if old > 9 else old)) in pushes and new in lits
        log("%s recolour: main %d -> %d -> %d" % ("ok  " if good else "FAIL", old, old, new))
        ok &= good
    for k in ("PDOS_UNIT_MAIN_KEY", "PDOS_UNIT_SECOND_KEY"):
        good = k in defs and defs[k] in lits
        log("%s recolour: %s %s in O5:1A14..1ADB" % ("ok  " if good else "FAIL", k, defs.get(k)))
        ok &= good
    good = lst.insn.get("O5:152B", ("",))[0] == "cmp word ptr [0x1a3e], 0"
    log("%s terrain: O5:152B tests DGROUP:1A3E (taken as 0)" % ("ok  " if good else "FAIL"))
    ok &= good
    return ok


# ---- the include rule -----------------------------------------------------------------------------
def check_includes(log):
    ok = True
    files = sorted(glob.glob(os.path.join(PORT, "present", "dos", "pdos_*.[ch]")))
    if not files:
        log("FAIL include rule: no present/dos/pdos_* files")
        return False
    for path in files:
        bad = []
        for n, line in enumerate(open(path, encoding="utf-8"), 1):
            m = re.match(r"\s*#\s*include\s+(\S+)", line)
            base = os.path.basename(path)
            profile = base == "pdos_profile.c" and m and m[1] in ALLOWED_PROFILE_INCLUDES
            observer = base in OBSERVER_FILES and m and m[1] in ALLOWED_OBSERVER_INCLUDES
            assets = base == "pdos_assets.c" and m and m[1] in ALLOWED_ASSETS_INCLUDES
            built = base in ("pdos_assets.c", "pdos_p98st.c") and m and m[1] == '"pbuilt.h"'   # the build's editions
            compose = base == "pdos_compose.c" and m and m[1] in ALLOWED_COMPOSE_INCLUDES   # PERF-68
            if m and m[1] not in ALLOWED_INCLUDES and not re.fullmatch(r'"pdos_\w+\.h"', m[1]) and \
                    not profile and not observer and not assets and not compose and \
                    not built:
                bad.append("%d %s" % (n, m[1]))
            if re.match(r"\s*#\s*if.*CIV_CHECKED", line):
                bad.append("%d CIV_CHECKED" % n)
        log("%s include rule %s%s" % ("ok  " if not bad else "FAIL", os.path.basename(path),
                                       ": " + "; ".join(bad) if bad else ""))
        ok &= not bad
    return ok


# extension BS3 (docs/verify/BRIEF-bs.md D11): the Birth synchronisation (present/bs) reads the DOS Birth
# through one narrow accessor header; no other present/dos header is included there
BS_DOS_INCLUDE = '"dos/pdos_bsync.h"'


def check_bs_includes(log):
    ok = True
    for path in sorted(glob.glob(os.path.join(PORT, "present", "bs", "*.[ch]"))):
        bad = []
        for n, line in enumerate(open(path, encoding="utf-8"), 1):
            m = re.match(r"\s*#\s*include\s+(\S+)", line)
            if m and re.match(r'"(\.\./)*(present/)?dos/', m[1]) and m[1] != BS_DOS_INCLUDE:
                bad.append("%d %s" % (n, m[1]))
        log("%s include rule %s%s" % ("ok  " if not bad else "FAIL", "bs/" + os.path.basename(path),
                                       ": " + "; ".join(bad) if bad else ""))
        ok &= not bad
    return ok


# ---- check ------------------------------------------------------------------------------------
def cmd_check(args):
    fails = []
    out = []

    def log(s):
        out.append(s)
        print(s)
        if s.startswith("FAIL"):
            fails.append(s)

    try:
        pins = read_pins()
        rows = parse_offsets()
    except RegError as e:
        print("FAIL %s" % e)
        print("REGISTRY_FAIL")
        return 1
    hashes = read_hashes()
    for p in pins:
        if p["use"] == "der":
            continue
        path = os.path.join(args.dosdata, p["name"])
        if not os.path.exists(path):
            log("FAIL pin %s: not in %s" % (p["name"], args.dosdata))
            continue
        data = open(path, "rb").read()
        good = (len(data) == p["size"] and hexsha(data) == p["sha"] and
                hashes.get(p["name"]) == p["sha"])
        if not good:
            log("FAIL pin %s: size/hash differs from build/dosdata or dos-hashes.txt" % p["name"])
    req = [p for p in pins if p["use"] == "req"]
    want = required_names(hashes)
    if [p["name"] for p in req] != want:
        log("FAIL pins: the required list differs from the design's set (E.4.1)")
    log("%s pins: %d req (%d bytes), %d opt, %d snd, sizes and hashes" % (
        "ok  " if not fails else "FAIL", len(req), sum(p["size"] for p in req),
        sum(1 for p in pins if p["use"] == "opt"), sum(1 for p in pins if p["use"] == "snd")))
    lm, pairs, _ = derived(args.dosdata)
    der = {p["name"]: p for p in pins if p["use"] == "der"}
    good = (der["CIV.EXE#root"]["sha"] == hexsha(lm) and der["CIV.EXE#root"]["size"] == len(lm) and
            der["CIV.EXE#reloc"]["sha"] == hexsha(pairs) and der["CIV.EXE#reloc"]["size"] == len(pairs))
    log("%s derived pins against CIV_UNP.EXE (%d, %d bytes)" % ("ok  " if good else "FAIL", len(lm),
                                                                len(pairs)))
    loc = open(LOCATE_H, encoding="utf-8").read()
    m1 = re.search(r'#define CIV64_DOS_EXE_SHA256 "([0-9a-f]{64})"', loc)
    m2 = re.search(r"#define CIV64_DOS_EXE_SIZE (\d+)u", loc)
    civ = [p for p in pins if p["name"] == "CIV.EXE"][0]
    good = m1 and m2 and m1[1] == civ["sha"] and int(m2[1]) == civ["size"]
    log("%s CIV64_DOS_EXE_SHA256/SIZE of civ64_locate.h equal the CIV.EXE pin" % ("ok  " if good else "FAIL"))
    h, c = gen_text(pins, rows)
    good = (os.path.exists(REG_H) and open(REG_H, encoding="utf-8", newline="").read() == h and
            os.path.exists(REG_C) and open(REG_C, encoding="utf-8", newline="").read() == c)
    log("%s generated pdos_registry.h/.c are current" % ("ok  " if good else "FAIL"))
    img = Image(args.dosdata)
    try:
        lst = Listing(args.disasm)
    except RegError as e:
        log("FAIL %s" % e)
        lst = None
    if lst is not None:
        for r in rows:
            if not check_row(img, lst, r, log):
                pass
        try:
            check_cuts(lst, log)
        except RegError as e:
            log("FAIL %s" % e)
    check_includes(log)
    check_bs_includes(log)                 # extension BS3
    if os.path.exists(GOLDENS):
        try:
            gl = golden_lines(args.dosdata, pins, rows)
            have = [x for x in open(GOLDENS, encoding="ascii").read().split("\n")
                    if x and not x.startswith("#")]
            good = have == gl
            log("%s tests/dos-decoded.txt equals the Python models' output (%d lines)" % (
                "ok  " if good else "FAIL", len(gl)))
        except RegError as e:
            log("FAIL goldens: %s" % e)
    else:
        log("FAIL tests/dos-decoded.txt is missing (registry.py goldens)")
    print("%d failures" % len(fails))
    print("REGISTRY_OK" if not fails else "REGISTRY_FAIL")
    return 0 if not fails else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("pins", "goldens", "check"):
        p = sub.add_parser(name)
        p.add_argument("--dosdata", default=DOSDATA)
        p.add_argument("--disasm", default=DISASM)
    sub.add_parser("gen")
    args = ap.parse_args(argv)
    try:
        return {"pins": cmd_pins, "gen": cmd_gen, "goldens": cmd_goldens,
                "check": cmd_check}[args.cmd](args)
    except RegError as e:
        print("registry.py: %s" % e)
        return 1


if __name__ == "__main__":
    sys.exit(main())
