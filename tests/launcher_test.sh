#!/bin/bash
# Checks `fragfx launch` and `fragfx doctor`, and the library's -insecure guard. Never opens the game window.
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
launch() { PATH="$TMP/bin:$PATH" RUNNING="$1" GAME_DIR="$2" "$ROOT/build/fragfx" "${@:3}" 2>&1; }

out=$(launch "" "$TMP/game dir" launch);                      check "Steam closed" fail "Start Steam" $? "$out"
out=$(launch "steam_osx" "$TMP/missing" launch);              check "game missing" fail "$TMP/missing" $? "$out"
out=$(launch "steam_osx csgo_osx64" "$TMP/game dir" launch);  check "already running" fail "already running" $? "$out"
out=$(launch "steam_osx" "$TMP/game dir" launch -w 1920 -h 1080 +map de_dust2)
check "arguments and app ID" 0 "args=-steam -insecure -w 1920 -h 1080 +map de_dust2 app=4465480" $? "$out"

mkdir "$TMP/alone" && cp "$ROOT/build/fragfx" "$TMP/alone/" && ln -s "$ROOT/build/fragfx" "$TMP/link"
out=$(PATH="$TMP/bin:$PATH" RUNNING=steam_osx GAME_DIR="$TMP/game dir" "$TMP/alone/fragfx" launch 2>&1)
check "game library missing" fail "$TMP/alone/libafx.dylib is missing" $? "$out"
out=$(PATH="$TMP/bin:$PATH" RUNNING=steam_osx GAME_DIR="$TMP/game dir" "$TMP/link" launch 2>&1)
check "started through a link" 0 "args=-steam -insecure" $? "$out"
check "version from Makefile" 0 "fragfx $(sed -n 's/^VERSION *:= *//p' "$ROOT/Makefile")" 0 "$("$ROOT/build/fragfx" --version)"

out=$(AFX_FFMPEG=/usr/bin/true launch "steam_osx" "$TMP/game dir" doctor)
check "doctor: ready" 0 "/usr/bin/true" $? "$out"
[[ "$out" != *PROBLEM* ]]; check "doctor: no problems" 0 "" $? "$out"
out=$(AFX_FFMPEG=/nonexistent launch "" "$TMP/game dir" doctor)
check "doctor: Steam and ffmpeg missing" fail "AFX_FFMPEG is set to /nonexistent" $? "$out"
check "doctor: every problem is shown" fail "Start Steam" 1 "$out"

out=$(cd "$REAL_GAME_DIR" && DYLD_LIBRARY_PATH="$REAL_GAME_DIR/bin:$REAL_GAME_DIR/bin/osx64" \
      DYLD_INSERT_LIBRARIES="$ROOT/build/libafx.dylib" ./csgo_osx64 -steam 2>&1)
check "library refuses without -insecure" fail "must be started with -insecure" $? "$out"

[ $fails = 0 ]
