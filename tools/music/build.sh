#!/bin/sh
# Builds music/music.bin, the image for the firmware's audio partition, from a tracker module.
#
#   tools/music/build.sh [module]        default module: music/song.xm
#
# Needs libxmp (brew install libxmp), a C compiler, ffmpeg and Python 3. The module is rendered to
# 22.05 kHz mono, band-limited and compressed to 4-bit IMA ADPCM (about 11 KB/s), so four minutes
# fit the 3.3 MB audio partition. Write the result to the board with: pio run -t uploadmusic
set -e
cd "$(dirname "$0")/../.."
MODULE="${1:-music/song.xm}"
RATE=22050
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

PREFIX="$(brew --prefix libxmp 2>/dev/null || echo /usr/local)"
cc -O2 -I"$PREFIX/include" -L"$PREFIX/lib" tools/music/render.c -lxmp -o "$WORK/render"
"$WORK/render" "$MODULE" "$RATE" "$WORK/song.raw"
ffmpeg -loglevel error -y -f s16le -ar "$RATE" -ac 1 -i "$WORK/song.raw" \
    -af "highpass=f=90,volume=0.8,alimiter=limit=0.92" \
    -c:a adpcm_ima_wav -block_size 1024 "$WORK/song.wav"
python3 tools/music/pack.py "$WORK/song.wav" music/music.bin
