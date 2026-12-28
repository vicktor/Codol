"""Prueba de una corrección positiva por perfil. Entrenamiento y examen separados."""
import ctypes as C
from pathlib import Path
import tempfile

import numpy as np
from validar_voces import Synth, VOICES, CLOSE, OTHER, build


def main():
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        lib = build(root, root, Path(tmp) / "review.so", interactive=True)
        lib.codol_kws_correct.argtypes = [C.c_bool]
        lib.codol_kws_correct.restype = C.c_bool
        synth = Synth()
        rng = np.random.default_rng(433)
        out = (C.c_int16 * 128000)()
        totals = np.zeros((2, 4), dtype=int)
        for voice in VOICES:
            phrase = "Hola Còdol" if voice.startswith("ca") else "Hola Códol"

            def render(text, rate, mode):
                raw = synth.render(voice, rate, rng.integers(43, 58), text, mode, rng)
                n = lib.codol_segment(raw, len(raw), out, 128000, True)
                return C.string_at(out, n * 2), n

            profile = [render(phrase, i, "normal") for i in [146, 167, 184]]
            trials = [render(phrase, i, "micro") for i in range(120, 236, 6)]
            challenge = [render(phrase, i, "micro") for i in range(117, 232, 6)]
            negatives = [render(t, 165, "micro") for t in CLOSE]
            unrelated = [render(t, 185, "normal") for t in OTHER]
            for feedback in (0, 1):
                lib.codol_kws_clear()
                for take in profile:
                    if not lib.codol_kws_train(*take):
                        raise RuntimeError(f"No se pudo entrenar {voice}")
                for trial in trials:
                    if not lib.codol_kws_match(*trial, None):
                        if feedback:
                            totals[feedback, 0] += lib.codol_kws_correct(True)
                        break
                for i, samples in enumerate([challenge, negatives, unrelated], 1):
                    totals[feedback, i] += sum(lib.codol_kws_match(*s, None) for s in samples)
        print("Correcciones, aciertos /160, falsas similares /144, falsas distintas /128")
        print("Sin corregir", totals[0])
        print("Con corrección", totals[1])


if __name__ == "__main__":
    main()
