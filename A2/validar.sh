#!/bin/sh
# Ejecutar desde una copia extraída de Còdol A2.
set -eu
cd "$(dirname "$0")"
cli="${KICAD_CLI:-kicad-cli}"
if ! command -v "$cli" >/dev/null 2>&1 && [ -z "${KICAD_CLI:-}" ]; then
  cli=/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli
fi
"$cli" version
tmp="$(mktemp -d "${TMPDIR:-/tmp}/codol-a2.XXXXXXXX")"
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM
cp -R KiCad "$tmp/"
"$cli" sch erc --exit-code-violations -o "$tmp/erc.txt" "$tmp/KiCad/Codol.kicad_sch" || { cat "$tmp/erc.txt"; exit 1; }
"$cli" pcb drc --refill-zones --schematic-parity --exit-code-violations -o "$tmp/drc.txt" "$tmp/KiCad/Codol.kicad_pcb" || { cat "$tmp/drc.txt"; exit 1; }
cat "$tmp/erc.txt" "$tmp/drc.txt"
python3 -B verificar_placa.py
python3 -B pantalla/comprobar_j1.py
python3 -B potencia/verificar_potencia.py KiCad/Codol.kicad_pcb
python3 -B potencia/ventana_ts.py --csv "$tmp/umbrales.csv"
python3 -B potencia/presupuesto.py --csv "$tmp/escenarios.csv"
cmp potencia/umbrales_calculados.csv "$tmp/umbrales.csv"
cmp potencia/escenarios.csv "$tmp/escenarios.csv"
cp mecanica/envolvente.py "$tmp/"
(cd "$tmp" && python3 -B envolvente.py)
cmp mecanica/flex.csv "$tmp/flex.csv"
cmp mecanica/margenes.csv "$tmp/margenes.csv"
(cd autonomia && python3 -B -m unittest -v && cc -std=c99 -Wall -Wextra -Werror -pedantic test_thsel.c -o "$tmp/thsel" && "$tmp/thsel")
c++ -O3 -std=c++17 usb/impedancia.cpp -o "$tmp/impedancia"
"$tmp/impedancia" 160 240 4.1 3.8 2 1200 > "$tmp/z.csv"
python3 -B - "$tmp/z.csv" <<'PY'
from pathlib import Path
import sys
z=float(Path(sys.argv[1]).read_text().strip().split(',')[-1])
if not abs(z-91.1308)<0.02: raise SystemExit('Revisar el modelo 2D')
print(f'Modelo 2D USB para la sección nominal de A2, {z:.3f} ohmios diferenciales')
PY
echo 'Controles digitales completados. Pendientes las pruebas con hardware.'
