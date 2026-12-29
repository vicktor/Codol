"""Empaqueta en PNG la salida RGB de vistas.c a media escala."""
import struct
import sys
import zlib

import numpy as np


def part(tag, data):
    return struct.pack(">I", len(data))+tag+data+struct.pack(">I", zlib.crc32(tag+data))


rgb = np.frombuffer(sys.stdin.buffer.read(), dtype=np.uint8)
frames = rgb.reshape(2, 4, 466, 466, 3).transpose(0, 2, 1, 3, 4).reshape(932, 1864, 3)
half = frames.reshape(466, 2, 932, 2, 3).mean(axis=(1, 3)).astype(np.uint8)
header = struct.pack(">IIBBBBB", 932, 466, 8, 2, 0, 0, 0)
data = zlib.compress(b"".join(b"\0"+row.tobytes() for row in half))
sys.stdout.buffer.write(b"\x89PNG\r\n\x1a\n"+part(b"IHDR", header)+part(b"IDAT", data)+part(b"IEND", b""))
