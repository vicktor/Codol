#!/usr/bin/env bash
# Offline host tests. Requires JDK 17+, kotlinc, Android SDK 36 and a JVM org.json jar.
# Optional overrides: ANDROID_HOME, JAVA_HOME, KOTLINC, ORG_JSON_JAR.
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)

fail() {
    printf 'Error: %s\n' "$*" >&2
    exit 1
}

sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}
if [[ -z "$sdk" ]]; then
    sdk="$HOME/Library/Android/sdk"
    [[ -d "$sdk" ]] || sdk="$HOME/Android/Sdk"
fi
platform="$sdk/platforms/android-36/android.jar"
[[ -r "$platform" ]] || fail 'Instala Android SDK Platform 36 o configura ANDROID_HOME.'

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

# Use the Android stubs for compilation only. JVM tests need a real JSON parser.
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
src="$root/app/src/main/java/xyz/bauber/codol"
sources=("$src/Weather.kt" "$src/NotificationRelay.kt" "$src/Wire.kt" "$src/OsWire.kt")
tests=(WeatherTest NotificationPolicyTest WireTest OsWireTest)
for test in "${tests[@]}"; do
    sources+=("$root/tests/$test.kt")
done
"$compiler" -jvm-target 17 -classpath "$platform" "${sources[@]}" -include-runtime -d "$tmp/tests.jar"
for test in "${tests[@]}"; do
    "$java" -cp "$tmp/tests.jar:$json" "xyz.bauber.codol.${test}Kt"
done
