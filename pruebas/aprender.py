"""Entrena y evalúa localmente el detector opcional de dos frases en macOS."""
import ctypes as C
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
MAC = ROOT / "prototipo/mac"
SIZE = 384 * 6 * 5


def encoder(tmp, weights):
    so = tmp / "encoder.dylib"
    subprocess.run(["cc", "-O3", "-std=c11", "-dynamiclib", MAC/"Acoustic.c",
                    MAC/"AcousticMel.c", MAC/"AcousticFeatures.c",
                    "-framework", "Accelerate", "-o", so], check=True)
    lib = C.CDLL(str(so))
    lib.codol_acoustic_features.argtypes = [C.c_void_p, C.c_void_p, C.c_int, C.c_void_p]
    lib.codol_acoustic_features.restype = C.c_int
    w = np.fromfile(weights, "<f2").astype(np.float32)
    if w.size != 7633152:
        raise ValueError("Revisa el codificador de voz")

    def get(data):
        row = np.zeros(SIZE, np.float32)
        ok = lib.codol_acoustic_features(w.ctypes.data, data, len(data)//2, row.ctypes.data)
        if not ok:
            raise ValueError("No se pudo analizar la señal")
        return row

    return get


def extract(folder, get):
    files = sorted(folder.glob("[012]-*.s16"), key=lambda f: f.name[2:])
    if not files:
        raise ValueError("Faltan señales sintéticas")
    x = np.empty((len(files), SIZE), dtype=np.float32)
    y = np.array([int(f.name[0]) for f in files], dtype=np.int32)
    start = time.monotonic()
    for i, f in enumerate(files):
        try:
            x[i] = get(f.read_bytes())
        except ValueError as exc:
            raise RuntimeError(f"No se pudo analizar {f.name}") from exc
        if not i%500:
            print(folder.name, i, "%.3f s" % (time.monotonic()-start),flush=True)
    return x,y


def fit(x, y):
    """Regresión con penalización L2 sobre los cuatro bloques de atención."""
    x = x[:, 2304:]
    mean = x.mean(axis=0)
    inv = 1 / np.maximum(.001, x.std(axis=0))
    z = np.clip((x - mean)*inv, -5, 5)
    targets = np.eye(3, dtype=np.float32)[y]
    bias = targets.mean(axis=0)
    # Accelerate puede dejar activas excepciones de coma flotante al
    # multiplicar matrices. Comprobar explícitamente los valores finales.
    with np.errstate(all="ignore"):
        gram = (z @ z.T) / z.shape[1]
        gram.flat[::len(z)+1] += .01
        alpha = np.linalg.solve(gram, targets-bias)
        weights = (alpha.T @ z) / z.shape[1]
    result = np.concatenate((mean, inv, weights.ravel(), bias)).astype("<f4")
    if not np.all(np.isfinite(result)):
        raise ValueError("Coeficientes inválidos")
    return result


def evaluate(head, x, y):
    mean, inv, *w = head[:-3].reshape(5,-1)
    z = np.clip((x[:,2304:]-mean)*inv, -5, 5)
    with np.errstate(all="ignore"):
        scores = z @ np.stack(w).T + head[-3:]
    if not np.all(np.isfinite(scores)):
        raise ValueError("Resultado inválido")
    guess = scores.argmax(1)
    cm = np.zeros((3,3), dtype=int)
    np.add.at(cm, (y, guess), 1)
    print("Filas reales, columnas predichas (Hola Còdol, Còdol, otra)")
    print(cm)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("Uso: aprender.py encoder.f16 carpeta_con_train_extra_y_test Frases.f32")
    path = Path(sys.argv[2])
    with tempfile.TemporaryDirectory() as work:
        get = encoder(Path(work), Path(sys.argv[1]))
        x, y = extract(path/"train", get)
        extra, labels = extract(path/"extra", get)
        model = fit(np.vstack((x, extra)), np.concatenate((y, labels)))
        model.tofile(sys.argv[3])
        evaluate(model, *extract(path/"test", get))
