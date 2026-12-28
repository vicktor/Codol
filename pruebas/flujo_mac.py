"""Prueba del conversor de audio nativo y la escucha continua del simulador."""
import os
from pathlib import Path
import subprocess
import tempfile
import numpy as np
from validar_voces import Synth, VOICES, OTHER, CLOSE


ROOT = Path(__file__).resolve().parents[1]
MAC = ROOT / "prototipo/mac"
FW = ROOT / "firmware/main"


def samples(tmp):
    synth = Synth()
    rng = np.random.default_rng(1284)
    for i, speaker in enumerate(VOICES):
        target = "Hola Còdol" if speaker.startswith("ca") else "Hola Códol"

        def pcm(text, rate, mode):
            return synth.render(speaker, rate, rng.integers(43, 58), text, mode, rng)

        for n, rate in enumerate([146, 167, 184]):
            (tmp / f"{i}-{n}.s16").write_bytes(pcm(target, rate, "normal"))
        data = []
        for mode in ("normal", "micro", "ruido"):
            for speed in [132, 159, 187, 209]:
                data.append(pcm(target, speed, mode))
        for text in OTHER[:6] + CLOSE[:6]:
            data.append(pcm(text, rng.integers(148, 185), "normal"))
        (tmp / f"{i}-stream.s16").write_bytes(b"".join(data))


def main():
    with tempfile.TemporaryDirectory(prefix="codol-flujo-") as directory:
        tmp = Path(directory)
        samples(tmp)
        env = dict(os.environ, MACOSX_DEPLOYMENT_TARGET="13.0")
        env.pop("OPENAI_API_KEY", None)
        env.pop("CODOL_TOKEN", None)
        objs = []
        flag = "-DCODOL_KWS_INTERACTIVE"
        for src in [FW / "vad.c", FW / "kws.c", MAC / "Bridge.c"]:
            obj = tmp / src.with_suffix(".o").name
            subprocess.run(["xcrun", "clang", "-O2", "-std=c11", flag, "-c", src, "-o", obj],
                           env=env, check=True)
            objs.append(obj)
        exe = tmp / "flujo"
        subprocess.run(["xcrun", "swiftc", "-swift-version", "5", "-O", "-module-cache-path",
                        tmp / "Modules", "-Xcc", flag, "-import-objc-header", MAC / "Bridge.h",
                        MAC / "Capture.swift", ROOT / "pruebas/FlujoMac.swift", *objs, "-o", exe],
                       env=env, check=True)
        subprocess.run([exe, tmp], env=env, check=True)


if __name__ == "__main__":
    main()
