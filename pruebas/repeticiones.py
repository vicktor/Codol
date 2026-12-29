#!/usr/bin/env python3
"""Repeticiones de «Probar frase» con eSpeak NG local y NumPy. Sin micrófono ni red.

    python3 -B pruebas/repeticiones.py --base /ruta/al/checkout/anterior --detalle
    python3 -B pruebas/repeticiones.py --base /ruta/al/checkout/anterior --reserva --seed 80671

Cada versión usa su propio VAD, detector y puente del Mac. Las dos ramas de
cada versión ven exactamente los mismos audios. Se confirman únicamente los
fallos corregibles de los diez primeros intentos. El examen posterior usa
otras locuciones y no corrige nada, tampoco las falsas activaciones.
Al final se repiten solo las grabaciones confirmadas para detectar olvidos.
Estas repeticiones literales nunca se cuentan como aciertos del examen.
"""
import argparse
from collections import Counter
import ctypes as C
from pathlib import Path
import tempfile

import numpy as np
from validar_voces import Synth, VOICES, CLOSE, OTHER, build

ROOT = Path(__file__).resolve().parents[1]
MODES = ("micro", "pausa", "acento", "ritmo", "distancia")
RESERVE = ("es+f1", "es+m2", "ca+f4", "ca+m1", "es-419+f5", "es+m5", "ca+m3", "es-419+m2")
NEAR = ("Codo", "Coco", "Cómo", "Codos", "Coto", "Cono", "Cora", "Código",
        "Colón", "Conor", "Todo", "Color", "Carlos", "Coro", "Cobre", "Coral",
        "Colo", "Cosas")


def utterance(synth, rng, speaker, text, mode):
    """Simula cambios entre aprender junto al micro y repetir desde la mesa."""
    training = mode == "alta"
    rate = rng.integers(148, 181) if training else rng.integers(133, 216)
    pitch = rng.integers(45, 54) if training else rng.integers(34, 68)
    raw = synth.render(speaker, rate, pitch, text, "normal", rng)
    x = np.frombuffer(raw, "<i2").astype(float)
    x /= np.max(np.abs(x))
    voiced = np.flatnonzero(np.abs(x) > .05)
    x = x[max(0, voiced[0]-400):voiced[-1]+400]

    if mode == "pausa":
        # Respiración entre palabras o vacilación entre sílabas. Insertar en
        # el mínimo de energía interior para no cortar una vocal arbitrariamente.
        starts = np.arange(len(x)//3, 3*len(x)//5, 80)
        split = min(starts, key=lambda p: np.sum(x[p-80:p+80]**2))
        gap = rng.integers(170, 490) if " " in text else rng.integers(55, 155)
        x = np.concatenate((x[:split], np.zeros(16*gap), x[split:]))
    if mode == "ritmo":
        # Prueba de estrés. El remuestreo local cambia ritmo y timbre a la
        # vez, a diferencia de un simple cambio de velocidad del sintetizador.
        t = np.linspace(0, 1, len(x))
        split = rng.uniform(.38, .62)
        x = np.interp(t + (split-.5)*np.sin(np.pi*t), t, x)

    if not training:
        # Distancia y orientación, reflexiones tempranas y control de ganancia.
        strength = rng.uniform(.12, .28) if mode != "micro" else rng.uniform(.30, .44)
        x = np.convolve(x, [strength, 1-2*strength, strength], mode="same")
        x = np.pad(x, (0, 1600))
        direct = x.copy()
        for delay, gain in ((rng.integers(80, 450), .24), (rng.integers(500, 1400), -.14)):
            x[delay:] += rng.uniform(.45, 1.25)*gain*direct[:-delay]
        x *= np.linspace(rng.uniform(.45, 1.25), rng.uniform(.65, 1.35), len(x))
    scale = rng.uniform(2100, 4200) if mode == "distancia" else rng.uniform(6500, 14000)
    x = np.pad(x*scale, (rng.integers(1400, 5300), 14400))
    # Ruido no blanco y zumbido de 50 Hz también durante las pausas.
    hiss = np.convolve(rng.normal(size=len(x)), [.7, .45, .2], mode="same")
    x += hiss * (30 if training else rng.uniform(55, 155))
    x += rng.uniform(5, 55)*np.sin(2*np.pi*50*np.arange(len(x))/16000)
    return np.clip(np.rint(x), -32768, 32767).astype("<i2").tobytes()


def profile(synth, rng, voice, long, voices=VOICES):
    target = ("Hola " if long else "") + ("Còdol" if voice.startswith("ca") else "Códol")
    for _ in range(3):
        yield "alta", "alta", target, utterance(synth, rng, voice, target, "alta")
    for phase in ("serie", "examen"):
        for mode in MODES * 2:
            text = target.replace("ò", "o").replace("ó", "o") if mode == "acento" else target
            yield phase, mode, text, utterance(synth, rng, voice, text, mode)
    for phase, texts in (("similares", CLOSE if long else NEAR), ("distintas", OTHER)):
        for i, text in enumerate(texts):
            mode = MODES[i % len(MODES)]
            yield phase, mode, text, utterance(synth, rng, voice, text, mode)
    # La activación es por frase, no autentica al locutor. Se informa aparte.
    others = [v for v in voices if v != voice and v[:2] == voice[:2]]
    for i, mode in enumerate(MODES):
        speaker = others[i % len(others)]
        yield "otra voz", mode, target, utterance(synth, rng, speaker, target, mode)


def library(path, output):
    lib = build(path, path, output, interactive=True)
    for name, result, args in (
        ("correct", C.c_bool, [C.c_bool]), ("can_review", C.c_bool, []),
        ("discard_review", None, []), ("corrections", C.c_int, [C.c_bool]),
    ):
        fn = getattr(lib, "codol_kws_" + name, None)
        if fn is not None:
            fn.restype, fn.argtypes = result, args
    return lib


def evaluate(lib, batch, feedback, totals):
    lib.codol_kws_clear()
    buf = (C.c_int16 * 128000)()
    outcomes = {}
    confirmed = []
    for phase, mode, text, audio in batch:
        lib.codol_kws_discard_review()
        n = lib.codol_segment(audio, len(audio), buf, len(buf), True)
        valid = 4800 <= n <= 32000
        if phase == "alta":
            if not valid or not lib.codol_kws_train(buf, n):
                raise RuntimeError(f"No se completaron las tres tomas de {text!r} ({n} muestras)")
            continue
        hit = valid and lib.codol_kws_match(buf, n, None)
        totals[phase, "n"] += 1
        totals[phase, "hit"] += hit
        if phase in ("serie", "examen"):
            review = valid and lib.codol_kws_can_review()
            totals["sin segmento"] += not valid
            totals["no revisable"] += valid and not hit and not review
            outcomes[phase] = outcomes.get(phase, "") + ("+" if hit else "-" if review else "?")
            if phase == "examen":
                totals[mode, "hit"] += hit
                totals[mode, "n"] += 1
            if phase == "serie" and feedback and not hit and review:
                if lib.codol_kws_correct(True):
                    confirmed.append(audio)
                else:
                    totals["rechazadas"] += 1
        elif hit and phase in ("similares", "distintas"):
            totals["falsa", text] += 1
    if hasattr(lib, "codol_kws_corrections"):
        totals["retenidas"] += lib.codol_kws_corrections(True)
    for audio in confirmed:
        n = lib.codol_segment(audio, len(audio), buf, len(buf), True)
        totals["confirmadas"] += 1
        totals["olvidos"] += not lib.codol_kws_match(buf, n, None)
    return outcomes


def report(label, totals, details):
    def ratio(key):
        return f"{totals[key, 'hit']}/{totals[key, 'n']}"

    metrics = ["serie", "examen", "similares", "distintas", "otra voz"]
    print(label, " · ".join(f"{key} {ratio(key)}" for key in metrics))
    extra = f" · retenidas {totals['retenidas']}" if "retenidas" in totals else ""
    print(f"    Confirmadas {totals['confirmadas']}{extra} · sin segmento {totals['sin segmento']}"
          f" · rechazo no revisable {totals['no revisable']}")
    if totals["confirmadas"] or totals["rechazadas"]:
        print(f"    Correcciones no aplicadas {totals['rechazadas']} · fallos al repetir las confirmadas"
              f" {totals['olvidos']}/{totals['confirmadas']} · aciertos nuevos en examen {totals['ganadas']}"
              f" · aciertos perdidos {totals['perdidas']}")
    if details:
        print("    Examen", " · ".join(f"{key} {ratio(key)}" for key in MODES))
        print("    Falsas", {k[1]: v for k, v in totals.items() if isinstance(k, tuple) and k[0] == "falsa"})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, help="Checkout con firmware y simulador anteriores")
    parser.add_argument("--detalle", action="store_true", help="Mostrar cada serie y su examen")
    parser.add_argument("--reserva", action="store_true", help="Usar ocho variantes de voz adicionales")
    parser.add_argument("--seed", type=int, default=126017, help="Semilla de las perturbaciones")
    args = parser.parse_args()
    synth = Synth()
    rng = np.random.default_rng(args.seed)
    voices = RESERVE if args.reserva else VOICES
    with tempfile.TemporaryDirectory(prefix="codol-repeticiones-") as tmp:
        libs = {}
        if args.base:
            libs["base"] = library(args.base.resolve(), Path(tmp)/"base.so")
        libs["actual"] = library(ROOT, Path(tmp)/"actual.so")
        print(f"Semilla {args.seed} · voces de {'reserva' if args.reserva else 'ajuste'}")
        print("Serie de diez, diez nuevos sin corregir, falsas similares y distintas, otra voz con la frase.")
        if args.detalle:
            print("+ coincidencia, - fallo revisable, ? fallo sin opción de corregir")
        for long in (True, False):
            print("\n" + ("Hola Còdol" if long else "Còdol"))
            results = {}
            for voice in voices:
                batch = list(profile(synth, rng, voice, long, voices))
                for label, lib in libs.items():
                    for feedback in (False, True):
                        key = label + (" con correcciones" if feedback else " sin correcciones")
                        totals = results.setdefault(key, Counter())
                        series = evaluate(lib, batch, feedback, totals)
                        if not feedback:
                            baseline = series["examen"]
                        else:
                            for before, after in zip(baseline, series["examen"]):
                                totals["ganadas"] += before != "+" and after == "+"
                                totals["perdidas"] += before == "+" and after != "+"
                        if args.detalle:
                            print(f"  {voice:10} {key:25} {series['serie']}  {series['examen']}")
            for key, totals in results.items():
                report(key, totals, args.detalle)
    print("Voces sintéticas. No predice la tasa de aciertos con una persona real.")


if __name__ == "__main__":
    main()
