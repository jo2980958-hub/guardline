#!/bin/sh
# Make the QEMU camera clip: data/courtyard.mp4 (real footage) as an
# uncompressed 32-bit QuickTime .mov for the Sensor Framework's file_camera.
# H.264 playback is not supported there.
#
# The image's own sample (/data/share/sensor/simulator_camera.mov) is rawvideo
# with fourcc "raw ". The file_camera hands the stored bytes to camapi as
# CAMERA_FRAMETYPE_BGR8888 unchanged, and camera_defs.h defines that type as
# bytes B, G, R, A. Measured on the QNX 8.0 quick-start image: an ffmpeg "argb"
# file (bytes A, R, G, B) arrives with its channels rotated (green grass shows
# purple). So the frames are written as BGRA bytes and the sample-description
# fourcc is set to "raw " like the sample. Desktop players then show the
# colours wrong; the camera path gets them right.
#
# Full clip (40 s) at the source size, 768x576, 10 fps: about 710 MB.
# Usage: tools/make-qemu-clip.sh [out.mov]
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build-qnx-x86_64/guardline.mov}
mkdir -p "$(dirname "$OUT")"
ffmpeg -nostdin -loglevel error -y -i data/courtyard.mp4 -t "${CLIP_SECONDS:-40}" -an \
    -vf scale=${CLIP_SIZE:-768:576},fps=10 -c:v rawvideo -pix_fmt bgra "$OUT"
python3 -I - "$OUT" <<'EOF'
import sys
p = sys.argv[1]
with open(p, "r+b") as f:  # ffmpeg writes the moov box (with stsd) at the end
    size = f.seek(0, 2)
    base = max(0, size - (1 << 16))
    f.seek(base)
    tail = f.read()
    i = tail.find(b"stsd")
    j = tail.find(b"BGRA", i)
    if i < 0 or j < 0 or j - i > 64:
        sys.exit("no BGRA sample description found in " + p)
    f.seek(base + j)
    f.write(b"raw ")
EOF
ls -l "$OUT"
