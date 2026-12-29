#!/usr/bin/env python3
"""Analiza un WAV local con la escucha continua y la IA Mac sin correcciones.

Deja al menos un segundo de pausa entre frases. No guarda audio salvo con --out.
Las etiquetas son 0 para «Hola Còdol», 1 para «Còdol» y 2 para otra frase.
"""
import argparse
import ctypes as C
from pathlib import Path
import subprocess
import tempfile
import wave

import numpy as np
from aprender import MAC, ROOT, SIZE, encoder

RATE = 16000
NAMES = ("Hola Còdol", "Còdol", "otra")


def installed_encoder(build):
    models = {}
    for version in build.glob("*"):
        parts = version.name.split(".")
        if not all(p.isdecimal() for p in parts):
            continue
        path = version / "Codol.app/Contents/Resources/Encoder.f16"
        if path.is_file():
            models[tuple(map(int, parts))] = path
    if not models:
        raise ValueError("Falta Encoder.f16 en el simulador local. Indica su ruta con --encoder.")
    return models[max(models)]


def segments(wav, tmp):
    """El puente real recorta la pausa final. Consultar el tamaño previo al
    último bloque permite fechar el inicio incluso si se agotó el búfer."""
    so = tmp / "stream.dylib"
    subprocess.run(["cc", "-O2", "-std=c11", "-dynamiclib", "-I", MAC,
                    ROOT / "firmware/main/vad.c", "-x", "c", "-", "-o", so],
                   input=b'#include "Bridge.c"\nsize_t pending(void){return stream.size;}\n'
                         b'int frame(void){return FRAME;} int flush(void){return WAKE_MAX_QUIET;}\n',
                   check=True)
    lib = C.CDLL(str(so))
    lib.pending.restype = C.c_size_t
    feed = lib.codol_stream_feed
    feed.argtypes = [C.c_void_p, C.c_size_t, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)]
    feed.restype = C.c_size_t
    lib.codol_stream_reset()
    frame = lib.frame()
    buf = (C.c_int16 * 128000)()
    used = C.c_size_t()
    with wave.open(str(wav), "rb") as src:
        if src.getparams()[:3] != (1, 2, RATE) or src.getcomptype() != "NONE":
            raise ValueError("Se necesita WAV mono PCM16 a 16 kHz")
        length = src.getnframes()
        # Completar el último bloque y cerrar la última frase como al soltar el botón.
        for pos in range(0, length + frame * lib.flush(), frame):
            block = src.readframes(frame)
            if len(block) != 2 * max(0, min(frame, length - pos)):
                raise ValueError("WAV truncado")
            start = pos - lib.pending()
            count = feed(block.ljust(frame * 2, b"\0"), frame * 2, buf, len(buf), C.byref(used))
            if count:
                yield start, C.string_at(buf, 2 * count)
                C.memset(buf, 0, C.sizeof(buf))


def classify(data, get, head):
    if not 4800 <= len(data) // 2 <= 32000:
        return None, "fuera de 0,30–2 s"
    try:
        raw = get(data)
    except ValueError:
        return None, "señal no analizable"
    mean, inv, *weights = head[:-3].reshape(5, -1)
    z = np.clip((raw[2304:] - mean) * inv, -5, 5)
    # Acumular desde el sesgo y en el mismo orden Float que Neural.swift.
    terms = np.stack(weights) * z
    terms[:, 0] += head[-3:]
    scores = np.cumsum(terms, axis=1, dtype=np.float32)[:, -1]
    if not np.all(np.isfinite(scores)) or not np.any(z):
        return None, "sin resultado"
    target = 0 if scores[0] > scores[1] else 1
    label = target if scores[target] > scores[2] else 2
    return label, " ".join(f"{s:8.4f}" for s in scores) + "  " + NAMES[label]


def export(out, rows, labels):
    parent = out.parent.resolve(strict=True)
    if not any(parent.is_relative_to(Path(p).resolve()) for p in ("/tmp", tempfile.gettempdir())):
        raise ValueError("--out debe ser una carpeta nueva en /tmp o $TMPDIR")
    folder = parent / out.name
    folder.mkdir(mode=0o700)
    for i, (_, data) in enumerate(rows):
        prefix = labels[i] + "-" if labels else ""
        with (folder / f"{prefix}{i+1:03}.s16").open("xb") as f:
            f.write(data)
    print(f"{len(rows)} segmentos PCM16 en {folder}. Bórralos al terminar.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wav", type=Path)
    parser.add_argument("--out", type=Path, help="Carpeta temporal nueva para exportar PCM16")
    parser.add_argument("--labels", help="Una etiqueta por toma en orden, por ejemplo 0120")
    parser.add_argument("--encoder", type=Path, help="Ruta a Encoder.f16. Por defecto usa la versión local más reciente.")
    args = parser.parse_args()
    if args.labels is not None and (not args.labels or set(args.labels) - set("012")):
        parser.error("--labels solo admite 0, 1 o 2")
    try:
        with tempfile.TemporaryDirectory() as work:
            rows = list(segments(args.wav, Path(work)))
            print(f"{len(rows)} segmentos VAD. Tiempos en segundos, niveles en dBFS.")
            if not rows:
                parser.error("No se detectaron frases")
            head = np.fromfile(MAC / "Frases.f32", "<f4")
            if head.size != (SIZE - 2304) * 5 + 3 or not np.isfinite(head).all():
                raise ValueError("Frases.f32 no válido")
            get = encoder(Path(work), args.encoder or installed_encoder(MAC / "build"))
            print("  #  inicio     fin  duración    RMS   pico    Hola    Còdol     otra  decisión")
            results = []
            for i, (start, data) in enumerate(rows, 1):
                x = np.frombuffer(data, "<i2").astype(float) / 32768
                rms, peak = 20 * np.log10([np.sqrt(np.mean(x*x)), np.max(np.abs(x))])
                label, detail = classify(data, get, head)
                results.append(label)
                print(f"{i:3} {start/RATE:7.2f} {(start+len(x))/RATE:7.2f} {len(x)/RATE:8.2f}"
                      f" {rms:6.1f} {peak:6.1f} {detail}")
            print("Las tres puntuaciones son lineales, no probabilidades.")
            if args.labels:
                if len(args.labels) != len(rows):
                    parser.error(f"{len(args.labels)} etiquetas y {len(rows)} segmentos. Sin exportar.")
                hits = sum(int(t) == r for t, r in zip(args.labels, results))
                print(f"{hits}/{len(rows)} coincidencias con las etiquetas.")
            if args.out:
                export(args.out, rows, args.labels)
    except (OSError, EOFError, ValueError, wave.Error, subprocess.CalledProcessError) as exc:
        parser.error(str(exc) or "No se pudo leer el WAV")


if __name__ == "__main__":
    main()
