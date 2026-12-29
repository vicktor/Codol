#!/bin/bash
set -eu
cd "$(dirname "$0")"
echo 'Còdol · Waveshare ESP32-S3-Touch-AMOLED-1.75C'
echo '1   Eco local (borra la configuración de red)'
echo '2   Voz con IA (configura Wi-Fi y servidor HTTPS)'
echo '3   Actualizar conservando la configuración'
read -r -p 'Elige 1, 2 o 3 > ' option
case "$option" in
    1) set -- --eco ;;
    2) set -- --voz ;;
    3) set -- ;;
    *) echo 'Cancelado.'; exit 1 ;;
esac
envdir="$HOME/Library/Application Support/Codol/esptool-4.9.0"
if ! [ -x "$envdir/bin/python" ]; then
    python3 -m venv "$envdir"
fi
if ! "$envdir/bin/python" -m esptool version 2>/dev/null | grep -Fxq '4.9.0'; then
    "$envdir/bin/python" -m pip install 'esptool==4.9.0'
fi
exec "$envdir/bin/python" -B instalar.py "$@"
