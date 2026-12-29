#!/bin/bash
set -eu
umask 077
cd "$(dirname "$0")"
echo 'Còdol · Waveshare ESP32-S3-Touch-AMOLED-1.75C'
echo '1   Eco local (borra la configuración de red)'
echo '2   Voz con IA (configura Wi-Fi y servidor HTTPS)'
echo '3   Actualizar conservando la configuración'
echo '4   Eco local con Wi-Fi para el panel web y las actualizaciones OTA'
read -r -p 'Elige 1, 2, 3 o 4 > ' option
case "$option" in
    1) set -- --eco ;;
    2) set -- --voz ;;
    3) set -- ;;
    4) set -- --wifi ;;
    *) echo 'Cancelado.'; exit 1 ;;
esac
envdir="$HOME/Library/Application Support/Codol/esptool-4.9.0"
if ! [ -x "$envdir/bin/python" ]; then
    python3 -m venv "$envdir"
fi
if ! "$envdir/bin/python" -m esptool version 2>/dev/null | grep -Fxq '4.9.0'; then
    "$envdir/bin/python" -m pip install 'esptool==4.9.0'
fi
if ! "$envdir/bin/python" -c 'from cryptography.hazmat.primitives.asymmetric import ec' >/dev/null 2>&1; then
    "$envdir/bin/python" -m pip install 'cryptography>=41'
fi
exec "$envdir/bin/python" -B instalar.py "$@"
