#!/bin/bash
# build-mac.sh - civ64 port build on macOS (unit MAC0, docs/verify/BRIEF-mac.md); the counterpart of build.cmd.
#
# The published source has no core/seg*.c (the core recovered from the original program): there recomp/recomp.py makes
# the core and the run-time library from the builder's own civ.exe: build/gamedata/civ.exe, or the file CIV_EXE names.
#
#     claude/port/build-mac.sh [release|checked [noobs]|asan] [--arch arm64|x86_64] [--nogen] [-j N]
#
# Steps, as build.cmd's: the generation steps (gen/dispatch.py, interfaces.py, oob_allowlist.py and
# gen/dos/registry.py gen); the language checks of the portable layers (core, rt, platform/w16, present with
# dos, map and bs, res): -std=c11 and -std=c17 with -Wall -Wextra -Werror -pedantic, and a C99 parse with
# -pedantic (Apple clang's front end in place of the clang-tidy of Visual Studio); then the headless test
# programs (tests/test_*.c over tests/headless/host_headless.c) and, except in Release, the harness
# (tests/headless/harness.c, harness_main.c, stub_core.c).  The macOS application comes in later units.
#
# Variants: Release; Checked (CIV_CHECKED=1); CheckedNoObs (`checked noobs`: CIV_CHECKED=1 CIV_OBSERVER=0);
# Asan (the Checked definitions plus -fsanitize=address).  --arch: the architecture of this build
# (default: the machine's); the release's universal binary is made from the two (decision 2 of BRIEF-mac.md).
# Outputs: build/macos/<arch>/<Variant>/ (test_* programs, civ_harness), objects build/macos/obj/<arch>/
# <Variant>/, logs build/macos/logs/; build/ is ignored by git.  Ends with BUILD_OK or BUILD_ERROR=...
#
# Compiler options and why (record ext-MAC0-record.md):
#   -ffp-contract=off   no fused multiply-add: MSVC's /fp:precise does not contract, Apple clang on arm64 would
#   -fno-strict-aliasing, -fwrapv   MSVC neither optimizes on type-based aliasing nor on signed overflow; the
#                       port is meant to have neither (final report item 7), so these only remove a risk
#   -mmacosx-version-min=13.0   decision 2
#   the test programs and the harness see tests/posix first on their include path and force-include
#   tests/posix/posix_compat.h (the MSVC C run-time names over POSIX); the portable layers see neither
set -euo pipefail

PORT="$(cd "$(dirname "$0")" && pwd)"
B="$PORT/build"
VARIANT=Release
DEFS=""
SAN=""
ARCH="$(uname -m)"
NOGEN=""
JOBS="$(sysctl -n hw.ncpu)"
while [ $# -gt 0 ]; do
    case "$1" in
        release|Release) VARIANT=Release ;;
        checked|Checked)
            VARIANT=Checked
            DEFS="-DCIV_CHECKED=1"
            if [ "${2:-}" = "noobs" ]; then
                VARIANT=CheckedNoObs
                DEFS="-DCIV_CHECKED=1 -DCIV_OBSERVER=0"
                shift
            fi ;;
        asan|Asan)
            VARIANT=Asan
            DEFS="-DCIV_CHECKED=1"
            SAN="-fsanitize=address" ;;
        --arch) ARCH="$2"; shift ;;
        --nogen) NOGEN=1 ;;
        -j) JOBS="$2"; shift ;;
        *) echo "BUILD_ERROR=unknown argument $1"; exit 2 ;;
    esac
    shift
done
case "$ARCH" in arm64|x86_64) ;; *) echo "BUILD_ERROR=unknown architecture $ARCH"; exit 2 ;; esac

OUT="$B/macos/$ARCH/$VARIANT"
OBJ="$B/macos/obj/$ARCH/$VARIANT"
LOGS="$B/macos/logs/$ARCH-$VARIANT"
mkdir -p "$OUT" "$OBJ/c17" "$OBJ/host" "$LOGS"
rm -f "$LOGS"/*.log "$LOGS"/*.fail

CC=(xcrun clang)
# unit MACB3: the program the DOS "not found" sentence names (present/dos/pdos_assets.c; civ64.exe by default)
COMMON="-arch $ARCH -mmacosx-version-min=13.0 -O2 -g -ffp-contract=off -fno-strict-aliasing -fwrapv $SAN $DEFS"
COMMON="$COMMON -DCIV_PROGRAM_FILE=\"Civ64.app\""
WARN="-Wall -Wextra -Werror"
# third_party/mt32emu-config: libmt32emu's config.h, which its header mt32emu.h reads (res/mt32_synth.c)
INCS="-I$PORT/platform/w16 -I$PORT/present -I$PORT/present/map -I$PORT/res -I$PORT/rt -I$PORT/core -I$PORT/core/gen"
INCS="$INCS -I$PORT/third_party/mt32emu-config"
TINCS="-I$PORT/tests/posix -include $PORT/tests/posix/posix_compat.h"
# clang warnings that MSVC's /W4 does not give, in test code only (not in the portable layers): an unused
# static helper, a variable only set, adjacent string literals in an initializer list (test_zip's table)
TWARN="-Wno-unused-function -Wno-unused-but-set-variable -Wno-string-concatenation"
PY=python3

# ---- the generation steps (build.cmd's; deterministic, DESIGN.md section 2) ----
if [ -z "$NOGEN" ] && [ ! -f "$PORT/core/seg002_1008_s.c" ]; then
    "$PY" -B "$PORT/recomp/recomp.py" --exe "${CIV_EXE:-$B/gamedata/civ.exe}" --cache "$B/cache" || { echo "BUILD_ERROR=recomp/recomp.py failed: BUILDING.md says which civ.exe and Python package it needs"; exit 1; }
    "$PY" -B "$PORT/recomp/editions.py" --win "${CIV_EXE:-$B/gamedata/civ.exe}" --dos "${CIV_DOS:-$B/dosdata}" --pc98 "${CIV_PC98:-$B/pc98src}" --atari "${CIV_ATARI:-$B/ataridata}" --amiga "${CIV_AMIGA:-$B/amigadata}" || { echo "BUILD_ERROR=recomp/editions.py failed"; exit 1; }
elif [ -z "$NOGEN" ]; then
    if [ ! -f "$B/cache/inventory.json" ]; then
        # gen/inventory.py writes docs/inventory/*.md too, and drops the hand-written section "Sites found by
        # the port" of out-of-range.md (the file says so): restore that file from git afterwards
        if ! git -C "$PORT" diff --quiet -- docs/inventory/out-of-range.md; then
            echo "BUILD_ERROR=docs/inventory/out-of-range.md has uncommitted changes; build/cache/inventory.json is missing"
            exit 1
        fi
        "$PY" -B "$PORT/gen/inventory.py" >"$LOGS/gen-inventory.log" 2>&1 || { cat "$LOGS/gen-inventory.log"; echo "BUILD_ERROR=gen/inventory.py failed"; exit 1; }
        git -C "$PORT" checkout -- docs/inventory/out-of-range.md
    fi
    for g in dispatch interfaces oob_allowlist; do
        "$PY" -B "$PORT/gen/$g.py" >"$LOGS/gen-$g.log" 2>&1 || { cat "$LOGS/gen-$g.log"; echo "BUILD_ERROR=gen/$g.py failed"; exit 1; }
    done
fi
if [ -z "$NOGEN" ]; then
    "$PY" -B "$PORT/gen/dos/registry.py" gen >"$LOGS/gen-registry.log" 2>&1 || { cat "$LOGS/gen-registry.log"; echo "BUILD_ERROR=gen/dos/registry.py failed"; exit 1; }
    "$PY" -B "$PORT/gen/dos/p98pins.py" gen >"$LOGS/gen-p98pins.log" 2>&1 || { cat "$LOGS/gen-p98pins.log"; echo "BUILD_ERROR=gen/dos/p98pins.py failed"; exit 1; }
    "$PY" -B "$PORT/gen/dos/instances.py" gen >"$LOGS/gen-instances.log" 2>&1 || { cat "$LOGS/gen-instances.log"; echo "BUILD_ERROR=gen/dos/instances.py failed"; exit 1; }   # MODERN-52
fi

# ---- the portable layers: c11 and c17 (objects from c17) and the C99 parse, in parallel ----
compile_portable() {
    local f="$1" n
    n="$(basename "$f" .c)"
    if ! "${CC[@]}" $COMMON $WARN -pedantic -std=c11 $INCS -fsyntax-only "$f" >"$LOGS/c11-$n.log" 2>&1; then
        echo "/std:c11 $f" >"$LOGS/$n.fail"; return 1
    fi
    if ! "${CC[@]}" $COMMON $WARN -pedantic -std=c17 $INCS -c -o "$OBJ/c17/$n.o" "$f" >"$LOGS/c17-$n.log" 2>&1; then
        echo "/std:c17 $f" >"$LOGS/$n.fail"; return 1
    fi
    if ! "${CC[@]}" -arch "$ARCH" -mmacosx-version-min=13.0 $DEFS $WARN -pedantic -std=c99 $INCS -fsyntax-only "$f" >"$LOGS/c99-$n.log" 2>&1; then
        echo "C99 parse $f" >"$LOGS/$n.fail"; return 1
    fi
    rm -f "$LOGS/c11-$n.log" "$LOGS/c17-$n.log" "$LOGS/c99-$n.log"
}
export -f compile_portable
export COMMON WARN INCS OBJ LOGS ARCH DEFS
export CC_STR="xcrun clang"

SOURCES=()
for d in platform/w16 present present/dos present/dosx present/map present/bs present/modern res rt core core/gen; do
    for f in "$PORT/$d"/*.c; do
        [ -f "$f" ] && SOURCES+=("$f")
    done
done
# basenames must be unique: the objects share one folder (as on Windows)
if [ "$(for f in "${SOURCES[@]}"; do basename "$f"; done | sort | uniq -d | wc -l)" -ne 0 ]; then
    echo "BUILD_ERROR=two portable sources share a basename"; exit 1
fi
printf '%s\n' "${SOURCES[@]}" | xargs -P "$JOBS" -I{} bash -c 'CC=(xcrun clang); compile_portable "$1"' _ {} || true
if ls "$LOGS"/*.fail >/dev/null 2>&1; then
    for f in "$LOGS"/*.fail; do
        n="$(basename "$f" .fail)"
        echo "BUILD_ERROR=$(cat "$f") failed"
        cat "$LOGS"/c11-"$n".log "$LOGS"/c17-"$n".log "$LOGS"/c99-"$n".log 2>/dev/null | head -40
    done
    exit 1
fi
RSP="$OBJ/portable.rsp"
: >"$RSP"
for f in "${SOURCES[@]}"; do
    echo "$OBJ/c17/$(basename "$f" .c).o" >>"$RSP"
done
echo "portable sources checked: ${#SOURCES[@]} (c11, c17, c99 parse; $ARCH $VARIANT)"

# ---- libmt32emu 2.8.3 (OPT-AUDIO-MT32-03; third_party/README.md): build.cmd's 28 C++ sources, unchanged, C++14,
# into mt32emu.a, which the response file names with the C++ library (the links are clang's, a C driver).  Its
# warnings are its own: not errors here (not yet built on a Mac) ----
MT32DIR="$PORT/third_party/mt32emu/src"
MT32SRC="Analog.cpp BReverbModel.cpp Display.cpp File.cpp FileStream.cpp LA32FloatWaveGenerator.cpp \
    LA32Ramp.cpp LA32WaveGenerator.cpp MidiStreamParser.cpp Part.cpp Partial.cpp PartialManager.cpp Poly.cpp \
    ROMInfo.cpp Synth.cpp Tables.cpp TVA.cpp TVF.cpp TVP.cpp sha1/sha1.cpp SampleRateConverter.cpp \
    c_interface/c_interface.cpp srchelper/srctools/src/FIRResampler.cpp \
    srchelper/srctools/src/SincResampler.cpp srchelper/srctools/src/IIR2xResampler.cpp \
    srchelper/srctools/src/LinearResampler.cpp srchelper/srctools/src/ResamplerModel.cpp \
    srchelper/InternalResampler.cpp"
MT32CXX="-arch $ARCH -mmacosx-version-min=13.0 -O2 -g -ffp-contract=off $SAN -std=c++14"
MT32CXX="$MT32CXX -DMT32EMU_WITH_INTERNAL_RESAMPLER -DMT32EMU_WITH_STD_SNPRINTF -I$PORT/third_party/mt32emu-config"
mkdir -p "$OBJ/mt32emu"
rm -f "$OBJ"/mt32emu/*.o "$OBJ/mt32emu.a"
for s in $MT32SRC; do
    n="$(basename "$s" .cpp)"
    xcrun clang++ $MT32CXX -c -o "$OBJ/mt32emu/$n.o" "$MT32DIR/$s" >"$LOGS/mt32emu-$n.log" 2>&1 || {
        cat "$LOGS/mt32emu-$n.log"; echo "BUILD_ERROR=libmt32emu source $s failed to compile"; exit 1; }
done
xcrun ar rcs "$OBJ/mt32emu.a" "$OBJ"/mt32emu/*.o || { echo "BUILD_ERROR=ar failed for mt32emu.a"; exit 1; }
echo "$OBJ/mt32emu.a" >>"$RSP"
echo "-lc++" >>"$RSP"
echo "libmt32emu compiled into mt32emu.a"

# ---- the headless back end, the test programs and the harness ----
host_compile() {   # source object
    "${CC[@]}" $COMMON $WARN $TWARN -std=c17 $TINCS $INCS -c -o "$2" "$1" >"$LOGS/host-$(basename "$1" .c).log" 2>&1 || {
        cat "$LOGS/host-$(basename "$1" .c).log"; echo "BUILD_ERROR=$(basename "$1") failed to compile"; exit 1; }
}
rm -f "$OUT"/test_* "$OUT"/civ_harness
host_compile "$PORT/tests/headless/host_headless.c" "$OBJ/host/host_headless.o"
"${CC[@]}" $COMMON $WARN -std=c17 -c -o "$OBJ/host/posix_compat.o" "$PORT/tests/posix/posix_compat.c" >"$LOGS/host-posix_compat.log" 2>&1 || {
    cat "$LOGS/host-posix_compat.log"; echo "BUILD_ERROR=posix_compat.c failed to compile"; exit 1; }
LINK=("${CC[@]}" -arch "$ARCH" -mmacosx-version-min=13.0 $SAN)
build_test() {
    local t="$1" n
    n="$(basename "$t" .c)"
    "${CC[@]}" $COMMON $WARN $TWARN -std=c17 $TINCS $INCS -c -o "$OBJ/host/$n.o" "$t" >"$LOGS/test-$n.log" 2>&1 || {
        echo "test $n failed to compile" >"$LOGS/$n.fail"; return 1; }
    "${CC[@]}" -arch "$ARCH" -mmacosx-version-min=13.0 $SAN -o "$OUT/$n" "$OBJ/host/$n.o" "$OBJ/host/host_headless.o" "$OBJ/host/posix_compat.o" @"$RSP" >>"$LOGS/test-$n.log" 2>&1 || {
        echo "link failed for $n" >"$LOGS/$n.fail"; return 1; }
    rm -f "$LOGS/test-$n.log"
}
export -f build_test
export TINCS TWARN OUT SAN RSP
ls "$PORT"/tests/test_*.c | xargs -P "$JOBS" -I{} bash -c 'CC=(xcrun clang); build_test "$1"' _ {} || true
if ls "$LOGS"/*.fail >/dev/null 2>&1; then
    for f in "$LOGS"/*.fail; do
        n="$(basename "$f" .fail)"
        echo "BUILD_ERROR=$(cat "$f")"
        head -40 "$LOGS/test-$n.log" 2>/dev/null
    done
    exit 1
fi
NT="$(ls "$OUT"/test_* | wc -l | tr -d ' ')"
echo "test programs: $NT"
if [ "$VARIANT" != "Release" ]; then
    for h in harness harness_main stub_core; do
        host_compile "$PORT/tests/headless/$h.c" "$OBJ/host/$h.o"
    done
    # the harness's 16 MiB stack, as build.cmd's /STACK:16777216
    "${LINK[@]}" -Wl,-stack_size,0x1000000 -o "$OUT/civ_harness" "$OBJ/host/harness_main.o" "$OBJ/host/harness.o" \
        "$OBJ/host/stub_core.o" "$OBJ/host/host_headless.o" "$OBJ/host/posix_compat.o" @"$RSP" >"$LOGS/link-harness.log" 2>&1 || {
        cat "$LOGS/link-harness.log"; echo "BUILD_ERROR=link failed for civ_harness"; exit 1; }
fi
# ---- the macOS application (unit MAC1): civ64 over platform/macos, bundled as Civ64.app ----
# the back end and the shell (Objective-C with ARC where AppKit is used), linked with the portable objects; the
# main thread's 16 MiB stack as civ64.exe's /STACK:16777216; the bundle's icon from the user's win64/civ64.ico (its
# largest image, 128 px, scaled to the iconset's sizes) and the windowless menus' tile (win64/civ-winmenu-bg.png, the
# user's single exception); signed ad hoc for local runs (the release's Developer ID signature is MAC4's)
# AudioToolbox: the audio sources' streams play on an AudioQueue (host_macos.m, OPT-AUDIO-IBM-04)
mkdir -p "$OBJ/app"
APPC="$COMMON $WARN -std=c17 $INCS"
for s in platform/macos/host_macos.m macos/civ64_mac.m macos/mac_cfg.c macos/mac_locate.c macos/mac_mods.c \
         macos/mac_custom.m macos/mac_state.c win64/civ64_game.c; do
    n="$(basename "$s")"
    n="${n%.*}"
    case "$s" in *.m) ARC="-fobjc-arc" ;; *) ARC="" ;; esac
    "${CC[@]}" $APPC $ARC -c -o "$OBJ/app/$n.o" "$PORT/$s" >"$LOGS/app-$n.log" 2>&1 || {
        cat "$LOGS/app-$n.log"; echo "BUILD_ERROR=$s failed to compile"; exit 1; }
done
APP="$OUT/Civ64.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
"${LINK[@]}" -Wl,-stack_size,0x1000000 -o "$APP/Contents/MacOS/civ64" "$OBJ"/app/*.o @"$RSP" \
    -framework AppKit -framework AVFoundation -framework AudioToolbox -framework IOSurface -framework QuartzCore >"$LOGS/link-app.log" 2>&1 || {
    cat "$LOGS/link-app.log"; echo "BUILD_ERROR=link failed for civ64"; exit 1; }
cp "$PORT/macos/Info.plist" "$APP/Contents/Info.plist"
cp "$PORT/win64/civ-winmenu-bg.png" "$APP/Contents/Resources/civ-winmenu-bg.png"
cp "$PORT/third_party/mt32emu/COPYING.LESSER.txt" "$APP/Contents/Resources/COPYING.LESSER.txt"   # the About box (LGPL 2.1)
ICON="$B/macos/icon"
if [ ! -f "$ICON/civ64.icns" ] || [ "$PORT/win64/civ64.ico" -nt "$ICON/civ64.icns" ]; then
    rm -rf "$ICON" && mkdir -p "$ICON/civ64.iconset"
    sips -s format png "$PORT/win64/civ64.ico" --out "$ICON/source.png" >/dev/null 2>&1
    for spec in 16:icon_16x16 32:icon_16x16@2x 32:icon_32x32 64:icon_32x32@2x 128:icon_128x128 \
                256:icon_128x128@2x 256:icon_256x256 512:icon_256x256@2x 512:icon_512x512 1024:icon_512x512@2x; do
        sips -z "${spec%%:*}" "${spec%%:*}" "$ICON/source.png" --out "$ICON/civ64.iconset/${spec#*:}.png" >/dev/null 2>&1
    done
    iconutil -c icns "$ICON/civ64.iconset" -o "$ICON/civ64.icns" || { echo "BUILD_ERROR=the icon cannot be made"; exit 1; }
fi
cp "$ICON/civ64.icns" "$APP/Contents/Resources/civ64.icns"
codesign --force --sign - "$APP" >"$LOGS/codesign-app.log" 2>&1 || {
    cat "$LOGS/codesign-app.log"; echo "BUILD_ERROR=the ad hoc signature failed"; exit 1; }
echo "app: $APP"
echo "BUILD_OK variant=$VARIANT arch=$ARCH out=\"$OUT\""
