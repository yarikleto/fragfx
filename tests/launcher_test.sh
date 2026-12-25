#!/bin/bash
# Checks the launcher's failure cases and the library's -insecure guard. Never opens the game window.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REAL_GAME_DIR="${GAME_DIR:-$HOME/Library/Application Support/Steam/steamapps/common/csgo legacy}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
fails=0

# Fake pgrep: reports only the processes listed in $RUNNING. Fake game: prints how it was started.
mkdir -p "$TMP/bin" "$TMP/game dir"
printf '#!/bin/bash\nfor p in $RUNNING; do [ "$p" = "${@: -1}" ] && exit 0; done\nexit 1\n' > "$TMP/bin/pgrep"
printf '#!/bin/bash\necho "args=$* app=$SteamAppId"\n' > "$TMP/game dir/csgo_osx64"
chmod +x "$TMP/bin/pgrep" "$TMP/game dir/csgo_osx64"

check() { # name, expected exit (0 or fail), expected text, actual exit, output
    local ok=1
    if [ "$2" = 0 ]; then [ "$4" -eq 0 ] || ok=0; else [ "$4" -ne 0 ] || ok=0; fi
    [[ "$5" == *"$3"* ]] || ok=0
    if [ $ok = 1 ]; then echo "PASS $1"; else echo "FAIL $1 (exit $4): $5"; fails=$((fails + 1)); fi
}
launch() { PATH="$TMP/bin:$PATH" RUNNING="$1" GAME_DIR="$2" "$ROOT/launch.sh" "${@:3}" 2>&1; }

out=$(launch "" "$TMP/game dir");                      check "Steam closed" fail "Start Steam" $? "$out"
out=$(launch "steam_osx" "$TMP/missing");              check "game missing" fail "$TMP/missing" $? "$out"
out=$(launch "steam_osx csgo_osx64" "$TMP/game dir");  check "already running" fail "already running" $? "$out"
out=$(launch "steam_osx" "$TMP/game dir" +map de_dust2)
check "arguments and app ID" 0 "args=-steam -insecure +map de_dust2 app=4465480" $? "$out"

out=$(cd "$REAL_GAME_DIR" && DYLD_LIBRARY_PATH="$REAL_GAME_DIR/bin:$REAL_GAME_DIR/bin/osx64" \
      DYLD_INSERT_LIBRARIES="$ROOT/build/libafx.dylib" ./csgo_osx64 -steam 2>&1)
check "library refuses without -insecure" fail "must be started with -insecure" $? "$out"

[ $fails = 0 ]
