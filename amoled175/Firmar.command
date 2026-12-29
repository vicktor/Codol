#!/bin/bash
set -eu
umask 077
cd "$(dirname "$0")"
envdir="$HOME/Library/Application Support/Codol/esptool-4.9.0"
if ! [ -x "$envdir/bin/python" ]; then
    python3 -m venv "$envdir"
fi
if ! "$envdir/bin/python" -c 'from cryptography.hazmat.primitives.asymmetric import ec' >/dev/null 2>&1; then
    "$envdir/bin/python" -m pip install 'cryptography>=41'
fi
exec "$envdir/bin/python" -B firmar.py "$@"
