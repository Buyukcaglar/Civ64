#!/bin/bash
# package-mac.sh - the macOS release of civ64 (unit MAC4, docs/verify/BRIEF-mac.md): a universal Civ64.app (arm64 and
# x86_64, macOS 13 or later), signed with the user's Developer ID, notarized by Apple and stapled, in a signed disk
# image.  Distributed outside the Mac App Store (decision of 2026-10-22).
#
#     claude/port/package-mac.sh [--no-notarize] [--out <dir>]
#
# Steps: build-mac.sh release for arm64 and for x86_64 (the generation steps once); the two executables joined with
# lipo into one Civ64.app (the arm64 build's bundle); the no-DOS-bytes scan of both builds (gen/dos/nodos.py); the
# signature: codesign --options runtime --timestamp with "Developer ID Application: YOUR NAME (TEAMID)"
# (CIV64_SIGN_IDENTITY overrides), no entitlements (the port runs translated C: no JIT, no library validation
# exception); verified with codesign --verify --deep --strict; the disk image (hdiutil, UDZO) with the application,
# a link to /Applications, READ-FIRST.txt, units.ini and README-units.txt, signed the same way; notarytool submit --wait with the keychain profile
# civ64-notary (CIV64_NOTARY_PROFILE overrides), then stapler staple on the image and the application; the
# Gatekeeper checks (spctl) on the stapled application and image.  Outputs in build/macos/release/ (or --out):
# Civ64.app, Civ64-<version>-macOS.dmg and Civ64-<version>-macOS.zip (the stapled app, the text files and
# launcher-support/recomplauncher.json, for RecompLauncher), their SHA-256, the notary log.  Ends with PACKAGE_OK or
# PACKAGE_ERROR=...
set -euo pipefail

PORT="$(cd "$(dirname "$0")" && pwd)"
B="$PORT/build"
OUT="$B/macos/release"
NOTARIZE=1
IDENTITY="${CIV64_SIGN_IDENTITY:-Developer ID Application: YOUR NAME (TEAMID)}"
PROFILE="${CIV64_NOTARY_PROFILE:-civ64-notary}"
while [ $# -gt 0 ]; do
    case "$1" in
        --no-notarize) NOTARIZE="" ;;
        --out) OUT="$2"; shift ;;
        *) echo "PACKAGE_ERROR=unknown argument $1"; exit 2 ;;
    esac
    shift
done
VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$PORT/macos/Info.plist")"
DMG_NAME="Civ64-$VERSION-macOS"
mkdir -p "$OUT"

echo "[build arm64]"
"$PORT/build-mac.sh" release --arch arm64 | tail -1
echo "[build x86_64]"
"$PORT/build-mac.sh" release --arch x86_64 --nogen | tail -1

echo "[universal application]"
APP="$OUT/Civ64.app"
rm -rf "$APP"
cp -R "$B/macos/arm64/Release/Civ64.app" "$APP"
lipo -create -output "$APP/Contents/MacOS/civ64" "$B/macos/arm64/Release/Civ64.app/Contents/MacOS/civ64" \
    "$B/macos/x86_64/Release/Civ64.app/Contents/MacOS/civ64"
lipo -info "$APP/Contents/MacOS/civ64"

echo "[no DOS or original bytes in the builds]"
python3 -B "$PORT/gen/dos/nodos.py" check --variant Release | grep -a "^NODOS_" || { echo "PACKAGE_ERROR=nodos"; exit 1; }

echo "[signature]"
codesign --force --options runtime --timestamp --sign "$IDENTITY" "$APP"
codesign --verify --deep --strict --verbose=2 "$APP"
codesign --display --verbose=2 "$APP" 2>&1 | grep -E "^(Authority|TeamIdentifier|Runtime|Timestamp)" || true

echo "[disk image]"
STAGE="$OUT/dmg-stage"
rm -rf "$STAGE" "$OUT/$DMG_NAME.dmg"
mkdir -p "$STAGE"
cp -R "$APP" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
cp "$PORT/macos/READ-FIRST.txt" "$STAGE/READ-FIRST.txt"
cp "$PORT/macos/units.ini" "$STAGE/units.ini"                  # UNITS-64: the original values, to edit (1.3.1)
cp "$PORT/macos/README-units.txt" "$STAGE/README-units.txt"
if ! hdiutil create -volname "Civ64 $VERSION" -srcfolder "$STAGE" -fs HFS+ -format UDZO -imagekey zlib-level=9 \
    -ov "$OUT/$DMG_NAME.dmg" >/dev/null; then
    # "Resource busy": another service (seen 2026-10-24: CoreSimulator shutting down) refuses the temporary volume's
    # unmount.  The same image the long way: a blank read-write image, the files copied in, a forced detach, converted.
    echo "hdiutil create -srcfolder failed; blank image, ditto, detach -force, convert"
    RW="$OUT/$DMG_NAME-rw.dmg"
    MNT="$OUT/dmg-mnt"
    rm -rf "$RW" "$MNT" "$OUT/$DMG_NAME.dmg"
    KB="$(du -sk "$STAGE" | cut -f1)"
    hdiutil create -size "$((KB + 16384))k" -fs HFS+ -volname "Civ64 $VERSION" -layout NONE -ov "$RW" >/dev/null
    DEV="$(hdiutil attach -nobrowse -noverify -noautoopen -mountpoint "$MNT" "$RW" | tail -1 | awk '{print $1}')"
    ditto "$STAGE" "$MNT"
    hdiutil detach "$DEV" >/dev/null 2>&1 || hdiutil detach -force "$DEV" >/dev/null
    hdiutil convert "$RW" -format UDZO -imagekey zlib-level=9 -o "$OUT/$DMG_NAME.dmg" >/dev/null
    rm -rf "$RW" "$MNT"
fi
rm -rf "$STAGE"
codesign --force --timestamp --sign "$IDENTITY" "$OUT/$DMG_NAME.dmg"

if [ -n "$NOTARIZE" ]; then
    echo "[notarization]"
    xcrun notarytool submit "$OUT/$DMG_NAME.dmg" --keychain-profile "$PROFILE" --wait --timeout 60m \
        --output-format json > "$OUT/notary-submit.json"
    cat "$OUT/notary-submit.json"; echo
    ID="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["id"])' "$OUT/notary-submit.json")"
    STATUS="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["status"])' "$OUT/notary-submit.json")"
    xcrun notarytool log "$ID" --keychain-profile "$PROFILE" "$OUT/notary-log.json" >/dev/null 2>&1 || true
    if [ "$STATUS" != "Accepted" ]; then
        echo "PACKAGE_ERROR=notarization $STATUS (log: $OUT/notary-log.json)"
        exit 1
    fi
    xcrun stapler staple "$OUT/$DMG_NAME.dmg"
    xcrun stapler staple "$APP"
    echo "[Gatekeeper]"
    spctl --assess --type execute --verbose=2 "$APP"
    spctl --assess --type open --context context:primary-signature --verbose=2 "$OUT/$DMG_NAME.dmg"
fi

echo "[zip for RecompLauncher]"
# LAUNCHERS (Mac, 2026-11-26): RecompLauncher installs a zip, never a disk image, and reads recomplauncher.json beside
# the application.  The stapled application (the image's, plus its ticket), the image's text files and the manifest,
# all at the top; ditto keeps the bundle's links and modes.  The file next to the .app does not touch its signature.
ZSTAGE="$OUT/zip-stage"
rm -rf "$ZSTAGE" "$OUT/$DMG_NAME.zip"
mkdir -p "$ZSTAGE"
ditto "$APP" "$ZSTAGE/Civ64.app"
cp "$PORT/macos/READ-FIRST.txt" "$PORT/macos/units.ini" "$PORT/macos/README-units.txt" "$ZSTAGE/"
cp "$PORT/launcher-support/recomplauncher.json" "$ZSTAGE/recomplauncher.json"
ditto -c -k --norsrc --noextattr "$ZSTAGE" "$OUT/$DMG_NAME.zip"
rm -rf "$ZSTAGE"

(cd "$OUT" && shasum -a 256 "$DMG_NAME.dmg" > "$DMG_NAME.dmg.sha256" && cat "$DMG_NAME.dmg.sha256")
(cd "$OUT" && shasum -a 256 "$DMG_NAME.zip" > "$DMG_NAME.zip.sha256" && cat "$DMG_NAME.zip.sha256")
ls -la "$OUT/$DMG_NAME.dmg" "$OUT/$DMG_NAME.zip"
echo "PACKAGE_OK $OUT/$DMG_NAME.dmg"
