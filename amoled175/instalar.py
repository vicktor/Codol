#!/usr/bin/env python3
"""Instala Còdol en la Waveshare 1.75C de 32 MB. Requiere esptool==4.9.0."""
import argparse
import getpass
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import warnings
import zlib

BASE = Path(__file__).resolve().parent
FLASH = 32 * 1024 * 1024
CONFIG = 0x610000
SECTOR = 4096
IMAGES = ((0, "bootloader.bin", 0x8000),
          (0x8000, "partition-table.bin", SECTOR),
          (0x10000, "codol_175.bin", CONFIG - 0x10000))
INSTALL = "Instala esptool con python3 -m pip install esptool==4.9.0"


def field(value, size, minimum, name):
    data = value.encode("utf-8")
    if not minimum <= len(data) < size or any(c in data for c in b"\x00\r\n"):
        raise ValueError(f"{name} debe tener entre {minimum} y {size-1} bytes, sin saltos de línea ni nulos.")
    return data.ljust(size, b"\0")


def voice_config(ssid, password, url, token):
    # URL pública del puente, nunca una clave o credenciales en la ruta.
    if not re.fullmatch(r"[a-zA-Z0-9._~-]{32,128}", token) or token.lower().startswith("sk-"):
        raise ValueError("Usa un token del puente de 32 a 128 caracteres, sin claves de OpenAI.")
    match = re.fullmatch(r"https://([a-zA-Z0-9.-]+)(?::([0-9]{1,5}))?((?:/[a-zA-Z0-9._~-]+)*)/voice", url)
    if (not match or not 1 <= int(match[2] or 443) <= 65535
            or len(match[1]) > 253
            or any(not re.fullmatch(r"[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?", label)
                   for label in match[1].split("."))
            or any(p in (".", "..") or p.lower().startswith("sk-") for p in match[3].split("/"))
            or token in url):
        raise ValueError("Usa https://dominio[:puerto]/voice o una ruta pública que termine en /voice, sin secretos.")
    body = (b"CODOL175" + field(ssid, 33, 1, "SSID") + field(password, 64, 8, "Contraseña")
            + field(url, 192, 1, "URL") + field(token, 129, 32, "Token"))
    return (body + struct.pack("<I", zlib.crc32(body))).ljust(SECTOR, b"\xff")


def ask_voice():
    print("Las credenciales se guardan en la flash de la placa en texto claro. Usa un token revocable.")
    with warnings.catch_warnings():
        # No aceptar la alternativa con eco si no hay terminal disponible.
        warnings.simplefilter("error", getpass.GetPassWarning)
        return voice_config(*(getpass.getpass(prompt) for prompt in
                              ("SSID Wi-Fi 2,4 GHz: ", "Contraseña Wi-Fi: ",
                               "URL HTTPS del puente (/voice): ", "Token del puente: ")))


def check_images():
    hashes = {}
    for line in (BASE / "SHA256.txt").read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        row = re.fullmatch(r"([0-9a-fA-F]{64})\s+\*?(?:\./)?([^/]+)", line)
        if not row or row[2] in hashes:
            raise ValueError("Formato inválido o duplicado en SHA256.txt.")
        hashes[row[2]] = row[1].lower()
    for offset, name, maximum in IMAGES:
        blob = (BASE / name).read_bytes()
        if not 0 < len(blob) <= maximum or hashlib.sha256(blob).hexdigest() != hashes.get(name):
            raise ValueError(f"Tamaño o SHA256 incorrecto en {name}. Descarga de nuevo el paquete completo.")
        if offset != 0x8000:
            if len(blob) < 24 or blob[0] != 0xE9 or blob[12:14] != b"\x09\x00":
                raise ValueError(f"{name} no contiene una imagen ESP32-S3.")
            continue
        entries = [struct.unpack_from("<HBBII", blob, i) for i in range(0, len(blob)-31, 32)
                   if blob[i:i+2] == b"\xaa\x50"]
        if ((0x50AA, 0, 0, 0x10000, CONFIG-0x10000) not in entries
                or (0x50AA, 1, 0x40, CONFIG, SECTOR) not in entries
                or (0x50AA, 1, 2, 0x620000, 32768) not in entries):
            raise ValueError("La tabla de particiones no corresponde a Còdol 1.75C.")


def find_port():
    ports = sorted(Path("/dev").glob("cu.usbmodem*"))
    if len(ports) != 1:
        raise ValueError(f"Hay {len(ports)} puertos USB detectados. Comprueba el cable y usa --port /dev/cu.usbmodem…")
    return str(ports[0])


def tool(*args):
    cmd = [sys.executable, "-m", "esptool", *args]
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    if p.returncode:
        if args == ("version",):
            raise ValueError(INSTALL)
        # No mostrar el volcado de depuración de la transferencia.
        raise ValueError("Falló esptool. Cierra el monitor serie y comprueba el puerto y el modo BOOT."
                         " Si la escritura se interrumpió, repite la instalación.")
    return p.stdout


def identify(device):
    info = tool(*device, "--after", "no_reset", "flash_id")
    mac = re.search(r"^MAC: ((?:[0-9a-f]{2}:){5}[0-9a-f]{2})$", info, re.M | re.I)
    if (not re.search(r"^Chip is ESP32-S3\b", info, re.M)
            or not re.search(r"^Detected flash size: 32MB$", info, re.M) or not mac):
        raise ValueError("Se necesita un ESP32-S3 con flash de 32 MB y MAC legible. No se ha escrito nada.")
    return mac[1].lower()


def backup(device, mac):
    folder = BASE / "privado"
    if folder.is_symlink():
        raise ValueError("La carpeta privado no puede ser un enlace.")
    folder.mkdir(mode=0o700, exist_ok=True)
    folder.chmod(0o700)
    image = folder / ("original-" + mac.replace(":", "") + ".bin")
    digest = image.with_suffix(".sha256")
    if image.is_symlink() or digest.is_symlink():
        raise ValueError("La copia no puede ser un enlace.")
    if image.exists() or digest.exists():
        if (not image.is_file() or image.stat().st_size != FLASH or not digest.is_file()
                or hashlib.sha256(image.read_bytes()).hexdigest() != digest.read_text().strip()):
            raise ValueError("La copia existente está incompleta o dañada. Se conserva sin modificar.")
        print(f"Copia verificada en {image}")
        return
    print("Guardando los 32 MB originales en privado/. Puede tardar varios minutos.", flush=True)
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        tmp = Path(temp) / image.name
        tmp.touch(mode=0o600)
        info = tool(*device, "--after", "no_reset", "read_flash", "--flash_size", "32MB",
                    "0", hex(FLASH), str(tmp))
        if f"mac: {mac}" not in info.lower().splitlines() or tmp.stat().st_size != FLASH:
            raise ValueError("Cambió la placa o se interrumpió la copia. No se ha escrito la flash.")
        check = Path(temp) / digest.name
        check.touch(mode=0o600)
        check.write_text(hashlib.sha256(tmp.read_bytes()).hexdigest() + "\n", encoding="ascii")
        # No sobrescribir una copia creada por otra instalación simultánea.
        os.link(tmp, image)
        os.link(check, digest)
    print(f"Guarda esta copia en un lugar privado. Puede contener datos personales.\n{image}")


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__, allow_abbrev=False,
                                  epilog="Sin --voz ni --eco se conserva la configuración existente.")
    cli.add_argument("--port", help="Puerto serie. En Mac se detecta un único /dev/cu.usbmodem*.")
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--voz", action="store_true", help="Pedir credenciales de Wi-Fi y del puente de voz.")
    mode.add_argument("--eco", action="store_true", help="Borrar la configuración del puente y usar eco local.")
    args = cli.parse_args(argv)
    check_images()
    if "4.9.0" not in tool("version").splitlines():
        raise ValueError(INSTALL)
    port = args.port or find_port()
    device = ("--chip", "esp32s3", "--port", port, "--baud", "460800")
    mac = identify(device)
    print(f"Puerto {port} · ESP32-S3 · 32 MB · MAC {mac}")
    print("Comprueba que es una Waveshare ESP32-S3-Touch-AMOLED-1.75C. No desconectes el cable.")
    print("Se sustituye el firmware. " + ("Se configura la voz." if args.voz else
          "Se borra la configuración de voz." if args.eco else "Se conserva la configuración de voz."))
    if input("Escribe INSTALAR para continuar: ").strip() != "INSTALAR":
        print("Cancelado sin escribir la flash. Pulsa RESET para salir del cargador.")
        return 1
    config = None
    if args.voz:
        config = ask_voice()
    elif args.eco:
        config = b"\xff" * SECTOR
    backup(device, mac)
    if identify(device) != mac:
        raise ValueError("El dispositivo ha cambiado. Instalación cancelada.")
    check_images()
    with tempfile.TemporaryDirectory(prefix="codol175-") as temp:
        files = []
        for offset, name, _ in IMAGES:
            files.extend([hex(offset), str(BASE / name)])
        if config is not None:
            cfg = Path(temp) / "config.bin"
            cfg.touch(mode=0o600)
            cfg.write_bytes(config)
            files.extend([hex(CONFIG), str(cfg)])
        print("Escribiendo y verificando el firmware…", flush=True)
        tool(*device, "--after", "hard_reset", "write_flash", *files)
    print("Instalación terminada. La placa se reiniciará.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, EOFError, KeyboardInterrupt, getpass.GetPassWarning) as exc:
        sys.exit(f"Instalación detenida. {exc}")
