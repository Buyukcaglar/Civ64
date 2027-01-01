"""gamedata.py - packs the game files civ64 reads into GameData/Civ-{Platform}.zip (the user's
request of 2026-10-29: the game data ship as ZIP files next to civ64.exe, read in memory and never
extracted, each holding only the files civ64 actually needs).

  python -B gen/gamedata.py --out <GameData dir> [--windows DIR] [--dos DIR] [--amiga DIR]
                            [--atarist DIR] [--pc98 DIR] [--snes DIR] [--music DIR] [--mt32 DIR]
  python -B gen/gamedata.py --list [--windows DIR] [--dos DIR] [--amiga DIR] [--atarist DIR]
                            [--pc98 DIR] [--snes DIR] [--music DIR] [--mt32 DIR]

  --windows  a Civilization for Windows folder (the pinned civ.exe)    -> Civ-Windows.zip
  --dos      a Civilization for DOS 475.05 folder (the pinned CIV.EXE) -> Civ-DOS.zip
  --amiga    an extracted Amiga data folder (the folder holding game)  -> Civ-Amiga.zip
  --atarist  an extracted Atari ST folder (the folder holding GAME.PRG) -> Civ-AtariST.zip
  --pc98     a PC-98 folder holding YSOUND.CVL and the pictures, or the edition's FDI disk images
             (read, never extracted: the files are taken from the images' FAT12 root folders)
                                                                      -> Civ-PC98.zip
  --snes     a folder holding the SNES cartridge image (a .sfc or .smc file of any name; a copier
             header is dropped)                                       -> Civ-SNES.zip
  --music    a folder of custom WAV files (the 24 sound names)        -> CustomMusicSfx.zip
  --mt32     a folder holding the Roland MT-32 ROMs (any names, any depth: found by content)
                                                                      -> MT32-ROMs.zip
  --list     prints the files each ZIP gets (or, without any folder, the names required) and
             writes nothing

Every source is checked before anything is written; any missing, ambiguous or different file stops
the run with exit code 1 and one line per problem, and no ZIP is written.  Sources are only read;
--out may not lie in a source folder.  Each ZIP is written as <name>.tmp beside the target, read
back (CRC-32 and bytes), then renamed into place.

Layout (the C readers' contract): the files at the ZIP's root, each under its path relative to the
source folder with '/' separators (Amiga fonts/civ/1 .. fonts/civ/9) and the source's own name
case; the anchor that the readers look for (Windows civ.exe, DOS CIV.EXE, Amiga game, Atari ST
GAME.PRG, PC-98 YSOUND.CVL, ASCII case ignored) is always one of the files.  Civ-PC98.zip holds the
PC-98 game's pinned YSOUND.CVL (present/dos/pdos_audio.h PDOS_AUDIO_PC98_*; the PC-98 audio source,
OPT-AUDIO-PC98-04) and its pinned pictures and sprite files (tests/pc98-files.txt; the PC-98 graphics,
OPT-GFX-PC98-02).  Civ-SNES.zip holds the pinned USA cartridge
image (present/psnes_audio.h PSNES_AUDIO_ROM_*) as civilization.sfc, without a copier header; civ64 reads
its sound bank so far (the SNES audio source, OPT-AUDIO-SNES-04).  MT32-ROMs.zip (the user's direction of
2026-10-29) holds exactly MT32_CONTROL.ROM and MT32_PCM.ROM, the pinned MT-32 control ROM 1.07 and PCM
ROM of MT32_ROMS below, whatever they are called in the source folder.  Entries are ZIP_DEFLATED (level 9),
without ZIP64, directory entries, comment or data descriptor, and within res/zip.h's limits and name
rules (no two names equal ignoring ASCII case).  Output is deterministic: entries sorted by name
(ASCII case ignored, then exact), every entry dated 1980-01-01 00:00:00 (the ZIP epoch, independent
of the source files' times), MS-DOS host with no attributes; for the same inputs and the same Python
and zlib the bytes are identical (the entries' data and CRC-32 always are).

No original file is written to the repository: run this with --out outside the repository (the ZIPs
hold the user's own copy of the games, and of the Roland ROMs, and are not redistributed).
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
DOS_PINS = os.path.join(PORT, "tests", "dos-files.txt")
AMIGA_REGISTRY = os.path.join(PORT, "present", "pamiga_registry.h")
AMIGA_TUNES = os.path.join(PORT, "present", "pamiga_tunes.h")
ATARI_REGISTRY = os.path.join(PORT, "present", "patari_registry.h")
PDOS_AUDIO = os.path.join(PORT, "present", "dos", "pdos_audio.h")
PC98_PINS = os.path.join(PORT, "tests", "pc98-files.txt")

# res/zip.h: what the reader accepts
ZIP_MAX_ENTRIES = 4096
ZIP_MAX_NAME = 255
ZIP_MAX_ENTRY_SIZE = 64 * 1024 * 1024
ZIP_MAX_TOTAL_SIZE = 512 * 1024 * 1024
ZIP_DATE = (1980, 1, 1, 0, 0, 0)

# res/amiga_resource.h AMIGA_RESOURCE_MAX: the Amiga and Atari ST read callbacks refuse larger files
AMIGA_RESOURCE_MAX = 16 * 1024 * 1024

# platform/w16/sha256.h:26-27 CIV_EXE_SIZE, CIV_EXE_SHA256 (checked by civ64_open_data,
# win64/civ64_start.c:318-332)
WINDOWS_EXE_SIZE = 832512
WINDOWS_EXE_SHA256 = "a66ec64020f10adb81613964f3d08a11ea278b6a5a060c8e49d1ea1fd3ba1788"
# win64/civ64_locate.h CIV64_DOS_EXE_SIZE, CIV64_DOS_EXE_SHA256 (also tests/dos-files.txt's CIV.EXE)
DOS_EXE_SIZE = 305030
DOS_EXE_SHA256 = "22de2748e3089793644c7e501e2a95b553010ddec34a7ff42f4395cf779c9c2a"

# The Roland MT-32 ROMs for the audio source dos-mt32 (the user's direction of 2026-10-29: the ROMs of
# C:\civ64-work\roland go to GameData\MT32-ROMs.zip and are used from there).  The game's
# RSOUND.CVL (12-03-91) is for the MT-32 itself, so the MT-32's own ROMs: the control ROM 1.07 (the
# last 1.x firmware) and the MT-32 PCM ROM, as the folder's mt32-v107 pair (also mt32_ctrl_1_07.rom and
# mt32_pcm.rom there).  The name in the ZIP, the size and the SHA-256.
MT32_ROMS = [
    ("MT32_CONTROL.ROM", 65536, "a73a06c23ed38370e58a11fb1b86f7ea4c547061a60d7aa62bae446235fd2dff"),
    ("MT32_PCM.ROM", 524288, "d9164063f293410cf33f2f64cdcea6893b44723fe41938e07ec9aef58b406238"),
]

# The sounds the Windows game plays: GetSoundEffectFileName 1150:019E (core/seg041_1140.c:130..),
# the only name source of sndPlaySound (PlayWaveFileAsync 1150:00BE; platform/w16/user_misc.c:429
# plays the data directory's file).  23 of host_win32.c's 24 g_alt_names: no sound id names
# s_nuke.wav (the switch has no case 0xA9 and civ.exe holds no "s_nuke" string), so it is never
# played and not packed; "LOSE2.wav " (1150:0221) resolves to lose2.wav (DESIGN.md Q17).
WINDOWS_WAVS = [
    "airnuke.wav", "alex.wav", "cannon.wav", "ceas.wav", "eliz.wav", "fred.wav", "gand.wav",
    "geng.wav", "hama.wav", "linc.wav", "lose2.wav", "mao.wav", "mont.wav", "napo.wav",
    "opening.wav", "rams.wav", "shak.wav", "stal.wav", "s_beep.wav", "s_land.wav",
    "they_die.wav", "we_die.wav", "wintune.wav",
]

# The Windows game's files that civ64 reads:
#   civ.exe       civ64_open_data (win64/civ64_start.c:305): loaded and pinned; the anchor
#   civdata0..4   WinMain 1008:013A..016A OpenResFile (core/seg002_1008_s.c:187-207), and the
#                 Windows Birth store pbs_assets_open (present/bs/pbs_assets.c:509, host_data_read)
#   civfonts.fon  WinMain 1008:011B AddFontResource (core/seg002_1008_s.c:173;
#                 platform/w16/gdi_font.c:273 reads it from the virtual drive)
#   the WAVs      above
# Not packed: civhelp.hlp (only named to WinHelp, 1008:0373 and 1048:0539; w16_WinHelp,
# platform/w16/user_misc.c:462, logs the call and never opens the file); civ.prf, famehall.civ and
# *.SAV (written by the game: the player's data); D<id>.16c (ReadConvertedPictureFile 10B8:0AA8 and
# ConvertArtworkFor16ColorDisplay 10B8:0000 act on a 16-colour display only, which civ64 never has);
# read.me, INSTALL.LOG, setup.exe, setup.inf (never opened).
WINDOWS_FILES = ["civ.exe", "civdata0.rsc", "civdata1.rsc", "civdata2.rsc", "civdata3.rsc",
                 "civdata4.rsc", "civfonts.fon"] + WINDOWS_WAVS

# The Atari ST reader patari_assets_open (present/patari_assets.c:43-89) reads, in this order and
# only while it opens (the read callback is not kept): game.prg (line 45: the program, its edition
# checked at line 48; the anchor), every atari_images entry of present/patari_registry.h (lines
# 76-77; taken from the registry at run time) and the 11 texts of text_names (line 23, read at
# line 86).  desktop.inf, install.prg and fame.dta are never read.
ATARI_PROGRAM = "game.prg"
ATARI_TEXTS = ["blurb0.txt", "blurb1.txt", "blurb2.txt", "blurb3.txt", "blurb4.txt", "credits.txt",
               "error.txt", "help.txt", "king.txt", "produce.txt", "story.txt"]

PLATFORMS = ["windows", "dos", "amiga", "atarist", "pc98", "snes", "music", "mt32"]
ZIP_NAMES = {"windows": "Civ-Windows.zip", "dos": "Civ-DOS.zip", "amiga": "Civ-Amiga.zip",
             "atarist": "Civ-AtariST.zip", "pc98": "Civ-PC98.zip", "snes": "Civ-SNES.zip",
             "music": "CustomMusicSfx.zip", "mt32": "MT32-ROMs.zip"}
TITLES = {"windows": "Civilization for Windows", "dos": "Civilization for DOS 475.05",
          "amiga": "the Amiga edition", "atarist": "the Atari ST edition", "pc98": "the PC-98 edition",
          "snes": "the SNES edition", "music": "the alternative music and sound effects",
          "mt32": "the Roland MT-32 ROMs"}
# Civ-SNES.zip's one entry: the cartridge image, whatever the source calls it
SNES_IMAGE = "civilization.sfc"
SNES_COPIER_HEADER = 512

DEVICES = {"CON", "PRN", "AUX", "NUL"} | {"COM%d" % i for i in range(1, 10)} | \
          {"LPT%d" % i for i in range(1, 10)}
_FOLD = str.maketrans("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz")


class Problem(Exception):
    pass


def fold(name):
    """ASCII case folding, as the C readers compare names."""
    return name.translate(_FOLD)


# ---- the required names ------------------------------------------------------------------------

def read_dos_pins():
    """tests/dos-files.txt (gen/dos/registry.py): the "req" rows, each {name, size, sha}.  These are
    the files pdos_assets_open reads and hashes (present/dos/pdos_assets.c:458-461 read_pinned, once,
    before the emulation starts; nothing is read afterwards, line 14) and that civ64_locate's
    dos_files_ok (win64/civ64_locate.c:250) requires next to CIV.EXE.  Then the "snd" rows, the
    sound drivers the DOS audio player reads (present/dos/pdos_audio.c; OPT-AUDIO-IBM-01).  Not
    packed: "opt" CIV_UNP.EXE, read only when CIV.EXE is missing (pdos_assets.c:462-463), which
    cannot happen since CIV.EXE is the required anchor; "der" rows are derived hashes, not files."""
    if not os.path.isfile(DOS_PINS):
        raise Problem("the DOS pins %s are missing" % DOS_PINS)
    rows = []
    for n, line in enumerate(open(DOS_PINS, encoding="ascii"), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        f = line.split()
        if len(f) != 4 or not re.fullmatch(r"[0-9a-f]{64}", f[0]) or not f[1].isdigit() or \
                f[2] not in ("req", "opt", "snd", "der"):
            raise Problem("%s line %d is not '<sha256> <size> <use> <NAME>'" % (DOS_PINS, n))
        if f[2] in ("req", "snd"):
            rows.append({"name": f[3], "size": int(f[1]), "sha": f[0]})
    exe = [r for r in rows if fold(r["name"]) == "civ.exe"]
    if len(rows) == 0 or len(exe) != 1 or exe[0]["size"] != DOS_EXE_SIZE or exe[0]["sha"] != DOS_EXE_SHA256:
        raise Problem("%s does not pin CIV.EXE as win64/civ64_locate.h does" % DOS_PINS)
    return rows


def registry_rows(path, start, pattern):
    """The rows of the generated C table that begins with the line `start` and ends with '};'."""
    if not os.path.isfile(path):
        raise Problem("the registry %s is missing" % path)
    lines = open(path, encoding="ascii").read().splitlines()
    try:
        first = lines.index(start) + 1
    except ValueError:
        raise Problem("%s has no line %r" % (path, start))
    rows = []
    for line in lines[first:]:
        if line.strip() == "};":
            break
        m = re.fullmatch(pattern, line)
        if m is None:
            raise Problem("%s: unexpected registry line %r" % (path, line))
        rows.append(m.groups())
    else:
        raise Problem("%s: the table %r has no end" % (path, start))
    if not rows:
        raise Problem("%s: the table %r is empty" % (path, start))
    return rows


def amiga_rows():
    """present/pamiga_registry.h (gen/amiga/registry.py): pamiga_assets_open reads every entry, in
    table order, only while it opens (present/pamiga_assets.c:62-70; the read callback is not kept),
    and refuses an unpacked size other than the entry's (line 79).  game is the PAMIGA_PROGRAM entry
    (the anchor), fonts/civ/1..9 the fonts.  Each (name, unpacked size)."""
    rows = registry_rows(AMIGA_REGISTRY, "static const PamigaResourceSpec pamiga_registry[] = {",
                         r'\s*\{"([a-z0-9_./]+)", (\d+)u, (\d+)u, (\d+)u, (PAMIGA_[A-Z]+)\},\s*')
    if not any(r[0] == "game" and r[4] == "PAMIGA_PROGRAM" for r in rows):
        raise Problem("%s has no PAMIGA_PROGRAM entry game" % AMIGA_REGISTRY)
    # OPT-AUDIO-AMIGA-05 (docs/amiga-audio-record.md 5): the sound source's MED modules, read by
    # present/pamiga_audio.c (only the audio checks them: the graphics' store reads the registry's)
    tunes = registry_rows(AMIGA_TUNES, "static const PamigaTuneFile pamiga_tune_files[] = {",
                          r'\s*\{"([a-z0-9_.]+)", (\d+)u\},\s*')
    return [(r[0], int(r[1])) for r in rows] + [(r[0], int(r[1])) for r in tunes]


def atari_names():
    images = registry_rows(ATARI_REGISTRY, "static const AtariImageSpec atari_images[] = {",
                           r'\s*\{"([a-z0-9_.]+)", (\d+)u, (\d+)u, (\d+)u\},\s*')
    return [ATARI_PROGRAM] + [r[0] for r in images] + ATARI_TEXTS


def pc98_pin():
    """present/dos/pdos_audio.h's PDOS_AUDIO_PC98_FILE, _SIZE and _SHA256: the PC-98 game's YSOUND.CVL,
    which pdos_audio_open_pc98 checks (present/dos/pdos_audio.c)."""
    if not os.path.isfile(PDOS_AUDIO):
        raise Problem("the PC-98 pin %s is missing" % PDOS_AUDIO)
    text = open(PDOS_AUDIO, encoding="ascii").read()
    name = re.search(r'#define PDOS_AUDIO_PC98_FILE "([A-Z0-9.]+)"', text)
    size = re.search(r'#define PDOS_AUDIO_PC98_SIZE (\d+)u', text)
    sha = re.search(r'#define PDOS_AUDIO_PC98_SHA256 "([0-9a-f]{64})"', text)
    if not (name and size and sha):
        raise Problem("%s does not define PDOS_AUDIO_PC98_FILE, _SIZE and _SHA256" % PDOS_AUDIO)
    return name.group(1), int(size.group(1)), sha.group(1)


def snes_pin():
    """present/psnes_audio.h's PSNES_AUDIO_ROM_SIZE and _SHA256: the SNES cartridge image that
    psnes_audio_pinned accepts (present/psnes_audio.c)."""
    path = os.path.join(PORT, "present", "psnes_audio.h")
    with open(path, encoding="utf-8") as f:
        text = f.read()
    size = re.search(r'#define PSNES_AUDIO_ROM_SIZE (\d+)u', text)
    sha = re.search(r'#define PSNES_AUDIO_ROM_SHA256 "([0-9a-f]{64})"', text)
    if not (size and sha):
        raise Problem("%s does not define PSNES_AUDIO_ROM_SIZE and _SHA256" % path)
    return int(size.group(1)), sha.group(1)


def collect_snes(root, problems, where):
    """Civ-SNES.zip's entry: the first .sfc or .smc file in name order that is the pinned image (with a
    copier header, after it), as SNES_IMAGE."""
    size, sha = snes_pin()
    index = index_folder(root)
    files = sorted((rel for rels in index.values() for rel in rels), key=lambda r: (fold(r), r))
    for rel in files:
        if not (fold(rel).endswith(".sfc") or fold(rel).endswith(".smc")):
            continue
        try:
            data = read_file(root, rel)
        except OSError as e:
            problems.append("%s: %s cannot be read (%s)" % (where, rel, e.strerror or e))
            continue
        if len(data) == size + SNES_COPIER_HEADER:
            data = data[SNES_COPIER_HEADER:]
        if len(data) == size and hashlib.sha256(data).hexdigest() == sha:
            return [(SNES_IMAGE, data)], [r for r in files if r != rel]
    problems.append("%s: no .sfc or .smc file is the pinned SNES cartridge image (%d bytes, SHA-256 %s...)" %
                    (where, size, sha[:16]))
    return [], []


def fdi_root_file(image, name):
    """The file `name` (8.3, ASCII case ignored) of a PC-98 FDI image's FAT12 root folder, or None: the
    FDI header (32 bytes: header size at 8, image size at 12), then the boot sector's BIOS parameter
    block (bytes 11..23), the FAT, the root folder and the cluster chain."""
    if len(image) < 32:
        return None
    hsize, fsize = le32(image, 8), le32(image, 12)
    img = image[hsize:hsize + fsize]
    if hsize < 32 or len(img) != fsize or fsize < 512:
        return None
    bps = img[11] | img[12] << 8
    spc, reserved, nfats = img[13], img[14] | img[15] << 8, img[16]
    rootents, spf = img[17] | img[18] << 8, img[22] | img[23] << 8
    if bps not in (256, 512, 1024, 2048) or spc == 0 or nfats == 0 or spf == 0 or rootents == 0:
        return None
    fat = img[reserved * bps:(reserved + spf) * bps]
    root = (reserved + nfats * spf) * bps
    data = root + (rootents * 32 + bps - 1) // bps * bps
    want = fold(name)
    for i in range(rootents):
        e = img[root + 32 * i:root + 32 * i + 32]
        if len(e) < 32 or e[0] == 0:
            break
        if e[0] == 0xE5 or e[11] & 0x18:
            continue
        base = e[0:8].decode("ascii", "replace").rstrip()
        ext = e[8:11].decode("ascii", "replace").rstrip()
        if fold(base + ("." + ext if ext else "")) != want:
            continue
        cluster, size = e[26] | e[27] << 8, le32(e, 28)
        out = bytearray()
        seen = set()
        while 2 <= cluster < 0xFF8 and cluster not in seen and len(out) < size:
            seen.add(cluster)
            o = data + (cluster - 2) * spc * bps
            out += img[o:o + spc * bps]
            f = cluster * 3 // 2
            if f + 1 >= len(fat):
                return None
            v = fat[f] | fat[f + 1] << 8
            cluster = v >> 4 if cluster & 1 else v & 0xFFF
        return bytes(out[:size]) if len(out) >= size else None
    return None


def read_pc98_pins():
    """tests/pc98-files.txt: the PC-98 graphics files (OPT-GFX-PC98-02; docs/pc98-graphics-record.md 1) and the
    intro's CREDITS.TXT (OPT-GFX-PC98-03), each (name, size, sha)."""
    if not os.path.isfile(PC98_PINS):
        raise Problem("the PC-98 pins %s are missing" % PC98_PINS)
    rows = []
    for n, line in enumerate(open(PC98_PINS, encoding="ascii"), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        f = line.split()
        if len(f) != 4 or not re.fullmatch(r"[0-9a-f]{64}", f[0]) or not f[1].isdigit() or f[2] not in ("gfx", "text", "data"):
            raise Problem("%s line %d is not '<sha256> <size> gfx|text|data <NAME>'" % (PC98_PINS, n))
        rows.append((f[3], int(f[1]), f[0]))
    return rows


def collect_pc98(root, problems, where):
    """Civ-PC98.zip's entries: the pinned YSOUND.CVL and the pinned graphics files of tests/pc98-files.txt,
    each from the folder, else from its FDI images (the first in name order that holds it; disks 1 and 5 hold
    the same YSOUND.CVL, disks 4 and 5 the same AD.PIC), under the pin's name."""
    pins = [pc98_pin()] + read_pc98_pins()
    index = index_folder(root)
    files = sorted((rel for rels in index.values() for rel in rels), key=lambda r: (fold(r), r))
    images = None
    entries, taken = [], set()
    for name, size, sha in pins:
        hits = index.get(fold(name), [])
        if len(hits) > 1:
            problems.append("%s: %s is ambiguous (%s)" % (where, name, ", ".join(hits)))
            continue
        found, origin = None, None
        if hits:
            try:
                found, origin = read_file(root, hits[0]), hits[0]
            except OSError as e:
                problems.append("%s: %s cannot be read (%s)" % (where, hits[0], e.strerror or e))
                continue
        else:
            if images is None:
                images = []
                for rel in files:
                    if not fold(rel).endswith(".fdi"):
                        continue
                    try:
                        images.append((rel, read_file(root, rel)))
                    except OSError as e:
                        problems.append("%s: %s cannot be read (%s)" % (where, rel, e.strerror or e))
            for rel, image in images:
                data = fdi_root_file(image, name)
                if data is not None and len(data) == size and hashlib.sha256(data).hexdigest() == sha:
                    found, origin = data, rel
                    break
        if found is None:
            problems.append("%s: no %s, nor an FDI disk image holding it" % (where, name))
            continue
        if len(found) != size or hashlib.sha256(found).hexdigest() != sha:
            problems.append("%s: %s is not the pinned PC-98 file (%d bytes, SHA-256 %s...)" %
                            (where, origin, size, sha[:16]))
            continue
        entries.append((name, found))
        taken.add(origin)
    entries.sort(key=lambda e: (fold(e[0]), e[0]))
    return entries, [rel for rel in files if rel not in taken]


def required(platform):
    """The names the platform's ZIP must hold, as the readers spell them."""
    if platform == "windows":
        return list(WINDOWS_FILES)
    if platform == "dos":
        return [r["name"] for r in read_dos_pins()]
    if platform == "amiga":
        return [r[0] for r in amiga_rows()]
    if platform == "atarist":
        return atari_names()
    if platform == "mt32":
        return [n for n, _, _ in MT32_ROMS]
    if platform == "pc98":
        return [pc98_pin()[0]] + [r[0] for r in read_pc98_pins()]
    if platform == "snes":
        return [SNES_IMAGE]
    return list(WINDOWS_WAVS)


# ---- the source folders ------------------------------------------------------------------------

def index_folder(root):
    """Every file under root: its '/'-separated relative path, folded, to the paths that fold to it."""
    found = {}
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames.sort()
        for f in sorted(filenames):
            rel = os.path.relpath(os.path.join(dirpath, f), root).replace(os.sep, "/")
            found.setdefault(fold(rel), []).append(rel)
    return found


def read_file(root, rel):
    with open(os.path.join(root, *rel.split("/")), "rb") as f:
        return f.read()


def be32(d, o):
    return int.from_bytes(d[o:o + 4], "big")


def le32(d, o):
    return int.from_bytes(d[o:o + 4], "little")


def wav_ok(d):
    """civ64_wav_ok (win64/civ64_locate.c:661): a RIFF WAVE file with a "fmt " chunk naming a format,
    channels and a rate, then a non-empty "data" chunk."""
    n = len(d)
    if n < 12 or d[0:4] != b"RIFF" or d[8:12] != b"WAVE":
        return False
    o, fmt = 12, False
    while o + 8 <= n:
        size = le32(d, o + 4)
        if d[o:o + 4] == b"fmt ":
            if size < 16 or size > n - o - 8 or (d[o + 8] | d[o + 9] << 8) == 0 or \
                    (d[o + 10] | d[o + 11] << 8) == 0 or le32(d, o + 12) == 0:
                return False
            fmt = True
        elif d[o:o + 4] == b"data":
            return fmt and size > 0
        if size > n - o - 8:
            return False
        o += 8 + size + (size & 1)
    return False


def check_file(platform, rel, data, pins, amiga_sizes, problems, where):
    """The platform's content checks of one file (the readers' own checks that need no decoding)."""
    key = fold(rel)
    if platform == "windows" and key == "civ.exe":
        if len(data) != WINDOWS_EXE_SIZE or hashlib.sha256(data).hexdigest() != WINDOWS_EXE_SHA256:
            problems.append("%s: civ.exe is not the pinned version (832,512 bytes, SHA-256 %s...)"
                            % (where, WINDOWS_EXE_SHA256[:16]))
    elif platform == "dos":
        pin = pins[key]
        if len(data) != pin["size"] or hashlib.sha256(data).hexdigest() != pin["sha"]:
            problems.append("%s: %s differs from tests/dos-files.txt (%d bytes, SHA-256 %s...); "
                            "Version 475.05 is required" % (where, rel, pin["size"], pin["sha"][:16]))
    elif platform == "amiga":
        if len(data) == 0 or len(data) > AMIGA_RESOURCE_MAX:
            problems.append("%s: %s is empty or larger than 16 MiB" % (where, rel))
            return
        # amiga_resource_unpack (res/amiga_resource.c:101): an RNC1 file or the plain contents
        size = be32(data, 4) if data[0:4] == b"RNC\x01" and len(data) >= 18 else len(data)
        if data[0:3] == b"RNC" and (data[3] != 1 or len(data) < 18 or be32(data, 8) != len(data) - 18):
            problems.append("%s: %s is not a complete RNC1 file" % (where, rel))
        elif size != amiga_sizes[key]:
            problems.append("%s: %s unpacks to %d bytes, not the supported edition's %d"
                            % (where, rel, size, amiga_sizes[key]))
    elif platform == "atarist":
        if len(data) == 0 or len(data) > AMIGA_RESOURCE_MAX:
            problems.append("%s: %s is empty or larger than 16 MiB" % (where, rel))
        elif key == ATARI_PROGRAM and (len(data) < 28 + 0x66E24 or data[0:2] != b"\x60\x1a" or
                                       be32(data, 2) != 0x6001C or be32(data, 6) != 0x6E08):
            # the edition check of patari_assets_open (present/patari_assets.c:48)
            problems.append("%s: %s is not the supported Atari ST program edition" % (where, rel))
    elif platform == "music":
        if not wav_ok(data):
            problems.append("%s: %s is not a RIFF WAVE file civ64 plays" % (where, rel))
    if len(data) > ZIP_MAX_ENTRY_SIZE:
        problems.append("%s: %s is larger than res/zip.h's 64 MiB entry limit" % (where, rel))


def name_ok(name):
    """res/zip.h's name rules."""
    if not name or len(name) > ZIP_MAX_NAME or any(not 0x20 <= ord(c) <= 0x7E for c in name):
        return False
    if name.startswith("/") or ":" in name or "\\" in name:
        return False
    for part in name.split("/"):
        if part in ("", ".", "..") or part.endswith(".") or part.endswith(" "):
            return False
        if part.split(".")[0].upper() in DEVICES:
            return False
    return True


def collect_roms(root, problems, where):
    """MT32-ROMs.zip's entries: each pinned ROM found by its size and SHA-256 anywhere under root (the
    first in name order when copies are there; equal bytes), under its name of MT32_ROMS."""
    index = index_folder(root)
    files = sorted((rel for rels in index.values() for rel in rels), key=lambda r: (fold(r), r))
    entries, taken = [], set()
    for name, size, sha in MT32_ROMS:
        found = None
        for rel in files:
            path = os.path.join(root, *rel.split("/"))
            try:
                if os.path.getsize(path) != size:
                    continue
                data = read_file(root, rel)
            except OSError as e:
                problems.append("%s: %s cannot be read (%s)" % (where, rel, e.strerror or e))
                continue
            if hashlib.sha256(data).hexdigest() == sha:
                found = (rel, data)
                break
        if found is None:
            problems.append("%s: no file is the pinned %s (%d bytes, SHA-256 %s...)" % (where, name, size, sha[:16]))
            continue
        entries.append((name, found[1]))
        taken.add(fold(found[0]))
    entries.sort(key=lambda e: (fold(e[0]), e[0]))
    return entries, [rel for rel in files if fold(rel) not in taken]


def collect(platform, root, problems):
    """The entries (name, data) of one platform's ZIP, sorted, and the source files left out."""
    where = "%s folder %s" % (TITLES[platform], root)
    if not os.path.isdir(root):
        problems.append("%s: no such folder" % where)
        return [], []
    if platform == "mt32":
        return collect_roms(root, problems, where)
    if platform == "pc98":
        return collect_pc98(root, problems, where)
    if platform == "snes":
        return collect_snes(root, problems, where)
    names = required(platform)
    pins = {fold(r["name"]): r for r in read_dos_pins()} if platform == "dos" else {}
    amiga_sizes = {fold(n): s for n, s in amiga_rows()} if platform == "amiga" else {}
    index = index_folder(root)
    entries, taken = [], set()
    for name in names:
        hits = index.get(fold(name), [])
        if platform == "music" and not hits:
            continue                    # extension AMS: any number of the sounds
        if not hits:
            problems.append("%s: %s is missing" % (where, name))
            continue
        if len(hits) > 1:
            problems.append("%s: %s is ambiguous (%s)" % (where, name, ", ".join(hits)))
            continue
        rel = hits[0]
        if not name_ok(rel):
            problems.append("%s: %r is not a name res/zip.h accepts" % (where, rel))
            continue
        try:
            data = read_file(root, rel)
        except OSError as e:
            problems.append("%s: %s cannot be read (%s)" % (where, rel, e.strerror or e))
            continue
        check_file(platform, rel, data, pins, amiga_sizes, problems, where)
        entries.append((rel, data))
        taken.add(fold(rel))
    if platform == "music" and not entries and not any(p.startswith(where) for p in problems):
        problems.append("%s: none of the game's sound file names (such as opening.wav) is there" % where)
    if len(entries) > ZIP_MAX_ENTRIES or sum(len(d) for _, d in entries) > ZIP_MAX_TOTAL_SIZE:
        problems.append("%s: more than res/zip.h's 4096 entries or 512 MiB" % where)
    entries.sort(key=lambda e: (fold(e[0]), e[0]))
    left = sorted((rel for rels in index.values() for rel in rels if fold(rel) not in taken),
                  key=lambda r: (fold(r), r))
    return entries, left


# ---- the ZIP files -----------------------------------------------------------------------------

def write_zip(path, entries):
    tmp = path + ".tmp"
    try:
        with zipfile.ZipFile(tmp, "w", compression=zipfile.ZIP_DEFLATED, allowZip64=False) as z:
            for name, data in entries:
                info = zipfile.ZipInfo(name, date_time=ZIP_DATE)
                info.compress_type = zipfile.ZIP_DEFLATED
                info.create_system = 0
                info.external_attr = 0
                z.writestr(info, data, compresslevel=9)
        with zipfile.ZipFile(tmp) as z:
            infos = z.infolist()
            bad = z.testzip()
            if bad is not None:
                raise Problem("%s: entry %s fails its CRC-32 when read back" % (tmp, bad))
            if [i.filename for i in infos] != [n for n, _ in entries] or z.comment:
                raise Problem("%s: the entries read back differ from those written" % tmp)
            for info, (name, data) in zip(infos, entries):
                if info.compress_type != zipfile.ZIP_DEFLATED or info.flag_bits & 0x9 or \
                        info.extra or z.read(info) != data:
                    raise Problem("%s: entry %s read back differs" % (tmp, name))
        os.replace(tmp, path)
    except BaseException:
        if os.path.exists(tmp):
            os.remove(tmp)
        raise
    return os.path.getsize(path)


def inside(path, folder):
    path = os.path.normcase(os.path.realpath(path))
    folder = os.path.normcase(os.path.realpath(folder))
    return path == folder or path.startswith(folder.rstrip(os.sep) + os.sep)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", help="the GameData folder the ZIP files are written to")
    for p in PLATFORMS:
        parser.add_argument("--" + p, metavar="DIR", help="%s -> %s" % (TITLES[p], ZIP_NAMES[p]))
    parser.add_argument("--list", action="store_true", help="print the chosen files, write nothing")
    args = parser.parse_args()
    sources = {p: getattr(args, p) for p in PLATFORMS if getattr(args, p)}
    if not args.list and (not args.out or not sources):
        parser.error("give --out and at least one source folder, or --list")

    if args.list and not sources:
        try:
            for p in PLATFORMS:
                names = required(p)
                print("%s (%s): %s%d names" % (ZIP_NAMES[p], TITLES[p],
                                                "any of " if p == "music" else "", len(names)))
                for n in names:
                    print("  " + n)
        except Problem as e:
            print("gamedata: %s" % e, file=sys.stderr)
            return 1
        return 0

    problems = []
    if args.out:
        for p, root in sources.items():
            if inside(args.out, root):
                problems.append("--out %s lies in the %s source folder %s" % (args.out, p, root))
    chosen = {}
    try:
        for p, root in sources.items():
            chosen[p] = collect(p, root, problems)
    except Problem as e:
        problems.append(str(e))
    if problems:
        for line in problems:
            print("gamedata: %s" % line, file=sys.stderr)
        print("gamedata: nothing written (%d problem%s)" % (len(problems), "" if len(problems) == 1 else "s"),
              file=sys.stderr)
        return 1

    if args.list:
        for p, (entries, left) in chosen.items():
            print("%s from %s: %d files, %d bytes" % (ZIP_NAMES[p], sources[p], len(entries),
                                                      sum(len(d) for _, d in entries)))
            for name, data in entries:
                print("  %-14s %9d" % (name, len(data)))
            print("  left out (%d): %s" % (len(left), ", ".join(left) if left else "-"))
        return 0

    os.makedirs(args.out, exist_ok=True)
    try:
        for p, (entries, _) in chosen.items():
            path = os.path.join(args.out, ZIP_NAMES[p])
            size = write_zip(path, entries)
            print("%s: %d files, %d bytes uncompressed, %d bytes" %
                  (path, len(entries), sum(len(d) for _, d in entries), size))
    except (OSError, Problem) as e:
        print("gamedata: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
