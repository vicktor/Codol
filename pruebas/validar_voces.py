#!/usr/bin/env python3
"""Regresión de Còdol con eSpeak NG local. No usa la red, el micrófono ni el altavoz.

Desde la raíz del proyecto con Python 3, numpy, espeakng-loader 0.2.4 y cc
    python3 pruebas/validar_voces.py
    python3 pruebas/validar_voces.py --base /ruta/al/checkout/anterior

Para comparar versiones solo cambia el KWS. Ambas usan el mismo VAD y el puente
del Mac actual. El PCM queda en memoria y las bibliotecas se borran al terminar.
"""
import argparse
import collections
import ctypes as C
from pathlib import Path
import subprocess
import sys
import tempfile

import espeakng_loader
import numpy as np


class Synth:
    def __init__(self):
        self.lib = C.CDLL(espeakng_loader.get_library_path())
        parent = str(Path(espeakng_loader.get_data_path()).parent)
        self.hz = self.lib.espeak_Initialize(2, 0, parent.encode(), 0)  # Síncrono a memoria
        self.lib.espeak_ng_SetRandSeed(C.c_long(20261230))
        if self.hz <= 0:
            raise RuntimeError("No se pudo iniciar eSpeak NG")
        self.lib.espeak_Synth.argtypes = [C.c_char_p, C.c_size_t, C.c_uint, C.c_int,
                                        C.c_uint, C.c_uint, C.c_void_p, C.c_void_p]
        callback = C.CFUNCTYPE(C.c_int, C.POINTER(C.c_int16), C.c_int, C.c_void_p)
        self.receiver = callback(self.receive)
        self.lib.espeak_SetSynthCallback(self.receiver)

    def receive(self, samples, count, events):
        if samples and count > 0:
            self.data.append(C.string_at(samples, 2 * count))
        return 0

    def render(self, locale, rate, pitch, text, mode, rng):
        self.data = []
        data = text.encode("utf-8")
        if (self.lib.espeak_SetVoiceByName(locale.encode()) or
                self.lib.espeak_SetParameter(1, int(rate), 0) or
                self.lib.espeak_SetParameter(3, int(pitch), 0) or
                self.lib.espeak_Synth(data, len(data) + 1, 0, 1, 0, 1, None, None)):
            raise RuntimeError(f"No se pudo sintetizar la voz {locale}")
        v = np.frombuffer(b"".join(self.data), "<i2").astype(float)
        if len(v) < 2000 or np.max(np.abs(v)) == 0:
            raise RuntimeError(f"Voz vacía en {locale}")
        stretch = rng.choice([.95, 1.05]) if mode == "formante" else 1
        y = np.interp(np.arange(0, len(v) - 1, self.hz / 16000 * stretch),
                      np.arange(len(v)), v)
        y = np.pad(y / np.max(np.abs(y)), (rng.integers(2100, 4950), 12000))
        if mode == "micro":
            y = np.convolve(y, [.3, .4, .3], mode="same")
            y += .15 * np.roll(y, 426) + .08 * np.roll(y, 986)
        scale = rng.uniform(4900, 14500)
        hum = np.sin(2 * np.pi * np.arange(len(y)) * 60 / 16000) * .006
        if mode in ("ruido", "micro"):
            y += rng.normal(0, .026 if mode == "ruido" else .013, len(y)) + hum
        else:
            y += rng.normal(0, .005, len(y))
        return np.clip(np.round(y * scale), -32768, 32767).astype("<i2").tobytes()


VOICES = ("es+m1", "es+f2", "ca+f1", "ca+m2", "es-419+m4", "es+f4", "ca+f3", "es+m3")
VARIANTS = ("tono", "ritmo", "micro", "ruido", "formante", "pausa", "habla")
CLOSE = ("Hola codo", "Hola coco", "Hola coral", "Hola todo", "Hola Carol", "Hola Cora",
         "Hola Google", "Hola cómo", "Hola Carlos", "Hola codos", "Oye Códol", "Hola cloro",
         "Hola color", "Hola Coto", "Hola código", "Hola Conor", "Hola", "Còdol")
OTHER = ("Qué hora es", "Buenos días", "Quina hora és", "Bon dia", "Hasta luego", "Tinc son",
         "Una pregunta", "No entiendo", "Gracias", "Vale", "Buena suerte", "Aquí estoy",
         "Mañana", "Haz una foto", "Repite", "Molt bé")


def cases(speaker, rng):
    target = "Hola Còdol" if speaker.startswith("ca") else "Hola Códol"
    for rate, pitch in ((146, 51), (167, 47), (184, 54)):
        yield "entrena", target, rate, pitch, "normal", speaker
    for mode in VARIANTS + ("distinta",):
        for j in range(12):
            rate = rng.integers(130, 212)
            pitch = rng.integers(38, 63)
            txt = target
            who = speaker
            if mode == "tono":
                pitch = [20, 25, 30, 35, 40, 45, 55, 60, 65, 70, 75, 80][j]
            elif mode == "ritmo":
                rate = [98, 108, 116, 124, 145, 167, 196, 217, 234, 254, 286, 300][j]
            elif mode == "pausa":
                txt = target.replace(" ", ", ")
            elif mode == "habla":
                txt = ["¡Hola Còdol!", "Hola Codol", "¿Hola Códol?", "Hola Códol."][j % 4]
            elif mode == "distinta":
                who = VOICES[(VOICES.index(speaker) + 1 + j % 3) % len(VOICES)]
            yield mode, txt, rate, pitch, mode, who
    for group, texts in (("cerca", CLOSE), ("otra", OTHER)):
        for text in texts:
            for cond in ("limpia", "ruido", "micro"):
                yield group, text, rng.integers(130, 203), rng.integers(36, 65), cond, speaker


def build(root, version, out, interactive=False):
    src = version / "firmware/main" if (version / "firmware/main").is_dir() else version
    flags = ["-DCODOL_KWS_INTERACTIVE"] if interactive else []
    subprocess.run(["cc", "-std=c11", "-O2", *flags,
                    "-dynamiclib" if sys.platform == "darwin" else "-shared", "-fPIC",
                    str(src / "kws.c"), str(root / "firmware/main/vad.c"),
                    str(root / "prototipo/mac/Bridge.c"), "-o", str(out), "-lm"], check=True)
    lib = C.CDLL(str(out))
    for fn, rt, args in (
        ("codol_segment", C.c_size_t, [C.c_void_p, C.c_size_t, C.c_void_p, C.c_size_t, C.c_bool]),
        ("codol_kws_clear", None, []),
        ("codol_kws_train", C.c_bool, [C.c_void_p, C.c_size_t]),
        ("codol_kws_match", C.c_bool, [C.c_void_p, C.c_size_t, C.POINTER(C.c_float)]),
    ):
        method = getattr(lib, fn)
        method.restype, method.argtypes = rt, args
    return lib


def report(label, records):
    print(label)
    positives = [r for g in VARIANTS for r in records[g]]
    for group, rows in [("Activaciones", positives)] + list(records.items()):
        title = {"distinta": "Otra voz, misma frase", "cerca": "Falsas en frases parecidas",
                 "otra": "Falsas en frases distintas"}.get(group, group)
        hits = sum(r[0] for r in rows)
        valid = [s for _, s, ok in rows if ok]
        median = f"{np.median(valid):.3f}" if valid else "—"
        print(f"  {title:30} {hits:3}/{len(rows):3} · mediana {median} · "
              f"sin segmento válido {len(rows) - len(valid)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd(), help="Raíz de Còdol")
    parser.add_argument("--base", type=Path, help="Checkout o carpeta de referencia con kws.c y kws.h")
    parser.add_argument("--actual", type=Path, help="Carpeta alternativa para el KWS actual")
    opt = parser.parse_args()
    rng = np.random.default_rng(20261230)
    synth = Synth()
    with tempfile.TemporaryDirectory(prefix="codol-prueba-") as tmp:
        libs = {}
        if opt.base:
            libs["base"] = build(opt.root, opt.base, Path(tmp) / "base.so")
        libs["actual"] = build(opt.root, opt.actual or opt.root, Path(tmp) / "actual.so")
        buf = (C.c_int16 * 128000)()
        for i, batch in enumerate(("desarrollo", "reserva")):
            by_version = {k: collections.defaultdict(list) for k in libs}
            for speaker in VOICES[i * 4:i * 4 + 4]:
                for lib in libs.values():
                    lib.codol_kws_clear()
                for group, text, rate, pitch, mode, who in list(cases(speaker, rng)):
                    raw = synth.render(who, rate, pitch, text, mode, rng)
                    n = libs["actual"].codol_segment(raw, len(raw), buf, len(buf), True)
                    valid = 4800 <= n <= 32000
                    for label, lib in libs.items():
                        if group == "entrena":
                            if not valid or not lib.codol_kws_train(buf, n):
                                raise RuntimeError(f"No se pudo entrenar {speaker} en {label}")
                            continue
                        score = C.c_float()
                        hit = valid and lib.codol_kws_match(buf, n, C.byref(score))
                        by_version[label][group].append((hit, score.value, valid))
            for label, records in by_version.items():
                report(f"{batch} · {label}", records)
    print("Las voces son sintéticas. La prueba no mide la fiabilidad ante una persona real.")


if __name__ == "__main__":
    main()
