#!/usr/bin/env python3
"""Verifica en KiCad la posición A2 de J1, su cobre, pasta y asignación del ER-TFT021-1.

Uso: python3 comprobar_j1.py [ruta/a/Codol.kicad_pcb]
No valida la variante comercial, el plegado ni el comportamiento eléctrico.
"""
import argparse
import csv
from collections import Counter
import json
from pathlib import Path
import re
import sys


def parse_pcb(path):
    stack = [[]]
    for token in re.findall(r'"(?:\\.|[^"\\])*"|[()]|[^()\s"]+', path.read_text(encoding="utf-8")):
        if token == "(":
            stack.append([])
        elif token == ")":
            part = stack.pop()
            stack[-1].append(part)
        else:
            stack[-1].append(json.loads(token) if token.startswith('"') else token)
    if len(stack) != 1 or len(stack[0]) != 1 or stack[0][0][0] != "kicad_pcb":
        raise ValueError("Archivo KiCad no reconocido")
    return stack[0][0]


def fields(obj, key):
    return [item for item in obj if isinstance(item, list) and item and item[0] == key]


def field(obj, key):
    return next(iter(fields(obj, key)), [key])


def prop(obj, key):
    for prop in fields(obj, "property") + fields(obj, "fp_text"):
        if prop[1].lower() == key.lower():
            return prop[2]
    return None


def numbers(obj, key):
    return tuple(round(float(x), 5) for x in field(obj, key)[1:])


def validate(path):
    root = parse_pcb(path)
    failures = []
    def check(test, why):
        if not test:
            failures.append(why)
    footprints = [f for f in fields(root, "footprint") if prop(f, "reference") == "J1"]
    if len(footprints) != 1:
        return ["Debe existir exactamente un conector J1"]
    j1 = footprints[0]
    value = "FH12A-40S-0.5SH(55)"
    check(prop(j1, "value") == value, f"Referencia de pedido distinta de {value}")
    check(field(j1, "layer")[1:] == ["F.Cu"], "La boca ya no está en la cara delantera")
    position = numbers(j1, "at")
    check(position[:2] == (100.0, 112.25) and not any(position[2:]),
          f"Posición o ángulo incompatibles con la plantilla ({position})")
    with Path(__file__).with_name("J1_40_contactos.csv").open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.reader(stream))[1:]
    check([row[0] for row in rows] == [str(i) for i in range(1, 41)], "Tabla incompleta")
    expected = {row[0]:row[2] for row in rows}
    for row in rows:
        check(float(row[1]) == -9.75 + 0.5 * (int(row[0])-1), f"La tabla de J1 tiene X incorrecta en {row[0]}")
    copper, paste, pins = Counter(), Counter(), Counter()
    for pad in fields(j1, "pad"):
        point = numbers(pad, "at")
        pos = point[:2]
        check(not any(point[2:]), f"Rotación independiente en {pos}")
        size = numbers(pad, "size")
        layers = field(pad, "layers")[1:]
        if "F.Cu" in layers:
            copper[(pos,size)] += 1
        if "F.Paste" in layers:
            paste[(pos,size)] += 1
            check(not fields(pad,"solder_paste_margin") and not fields(pad,"solder_paste_margin_ratio"),
                  "El control de pasta requiere aperturas geométricas explícitas")
        if pad[1]:
            pin = pad[1]
            pins[pin] += 1
            check(pin in expected, f"Pin imprevisto {pin}")
            check(pos == (-9.75 + 0.5*(int(pin)-1), -1.85) and "F.Cu" in layers,
                  f"Contacto {pin} desplazado o sin cobre")
            net = field(pad,"net")[-1].lstrip("/")
            if net.startswith("unconnected-"):
                net = "NC"
            check(expected.get(pin) == net, f"Pin {pin} enlazado a {net} en lugar de {expected.get(pin)}")
    check(pins == Counter(str(i) for i in range(1,41)), "Falta o sobra alguna posición")
    def pattern(width):
        coords = [((-9.75+0.5*i, -1.85), (width,1.30)) for i in range(40)]
        coords += [((x,1.4),(1.8,2.2)) for x in (-11.65,11.65)]
        return Counter(coords)
    check(copper == pattern(.30), "Revisar el cobre de los 40 contactos o los dos anclajes")
    check(paste == pattern(.25), "Revisar las 42 aperturas de pasta")
    # Contrastar ambos lados del circuito, no solo el nombre impreso en J1.
    nets = {}
    values = {}
    for footprint in fields(root, "footprint"):
        ref = prop(footprint, "reference")
        values[ref] = prop(footprint, "value")
        for pad in fields(footprint,"pad"):
            if pad[1]:
                net = field(pad, "net")[-1].lstrip("/")
                nets.setdefault(net, set()).add(f"{ref}.{pad[1]}")
    # Verificar en ambos extremos la alimentación conmutada y los buses de la pantalla.
    for net, terminals in {
        "VLCD": {"U9.5","U9.6","J1.5","J1.39","R13.1","R14.1","Q2.1","Q3.1","R26.1","R27.1"},
        "GND": {"Q1.2","J1.4","J1.16","J1.28","J1.34","J1.40"},
        "LEDK": {"J1.2","J1.3","Q1.3"},
        "BL_GATE": {"Q1.1","R8.2","R9.1"},
        "LCD_EN": {"U8.11","U9.3","R11.1"},
        "TP_RST": {"U8.9","J1.38"},
        "TP_IRQ": {"U8.12","J1.35","R14.2"},
        "LCD_SDA": {"U8.6","J1.9"},
        "LCD_SCK": {"U8.5","J1.10"},
        "LCD_CS": {"U8.4","J1.11","R13.2"},
        "LCD_RST": {"U8.7","J1.6"},
    }.items():
        check(terminals <= nets.get(net,set()), f"Faltan terminales en {net}")
    j1_to_u1 = {12:11,13:12,14:15,15:17,**dict(zip(range(17,26),range(18,27))),
                26:31,27:32,**dict(zip(range(29,34),range(33,38)))}
    for panel, esp in j1_to_u1.items():
        net = expected.get(str(panel))
        check(f"U1.{esp}" in nets.get(net,set()), f"Revisar J1.{panel} a U1.{esp} por {net}")
    check(values.get("R10") == "33R 0.125W",
          "R10 no coincide con la revisión de la iluminación")
    check(nets.get("LEDA") == {"J1.1","R10.2"} and "R10.1" in nets.get("SYS",set()),
          "Revisar la conexión SYS, R10, LEDA")
    for line, pin, upstream, mcu, expander, fet, pullup in (
            ("SDA", 36, "R6", 38, 15, "Q2", "R26"),
            ("SCL", 37, "R7", 39, 14, "Q3", "R27")):
        primary = {f"U1.{mcu}", f"U8.{expander}", upstream + ".2",
                   fet + ".3"}
        check(nets.get(line) == primary, f"Verificar los terminales del bus {line}")
        check(values.get(upstream) == "4k7" and upstream + ".1" in nets.get("V33",set()),
              f"Fallo en {upstream}, resistencia de {line} a V33")
        branch = "TP_" + line
        check(nets.get(branch) == {f"J1.{pin}", fet + ".2", pullup + ".2"},
              f"Verificar los terminales de {branch}")
        check(values.get(fet) == "BSS138" and fet + ".1" in nets.get("VLCD",set()),
              f"Revisar modelo o puerta de {fet}")
        check(values.get(pullup) == "4k7" and pullup + ".1" in nets.get("VLCD",set()),
              f"Fallo en {pullup}, resistencia de {branch} a VLCD")
    return failures


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pcb", nargs="?", type=Path,
                        default=Path(__file__).resolve().parents[1] / "KiCad" / "Codol.kicad_pcb")
    args = parser.parse_args()
    errors = validate(args.pcb)
    if errors:
        print("\n".join(errors), file=sys.stderr)
        sys.exit(1)
    print("J1", "A2", "· 40 contactos, 2 anclajes, 42 aperturas, posición, RGB, SPI, I²C, VLCD y R10 conformes al plano de revisión.")
