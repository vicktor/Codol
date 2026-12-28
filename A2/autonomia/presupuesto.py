"""Escenarios hipotéticos de corriente total en los bornes de batería de Còdol."""
import argparse
import csv
import math
import sys

HORAS = 72
MARGEN_UTIL = 0.85
CAPACIDAD = 2500
# Nombre, corriente en espera, verificando, interactuando (mA) y s/h de verificación.
CASOS = [
    ("D2_ambiente_tranquilo", 1, 60, 220, 60),
    ("D2_ambiente_ruidoso", 1, 60, 220, 1800),
    ("D1_buffer_optimista", 24, 60, 220, 60),
    ("D1_buffer_carga_alta", 36, 60, 220, 60),
    ("KWS_continuo", 45, 45, 220, 0),
]


def escenario(espera, verifica, uso, s_verifica, s_uso, capacidad):
    if (not all(math.isfinite(x) and x >= 0 for x in
                (espera, verifica, uso, s_verifica, s_uso, capacidad))
            or s_uso + s_verifica > 3600 or capacidad <= 0):
        raise ValueError("Corrientes y tiempos no negativos, suma ≤ 3600 s/h y capacidad positiva.")
    media = ((3600-s_verifica-s_uso)*espera + s_verifica*verifica + s_uso*uso)/3600
    limite = capacidad*MARGEN_UTIL/HORAS
    if not media:
        raise ValueError("La corriente media debe ser positiva.")
    return [round(x, 4) for x in (media, media*HORAS, limite, limite-media,
                                 capacidad*MARGEN_UTIL/media, media*HORAS/MARGEN_UTIL)]


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--capacidad", type=float, default=CAPACIDAD, help="capacidad nominal en mAh")
    p.add_argument("--uso", type=float, default=60, help="s/h en interacción")
    p.add_argument("--caso", type=float, nargs=4,
                   metavar=("ESPERA_mA", "VERIF_mA", "USO_mA", "VERIF_s_h"))
    a = p.parse_args()
    w = csv.writer(sys.stdout, lineterminator="\n")
    w.writerow(["origen","perfil","mAh_nom","espera_mA","verifica_mA","uso_mA","verifica_s_h",
                "uso_s_h","media_mA","mAh_72h","limite_mA","holgura_mA","horas_teoricas","mAh_nom_necesarios"])
    for nombre, *valores in ([("personalizado", *a.caso)] if a.caso else CASOS):
        try:
            r = escenario(*valores, a.uso, a.capacidad)
        except ValueError as exc:
            p.error(str(exc))
        w.writerow(["SIMULACION", nombre, a.capacidad, *valores, a.uso, *r])
