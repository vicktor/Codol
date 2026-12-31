#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
core=../firmware/main
for unit in motion gravity sky; do
    cc -std=c11 -O2 -Wall -Wextra -Werror -I main "tests/test_$unit.c" "main/${unit}175.c" -lm -o "$tmp/$unit"
    "$tmp/$unit"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -I main -DCODOL_COMPANION=1 tests/test_buttons.c -o "$tmp/physical"
"$tmp/physical"
cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" tests/test_companion.c main/companion175.c main/sky175.c -o "$tmp/companion"
"$tmp/companion"
for opt in 0 1; do
    cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" -DCODOL_LIFT="$opt" \
       tests/test_lift.c main/motion175.c -o "$tmp/lift"
    "$tmp/lift"
done
for unit in scale power qmi buttons pace; do
    cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" "tests/test_$unit.c" -o "$tmp/$unit"
    "$tmp/$unit"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -DCODOL_KWS_EMBEDDED -I main -I "$core" \
   tests/test_modes.c main/settings175.c main/wake175.c "$core/kws.c" -o "$tmp/modes" -lm -lz
"$tmp/modes"
cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" tests/test_controls.c "$core/face.c" -lm -o "$tmp/controls"
"$tmp/controls"
cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" tests/test_portal.c main/portal_screen.c -lm -o "$tmp/portal"
"$tmp/portal"
printf 'typedef int esp_err_t;\n#define ESP_ERR_NOT_SUPPORTED 1\n' > "$tmp/esp_err.h"
printf '#define CONFIG_CODOL_VOICE 0\n' > "$tmp/sdkconfig.h"
cc -std=c11 -O2 -Wall -Wextra -Werror -I "$tmp" -I main -I "$core" tests/test_card.c "$core/face.c" "$core/voice.c" -lm -o "$tmp/card"
"$tmp/card"
for unit in os os02_runtime os03; do
    extra=
    if [ "$unit" = os03 ]; then extra="$core/face.c"; fi
    cc -std=c11 -O2 -Wall -Wextra -Werror -I main -I "$core" "tests/test_$unit.c" $extra main/os175.c main/companion175.c main/sky175.c -lm -o "$tmp/$unit"
    "$tmp/$unit"
done
for py in python3 python3.14 python3.13; do
    if "$py" -B -c 'import cryptography' >/dev/null 2>&1; then
        "$py" -B tests/test_instalar.py -v
        "$py" -B tests/test_firmar.py -v
        exit 0
    fi
done
echo 'Instala cryptography para probar la firma OTA.' >&2
exit 1
