"""Prueba las órdenes de esptool sin acceder al puerto serie."""
import contextlib
import hashlib
import io
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import instalar as install
from test_firmar import image

INFO = "esptool.py v4.9.0\nChip is ESP32-S3 (QFN56) (revision v0.2)\nMAC: 12:34:56:78:9a:bc\nDetected flash size: 32MB\n"
VOICE = ("Còdol", "pass secret", "https://prueba.local:8443/api/voice", "aB5.~_-X" * 4)


class TestInstall(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.calls = []
        self.info = INFO
        self.backup_size = install.FLASH
        self.version = "4.9.0"
        self.cfg = None
        self.manifest()
        self.owner = b"\x04" + bytes(range(64))
        for change in (patch.object(install, "BASE", self.root),
                       patch.object(install.firmar, "owner_public", return_value=self.owner),
                       patch("subprocess.run", side_effect=self.run_tool),
                       patch("builtins.input", return_value="INSTALAR"),
                       patch.object(Path, "glob", return_value=[Path("/dev/cu.usbmodem1234")])):
            change.start()
            self.addCleanup(change.stop)
        self.output = io.StringIO()
        redirect = contextlib.redirect_stdout(self.output)
        redirect.__enter__()
        self.addCleanup(redirect.__exit__, None, None, None)

    def manifest(self):
        def partition(t, subtype, offset, length):
            return struct.pack("<HBBII20x", 0x50AA, t, subtype, offset, length)
        text = ""
        for offset, name, _ in install.IMAGES:
            blob = b"\xe9" + bytes(11) + b"\x09" + bytes(11)
            if offset == 0x8000:
                blob = (partition(1, 1, 0xf000, 4096) + partition(0, 0, 0x10000, 0x600000)
                        + partition(1, 0x40, 0x610000, 4096) + partition(1, 2, 0x620000, 32768)
                        + partition(1, 0, 0x630000, 8192) + partition(1, 0x41, 0x632000, 4096)
                        + partition(0, 0x10, 0x640000, 0x600000) + partition(0, 0x11, 0xc40000, 0x600000))
            if offset == 0x10000:
                blob = image()
            (self.root / name).write_bytes(blob)
            text += hashlib.sha256(blob).hexdigest() + "  " + name + "\n"
        (self.root / "SHA256.txt").write_text(text)

    def run_tool(self, args, **kwargs):
        self.assertEqual(args[:3], [sys.executable, "-m", "esptool"])
        self.calls.append(args)
        result = self.info
        if args[-1] == "version":
            result = "esptool.py v" + self.version + "\n" + self.version + "\n"
        elif "read_flash" in args:
            self.assertEqual(args[-4:-1], ["32MB", "0", "0x2000000"])
            with Path(args[-1]).open("wb") as stream:
                stream.truncate(self.backup_size)
        elif "write_flash" in args:
            pairs = args[args.index("write_flash") + 1:]
            self.assertEqual(pairs[:6:2], ["0x0", "0x8000", "0x10000"])
            self.assertNotIn("0x620000", pairs)
            self.assertEqual(pairs[-4::2], ["0x630000", "0x632000"])
            self.assertEqual(Path(pairs[-3]).read_bytes(), b"\xff" * 8192)
            self.assertEqual(Path(pairs[-1]).read_bytes(), self.owner.ljust(4096, b"\xff"))
            self.assertNotIn(".pem", str(pairs))
            pairs = pairs[:-4]
            if len(pairs) == 8:
                self.assertEqual(pairs[-2], "0x610000")
                self.cfg_path = Path(pairs[-1])
                self.assertEqual(self.cfg_path.stat().st_mode & 0o777, 0o600)
                self.assertEqual(self.cfg_path.parent.stat().st_mode & 0o777, 0o700)
                self.cfg = self.cfg_path.read_bytes()
            else:
                self.assertEqual(len(pairs), 6)
        else:
            self.assertEqual(args[-1], "flash_id")
        return subprocess.CompletedProcess(args, 0, result)

    def test_keep_backup_and_eco(self):
        self.assertEqual(install.main([]), 0)
        self.assertIsNone(self.cfg)
        self.assertIn("/dev/cu.usbmodem1234", self.calls[-1])
        image = self.root / "privado/original-123456789abc.bin"
        self.assertEqual(image.stat().st_mode & 0o777, 0o600)
        self.assertEqual(image.stat().st_size, 33554432)
        self.assertEqual(install.main(["--port", "/dev/cu.demo", "--eco"]), 0)
        self.assertIn("/dev/cu.demo", self.calls[-1])
        self.assertEqual(self.cfg[:430], b"\xff" * 430)
        self.assertNotEqual(self.cfg[430:446], b"\xff" * 16)
        self.assertEqual(self.cfg[446:], b"\xff" * (4096 - 446))
        self.assertFalse(self.cfg_path.exists())
        self.assertEqual(sum("read_flash" in c for c in self.calls), 1)
        image.write_bytes(b"partial")
        with self.assertRaises(ValueError):
            install.main([])
        self.assertEqual(sum("write_flash" in c for c in self.calls), 2)
        self.assertEqual(image.read_bytes(), b"partial")

    def test_voice_format_without_visible_secrets(self):
        with patch("getpass.getpass", side_effect=VOICE):
            self.assertEqual(install.main(["--voz"]), 0)
        self.assertEqual(len(self.cfg), 4096)
        self.assertEqual(self.cfg[:8], b"CODOL175")
        for value, start, end in zip(VOICE, [8, 41, 105, 297], [41, 105, 297, 426]):
            self.assertEqual(self.cfg[start:end], value.encode().ljust(end - start, b"\0"))
            self.assertNotIn(value, str(self.calls) + self.output.getvalue())
        self.assertEqual(self.cfg[426:430], struct.pack("<I", zlib.crc32(self.cfg[:426])))
        self.assertNotEqual(self.cfg[430:446], b"\xff" * 16)
        self.assertEqual(self.cfg[446:], b"\xff" * (4096 - 446))
        self.assertFalse(self.cfg_path.exists())

    def test_wifi_only(self):
        with patch("getpass.getpass", side_effect=VOICE[:2]):
            self.assertEqual(install.main(["--wifi"]), 0)
        self.assertEqual(self.cfg[:105], install.voice_config(*VOICE)[:105])
        self.assertEqual(self.cfg[105:426], bytes(321))
        self.assertEqual(self.cfg[426:430], struct.pack("<I", zlib.crc32(self.cfg[:426])))
        for field in VOICE:
            self.assertNotIn(field, str(self.calls) + self.output.getvalue())

    def test_wrong_ota_layout(self):
        table = self.root / "partition-table.bin"
        first = table.read_bytes()
        table.write_bytes(first[:-32])
        hashes = self.root / "SHA256.txt"
        hashes.write_text(hashes.read_text().replace(hashlib.sha256(first).hexdigest(),
                                                   hashlib.sha256(first[:-32]).hexdigest()))
        with self.assertRaises(ValueError):
            install.main([])
        self.assertFalse(self.calls)

    def test_cleanup_failed_write(self):
        def fail_write(args, **kwargs):
            result = self.run_tool(args, **kwargs)
            if "write_flash" in args:
                result.returncode = 2
                result.stdout = VOICE[-1]
            return result
        with patch("getpass.getpass", side_effect=VOICE), patch("subprocess.run", side_effect=fail_write):
            with self.assertRaises(ValueError) as error:
                install.main(["--voz"])
        self.assertNotIn(VOICE[-1], str(error.exception) + self.output.getvalue())
        self.assertFalse(self.cfg_path.exists())

    def test_different_device(self):
        with patch.object(install, "identify", side_effect=["12:34:56:78:9a:bc", "11:22:33:44:55:66"]):
            with self.assertRaises(ValueError):
                install.main([])
        self.assertFalse(any("write_flash" in c for c in self.calls))

    def test_incompatible_modes(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
            install.main(["--voz", "--eco"])
        self.assertEqual(error.exception.code, 2)
        self.assertFalse(self.calls)

    def test_bad_config(self):
        for i, bad in ((0, "ó"*17), (0, "abc\0"), (1, "1234567"), (1, "a"*64),
                       (2, "http://host/voice"), (2, "https://x@host/voice"),
                       (2, "https://host:99999/voice"), (2, "https://host/voice#x"),
                       (2, "https://host/voice?x"), (2, "https://host/../voice"),
                       (2, "https://host/voz"), (3, "sk-" + "x"*40), (3, "a"*31),
                       (3, "emps_"+"x"*43), (3, "emp_"+"x"*43), (3, "AIza"+"x"*35),
                       (3, "AQ."+"x"*40), (2, "https://host/emps_abc/voice"),
                       (3, "a"*129), (3, "a"*32+"!")):
            values = list(VOICE)
            values[i] = bad
            with self.subTest(field=i, bad=bad), self.assertRaises(ValueError):
                install.voice_config(*values)

    def test_bad_checksum_or_version(self):
        (self.root / "bootloader.bin").write_bytes(b"broken")
        with self.assertRaises(ValueError):
            install.main([])
        self.assertFalse(self.calls)
        self.manifest()
        self.version = "5.0.0"
        with self.assertRaises(ValueError):
            install.main([])
        self.assertEqual(len(self.calls), 1)

    def test_no_write_on_failure(self):
        for info in (INFO.replace("S3", "C3"), INFO.replace("32MB", "16MB"), INFO.replace("MAC:", "?")):
            self.info = info
            with self.assertRaises(ValueError):
                install.main([])
        self.info = INFO
        with patch("builtins.input", return_value=""):
            self.assertNotEqual(install.main([]), 0)
        with patch.object(Path, "glob", return_value=["one", "two"]), self.assertRaises(ValueError):
            install.main([])
        self.backup_size = 100
        with self.assertRaises(ValueError):
            install.main([])
        self.assertFalse(any("write_flash" in c for c in self.calls))
        self.assertFalse(list((self.root / "privado").iterdir()))


if __name__ == "__main__":
    unittest.main()
