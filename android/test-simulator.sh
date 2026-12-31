#!/usr/bin/env bash
# Build the same JNI library with a desktop JDK; no Android device or audio required.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [[ -z "${JAVA_HOME:-}" && -x /usr/libexec/java_home ]]; then export JAVA_HOME=$(/usr/libexec/java_home); fi
sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-"$HOME/Library/Android/sdk"}}"
tools="$sdk/cmake/3.22.1/bin"
if [[ -x "$tools/cmake" ]]; then export PATH="$tools:$PATH"; fi
compiler="${KOTLINC:-}"
if [[ -z "$compiler" ]]; then compiler=$(command -v kotlinc || echo "/Applications/Android Studio.app/Contents/plugins/Kotlin/kotlinc/bin/kotlinc"); fi
cmake -G Ninja -S app/src/main/cpp -B "$tmp" -DCMAKE_BUILD_TYPE=Release
cmake --build "$tmp"
"$compiler" app/src/main/java/xyz/bauber/codol/SimNative.kt simulator/SimTest.kt -include-runtime -d "$tmp/sim.jar"
java -Djava.library.path="$tmp" -jar "$tmp/sim.jar"
if [[ "${1:-}" == "--voice" ]]; then
    src=app/src/main/java/xyz/bauber/codol
    # org.json is required to compile the existing preference classes. No Android classes run.
    api=${ORG_JSON_JAR:-"$sdk/platforms/android-36/android.jar"}
    "$compiler" -classpath "$api" "$src"/{SimVoice,OsWire,Wire,Weather,HubProtocol03}.kt \
        simulator/SimVoiceTest.kt -include-runtime -d "$tmp/voice.jar"
    java -jar "$tmp/voice.jar"
fi
