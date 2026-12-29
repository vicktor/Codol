#!/bin/sh
set -eu
cd "$(dirname "$0")"
unset OPENAI_API_KEY CODOL_TOKEN
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
if ! python3 -I -c 'import sys; sys.exit(sys.version_info < (3,11))'; then
    echo "La sesión con IA necesita Python 3.11 o posterior. Para Abrir.command basta el Python de Xcode." >&2
    exit 1
fi
./Abrir.command --build
exec python3 -IB session.py
