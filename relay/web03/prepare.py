"""Publish only the three checked, public images from a trusted Actions kit."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT.parents[1] / "amoled175"))
import instalar
import firmar


def prepare(kit, output):
    instalar.BASE = Path(kit).resolve(strict=True)
    instalar.check_images()
    data = [(addr, name, (instalar.BASE / name).read_bytes()) for addr, name, _ in instalar.IMAGES]
    version = firmar.image_version(data[2][2])
    output.mkdir(exist_ok=True,parents=True)
    manifest = {"board":"ESP32-S3-Touch-AMOLED-1.75C","version":version,"files":[]}
    with tempfile.TemporaryDirectory(dir=output) as temp:
        staging = Path(temp)
        for addr, name, blob in data:
            # Reject a changed source between inspection and packaging.
            (staging/name).write_bytes(blob)
            manifest["files"].append(dict(address=addr,name=name,bytes=len(blob),
                                          sha256=hashlib.sha256(blob).hexdigest()))
        (staging/"SHA256.txt").write_bytes((instalar.BASE/"SHA256.txt").read_bytes())
        instalar.BASE = staging
        instalar.check_images()
        (staging/"manifest.json").write_text(json.dumps(manifest),encoding="utf-8")
        for name in [i[1] for i in data]+["manifest.json"]:
            (staging/name).replace(output/name)
    return version


if __name__=="__main__":
    if len(sys.argv)!=2:
        raise SystemExit("Uso: python3 prepare.py DIRECTORIO_DEL_KIT")
    print("Còdol 1.75C",prepare(sys.argv[1],ROOT/"build"))
