#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -Imain -I../firmware/main tests/panel.c ../firmware/main/face.c -lm -o "$tmp/panel"
"$tmp/panel"
