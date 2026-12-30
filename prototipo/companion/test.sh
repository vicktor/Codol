#!/bin/bash
set -euo pipefail
case "$0" in */*) cd -- "${0%/*}" ;; esac
mkdir -p build
work="$(mktemp -d "$PWD/build/check.XXXXXXXX")"
trap 'rm -rf "$work"' EXIT
for part in Inbox PanelClient WeatherClient; do
    xcrun swiftc -swift-version 5 -target "$(uname -m)-apple-macosx14.0" \
        -module-cache-path "$PWD/build/mac/Modules" -warnings-as-errors \
        "Sources/$part.swift" "Tests/${part}Tests.swift" -o "$work/$part"
    "$work/$part"
done
xcrun swiftc -swift-version 5 -target "$(uname -m)-apple-macosx14.0" \
    -module-cache-path "$PWD/build/mac/Modules" -warnings-as-errors \
    Sources/{WeatherClient,WeatherCanvas,WeatherScene,SkyShader,GlassShader}.swift \
    Tests/WeatherSceneTests.swift -o "$work/WeatherScene"
"$work/WeatherScene"
