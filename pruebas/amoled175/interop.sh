#!/usr/bin/env bash
# Execute real Kotlin serializers and feed the output to the firmware parser.
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
studio=${ANDROID_STUDIO_HOME:-"/Applications/Android Studio.app/Contents"}
export JAVA_HOME=${JAVA_HOME:-"$studio/jbr/Contents/Home"}
compiler=${KOTLINC:-"$studio/plugins/Kotlin/kotlinc/bin/kotlinc"}
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-"$HOME/Library/Android/sdk"}}
src=android/app/src/main/java/xyz/bauber/codol
"$compiler" -classpath "$sdk/platforms/android-36/android.jar" -jvm-target 17 \
    "$src/Wire.kt" "$src/Weather.kt" pruebas/amoled175/Interop.kt -include-runtime -d "$d/interop.jar"
cc -std=c11 -O1 -fsanitize=address,undefined -Wall -Wextra -Werror -I amoled175/main -I firmware/main \
    pruebas/amoled175/interop.c amoled175/main/companion175.c amoled175/main/sky175.c -o "$d/interop"
"$JAVA_HOME/bin/java" -jar "$d/interop.jar" | "$d/interop"
