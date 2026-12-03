#!/bin/bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$ROOT_DIR/build"
mkdir -p "$BUILD_DIR"

SOURCES=(
    "$ROOT_DIR/src/disco_bridge.mm"
    "$ROOT_DIR/src/hotkey_config.mm"
    "$ROOT_DIR/src/overlay_ui.mm"
    "$ROOT_DIR/src/plugin_main.mm"
)

COMMON_FLAGS=(
    -dynamiclib
    -std=c++17
    -fobjc-arc
    -O2
    -Wall
    -Wextra
    -Wno-unused-parameter
    -mmacosx-version-min=11.0
    -framework Foundation
    -framework AppKit
    -framework QuartzCore
    -framework Carbon
)

echo "[1/4] Compiling arm64 slice..."
/usr/bin/clang++ -arch arm64 "${COMMON_FLAGS[@]}" "${SOURCES[@]}" \
    -o "$BUILD_DIR/libDiscoMultiLang_arm64.dylib"

echo "[2/4] Compiling x86_64 slice..."
/usr/bin/clang++ -arch x86_64 "${COMMON_FLAGS[@]}" "${SOURCES[@]}" \
    -o "$BUILD_DIR/libDiscoMultiLang_x86_64.dylib"

echo "[3/4] Creating Universal dylib and ad-hoc signing..."
/usr/bin/lipo -create \
    "$BUILD_DIR/libDiscoMultiLang_arm64.dylib" \
    "$BUILD_DIR/libDiscoMultiLang_x86_64.dylib" \
    -output "$BUILD_DIR/libDiscoMultiLang.dylib"

rm -f "$BUILD_DIR/libDiscoMultiLang_arm64.dylib" "$BUILD_DIR/libDiscoMultiLang_x86_64.dylib"
/usr/bin/codesign --force --sign - "$BUILD_DIR/libDiscoMultiLang.dylib"

echo "[4/4] Compiling Universal Steam launcher wrapper..."
LAUNCHER_FLAGS=(
    -std=c++17
    -fobjc-arc
    -O2
    -Wall
    -Wextra
    -mmacosx-version-min=11.0
    -framework Foundation
)
/usr/bin/clang++ -arch arm64 "${LAUNCHER_FLAGS[@]}" "$ROOT_DIR/src/steam_launcher.mm" \
    -o "$BUILD_DIR/disco_steam_launcher_arm64"
/usr/bin/clang++ -arch x86_64 "${LAUNCHER_FLAGS[@]}" "$ROOT_DIR/src/steam_launcher.mm" \
    -o "$BUILD_DIR/disco_steam_launcher_x86_64"
/usr/bin/lipo -create \
    "$BUILD_DIR/disco_steam_launcher_arm64" \
    "$BUILD_DIR/disco_steam_launcher_x86_64" \
    -output "$BUILD_DIR/disco_steam_launcher"
rm -f "$BUILD_DIR/disco_steam_launcher_arm64" "$BUILD_DIR/disco_steam_launcher_x86_64"
/usr/bin/codesign --force --sign - "$BUILD_DIR/disco_steam_launcher"

echo ""
echo "Build succeeded:"
file "$BUILD_DIR/libDiscoMultiLang.dylib"
file "$BUILD_DIR/disco_steam_launcher"
ls -lh "$BUILD_DIR/libDiscoMultiLang.dylib" "$BUILD_DIR/disco_steam_launcher"
