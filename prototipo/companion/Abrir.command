#!/bin/bash
# Builds one local app without a developer account, downloads or signing keys.
set -euo pipefail
umask 022
case "$0" in */*) cd -- "${0%/*}" ;; esac
arch="$(uname -m)"
case "${1-}" in
    ""|--build) platform=mac; sdk=macosx; target="$arch-apple-macosx14.0" ;;
    --ios) platform=ios; sdk=iphonesimulator; target="$arch-apple-ios17.0-simulator" ;;
    *) echo "Usa ./Abrir.command, ./Abrir.command --build o ./Abrir.command --ios" >&2; exit 2 ;;
esac
build="$PWD/build/$platform"
mkdir -p "$build"
work="$(mktemp -d "$build/tmp.XXXXXXXX")"
trap 'rm -rf "$work"' EXIT
app="$work/MiCodol.app"
art=../../firmware/graficos
if [ "$platform" = mac ]; then
    contents="$app/Contents"
    resources="$contents/Resources"
    binaries="$contents/MacOS"
else
    contents="$app"
    resources="$app"
    binaries="$app"
fi
mkdir -p "$resources/atlas" "$binaries"
xcrun --sdk "$sdk" swiftc -parse-as-library -target "$target" -sdk "$(xcrun --sdk "$sdk" --show-sdk-path)" \
    -module-name MiCodol -module-cache-path "$build/Modules" -swift-version 5 \
    Sources/*.swift -o "$binaries/MiCodol"
cp "$art"/pelusa/atlas/*.png "$resources/atlas/"
cp "$art/pelusa/animaciones.json" "$resources/"
info="$contents/Info.plist"
cp Info.plist "$info"
plutil -replace CFBundleIdentifier -string xyz.bauber.codol.companion "$info"
# Reuse Pelusa's greeting frame, cropping out the device caption and ring.
sips -c 216 216 --cropOffset 146 132 "$art/hola.png" --out "$work/icon.png" >/dev/null
if [ "$platform" = mac ]; then
    plutil -insert LSMinimumSystemVersion -string 14.0 "$info"
    plutil -insert NSPrincipalClass -string NSApplication "$info"
    plutil -insert CFBundleIconFile -string MiCodol.icns "$info"
    sips -s format icns -z 512 512 "$work/icon.png" --out "$resources/MiCodol.icns" >/dev/null
else
    plutil -insert MinimumOSVersion -string 17.0 "$info"
    plutil -insert UIDeviceFamily -json '[1]' "$info"
    plutil -insert CFBundleSupportedPlatforms -json '["iPhoneSimulator"]' "$info"
    plutil -insert CFBundleIcons -json '{"CFBundlePrimaryIcon":{"CFBundleIconFiles":["Icon60"]}}' "$info"
    for scale in 2 3; do
        size=$((60 * scale))
        sips -z "$size" "$size" "$work/icon.png" --out "$resources/Icon60@${scale}x.png" >/dev/null
    done
fi
codesign --force --sign - "$app"
codesign --verify --strict "$app"
if [ -e "$build/MiCodol.app" ]; then mv "$build/MiCodol.app" "$work/previous.app"; fi
mv "$app" "$build/"
echo "$build/MiCodol.app"
if [ -z "${1-}" ]; then open "$build/MiCodol.app"; fi
