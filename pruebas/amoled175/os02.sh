#!/usr/bin/env bash
# Exact device raster, then 4x4 RGB contact sheet. Requires C11 and ffmpeg.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
src=../../amoled175/main
cc -std=c11 -O2 -Wall -Wextra -Werror -I "$src" -I ../../firmware/main os02.c \
    "$src/os175.c" "$src/companion175.c" "$src/sky175.c" -o "$tmp/os02"
"$tmp/os02" | ffmpeg -y -loglevel error -f rawvideo -pixel_format rgb24 \
    -video_size 1864x1864 -i pipe:0 -vf scale=1200:1200:flags=lanczos \
    -frames:v 1 "$tmp/OS02.png"
mv "$tmp/OS02.png" OS02.png
