#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for test in vad kws face halo pelusa viseme output_meter; do
  impl="main/$test.c"
  src="host/test_$test.c"
  if [ "$test" = output_meter ]; then impl=main/viseme.c; fi
  if [ "$test" = face ]; then src=host/faces.c; fi
  if [ "$test" = halo ] || [ "$test" = pelusa ]; then impl=main/face.c; fi
  "${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -Imain "$src" "$impl" -lm -o "$tmp/$test"
  if [ "$test" = face ]; then
    "$tmp/face" >"$tmp/faces.rgb565"
    test "$(wc -c <"$tmp/faces.rgb565")" -eq 3225600
    echo "7 superficies RGB565 de 480 × 480"
  else
    "$tmp/$test"
  fi
done
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -Imain \
  -DCODOL_KWS_INTERACTIVE host/test_review.c main/kws.c -lm -o "$tmp/review"
"$tmp/review"
