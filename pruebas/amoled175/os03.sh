#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
board=../../amoled175/main
core=../../firmware/main
printf 'typedef int esp_err_t;\n' > "$tmp/esp_err.h"
cc -std=c11 -O2 -Wall -Wextra -Werror -I "$tmp" -I "$board" -I "$core" os03.c \
  "$core/face.c" "$board/companion175.c" "$board/sky175.c" -lm -o "$tmp/os03"
"$tmp/os03" | ffmpeg -y -loglevel error -f rawvideo -pixel_format rgb24 \
  -video_size 1470x502 -i pipe:0 -frames:v 1 "$tmp/OS03.png"
mv "$tmp/OS03.png" OS03.png
