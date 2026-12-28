#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for test in vad kws face; do
  src="host/test_$test.c"
  if [ "$test" = face ]; then src=host/faces.c; fi
  "${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -Imain "$src" "main/$test.c" -lm -o "$tmp/$test"
  if [ "$test" = face ]; then
    "$tmp/face" >"$tmp/faces.rgb565"
    test "$(wc -c <"$tmp/faces.rgb565")" -eq 3225600
    echo "7 superficies RGB565 de 480 × 480"
  else
    "$tmp/$test"
  fi
done
