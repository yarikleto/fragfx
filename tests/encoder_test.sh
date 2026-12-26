#!/bin/bash
# Checks frame count, orientation, color tags, slowed sound and encoder failure.
set -u
cd "$(dirname "$0")/.."; export AFX_FFMPEG="$(command -v ffmpeg)"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fails=0
ok() { if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1: expected '$2', got '$3'"; fails=1; fi; }
./build/encoder_test "$T/a.mov" 120 || fails=1
ok "120 frames" 120 "$(ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$T/a.mov")"
ok "color tags" "tv,bt709,bt709,bt709" "$(ffprobe -v error -select_streams v -show_entries stream=color_range,color_space,color_transfer,color_primaries -of csv=p=0 "$T/a.mov")"
px() { ffmpeg -v error -i "$T/a.mov" -frames:v 1 -vf "crop=2:2:100:$1,format=rgb24" -f rawvideo - | od -An -tu1 -N3 | awk 'NF==3 {print ($1>200)?"red":($3>200)?"blue":"other"}'; }
ok "top is red" red "$(px 20)"; ok "bottom is blue" blue "$(px 160)"
size() { stat -f %z "$1"; }
./build/encoder_test "$T/small.mov" 120 35 medium || fails=1
ok "a higher crf makes a smaller file" yes "$([ $(size "$T/small.mov") -lt $(size "$T/a.mov") ] && echo yes)"
ok "with the same frames" 120 "$(ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$T/small.mov")"
# 0.4 seconds of the match, silent in the first half, become 2 seconds.
ffmpeg -v error -f lavfi -i "sine=1000:r=44100:d=0.4" -af "volume=0:enable='lt(t,0.2)'" -ac 2 -c:a pcm_s16le "$T/a.wav"
./build/encoder_test mux "$T/a.mov" "$T/a.wav" "$T/slow.mov" 2 5 || fails=1
ok "slow sound is as long as the video" "2.0 2.0" "$(ffprobe -v error -show_entries stream=duration -of csv=p=0 "$T/slow.mov" | awk '{printf "%s%.1f", (NR>1?" ":""), $1}')"
ok "slow sound stays with the picture" 1.0 "$(ffmpeg -hide_banner -i "$T/slow.mov" -af silencedetect=n=-40dB:d=0.5 -f null - 2>&1 | awk '/silence_end/ {printf "%.1f", $5}')"
out=$(AFX_FFMPEG=/usr/bin/false ./build/encoder_test "$T/b.mov" 120); rc=$?
ok "failing encoder is reported" "1 error: ffmpeg failed (exit code 1)" "$rc $out"
out=$(AFX_FFMPEG=/nonexistent ./build/encoder_test "$T/c.mov"); ok "missing ffmpeg" "error: ffmpeg not found" "$out"
exit $fails
