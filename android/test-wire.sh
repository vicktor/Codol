#!/usr/bin/env bash
# Synthetic loopback through both production codecs. No phone, network or credentials.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
studio=${ANDROID_STUDIO_HOME:-"/Applications/Android Studio.app/Contents"}
export JAVA_HOME=${JAVA_HOME:-"$studio/jbr/Contents/Home"}
compiler=${KOTLINC:-"$studio/plugins/Kotlin/kotlinc/bin/kotlinc"}
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-"$HOME/Library/Android/sdk"}}
src=app/src/main/java/xyz/bauber/codol
"$compiler" -classpath "$sdk/platforms/android-36/android.jar" -jvm-target 17 \
    "$src/Wire.kt" "$src/Weather.kt" "$src/OsWire.kt" interop/Interop.kt -include-runtime -d "$tmp/test.jar"
c=../amoled175/main
cc -std=c11 -O1 -fsanitize=address,undefined -Wall -Wextra -Werror -I "$c" -I ../firmware/main \
    interop/wire.c "$c/companion175.c" "$c/sky175.c" -o "$tmp/interop"
"$JAVA_HOME/bin/java" -jar "$tmp/test.jar" emit | "$tmp/interop" | "$JAVA_HOME/bin/java" -jar "$tmp/test.jar" verify
