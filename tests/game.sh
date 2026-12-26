#!/bin/bash
# Drives a real CS:GO instance for in-game checks. State lives in build/ingame/.
#   game.sh start [game args]   launch in a small window and wait until the tool has loaded
#   game.sh cmd "command"...    run console commands
#   game.sh wait TEXT [secs]    wait until TEXT appears in this run's output
#   game.sh log                 print this run's output
#   game.sh stop                quit, and stop only the process started here
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
D="$ROOT/build/ingame"; mkdir -p "$D"
pid() { cat "$D/pid" 2>/dev/null; }
alive() { [ -n "$(pid)" ] && [[ "$(ps -o command= -p "$(pid)" 2>/dev/null)" =~ csgo_osx64|fragfx ]]; }
wait_for() { for ((i = 0; i < ${2:-45} * 4; i++)); do grep -aqF -- "$1" "$D/log" && return 0; alive || return 2; sleep 0.25; done; return 1; }
case "${1:-}" in
start) shift; alive && { echo "already running"; exit 1; }
    make -s -C "$ROOT" all || exit 1
    [[ " $* " == *" -w "* ]] || set -- -w 640 -h 480 "$@"
    "$ROOT/build/fragfx" launch -novid -windowed "$@" > "$D/log" 2>&1 < /dev/null &
    echo $! > "$D/pid"; wait_for "loaded. Type afx_version" 90 && echo "started $(pid)" || { echo "did not load"; exit 1; };;
cmd) shift; alive || { echo "not running"; exit 1; }
    python3 - "$@" <<'PY';;
import json, os, socket, sys
game = socket.socket(socket.AF_UNIX)
game.settimeout(30)
game.connect(os.path.expanduser("~/Library/Application Support/FragFX/game.socket"))
# afx_version is always answered, so its answer says that everything before it was taken.
lines = sys.argv[1:] + ["afx_version"]
game.sendall("".join(f"{i} {line}\n" for i, line in enumerate(lines)).encode())
for line in game.makefile(encoding="utf-8"):
    message = json.loads(line)
    if message.get("problem"): print(message["problem"])
    if message.get("answer") == len(lines) - 1: break
PY
wait) wait_for "$2" "${3:-45}";;
log) cat "$D/log";;
stop) alive || { echo "not running"; exit 0; }
    "$0" cmd quit; for ((i = 0; i < 60; i++)); do alive || { echo "quit cleanly"; exit 0; }; sleep 0.25; done
    kill -TERM "$(pid)"; echo "had to terminate"; exit 1;;
*) sed -n 2,7p "$0"; exit 2;;
esac
