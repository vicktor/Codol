#!/usr/bin/env python3
"""Firma local de firmware OTA de Còdol 1.75C. No conecta con la placa ni usa la red."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import stat
import struct
import sys
import tempfile

BASE = Path(__file__).resolve().parent
OWNER_DIR = Path.home() / "Library/Application Support/Codol/ota"
MAX_IMAGE = 6 * 1024 * 1024
KEY_NAME = "propietario.pem"
PUBLIC_NAME = "propietario.x963"


def private_file(path):
    info = path.lstat()
    if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid()
            or info.st_mode & 0o077 or info.st_nlink != 1):
        raise ValueError(f"Comprueba los permisos del archivo privado {path}.")


def create_once(path, data):
    # Publish only a complete file, never replace an existing key or symlink.
    with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
        pending = Path(tmp) / path.name
        pending.touch(mode=0o600)
        pending.write_bytes(data)
        os.link(pending, path)


def owner_key():
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import ec

    folder = OWNER_DIR
    folder.mkdir(mode=0o700, parents=True, exist_ok=True)
    info = folder.lstat()
    if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077):
        raise ValueError(f"La carpeta {folder} debe ser privada y de tu propiedad.")
    private = folder / KEY_NAME
    public = folder / PUBLIC_NAME
    if not os.path.lexists(private):
        if os.path.lexists(public):
            raise ValueError(f"Falta {private}. Restaura la copia privada antes de continuar.")
        key = ec.generate_private_key(ec.SECP256R1())
        create_once(private, key.private_bytes(serialization.Encoding.PEM,
                                              serialization.PrivateFormat.PKCS8,
                                              serialization.NoEncryption()))
        print(f"Nueva clave privada en {private}. Conserva una copia segura. No la compartas.")
    private_file(private)
    key = serialization.load_pem_private_key(private.read_bytes(), password=None)
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError("La clave del propietario no es de tipo P-256.")
    point = key.public_key().public_bytes(serialization.Encoding.X962,
                                         serialization.PublicFormat.UncompressedPoint)
    if not os.path.lexists(public):
        create_once(public, point)
    private_file(public)
    if public.read_bytes() != point:
        raise ValueError("La clave pública no coincide con la privada. Comprueba tu copia de seguridad.")
    return key, point


def owner_public():
    return owner_key()[1]


def image_version(image):
    # ESP-IDF 5.4.2 esp_image_header_t, esp_image_segment_header_t, esp_app_desc_t.
    if (not 336 <= len(image) <= MAX_IMAGE or len(image) % 16 or image[0] != 0xE9
            or not 1 <= image[1] <= 16 or image[12:14] != b"\x09\x00" or image[23] != 1):
        raise ValueError("Se necesita una imagen ESP32-S3 de Còdol con SHA-256.")
    if (struct.unpack_from("<I", image, 28)[0] < 256
            or struct.unpack_from("<I", image, 32)[0] != 0xABCD5432
            or image[80:112].split(b"\0", 1)[0] != b"codol_175"):
        raise ValueError("Esta imagen no corresponde al firmware de la 1.75C.")
    version = image[48:80].split(b"\0", 1)[0]
    if not re.fullmatch(rb"[1-9][0-9]{0,17}", version):
        raise ValueError("La imagen no contiene una versión numérica compatible con OTA.")
    offset = 24
    for _ in range(image[1]):
        if offset + 8 > len(image) - 32:
            raise ValueError("Falta un segmento de la imagen.")
        length = struct.unpack_from("<I", image, offset + 4)[0]
        offset += 8 + length
    # The checksum occupies the last byte before the 16-byte boundary.
    if ((offset + 16) & ~15) + 32 != len(image):
        raise ValueError("La imagen tiene un tamaño o relleno incorrecto.")
    if hashlib.sha256(image[:-32]).digest() != image[-32:]:
        raise ValueError("No coincide el SHA-256 interno de la aplicación.")
    return version.decode("ascii")


def signed_payload(image):
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec, utils

    version = image_version(image)
    key, _ = owner_key()
    signature = key.sign(image, ec.ECDSA(hashes.SHA256()))
    key.public_key().verify(signature, image, ec.ECDSA(hashes.SHA256()))
    r, s = utils.decode_dss_signature(signature)
    return version, r.to_bytes(32, "big") + s.to_bytes(32, "big") + image


def read_kit(folder):
    app = folder / "codol_175.bin"
    if not 336 <= app.stat().st_size <= MAX_IMAGE:
        raise ValueError("El tamaño del firmware no corresponde a la 1.75C.")
    hashes = (folder / "SHA256.txt").read_text(encoding="utf-8").splitlines()
    expected = [line.split()[0].lower() for line in hashes
                if re.fullmatch(r"[a-fA-F0-9]{64}\s+\*?(?:\./)?codol_175\.bin", line)]
    image = app.read_bytes()
    if [hashlib.sha256(image).hexdigest()] != expected:
        raise ValueError("Comprueba codol_175.bin y SHA256.txt del mismo paquete.")
    return image


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    cli.add_argument("carpeta", type=Path, nargs="?", default=BASE,
                     help="Carpeta del kit que contiene codol_175.bin y SHA256.txt.")
    args = cli.parse_args(argv)
    image = read_kit(args.carpeta)
    version = image_version(image)
    prefix = hashlib.sha256(image).hexdigest()[:12]
    dest = args.carpeta / f"Codol-175C-{version}-{prefix}.codol"
    if os.path.lexists(dest):
        raise ValueError(f"Ya existe {dest}. Si quieres volver a firmar, guarda antes el archivo anterior.")
    print("Firma solo firmware de una fuente de confianza. Comprueba el origen del paquete.")
    print(f"Còdol 1.75C · versión {version} · SHA-256 {hashlib.sha256(image).hexdigest()}")
    if input("Escribe FIRMAR para crear el paquete: ").strip() != "FIRMAR":
        print("Cancelado sin firmar.")
        return 1
    _, packet = signed_payload(image)
    create_once(dest, packet)
    print(f"Paquete firmado en {dest}")
    print("Abre el panel de Còdol y selecciona este archivo .codol para actualizar la placa.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, TypeError, ImportError, EOFError, KeyboardInterrupt) as exc:
        sys.exit(f"Firma detenida. {exc}")
