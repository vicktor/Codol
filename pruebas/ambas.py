#!/usr/bin/env python3
"""Prueba las dos frases de activación en el Mac con eSpeak NG y NumPy.

    python3 -B pruebas/ambas.py

Tres tomas de cada frase, diez pares alternos de intentos inéditos y negativos
con la misma voz y el mismo micrófono simulado. Las correcciones se comprueban
aparte al final de cada sesión, sin contaminar las tasas del ensayo.
"""
from collections import Counter
import ctypes as C
from pathlib import Path
import tempfile

import numpy as np
from repeticiones import NEAR
from validar_voces import Synth, VOICES, CLOSE, OTHER, build

ROOT = Path(__file__).resolve().parents[1]
# Evitar que una frase negativa contenga la activación corta válida.
SIMILAR = tuple(s for s in CLOSE if s not in ("Còdol", "Oye Códol")) + NEAR


def detector(path):
    lib = build(ROOT, ROOT, path, interactive=True)
    for name, result, args in (
        ("clear_all", None, []),
        ("select_profile", C.c_bool, [C.c_uint]),
        ("both_ready", C.c_bool, []),
        ("match_both", C.c_bool, [C.c_void_p, C.c_size_t, C.POINTER(C.c_float), C.POINTER(C.c_uint)]),
        ("correct_both", C.c_bool, [C.c_int]),
    ):
        fn = getattr(lib, "codol_kws_" + name)
        fn.restype, fn.argtypes = result, args
    return lib


def run(lib, synth, rng, voice, totals, false):
    buf = (C.c_int16 * 128000)()
    short = "Còdol" if voice.startswith("ca") else "Códol"
    phrases = ("Hola " + short, short)

    def sample(text, rate, pitch):
        raw = synth.render(voice, rate, pitch, text, "micro", rng)
        n = lib.codol_segment(raw, len(raw), buf, len(buf), True)
        return C.string_at(buf, n * 2), n

    def match(take):
        if not 4800 <= take[1] <= 32000:
            return -1
        score, which = C.c_float(), C.c_uint(2)
        hit = lib.codol_kws_match_both(*take, C.byref(score), C.byref(which))
        if hit and which.value > 1:
            raise RuntimeError("Perfil devuelto fuera de rango")
        return which.value if hit else -1

    lib.codol_kws_clear_all()
    for profile, text in enumerate(phrases):
        if lib.codol_kws_both_ready() or not lib.codol_kws_select_profile(profile):
            raise RuntimeError("Estado inicial de perfiles incorrecto")
        for rate, pitch in ((151, 47), (166, 51), (180, 54)):
            if not lib.codol_kws_train(*sample(text, rate, pitch)):
                raise RuntimeError(f"No se completó el alta de {text} con {voice}")
    if not lib.codol_kws_both_ready():
        raise RuntimeError("Falta un perfil tras seis tomas")

    def trial(text):
        return sample(text, rng.integers(142, 194), rng.integers(41, 60))

    # No se cambia manualmente de perfil entre intentos.
    probes = {}
    for _ in range(10):
        for expected, text in enumerate(phrases):
            take = trial(text)
            found = match(take)
            totals[expected, found] += 1
            if found >= 0:
                probes.setdefault(expected, take)
    for group, texts in (("similares", SIMILAR), ("distintas", OTHER)):
        for text in texts:
            found = match(trial(text))
            totals[group, found] += 1
            if found >= 0:
                false[text] += 1

    # Solo para comprobar enrutado. Excluir una muestra y volver a
    # confirmarla en el perfil correcto. Ninguna repetición entra en las tasas.
    for expected, take in probes.items():
        match(take)
        if not lib.codol_kws_correct_both(-1) or match(take) != -1:
            raise RuntimeError("La exclusión no se aplicó a ambas frases")
        if not lib.codol_kws_correct_both(expected) or match(take) != expected:
            raise RuntimeError("La confirmación no volvió al perfil esperado")
        totals["revisión"] += 1


def main():
    synth, rng = Synth(), np.random.default_rng(2160)
    totals, false = Counter(), Counter()
    with tempfile.TemporaryDirectory(prefix="codol-ambas-") as tmp:
        lib = detector(Path(tmp) / "ambas.so")
        for voice in VOICES:
            run(lib, synth, rng, voice, totals, false)
    for key, label in enumerate(("Hola Còdol", "Còdol", "similares", "distintas")):
        row = key if key < 2 else label
        long, short, miss = (totals[row, i] for i in (0, 1, -1))
        correct = f" · perfil correcto {totals[row, key]}" if key < 2 else ""
        kind = "coincidencias" if key < 2 else "falsas activaciones"
        print(f"{label} · {kind} {long + short}/{long + short + miss}{correct}"
              f" · perfil largo {long} · perfil corto {short} · ninguna {miss}")
    print("Falsas por frase", dict(false))
    print("Exclusiones y reconfirmaciones verificadas", totals["revisión"])
    print("Ensayo sintético sin grabaciones personales, micrófono ni red.")


if __name__ == "__main__":
    main()
