"""Contrato OTA. Solo datos y claves efímeras en una carpeta temporal."""
import contextlib
import hashlib
import io
import os
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import firmar

try:
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec, utils
except ImportError:
    if os.getenv("CI"):
        raise
    ec = None


def image(version=b"2026122901", project=b"codol_175"):
    data = bytearray(304)
    data[:2] = bytes([0xE9, 1])
    data[12] = 9
    data[23] = 1
    struct.pack_into("<II", data, 28, 256, 0xABCD5432)
    data[48:48+len(version)] = version
    data[80:80+len(project)] = project
    data[-1] = 0xEF
    for byte in data[32:288]:
        data[-1] ^= byte
    return bytes(data) + hashlib.sha256(data).digest()


class ImageTest(unittest.TestCase):
    def test_descriptor(self):
        blob = image()
        self.assertEqual(firmar.image_version(blob), "2026122901")
        for bad in (b"", blob[:-16], blob + bytes(16), image(project=b"codol_175_copy"),
                    image(version=b"v2"), image(version=b"0123"), image(version=b"0"),
                    image(version=b"1" * 19)):
            with self.assertRaises(ValueError):
                firmar.image_version(bad)
        for offset in (0, 1, 12, 23, 28, 32, 170, -1):
            bad = bytearray(blob)
            bad[offset] ^= 1
            with self.assertRaises(ValueError):
                firmar.image_version(bad)


@unittest.skipUnless(ec, "Se necesita cryptography para probar la firma local")
class SignTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.vault = self.root / "private"
        self.key = self.vault / firmar.KEY_NAME
        self.kit = self.root / "kit"
        self.kit.mkdir()
        self.app = image()
        (self.kit / "codol_175.bin").write_bytes(self.app)
        (self.kit / "SHA256.txt").write_text(hashlib.sha256(self.app).hexdigest() + "  codol_175.bin\n")
        for change in (patch.object(firmar, "OWNER_DIR", self.vault),
                       patch("builtins.input", return_value="FIRMAR"),
                       contextlib.redirect_stdout(io.StringIO())):
            change.__enter__()
            self.addCleanup(change.__exit__, None, None, None)

    def test_owner_signature(self):
        point = firmar.owner_public()
        self.assertEqual(len(point), 65)
        self.assertEqual(point, (self.vault / firmar.PUBLIC_NAME).read_bytes())
        self.assertEqual(self.key.stat().st_mode & 0o777, 0o600)
        self.assertEqual(self.vault.stat().st_mode & 0o777, 0o700)
        self.assertEqual(firmar.main([str(self.kit)]), 0)
        self.assertEqual(point, firmar.owner_public())
        packet = next(self.kit.glob("*.codol")).read_bytes()
        self.assertEqual(packet[64:], self.app)
        self.assertEqual(len(list(self.kit.iterdir())), 3)
        key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), point)
        signature = utils.encode_dss_signature(int.from_bytes(packet[:32], "big"),
                                               int.from_bytes(packet[32:64], "big"))
        key.verify(signature, packet[64:], ec.ECDSA(hashes.SHA256()))
        other = ec.generate_private_key(ec.SECP256R1()).public_key()
        for candidate, data in ((other, self.app), (key, self.app[:-1])):
            with self.assertRaises(InvalidSignature):
                candidate.verify(signature, data, ec.ECDSA(hashes.SHA256()))
        with self.assertRaises(ValueError):
            firmar.main([str(self.kit)])

    def test_cancel_and_wrong_package(self):
        with patch("builtins.input", return_value=""):
            self.assertEqual(firmar.main([str(self.kit)]), 1)
        (self.kit / "codol_175.bin").write_bytes(image(version=b"2026122902"))
        with self.assertRaises(ValueError):
            firmar.main([str(self.kit)])
        self.assertFalse(self.vault.exists())
        self.assertFalse(list(self.kit.glob("*.codol")))

    def test_permissions_missing_key_and_link(self):
        firmar.owner_public()
        self.key.chmod(0o644)
        with self.assertRaises(ValueError):
            firmar.owner_public()
        self.key.unlink()
        with self.assertRaises(ValueError):
            firmar.owner_public()
        self.key.symlink_to(self.kit / "codol_175.bin")
        with self.assertRaises(ValueError):
            firmar.owner_public()


if __name__ == "__main__":
    unittest.main()
