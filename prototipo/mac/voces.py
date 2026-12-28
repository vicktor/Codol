#!/usr/bin/env python3
"""Regresión de activación en macOS con voces locales de say. Sin audio en vivo.

python3 prototipo/mac/voces.py [--base /ruta/a/otro/checkout] [--detalle]

Compara KWS sobre los mismos PCM con el segmentador del Mac actual. Una base
también puede ser un directorio con kws.c y kws.h. Requiere Python 3, clang
y una voz instalada. Todas las muestras y binarios son temporales.
"""
import argparse
import array
import ctypes as C
from pathlib import Path
import random
import re
import shutil
import subprocess
import tempfile
import wave

MAC = Path(__file__).resolve().parent
CORE = MAC.parents[1] / "firmware" / "main"
TRAIN = (145, 165, 190)
TEST = (120, 132, 151, 158, 173, 181, 198, 211, 226, 240)
CLOSE = ("Hola coco", "Hola codo", "Hola color", "Hola Carles", "Hola coral",
         "Hola todo", "Hola Carlos", "Hola cómo", "Hola Google", "Hola Cora",
         "Hola", "Códol", "Oye Códol", "Bon dia Còdol")
OTHER = ("Buenos días", "Qué hora es", "Gracias", "Cómo estás", "Hasta luego",
         "Abre la puerta", "Dime algo", "Prueba de sonido", "Uno dos tres",
         "Bona nit", "Bon dia", "Moltes gràcies", "Quina hora és", "Molt bé")
GROUPS = ("positiva", "cerca", "otra")


def compile_kws(folder, source, tag):
    """El puente y el VAD se mantienen constantes al comparar versiones."""
    src = Path(source).resolve()
    if (src / "firmware/main").is_dir():
        src = src / "firmware/main"
    if src.name == "kws.c":
        src = src.parent
    out = folder / (tag + ".dylib")
    subprocess.run(["clang", "-std=c11", "-O2", "-dynamiclib", str(src / "kws.c"),
                    str(CORE / "vad.c"), str(MAC / "Bridge.c"), "-o", str(out)], check=True)
    lib = C.CDLL(str(out))
    for name, result, args in (
        ("codol_segment", C.c_size_t, [C.c_void_p, C.c_size_t, C.c_void_p, C.c_size_t, C.c_bool]),
        ("codol_kws_clear", None, []),
        ("codol_kws_train", C.c_bool, [C.c_void_p, C.c_size_t]),
        ("codol_kws_match", C.c_bool, [C.c_void_p, C.c_size_t, C.POINTER(C.c_float)]),
    ):
        fn = getattr(lib, name)
        fn.argtypes, fn.restype = args, result
    return lib


def evaluate(lib, cases):
    """Cada caso contiene categoría, texto, velocidad, entorno y PCM16LE."""
    lib.codol_kws_clear()
    buf = (C.c_int16 * 128000)()
    trained = 0
    results = []
    for group, text, rate, condition, data in cases:
        n = lib.codol_segment(data, len(data), buf, len(buf), True)
        valid = 4800 <= n <= 32000
        if group == "entrena":
            if valid and lib.codol_kws_train(buf, n):
                trained += 1
            continue
        if trained != 3:
            return []
        score = C.c_float()
        hit = valid and lib.codol_kws_match(buf, n, C.byref(score))
        results.append((group, text, rate, condition, n, hit, score.value))
    return results


def report(label, rows, detail):
    print(label)
    if not rows:
        print("  No se pudo entrenar el perfil de tres tomas. Sin medidas.")
        return
    for group, name in zip(GROUPS, ("Positivos", "Negativos parecidos", "Negativos distintos")):
        subset = [r for r in rows if r[0] == group]
        hits = sum(r[5] for r in subset)
        invalid = sum(not 4800 <= r[4] <= 32000 for r in subset)
        count = len(subset)
        if not count:
            continue
        kind = "aciertos" if group == "positiva" else "falsas activaciones"
        print(f"  {name} · {hits}/{count} {kind} ({100 * hits / count:.1f} %)"
              f" · {invalid} sin segmento válido")
        if detail:
            for _, text, rate, condition, n, hit, score in subset:
                print(f"    {text!r} {rate} ppm {condition} · {n} muestras"
                      f" · {score:.4f} · {'sí' if hit else 'no'}")


def voices():
    """Un perfil por idioma. Si falta el castellano, probar una voz alternativa."""
    if not shutil.which("say"):
        return
    try:
        lines = subprocess.check_output(["say", "-v", "?"], timeout=10,
                                        encoding="utf-8", errors="replace")
    except (OSError, subprocess.SubprocessError):
        return
    available = {}
    for line in lines.splitlines():
        m = re.match(r"^\s*(.*?)\s+([a-z]{2}_[A-Z]{2})\s+#", line)
        if m:
            available.setdefault(m[2], set()).add(m[1])
    for locales in (("es_ES", "es_MX", "es_US"), ("ca_ES",), ("en_US", "en_GB")):
        names = []
        for lang in locales:
            ordered = sorted(available.get(lang, ()),
                             key=lambda v: (not v.startswith(("Mónica", "Montse", "Paulina", "Samantha")), v))
            names.extend((lang, v) for v in ordered[:2])
        yield names


def say_pcm(folder, name, rate, phrase):
    # -o es obligatorio en TODAS las invocaciones de síntesis.
    output = folder / "voz.wav"
    if output.exists():
        output.unlink()
    subprocess.run(["say", "-v", name, "-r", str(rate), "--file-format=WAVE",
                    "--data-format=LEI16@16000", "-o", str(output), phrase],
                   check=True, timeout=12, stderr=subprocess.PIPE)
    with wave.open(str(output), "rb") as wav:
        if (wav.getframerate(), wav.getsampwidth(), wav.getnchannels()) != (16000, 2, 1):
            raise ValueError("Formato de voz no compatible")
        samples = array.array("h", wav.readframes(wav.getnframes()))
    if len(samples) < 2400 or len(samples) > 105000 or max(map(abs, samples)) < 100:
        raise ValueError("Voz vacía o duración inesperada")
    return samples


def prepare(folder, lang, name):
    rng = random.Random(20261228)
    target = "Hola Còdol" if lang == "ca_ES" else "Hola Códol"
    tests = [("entrena", target, r) for r in TRAIN]
    tests.extend(("positiva", target, r) for r in TEST)
    for group, texts in (("cerca", CLOSE), ("otra", OTHER)):
        tests.extend((group, text, 158 if i % 2 else 181) for i, text in enumerate(texts))
    cases = []
    for group, phrase, rate in tests:
        samples = say_pcm(folder, name, rate, phrase)
        scale = 12500.0 / max(map(abs, samples))
        # Desfase aleatorio respecto a la trama de 20 ms y silencio para VAD.
        pcm = array.array("h", [0]) * rng.randrange(3200, 3520)
        pcm.extend(round(x * scale) for x in samples)
        pcm.extend([0] * 8000)
        cases.append((group, phrase, rate, "limpia", pcm.tobytes()))
        if group != "entrena":
            noisy = array.array("h", (round(x * .5) + rng.randint(-205, 205) for x in pcm))
            cases.append((group, phrase, rate, "ruido", noisy.tobytes()))
    return cases


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, help="Checkout de referencia o carpeta con kws.c y kws.h")
    parser.add_argument("--detalle", action="store_true", help="Mostrar la puntuación de cada prueba")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="codol-voces-") as tmp:
        folder = Path(tmp)
        libraries = {}
        tested = 0
        for candidates in voices():
            for lang, name in candidates:
                if lang.startswith("en_") and tested:
                    break
                try:
                    cases = prepare(folder, lang, name)
                except (OSError, EOFError, ValueError, wave.Error, subprocess.SubprocessError):
                    print(f"Voz no disponible · {lang} · {name}")
                    continue
                if not libraries:
                    if args.base:
                        libraries["base"] = compile_kws(folder, args.base, "base")
                    libraries["actual"] = compile_kws(folder, CORE, "actual")
                for tag, lib in libraries.items():
                    report(f"{tag} · {lang} · {name}", evaluate(lib, cases), args.detalle)
                tested += 1
                break
        if not tested:
            print("OMITIDO · No se obtuvo audio válido de una voz local de macOS.")
        else:
            print("Prueba sintética por locutor. Las variantes con ruido proceden de las mismas"
                  " locuciones. El resultado no estima la tasa de aciertos con micrófono real.")


if __name__ == "__main__":
    main()
