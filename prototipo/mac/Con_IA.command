#!/bin/bash
set -eu
case "$0" in */*) cd -- "${0%/*}" ;; esac
source ./private_env.sh
unset CODOL_TOKEN CODOL_PERSONAL
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
if ! python3 -I -c 'import sys; sys.exit(sys.version_info < (3,11))'; then
    echo "La sesión con IA necesita Python 3.11 o posterior. Para Abrir.command basta el Python de Xcode." >&2
    exit 1
fi
./Abrir.command --build
export CODOL_PROVIDER CODOL_MODEL CODOL_TTS_MODEL CODOL_PORT CODOL_TIMEOUT CODOL_EMPREMTA_URL
exec python3 -IB session.py
