#!/bin/bash
set -eu
umask 022
case "$0" in */*) cd -- "${0%/*}" ;; esac
source ./private_env.sh
case "${1-}" in
  ""|--ia|--test|--test-ia|--test-panel|--preview|--build) ;;
  *) echo 'Ejecuta ./Abrir.command, ./Abrir.command --build, ./Abrir.command --test o ./Abrir.command --preview' >&2; exit 2 ;;
esac
build="$PWD/build/1.7.1"
app="$build/Codol.app"
exe="$app/Contents/MacOS/Codol"
fw="../../firmware/main"
board="../../amoled175/main"
web="../../amoled175/web"
mkdir -p "$build"
chmod 755 "$build"
export MACOSX_DEPLOYMENT_TARGET=13.0
for file in Abrir.command session.py ../../relay/{server.py,empremta.py,voices.json,assistant03.py,home03.py,state03.py,fleet03.py} Info.plist main.swift VoiceSession.swift VoiceSetup.swift PelusaCharacter.swift MeetPelusa.swift Conversation.swift HandsFreeAudio.swift OnDeviceVoice.swift Capture.swift Neural.swift Detector175.swift Motion175.swift Panel175.swift Buttons175.swift "$web"/index.html "$web"/pelusa.png Acoustic*.c Acoustic.h acoustic_model.py Frases.f32 WHISPER-LICENSE.txt Bridge.* "$board"/wake175.[ch] "$board"/buttons175.h "$board"/motion175.[ch] "$board"/gravity175.[ch] "$board"/model175.inc ../../firmware/graficos/hola.png "$fw"/face.[ch] "$fw"/viseme.[ch] "$fw"/pelusa/* "$fw"/aurora.h "$fw"/letters.h "$fw"/kws.[ch] "$fw"/vad.[ch]; do
    if [ ! -x "$exe" ] || [ "$file" -nt "$exe" ] || [ "${1-}" = '--test' ] || [ -n "${CODOL_WHISPER_TINY-}" ]; then
        echo 'Preparando Còdol para Mac…'
        temp="$(mktemp -d "$build/tmp.XXXXXXXX")"
        trap 'rm -rf "$temp"' EXIT
        mkdir -p "$temp/Codol.app/Contents/MacOS"
        cp Info.plist "$temp/Codol.app/Contents/Info.plist"
        for name in face viseme kws vad; do
            xcrun clang -O2 -Wall -Wextra -std=c11 -DCODOL_KWS_INTERACTIVE -DCODOL_KWS_EMBEDDED -c "$fw/$name.c" -o "$temp/$name.o"
        done
        for name in wake175 motion175 gravity175; do
            xcrun clang -O2 -Wall -Wextra -std=c11 -DCODOL_KWS_EMBEDDED -I"$fw" -c "$board/$name.c" -o "$temp/$name.o"
        done
        for name in Bridge Acoustic AcousticFeatures AcousticMel; do
            xcrun clang -O3 -Wall -Wextra -std=c11 -DCODOL_KWS_INTERACTIVE -c "$name.c" -o "$temp/$name.o"
        done
        xcrun swiftc -target "$(uname -m)-apple-macosx13.0" -swift-version 5 -O -module-cache-path "$build/Modules" \
            -Xcc -DCODOL_KWS_INTERACTIVE -import-objc-header Bridge.h main.swift VoiceSession.swift VoiceSetup.swift PelusaCharacter.swift MeetPelusa.swift Conversation.swift HandsFreeAudio.swift OnDeviceVoice.swift Capture.swift Neural.swift Detector175.swift Motion175.swift Panel175.swift Buttons175.swift -framework Accelerate -framework Network -framework CryptoKit "$temp"/*.o -o "$temp/Codol.app/Contents/MacOS/Codol"
        mkdir -p "$temp/Codol.app/Contents/Resources"
        "$temp/Codol.app/Contents/MacOS/Codol" --icon ../../firmware/graficos/hola.png "$temp/Codol.app/Contents/Resources/Codol.icns"
        resources="$temp/Codol.app/Contents/Resources"
        mkdir -p "$resources/voice"
        cp session.py ../../relay/{server.py,empremta.py,voices.json,assistant03.py,home03.py,state03.py,fleet03.py} "$resources/voice/"
        for asset in index.html pelusa.png; do
            if [ -f "$web/$asset" ]; then cp "$web/$asset" "$resources/"; fi
        done
        /usr/bin/python3 -IB acoustic_model.py "$resources/Encoder.f16" --optional
        if [ -f "$resources/Encoder.f16" ]; then
            cp Frases.f32 WHISPER-LICENSE.txt "$resources/"
        fi
        /usr/bin/codesign --force --sign - "$temp/Codol.app" >/dev/null
        if [ -e "$app" ]; then mv "$app" "$temp/previous.app"; fi
        mv "$temp/Codol.app" "$app"
        rm -rf "$temp"
        trap - EXIT
        break
    fi
done
case "${1-}" in
    --ia) exec /usr/bin/open -n "$app" --args --ia ;;
    --build) /usr/bin/codesign --verify --strict "$app"; echo "$app" ;;
    --test|--test-ia|--test-panel) exec "$exe" "$1" ;;
    --preview) exec /usr/bin/open -n -W -g "$app" --args --preview ;;
    "") if [ -n "${CODOL_TOKEN-}" ]; then
            shopt -s nocasematch
            case "$CODOL_TOKEN" in
                sk-*|aiza*|aq.*|emp_*|emps_*)
                    echo "CODOL_TOKEN debe ser el token del puente local. Guarda las claves del proveedor y de Empremta en el servidor." >&2
                    exit 1 ;;
            esac
            export CODOL_TOKEN CODOL_PORT CODOL_PROVIDER CODOL_PERSONAL
            exec "$exe"
        fi
        exec /usr/bin/open "$app" ;;
esac
