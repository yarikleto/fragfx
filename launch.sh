#!/bin/bash
# Starts CS:GO (Steam app 4465480) with afx-mac loaded. Extra arguments go to the game.
# Always uses -insecure: the game cannot join VAC-secured servers in this mode.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
GAME_DIR="${GAME_DIR:-$HOME/Library/Application Support/Steam/steamapps/common/csgo legacy}"
LIB="$HERE/build/libafx.dylib"

[ -x "$GAME_DIR/csgo_osx64" ] || { echo "CS:GO not found in: $GAME_DIR (set GAME_DIR)" >&2; exit 1; }
[ -f "$LIB" ] || { echo "Run 'make' first." >&2; exit 1; }
pgrep -xq steam_osx || { echo "Start Steam and sign in first." >&2; exit 1; }
if pgrep -xq csgo_osx64; then echo "CS:GO is already running; close it first." >&2; exit 1; fi

ulimit -n 2048
cd "$GAME_DIR"
export SteamAppId=4465480 SteamGameId=4465480
export DYLD_LIBRARY_PATH="$GAME_DIR/bin:$GAME_DIR/bin/osx64"
export DYLD_INSERT_LIBRARIES="$LIB${AFX_EXTRA_LIBS:+:$AFX_EXTRA_LIBS}" # AFX_EXTRA_LIBS: used by tests/game.sh
exec ./csgo_osx64 -steam -insecure "$@"
