"""Local Spanish and Catalan wake phrase regression. No mic, network or audio files."""
from pathlib import Path
import argparse
import collections
import ctypes as C
import subprocess
import tempfile

import espeakng_loader
import numpy as np


ROOT = Path(__file__).resolve().parents[1]
VOICES = ("es+f2", "ca+m1", "es-419+m2", "ca+f4")
SIMILAR = ("Hola Conor", "Hola Coto", "Hola Toni", "Hola Pocoyó", "Hola dos",
           "Hola código", "Cómo todo", "Hola Kiko", "Dime Códol", "Hola cloro",
           "Hola coda", "Hola Colón")
UNRELATED = ("Voy a llamar", "Vuelve mañana", "Quiero comer", "Cuenta hasta tres",
             "Què vols fer", "Tinc son", "Bon vespre", "Estic aquí", "Buena suerte",
             "Cómo te va", "Hace calor", "Pronto salgo")


def cases():
    api = C.CDLL(espeakng_loader.get_library_path())
    root = Path(espeakng_loader.get_data_path()).parent
    hz = api.espeak_Initialize(2, 0, str(root).encode(), 0)  # AUDIO_OUTPUT_SYNCHRONOUS
    if hz <= 0:
        raise RuntimeError("No se pudo iniciar eSpeak")
    api.espeak_ng_SetRandSeed(C.c_long(20261230))
    parts = []

    @C.CFUNCTYPE(C.c_int, C.POINTER(C.c_int16), C.c_int, C.c_void_p)
    def receive(samples, length, events):
        if samples and length > 0:
            parts.append(C.string_at(samples, length * 2))
        return 0

    api.espeak_SetSynthCallback(receive)
    rng = np.random.default_rng(20261230)
    for voice in VOICES:
        phrase = "Hola Còdol" if voice.startswith("ca") else "Hola Códol"
        schedule = [("alta", phrase, rate, "limpia") for rate in (151, 166, 182)]
        for rate in (130, 138, 143, 156, 169, 174, 187, 193, 201, 207):
            for mode in ("limpia", "ruido", "eco", "lejos"):
                schedule.append(("objetivo", phrase, rate, mode))
        for group, texts in (("parecida", SIMILAR), ("distinta", UNRELATED)):
            for text in texts:
                for mode in ("limpia", "ruido"):
                    schedule.append((group, text, int(rng.integers(143, 196)), mode))
        for group, text, rate, mode in schedule:
            parts.clear()
            data = text.encode("utf-8")
            if (api.espeak_SetVoiceByName(voice.encode()) or api.espeak_SetParameter(1, rate, 0)
                    or api.espeak_Synth(data, len(data)+1, 0, 1, 0, 1, None, None)):
                raise RuntimeError(f"No se pudo sintetizar {voice}")
            signal = np.frombuffer(b"".join(parts), "<i2").astype(float)
            x = np.interp(np.arange(0, len(signal)-1, hz/16000), np.arange(len(signal)), signal)
            x /= np.max(np.abs(x))
            x = np.pad(x, (rng.integers(1300, 6200), 12000))
            x *= rng.uniform(1900, 3800) if mode == "lejos" else rng.uniform(6500, 13900)
            if mode == "eco":
                x += 0.23*np.roll(x, 440) - 0.18*np.roll(x, 725) + 0.1*np.roll(x, 1570)
            if mode != "limpia":
                noise = np.convolve(rng.normal(size=len(x)), [.65, .45, .28, .1], mode="same")
                x += noise * {"lejos": 50, "eco": 63, "ruido": 145}[mode]
            yield voice, group, text, mode, np.rint(np.clip(x, -32768, 32767)).astype("<i2").tobytes()
    api.espeak_Terminate()


def run(project, samples):
    core = project / "firmware/main"
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "detector.dylib"
        subprocess.run(["cc", "-dynamiclib", "-std=c11", "-O2", str(core / "kws.c"),
                        str(core / "vad.c"), str(project / "prototipo/mac/Bridge.c"),
                        "-lm", "-o", str(binary)], check=True)
        lib = C.CDLL(str(binary))
        lib.codol_segment.argtypes = [C.c_void_p, C.c_size_t, C.c_void_p, C.c_size_t, C.c_bool]
        lib.codol_segment.restype = C.c_size_t
        lib.codol_kws_train.argtypes = [C.c_void_p, C.c_size_t]
        lib.codol_kws_match.argtypes = [C.c_void_p, C.c_size_t, C.c_void_p]
        lib.codol_kws_match.restype = lib.codol_kws_train.restype = C.c_bool
        lib.codol_kws_clear.restype = None
        pcm = (C.c_int16 * 128000)()
        count = collections.Counter()
        hits = collections.Counter()
        false = collections.Counter()
        previous = None
        for voice, group, text, mode, data in samples:
            if previous != voice:
                lib.codol_kws_clear()
                previous = voice
            n = lib.codol_segment(data, len(data), pcm, len(pcm), True)
            if group == "alta":
                if not lib.codol_kws_train(pcm, n):
                    raise RuntimeError(f"Fallo de alta en {voice}")
                continue
            match = lib.codol_kws_match(pcm, n, None)
            category = mode if group == "objetivo" else group
            count[category] += 1
            hits[category] += match
            if group != "objetivo" and match:
                false[text] += 1
        print("Coincidencias", " · ".join(f"{k} {hits[k]}/{n}" for k, n in count.items()))
        print("Falsas activaciones", dict(false))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, help="Checkout con el simulador anterior")
    args = parser.parse_args()
    clips = list(cases())
    if args.base:
        print("Referencia")
        run(args.base.resolve(), clips)
    print("Versión actual")
    run(ROOT, clips)
