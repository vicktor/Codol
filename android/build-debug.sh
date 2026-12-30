#!/usr/bin/env bash
# Alternative offline debug build for machines without a Gradle daemon.
# Requires a JDK 17+, Android platform 36, Build Tools 36.0.0, Kotlin and zip.
set -euo pipefail
cd "$(dirname "$0")"
studio=${ANDROID_STUDIO_HOME:-"/Applications/Android Studio.app/Contents"}
export JAVA_HOME=${JAVA_HOME:-"$studio/jbr/Contents/Home"}
export PATH="$JAVA_HOME/bin:$PATH"
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-"$HOME/Library/Android/sdk"}}
bt="$sdk/build-tools/36.0.0"
platform="$sdk/platforms/android-36/android.jar"
compiler=${KOTLINC:-"$studio/plugins/Kotlin/kotlinc/bin/kotlinc"}
libs=${KOTLIN_LIB:-"$(dirname "$compiler")/../lib"}
stdlib=${KOTLIN_STDLIB:-}
if [[ -z "$stdlib" ]]; then
    cache="${GRADLE_USER_HOME:-$HOME/.gradle}/caches/modules-2/files-2.1/org.jetbrains.kotlin/kotlin-stdlib"
    for jar in "$cache"/2.2.21/*/kotlin-stdlib-2.2.21.jar; do
        if [[ -r "$jar" ]]; then stdlib="$jar"; fi
    done
fi
stdlib=${stdlib:-"$libs/kotlin-stdlib.jar"}
[[ -f "$platform" && -x "$bt/d8" && -x "$compiler" && -f "$stdlib" ]] || {
    echo 'Revisa ANDROID_HOME, KOTLINC y KOTLIN_LIB en la guía de Android.' >&2
    exit 1
}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p build "$tmp/gen" "$tmp/res-classes" "$tmp/dex"
# AGP supplies this from namespace. Keep the source manifest Gradle-compatible.
sed 's/<manifest /<manifest package="xyz.bauber.codol" /' app/src/main/AndroidManifest.xml > "$tmp/AndroidManifest.xml"
"$bt/aapt2" compile --dir app/src/main/res -o "$tmp/res.zip"
"$bt/aapt2" link -I "$platform" --manifest "$tmp/AndroidManifest.xml" --java "$tmp/gen" \
    --min-sdk-version 26 --target-sdk-version 36 --version-code 1 --version-name 0.1.0 \
    -o "$tmp/package.apk" "$tmp/res.zip"
javac --release 17 -d "$tmp/res-classes" "$tmp/gen/xyz/bauber/codol/R.java"
jar cf "$tmp/res.jar" -C "$tmp/res-classes" .
"$compiler" -no-stdlib -no-reflect -language-version 2.2 -api-version 2.2 -classpath "$platform:$tmp/res.jar:$stdlib" -jvm-target 17 \
    app/src/main/java/xyz/bauber/codol/*.kt -d "$tmp/app.jar"
"$bt/d8" --min-api 26 --lib "$platform" --output "$tmp/dex" \
    "$tmp/res.jar" "$tmp/app.jar" "$stdlib"
(cd "$tmp/dex" && zip -q -0 "$tmp/package.apk" classes*.dex)
"$bt/zipalign" -f -p 4 "$tmp/package.apk" "$tmp/aligned.apk"
# Never read or replace a developer's personal signing key.
key=build/local-debug.keystore
if [[ ! -e "$key" ]]; then
    (umask 077
     keytool -genkeypair -keystore "$key" -alias androiddebugkey -keyalg RSA -keysize 2048 \
        -validity 3650 -dname "CN=Codol Debug" -storepass android -keypass android)
fi
out=build/Mi-Codol-debug.apk
"$bt/apksigner" sign --ks "$key" --ks-key-alias androiddebugkey --ks-pass pass:android \
    --key-pass pass:android --out "$tmp/signed.apk" "$tmp/aligned.apk"
"$bt/apksigner" verify --verbose "$tmp/signed.apk"
"$bt/zipalign" -c -p 4 "$tmp/signed.apk"
cp "$tmp/signed.apk" "$out"
shasum -a 256 "$out"
