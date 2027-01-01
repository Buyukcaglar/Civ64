#!/bin/bash
# run-scenario.sh - the macOS twin of run-scenario.cmd (unit MAC0): a scripted headless game scenario.
#     tests/harness/run-scenario.sh VARIANT RUNID SCRIPT MS [harness options...]
# The same run directory build/run/RUNID, outputs build/harness/game/RUNID (run.log, snapshots, console.txt),
# frame dumps build/frames/RUNID (every present from 440 on), allowlist build/cache/oob-allowlist.txt and
# CIV_DUMP_STEP as run-scenario.cmd; the harness is build-mac.sh's (hostbin.py: build/macos/<arch>/VARIANT).
HERE="$(cd "$(dirname "$0")" && pwd)"
PORT="$(cd "$HERE/../.." && pwd)"
B="$PORT/build"
if [ $# -lt 4 ]; then
    echo "usage: run-scenario.sh VARIANT RUNID SCRIPT MS [harness options...]"
    exit 2
fi
VARIANT="$1"; RUNID="$2"; SCRIPT="$3"; MS="$4"
shift 4
ARCH="${CIV_ARCH:-$(uname -m)}"
mkdir -p "$B/run" "$B/harness/game" "$B/frames/$RUNID"   # the harness makes only the last level
"$B/macos/$ARCH/$VARIANT/civ_harness" --gamedata "$B/gamedata" --run "$B/run/$RUNID" --out "$B/harness/game/$RUNID" \
    --datetime "1992-01-01 12:00:00" --core game --max-steps 900000000 --max-virtual-ms "$MS" --script "$HERE/$SCRIPT" \
    --dump-frames "$B/frames/$RUNID" --dump-step "${CIV_DUMP_STEP:-1}" --dump-from 440 \
    --oob-allowlist "$B/cache/oob-allowlist.txt" "$@" > "$B/harness/game/$RUNID.console.txt" 2>&1
RC=$?
echo "exit $RC"
exit $RC
