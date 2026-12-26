#!/bin/bash
# Builds "WinMTR+.app" (universal: Apple Silicon + Intel), then a .zip and a .dmg, in macos/dist/.
# Needs Xcode 16 or later (or its command-line tools) on macOS 14+.
set -euo pipefail
cd "$(dirname "$0")"

VERSION=$(sed -n 's/.*static let version = "\(.*\)".*/\1/p' Sources/MTRCore/Basics.swift)
APP="dist/WinMTR+.app"
ARCHS=(--arch arm64 --arch x86_64)

echo "Building WinMTR+ $VERSION"
swift build -c release "${ARCHS[@]}"
BIN="$(swift build -c release "${ARCHS[@]}" --show-bin-path)/WinMTRPlus"

rm -rf dist
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BIN" "$APP/Contents/MacOS/WinMTRPlus"
sed "s/__VERSION__/$VERSION/g" Resources/Info.plist > "$APP/Contents/Info.plist"

# App icon from the 1024 px master
ICONSET="$(mktemp -d)/AppIcon.iconset"
mkdir -p "$ICONSET"
for s in 16 32 128 256 512; do
  sips -z $s $s Resources/AppIcon.png --out "$ICONSET/icon_${s}x${s}.png" >/dev/null
  sips -z $((s * 2)) $((s * 2)) Resources/AppIcon.png --out "$ICONSET/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/AppIcon.icns"

# Ad-hoc signature: required for Apple Silicon. Not notarized.
codesign --force --deep --sign - "$APP"
codesign --verify --verbose "$APP"
lipo -info "$APP/Contents/MacOS/WinMTRPlus"

ditto -c -k --keepParent "$APP" "dist/WinMTR-Plus-$VERSION-macOS.zip"

STAGE="$(mktemp -d)"
cp -R "$APP" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
hdiutil create -volname "WinMTR+ $VERSION" -srcfolder "$STAGE" -ov -format UDZO \
  "dist/WinMTR-Plus-$VERSION-macOS.dmg" >/dev/null

echo "Built:"
ls -l dist
