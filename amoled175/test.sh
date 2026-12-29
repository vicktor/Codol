#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
core=../firmware/main
for unit in motion gravity; do
    cc -std=c11 -O2 -Wall -Wextra -Werror -I main "tests/test_$unit.c" "main/${unit}175.c" -lm -o "$tmp/$unit"
    "$tmp/$unit"
done
for opt in 0 1; do
    cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" -DCODOL_LIFT="$opt" \
       tests/test_lift.c main/motion175.c -o "$tmp/lift"
    "$tmp/lift"
done
for unit in scale power qmi; do
    cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" "tests/test_$unit.c" -o "$tmp/$unit"
    "$tmp/$unit"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -DCODOL_KWS_EMBEDDED -I main -I "$core" \
   tests/test_modes.c main/settings175.c main/wake175.c "$core/kws.c" -o "$tmp/modes" -lm -lz
"$tmp/modes"
cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" tests/test_controls.c "$core/face.c" -lm -o "$tmp/controls"
"$tmp/controls"
python3 -B tests/test_instalar.py -v
