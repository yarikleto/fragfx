#!/bin/bash
set -u
cd "$(dirname "$0")/.."; export AFX_FFMPEG="$(command -v ffmpeg)"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fails=0
ok() { if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1: expected '$2', got '$3'"; fails=1; fi; }
ok "the usual formats use the commands of 0.13.0" "" "$(./build/encoder_test commands | diff - tests/ffmpeg-commands.txt)"
./build/encoder_test "$T/a.mov" 120 || fails=1
ok "120 frames" 120 "$(ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$T/a.mov")"
ok "color tags" "tv,bt709,bt709,bt709" "$(ffprobe -v error -select_streams v -show_entries stream=color_range,color_space,color_transfer,color_primaries -of csv=p=0 "$T/a.mov")"
px() { ffmpeg -v error -i "$T/a.mov" -frames:v 1 -vf "crop=2:2:100:$1,format=rgb24" -f rawvideo - | od -An -tu1 -N3 | awk 'NF==3 {print ($1>200)?"red":($3>200)?"blue":"other"}'; }
ok "top is red" red "$(px 20)"; ok "bottom is blue" blue "$(px 160)"
size() { stat -f %z "$1"; }
./build/encoder_test "$T/small.mov" 120 35 medium || fails=1
ok "a higher crf makes a smaller file" yes "$([ $(size "$T/small.mov") -lt $(size "$T/a.mov") ] && echo yes)"
ok "with the same frames" 120 "$(ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$T/small.mov")"
ffmpeg -v error -f lavfi -i "sine=1000:r=44100:d=0.4" -af "volume=0:enable='lt(t,0.2)'" -ac 2 -c:a pcm_s16le "$T/a.wav"
./build/encoder_test mux "$T/a.mov" "$T/a.wav" "$T/slow.mov" 2 5 || fails=1
ok "slow sound is as long as the video" "2.0 2.0" "$(ffprobe -v error -show_entries stream=duration -of csv=p=0 "$T/slow.mov" | awk '{printf "%s%.1f", (NR>1?" ":""), $1}')"
ok "slow sound stays with the picture" 1.0 "$(ffmpeg -hide_banner -i "$T/slow.mov" -af silencedetect=n=-40dB:d=0.5 -f null - 2>&1 | awk '/silence_end/ {printf "%.1f", $5}')"
stream() { ffprobe -v error -count_frames -select_streams v -show_entries stream=codec_name,profile,pix_fmt,nb_read_frames -of csv=p=0 "$1"; }
for kind in transparent gray; do ./build/encoder_test values $kind "$T/$kind.mov" || fails=1; done
mkdir "$T/50% far"; ./build/encoder_test values exr "$T/50% far" || fails=1
ok "transparent is ProRes 4444" "prores,4444,yuva444p12le,3" "$(stream "$T/transparent.mov")"
ok "gray is ProRes 4444" "prores,4444,yuv444p12le,3" "$(stream "$T/gray.mov")"
ok "gray values" "" "$(ffmpeg -v error -i "$T/gray.mov" -frames:v 1 -vf "format=yuv444p10le,extractplanes=y" -f rawvideo - | python3 -c '
import array, sys
v = array.array("H"); v.frombytes(sys.stdin.buffer.read())
for step in range(16):
    got, want = v[(36 if step < 8 else 12) * 64 + step % 8 * 8 + 4], 64 + step / 15 * 876
    if abs(got - want) > 1: print(step, got, want)')"
ok "transparent values" "" "$(ffmpeg -v error -i "$T/transparent.mov" -frames:v 1 -pix_fmt rgba64le -f rawvideo - | python3 -c '
import array, sys
v = array.array("H"); v.frombytes(sys.stdin.buffer.read())
for step in range(16):
    at = ((36 if step < 8 else 12) * 64 + step % 8 * 8 + 4) * 4
    for name, got, want in zip(("red", "green", "blue", "alpha"), v[at:at + 4], (65535, step * 4369, 65535 - step * 4369, step * 68 / 1023 * 65535)):
        if abs(got - want) > (65 if name == "alpha" else 100): print(step, name, got, want)')"
ok "distances are exact" "" "$(ffmpeg -v error -i "$T/50% far/000003.exr" -f rawvideo - | python3 -c '
import array, struct, sys
v = array.array("f"); v.frombytes(sys.stdin.buffer.read())
single = lambda x: struct.unpack("f", struct.pack("f", x))[0]
for step in range(16):
    got, want = v[(36 if step < 8 else 12) * 64 + step % 8 * 8 + 4], single(single(step * single(1234.567)) + single(0.001))
    if got != want: print(step, got, want)')"
for name in lossless.mkv png; do
  kind="${name%.*}"; [ $kind = png ] && { mkdir "$T/colors"; out="$T/colors"; file="$out/000001.png"; } || { out="$T/colors.mkv"; file="$out"; }
  ./build/encoder_test colors $kind "$out" || fails=1
  ffmpeg -v error -i "$file" -frames:v 1 -pix_fmt bgr24 -f rawvideo "$T/back.raw"
  ok "$kind has exactly the colors of the game" yes "$(cmp "$out.raw" "$T/back.raw" && echo yes)"; rm "$T/back.raw"
done
for kind in lossless png; do
  [ $kind = png ] && { mkdir "$T/clear"; clear="$T/clear"; a="$clear/000001.png"; } || { clear="$T/clear.mkv"; a="$clear"; }
  ./build/encoder_test values clear:$kind "$clear" || fails=1
  ok "$kind keeps transparency exactly" "" "$(ffmpeg -v error -i "$a" -frames:v 1 -pix_fmt rgba64le -f rawvideo - | python3 -c '
import array, sys
v = array.array("H"); v.frombytes(sys.stdin.buffer.read())
for step in range(16):
    at = ((36 if step < 8 else 12) * 64 + step % 8 * 8 + 4) * 4
    covers = step * 68
    want = (65535, step * 4369, 65535 - step * 4369, covers << 6 | covers >> 4)
    if tuple(v[at:at + 4]) != want: print(step, tuple(v[at:at + 4]), want)')"
done
for far in lossless:far.mkv:0 png:far:0 tga:fartga:260 bmp:farbmp:260 qtrle:far.mov:260 x264:far264.mkv:700; do
  IFS=: read kind out most <<< "$far"; file="$T/$out"
  case $kind in png|tga|bmp) mkdir "$T/$out"; file="$T/$out/000001.$kind";; esac
  ./build/encoder_test values gray:$kind "$T/$out" || fails=1
  ok "$kind has distances from black to white" "" "$(ffmpeg -v error -i "$file" -frames:v 1 -vf "scale=out_range=pc,format=gbrp16le,extractplanes=g" -f rawvideo - | python3 -c '
import array, sys
v = array.array("H"); v.frombytes(sys.stdin.buffer.read())
for step in range(16):
    got, want = v[(36 if step < 8 else 12) * 64 + step % 8 * 8 + 4], step * 4369
    if abs(got - want) > int(sys.argv[1]): print(step, got, want)' "$most")"
done
ok "one picture for each frame" "000001.exr 000002.exr 000003.exr" "$(ls "$T/50% far" | xargs)"
out=$(AFX_FFMPEG=/usr/bin/false ./build/encoder_test "$T/b.mov" 120); rc=$?
ok "failing encoder is reported" "1 error: ffmpeg failed (exit code 1)" "$rc $out"
out=$(AFX_FFMPEG=/nonexistent ./build/encoder_test "$T/c.mov"); ok "missing ffmpeg" "error: ffmpeg not found" "$out"
exit $fails
