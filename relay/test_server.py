"""Offline regression tests. No TCP listener, credentials or provider requests."""
import base64
import contextlib
import io
import json
import math
import os
import struct
import unittest
import wave
from types import SimpleNamespace
from unittest.mock import Mock, patch

import server as s

TOKEN = "device-test-only-" + "0" * 24
CONFIG = s.Config(TOKEN, "provider-test-only")
AUDIO = b"\x00\x01" * 4000


def wav(rate=24000, frames=2400, channels=1, width=2, tone=1000):
    out = io.BytesIO()
    with wave.open(out, "wb") as w:
        w.setparams((channels, width, rate, 0, "NONE", ""))
        if tone and width == 2:
            raw = b"".join(struct.pack("<h", round(8000*math.sin(2*math.pi*tone*i/rate)))
                           * channels for i in range(frames))
        else:
            raw = bytes(frames * channels * width)
        w.writeframes(raw)
    return out.getvalue()


def api_response(blob=None, reason="stop"):
    encoded = base64.b64encode(wav() if blob is None else blob).decode()
    audio = {"data": encoded, "transcript": "TRANSCRIPT_MUST_NOT_LEAK"}
    return json.dumps({"choices": [{"finish_reason": reason, "message": {"audio": audio}}]}).encode()


class ApiReply(io.BytesIO):
    def __init__(self, content, status=200):
        super().__init__(content)
        self.status = status


class RelayTests(unittest.TestCase):
    def setUp(self):
        for name in ("socket.socket", "socket.getaddrinfo"):
            guard = patch(name, side_effect=AssertionError("unexpected network operation"))
            guard.start()
            self.addCleanup(guard.stop)
        stub = patch("server.http.client.HTTPSConnection")
        self.addCleanup(stub.stop)
        self.upstream = stub.start()
        self.conn = self.upstream.return_value
        self.conn.sock = None
        self.conn.getresponse.return_value = ApiReply(api_response())
        self.app = SimpleNamespace(config=CONFIG, quota=s.Quota(12))

    def http(self, body=AUDIO, method="POST", path="/voice", extra=(), **headers):
        values = {"Authorization": "Bearer " + TOKEN, "Content-Type": s.MIME,
                  "Content-Length": str(len(body))}
        values.update({k.replace("_", "-"): v for k, v in headers.items()})
        lines = [f"{method} {path} HTTP/1.1", "Host: localhost"]
        lines += [f"{k}: {v}" for k, v in values.items() if v is not None] + list(extra)
        raw = ("\r\n".join(lines) + "\r\n\r\n").encode() + body
        output, logs = io.BytesIO(), io.StringIO()
        sock = SimpleNamespace(makefile=lambda *_: io.BytesIO(raw),
                               sendall=output.write, settimeout=lambda *_: None)
        with contextlib.redirect_stderr(logs), contextlib.redirect_stdout(logs):
            s.VoiceHandler(sock, ("127.0.0.1", 1), self.app)
        self.assertEqual(logs.getvalue(), "")
        head, data = output.getvalue().split(b"\r\n\r\n", 1)
        self.assertNotIn(TOKEN.encode(), head)
        self.assertNotIn(CONFIG.key.encode(), head)
        self.assertNotIn(b"TRANSCRIPT_MUST_NOT_LEAK", data)
        self.assertIn(b"Connection: close", head)
        self.assertIn(b"Cache-Control: no-store", head)
        self.assertIn(b"Content-Length: " + str(len(data)).encode(), head)
        status = int(head.split()[1])
        if status != 200:
            self.assertEqual(data, b"")
        return status, head, data

    def test_roundtrip(self):
        status, head, data = self.http()
        self.assertEqual(status, 200)
        self.assertIn(b"Content-Type: application/octet-stream", head)
        self.assertEqual(len(data), 3200)
        self.assertEqual(self.upstream.call_args.args, ("api.openai.com",))
        self.assertEqual(self.upstream.call_args.kwargs["timeout"], 20)
        self.assertTrue(self.upstream.call_args.kwargs["context"].check_hostname)
        method, path, body, headers = self.conn.request.call_args.args
        self.assertEqual((method, path), ("POST", "/v1/chat/completions"))
        self.assertEqual(headers["Authorization"], "Bearer " + CONFIG.key)
        self.assertNotIn(TOKEN.encode(), body)
        payload = json.loads(body)
        self.assertEqual(payload["model"], CONFIG.model)
        self.assertFalse(payload["store"])
        self.assertEqual(payload["max_completion_tokens"], CONFIG.max_tokens)
        self.assertEqual(payload["modalities"], ["text", "audio"])
        self.assertEqual(payload["audio"], {"format": "wav", "voice": "alloy"})
        part = payload["messages"][1]["content"][0]
        self.assertEqual(part["type"], "input_audio")
        self.assertEqual(part["input_audio"]["format"], "wav")
        with wave.open(io.BytesIO(base64.b64decode(part["input_audio"]["data"]))) as w:
            self.assertEqual(w.getparams()[:4], (1, 2, 16000, 4000))
            self.assertEqual(w.readframes(4000), AUDIO)
        self.conn.close.assert_called_once()

    def test_maximum_sizes(self):
        self.conn.getresponse.return_value = ApiReply(api_response(wav(24000, 480000, tone=0)))
        self.assertEqual(self.http(bytes(256000))[2], bytes(640000))

    def test_routing_auth_and_framing(self):
        cases = [
            (405, dict(method="GET")), (404, dict(path="/voice?debug=true")),
            (401, dict(Authorization=None)), (401, dict(Authorization="Bearer bad")),
            (400, dict(extra=("Authorization: Bearer bad",))),
            (400, dict(extra=("Content-Length: 8000",))),
            (400, dict(Transfer_Encoding="chunked")), (400, dict(Content_Encoding="gzip")),
            (417, dict(Expect="100-continue")), (415, dict(Content_Type="audio/wav")),
            (411, dict(Content_Length=None)), (400, dict(Content_Length="1e4")),
            (400, dict(body=bytes(7998))), (400, dict(body=bytes(8001))),
            (400, dict(Content_Length="8100")), (413, dict(Content_Length="256002")),
            (400, dict(body=wav(16000, 4000))),
        ]
        for expected, args in cases:
            with self.subTest(expected=expected):
                self.assertEqual(self.http(**args)[0], expected)
        self.upstream.assert_not_called()

    def test_upstream_errors_are_empty(self):
        for status, expected in ((301, 502), (401, 502), (429, 503), (503, 503)):
            self.conn.getresponse.return_value = ApiReply(b"do not print", status)
            self.assertEqual(self.http()[0], expected)
        self.conn.getresponse.side_effect = TimeoutError
        self.assertEqual(self.http()[0], 504)
        self.conn.getresponse.side_effect = OSError("private detail")
        self.assertEqual(self.http()[0], 502)
        self.assertEqual(self.conn.request.call_count, 6)

    def test_invalid_api_payloads(self):
        for body in (b"{}", b"invalid json", api_response(b"bad wav"),
                     api_response(wav()[:-10]), api_response(reason="length"),
                     api_response(wav(width=1)), api_response(wav(11025)),
                     api_response(wav(16000, 320001, tone=0)),
                     api_response().replace(b"UklG", b"####"),
                     b" " * (s.MAX_JSON + 1)):
            self.conn.getresponse.return_value = ApiReply(body)
            self.assertEqual(self.http()[0], 502)

    def test_pcm_rate_and_channel_conversion(self):
        for rate in (8000, 12000, 16000, 22050, 24000, 32000, 44100, 48000):
            pcm = s.pcm_output(wav(rate, rate//10, channels=2))
            self.assertEqual(len(pcm), 3200)
            samples = struct.unpack("<1600h", pcm)
            self.assertAlmostEqual(max(samples[40:-40]), 8000, delta=120)
            self.assertAlmostEqual(min(samples[40:-40]), -8000, delta=120)
        out = s.pcm_output(wav(tone=11000))
        self.assertLess(max(map(abs, struct.unpack("<1600h", out)[40:-40])), 100)
        self.assertEqual(s.pcm_output(s.wav_input(AUDIO)), AUDIO)

    def test_rate_limit(self):
        self.app.quota = s.Quota(1)
        with patch("server.time.monotonic", return_value=100) as now:
            self.assertEqual(self.http()[0], 200)
            self.assertEqual(self.http()[0], 429)
            now.return_value = 161
            self.conn.getresponse.return_value = ApiReply(api_response())
            self.assertEqual(self.http()[0], 200)

    def test_concurrency_and_binding(self):
        with patch.object(s.ThreadingHTTPServer, "__init__", return_value=None) as init:
            server = s.VoiceServer(CONFIG)
            init.assert_called_once_with(("127.0.0.1", 8787), s.VoiceHandler)
        for _ in range(CONFIG.concurrency):
            self.assertTrue(server.slots.acquire(False))
        sock = Mock()
        server.process_request(sock, ("127.0.0.1", 1))
        self.assertIn(b"503 Service Unavailable", sock.sendall.call_args.args[0])
        sock.close.assert_called_once()
        with patch.object(s.ThreadingHTTPServer, "process_request_thread", side_effect=OSError):
            with self.assertRaises(OSError):
                server.process_request_thread(sock, ("127.0.0.1", 1))
        self.assertTrue(server.slots.acquire(False))

    def test_config(self):
        with patch.dict(os.environ, {}, clear=True):
            with self.assertRaises(ValueError):
                s.Config.from_env()
            os.environ.update(CODOL_TOKEN=TOKEN, OPENAI_API_KEY=CONFIG.key, CODOL_MODEL="other")
            cfg = s.Config.from_env()
            self.assertEqual(cfg.model, "other")
            self.assertNotIn(TOKEN, repr(cfg))
            self.assertNotIn(CONFIG.key, repr(cfg))
            for k, v in (("CODOL_PORT", "0"), ("CODOL_TIMEOUT", "abc"),
                         ("CODOL_RPM", "0"), ("CODOL_MAX_TOKENS", "10000"),
                         ("CODOL_CONCURRENCY", "99"), ("CODOL_MODEL", "bad\r\n"),
                         ("CODOL_TOKEN", "short"), ("OPENAI_API_KEY", TOKEN)):
                with patch.dict(os.environ, {k: v}), self.assertRaises(ValueError):
                    s.Config.from_env()


if __name__ == "__main__":
    unittest.main()
