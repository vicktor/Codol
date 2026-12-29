"""Pack only the multilingual Whisper tiny audio encoder. No download or network."""
import argparse
import hashlib
import os
from pathlib import Path
import sys

REVISION = "d90ca5fe260221311c53c58e660288d3deb8d356"
CHECK = "dcb76c6586fc06cbdac6dd21f14cfd129cc4cdd9dce19bf4ffa62e59cbe6e6d1"
COUNT = 7633152


def model_path():
    root = Path(os.environ.get("HF_HOME", Path.home()/".cache/huggingface"))
    cached = root/"hub/models--Systran--faster-whisper-tiny/snapshots"/REVISION/"model.bin"
    return Path(os.environ.get("CODOL_WHISPER_TINY", cached)).expanduser()


def order():
    for layer in ("conv1", "conv2"):
        for param in ("weight", "bias"):
            yield f"encoder/{layer}/{param}"
    for i in range(4):
        for layer in ("self_attention", "ffn"):
            for param in ("layer_norm/gamma", "layer_norm/beta",
                          "linear_0/weight", "linear_0/bias",
                          "linear_1/weight", "linear_1/bias"):
                yield f"encoder/layer_{i}/{layer}/{param}"


def pack(path, dest):
    # This converter deliberately only accepts the audited FP16 checkpoint.
    if hashlib.sha256(path.read_bytes()).hexdigest() != CHECK:
        raise ValueError("Se necesita el modelo multilingüe Systran/faster-whisper-tiny de la revisión " + REVISION)
    arrays = {}
    with path.open("rb") as f:
        def number(n):
            return int.from_bytes(f.read(n), "little")
        if number(4) != 6 or f.read(number(2)) != b"WhisperSpec\x00" or number(4) != 3:
            raise ValueError("Versión de CTranslate2 inesperada")
        for _ in range(number(4)):
            key = f.read(number(2))[:-1].decode()
            f.seek(4*number(1), 1)
            datatype, n = number(1), number(4)
            if key.startswith("encoder/") and datatype == 4:
                arrays[key] = f.read(n)
            else:
                f.seek(n, 1)
    raw = b"".join(arrays[name] for name in order())
    if len(raw) != COUNT*2:
        raise ValueError("Dimensiones del codificador incorrectas")
    # Keep half precision on disk. Expand once in memory at application launch.
    dest.write_bytes(raw)
    print("Codificador local listo", hashlib.sha256(raw).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dest", type=Path)
    parser.add_argument("--source", type=Path, default=model_path())
    parser.add_argument("--optional", action="store_true")
    args = parser.parse_args()
    if args.optional and not os.getenv("CODOL_WHISPER_TINY") and not args.source.is_file():
        print("Sin modelo local. Se compilará el modo de placa.")
        sys.exit(0)
    pack(args.source, args.dest)
