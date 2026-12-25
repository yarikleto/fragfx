#!/bin/bash
# Checks frame count, orientation, color tags and encoder failure.
set -u
cd "$(dirname "$0")/.."; export AFX_FFMPEG="$(command -v ffmpeg)"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fails=0
ok() { if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1: expected '$2', got '$3'"; fails=1; fi; }
./build/encoder_test "$T/a.mov" 120 || fails=1
ok "120 frames" 120 "$(ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$T/a.mov")"
ok "color tags" "tv,bt709,bt709,bt709" "$(ffprobe -v error -select_streams v -show_entries stream=color_range,color_space,color_transfer,color_primaries -of csv=p=0 "$T/a.mov")"
px() { ffmpeg -v error -i "$T/a.mov" -frames:v 1 -vf "crop=2:2:100:$1,format=rgb24" -f rawvideo - | od -An -tu1 -N3 | awk 'NF==3 {print ($1>200)?"red":($3>200)?"blue":"other"}'; }
ok "top is red" red "$(px 20)"; ok "bottom is blue" blue "$(px 160)"
out=$(AFX_FFMPEG=/usr/bin/false ./build/encoder_test "$T/b.mov" 120); rc=$?
ok "failing encoder is reported" "1 error: ffmpeg failed (exit code 1)" "$rc $out"
out=$(AFX_FFMPEG=/nonexistent ./build/encoder_test "$T/c.mov"); ok "missing ffmpeg" "error: ffmpeg not found" "$out"
exit $fails
