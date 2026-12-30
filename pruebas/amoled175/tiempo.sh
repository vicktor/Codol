#!/usr/bin/env bash
# Requires a little-endian host, C11 and ffmpeg with libx264.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
src=../../amoled175/main
cc -std=c11 -O2 -Wall -Wextra -Werror -I "$src" -I ../../firmware/main tiempo.c \
    "$src/companion175.c" "$src/sky175.c" -o "$tmp/tiempo"
mkdir -p build
"$tmp/tiempo" | ffmpeg -y -loglevel error -f rawvideo -pixel_format rgb565be \
    -video_size 466x466 -framerate 15 -i pipe:0 -an -c:v libx264 -pix_fmt yuv420p \
    -crf 18 -movflags +faststart build/Tiempo-Codol-175.mp4
