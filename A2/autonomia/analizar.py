"""Control de integridad, carga y detecciones de un ensayo de 72 h de Còdol."""
import argparse
import csv
import json
import math
from datetime import datetime
from pathlib import Path

from presupuesto import HORAS, CAPACIDAD, MARGEN_UTIL

FIN = HORAS*3600*1000
VENTANA = 20*60*1000
INTERVALOS = "inicio_ms,fin_ms,media_mA,min_V,usb,reinicio,fallo,perdida".split(",")
EVENTOS = ["tiempo_ms", "tipo"]


def validar(condicion, mensaje):
    if not condicion:
        raise ValueError(mensaje)


def leer_config(directorio):
    d = json.loads((directorio/"ensayo.json").read_text(encoding="utf-8-sig"))
    validar(isinstance(d, dict) and d.get("origen") == "BANCO",
            "Hace falta un registro de BANCO. Las plantillas y simulaciones no son ensayos.")
    for clave in ["placa", "pack", "firmware", "modelo_hola_codol", "instrumento_y_calibracion",
                  "perfil_y_ambiente", "inicio_utc"]:
        validar(isinstance(d.get(clave), str) and d[clave].strip(), f"Falta {clave}")
    datetime.strptime(d["inicio_utc"], "%Y-%m-%dT%H:%M:%SZ")
    for clave, limite in (("capacidad_nominal_mAh", CAPACIDAD), ("minimo_pack_V",4.2),
                          ("error_relativo_pct",100), ("error_absoluto_mA",100)):
        x = d.get(clave)
        validar(type(x) in (float,int) and 0 <= x <= limite, f"Valor inválido en {clave}")
    validar(d["capacidad_nominal_mAh"] > 0 and d["minimo_pack_V"] > 0, "Falta especificación del pack")
    validar(d["error_relativo_pct"] + d["error_absoluto_mA"] > 0, "Indicar error de medida")
    return d


def registros(fichero, cabecera):
    with fichero.open("r", newline="", encoding="utf-8-sig") as f:
        lector = csv.reader(f, strict=True)
        validar(next(lector, None) == cabecera, f"Cabecera inválida en {fichero.name}")
        for fila in lector:
            validar(len(fila) == len(cabecera), f"{fichero.name}, fila {lector.line_num} incompleta")
            yield lector.line_num, fila


def energia(fichero, d):
    anterior = 0
    minima = math.inf
    fallos = set()
    # La media debe integrar las muestras rápidas durante TODO el intervalo.
    def cargas():
        nonlocal anterior, minima
        for n, (a, b, i, v, *alarmas) in registros(fichero, INTERVALOS):
            a, b, i, v = int(a), int(b), float(i), float(v)
            validar(a == anterior and a < b <= min(a+1000, FIN),
                    f"Discontinuidad, duración o tiempo incorrecto en consumo.csv fila {n}")
            validar(0 <= i <= 10000 and 0 < v <= 4.25,
                    f"Medida de descarga o tensión inválida en fila {n}")
            for nombre, valor in zip(INTERVALOS[4:], alarmas):
                validar(valor in ("0","1"), f"Bandera {nombre} inválida en fila {n}")
                if valor == "1":
                    fallos.add(nombre)
            minima = min(v, minima)
            anterior = b
            yield i*(b-a)
    q = math.fsum(cargas())/3_600_000
    validar(anterior == FIN, f"Faltan datos. Registradas {anterior/3600000:.6f} h de {HORAS} h")
    validar(q > 0, "No hay descarga registrada")
    q_max = q*(1+d["error_relativo_pct"]/100) + HORAS*d["error_absoluto_mA"]
    util = d["capacidad_nominal_mAh"]*MARGEN_UTIL
    if q_max > util:
        fallos.add("presupuesto_excedido")
    if minima < d["minimo_pack_V"]:
        fallos.add("minimo_pack_infringido")
    return {"horas": HORAS, "min_V": minima, "media_mA": round(q/HORAS, 6),
            "mAh": round(q, 6), "mAh_con_error": round(q_max, 6),
            "limite_mAh": util}, fallos


def voz(fichero):
    anteriores = -1
    frases, activaciones = [], []
    for n, (t, evento) in registros(fichero, EVENTOS):
        t = int(t)
        validar(anteriores <= t < FIN and t >= 0 and evento in ("fin_frase","kws"),
                f"Tiempo o tipo incorrecto en eventos.csv fila {n}")
        anteriores = t
        if evento == "fin_frase":
            validar(60_000 <= t % VENTANA <= VENTANA-60_000,
                    f"Frase fuera del intervalo de prueba en fila {n}")
            frases.append(t)
        else:
            activaciones.append(t)
    validar([t//VENTANA for t in frases] == list(range(FIN//VENTANA)),
            "Falta o sobra alguna de las 216 frases. Se requiere una por cada 20 min.")
    retrasos = []
    aciertos_hora = [0]*HORAS
    k = 0
    for t in frases:
        while k < len(activaciones) and activaciones[k] < t-300:
            k += 1
        if k < len(activaciones) and activaciones[k] <= t+1500:
            retrasos.append(activaciones[k]-t)
            aciertos_hora[t//3_600_000] += 1
            k += 1
    n = len(retrasos)
    falsas = len(activaciones)-n
    fallos = set()
    if n < 0.95*len(frases):
        fallos.add("acierto_inferior_95_pct")
    if min(aciertos_hora) == 0:
        fallos.add("hora_sin_aciertos")
    if falsas > 3:
        fallos.add("exceso_falsas_activaciones")
    return {"frases":len(frases), "aciertos":n, "acierto_pct":round(100*n/len(frases), 2),
            "falsas_72h":falsas, "horas_sin_aciertos":aciertos_hora.count(0),
            "p95_ms_desde_fin_frase":sorted(retrasos)[math.ceil(.95*n)-1] if n else None}, fallos


def analizar(directorio):
    d = leer_config(directorio)
    carga, f1 = energia(directorio/"consumo.csv", d)
    habla, f2 = voz(directorio/"eventos.csv")
    return {"metadatos_declarados":d, "consumo":carga, "palabra":habla,
            "incumplimientos":sorted(f1 | f2),
            "alcance":"Solo comprueba cifras y coherencia de los registros. Requiere revisión de banco."}


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("directorio", type=Path)
    try:
        r = analizar(p.parse_args().directorio)
    except (OSError, ValueError, csv.Error, OverflowError) as exc:
        p.error(str(exc))
    print(json.dumps(r, indent=2, ensure_ascii=False))
    raise SystemExit(1 if r["incumplimientos"] else 0)
