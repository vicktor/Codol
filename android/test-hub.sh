#!/usr/bin/env bash
# Offline Kotlin tests of account, QR, Hub and OTA contracts. Set ZXING_JAR when Gradle cache is empty.
# Optional overrides: JAVA_HOME, KOTLINC, ORG_JSON_JAR, ZXING_JAR.
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)

fail() {
    printf 'Error: %s\n' "$*" >&2
    exit 1
}

studio=${ANDROID_STUDIO_HOME:-"/Applications/Android Studio.app/Contents"}
if [[ -z "${JAVA_HOME:-}" ]]; then
    for jdk in "$studio/jbr/Contents/Home" "$studio/jbr"; do
        if [[ -x "$jdk/bin/java" ]]; then
            export JAVA_HOME="$jdk"
            break
        fi
    done
fi
java=${JAVA_HOME:+$JAVA_HOME/bin/java}
java=${java:-$(command -v java || true)}
[[ -x "$java" ]] || fail 'Configura JAVA_HOME con un JDK 17 o superior.'
compiler=${KOTLINC:-$(command -v kotlinc || true)}
compiler=${compiler:-"$studio/plugins/Kotlin/kotlinc/bin/kotlinc"}
[[ -x "$compiler" ]] || fail 'Configura KOTLINC con la ruta al ejecutable kotlinc.'

# JVM tests need a real JSON parser.
json=${ORG_JSON_JAR:-}
if [[ -z "$json" ]]; then
    cache="${GRADLE_USER_HOME:-$HOME/.gradle}/caches/modules-2/files-2.1/org.json/json"
    for candidate in "$cache"/*/*/json-*.jar; do
        if [[ ${candidate##*/} =~ ^json-[0-9]{8}\.jar$ && -r "$candidate" ]]; then
            json="$candidate"
        fi
    done
fi
[[ -f "$json" && -r "$json" ]] || fail 'Configura ORG_JSON_JAR con un JAR local de org.json:json.'

tmp=$(mktemp -d "${TMPDIR:-/tmp}/codol-android.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
zxing=${ZXING_JAR:-}
if [[ -z "$zxing" ]]; then
    cache="${GRADLE_USER_HOME:-$HOME/.gradle}/caches/modules-2/files-2.1/com.google.zxing/core/3.5.4"
    for candidate in "$cache"/*/core-3.5.4.jar; do
        if [[ -r "$candidate" ]]; then zxing="$candidate"; fi
    done
fi
[[ -f "$zxing" && -r "$zxing" ]] || fail 'Configura ZXING_JAR con el JAR local de com.google.zxing:core:3.5.4.'
src="$root/app/src/main/java/xyz/bauber/codol"
"$compiler" -jvm-target 17 -classpath "$json:$zxing" "$src/HubProtocol03.kt" "$src/HubHttp03.kt" \
    "$root/tests/Hub03Test.kt" -include-runtime -d "$tmp/hub.jar"
"$java" -cp "$tmp/hub.jar:$json:$zxing" xyz.bauber.codol.Hub03TestKt "$tmp"
if command -v cc >/dev/null && command -v python3 >/dev/null; then
    cc -std=c11 -Wall -Wextra -Werror -I "$root/../amoled175/main" -x c -o "$tmp/wire" - <<'C'
#include <stdio.h>
#include "wire02.h"
int main(void) {
    uint8_t b[V2_SIZE];
    for (unsigned i=0;i<97;i++) {
        if (fread(b,1,sizeof b,stdin)!=sizeof b || !wire02_command(b)) return 1;
        if (i<96 && (b[0]!='K' || b[1]!=i/32 || b[8]!=i/8%4 || b[9]!=i%2 ||
                     b[10]!=(i%4==3) || b[11]!=i/4%2)) return 1;
        if (i==96 && b[0]!='H') return 1;
        b[19]=1;
        if (wire02_command(b)) return 1;
    }
    return getchar()!=EOF;
}
C
    "$tmp/wire" < "$tmp/wire.bin"
    python3 -B - "$root/../amoled175" "$tmp/envelope.bin" <<'PY'
import sys, pathlib
sys.path.insert(0,sys.argv[1])
from firmar import image_version
assert image_version(pathlib.Path(sys.argv[2]).read_bytes()[64:]) == "20261231"
print("Interop OK · 97 tramas BLE y lectura de la versión con firmar.py")
PY
fi
