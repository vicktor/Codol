"""Añade ejemplos sintéticos con distintas vocales, ritmo y realización de la d.

Las etiquetas son de la palabra encargada al sintetizador. No se presupone que
una voz de otro idioma pronuncie Còdol como lo haría una persona.
"""
import argparse
import ctypes as C
from pathlib import Path
import tempfile

import numpy as np
from frases_base import ROOT, OTHER, NEAR, Synth, build, utterance, segment

TRAIN = ('it+m2','it+f4','pt+m3','fr+m3','ro+f4','eu+f3','es+f3','es+m4',
         'ca+m4','ca+f2','de+m2','fr+f1','en-us+m1','pt+f1','es+m3','ca+m2')
DEV = ('it+m1','fr+f2','pt+m2','en-us+m3','de+f1','eu+m2','ro+m3','tr+f2','es+m6','ca+f5')


def phrase(lab, rng):
    salutation = str(rng.choice(['Ola', 'Hola', 'Ola', 'Óla']))
    if lab == 2:
        if rng.random() < .32:
            return str(rng.choice(OTHER))
        near = ('kodo','koko','koro','koto','kolor','kola','tono','konor','kodos','todo')
        word = str(rng.choice(near if rng.random()<.42 else NEAR))
    else:
        word = str(rng.choice(['Còdol','Códol','Códol','kodol','Kódol','kòdol','Codol','kódul','còdul','kódol']))
    if lab == 0 or (lab == 2 and rng.random() < .5):
        word = salutation + (', ' if rng.random() < .1 else ' ') + word
    return word


def room(raw, rng):
    # Filtro de banda suave, reverberación y cambios de distancia.
    a = np.frombuffer(raw, '<i2').astype(float)
    n = len(a)
    k = np.arange(n//2+1)*16000/n
    curve = rng.normal(0, 3.5, 9)
    gains = np.interp(k, [0,80,180,360,720,1400,2700,5000,8000],curve)
    a = np.fft.irfft(np.fft.rfft(a) * 10**(gains/20),n=n)
    if rng.random()<.65:
        length = int(rng.uniform(1200,4600))
        v = rng.normal(size=length)*np.exp(-np.arange(length)*4/length)
        v[:110] = 0
        a += np.convolve(a, v/np.linalg.norm(v)*rng.uniform(.08,.55))[:n]
    return np.rint(a / np.max(np.abs(a)) * rng.uniform(2200,20200)).astype('<i2').tobytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--dev", action="store_true")
    args = parser.parse_args()
    args.folder.mkdir(parents=True,exist_ok=True)
    if any(args.folder.iterdir()):
        parser.error("Se necesita un directorio vacío")
    rng = np.random.default_rng(108 if args.dev else 191224)
    synth = Synth()
    buf = (C.c_int16 * 128000)()
    ix = 0
    with tempfile.TemporaryDirectory() as work:
        lib = build(ROOT, ROOT, Path(work)/'seg.dylib')
        for speaker in DEV if args.dev else TRAIN:
            for label in range(3):
                size = (10 if args.dev else 36) * (2 if label==2 else 1)
                for i in range(size):
                    if args.dev:
                        if label == 2:
                            word = ('kodo','koko','koro','koto','kolor','kola')[i//2] if i<12 else None
                            text = ('Ola ' if i%2 else '') + word if word else OTHER[i-12]
                        else:
                            text = ('Ola ' if label==0 else '') + ('kodol' if i%2 else 'codol')
                    else:
                        text = phrase(label, rng)
                    for attempt in range(10):
                        raw = utterance(synth, rng, speaker, text)
                        if not args.dev:
                            raw = room(raw, rng)
                        data, _ = segment(lib, buf, raw)
                        if data:
                            break
                    if not data:
                        raise ValueError("Sin segmento válido")
                    ix += 1
                    (args.folder/f"{label}-{ix:04d}.s16").write_bytes(data)
            print(speaker,ix,flush=True)


if __name__ == "__main__":
    main()
