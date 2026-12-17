#!/bin/bash
# Optional recording checks. Requires ffmpeg, ffprobe and Python 3.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/sysroot/bin:$PATH"
mkdir -p build/tests
work=$(mktemp -d "$PWD/build/tests/media.XXXXXX")
trap 'echo "FAILED  recording checks (see $work)" >&2' ERR
for name in video_modes late sdl_tear2 sdl_blend; do
	jam-cc -O2 -Isysroot/include/SDL2 "tests/known-issues/$name.c" -lSDL2 -o "$work/$name.elf"
	jam-link "$work/$name.elf" -o "$work/$name.corevm"
done
record() {
	local dir="$work/$1" name=$2
	shift 2
	mkdir "$dir"
	jam-run --out "$dir" --gas 2e9 "$work/$name.corevm" "$name" "$@" >"$dir/out" 2>"$dir/log"
	grep -q 'exited with code 0' "$dir/log"
}
record modes video_modes
record tear sdl_tear2 34
record add sdl_blend add whole
record mod sdl_blend mod whole
mkdir "$work/late"
jam-run --out "$work/late" --env JAM_VIDEO=65x49@30 "$work/late.corevm" late 2 1 >"$work/late/out" 2>"$work/late/log"
cd "$work"
python3 - <<'PY'
from pathlib import Path
import json, re, subprocess

def video(name):
    return str(Path(name, "video.mp4"))

def samples(name):
    raw = subprocess.check_output(["ffmpeg", "-v", "error", "-i", video(name), "-vf",
                                   "format=rgb24,scale=2:1:flags=neighbor", "-pix_fmt", "rgb24", "-f", "rawvideo", "-"])
    assert len(raw) >= 6 and len(raw) % 6 == 0
    return [tuple(int(x > 127) for x in raw[i:i+6]) for i in range(0, len(raw), 6)]

red, green, blue = (1,0,0), (0,1,0), (0,0,1)
modes = samples("modes")
assert modes[1:] == [green*2, red*2, red*2, red*2, blue*2, blue*2], modes
tear = samples("tear")
assert len(tear) >= 59 and set(tear) == {red*2, blue*2}, set(tear)
assert set(samples("add")) == {(1,0,1,0,1,1)}
assert set(samples("mod")) == {red + green}
streams = json.loads(subprocess.check_output(["ffprobe", "-v", "error", "-show_streams", "-of", "json", video("late")]))["streams"]
pic, audio = streams
assert (pic["width"], pic["height"]) == (196,148)
assert abs(float(pic["duration"]) - float(audio["duration"])) < 0.05
log = subprocess.check_output(["ffmpeg", "-i", video("late"), "-af", "silencedetect=n=-40dB:d=0.1",
                               "-f", "null", "-"], stderr=subprocess.STDOUT).decode()
onset = float(re.search(r"silence_end: ([0-9.]+)", log).group(1))
assert abs(onset - 2) < 0.05, onset
print("ok      palette and mode changes, frame integrity, ADD/MOD, odd dimensions and audio timing")
PY
