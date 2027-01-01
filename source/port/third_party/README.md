# Third-party code

The port's only third-party code and data. Everything else in `claude/port` is the port's own (MIT, the About box).

## libmt32emu 2.8.3 (Munt) — `mt32emu/`

The Roland MT-32 emulation of the DOS MT-32 sound source (OPT-AUDIO-MT32-03; `../docs/dos-audio-mt32-record.md`
sections 6 and 8). The user decided this on 2026-10-29, about 20:33 UTC: Munt 2.8.3, unmodified, compiled into civ64.exe with no
separate DLL or other file, and its licence in the About dialog.

| | |
|---|---|
| Project | Munt, <https://github.com/munt/munt> |
| Tag | `libmt32emu_2_8_3`, commit `3b05ec276f9e605af86b0eaef7f5eda43477a31f` |
| Copied | the tag's `mt32emu/` directory, all 115 files, written from the tag's blobs (`git cat-file blob`), so the bytes are upstream's. `.gitattributes` (`claude/port/third_party/mt32emu/** -text`) keeps Git from changing their line ends |
| List | `mt32emu-upstream-tree.txt`: `git ls-tree -r 3b05ec2 mt32emu` (mode, type, blob id, path) |
| Licence | GNU LGPL 2.1 or later (`mt32emu/COPYING.LESSER.txt`); its SHA-1 (`src/sha1`, smallsha1 by Micael Hildenborg) BSD 3-clause (`mt32emu/AUTHORS.txt`). `COPYING.txt` (the GPL 2) belongs to Munt's other programs, which are not used |

**Checking the copy.** Each file's `git hash-object --no-filters` must equal its blob id in the list, with no file
missing and none extra. In Git Bash, from this folder:

    while read -r mode type blob path; do
      [ "$(git hash-object --no-filters "$path")" = "$blob" ] || echo "differs: $path"
    done < mt32emu-upstream-tree.txt
    [ "$(find mt32emu -type f | wc -l)" = "$(wc -l < mt32emu-upstream-tree.txt)" ] || echo "file count differs"

When the copy was made (2026-10-29) all 115 matched. Nothing in `mt32emu/` is edited. A later version replaces the
whole directory and the list the same way.

**The one file the port adds:** `mt32emu-config/config.h`, the header the library's CMake build generates from
`src/config.h.in`. It has the template's text with the values for this build: version 2.8.3, `MT32EMU_EXPORTS_TYPE`
3 (both interfaces), no `MT32EMU_SHARED` (a static library) and `MT32EMU_WITH_VERSION_TAGGING` 0.

**The build.** `../build.cmd` (`MT32SRC`, `CXXFLAGS`, `CXXINCS`), `../tests/harness/fastbuild.py` and
`../../Win7Port/build.cmd` compile the same 28 of the library's sources:

- the flags are `/std:c++14 /EHsc /W3 /WX /permissive- /fp:precise /MT /O2`;
- the definitions are those of its CMake build for MSVC (`_CRT_SECURE_NO_WARNINGS`,
  `_CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES=1`), plus `MT32EMU_WITH_INTERNAL_RESAMPLER` and
  `MT32EMU_WITH_STD_SNPRINTF`;
- the objects go into `mt32emu.lib`, which the portable response file names, so a program links only the members
  it uses.

/W3 is the library's own level: at /W4 it has 27 conversion warnings of its own.

These sources are not compiled:

- `src/VersionTagging.cpp` (version tagging is off);
- `src/srchelper/SoxrAdapter.cpp` and `SamplerateAdapter.cpp` (the external resamplers; the internal one is used);
- `src/test/`.

The library's C++ interface is not used either. The port calls only the C interface (`MT32EMU_API_TYPE 1`), and
only from `../res/mt32_synth.c`.

**Its random numbers.** `src/TVP.cpp` varies the pitch timer's period by `rand() & 3`, the C library's `rand()`.
`mt32_synth.c` seeds `srand` before each 128-frame chunk from the chunk's number. The output is then a function of
the MIDI bytes and their positions only. The game never uses the C library's `rand()`: its random numbers are
`rt_rand`'s and `pdos_rand`'s, in the emulated memory.

**The notices in the program.** civ64.exe carries `mt32emu/COPYING.LESSER.txt` unchanged as RCDATA 3
(`../win64/civ64.rc`). The About box (`../platform/win32/host_win32.c`) shows, after the port's own licence:

- the notice (libmt32emu 2.8.3 of Munt, unchanged; its copyright lines; LGPL 2.1 or later; no affiliation with
  Roland);
- the SHA-1's BSD notice;
- the LGPL text.

`tests/win32/test_host_win32.c` checks that the resource matches the file byte for byte, and checks the text the
About box shows.

**The LGPL's conditions for a release.** civ64.exe links the library statically, so it is a "work that uses the
Library" combined with it (LGPL 2.1, section 6). A release that distributes civ64.exe must also do one of these:

- give the library's source (this directory) with it, plus the means to relink: the port's object files or its
  source, so a user can link a changed libmt32emu;
- give a written offer of the same.

Which form a release uses is the user's choice at publication (`../docs/dos-audio-mt32-record.md` section 6).

## Chicago 12.1 (FontStruction) — `chicago/`

The text of the Simulated Apple System 7 window style (OPT-DISPLAY-SYS75-02; `../docs/system75-record.md`): the
title bars, the menus and the buttons. The user supplied the font (`_references/mac/_fonts/chicago-12-1.ttf.zip`,
outside the repository) on 2026-10-30.

| | |
|---|---|
| Font | "Chicago 12.1", <https://fontstruct.com/fontstructions/show/2230457>, by "kamekku14" |
| Origin | cloned from the FontStruction "Chicago 12", <https://fontstruct.com/fontstructions/show/918536>, by Damien Guard |
| Licence | Creative Commons Attribution Share Alike 3.0 (<http://creativecommons.org/licenses/by-sa/3.0/>), both |
| Copied | the archive's `license.txt` and `readme.txt`, unchanged (`.gitattributes`: `claude/port/third_party/chicago/** -text`) |

The font file itself is not in the repository. `../gen/chicago_fnt.py` reads the TrueType file from the archive (a
pixel font of square bricks), samples each glyph at its bricks' centres and writes a Windows FNT 2.0 raster font
(Windows-1252, 16 pixels high) as `../platform/w16/w16_chicago.c`. That rendering is an adaptation of the font, so it
carries the same licence and the credit, in its header and in the About box (`../platform/win32/host_win32.c`, before
the LGPL; `tests/win32/test_host_win32.c` checks it).
