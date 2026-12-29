#!/usr/bin/env python3
"""Genera ejemplos sintéticos de activación en castellano y catalán.

    python3 -B pruebas/frases_base.py /tmp/codol/train
    python3 -B pruebas/frases_base.py /tmp/codol/test --examen

Requiere cc, NumPy y espeakng-loader 0.2.4. No usa red, micrófono ni altavoz.
Cada archivo contiene PCM mono s16le a 16 kHz, sin cabecera. Los prefijos
0, 1 y 2 indican «Hola Còdol», «Còdol» y un ejemplo negativo, respectivamente.
Las voces del examen se reservan para medir, nunca para ajustar el clasificador.
"""
import argparse
import ctypes as C
from pathlib import Path
import tempfile

import numpy as np

from repeticiones import RESERVE
from validar_voces import Synth, VOICES, build

ROOT = Path(__file__).resolve().parents[1]
TRAIN = VOICES + ("ca+f2", "ca+m4", "es+f3", "es+m4")
# Los pares mínimos son más frecuentes que los negativos fáciles. Cada uno
# se prueba tanto aislado como después del saludo, con las mismas voces.
NEAR = ("Codo", "Todo", "Codo", "Todo", "Codos", "Coco", "Cómo", "Coto",
        "Cono", "Cora", "Código", "Color", "Coral", "Coro", "Colo", "Carlos",
        "Cobre", "Conor", "Colón", "Cosas", "Cloro", "Copa", "Col", "Modo",
        "Còdolí", "Calor", "Carol", "Cotor", "Rodol", "Còdex", "Godo",
        "Corda", "Colom", "Sol", "Cova", "Codi", "Corda", "Cotó", "Pol")
OTHER = ("Hola", "Hola hola", "Hola Google", "Hola Siri", "Hola qué tal",
         "Buenos días", "Qué hora es", "Qué tal", "Hasta luego", "Una pregunta",
         "Vale", "Gracias", "Repite", "A ver", "Aquí estoy", "Enciende la luz",
         "Quina hora és", "Molt bé", "Tinc son", "Bon dia", "Adéu", "Bona nit",
         "Com va", "Escolta", "Hola com estàs", "Bon vespre", "Que vagi bé",
         "Un moment", "Digues", "No ho sé", "Hola Pere", "Hola Joan")
HOLDOUT = ("Hola Lola", "Hola Tomàs", "Hola a todos", "Hola Raúl", "Hola Jordi",
           "Hola bon dia", "Cobro", "Cromo", "Comodoro", "Cobreix", "Cola", "Coses",
           "Vols venir", "Dime algo", "Torno aviat", "Me oyes")


def phrase(label, voice, rng, exam):
    if label == 2:
        if exam and rng.random() < .18:
            return str(rng.choice(HOLDOUT))
        if rng.random() < .30:
            return str(rng.choice(OTHER))
        text = ("Hola " if rng.random() < .5 else "") + str(rng.choice(NEAR))
    else:
        usual = "Còdol" if voice.startswith("ca") else "Códol"
        word = str(rng.choice((usual, usual, usual, "Codol", "Códol", "Còdol")))
        text = ("Hola " if label == 0 else "") + word
    if text.startswith("Hola ") and rng.random() < .14:
        text = text.replace("Hola ", "Hola, ", 1)
    return str(rng.choice((text, text, text, f"¿{text}?", f"¡{text}!")))


def utterance(synth, rng, voice, text):
    # La misma distribución acústica para las tres clases evita que un
    # ruido, filtro o nivel de volumen delate la etiqueta.
    rate = int(rng.triangular(105, 165, 232))
    pitch = int(rng.triangular(23, 50, 79))
    mode = str(rng.choice(("normal", "normal", "micro", "formante", "ruido")))
    raw = synth.render(voice, rate, pitch, text, mode, rng)
    x = np.frombuffer(raw, "<i2").astype(float)
    if rng.random() < .65:
        t = np.linspace(0, 1, len(x))
        step = rng.uniform(.94, 1.06)
        phase = step*t + rng.uniform(-.06, .06)*np.sin(np.pi*t)
        x = np.interp(phase, t, x, right=0)
    if rng.random() < .75:
        a = rng.uniform(.02, .38)
        x = np.convolve(x, (a, 1-2*a, a), "same")
        direct = x.copy()
        for delay in (rng.integers(80, 460), rng.integers(480, 1550)):
            x[delay:] += rng.uniform(-.14, .24)*direct[:-delay]
    x *= np.linspace(rng.uniform(.55, 1.2), rng.uniform(.55, 1.2), len(x))
    x *= rng.uniform(3200, 18500) / np.max(np.abs(x))
    x += rng.normal(0, rng.uniform(5, 95), len(x))
    return np.clip(np.rint(x), -32768, 32767).astype("<i2").tobytes()


def segment(lib, buf, raw):
    n = lib.codol_segment(raw, len(raw), buf, len(buf), True)
    if 4800 <= n <= 32000:
        return C.string_at(buf, 2*n), False
    # Si el VAD no cierra un segmento válido, conservar 60 ms de margen.
    # No cortar una frase larga por la mitad, volver a sintetizarla.
    x = np.frombuffer(raw, "<i2").astype(float)
    active = np.flatnonzero(np.abs(x) > .16*np.max(np.abs(x)))
    if not len(active):
        return None, False
    x = x[max(0, active[0]-960):active[-1]+961]
    if len(x) > 32000:
        return None, False
    return np.pad(x, (0, max(0, 4800-len(x)))).astype("<i2").tobytes(), True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destino", type=Path, help="Carpeta nueva o vacía")
    parser.add_argument("--examen", action="store_true", help="480 ejemplos de otras voces")
    parser.add_argument("--seed", type=int, default=129017)
    args = parser.parse_args()
    args.destino.mkdir(parents=True, exist_ok=True)
    if any(args.destino.iterdir()):
        parser.error("El destino debe estar vacío para evitar mezclar conjuntos")
    if set(TRAIN).intersection(RESERVE):
        raise RuntimeError("Una voz de examen figura en el entrenamiento")
    rng = np.random.default_rng(args.seed + int(args.examen))
    voices, cycles = (RESERVE, 15) if args.examen else (TRAIN, 50)
    plan = [(label, voice) for _ in range(cycles) for voice in voices for label in (0, 1, 2, 2)]
    rng.shuffle(plan)
    synth = Synth()
    buf = (C.c_int16 * 128000)()
    fallback = 0
    with tempfile.TemporaryDirectory(prefix="codol-vad-") as tmp:
        lib = build(ROOT, ROOT, Path(tmp)/"vad.so")
        for index, (label, voice) in enumerate(plan, 1):
            text = phrase(label, voice, rng, args.examen)
            for _ in range(10):
                data, trimmed = segment(lib, buf, utterance(synth, rng, voice, text))
                if data:
                    break
            else:
                raise RuntimeError(f"No se pudo segmentar {text!r} con {voice}")
            fallback += trimmed
            (args.destino / f"{label}-{index:04d}.s16").write_bytes(data)
    print(f"{len(plan)} clips, {len(voices)} voces, {len(plan) - fallback} por VAD y {fallback} por recorte")


if __name__ == "__main__":
    main()
