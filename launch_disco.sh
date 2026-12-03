#!/bin/bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
DYLIB="$ROOT_DIR/build/libDiscoMultiLang.dylib"
GAME_BIN="$HOME/Library/Application Support/Steam/steamapps/common/Disco Elysium/disco.app/Contents/MacOS/Disco Elysium"

if [[ ! -f "$DYLIB" ]]; then
    echo "Plugin not built yet, building now..."
    "$ROOT_DIR/build.sh"
fi

echo "Launching Disco Elysium with DiscoMultiLang plugin..."
echo "Log file: $HOME/Library/Application Support/DiscoMultiLang/plugin.log"
echo "Config:   $HOME/Library/Application Support/DiscoMultiLang/config.json"

DYLD_INSERT_LIBRARIES="$DYLIB" exec "$GAME_BIN" "$@"
