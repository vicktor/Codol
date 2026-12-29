"""Compara la carga de dos ensayos A2 de 72 h con el mismo uso del halo."""
import argparse
import csv
from datetime import datetime, timedelta
import json
from pathlib import Path

from analizar import EVENTOS, FIN, HORAS, analizar, registros, validar


def limites(resultado):
    """Extremos conservadores de la carga integrada, en mAh."""
    d = resultado["metadatos_declarados"]
    c = resultado["consumo"]
    # analizar.py entrega seis decimales. Cubrir también ese redondeo.
    minimo = ((c["mAh"] - 0.000001) * (1 - d["error_relativo_pct"] / 100)
              - HORAS * d["error_absoluto_mA"])
    return max(0, minimo), c["mAh_con_error"] + 0.000001


def frases(ruta):
    return [int(t) for _, (t, evento) in registros(ruta / "eventos.csv", EVENTOS)
            if evento == "fin_frase"]


def comparar(referencia, candidato):
    a, b = analizar(referencia), analizar(candidato)
    da, db = (r["metadatos_declarados"] for r in (a, b))
    for campo in ("placa", "pack", "capacidad_nominal_mAh", "minimo_pack_V",
                  "modelo_hola_codol", "perfil_y_ambiente", "instrumento_y_calibracion"):
        validar(da[campo] == db[campo], f"Distintas condiciones en {campo}")
    for d, modo in ((da, "1.2.4"), (db, "adaptativo_30")):
        validar(d.get("halo") == modo, f"Se esperaba halo={modo}")
        uso = d.get("interaccion_ms")
        validar(type(uso) is int and 0 < uso <= FIN, "Falta tiempo real de interacción en ms")
    ta, tb = (datetime.strptime(d["inicio_utc"], "%Y-%m-%dT%H:%M:%SZ") for d in (da, db))
    validar(abs(tb-ta) >= timedelta(hours=HORAS), "Los ensayos de la misma placa se solapan")
    validar(frases(referencia) == frases(candidato), "Distinto calendario de frases")

    # Una carga menor por omitir interacciones o por fallos no acredita ahorro.
    incidencias = set(a["incumplimientos"] + b["incumplimientos"]) - {"presupuesto_excedido"}
    if da["interaccion_ms"] != db["interaccion_ms"]:
        incidencias.add("distinta_duracion_de_uso")
    for campo in ("aciertos", "falsas_72h"):
        if a["palabra"][campo] != b["palabra"][campo]:
            incidencias.add(f"cambio_en_{campo}")

    inferior_a, superior_a = limites(a)
    inferior_b, superior_b = limites(b)
    minimo, maximo = inferior_b - superior_a, superior_b - inferior_a
    estado = "inconcluso"
    if incidencias:
        estado = "no_comparable"
    elif maximo <= 0:
        estado = "sin_aumento"
    elif minimo > 0:
        estado = "aumento"

    return {
        "mAh_referencia": a["consumo"]["mAh"],
        "mAh_candidato": b["consumo"]["mAh"],
        "delta_mAh": round(b["consumo"]["mAh"] - a["consumo"]["mAh"], 6),
        "intervalo_delta_mAh": [round(minimo, 6), round(maximo, 6)],
        "comparacion_de_carga": estado,
        "incidencias_comparacion": sorted(incidencias),
        "cumple_criterios_72h_candidato": not b["incumplimientos"],
        "incumplimientos_72h_candidato": b["incumplimientos"],
        "alcance": "Revisar el perfil, las trazas de fps y las condiciones físicas por separado.",
    }


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("referencia", type=Path, help="ensayo de la versión 1.2.4")
    p.add_argument("candidato", type=Path, help="ensayo de la variante adaptativa")
    args = p.parse_args()
    try:
        r = comparar(args.referencia, args.candidato)
    except (OSError, ValueError, csv.Error, OverflowError) as exc:
        p.error(str(exc))
    print(json.dumps(r, indent=2, ensure_ascii=False))
    raise SystemExit(0 if r["cumple_criterios_72h_candidato"] and
                     r["comparacion_de_carga"] == "sin_aumento" else 1)
