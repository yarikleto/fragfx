#!/bin/bash
# Checks that the library refuses to load into the real game without -insecure. Never opens the game window.
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$GAME_DIR" || exit 1
out=$(DYLD_LIBRARY_PATH="$GAME_DIR/bin:$GAME_DIR/bin/osx64" DYLD_INSERT_LIBRARIES="$ROOT/build/libafx.dylib" \
      ./csgo_osx64 -steam 2>&1); code=$?
if [ $code -ne 0 ] && [[ "$out" == *"must be started with -insecure"* ]]; then echo "PASS library refuses without -insecure"
else echo "FAIL library refuses without -insecure (exit $code): $out"; exit 1; fi
