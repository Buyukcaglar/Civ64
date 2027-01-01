#!/bin/bash
# test-mac.sh - civ64 headless tests on macOS (unit MAC0, docs/verify/BRIEF-mac.md); the counterpart of test.cmd.
#
#     claude/port/test-mac.sh [release|checked [noobs]|asan] [--arch arm64|x86_64] [serial|parallel]
#
# Runs the headless tests of a variant built by build-mac.sh and ends with TESTS_OK or TESTS_FAILED.  The sections
# are test.cmd's, in its order, with the same commands; the differences are named in each section:
#   * the programs are build-mac.sh's (build/macos/<arch>/<Variant>/, no .exe); the Python scripts find them through
#     tests/harness/hostbin.py, which reads CIV_ARCH (set here);
#   * the Win32 back end's tests (w32_test_*, tests/win32) do not exist on macOS: the macOS back end gets its own;
#   * --arch x86_64 runs the Intel half under Rosetta 2 (the same goldens);
#   * the system font: the headless back end reads %WINDIR%\Fonts\vgasys.fon; here WINDIR points at build/winfonts
#     (Fonts/vgasys.fon, the user's own copy from Windows, git-ignored), as decision 3 of BRIEF-mac.md has the player
#     supply it.  Without it the tests that draw SYSTEM_FONT text fail.
# Needs, as test.cmd: build/gamedata (the hash-verified Windows game) and build/dosdata (the DOS copy, 176 files).
# `parallel` (the default, except for asan) runs the sections through tests/harness/testpar.py, `serial` one after
# another.  Logs: build/test-mac/<arch>/<Variant>/.
#
# Adding a section: a line "# @section NAME [after=...] [cpu=N] [est=S]" in the list below and a function
# sec_NAME() { ... } using PORT, B, VARIANT, OUT, T, PY and FAILED=$((FAILED+1)) per failure.

PORT="$(cd "$(dirname "$0")" && pwd)"
B="$PORT/build"
PY=python3
SELF="$PORT/test-mac.sh"

setup() {   # VARIANT ARCH
    VARIANT="$1"
    export CIV_ARCH="$2"
    OUT="$B/macos/$CIV_ARCH/$VARIANT"
    T="$B/test-mac/$CIV_ARCH/$VARIANT"
    # the shared output folders the scripts write into without making them (a Windows tree has them from its
    # earlier runs; the harness itself makes only the last level of --run and --out)
    mkdir -p "$T" "$B/run" "$B/harness/game" "$B/frames"
    if [ -f "$B/winfonts/Fonts/vgasys.fon" ]; then
        export WINDIR="$B/winfonts"
    fi
    FAILED=0
}

# ---- the sections, in their sequential order (test.cmd's) ----
# @section unit est=70
# @section d2_registry est=6
# @section d2_nodos est=340
# @section harness_stub est=3
# @section gate3b est=25
# @section uninit est=60
# @section scenarios est=170
# @section p4tests est=150
# @section d3a_obs_tables est=2
# @section d3a_obs_lint est=2
# @section d4a_pdos_scene est=2
# @section d4c1_adapters est=3
# @section ext_p0 cpu=8 est=900
# @section ext_frames cpu=8 est=110
# @section ext_timeline cpu=7 est=60
# @section ext_continue cpu=8 est=90
# @section ux3_aspect cpu=6 est=20
# @section bs1_assets cpu=2 est=25
# @section bs2_mirror after=bs1_assets cpu=4 est=20
# @section bs3_timeline cpu=5 est=70
# @section ext_adapt est=120
# @section ext_slots cpu=8 est=45
# @section ext_tld cpu=6 est=60
# @section ext_fce cpu=8 est=20
# @section ext_keypad cpu=4 est=130
# @section ext_dbl cpu=3 est=20
# @section ext_wl cpu=2 est=90
# @section ext_mirror after=ext_p0,uninit cpu=4 est=140
# @section ext_replay after=ext_p0 est=2
# @section ext_zoom cpu=8 est=1250
# @section trace est=2
# @section coverage after=* est=1

checked_only() { [ "$VARIANT" = "Checked" ]; }
not_release() { [ "$VARIANT" != "Release" ]; }
# a Python check: its output to a file; on failure the file is printed; then its marker lines
pycheck() {   # OUTFILE MARKER-REGEX command...
    local f="$1" m="$2"
    shift 2
    if ! "$@" >"$f" 2>&1; then
        cat "$f"
        FAILED=$((FAILED + 1))
    fi
    grep -aE "^($m)" "$f" || true
}

sec_unit() {
    echo "[test_ne]"
    "$OUT/test_ne" "$B/gamedata/civ.exe" "$T/ne.jsonl" || FAILED=$((FAILED + 1))
    "$PY" -B "$PORT/tests/check_ne.py" "$T/ne.jsonl" || FAILED=$((FAILED + 1))
    local t
    for t in "$OUT"/test_*; do
        [ "$(basename "$t")" = "test_ne" ] && continue
        echo "[$(basename "$t")]"
        "$t" "$B/gamedata" "$T" || FAILED=$((FAILED + 1))
    done
    # test.cmd's w32_test_* (the Win32 back end) have no macOS programs: the macOS back end's tests come with it
}

sec_d2_registry() {
    echo "[D2: registry.py check]"
    pycheck "$T/registry-check.txt" "REGISTRY_" "$PY" -B "$PORT/gen/dos/registry.py" check
}

sec_d2_nodos() {
    echo "[D2: nodos.py check --variant $VARIANT]"
    pycheck "$T/nodos.txt" "NODOS_" "$PY" -B "$PORT/gen/dos/nodos.py" check --variant "$VARIANT"
}

sec_harness_stub() {
    not_release || return 0
    local H="$OUT/civ_harness" HR="$B/run" HO="$B/harness/$VARIANT" HP="h-$VARIANT" d
    [ -x "$H" ] || { echo "TEST_ERROR=civ_harness missing"; FAILED=$((FAILED + 1)); }
    mkdir -p "$HR" "$HO"
    for d in normal normal2 boot input overflow hang vtime oob oob2 dos dosflip; do
        rm -rf "$HR/$HP-$d" "$HO/$d"
    done
    local HC=(--gamedata "$B/gamedata" --datetime "1992-01-01 12:00:00" --core stub)
    echo "[harness: stub core, normal run]"
    "$H" "${HC[@]}" --run "$HR/$HP-normal" --out "$HO/normal" --boot-units 1234 --checkpoint stub-pumped=1008:F070 --expect EXIT --expect-code 0 || FAILED=$((FAILED + 1))
    echo "[harness: same inputs, second run]"
    "$H" "${HC[@]}" --run "$HR/$HP-normal2" --out "$HO/normal2" --boot-units 1234 --checkpoint stub-pumped=1008:F070 --expect EXIT --expect-code 0 || FAILED=$((FAILED + 1))
    "$H" --compare "$HO/normal/stub-pumped.snap" "$HO/normal2/stub-pumped.snap" --expect-equal || FAILED=$((FAILED + 1))
    "$H" --compare "$HO/normal/exit.snap" "$HO/normal2/exit.snap" --expect-equal || FAILED=$((FAILED + 1))
    echo "[harness: the DOS asset store active before the run, D2 P0 at the stub core]"
    "$H" "${HC[@]}" --run "$HR/$HP-dos" --out "$HO/dos" --boot-units 1234 --checkpoint stub-pumped=1008:F070 --dos-data "$B/dosdata" --expect EXIT --expect-code 0 || FAILED=$((FAILED + 1))
    grep "^dos_assets status 0 files 158 " "$HO/dos/dos-assets.log" || FAILED=$((FAILED + 1))
    "$H" --compare "$HO/normal/stub-pumped.snap" "$HO/dos/stub-pumped.snap" --expect-equal || FAILED=$((FAILED + 1))
    "$H" --compare "$HO/normal/exit.snap" "$HO/dos/exit.snap" --expect-equal || FAILED=$((FAILED + 1))
    echo "[harness: FONTS.CV changed in memory: the store refuses, the run is unchanged]"
    "$H" "${HC[@]}" --run "$HR/$HP-dosflip" --out "$HO/dosflip" --boot-units 1234 --checkpoint stub-pumped=1008:F070 --dos-data "$B/dosdata" --dos-inject FONTS.CV:flip --expect EXIT --expect-code 0 || FAILED=$((FAILED + 1))
    grep "^failed_file FONTS.CV" "$HO/dosflip/dos-assets.log" || FAILED=$((FAILED + 1))
    "$H" --compare "$HO/normal/exit.snap" "$HO/dosflip/exit.snap" --expect-equal || FAILED=$((FAILED + 1))
    echo "[harness: another boot offset]"
    "$H" "${HC[@]}" --run "$HR/$HP-boot" --out "$HO/boot" --boot-units 31000 --expect EXIT --expect-code 0 || FAILED=$((FAILED + 1))
    "$H" --compare "$HO/normal/exit.snap" "$HO/boot/exit.snap" --expect-differ || FAILED=$((FAILED + 1))
    "$H" --compare "$HO/normal/exit.snap" "$HO/boot/exit.snap" --mask --expect-only g_msg+10:4 || FAILED=$((FAILED + 1))
    echo "[harness: mask of the run-time library's selector and handle words]"
    local SN="$HO/normal/exit.snap"
    "$PY" -B "$PORT/tests/harness/snapmod.py" "$SN" "$HO/normal/rtl-sel.snap" _psp+0 _psp+1 _hInstance+1 _envseg+0 g_subHeap+2 g_subHeap+3 _streams+0x0A _streams+0x0F _streams+0x18B tzname+2 tzname+7 _atexittbl+2 _atexittbl+0x7F @heap+2 @heap+3 @heap+6 @heap+7 || FAILED=$((FAILED + 1))
    "$H" --compare "$SN" "$HO/normal/rtl-sel.snap" --expect-differ || FAILED=$((FAILED + 1))
    "$H" --compare "$SN" "$HO/normal/rtl-sel.snap" --mask --expect-equal || FAILED=$((FAILED + 1))
    "$PY" -B "$PORT/tests/harness/snapmod.py" "$SN" "$HO/normal/rtl-off.snap" _streams+0x08 tzname+0 || FAILED=$((FAILED + 1))
    "$H" --compare "$SN" "$HO/normal/rtl-off.snap" --mask --expect-only _streams+8:1,tzname+0:1 || FAILED=$((FAILED + 1))
    "$PY" -B "$PORT/tests/harness/snapmod.py" "$SN" "$HO/normal/heap-off.snap" @heap+0 || FAILED=$((FAILED + 1))
    "$H" --compare "$SN" "$HO/normal/heap-off.snap" --mask --expect-differ || FAILED=$((FAILED + 1))
    echo "[harness: scripted input]"
    "$H" "${HC[@]}" --run "$HR/$HP-input" --out "$HO/input" --stub-mode input --script "$PORT/tests/harness/input.script" --expect EXIT --expect-code 3 || FAILED=$((FAILED + 1))
    echo "[harness: input queue overflow]"
    "$H" "${HC[@]}" --run "$HR/$HP-overflow" --out "$HO/overflow" --stub-mode input --script "$PORT/tests/harness/overflow.script" --expect EXIT --expect-code 120 --expect-dropped 1 || FAILED=$((FAILED + 1))
    echo "[harness: step watchdog]"
    "$H" "${HC[@]}" --run "$HR/$HP-hang" --out "$HO/hang" --stub-mode hang --max-steps 200000 --expect WATCHDOG --expect-site 1008:F0F0 || FAILED=$((FAILED + 1))
    echo "[harness: virtual-time watchdog]"
    "$H" "${HC[@]}" --run "$HR/$HP-vtime" --out "$HO/vtime" --stub-mode input --max-virtual-ms 3000 --expect WATCHDOG --expect-site 1008:F0C0 || FAILED=$((FAILED + 1))
    echo "[harness: out-of-range record outside the allowlist fails the run]"
    if "$H" "${HC[@]}" --run "$HR/$HP-oob" --out "$HO/oob" --stub-mode oob --oob-allowlist "$PORT/tests/harness/oob-none.txt" --expect EXIT --expect-code 0 >"$HO/oob.txt" 2>&1; then
        FAILED=$((FAILED + 1))
    fi
    cat "$HO/oob.txt"
    grep -q "HARNESS_OOB_UNLISTED site 1008:F0E0" "$HO/oob.txt" || FAILED=$((FAILED + 1))
    echo "[harness: out-of-range record in the allowlist]"
    "$H" "${HC[@]}" --run "$HR/$HP-oob2" --out "$HO/oob2" --stub-mode oob --oob-allowlist "$PORT/tests/harness/oob-stub.txt" --expect EXIT --expect-code 0 || FAILED=$((FAILED + 1))
}

sec_gate3b() {
    not_release || return 0
    echo "[phase-3b scenarios: load/save, stale tail, new game to turn 5; checkpoint state and repeats]"
    "$PY" -B "$PORT/tests/harness/gate3b.py" "$VARIANT" || FAILED=$((FAILED + 1))
}

sec_uninit() {
    [ "$VARIANT" = "Checked" ] || [ "$VARIANT" = "CheckedNoObs" ] || return 0
    echo "[rule 6.6 probes: UNINIT last writers in S2, S3 and the soaks S4/S5 to the end of the game]"
    "$PY" -B "$PORT/tests/harness/uninit.py" "$VARIANT" || FAILED=$((FAILED + 1))
}

sec_scenarios() {
    not_release || return 0
    echo "[phase-4 scenarios: every FEATURES.md row reached headless]"
    "$PY" -B "$PORT/tests/harness/scenarios.py" "$VARIANT" || FAILED=$((FAILED + 1))
}

sec_p4tests() {
    not_release || return 0
    echo "[phase-4 tests: fonts, boot offsets, TickCount wrap, Find City order, civ.prf, C1 bytes]"
    "$PY" -B "$PORT/tests/harness/p4tests.py" "$VARIANT" || FAILED=$((FAILED + 1))
}

sec_d3a_obs_tables() {
    echo "[D3a: obs_tables.py --check]"
    pycheck "$T/obs-tables.txt" "OBS_TABLES_" "$PY" -B "$PORT/gen/obs_tables.py" --check
}

sec_d3a_obs_lint() {
    echo "[D3a: obs_lint.py]"
    pycheck "$T/obs-lint.txt" "OBS_LINT_" "$PY" -B "$PORT/tests/harness/obs_lint.py"
}

sec_d4a_pdos_scene() {
    echo "[D4a: pdos_scene_check.py]"
    pycheck "$T/pdos-scene-check.txt" "PASS pdos_scene_check|FAIL pdos_scene_check" "$PY" -B "$PORT/tests/harness/pdos_scene_check.py"
}

sec_d4c1_adapters() {
    echo "[D4c1: adapters.py check]"
    pycheck "$T/adapters-check.txt" "ADAPT_" "$PY" -B "$PORT/gen/dos/adapters.py" check
}

# the Python sections of test.cmd that run one script for Checked (and some for CheckedNoObs): NAME SCRIPT MARKER [ARGS]
py_section() {   # OUTFILE MARKER VARIANTS SCRIPT ARGS...
    local f="$1" m="$2" vs="$3" s="$4"
    shift 4
    case " $vs " in *" $VARIANT "*) ;; *) return 0 ;; esac
    echo "[$(basename "$s") $VARIANT $*]"
    pycheck "$T/$f" "$m" "$PY" -B "$PORT/tests/harness/$s" "$VARIANT" "$@"
}

sec_ext_p0() { py_section ext-p0.txt "P0_" "Checked CheckedNoObs" ext_p0.py; }
sec_ext_frames() { py_section ext-frames.txt "EXT_FRAMES_" "Checked" ext_frames.py; }
sec_ext_timeline() { py_section ext-timeline.txt "EXT_TIMELINE_" "Checked" ext_timeline.py --representative; }
sec_ext_continue() { py_section ext-continue.txt "EXT_CONTINUE_" "Checked CheckedNoObs" ext_continue.py; }
sec_ux3_aspect() { py_section ext-aspect.txt "EXT_ASPECT_" "Checked" ext_aspect.py; }
sec_bs1_assets() {
    case " Checked CheckedNoObs " in *" $VARIANT "*) ;; *) return 0 ;; esac
    echo "[BS1: ext_bs.py assets $VARIANT]"
    pycheck "$T/ext-bs-assets.txt" "EXT_BS_" "$PY" -B "$PORT/tests/harness/ext_bs.py" assets "$VARIANT"
}
sec_bs2_mirror() {
    case " Checked CheckedNoObs " in *" $VARIANT "*) ;; *) return 0 ;; esac
    echo "[BS2: ext_bs.py mirror $VARIANT]"
    pycheck "$T/ext-bs-mirror.txt" "EXT_BS_" "$PY" -B "$PORT/tests/harness/ext_bs.py" mirror "$VARIANT"
}
sec_bs3_timeline() { py_section ext-timeline-bs.txt "EXT_TIMELINE_" "Checked" ext_timeline.py --group bs; }
sec_ext_adapt() { py_section ext-adapt.txt "EXT_ADAPT_" "Checked" ext_adapt.py --representative; }
sec_ext_slots() { py_section ext-slots.txt "EXT_SLOTS_" "Checked" ext_slots.py; }
sec_ext_tld() { py_section ext-tld.txt "EXT_TLD_" "Checked" ext_tld.py; }
sec_ext_fce() { py_section ext-fce.txt "EXT_FCE_" "Checked" ext_fce.py; }
sec_ext_keypad() { py_section ext-keypad.txt "EXT_KEYPAD_" "Checked" ext_keypad.py; }   # KEYPAD-NAV
sec_ext_dbl() { py_section ext-dbl.txt "EXT_DBL_" "Checked" ext_dbl.py; }
sec_ext_wl() { py_section ext-wl.txt "WL_PAIRS_" "Checked" ext_wl.py; }
sec_ext_mirror() { py_section ext-mirror.txt "MIRROR_" "Checked" ext_mirror.py; }
sec_ext_replay() { py_section ext-replay.txt "REPLAY_" "Checked" ext_replay.py; }
sec_ext_zoom() { py_section ext-zoom.txt "ZOOM_" "Checked" ext_zoom.py; }

sec_trace() {
    echo "[TRACE.md: 1,065 functions, adapters, pseudo-intrinsics, imports]"
    "$PY" -B "$PORT/gen/trace.py" --check || FAILED=$((FAILED + 1))
}

sec_coverage() {
    not_release || return 0
    pycheck "$T/coverage.txt" "COVERAGE" "$PY" -B "$PORT/tests/coverage.py" "$OUT"
}

# ---- one section, run by testpar.py: test-mac.sh --section NAME VARIANT (CIV_ARCH from the caller) ----
if [ "${1:-}" = "--section" ]; then
    setup "$3" "${CIV_ARCH:-$(uname -m)}"
    cd "$PORT" || exit 1
    "sec_$2"
    echo "@@CY_END $2 $FAILED"
    exit "$FAILED"
fi

VARIANT=Release
ARCH="$(uname -m)"
MODE=""
while [ $# -gt 0 ]; do
    case "$1" in
        release|Release) VARIANT=Release ;;
        checked|Checked)
            VARIANT=Checked
            if [ "${2:-}" = "noobs" ]; then VARIANT=CheckedNoObs; shift; fi ;;
        asan|Asan) VARIANT=Asan ;;
        --arch) ARCH="$2"; shift ;;
        serial|parallel) MODE="$1" ;;
        *) echo "TEST_ERROR=unknown argument $1"; exit 2 ;;
    esac
    shift
done
[ -n "$MODE" ] || { [ "$VARIANT" = "Asan" ] && MODE=serial || MODE=parallel; }
setup "$VARIANT" "$ARCH"
cd "$PORT" || exit 1

[ -f "$B/gamedata/civ.exe" ] || { echo "TEST_ERROR=build/gamedata/civ.exe missing; create it from original/CIVWIN with hash verification"; exit 2; }
[ -f "$B/dosdata/CIV.EXE" ] || { echo "TEST_ERROR=build/dosdata/CIV.EXE missing; copy Civilization for DOS there with hash verification"; exit 2; }
[ -n "${WINDIR:-}" ] || echo "TEST_WARNING=build/winfonts/Fonts/vgasys.fon missing: the tests that draw SYSTEM_FONT text will fail"
for s in "$PORT"/tests/test_*.c; do
    n="$(basename "$s" .c)"
    [ -x "$OUT/$n" ] || { echo "TEST_ERROR=$n missing: build-mac.sh did not build it"; FAILED=$((FAILED + 1)); }
done
not_release && rm -f "$OUT"/coverage-*.txt

if [ "$MODE" = "serial" ]; then
    "$PY" -B "$PORT/tests/harness/testpar.py" check "$SELF" || FAILED=$((FAILED + 1))
    for s in $(grep -E "^# @section " "$SELF" | awk '{print $3}'); do
        "sec_$s"
    done
else
    # the disk guard (unit MAC0): a full run writes gigabytes of outputs; below CIV_TEST_MIN_FREE_MB (default 2048)
    # of free space on the build's volume the run stops (testpar.py ends its sections) rather than fill the disk
    "$PY" -B "$PORT/tests/harness/testpar.py" sections "$SELF" "$VARIANT" "$T/sections" &
    TP=$!
    MINFREE=$(( ${CIV_TEST_MIN_FREE_MB:-2048} * 1024 ))
    while kill -0 "$TP" 2>/dev/null; do
        if [ "$(df -k "$B" | awk 'NR==2 {print $4}')" -lt "$MINFREE" ]; then
            echo "TEST_ERROR=disk guard: less than ${CIV_TEST_MIN_FREE_MB:-2048} MB free on the build volume; the run stops"
            kill -TERM "$TP"
            FAILED=$((FAILED + 1))
            break
        fi
        sleep 5
    done
    wait "$TP"
    FAILED=$((FAILED + $?))
fi
if [ "$FAILED" -ne 0 ]; then
    echo "TESTS_FAILED=$FAILED variant=$VARIANT arch=$CIV_ARCH"
    exit 1
fi
echo "TESTS_OK variant=$VARIANT arch=$CIV_ARCH"
